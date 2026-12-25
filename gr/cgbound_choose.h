// cgbound_choose.h -- rounding and repair of the fractional routing, the exact choice (--mip) and the piecewise search (--lns)
// Part of cgbound.cpp (Part 286: the file was split so no file or function exceeds Teamscale's size limits); included
// once, inside cgbound.cpp, after its standard-library includes.

#pragma once

namespace {

// Part 233 (idea #7, BonnRoute's method): randomized rounding of the fractional routing, each sample repaired.
// ---------------------------------------------------------------------------
//
// A sample picks one tree per net, tree j with probability its weight in the last solved master (Raghavan-Thompson).
// Repair is best-response descent on the region model's own objective, sum_e max(0, load_e - cap_e): nets on an
// over-capacity edge are taken out one at a time and put back on the cheapest of their master trees, their current
// tree and a new tree (exact Steiner for up to --exact pin nodes, else the shortest-path heuristic) under each edge's
// marginal overflow, max(0, load + d - cap) - max(0, load - cap), plus kWire per edge as a wirelength tie-break. A
// move is taken only if it lowers the net's marginal overflow, so the objective never rises; repair stops at a pass
// with no move. The same repair from the seed's own trees is the control: rounding gains only what it adds to that.

const double kWire = 1e-4; // per edge: shorter trees win ties; far below one unit of overflow on any route

/// A pick: one tree for every net.
struct Pick {
  std::vector<std::vector<int>> tree; ///< tree of each net: its edges
};

double regionOverflow(const Graph &G, const std::vector<double> &load) {
  double o = 0;
  for (size_t e = 0; e < G.edges.size(); ++e) {
    o += std::max(0.0, load[e] - G.edges[e].cap);
  }
  return o;
}

/// What a repair did (statistics).
struct RepairStats {
  double before = 0, after = 0; ///< overflow in the region before and after
  int passes = 0; ///< passes over the nets
  size_t moves = 0; ///< moves: how often a net took another tree
  size_t wire = 0; ///< wire: region edges over all nets' trees, after
};

// The marginal overflow of putting a net of demand d on each edge, given the load without it, plus kWire per edge.
void marginalLengths(const Graph &G, const std::vector<double> &load, double d, std::vector<double> &len) {
  for (size_t e = 0; e < G.edges.size(); ++e) {
    len[e] = std::max(0.0, load[e] + d - G.edges[e].cap) - std::max(0.0, load[e] - G.edges[e].cap) + kWire;
  }
}

// A new tree for a net under len -- exact Steiner for up to `exact` pin nodes, else the shortest-path heuristic (with
// --big dual, boundLargeNet's tree) -- with its edges sorted.
void freshTree(const Graph &G, const NetTerms &n, const std::vector<double> &len, int exact, Scratch &s, Graph &vb,
               std::vector<int> &fresh) {
  const Graph &V = viewOf(G, n, vb);
  if (static_cast<int>(n.terms.size()) <= exact) {
    dreyfusWagner(V, len, n.terms, s, &fresh);
  } else if (n.dualTree) {
    boundLargeNet(V, len, n.terms, exact, s, fresh);
  } else {
    shortestPathTree(V, len, n.terms, s, fresh);
  }
  std::sort(fresh.begin(), fresh.end());
}

/// Best-response descent over one pick: each net on an over-capacity edge, one at a time, moves to the cheapest of its
/// master trees, its current tree and a new tree under the marginal overflow.
class Repairer {
 public:
  /// A repairer starting from pick p, with the load of its trees on every edge.
  Repairer(const Graph &G, const std::vector<NetTerms> &nets, const std::vector<std::vector<std::vector<int>>> &trees,
           int exact, const Pick &p)
      : G(G), nets(nets), trees(trees), exact(exact), load(G.edges.size(), 0.0), len(G.edges.size()) {
    for (size_t k = 0; k < nets.size(); ++k) {
      for (int e : p.tree[k]) {
        load[e] += nets[k].demand;
      }
    }
  }
  /// Net k's turn: moves it to its best tree; false when it stays.
  bool turn(size_t k, Pick &p);
  /// The region's overflow under the current load.
  double overflow() const { return regionOverflow(G, load); }

 private:
  const Graph &G;
  const std::vector<NetTerms> &nets;
  const std::vector<std::vector<std::vector<int>>> &trees;
  const int exact;
  std::vector<double> load, len;
  Scratch s;
  Graph vb;
  std::vector<int> fresh;
};

// Net k's turn: false when none of its edges is over capacity or no tree beats its current one, else it moved.
bool Repairer::turn(size_t k, Pick &p) {
  const double d = nets[k].demand;
  bool hot = false;
  for (int e : p.tree[k]) {
    hot = hot || load[e] > G.edges[e].cap + 1e-9;
  }
  if (!hot) {
    return false; // no edge of its tree is over capacity: no move can lower the objective
  }
  for (int e : p.tree[k]) {
    load[e] -= d;
  }
  marginalLengths(G, load, d, len);
  double best = treeCost(p.tree[k], len);
  const std::vector<int> *pick = nullptr;
  for (const auto &t : trees[k]) {
    double c = treeCost(t, len);
    if (c < best - 1e-7) {
      best = c;
      pick = &t;
    }
  }
  freshTree(G, nets[k], len, exact, s, vb, fresh);
  bool useFresh = treeCost(fresh, len) < best - 1e-7;
  if (useFresh || pick) {
    p.tree[k] = useFresh ? fresh : *pick;
  }
  for (int e : p.tree[k]) {
    load[e] += d;
  }
  return useFresh || pick;
}

RepairStats repair(const Graph &G, const std::vector<NetTerms> &nets, const std::vector<std::vector<std::vector<int>>> &trees,
                   int exact, int maxPasses, Pick &p) {
  Repairer rp(G, nets, trees, exact, p);
  RepairStats rs;
  rs.before = rp.overflow();
  for (int pass = 0; pass < maxPasses; ++pass) {
    size_t moved = 0;
    for (size_t k = 0; k < nets.size(); ++k) {
      moved += rp.turn(k, p);
    }
    rs.passes = pass + 1;
    rs.moves += moved;
    if (moved == 0) {
      break;
    }
  }
  rs.after = rp.overflow();
  for (const auto &t : p.tree) {
    rs.wire += t.size();
  }
  return rs;
}

/// The place a draw u in [0, 1) falls at among the weights.
size_t drawByWeight(const std::vector<double> &w, double u) {
  double tot = 0;
  for (double x : w) {
    tot += x;
  }
  double r = u * tot;
  size_t j = 0;
  for (; j + 1 < w.size() && r >= w[j]; ++j) {
    r -= w[j];
  }
  return j;
}

/// Adds a tree's demand to the load of each of its edges.
void addTreeLoad(const std::vector<int> &tree, double demand, std::vector<double> &load) {
  for (int e : tree) {
    load[e] += demand;
  }
}

// Sample s (1, 2, ...): one tree per net drawn by weight, its own generator, so a sample is the same at any thread
// count. Sample 0 is each net's heaviest tree.
Pick sampleMix(const Result &res, size_t K, int s) {
  Pick p;
  p.tree.resize(K);
  std::mt19937_64 rng(0x9E3779B97F4A7C15ULL * static_cast<unsigned long long>(s + 1));
  std::uniform_real_distribution<double> u(0.0, 1.0);
  for (size_t k = 0; k < K; ++k) {
    const auto &w = res.weight[k];
    if (w.empty()) {
      continue;
    }
    const size_t j = s == 0 ? std::max_element(w.begin(), w.end()) - w.begin() : drawByWeight(w, u(rng));
    p.tree[k] = res.trees[k][j];
  }
  return p;
}

void writePick(const std::string &path, const Region &r, const Graph &G, const std::vector<NetTerms> &nets,
               const Pick &p, const std::string &what) {
  std::ofstream f(path); // the --export header: gr/cg_merge.py reads the region from it
  f << "# cgbound export: region x " << r.x0 << "-" << r.x1 << " y " << r.y0 << "-" << r.y1 << ", " << what << "\n";
  for (size_t k = 0; k < nets.size(); ++k) {
    if (p.tree[k].empty()) {
      continue;
    }
    f << "net " << nets[k].name << " " << p.tree[k].size() << "\n";
    for (int e : p.tree[k]) {
      f << G.edgeXY[e][0] << " " << G.edgeXY[e][1] << " " << (G.edgeXY[e][2] == 0 ? 'H' : 'V') << "\n";
    }
  }
}

/// Part 233, idea #7's exact choice (--mip): one tree per net chosen exactly among candidate trees -- an integer
/// program, min sum_e o_e + kWire x wire, sum_j x_kj = 1 per net, sum_kj d_k [e in S_kj] x_kj - o_e <= c_e, x binary,
/// o >= 0 -- solved by HiGHS's branch and bound from the given start (an incumbent, so the answer is never worse than
/// it). Nets with one candidate are constants. The MIP's dual bound is a bound over these candidates only, not on the
/// window: a tree outside the pool can beat it.
struct MipStats {
  double start = 0, bound = 0, overflow = 0, secs = 0; ///< overflow of the start, the proven bound, the overflow found, and the seconds taken (secs)
  size_t freeNets = 0, cols = 0, rows = 0; ///< nets with a choice (free nets), and the program's columns and rows (cols, rows)
  std::string status; ///< the solver's status, in words
};

using TreeSets = std::vector<std::vector<std::vector<int>>>; // net -> its candidate trees

// The candidates per net for the exact choice: the start's tree first, then each distinct candidate, every tree with
// its edges sorted. A net the start leaves empty has none.
TreeSets mipCandidates(const TreeSets &cand, const Pick &p) {
  TreeSets c(p.tree.size());
  for (size_t k = 0; k < p.tree.size(); ++k) {
    if (p.tree[k].empty()) {
      continue;
    }
    std::vector<int> st = p.tree[k];
    std::sort(st.begin(), st.end());
    c[k].push_back(st);
    for (const auto &t0k : cand[k]) {
      std::vector<int> t = t0k;
      std::sort(t.begin(), t.end());
      if (std::find(c[k].begin(), c[k].end(), t) == c[k].end()) {
        c[k].push_back(std::move(t));
      }
    }
  }
  return c;
}

/// The loads the exact choice starts from: the start's own load, the load of nets with one candidate (constants), and
/// the edges any net with a choice can touch.
struct MipLoads {
  std::vector<double> fixedLoad, startLoad; ///< load per edge: of the nets without a choice (fixed load), and of the starting choice (start load)
  std::vector<char> touched; ///< whether a net with a choice can use the edge (touched)
  size_t freeNets = 0; ///< nets with a choice (free nets)
};

/// Marks every edge of a net's candidate trees as touched.
void markTouched(const std::vector<std::vector<int>> &trees, std::vector<char> &touched) {
  for (const auto &t : trees) {
    for (int e : t) {
      touched[e] = 1;
    }
  }
}

MipLoads mipLoads(const Graph &G, const std::vector<NetTerms> &nets, const TreeSets &c) {
  const size_t E = G.edges.size();
  MipLoads ld;
  ld.fixedLoad.assign(E, 0.0);
  ld.startLoad.assign(E, 0.0);
  ld.touched.assign(E, 0);
  for (size_t k = 0; k < nets.size(); ++k) {
    if (c[k].empty()) {
      continue;
    }
    addTreeLoad(c[k][0], nets[k].demand, ld.startLoad);
    if (c[k].size() == 1) {
      addTreeLoad(c[k][0], nets[k].demand, ld.fixedLoad);
    } else {
      ++ld.freeNets;
      markTouched(c[k], ld.touched);
    }
  }
  return ld;
}

/// The integer program of the exact choice: columns x_kj for the nets with a choice, then o_e for the touched edges.
struct MipModel {
  HighsLp lp; ///< the linear program (lp)
  HighsSolution start; ///< the start: the first solution given to the solver
  std::vector<std::pair<size_t, int>> colOf; ///< what each column is of: its net and that net's candidate
  std::vector<int> netRow, edgeRow; ///< the row of each net and of each edge; -1 if it has none
  int nRows = 0; ///< the number of rows (n rows)
};

// The rows: one per net with a choice (sum x = 1), then one per touched edge (load - o_e <= cap - fixed load).
void mipRows(const Graph &G, const TreeSets &c, const MipLoads &ld, MipModel &m) {
  const size_t E = G.edges.size(), K = c.size();
  m.edgeRow.assign(E, -1);
  m.netRow.assign(K, -1);
  for (size_t k = 0; k < K; ++k) {
    if (c[k].size() > 1) {
      m.netRow[k] = m.nRows++;
    }
  }
  for (size_t e = 0; e < E; ++e) {
    if (ld.touched[e]) {
      m.edgeRow[e] = m.nRows++;
    }
  }
  m.lp.num_row_ = m.nRows;
  m.lp.row_lower_.assign(static_cast<size_t>(m.nRows), -kHighsInf);
  m.lp.row_upper_.assign(static_cast<size_t>(m.nRows), 0.0);
  for (size_t k = 0; k < K; ++k) {
    if (m.netRow[k] >= 0) {
      m.lp.row_lower_[m.netRow[k]] = m.lp.row_upper_[m.netRow[k]] = 1.0;
    }
  }
  double constant = 0;
  for (size_t e = 0; e < E; ++e) {
    if (m.edgeRow[e] >= 0) {
      m.lp.row_upper_[m.edgeRow[e]] = G.edges[e].cap - ld.fixedLoad[e];
    } else {
      constant += std::max(0.0, ld.fixedLoad[e] - G.edges[e].cap);
    }
  }
  m.lp.offset_ = constant;
}

/// A tree's column: chosen or not, its cost a sliver of wire, its entries the net's row and its edges' rows.
void addTreeColumn(const std::vector<int> &tree, double demand, HighsInt netRow, MipModel &m) {
  HighsLp &lp = m.lp;
  lp.col_cost_.push_back(kWire * static_cast<double>(tree.size()));
  lp.col_lower_.push_back(0.0);
  lp.col_upper_.push_back(1.0);
  lp.integrality_.push_back(HighsVarType::kInteger);
  lp.a_matrix_.index_.push_back(netRow);
  lp.a_matrix_.value_.push_back(1.0);
  for (int e : tree) {
    lp.a_matrix_.index_.push_back(m.edgeRow[e]);
    lp.a_matrix_.value_.push_back(demand);
  }
  lp.a_matrix_.start_.push_back(static_cast<HighsInt>(lp.a_matrix_.index_.size()));
}

/// An edge's overflow column: any amount, cost 1 a unit, taken off the edge's row.
void addOverflowColumn(HighsInt edgeRow, HighsLp &lp) {
  lp.col_cost_.push_back(1.0);
  lp.col_lower_.push_back(0.0);
  lp.col_upper_.push_back(kHighsInf);
  lp.integrality_.push_back(HighsVarType::kContinuous);
  lp.a_matrix_.index_.push_back(edgeRow);
  lp.a_matrix_.value_.push_back(-1.0);
  lp.a_matrix_.start_.push_back(static_cast<HighsInt>(lp.a_matrix_.index_.size()));
}

// The columns: x_kj (integer 0..1, cost kWire x wire) for each candidate of each net with a choice, then o_e (cost 1).
// The start solution picks every net's first candidate.
void mipColumns(const Graph &G, const std::vector<NetTerms> &nets, const TreeSets &c, const MipLoads &ld, MipModel &m) {
  HighsLp &lp = m.lp;
  lp.a_matrix_.format_ = MatrixFormat::kColwise;
  lp.a_matrix_.start_.assign(1, 0); // HighsSparseMatrix starts with start_ = {0}: one more push_back would shift every column
  for (size_t k = 0; k < nets.size(); ++k) {
    if (m.netRow[k] < 0) {
      continue;
    }
    for (size_t j = 0; j < c[k].size(); ++j) {
      addTreeColumn(c[k][j], nets[k].demand, m.netRow[k], m);
      m.start.col_value.push_back(j == 0 ? 1.0 : 0.0);
      m.colOf.emplace_back(k, static_cast<int>(j));
    }
  }
  for (size_t e = 0; e < G.edges.size(); ++e) {
    if (m.edgeRow[e] < 0) {
      continue;
    }
    addOverflowColumn(m.edgeRow[e], lp);
    m.start.col_value.push_back(std::max(0.0, ld.startLoad[e] - G.edges[e].cap));
  }
  lp.num_col_ = static_cast<HighsInt>(lp.col_cost_.size());
  lp.a_matrix_.num_col_ = lp.num_col_;
  lp.a_matrix_.num_row_ = m.nRows;
}

/// Takes each net's tree with the highest value in the solution.
void takeChosenTrees(const std::vector<double> &value, const MipModel &m, const TreeSets &c, Pick &out) {
  std::vector<double> best(out.tree.size(), -1.0);
  for (size_t i = 0; i < m.colOf.size(); ++i) {
    auto [k, j] = m.colOf[i];
    if (value[i] > best[k]) {
      best[k] = value[i];
      out.tree[k] = c[k][static_cast<size_t>(j)];
    }
  }
}

/// Sets the solver's options: its log, the time limit and how exact the answer must be.
void setMipOptions(Highs &h, double timeLimit, const std::string &logPath) {
  h.setOptionValue("output_flag", !logPath.empty());
  if (!logPath.empty()) {
    h.setOptionValue("log_to_console", false);
    h.setOptionValue("log_file", logPath);
  }
  h.setOptionValue("time_limit", timeLimit);
  h.setOptionValue("mip_rel_gap", 0.0);
  h.setOptionValue("mip_abs_gap", kWire / 2);
}

// Solves the model by branch and bound from its start; the chosen trees go into out. False when HiGHS refuses it.
bool solveMip(MipModel &m, const TreeSets &c, double timeLimit, const std::string &logPath, MipStats &ms, Pick &out) {
  const size_t nx = m.colOf.size();
  Highs h;
  setMipOptions(h, timeLimit, logPath);
  if (h.passModel(std::move(m.lp)) == HighsStatus::kError) {
    std::cerr << "mip: HiGHS refused the model\n";
    ms.status = "model refused";
    ms.overflow = ms.start;
    return false;
  }
  h.setSolution(m.start);
  h.run();
  ms.status = h.modelStatusToString(h.getModelStatus());
  ms.bound = h.getInfo().mip_dual_bound;
  const HighsSolution &sol = h.getSolution();
  if (sol.value_valid && sol.col_value.size() >= nx) {
    takeChosenTrees(sol.col_value, m, c, out);
  }
  return true;
}

/// Every edge's load under a choice of trees.
std::vector<double> pickLoad(const Graph &G, const std::vector<NetTerms> &nets, const Pick &p) {
  std::vector<double> load(G.edges.size(), 0.0);
  for (size_t k = 0; k < nets.size(); ++k) {
    addTreeLoad(p.tree[k], nets[k].demand, load);
  }
  return load;
}

MipStats mipChoose(const Graph &G, const std::vector<NetTerms> &nets,
                   const std::vector<std::vector<std::vector<int>>> &cand, double timeLimit, const std::string &logPath,
                   Pick &p) {
  auto t0 = std::chrono::steady_clock::now();
  TreeSets c = mipCandidates(cand, p);
  MipLoads ld = mipLoads(G, nets, c);
  MipStats ms;
  ms.freeNets = ld.freeNets;
  ms.start = regionOverflow(G, ld.startLoad);
  MipModel m;
  mipRows(G, c, ld, m);
  mipColumns(G, nets, c, ld, m);
  ms.cols = m.colOf.size();
  ms.rows = static_cast<size_t>(m.nRows);
  Pick out = p;
  if (ms.cols > 0) {
    if (!solveMip(m, c, timeLimit, logPath, ms, out)) {
      return ms;
    }
  } else {
    ms.status = "no free net";
  }
  ms.overflow = regionOverflow(G, pickLoad(G, nets, out));
  if (ms.overflow <= ms.start + 1e-9) { // the incumbent guards this already; never hand back a worse choice
    p = std::move(out);
  } else {
    ms.overflow = ms.start;
  }
  ms.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return ms;
}

/// Part 233, the piecewise exact choice (--lns): a large-neighbourhood search over the window. Each piece starts at an
/// over-capacity edge (largest overflow first) and gathers nets breadth first -- the nets whose current tree crosses
/// the edge, then the full or over-capacity edges those trees use, and so on -- up to N nets; those nets choose
/// exactly among their candidate trees plus a fresh tree under the current marginal costs (mipChoose, the current
/// choice as the incumbent, every other net fixed). A piece is kept only if it lowers overflow + kWire x wire, so the
/// objective never rises. Passes repeat over the over-capacity edges until one gains nothing or time runs out.
struct LnsStats {
  double start = 0, end = 0, secs = 0; ///< the objective at the start and at the end, and the seconds taken (secs)
  int pieces = 0, improved = 0, passes = 0; ///< pieces tried, pieces that improved the objective, and passes made
};

/// The piecewise exact choice as a run: the load of the current pick, the pieces, the statistics.
class Lns {
 public:
  /// A large-neighbourhood search (Lns) over the candidate trees cand, starting from pick p.
  Lns(const Graph &G, const std::vector<NetTerms> &nets, const TreeSets &cand, int exact, double timeLimit,
      size_t pieceNets, double pieceTime, Pick &p, bool trace)
      : G(G), nets(nets), cand(cand), exact(exact), timeLimit(timeLimit), pieceNets(pieceNets), pieceTime(pieceTime),
        p(p), trace(trace), load(G.edges.size(), 0.0), len(G.edges.size()) {}
  /// Runs passes over the over-capacity edges until one gains nothing or time runs out.
  LnsStats run();

 private:
  double elapsed() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
  void reload();
  std::vector<int> overCapacityEdges() const;
  std::vector<int> gatherPiece(int seedEdge) const;
  void queueFullEdges(int k, std::vector<char> &seenE, std::vector<int> &queue) const; ///< adds a net's full edges to the queue
  TreeSets pieceCandidates(const std::vector<int> &piece, size_t &trees);
  bool runPiece(int seedEdge);

  std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
  const Graph &G;
  const std::vector<NetTerms> &nets;
  const TreeSets &cand;
  const int exact;
  const double timeLimit;
  const size_t pieceNets;
  const double pieceTime;
  Pick &p;
  const bool trace;
  std::vector<double> load, len;
  LnsStats ls;
  Scratch sc;
  Graph vb;
  std::vector<int> fresh;
};

// The load of every edge under the current pick.
void Lns::reload() {
  std::fill(load.begin(), load.end(), 0.0);
  for (size_t k = 0; k < nets.size(); ++k) {
    for (int e : p.tree[k]) {
      load[e] += nets[k].demand;
    }
  }
}

// The over-capacity edges, largest overflow first.
std::vector<int> Lns::overCapacityEdges() const {
  std::vector<int> seeds;
  for (size_t e = 0; e < G.edges.size(); ++e) {
    if (load[e] > G.edges[e].cap + 1e-9) {
      seeds.push_back(static_cast<int>(e));
    }
  }
  std::stable_sort(seeds.begin(), seeds.end(),
                   [&](int a, int b) { return load[a] - G.edges[a].cap > load[b] - G.edges[b].cap; });
  return seeds;
}

/// The nets whose tree uses each edge.
std::vector<std::vector<int>> netsByEdge(const Pick &p, size_t nEdges) {
  std::vector<std::vector<int>> onEdge(nEdges);
  for (size_t k = 0; k < p.tree.size(); ++k) {
    for (int e : p.tree[k]) {
      onEdge[e].push_back(static_cast<int>(k));
    }
  }
  return onEdge;
}

/// The full or over-capacity edges of net k's tree that were not seen before, added to the queue.
void Lns::queueFullEdges(int k, std::vector<char> &seenE, std::vector<int> &queue) const {
  for (int e : p.tree[k]) {
    if (!seenE[e] && load[e] >= G.edges[e].cap - 1e-9) {
      seenE[e] = 1;
      queue.push_back(e);
    }
  }
}

// The nets of the piece around seedEdge, breadth first: the nets whose tree crosses the edge, then the full or
// over-capacity edges those trees use, and so on, up to pieceNets nets.
std::vector<int> Lns::gatherPiece(int seedEdge) const {
  const size_t E = G.edges.size(), K = nets.size();
  const std::vector<std::vector<int>> onEdge = netsByEdge(p, E);
  std::vector<char> seenE(E, 0), inPiece(K, 0);
  std::vector<int> piece, queue{seedEdge};
  seenE[seedEdge] = 1;
  for (size_t qi = 0; qi < queue.size() && piece.size() < pieceNets; ++qi) {
    for (int k : onEdge[queue[qi]]) {
      if (inPiece[k] || piece.size() >= pieceNets) {
        continue;
      }
      inPiece[k] = 1;
      piece.push_back(k);
      queueFullEdges(k, seenE, queue);
    }
  }
  return piece;
}

// The candidates of a piece's nets: their pool trees plus a fresh tree under the current marginal costs; trees counts
// them.
TreeSets Lns::pieceCandidates(const std::vector<int> &piece, size_t &trees) {
  TreeSets c2(nets.size());
  for (int k : piece) {
    c2[k] = cand[k];
    const double d = nets[k].demand;
    for (int e : p.tree[k]) {
      load[e] -= d;
    }
    marginalLengths(G, load, d, len);
    for (int e : p.tree[k]) {
      load[e] += d;
    }
    freshTree(G, nets[k], len, exact, sc, vb, fresh);
    c2[k].push_back(fresh);
    trees += c2[k].size();
  }
  return c2;
}

// One piece: its nets choose exactly among their candidates. True when it lowered the overflow.
bool Lns::runPiece(int seedEdge) {
  std::vector<int> piece = gatherPiece(seedEdge);
  size_t trees = 0;
  TreeSets c2 = pieceCandidates(piece, trees);
  const double before = regionOverflow(G, load);
  MipStats ms = mipChoose(G, nets, c2, std::min(pieceTime, std::max(1.0, timeLimit - elapsed())), "", p);
  reload();
  const double after = regionOverflow(G, load);
  ++ls.pieces;
  const bool improved = after < before - 1e-9;
  if (improved) {
    ++ls.improved;
  }
  if (trace) {
    std::cerr << "lns pass " << ls.passes << " piece " << ls.pieces << ": seed edge " << seedEdge << ", "
              << piece.size() << " nets (" << ms.freeNets << " with a choice), " << trees << " trees: " << before
              << " -> " << after << ", " << ms.status << ", " << ms.secs << " s, at " << elapsed() << " s\n";
  }
  return improved;
}

// Passes over the over-capacity edges until one gains nothing or time runs out.
LnsStats Lns::run() {
  reload();
  ls.start = regionOverflow(G, load);
  bool timeUp = false;
  while (!timeUp) {
    ++ls.passes;
    bool gained = false;
    for (int seedEdge : overCapacityEdges()) {
      if (elapsed() >= timeLimit) {
        timeUp = true;
        break;
      }
      if (load[seedEdge] <= G.edges[seedEdge].cap + 1e-9) {
        continue; // an earlier piece cleared it
      }
      if (runPiece(seedEdge)) {
        gained = true;
      }
    }
    if (!gained) {
      break;
    }
  }
  ls.end = regionOverflow(G, load);
  ls.secs = elapsed();
  return ls;
}

LnsStats lnsChoose(const Graph &G, const std::vector<NetTerms> &nets,
                   const std::vector<std::vector<std::vector<int>>> &cand, int exact, double timeLimit,
                   size_t pieceNets, double pieceTime, Pick &p, bool trace) {
  Lns lns(G, nets, cand, exact, timeLimit, pieceNets, pieceTime, p, trace);
  return lns.run();
}

} // namespace
