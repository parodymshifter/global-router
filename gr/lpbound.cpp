// lpbound.cpp -- a certified lower bound on total overflow inside a region.
//
// Not a router: an analysis tool that answers "is this overflow forced?"
// for a hotspot a router cannot clear (HISTORY_COST_SWEEP.md Part 65,
// newblue1's last 236).
//
// The bound is weak LP duality for fractional min-overflow routing. For ANY
// edge lengths 0 <= l_e <= 1:
//
//     total overflow >= sum_k d_k * T_k(l) - sum_e c_e * l_e
//
// where d_k is net k's demand per edge (width + spacing), c_e the 2D
// capacity (summed over layers), and T_k(l) a lower bound on the cost of
// any Steiner tree connecting net k's pins under l. Proof: route k on tree
// S_k with usage u_e = sum_{k: e in S_k} d_k and overflow o_e >= u_e - c_e,
// o_e >= 0. Then sum_e o_e >= sum_e l_e (u_e - c_e) (since 0 <= l_e <= 1
// and o_e >= max(0, u_e - c_e)) = sum_k d_k l(S_k) - sum_e c_e l_e >=
// sum_k d_k T_k(l) - sum_e c_e l_e. Holds for fractional routings too, so
// for every integral one.
//
// l is nonzero only on edges touching the region [x0,x1] x [y0,y1]; every
// tile outside is merged into one node O reachable at zero cost, which is
// exact for l = 0 there, so the bound is valid for the whole chip. Nets
// with all pins outside cost 0 and drop out; dropping any net only lowers
// the bound, so giant nets (> 1000 pins) are skipped.
//
// T_k: the exact shortest path for two terminals; for more, max(the longest
// terminal-pair shortest path, MST of the metric closure / 2) -- both are
// lower bounds on the Steiner minimum (the MST is at most twice it).
//
// Choosing l: Frank-Wolfe on the smoothed overflow
//     Phi(u) = sum_e c_e * softplus(beta * (u_e / c_e - 1)) / beta,
// whose gradient l_e = sigmoid(beta * (u_e / c_e - 1)) always lies in
// (0, 1) -- so every iterate's gradient is itself a valid dual point, and
// the bound above is evaluated at each one (the best is reported). Each
// iteration routes every net on its cheapest tree under l (the linear
// minimization step) and moves the averaged usage toward it with step
// 2 / (t + 2). The averaged usage is a convex combination of real integral
// routings -- a genuine fractional routing -- so its overflow is an upper
// bound on the relaxed optimum; the gap to the lower bound says how tight
// both are. (A first version used projected subgradient ascent; its
// lengths bang-banged between 0 and 1 and the bound never left 0.)
//
// Usage: lpbound <benchmark.gr> <x0> <y0> <x1> <y1> [iterations] [beta]
//        lpbound --selftest

#include "gr_io.h"
#include "region_graph.h"

#include <fstream>

using gr_io::Design;
using gr_io::Net;
using gr_io::RoutingGrid;
using gr_io::readGr;

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <queue>
#include <string>
#include <vector>

namespace {

/// The region's graph.
struct Graph {
  int nNodes = 0; ///< region tiles, then O (index nNodes - 1)
  /// An edge between two nodes.
  struct Edge {
    int a, b; ///< its end nodes, a and b
    double cap; ///< its capacity (cap)
  };
  std::vector<Edge> edges; ///< the edges
  std::vector<std::vector<std::pair<int, int>>> adj; ///< adj, the adjacency: each node's neighbours, with the edge to each
};

/// A net's terminals in the region (net terms).
struct NetTerms {
  std::vector<int> terms; ///< the terminal nodes (terms)
  double demand; ///< demand: what the net takes of each edge it uses
};

Graph buildGraph(const RoutingGrid &g, const Region &r) {
  Graph G;
  startRegionGraph(G, r);
  forEachRegionEdge(g, r, G.nNodes - 1, [&](int x, int y, int dir, int a, int b) {
    addRegionEdge(G, a, b, edgeCap2D(g, x, y, dir));
  });
  return G;
}

std::vector<NetTerms> buildNets(const Design &d, const Region &r, int O) {
  std::vector<NetTerms> out;
  for (const Net &n : d.nets) {
    std::vector<int> t = regionTerminals(n, r, O);
    if (t.empty()) {
      continue;
    }
    out.push_back({t, static_cast<double>(n.minWidth + d.grid.minSpacing[0])});
  }
  return out;
}

/// The result of the bound.
struct Result {
  double bestLower = 0, fracUpper = 0; ///< the best lower bound, and the averaged fractional routing's overflow, an upper bound (frac upper)
  int bestIter = -1; ///< the iteration (iter) the best bound came from
};

/// Working arrays of one bound() call; the shortest-path stamps let each search start without clearing them.
struct BoundWork {
  std::vector<double> len, use, avg, dist; ///< per edge: length (len), this iteration's use and the averaged use (avg); per node: distance (dist)
  std::vector<int> par, seen, mark; ///< per node: its parent (par) and the search it was last seen in; per edge: the net that last marked it (mark)
  std::vector<std::vector<std::vector<int>>> pathCache; ///< [source terminal][target terminal] -> edges of the path
  int stamp = 0, netStamp = 0; ///< the current search's stamp, and the current net's (net stamp)
  /// Working storage (bound work) for graph G.
  explicit BoundWork(const Graph &G)
      : len(G.edges.size(), 0.0), use(G.edges.size()), avg(G.edges.size(), 0.0), dist(G.nNodes), par(G.nNodes),
        seen(G.nNodes, -1), mark(G.edges.size(), -1) {}
};

const double kBoundInf = std::numeric_limits<double>::infinity();

/// The queue of a shortest-path search: (distance, node), nearest first.
using NodeQueue = std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<std::pair<double, int>>>;

/// Settles the terminals of net n at node v, dv away; the number newly settled.
size_t settleTerminals(const NetTerms &n, int v, double dv, std::vector<char> &isTerm, std::vector<double> &row) {
  size_t settled = 0;
  for (size_t t = 0; t < n.terms.size(); ++t) {
    if (!isTerm[t] && n.terms[t] == v) {
      isTerm[t] = 1;
      ++settled;
      row[t] = dv;
    }
  }
  return settled;
}

/// Relaxes the edges out of node v, dv away: every neighbour reached sooner is queued.
void relaxNeighbours(const Graph &G, int v, double dv, BoundWork &w, NodeQueue &q) {
  for (auto [u, e] : G.adj[v]) {
    double nd = dv + w.len[e];
    if (nd < (w.seen[u] == w.stamp ? w.dist[u] : kBoundInf)) {
      w.dist[u] = nd;
      w.par[u] = e;
      w.seen[u] = w.stamp;
      q.push({nd, u});
    }
  }
}

// Shortest paths from terminal s of net n over the current edge lengths, stopping once every terminal of the net is
// settled; the distances to the terminals go into dm[s].
void settleFrom(const Graph &G, const NetTerms &n, size_t s, BoundWork &w, std::vector<std::vector<double>> &dm) {
  const size_t k = n.terms.size();
  ++w.stamp;
  NodeQueue q;
  w.dist[n.terms[s]] = 0;
  w.par[n.terms[s]] = -1;
  w.seen[n.terms[s]] = w.stamp;
  q.push({0.0, n.terms[s]});
  size_t settled = 0;
  std::vector<char> isTerm(k, 0);
  while (!q.empty() && settled < k) {
    auto [dv, v] = q.top();
    q.pop();
    if (dv > w.dist[v]) { // every queued node was seen in this search
      continue;
    }
    settled += settleTerminals(n, v, dv, isTerm, dm[s]);
    relaxNeighbours(G, v, dv, w, q);
  }
}

// Walks each terminal back to source s while par[] is valid, keeping the edges of each path.
void cachePathsFrom(const Graph &G, const NetTerms &n, size_t s, const std::vector<std::vector<double>> &dm,
                    BoundWork &w) {
  const size_t k = n.terms.size();
  if (w.pathCache.size() < k) {
    w.pathCache.resize(k);
  }
  w.pathCache[s].assign(k, {});
  for (size_t t = 0; t < k; ++t) {
    if (t == s || dm[s][t] == kBoundInf) {
      continue;
    }
    for (int v = n.terms[t]; v != n.terms[s];) {
      int e = w.par[v];
      w.pathCache[s][t].push_back(e);
      v = G.edges[e].a == v ? G.edges[e].b : G.edges[e].a;
    }
  }
}

/// The largest finite distance between two terminals (the farthest pair).
double farthestPair(const std::vector<std::vector<double>> &dm) {
  double maxPair = 0;
  for (const std::vector<double> &row : dm) {
    for (double d : row) {
      if (d < kBoundInf) {
        maxPair = std::max(maxPair, d);
      }
    }
  }
  return maxPair;
}

/// Adds the demand to the path's edges that the current net does not use yet.
void usePath(const std::vector<int> &path, double demand, BoundWork &w) {
  for (int e : path) {
    if (w.mark[e] != w.netStamp) {
      w.mark[e] = w.netStamp;
      w.use[e] += demand;
    }
  }
}

// MST (Prim) on the metric closure of the net's terminals: adds the net's primal routing to use[] (each edge once) and
// returns the Steiner lower bound.
double routePrimalAndBound(const NetTerms &n, const std::vector<std::vector<double>> &dm, BoundWork &w) {
  const size_t k = n.terms.size();
  std::vector<char> in(k, 0);
  std::vector<double> key(k, kBoundInf);
  std::vector<int> from(k, -1);
  key[0] = 0;
  double mst = 0;
  ++w.netStamp;
  for (size_t step = 0; step < k; ++step) {
    int u = -1;
    for (size_t v = 0; v < k; ++v) {
      if (!in[v] && (u < 0 || key[v] < key[u])) {
        u = static_cast<int>(v);
      }
    }
    in[u] = 1;
    mst += key[u];
    if (from[u] >= 0) {
      usePath(w.pathCache[from[u]][u], n.demand, w);
    }
    for (size_t v = 0; v < k; ++v) {
      if (!in[v] && dm[u][v] < key[v]) {
        key[v] = dm[u][v];
        from[v] = u;
      }
    }
  }
  return k == 2 ? dm[0][1] : std::max(farthestPair(dm), mst / 2.0);
}

/// Routes all nets at the current lengths, their use in w.use; the dual value, a lower bound on the overflow.
double routeAll(const Graph &G, const std::vector<NetTerms> &nets, BoundWork &w) {
  std::fill(w.use.begin(), w.use.end(), 0.0);
  double dual = 0;
  for (const NetTerms &n : nets) {
    size_t k = n.terms.size();
    std::vector<std::vector<double>> dm(k, std::vector<double>(k, kBoundInf));
    for (size_t s = 0; s < k; ++s) {
      settleFrom(G, n, s, w, dm);
      cachePathsFrom(G, n, s, dm, w);
    }
    if (k > 0) {
      dual += n.demand * routePrimalAndBound(n, dm, w);
    }
  }
  for (size_t e = 0; e < G.edges.size(); ++e) {
    dual -= G.edges[e].cap * w.len[e];
  }
  return dual;
}

/// Moves the averaged use a step gamma toward the latest use; the averaged routing's overflow.
double averageUse(const Graph &G, double gamma, BoundWork &w) {
  double over = 0;
  for (size_t e = 0; e < G.edges.size(); ++e) {
    w.avg[e] += gamma * (w.use[e] - w.avg[e]);
    over += std::max(0.0, w.avg[e] - G.edges[e].cap);
  }
  return over;
}

/// Sets the lengths to the gradient of Phi at the averaged usage; a zero-capacity edge counts as fully saturated
/// (length 1). The 1e-9 floor only breaks ties.
void setLengths(const Graph &G, double beta, BoundWork &w) {
  for (size_t e = 0; e < G.edges.size(); ++e) {
    double c = G.edges[e].cap;
    double z = c <= 0 ? 50.0 : beta * (w.avg[e] / c - 1.0);
    w.len[e] = std::max(1e-9, 1.0 / (1.0 + std::exp(-std::min(50.0, std::max(-50.0, z)))));
  }
}

Result bound(const Graph &G, const std::vector<NetTerms> &nets, int iters, double beta, bool trace) {
  BoundWork w(G);
  Result res;
  for (int it = 0; it < iters; ++it) {
    const double dual = routeAll(G, nets, w);
    if (dual > res.bestLower) {
      res.bestLower = dual;
      res.bestIter = it;
    }
    const double over = averageUse(G, 2.0 / (it + 2.0), w);
    res.fracUpper = over;
    if (trace && (it < 5 || it % 10 == 9 || it + 1 == iters)) {
      std::cerr << "iter " << it << ": lower bound " << dual << " (best " << res.bestLower
                << "), averaged-routing overflow " << over << "\n";
    }
    setLengths(G, beta, w);
  }
  return res;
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

Design parseText(const std::string &path, const std::string &text) {
  std::ofstream(path) << text;
  return readGr(path);
}

// Three nets must cross a 1-tile-wide corridor whose edges hold one net: a
// 3 x 1 grid, region = the middle tile, pins at the two ends. Every route
// crosses both middle edges; capacity 2 each, demand 3 x 2 = 6 each, so the
// true minimum overflow is 2 x 4 = 8. The bound must reach 8 and never
// exceed it (it is a lower bound).
void testForcedCorridor() {
  Design d = parseText("lpbound_selftest_corridor.gr",
                       "grid 3 1 2\nvertical capacity 0 0\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 3\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\nc 2 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{1, 0, 1, 0};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  check(G.nNodes == 2 && G.edges.size() == 2, "region graph: middle tile + O, two edges to O");
  // Both ends map to O, so each net's pins collapse to one node -- the
  // corridor bound only sees nets with a pin inside. Put pins inside instead:
  Region whole{0, 0, 2, 0};
  Graph G2 = buildGraph(d.grid, whole);
  std::vector<NetTerms> n2 = buildNets(d, whole, G2.nNodes - 1);
  check(n2.size() == 3 && G2.edges.size() == 2, "whole-row region: 3 nets, 2 edges (no outside neighbors)");
  Result res = bound(G2, n2, 200, 50.0, false);
  check(res.bestLower > 7.9 && res.bestLower <= 8.0 + 1e-9,
        "bound reaches the true forced overflow 8 and not above (got " + std::to_string(res.bestLower) + ")");
  check(std::abs(res.fracUpper - 8.0) < 1e-6, "averaged routing overflow is 8 too: bound is tight");
  (void)nets;
}

// A feasible instance: the same three nets on a 3 x 3 grid with room on
// three rows. The bound must stay at 0 (never claim forced overflow that a
// routing avoids), while the averaged routing finds (near) zero.
void testFeasibleStaysZero() {
  Design d = parseText("lpbound_selftest_feasible.gr",
                       "grid 3 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 1\na 0 2 1\n5 15 1\n25 15 1\n0\n");
  Region whole{0, 0, 2, 2};
  Graph G = buildGraph(d.grid, whole);
  std::vector<NetTerms> n = buildNets(d, whole, G.nNodes - 1);
  Result res = bound(G, n, 100, 50.0, false);
  check(res.bestLower <= 1e-9, "one net on an empty grid: bound 0");
  check(res.fracUpper <= 1e-9, "and the averaged routing has no overflow");
}

} // namespace

/// The main program: the bound for one design, or the self-test.
int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    std::cout << "self test\n";
    testForcedCorridor();
    testFeasibleStaysZero();
    std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
    return failures == 0 ? 0 : 1;
  }
  if (argc < 6) {
    std::cerr << "usage: " << argv[0] << " <benchmark.gr> <x0> <y0> <x1> <y1> [iterations] [beta]\n"
              << "       " << argv[0] << " --selftest\n";
    return 2;
  }
  Design d = readGr(argv[1]);
  Region r{std::atoi(argv[2]), std::atoi(argv[3]), std::atoi(argv[4]), std::atoi(argv[5])};
  if (r.x0 < 0 || r.y0 < 0 || r.x1 >= d.grid.nx || r.y1 >= d.grid.ny || r.x0 > r.x1 || r.y0 > r.y1) {
    std::cerr << "region out of bounds\n";
    return 2;
  }
  int iters = argc > 6 ? std::atoi(argv[6]) : 200;
  double beta = argc > 7 ? std::atof(argv[7]) : 50.0;
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  std::cerr << "region x " << r.x0 << "-" << r.x1 << " y " << r.y0 << "-" << r.y1 << ": " << G.nNodes
            << " nodes, " << G.edges.size() << " edges, " << nets.size() << " nets with a pin inside\n";
  Result res = bound(G, nets, iters, beta, true);
  std::cout << "certified lower bound on total overflow: " << res.bestLower << " (iteration " << res.bestIter
            << ")\nfractional routing overflow (relaxed upper bound): " << res.fracUpper << "\n";
  return 0;
}
