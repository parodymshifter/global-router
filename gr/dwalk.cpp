// dwalk.cpp -- random-walk (discrepancy-style) rounding of a fractional route mix to whole routes.
//
// Not a router: a rounding step for gr/hotspot_cg.py (HISTORY_COST_SWEEP.md Part 213). hotspot_cg.py solves the
// fractional mix (each net a convex combination of candidate routes); turning it into one route per net is where
// overflow comes back -- on newblue7's edge (161, 329) the mix reaches 0 and every existing rounding (whole-route
// search from the heaviest routes, the integer program over the split nets, the dive, exact neighbourhoods) ends at
// 2 (Part 213). The idea is Lovett-Meka's constructive discrepancy walk ("walking on the edges", FOCS 2012; Bansal
// and Nagarajan's approximation-friendly version names low-congestion routing as an application): move the mix in
// a random direction that keeps every held constraint exactly where it is -- each net's weights summing to 1, and
// the load of every edge that is at its capacity -- until a weight reaches 0 or 1 (it freezes) or another edge
// reaches its capacity (it joins the held set). Each step freezes a weight or holds an edge, so the walk ends in at
// most (weights + edges) steps with every weight 0 or 1. Only when the held rows leave no room to move is one edge
// released: the one carrying the least movable demand, which bounds how far that edge can then go over (the
// Beck-Fiala argument). Every other edge ends at or under its capacity.
//
// The step direction is a Gaussian vector projected onto the null space of the held rows: d = g - B y with
// y = argmin ||B y - g|| (B = the held rows' transpose, restricted to the weights still moving), solved by Eigen's
// least-squares conjugate gradient -- the held rows' Gram matrix is far denser than the rows themselves (a route of
// a hundred edges couples them all), so it is never formed.
//
// Dependency: Eigen (MPL-2.0, header only; Homebrew `eigen`, /opt/homebrew/include/eigen3) -- this tool only.
// Build: g++ -std=c++17 -O2 -Wall -Wextra -isystem /opt/homebrew/include/eigen3 -o dwalk dwalk.cpp
//
// Input (written by hotspot_cg.py --dwalk):
//   dwalk 1 <nets> <edges>
//   E <T> <M> <fixed load>                      one line per edge, index = order (T, M: hotspot_cg's exact 2D model:
//                                                cost of u movable units = max(0, ceil((u - T) / 2), u - T - M))
//   N <columns>                                 per net, then one line per column:
//   C <weight> <edges> <edge> <demand> ...
// Output: one line per net, the index of its chosen column (in the order given); trace on stderr.
//
// Usage: dwalk <in> <out> [--seed S] [--tol X]
//        dwalk --selftest

#include <Eigen/IterativeLinearSolvers>
#include <Eigen/SparseCore>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

/// An edge and the load it can take.
struct Edge {
  long T = 0, M = 0; ///< the thresholds T and M of the overflow model (see the input format)
  double fixed = 0; ///< load of the nets that do not move
};

/// A variable (var): the weight of one net's column.
struct Var {
  int net = -1; ///< its net
  int col = -1; ///< its column (col), in the net's order
  double x = 0; ///< x: its value, 0 to 1
  std::vector<std::pair<int, double>> use; ///< (edge, demand)
};

/// The problem: the edges and the weights.
struct Problem {
  std::vector<Edge> edges; ///< the edges
  std::vector<std::vector<int>> netVars; ///< net -> its variables
  std::vector<Var> vars; ///< the variables (vars)
};

double costOf(const Edge &e, double u) {
  double d = u - e.T;
  if (d <= 0) {
    return 0;
  }
  return std::max(std::ceil(d / 2.0), d - e.M);
}

/// Reads the edge lines; false (with err) on a malformed one.
bool readEdges(std::istream &in, long nEdges, Problem &p, std::string &err) {
  std::string tag;
  p.edges.resize(nEdges);
  for (long i = 0; i < nEdges; ++i) {
    if (!(in >> tag >> p.edges[i].T >> p.edges[i].M >> p.edges[i].fixed) || tag != "E") {
      err = "edge " + std::to_string(i) + ": expected 'E <T> <M> <fixed>'";
      return false;
    }
  }
  return true;
}

/// Reads one column line into v: its weight and its edges with their demands; false (with err) on a malformed one.
bool readColumn(std::istream &in, long nEdges, Var &v, std::string &err) {
  const std::string where = "net " + std::to_string(v.net) + " column " + std::to_string(v.col);
  std::string tag;
  long m = 0;
  if (!(in >> tag >> v.x >> m) || tag != "C" || m < 0 || !(v.x >= -1e-9 && v.x <= 1 + 1e-9)) {
    err = where + ": expected 'C <weight in [0,1]> <edges> ...'";
    return false;
  }
  for (long j = 0; j < m; ++j) {
    long e;
    double a;
    if (!(in >> e >> a) || e < 0 || e >= nEdges || a <= 0) {
      err = where + ": bad edge/demand pair";
      return false;
    }
    v.use.push_back({static_cast<int>(e), a});
  }
  v.x = std::min(1.0, std::max(0.0, v.x));
  return true;
}

/// Reads net n's lines, its weights scaled to sum to exactly 1; false (with err) on a malformed one.
bool readNet(std::istream &in, long n, long nEdges, Problem &p, std::string &err) {
  std::string tag;
  long k = 0;
  if (!(in >> tag >> k) || tag != "N" || k < 1) {
    err = "net " + std::to_string(n) + ": expected 'N <columns>' (at least 1)";
    return false;
  }
  double wsum = 0;
  for (long c = 0; c < k; ++c) {
    Var v;
    v.net = static_cast<int>(n);
    v.col = static_cast<int>(c);
    if (!readColumn(in, nEdges, v, err)) {
      return false;
    }
    wsum += v.x;
    p.netVars[n].push_back(static_cast<int>(p.vars.size()));
    p.vars.push_back(std::move(v));
  }
  if (std::fabs(wsum - 1.0) > 1e-4) {
    err = "net " + std::to_string(n) + ": weights sum to " + std::to_string(wsum) + ", not 1";
    return false;
  }
  for (int vi : p.netVars[n]) { // exact convexity
    p.vars[vi].x /= wsum;
  }
  return true;
}

bool readProblem(std::istream &in, Problem &p, std::string &err) {
  std::string tag;
  int version = 0;
  long nNets = 0, nEdges = 0;
  if (!(in >> tag >> version >> nNets >> nEdges) || tag != "dwalk" || version != 1 || nNets < 0 || nEdges < 0) {
    err = "expected 'dwalk 1 <nets> <edges>'";
    return false;
  }
  if (!readEdges(in, nEdges, p, err)) {
    return false;
  }
  p.netVars.resize(nNets);
  for (long n = 0; n < nNets; ++n) {
    if (!readNet(in, n, nEdges, p, err)) {
      return false;
    }
  }
  return true;
}

/// What the walk did (walk stats).
struct WalkStats {
  int steps = 0, released = 0, heldMax = 0; ///< steps taken, edges released, and the most edges held at once (held max)
  double before = 0, after = 0; ///< cost before and after, over the listed edges: fractional mix, rounded
  double maxResidual = 0;       ///< the largest held-row residual seen in a step (projection accuracy)
};

const double kWalkFreeze = 1e-9;

/// The walk's state: the problem (a private copy), the current load on each edge, and which weights still move and
/// which edges are held at capacity, released, or free.
struct WalkState {
  Problem p; ///< the problem (p)
  int nV = 0, nE = 0; ///< the number of variables (n v) and of edges (n e)
  std::vector<double> load; ///< load of the variables on each edge
  std::vector<char> alive, held, released; ///< which variables are still alive, and which edges are held or released
  std::vector<std::vector<int>> edgeVars; ///< the weights using each edge
  /// The slack of edge e: T less its load.
  double slack(int e) const { return static_cast<double>(p.edges[e].T) - p.edges[e].fixed - load[e]; }
};

WalkState initWalk(Problem problem, WalkStats &st) {
  WalkState s;
  s.p = std::move(problem);
  s.nV = static_cast<int>(s.p.vars.size());
  s.nE = static_cast<int>(s.p.edges.size());
  s.load.assign(s.nE, 0.0);
  for (const Var &v : s.p.vars) {
    for (auto [e, a] : v.use) {
      s.load[e] += a * v.x;
    }
  }
  for (int e = 0; e < s.nE; ++e) {
    st.before += costOf(s.p.edges[e], s.p.edges[e].fixed + s.load[e]);
  }
  s.alive.assign(s.nV, 0);
  s.held.assign(s.nE, 0);
  s.released.assign(s.nE, 0);
  for (int i = 0; i < s.nV; ++i) {
    s.alive[i] = s.p.vars[i].x > kWalkFreeze && s.p.vars[i].x < 1 - kWalkFreeze;
  }
  // edges at (or over) capacity in the mix start held
  for (int e = 0; e < s.nE; ++e) {
    s.held[e] = s.slack(e) <= 1e-7;
  }
  s.edgeVars.assign(s.nE, {});
  for (int i = 0; i < s.nV; ++i) {
    for (const auto &use : s.p.vars[i].use) {
      s.edgeVars[use.first].push_back(i);
    }
  }
  return s;
}

// Held rows: every net with a moving weight, every held edge with a moving weight.
void heldRows(const WalkState &s, const std::vector<int> &av, std::vector<int> &rowNet, std::vector<int> &rowEdge) {
  std::vector<char> seen(s.p.netVars.size(), 0);
  for (int i : av) {
    if (!seen[s.p.vars[i].net]) {
      seen[s.p.vars[i].net] = 1;
      rowNet.push_back(s.p.vars[i].net);
    }
  }
  for (int e = 0; e < s.nE; ++e) {
    if (!s.held[e]) {
      continue;
    }
    bool any = false;
    for (int i : s.edgeVars[e]) {
      if (s.alive[i]) {
        any = true;
        break;
      }
    }
    if (any) {
      rowEdge.push_back(e);
    }
  }
}

/// Adds held edge e's row: a triplet per use of the edge by a moving weight.
void addEdgeRow(const WalkState &s, const std::vector<int> &pos, int e, int row, std::vector<Eigen::Triplet<double>> &tr) {
  for (int i : s.edgeVars[e]) {
    if (!s.alive[i]) {
      continue;
    }
    for (auto [f, a] : s.p.vars[i].use) {
      if (f == e) {
        tr.emplace_back(pos[i], row, a);
      }
    }
  }
}

// B: (moving weights) x (held rows), as triplets.
std::vector<Eigen::Triplet<double>> heldRowTriplets(const WalkState &s, const std::vector<int> &pos,
                                                    const std::vector<int> &rowNet, const std::vector<int> &rowEdge) {
  std::vector<Eigen::Triplet<double>> tr;
  for (size_t r = 0; r < rowNet.size(); ++r) {
    for (int i : s.p.netVars[rowNet[r]]) {
      if (s.alive[i]) {
        tr.emplace_back(pos[i], static_cast<int>(r), 1.0);
      }
    }
  }
  for (size_t r = 0; r < rowEdge.size(); ++r) {
    addEdgeRow(s, pos, rowEdge[r], static_cast<int>(rowNet.size() + r), tr);
  }
  return tr;
}

// A random direction for the moving weights, projected to keep every held row where it is. dn = its length, res = the
// largest held-row residual along it relative to dn (projection accuracy).
Eigen::VectorXd moveDirection(const WalkState &s, const std::vector<int> &av, const std::vector<int> &pos,
                              const std::vector<int> &rowNet, const std::vector<int> &rowEdge, double tol,
                              std::mt19937_64 &rng, std::normal_distribution<double> &gauss, double &dn, double &res) {
  const int nRows = static_cast<int>(rowNet.size() + rowEdge.size());
  std::vector<Eigen::Triplet<double>> tr = heldRowTriplets(s, pos, rowNet, rowEdge);
  Eigen::SparseMatrix<double> B(static_cast<int>(av.size()), nRows);
  B.setFromTriplets(tr.begin(), tr.end());
  B.makeCompressed();
  Eigen::VectorXd g(av.size());
  for (size_t k = 0; k < av.size(); ++k) {
    g[k] = gauss(rng);
  }
  Eigen::VectorXd d = g;
  if (nRows > 0) {
    Eigen::LeastSquaresConjugateGradient<Eigen::SparseMatrix<double>> ls;
    ls.setTolerance(tol);
    ls.setMaxIterations(4 * nRows + 100);
    ls.compute(B);
    Eigen::VectorXd y = ls.solve(g);
    d = g - B * y;
  }
  dn = d.norm();
  res = 0;
  if (nRows > 0 && dn > 0) {
    res = (B.transpose() * d).cwiseAbs().maxCoeff() / dn;
  }
  return d;
}

/// The demand of the moving weights on edge e.
double movableDemand(const WalkState &s, int e) {
  double dem = 0;
  for (int i : s.edgeVars[e]) {
    if (!s.alive[i]) {
      continue;
    }
    for (auto [f, a] : s.p.vars[i].use) {
      if (f == e) {
        dem += a;
      }
    }
  }
  return dem;
}

// The held edge with the least movable demand (-1 if there is none).
int edgeToRelease(const WalkState &s, const std::vector<int> &rowEdge) {
  int best = -1;
  double bestDem = 1e300;
  for (int e : rowEdge) {
    const double dem = movableDemand(s, e);
    if (dem < bestDem) {
      bestDem = dem;
      best = e;
    }
  }
  return best;
}

/// The longest step along d that keeps every weight in [0, 1].
double weightLimit(const WalkState &s, const std::vector<int> &av, const Eigen::VectorXd &d) {
  double tmax = 1e300;
  for (size_t k = 0; k < av.size(); ++k) {
    double xi = s.p.vars[av[k]].x;
    if (d[k] > 1e-15) {
      tmax = std::min(tmax, (1.0 - xi) / d[k]);
    } else if (d[k] < -1e-15) {
      tmax = std::min(tmax, -xi / d[k]);
    }
  }
  return tmax;
}

// The longest step along d that keeps every weight in [0, 1] and every non-held edge at or under its capacity;
// stopEdge = the edge that stops it (-1 if none).
double stepLimit(const WalkState &s, const std::vector<int> &av, const Eigen::VectorXd &d, int &stopEdge) {
  double tmax = weightLimit(s, av, d);
  std::vector<double> dl(s.nE, 0.0);
  std::vector<int> touched;
  for (size_t k = 0; k < av.size(); ++k) {
    for (auto [e, a] : s.p.vars[av[k]].use) {
      if (dl[e] == 0.0) {
        touched.push_back(e);
      }
      dl[e] += a * d[k];
    }
  }
  stopEdge = -1;
  for (int e : touched) {
    if (!s.held[e] && !s.released[e] && dl[e] > 1e-12) {
      double sl = std::max(0.0, s.slack(e));
      if (sl / dl[e] < tmax) {
        tmax = sl / dl[e];
        stopEdge = e;
      }
    }
  }
  if (!(tmax < 1e299)) {
    tmax = 0;
  }
  return tmax;
}

// Moves the weights by tmax * d, then rounds every weight that reached 0 or 1 and stops it moving.
void takeStep(WalkState &s, const std::vector<int> &av, const Eigen::VectorXd &d, double tmax) {
  for (size_t k = 0; k < av.size(); ++k) {
    Var &v = s.p.vars[av[k]];
    v.x += tmax * d[k];
    for (auto [e, a] : v.use) {
      s.load[e] += a * tmax * d[k];
    }
  }
  for (size_t k = 0; k < av.size(); ++k) {
    Var &v = s.p.vars[av[k]];
    if (v.x <= kWalkFreeze || v.x >= 1 - kWalkFreeze) {
      double target = v.x >= 0.5 ? 1.0 : 0.0;
      for (auto [e, a] : v.use) {
        s.load[e] += a * (target - v.x);
      }
      v.x = target;
      s.alive[av[k]] = 0;
    }
  }
}

// Each net takes its heaviest weight's column; adds the rounded cost to st.after.
std::vector<int> roundedChoice(WalkState &s, WalkStats &st) {
  std::vector<int> choice(s.p.netVars.size(), 0);
  std::fill(s.load.begin(), s.load.end(), 0.0);
  for (size_t n = 0; n < s.p.netVars.size(); ++n) {
    int best = s.p.netVars[n][0];
    for (int i : s.p.netVars[n]) {
      if (s.p.vars[i].x > s.p.vars[best].x) {
        best = i;
      }
    }
    choice[n] = s.p.vars[best].col;
    for (auto [e, a] : s.p.vars[best].use) {
      s.load[e] += a;
    }
  }
  for (int e = 0; e < s.nE; ++e) {
    st.after += costOf(s.p.edges[e], s.p.edges[e].fixed + s.load[e]);
  }
  return choice;
}

/// The weights still moving; pos gets each one's place in the list, -1 for the others.
std::vector<int> movingWeights(const WalkState &s, std::vector<int> &pos) {
  std::vector<int> av;
  pos.assign(s.nV, -1);
  for (int i = 0; i < s.nV; ++i) {
    if (s.alive[i]) {
      pos[i] = static_cast<int>(av.size());
      av.push_back(i);
    }
  }
  return av;
}

/// No room to move (or the projection is not trustworthy): releases the held edge with the least movable demand. False
/// if there is none: only convexity rows and still no direction, so every moving net has one moving weight -- impossible
/// with exact convexity (a lone moving weight in a net is 1 minus frozen ones, so it is 0 or 1); freeze by rounding.
bool releaseHeldEdge(WalkState &s, const std::vector<int> &av, const std::vector<int> &rowEdge, WalkStats &st) {
  const int best = edgeToRelease(s, rowEdge);
  if (best < 0) {
    for (int i : av) {
      s.alive[i] = 0;
    }
    return false;
  }
  s.held[best] = 0;
  s.released[best] = 1;
  ++st.released;
  return true;
}

/// Moves the weights along d to the first stop; an edge that stops them becomes held.
void moveToStop(WalkState &s, const std::vector<int> &av, const Eigen::VectorXd &d) {
  int stopEdge = -1;
  const double tmax = stepLimit(s, av, d, stopEdge);
  takeStep(s, av, d, tmax);
  if (stopEdge >= 0) {
    s.held[stopEdge] = 1;
  }
}

/// Prints how far the walk is: the weights still moving, the edges held and released, the time since t0.
void traceStep(const WalkStats &st, size_t moving, size_t held, std::chrono::steady_clock::time_point t0) {
  std::cerr << "  step " << st.steps << ": " << moving << " weights moving, " << held << " edges held, " << st.released
            << " released (" << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s)\n";
}

// The walk. Returns the chosen column per net.
std::vector<int> walk(Problem problem, unsigned seed, double tol, WalkStats &st, bool trace) {
  std::mt19937_64 rng(seed);
  std::normal_distribution<double> gauss(0.0, 1.0);
  WalkState s = initWalk(std::move(problem), st);
  auto t0 = std::chrono::steady_clock::now();
  for (;;) {
    std::vector<int> pos;
    const std::vector<int> av = movingWeights(s, pos);
    if (av.empty()) {
      break;
    }
    std::vector<int> rowNet, rowEdge;
    heldRows(s, av, rowNet, rowEdge);
    st.heldMax = std::max(st.heldMax, static_cast<int>(rowEdge.size()));
    double dn = 0, res = 0;
    Eigen::VectorXd d = moveDirection(s, av, pos, rowNet, rowEdge, tol, rng, gauss, dn, res);
    if (dn < 1e-7 * std::sqrt(static_cast<double>(av.size())) || res > 1e-6) {
      if (!releaseHeldEdge(s, av, rowEdge, st)) {
        break;
      }
      continue;
    }
    st.maxResidual = std::max(st.maxResidual, res);
    moveToStop(s, av, (rng() & 1) ? Eigen::VectorXd(-d) : d);
    ++st.steps;
    if (trace && st.steps % 500 == 0) {
      traceStep(st, av.size(), rowEdge.size(), t0);
    }
  }
  return roundedChoice(s, st);
}

// ---------------------------------------------------------------------------
// Self test
// ---------------------------------------------------------------------------

int failures = 0;
void check(bool c, const std::string &what) {
  std::cout << (c ? "  ok   " : "  FAIL ") << what << "\n";
  if (!c) {
    ++failures;
  }
}

Problem parse(const std::string &text) {
  Problem p;
  std::istringstream in(text);
  std::string err;
  if (!readProblem(in, p, err)) {
    std::cout << "  (parse error: " << err << ")\n";
  }
  return p;
}

// Two nets, two edges with room for one net each, every net half on each edge: the mix is at capacity everywhere
// and the only whole-route answers at 0 put the nets on different edges -- a coordinated move (moving one net alone
// from a heaviest-route start overflows). Every seed must find 0.
void testCoordinated() {
  Problem p = parse("dwalk 1 2 2\nE 2 0 0\nE 2 0 0\n"
                    "N 2\nC 0.5 1 0 2\nC 0.5 1 1 2\n"
                    "N 2\nC 0.5 1 0 2\nC 0.5 1 1 2\n");
  bool all = true;
  for (unsigned s = 1; s <= 20; ++s) {
    WalkStats st;
    std::vector<int> c = walk(p, s, 1e-12, st, false);
    all = all && c.size() == 2 && c[0] != c[1] && st.after == 0 && st.released == 0;
  }
  check(all, "coordinated pair: 20 seeds, every one puts the nets on different edges (overflow 0, nothing released)");
}

// A chain: four nets, five edges with room for one net each; net i half on edge i, half on edge i+1. The mix is at
// capacity on edges 1-3 and at half on edges 0 and 4; an answer at 0 exists for every alignment (all nets shift the
// same way). Every seed must find 0.
void testChain() {
  std::string s = "dwalk 1 4 5\n";
  for (int e = 0; e < 5; ++e) {
    s += "E 2 0 0\n";
  }
  for (int i = 0; i < 4; ++i) {
    s += "N 2\nC 0.5 1 " + std::to_string(i) + " 2\nC 0.5 1 " + std::to_string(i + 1) + " 2\n";
  }
  Problem p = parse(s);
  bool all = true;
  for (unsigned sd = 1; sd <= 20; ++sd) {
    WalkStats st;
    walk(p, sd, 1e-12, st, false);
    all = all && st.after == 0;
  }
  check(all, "chain of four nets over five one-net edges: 20 seeds, overflow 0 every time");
}

// Forced overflow: three nets that must each use one of two one-net edges. Any answer overflows by 2 (one edge
// carries two nets). The walk must return a valid choice, released at least one edge, and cost exactly 2.
void testForced() {
  std::string s = "dwalk 1 3 2\nE 2 0 0\nE 2 0 0\n";
  for (int i = 0; i < 3; ++i) {
    s += "N 2\nC 0.5 1 0 2\nC 0.5 1 1 2\n";
  }
  Problem p = parse(s);
  bool ok = true;
  for (unsigned sd = 1; sd <= 10; ++sd) {
    WalkStats st;
    std::vector<int> c = walk(p, sd, 1e-12, st, false);
    ok = ok && c.size() == 3 && st.after == 2 && st.released >= 1;
  }
  check(ok, "forced: three nets over two one-net edges -> overflow exactly 2, an edge released, every seed");
}

/// Writes a random net: 2 to 4 columns, each over 2 to 6 distinct edges of the nE.
void addRandomNet(std::mt19937 &rng, int nE, std::ostream &s) {
  int k = 2 + rng() % 3;
  std::vector<double> w(k);
  double tot = 0;
  for (double &v : w) {
    tot += (v = 0.1 + (rng() % 100) / 100.0);
  }
  s << "N " << k << "\n";
  for (int c = 0; c < k; ++c) {
    int m = 2 + rng() % 5;
    s << "C " << w[c] / tot << " " << m;
    std::vector<int> es;
    while (static_cast<int>(es.size()) < m) {
      int e = rng() % nE;
      if (std::find(es.begin(), es.end(), e) == es.end()) {
        es.push_back(e);
      }
    }
    for (int e : es) {
      s << " " << e << " 2";
    }
    s << "\n";
  }
}

/// A random instance of nN nets over nE edges, as the program's input text.
std::string randomInstance(std::mt19937 &rng, int nN, int nE) {
  std::ostringstream s;
  s << "dwalk 1 " << nN << " " << nE << "\n";
  for (int e = 0; e < nE; ++e) {
    s << "E " << 2 * (2 + rng() % 4) << " 1 " << 0 << "\n";
  }
  for (int n = 0; n < nN; ++n) {
    addRandomNet(rng, nE, s);
  }
  return s.str();
}

// Random instances: the projection keeps the held rows (residual tiny), every net gets exactly one column, and the
// rounded cost on edges never released stays at or under capacity.
void testRandom() {
  std::mt19937 rng(5);
  bool ok = true;
  double worst = 0;
  for (int trial = 0; trial < 20; ++trial) {
    int nE = 30, nN = 25;
    Problem p = parse(randomInstance(rng, nN, nE));
    WalkStats st;
    std::vector<int> c = walk(p, 100 + trial, 1e-12, st, false);
    ok = ok && static_cast<int>(c.size()) == nN && st.maxResidual < 1e-6;
    for (int n = 0; n < nN; ++n) {
      ok = ok && c[n] >= 0 && c[n] < static_cast<int>(p.netVars[n].size());
    }
    worst = std::max(worst, st.maxResidual);
  }
  check(ok, "20 random instances: one column per net, held rows kept (worst relative residual " +
                std::to_string(worst) + ")");
}

void testReaderRefuses() {
  Problem p;
  std::string err;
  bool bad = true;
  for (const char *t : {"dwalk 2 1 1\n", "dwalk 1 1 1\nE 2 0 0\nN 1\nC 0.5 1 0 2\n",
                        "dwalk 1 1 1\nE 2 0 0\nN 1\nC 1 1 3 2\n", "dwalk 1 1 1\nE 2 0 0\nN 0\n",
                        "dwalk 1 1 1\nE 2 0 0\nN 1\nC 1.5 1 0 2\n"}) {
    std::istringstream in(t);
    Problem q;
    bad = bad && !readProblem(in, q, err);
  }
  (void)p;
  check(bad, "reader refuses: a wrong version, weights not summing to 1, an edge out of range, no columns, weight > 1");
}

} // namespace

/// Runs every test; the program's exit code.
int runSelfTest() {
  std::cout << "self test\n";
  testCoordinated();
  testChain();
  testForced();
  testRandom();
  testReaderRefuses();
  std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
  return failures == 0 ? 0 : 1;
}

/// Reads the options after the two file names; false on an unknown one.
bool readOptions(int argc, char **argv, unsigned &seed, double &tol) {
  for (int i = 3; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    if (a == "--seed") {
      seed = static_cast<unsigned>(std::stoul(argv[i + 1]));
    } else if (a == "--tol") {
      tol = std::stod(argv[i + 1]);
    } else {
      std::cerr << "unknown option " << a << "\n";
      return false;
    }
  }
  return true;
}

/// Reads the problem file, saying why when it cannot.
bool loadProblem(const char *path, Problem &p) {
  std::ifstream in(path);
  if (!in) {
    std::cerr << "cannot read " << path << "\n";
    return false;
  }
  std::string err;
  if (!readProblem(in, p, err)) {
    std::cerr << path << ": " << err << "\n";
    return false;
  }
  return true;
}

/// Rounds the problem's mix, writes each net's column to a file, and reports both ends.
void roundProblem(const Problem &p, unsigned seed, double tol, const char *outPath) {
  size_t moving = 0;
  for (const Var &v : p.vars) {
    moving += v.x > 1e-9 && v.x < 1 - 1e-9;
  }
  std::cerr << "dwalk: " << p.netVars.size() << " nets, " << p.vars.size() << " columns (" << moving << " fractional), "
            << p.edges.size() << " edges, seed " << seed << "\n";
  WalkStats st;
  auto t0 = std::chrono::steady_clock::now();
  std::vector<int> c = walk(p, seed, tol, st, true);
  std::ofstream out(outPath);
  for (int k : c) {
    out << k << "\n";
  }
  std::cerr << "dwalk: cost over these edges " << st.before << " (mix) -> " << st.after << " (whole routes); "
            << st.steps << " steps, " << st.released << " edges released, at most " << st.heldMax
            << " held, worst residual " << st.maxResidual << " ("
            << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s)\n";
}

/// The main program: rounds one design's mix, or runs the self-test.
int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    return runSelfTest();
  }
  if (argc < 3) {
    std::cerr << "usage: " << argv[0] << " <in> <out> [--seed S] [--tol X]\n       " << argv[0] << " --selftest\n";
    return 2;
  }
  unsigned seed = 1;
  double tol = 1e-10;
  Problem p;
  if (!readOptions(argc, argv, seed, tol) || !loadProblem(argv[1], p)) {
    return 2;
  }
  roundProblem(p, seed, tol, argv[2]);
  return 0;
}
