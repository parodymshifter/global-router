// cgbound.cpp -- a certified lower bound on total overflow around a hotspot, from the exact fractional relaxation.
//
// Not a router: an analysis tool (HISTORY_COST_SWEEP.md Part 213) that answers "how much of this overflow is
// forced?" more tightly than gr/cutbound.cpp (the cut condition) and gr/lpbound.cpp (the same duality bound as
// here, but at Frank-Wolfe lengths and with MST/2 Steiner bounds -- too weak to certify anything on newblue1,
// Part 65).
//
// The bound (weak LP duality for fractional min-overflow Steiner packing, as in lpbound.cpp): for ANY edge lengths
// 0 <= l_e <= 1,
//
//     total overflow >= sum_k d_k * T_k(l) - sum_e c_e * l_e,
//
// with d_k net k's demand per edge (minimum width + spacing), c_e the 2D capacity (summed over layers) and T_k(l) a
// lower bound on the cost under l of any Steiner tree joining net k's pins. Region tiles are kept, every tile
// outside merges into one node O reachable at zero cost (so the bound holds for the whole chip: a real routing
// projects onto a connected subgraph of this graph, with no more usage on any kept edge). Real (3D) overflow >= 2D
// overflow >= this. Nets above 1000 pins are left out (ISPD 2008 exempts them; dropping nets only lowers the bound).
//
// What is new here:
//   * the lengths are the optimal duals of the fractional problem itself, solved exactly by column generation: a
//     master LP (HiGHS, in memory) over generated trees per net -- min sum_e o_e, sum_j lambda_kj = 1 per net,
//     sum_kj d_k [e in S_kj] lambda_kj - o_e <= c_e per edge -- whose capacity-row duals give l, and whose value is
//     the overflow of a genuine fractional routing (an upper bound on the relaxed optimum);
//   * T_k is an exact Steiner tree (Dreyfus-Wagner, on the region graph) for nets with up to --exact pin nodes, the
//     same tree is the priced column, so pricing is exact for those nets; for larger nets T_k is the exact Steiner
//     tree of a subset of --exact of their pin nodes (still a valid lower bound: a tree joining all pins joins the
//     subset) and the column is the shortest-path heuristic tree.
// When no net has a cheaper tree than its columns and every net is priced exactly, the bound equals the master
// value: the fractional optimum, certified.
//
// Dependency: the HiGHS C++ library (MIT licence; Homebrew `highs`, /opt/homebrew), allowed by CLAUDE.md's
// conventions for tools that need it -- this file only; no router links it. Build:
//   g++ -std=c++17 -O2 -Wall -Wextra -pthread -isystem /opt/homebrew/include/highs -o cgbound cgbound.cpp \
//       -L/opt/homebrew/lib -lhighs -Wl,-rpath,/opt/homebrew/lib
//
// Usage: cgbound <benchmark.gr> <x0> <y0> <x1> <y1> [--rounds N] [--time S] [--exact K] [--threads T]
//                [--solver ipm|simplex] [--seed ROUTE] [--export FILE] [--smooth A] [--age N]
//                [--sample N --sample-out PREFIX] [--repair-passes P] [--fix-outside 0|1]
//                [--mip SECONDS [--mip-pool mix|all]] [--lns SECONDS [--lns-nets N] [--lns-piece-time S]]
//                (Part 233, the piecewise exact choice: --lns frees N nets at a time around an over-capacity edge and
//                 chooses their trees exactly, every other net fixed, keeping only pieces that gain; after --mip if
//                 both are given; the answer also goes to PREFIX.mip);
//                (Part 233, idea #7's exact choice: --mip chooses one tree per net exactly among the mix's trees (or
//                 with --mip-pool all, every tree in the last master) and every start's repaired tree, by HiGHS
//                 branch and bound from the best start, then repairs once more; PREFIX.mip, log PREFIX.mip.log);
//                (Part 233, idea #7: after the last master, N trees-per-net samples drawn by weight plus each net's
//                 heaviest tree, each repaired by best-response descent, against the seed's own trees repaired the
//                 same way; PREFIX.sample = the best rounded start, PREFIX.base = the repaired seed);
//                (Part 224, stabilized column generation, both off by default: --smooth A prices at
//                 A x the best-bound lengths + (1 - A) x the master's, Wentges smoothing, re-pricing at the master's
//                 lengths when that finds nothing; --age N drops trees unused in N consecutive master solves);
//                (--export: each net's heaviest tree in the last master, for gr/cg_merge.py;
//                 --seed: start the master from a route file's trees;
//                ipm, the default: interior point without crossover -- each master solve
//                from scratch, but central duals; simplex warm-starts but its vertex duals swing, and on newblue7
//                its fourth solve took 38 minutes)
//        cgbound --selftest

#include "gr_io.h"

#include "Highs.h"

#include <algorithm>
#include <cerrno>
#include <array>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <queue>
#include <random>
#include <string>
#include <cstdio>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <vector>

using namespace gr_io;

namespace {

const double kInf = std::numeric_limits<double>::infinity();
const double kEps = 1e-11; // tie-break length on every edge: no zero-length cycles; corrected out of the bound

struct Region {
  int x0, y0, x1, y1;
};

struct Graph {
  int nNodes = 0; // region tiles, then O (index nNodes - 1)
  struct Edge {
    int a, b;
    double cap;
  };
  std::vector<Edge> edges;
  std::vector<std::vector<std::pair<int, int>>> adj; // node -> (neighbor, edge)
  int w = 0;                                          // region width (for node coordinates)
  std::unordered_map<long long, int> gridEdge;        // (x, y, dir) of a chip edge -> its region edge (--seed)
  std::vector<std::array<int, 3>> edgeXY;             // region edge -> (x, y, dir) of its chip edge (--export)
  std::vector<std::vector<std::pair<int, int>>> adjIn; // Part 233: adj without O's edges (--fix-outside views)
  static long long key(int x, int y, int dir) { return (static_cast<long long>(y) << 32) | (x << 1) | dir; }
};

struct NetTerms {
  std::vector<int> terms; // distinct nodes, sorted
  double demand;
  std::string name;
  // Part 233, --fix-outside: the net's outside wire is held fixed. Each connected piece of it that reaches the
  // region is node G.nNodes + c of the net's own view of the graph (viewOf), joined to the region only through the
  // chip edges the seed crosses there: cross = (region edge, piece c). Empty in the default (one free O) model.
  std::vector<std::pair<int, int>> cross;
  int nComp = 0;
  bool fixedOutside = false; // true for every net under --fix-outside, even one with no outside piece
};

int nodeOf(const Region &r, int x, int y, int outside) {
  if (x < r.x0 || x > r.x1 || y < r.y0 || y > r.y1) {
    return outside;
  }
  return (y - r.y0) * (r.x1 - r.x0 + 1) + (x - r.x0);
}

Graph buildGraph(const RoutingGrid &g, const Region &r) {
  Graph G;
  int w = r.x1 - r.x0 + 1, h = r.y1 - r.y0 + 1;
  G.w = w;
  G.nNodes = w * h + 1;
  int O = G.nNodes - 1;
  G.adj.assign(G.nNodes, {});
  auto add = [&](int a, int b, double cap) {
    int e = static_cast<int>(G.edges.size());
    G.edges.push_back({a, b, cap});
    G.adj[a].push_back({b, e});
    G.adj[b].push_back({a, e});
  };
  auto hcap2d = [&](int x, int y) {
    double c = 0;
    for (int l = 0; l < g.nLayers; ++l) {
      c += std::max(0, g.hcap[g.hIndex(x, y, l)]);
    }
    return c;
  };
  auto vcap2d = [&](int x, int y) {
    double c = 0;
    for (int l = 0; l < g.nLayers; ++l) {
      c += std::max(0, g.vcap[g.vIndex(x, y, l)]);
    }
    return c;
  };
  for (int y = std::max(0, r.y0 - 1); y <= std::min(g.ny - 1, r.y1 + 1); ++y) {
    for (int x = std::max(0, r.x0 - 1); x + 1 < g.nx && x <= r.x1; ++x) {
      int a = nodeOf(r, x, y, O), b = nodeOf(r, x + 1, y, O);
      if (a == O && b == O) {
        continue;
      }
      G.gridEdge[Graph::key(x, y, 0)] = static_cast<int>(G.edges.size());
      G.edgeXY.push_back({x, y, 0});
      add(a, b, hcap2d(x, y));
    }
  }
  for (int y = std::max(0, r.y0 - 1); y + 1 < g.ny && y <= r.y1; ++y) {
    for (int x = std::max(0, r.x0 - 1); x <= std::min(g.nx - 1, r.x1 + 1); ++x) {
      int a = nodeOf(r, x, y, O), b = nodeOf(r, x, y + 1, O);
      if (a == O && b == O) {
        continue;
      }
      G.gridEdge[Graph::key(x, y, 1)] = static_cast<int>(G.edges.size());
      G.edgeXY.push_back({x, y, 1});
      add(a, b, vcap2d(x, y));
    }
  }
  return G;
}

std::vector<NetTerms> buildNets(const Design &d, const Region &r, int O) {
  int sp = d.grid.minSpacing[0];
  for (int l = 1; l < d.grid.nLayers; ++l) {
    sp = std::min(sp, d.grid.minSpacing[l]);
  }
  std::vector<NetTerms> out;
  for (const Net &n : d.nets) {
    if (n.pins.size() > 1000) {
      continue;
    }
    std::vector<int> t;
    for (const Pin &p : n.pins) {
      t.push_back(nodeOf(r, p.x, p.y, O));
    }
    std::sort(t.begin(), t.end());
    t.erase(std::unique(t.begin(), t.end()), t.end());
    if (t.size() < 2) {
      continue;
    }
    NetTerms nt;
    nt.terms = t;
    nt.demand = static_cast<double>(n.minWidth + sp);
    nt.name = n.name;
    out.push_back(std::move(nt));
  }
  return out;
}

// --seed: a route file's nets projected onto the region graph (their wire edges with at least one end in the
// region; vias and outside wire dropped), one starting column per net -- a real routing projects to a connected
// subgraph holding the net's nodes, so each is a valid column and the master starts at that routing's overflow
// instead of at shortest trees piled into the hotspot (newblue3: 150922 after round 0, still 95960 after 22).
// Returns per net (index into nets) its edges; nets the file lacks get none. A .gz file is read through gzip -dc.
std::vector<std::vector<int>> readSeed(const std::string &path, const RoutingGrid &g, const Graph &G,
                                       const std::vector<NetTerms> &nets, size_t &found) {
  std::unordered_map<std::string, size_t> byName;
  for (size_t k = 0; k < nets.size(); ++k) {
    byName[nets[k].name] = k;
  }
  std::vector<std::vector<int>> out(nets.size());
  bool gz = path.size() > 3 && path.compare(path.size() - 3, 3, ".gz") == 0;
  FILE *f = gz ? popen(("gzip -dc '" + path + "'").c_str(), "r") : std::fopen(path.c_str(), "r");
  if (!f) {
    std::cerr << "cannot read " << path << "\n";
    std::exit(2);
  }
  found = 0;
  long cur = -1;
  char buf[512];
  while (std::fgets(buf, sizeof buf, f)) {
    if (buf[0] == '!') {
      cur = -1;
      continue;
    }
    if (buf[0] == '(') {
      if (cur < 0) {
        continue;
      }
      long long x1, y1, l1, x2, y2, l2;
      if (std::sscanf(buf, "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6 || l1 != l2) {
        continue;
      }
      int a = g.colOf(x1), b = g.rowOf(y1), c = g.colOf(x2), e = g.rowOf(y2);
      if (b == e) {
        for (int x = std::min(a, c); x < std::max(a, c); ++x) {
          auto it = G.gridEdge.find(Graph::key(x, b, 0));
          if (it != G.gridEdge.end()) {
            out[cur].push_back(it->second);
          }
        }
      } else if (a == c) {
        for (int y = std::min(b, e); y < std::max(b, e); ++y) {
          auto it = G.gridEdge.find(Graph::key(a, y, 1));
          if (it != G.gridEdge.end()) {
            out[cur].push_back(it->second);
          }
        }
      }
      continue;
    }
    std::istringstream hs(buf);
    std::string name;
    hs >> name;
    auto it = byName.find(name);
    cur = it == byName.end() ? -1 : static_cast<long>(it->second);
    if (cur >= 0) {
      ++found;
    }
  }
  if (gz) {
    pclose(f);
  } else {
    std::fclose(f);
  }
  for (auto &v : out) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
  }
  return out;
}

// Per-thread scratch for the Steiner solvers.

// Part 233: net k's graph. In the default model, G itself. Under --fix-outside, the region tiles without O, plus
// one node per piece of the net's fixed outside wire, each joined by the chip edges the seed crosses there (same
// edge indices as G, so lengths and loads stay per chip edge). buf is the caller's scratch graph.
const Graph &viewOf(const Graph &G, const NetTerms &n, Graph &buf) {
  if (!n.fixedOutside) {
    return G;
  }
  const int O = G.nNodes - 1;
  buf.w = G.w;
  buf.nNodes = G.nNodes + n.nComp;
  buf.edges = G.edges;
  buf.adj.resize(static_cast<size_t>(buf.nNodes));
  for (int v = 0; v < G.nNodes; ++v) {
    buf.adj[v] = G.adjIn[v];
  }
  for (int v = G.nNodes; v < buf.nNodes; ++v) {
    buf.adj[v].clear();
  }
  for (auto [e, c] : n.cross) {
    int in = G.edges[e].a == O ? G.edges[e].b : G.edges[e].a, node = G.nNodes + c;
    buf.edges[e].a = in;
    buf.edges[e].b = node;
    buf.adj[in].push_back({node, e});
    buf.adj[node].push_back({in, e});
  }
  return buf;
}

// Part 233, --fix-outside: nets and starting trees from a route file with its outside wire held fixed. Per net that
// has wire in the region: its region edges (one end or both inside) are its seed tree; its wire with both ends
// outside is split into connected pieces; the pieces that reach a region edge become its outside nodes, and those
// holding a pin are terminals beside its inside pin tiles. A net left with fewer than two terminals (wire that only
// passes through, or a detour out and back) keeps its region wire as fixed background load (bg, per region edge).
struct Fixed {
  std::vector<NetTerms> nets;
  std::vector<std::vector<int>> seed;
  std::vector<double> bg;
  size_t touched = 0, background = 0, pieces = 0;
};

Fixed readFixed(const std::string &path, const Design &d, const Region &r, const Graph &G) {
  const RoutingGrid &g = d.grid;
  const int O = G.nNodes - 1;
  int sp = g.minSpacing[0];
  for (int l = 1; l < g.nLayers; ++l) {
    sp = std::min(sp, g.minSpacing[l]);
  }
  std::unordered_map<std::string, size_t> byName;
  for (size_t i = 0; i < d.nets.size(); ++i) {
    byName[d.nets[i].name] = i;
  }
  Fixed out;
  out.bg.assign(G.edges.size(), 0.0);
  bool gz = path.size() > 3 && path.compare(path.size() - 3, 3, ".gz") == 0;
  FILE *f = gz ? popen(("gzip -dc '" + path + "'").c_str(), "r") : std::fopen(path.c_str(), "r");
  if (!f) {
    std::cerr << "cannot read " << path << "\n";
    std::exit(2);
  }
  auto inside = [&](int x, int y) { return x >= r.x0 && x <= r.x1 && y >= r.y0 && y <= r.y1; };
  auto tkey = [](int x, int y) { return (static_cast<long long>(y) << 32) | static_cast<unsigned>(x); };
  long cur = -1;
  std::vector<std::array<int, 3>> wire; // (dir, x, y) of each 2D wire edge of the current net
  auto finish = [&]() {
    if (cur < 0) {
      return;
    }
    const Net &net = d.nets[static_cast<size_t>(cur)];
    cur = -1;
    if (net.pins.size() > 1000) {
      return;
    }
    std::sort(wire.begin(), wire.end());
    wire.erase(std::unique(wire.begin(), wire.end()), wire.end());
    std::vector<int> reg;
    std::unordered_map<long long, int> uf; // outside tile -> union-find index
    std::vector<int> par;
    auto id = [&](int x, int y) {
      auto [it, fresh] = uf.emplace(tkey(x, y), static_cast<int>(par.size()));
      if (fresh) {
        par.push_back(it->second);
      }
      return it->second;
    };
    std::function<int(int)> root = [&](int a) { return par[a] == a ? a : par[a] = root(par[a]); };
    for (const auto &w : wire) {
      int x2 = w[1] + (w[0] == 0), y2 = w[2] + (w[0] == 1);
      auto it = G.gridEdge.find(Graph::key(w[1], w[2], w[0]));
      if (it != G.gridEdge.end()) {
        reg.push_back(it->second);
        continue;
      }
      if (!inside(w[1], w[2]) && !inside(x2, y2)) {
        int a = root(id(w[1], w[2])), b = root(id(x2, y2));
        par[a] = b;
      }
    }
    wire.clear();
    if (reg.empty()) {
      return;
    }
    ++out.touched;
    std::sort(reg.begin(), reg.end());
    NetTerms nt;
    nt.name = net.name;
    nt.demand = static_cast<double>(net.minWidth + sp);
    std::unordered_map<int, int> comp; // union-find root -> outside node index
    for (int e : reg) {
      if (G.edges[e].a != O && G.edges[e].b != O) {
        continue;
      }
      const auto &xy = G.edgeXY[e];
      int ox = xy[0], oy = xy[1];
      if (inside(ox, oy)) { // the tile across the region's border is the other end
        ox += xy[2] == 0;
        oy += xy[2] == 1;
      }
      int c = comp.emplace(root(id(ox, oy)), static_cast<int>(comp.size())).first->second;
      nt.cross.push_back({e, c});
    }
    nt.nComp = static_cast<int>(comp.size());
    std::vector<int> t;
    for (const Pin &p : net.pins) {
      if (inside(p.x, p.y)) {
        t.push_back(nodeOf(r, p.x, p.y, O));
        continue;
      }
      auto u = uf.find(tkey(p.x, p.y));
      if (u == uf.end()) {
        continue;
      }
      auto c = comp.find(root(u->second));
      if (c != comp.end()) {
        t.push_back(G.nNodes + c->second);
      }
    }
    std::sort(t.begin(), t.end());
    t.erase(std::unique(t.begin(), t.end()), t.end());
    if (t.size() < 2) {
      for (int e : reg) {
        out.bg[e] += nt.demand;
      }
      ++out.background;
      return;
    }
    nt.terms = t;
    nt.fixedOutside = true;
    out.pieces += comp.size();
    out.nets.push_back(std::move(nt));
    out.seed.push_back(reg);
  };
  char buf[512];
  while (std::fgets(buf, sizeof buf, f)) {
    if (buf[0] == '!') {
      finish();
      continue;
    }
    if (buf[0] == '(') {
      if (cur < 0) {
        continue;
      }
      long long x1, y1, l1, x2, y2, l2;
      if (std::sscanf(buf, "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6 || l1 != l2) {
        continue;
      }
      int a = g.colOf(x1), b = g.rowOf(y1), c = g.colOf(x2), e = g.rowOf(y2);
      if (b == e) {
        for (int x = std::min(a, c); x < std::max(a, c); ++x) {
          wire.push_back({0, x, b});
        }
      } else if (a == c) {
        for (int y = std::min(b, e); y < std::max(b, e); ++y) {
          wire.push_back({1, a, y});
        }
      }
      continue;
    }
    finish();
    std::istringstream hs(buf);
    std::string name;
    hs >> name;
    auto it = byName.find(name);
    cur = it == byName.end() ? -1 : static_cast<long>(it->second);
  }
  finish();
  if (gz) {
    pclose(f);
  } else {
    std::fclose(f);
  }
  return out;
}

struct Scratch {
  std::vector<double> dp;
  std::vector<int> back;
  std::vector<double> dist;
  std::vector<int> par;
  std::vector<char> inTree;
};

const int kBase = INT_MIN;

// Dreyfus-Wagner: the exact minimum Steiner tree joining terms under len (every len > 0). Returns its cost; if
// tree is non-null, its edges.
double dreyfusWagner(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms, Scratch &s,
                     std::vector<int> *tree) {
  const int n = G.nNodes;
  const int q = static_cast<int>(terms.size()) - 1; // terms[0] is the root
  if (q <= 0) {
    return 0;
  }
  const int full = (1 << q) - 1;
  s.dp.assign(static_cast<size_t>(full + 1) * n, kInf);
  s.back.assign(static_cast<size_t>(full + 1) * n, kBase);
  using QE = std::pair<double, int>;
  for (int S = 1; S <= full; ++S) {
    double *dS = &s.dp[static_cast<size_t>(S) * n];
    int *bS = &s.back[static_cast<size_t>(S) * n];
    if ((S & (S - 1)) == 0) {
      int i = __builtin_ctz(S);
      dS[terms[i + 1]] = 0;
      bS[terms[i + 1]] = kBase;
    } else {
      int low = S & -S;
      for (int A = (S - 1) & S; A > 0; A = (A - 1) & S) {
        if (!(A & low)) {
          continue;
        }
        const double *dA = &s.dp[static_cast<size_t>(A) * n];
        const double *dB = &s.dp[static_cast<size_t>(S ^ A) * n];
        for (int v = 0; v < n; ++v) {
          double val = dA[v] + dB[v];
          if (val < dS[v]) {
            dS[v] = val;
            bS[v] = -A;
          }
        }
      }
    }
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
    for (int v = 0; v < n; ++v) {
      if (dS[v] < kInf) {
        pq.push({dS[v], v});
      }
    }
    while (!pq.empty()) {
      auto [dv, v] = pq.top();
      pq.pop();
      if (dv > dS[v]) {
        continue;
      }
      for (auto [u, e] : G.adj[v]) {
        double nd = dv + len[e];
        if (nd < dS[u]) {
          dS[u] = nd;
          bS[u] = e;
          pq.push({nd, u});
        }
      }
    }
  }
  double best = s.dp[static_cast<size_t>(full) * n + terms[0]];
  if (tree) {
    tree->clear();
    std::vector<std::pair<int, int>> stack{{full, terms[0]}};
    while (!stack.empty()) {
      auto [S, v] = stack.back();
      stack.pop_back();
      for (;;) {
        int b = s.back[static_cast<size_t>(S) * n + v];
        if (b == kBase) {
          break;
        }
        if (b >= 0) {
          tree->push_back(b);
          v = G.edges[b].a == v ? G.edges[b].b : G.edges[b].a;
          continue;
        }
        int A = -b;
        stack.push_back({A, v});
        stack.push_back({S ^ A, v});
        break;
      }
    }
    std::sort(tree->begin(), tree->end());
    tree->erase(std::unique(tree->begin(), tree->end()), tree->end());
  }
  return best;
}

// The shortest-path heuristic: grow a tree from terms[0], each time joining the nearest unjoined terminal by a
// shortest path from the whole tree. Returns its edges.
void shortestPathTree(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms, Scratch &s,
                      std::vector<int> &tree) {
  const int n = G.nNodes;
  tree.clear();
  s.inTree.assign(n, 0);
  s.dist.assign(n, kInf);
  s.par.assign(n, -1);
  std::vector<char> isTerm(n, 0);
  for (int t : terms) {
    isTerm[t] = 1;
  }
  s.inTree[terms[0]] = 1;
  size_t joined = 1;
  using QE = std::pair<double, int>;
  while (joined < terms.size()) {
    std::fill(s.dist.begin(), s.dist.end(), kInf);
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
    for (int v = 0; v < n; ++v) {
      if (s.inTree[v]) {
        s.dist[v] = 0;
        s.par[v] = -1;
        pq.push({0.0, v});
      }
    }
    int hit = -1;
    while (!pq.empty()) {
      auto [dv, v] = pq.top();
      pq.pop();
      if (dv > s.dist[v]) {
        continue;
      }
      if (isTerm[v] && !s.inTree[v]) {
        hit = v;
        break;
      }
      for (auto [u, e] : G.adj[v]) {
        double nd = dv + len[e];
        if (nd < s.dist[u]) {
          s.dist[u] = nd;
          s.par[u] = e;
          pq.push({nd, u});
        }
      }
    }
    if (hit < 0) {
      break; // disconnected region graph (cannot happen: every node reaches O or a neighbour)
    }
    for (int v = hit; !s.inTree[v];) {
      int e = s.par[v];
      tree.push_back(e);
      s.inTree[v] = 1;
      if (isTerm[v]) {
        ++joined;
      }
      v = G.edges[e].a == v ? G.edges[e].b : G.edges[e].a;
    }
  }
  std::sort(tree.begin(), tree.end());
  tree.erase(std::unique(tree.begin(), tree.end()), tree.end());
}

// A subset of `k` terminals for a net's lower bound: O first if present, then farthest-point by tile distance.
std::vector<int> spreadSubset(const Graph &G, const std::vector<int> &terms, int k) {
  const int O = G.nNodes - 1;
  std::vector<int> pick;
  std::vector<int> rest;
  for (int t : terms) {
    (t == O ? pick : rest).push_back(t);
  }
  auto dist = [&](int a, int b) {
    return std::abs(a % G.w - b % G.w) + std::abs(a / G.w - b / G.w);
  };
  if (pick.empty() && !rest.empty()) {
    pick.push_back(rest[0]);
    rest.erase(rest.begin());
  }
  while (static_cast<int>(pick.size()) < k && !rest.empty()) {
    size_t bi = 0;
    int bd = -1;
    for (size_t i = 0; i < rest.size(); ++i) {
      int dmin = INT_MAX;
      for (int p : pick) {
        if (p != O) {
          dmin = std::min(dmin, dist(p, rest[i]));
        }
      }
      if (dmin == INT_MAX) {
        dmin = 0;
      }
      if (dmin > bd) {
        bd = dmin;
        bi = i;
      }
    }
    pick.push_back(rest[bi]);
    rest.erase(rest.begin() + static_cast<long>(bi));
  }
  return pick;
}

struct Settings {
  int rounds = 200;
  double timeLimit = 36000;
  int exact = 7;
  int threads = 8;
  bool trace = true;
  double gapTol = 0.5; // stop once the certificate is this close to the fractional routing
  bool ipm = true; // interior point without crossover: central duals, which stabilize column generation
  // Part 224 (stabilized column generation, both off by default):
  // smooth (Wentges): price at A * l_best + (1 - A) * l_master, l_best the lengths of the best bound so far; a
  // smoothed round that finds no cheaper tree is priced again at the master's own lengths (a mispricing), so the
  // stopping rule is unchanged. The bound is valid at any lengths, so this changes only how fast it rises.
  double smooth = 0;
  // age N: a tree whose weight stayed below 1e-5 in N consecutive master solves leaves the master (a net's
  // heaviest tree never does); pricing can bring it back. Keeps the master -- and each solve -- small. 0 = off;
  // 1 and 2 are refused (they cycle).
  int age = 0;
};

struct Result {
  double lower = 0;    // best certified lower bound
  double master = kInf; // last master value (fractional routing overflow)
  int rounds = 0;
  bool converged = false; // no cheaper column for any net
  bool allExact = false;  // every net priced exactly (then lower == master at convergence)
  std::vector<std::vector<int>> heaviest; // per net, the edges of its heaviest column in the last solved master
  std::vector<std::vector<std::vector<int>>> trees; // Part 233: per net, its trees above 1e-6 in the last solved master
  std::vector<std::vector<double>> weight;          // Part 233: and their weights
  std::vector<std::vector<std::vector<int>>> pool;  // Part 233: per net, every tree in the last solved master (--mip)
  long long aged = 0;      // Part 224: trees removed by --age
  int mispriced = 0;       // Part 224: smoothed rounds re-priced at the master's lengths
};

Result solve(const Graph &G, const std::vector<NetTerms> &nets, const Settings &st,
             const std::vector<std::vector<int>> *seed = nullptr) {
  auto t0 = std::chrono::steady_clock::now();
  const size_t E = G.edges.size(), K = nets.size();
  Result res;
  res.allExact = std::all_of(nets.begin(), nets.end(),
                             [&](const NetTerms &n) { return static_cast<int>(n.terms.size()) <= st.exact; });
  Highs h;
  h.setOptionValue("output_flag", false);
  if (st.ipm) {
    h.setOptionValue("solver", "ipm");
    h.setOptionValue("run_crossover", "off");
  } else {
    h.setOptionValue("threads", 1);
  }
  std::vector<int> edgeRow(E, -1);
  int nRows = 0, nCols = 0;
  // convexity rows
  for (size_t k = 0; k < K; ++k) {
    h.addRow(1.0, 1.0, 0, nullptr, nullptr);
    ++nRows;
  }
  std::vector<std::vector<std::vector<int>>> cols(K); // net -> its columns' edges
  std::vector<std::vector<int>> colIndex(K);          // net -> its columns' HiGHS indices
  std::vector<std::vector<int>> colAge(K);            // Part 224: net -> its columns' rounds at zero weight
  res.heaviest.assign(K, {});
  res.trees.assign(K, {});
  res.weight.assign(K, {});
  res.pool.assign(K, {});
  auto ensureRow = [&](int e) {
    if (edgeRow[e] >= 0) {
      return;
    }
    h.addCol(1.0, 0.0, kHighsInf, 0, nullptr, nullptr); // o_e
    HighsInt oc = nCols++;
    double m1 = -1.0;
    h.addRow(-kHighsInf, G.edges[e].cap, 1, &oc, &m1);
    edgeRow[e] = nRows++;
  };
  auto addColumn = [&](size_t k, const std::vector<int> &tree) {
    for (int e : tree) {
      ensureRow(e);
    }
    std::vector<HighsInt> idx{static_cast<HighsInt>(k)};
    std::vector<double> val{1.0};
    for (int e : tree) {
      idx.push_back(edgeRow[e]);
      val.push_back(nets[k].demand);
    }
    h.addCol(0.0, 0.0, kHighsInf, static_cast<HighsInt>(idx.size()), idx.data(), val.data());
    colIndex[k].push_back(nCols);
    colAge[k].push_back(0);
    ++nCols;
    cols[k].push_back(tree);
  };
  // initial columns: shortest-path trees under unit lengths
  {
    std::vector<double> unit(E, 1.0);
    std::vector<std::vector<int>> init(K);
    std::atomic<size_t> next{0};
    auto work = [&]() {
      Scratch s;
      Graph vb;
      for (size_t k; (k = next++) < K;) {
        shortestPathTree(viewOf(G, nets[k], vb), unit, nets[k].terms, s, init[k]);
      }
    };
    std::vector<std::thread> th;
    for (int i = 0; i < st.threads; ++i) {
      th.emplace_back(work);
    }
    for (auto &t : th) {
      t.join();
    }
    for (size_t k = 0; k < K; ++k) {
      addColumn(k, init[k]);
    }
    if (seed) {
      for (size_t k = 0; k < K; ++k) {
        if (!(*seed)[k].empty() && (*seed)[k] != init[k]) {
          addColumn(k, (*seed)[k]);
        }
      }
    }
  }
  std::vector<double> len(E), lenEps(E), lenSm(E), lenBest; // lenBest: Part 224, --smooth's stability centre
  std::vector<double> lb(K);
  std::vector<std::vector<int>> cand(K);
  std::vector<char> better(K);
  for (int r = 0; r < st.rounds; ++r) {
    h.run();
    if (st.ipm && h.getModelStatus() != HighsModelStatus::kOptimal) {
      // Interior point stopped short (newblue3 round 2: status Unknown, a wrong objective): re-solve this round
      // with simplex, then go back to interior point.
      h.setOptionValue("solver", "simplex");
      h.run();
      h.setOptionValue("solver", "ipm");
    }
    const HighsSolution &sol = h.getSolution();
    if (h.getModelStatus() != HighsModelStatus::kOptimal) {
      std::cerr << "master LP not solved (status " << static_cast<int>(h.getModelStatus()) << "); stopping\n";
      break;
    }
    res.master = h.getInfo().objective_function_value;
    for (size_t k = 0; k < K; ++k) { // --export: the heaviest column per net in this (the last solved) master
      size_t bj = 0;
      for (size_t j = 1; j < colIndex[k].size(); ++j) {
        if (sol.col_value[colIndex[k][j]] > sol.col_value[colIndex[k][bj]]) {
          bj = j;
        }
      }
      res.heaviest[k] = cols[k][bj];
      res.pool[k] = cols[k]; // Part 233: the whole pool, for --mip all
      res.trees[k].clear(); // Part 233: the mix, for --sample
      res.weight[k].clear();
      for (size_t j = 0; j < colIndex[k].size(); ++j) {
        if (sol.col_value[colIndex[k][j]] > 1e-6) {
          res.trees[k].push_back(cols[k][j]);
          res.weight[k].push_back(sol.col_value[colIndex[k][j]]);
        }
      }
    }
    const std::string status = h.modelStatusToString(h.getModelStatus());
    const long long ipmIters = h.getInfo().ipm_iteration_count;
    for (size_t e = 0; e < E; ++e) {
      len[e] = edgeRow[e] >= 0 ? std::min(1.0, std::max(0.0, -sol.row_dual[edgeRow[e]])) : 0.0;
    }
    // Part 224, --age: count each tree's rounds at (near) zero weight and drop the old ones (never a net's heaviest)
    size_t agedNow = 0;
    if (st.age > 0) {
      std::vector<HighsInt> mask(static_cast<size_t>(nCols), 0);
      for (size_t k = 0; k < K; ++k) {
        size_t bj = 0;
        for (size_t j = 1; j < colIndex[k].size(); ++j) {
          if (sol.col_value[colIndex[k][j]] > sol.col_value[colIndex[k][bj]]) {
            bj = j;
          }
        }
        for (size_t j = 0; j < colIndex[k].size(); ++j) {
          colAge[k][j] = sol.col_value[colIndex[k][j]] < 1e-5 ? colAge[k][j] + 1 : 0;
          if (j != bj && colAge[k][j] >= st.age) {
            mask[colIndex[k][j]] = 1;
            ++agedNow;
          }
        }
      }
      if (agedNow > 0) {
        h.deleteCols(mask.data()); // on return mask holds each column's new index, -1 if deleted
        for (size_t k = 0; k < K; ++k) {
          size_t w = 0;
          for (size_t j = 0; j < colIndex[k].size(); ++j) {
            HighsInt ni = mask[colIndex[k][j]];
            if (ni < 0) {
              continue;
            }
            colIndex[k][w] = static_cast<int>(ni);
            colAge[k][w] = colAge[k][j];
            if (w != j) {
              cols[k][w] = std::move(cols[k][j]);
            }
            ++w;
          }
          colIndex[k].resize(w);
          colAge[k].resize(w);
          cols[k].resize(w);
        }
        nCols -= static_cast<int>(agedNow);
        res.aged += static_cast<long long>(agedNow);
      }
    }
    // Pricing at lengths L: exact (or subset) Steiner bound per net, the cheapest new tree, the bound at L.
    double bigSlack = 0; // Part 224: sum over nets above --exact of demand x (heuristic tree - subset bound) at L
    auto price = [&](const std::vector<double> &L) {
      for (size_t e = 0; e < E; ++e) {
        lenEps[e] = L[e] + kEps;
      }
      std::vector<double> slack(K, 0.0);
      std::atomic<size_t> next{0};
      auto work = [&]() {
        Scratch s;
        Graph vb;
        std::vector<int> tree;
        for (size_t k; (k = next++) < K;) {
          const std::vector<int> &T = nets[k].terms;
          const Graph &V = viewOf(G, nets[k], vb);
          double cost;
          if (static_cast<int>(T.size()) <= st.exact) {
            double v = dreyfusWagner(V, lenEps, T, s, &tree);
            lb[k] = std::max(0.0, v - kEps * V.nNodes);
            cost = 0;
            for (int e : tree) {
              cost += L[e];
            }
          } else {
            std::vector<int> sub = spreadSubset(V, T, st.exact);
            double v = dreyfusWagner(V, lenEps, sub, s, nullptr);
            lb[k] = std::max(0.0, v - kEps * V.nNodes);
            shortestPathTree(V, lenEps, T, s, tree);
            cost = 0;
            for (int e : tree) {
              cost += L[e];
            }
            slack[k] = std::max(0.0, cost - lb[k]);
          }
          double cheapest = kInf;
          for (const auto &c : cols[k]) {
            double cc = 0;
            for (int e : c) {
              cc += L[e];
            }
            cheapest = std::min(cheapest, cc);
          }
          better[k] = cost < cheapest - 1e-9;
          if (better[k]) {
            cand[k] = tree;
          }
        }
      };
      std::vector<std::thread> th;
      for (int i = 0; i < st.threads; ++i) {
        th.emplace_back(work);
      }
      for (auto &t : th) {
        t.join();
      }
      double b = 0;
      bigSlack = 0;
      for (size_t k = 0; k < K; ++k) {
        b += nets[k].demand * lb[k];
        bigSlack += nets[k].demand * slack[k];
      }
      for (size_t e = 0; e < E; ++e) {
        b -= G.edges[e].cap * L[e];
      }
      return b;
    };
    const bool smoothed = st.smooth > 0 && !lenBest.empty();
    const std::vector<double> *at = &len;
    if (smoothed) {
      for (size_t e = 0; e < E; ++e) {
        lenSm[e] = st.smooth * lenBest[e] + (1 - st.smooth) * len[e];
      }
      at = &lenSm;
    }
    double bound = price(*at);
    auto keepBest = [&](double b, const std::vector<double> &L) {
      if (b > res.lower || lenBest.empty()) {
        if (b > res.lower) {
          res.lower = b;
        }
        if (st.smooth > 0) {
          lenBest = L;
        }
      }
    };
    keepBest(bound, *at);
    size_t added = 0;
    for (size_t k = 0; k < K; ++k) {
      added += better[k] != 0;
    }
    // Wentges' mispricing test (the push reviewer, 2026-11-29): a smoothed round counts only if one of its trees is
    // also cheaper than its net's columns at the master's own lengths -- such a tree is an improving column for the
    // master. Trees cheaper only at the smoothed lengths cannot move the master, and adding them round after round
    // would spend rounds without progress. So re-price at the master's lengths unless an improving tree was found.
    bool improving = false;
    if (smoothed && added > 0) {
      for (size_t k = 0; k < K && !improving; ++k) {
        if (!better[k]) {
          continue;
        }
        double c = 0, cheapest = kInf;
        for (int e : cand[k]) {
          c += len[e];
        }
        for (const auto &col : cols[k]) {
          double cc = 0;
          for (int e : col) {
            cc += len[e];
          }
          cheapest = std::min(cheapest, cc);
        }
        improving = c < cheapest - 1e-9;
      }
    }
    if (smoothed && !improving) { // mispricing: no improving tree at the smoothed lengths -- price at the master's own
      ++res.mispriced;
      bound = price(len);
      keepBest(bound, len);
      at = &len;
    }
    added = 0;
    for (size_t k = 0; k < K; ++k) {
      if (better[k]) {
        addColumn(k, cand[k]);
        ++added;
      }
    }
    res.rounds = r + 1;
    auto treeCols = [&]() {
      size_t n = 0;
      for (const auto &c : colIndex) {
        n += c.size();
      }
      return n;
    };
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (st.trace) {
      std::cerr << "round " << r << " [" << status << ", " << ipmIters << " ipm iterations]: master (fractional routing) " << res.master
                << ", bound at these lengths "
                << bound << " (best " << res.lower << "), " << added << " new trees, " << nRows - K
                << " edge rows, " << secs << " s"
                << (st.smooth > 0 ? (at == &len ? ", priced at the master's lengths" : ", priced at smoothed lengths")
                                  : "")
                << (st.age > 0 ? ", " + std::to_string(agedNow) + " trees aged out, " +
                                     std::to_string(treeCols()) + " trees in the master"
                               : "")
                << ", large-net slack " << bigSlack << "\n";
    }
    // Converged: no cheaper column anywhere, or the certificate within half a unit of the fractional routing
    // (overflow comes in whole units, so the remaining gap cannot hide one).
    if (added == 0 || res.master - res.lower < st.gapTol) {
      res.converged = true;
      break;
    }
    if (secs > st.timeLimit) {
      break;
    }
  }
  return res;
}

// ---------------------------------------------------------------------------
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

struct Pick {
  std::vector<std::vector<int>> tree; // net -> edges
};

double regionOverflow(const Graph &G, const std::vector<double> &load) {
  double o = 0;
  for (size_t e = 0; e < G.edges.size(); ++e) {
    o += std::max(0.0, load[e] - G.edges[e].cap);
  }
  return o;
}

struct RepairStats {
  double before = 0, after = 0;
  int passes = 0;
  size_t moves = 0;
  size_t wire = 0; // region edges over all nets' trees, after
};

RepairStats repair(const Graph &G, const std::vector<NetTerms> &nets, const std::vector<std::vector<std::vector<int>>> &trees,
                   int exact, int maxPasses, Pick &p) {
  const size_t E = G.edges.size(), K = nets.size();
  std::vector<double> load(E, 0.0), len(E);
  for (size_t k = 0; k < K; ++k) {
    for (int e : p.tree[k]) {
      load[e] += nets[k].demand;
    }
  }
  RepairStats rs;
  rs.before = regionOverflow(G, load);
  Scratch s;
  Graph vb;
  std::vector<int> fresh;
  for (int pass = 0; pass < maxPasses; ++pass) {
    size_t moved = 0;
    for (size_t k = 0; k < K; ++k) {
      const double d = nets[k].demand;
      bool hot = false;
      for (int e : p.tree[k]) {
        hot = hot || load[e] > G.edges[e].cap + 1e-9;
      }
      if (!hot) {
        continue; // no edge of its tree is over capacity: no move can lower the objective
      }
      for (int e : p.tree[k]) {
        load[e] -= d;
      }
      for (size_t e = 0; e < E; ++e) {
        len[e] = std::max(0.0, load[e] + d - G.edges[e].cap) - std::max(0.0, load[e] - G.edges[e].cap) + kWire;
      }
      auto cost = [&](const std::vector<int> &t) {
        double c = 0;
        for (int e : t) {
          c += len[e];
        }
        return c;
      };
      double cur = cost(p.tree[k]), best = cur;
      const std::vector<int> *pick = nullptr;
      for (const auto &t : trees[k]) {
        double c = cost(t);
        if (c < best - 1e-7) {
          best = c;
          pick = &t;
        }
      }
      const Graph &V = viewOf(G, nets[k], vb);
      if (static_cast<int>(nets[k].terms.size()) <= exact) {
        dreyfusWagner(V, len, nets[k].terms, s, &fresh);
      } else {
        shortestPathTree(V, len, nets[k].terms, s, fresh);
      }
      std::sort(fresh.begin(), fresh.end());
      bool useFresh = cost(fresh) < best - 1e-7;
      if (useFresh || pick) {
        p.tree[k] = useFresh ? fresh : *pick;
        ++moved;
      }
      for (int e : p.tree[k]) {
        load[e] += d;
      }
    }
    rs.passes = pass + 1;
    rs.moves += moved;
    if (moved == 0) {
      break;
    }
  }
  rs.after = regionOverflow(G, load);
  for (const auto &t : p.tree) {
    rs.wire += t.size();
  }
  return rs;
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
    size_t j = 0;
    if (s == 0) {
      for (size_t i = 1; i < w.size(); ++i) {
        if (w[i] > w[j]) {
          j = i;
        }
      }
    } else {
      double tot = 0;
      for (double x : w) {
        tot += x;
      }
      double r = u(rng) * tot;
      for (j = 0; j + 1 < w.size() && r >= w[j]; ++j) {
        r -= w[j];
      }
    }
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

// Part 233, idea #7's exact choice (--mip): one tree per net chosen exactly among candidate trees -- an integer
// program, min sum_e o_e + kWire x wire, sum_j x_kj = 1 per net, sum_kj d_k [e in S_kj] x_kj - o_e <= c_e, x binary,
// o >= 0 -- solved by HiGHS's branch and bound from the given start (an incumbent, so the answer is never worse than
// it). Nets with one candidate are constants. The MIP's dual bound is a bound over these candidates only, not on the
// window: a tree outside the pool can beat it.
struct MipStats {
  double start = 0, bound = 0, overflow = 0, secs = 0;
  size_t freeNets = 0, cols = 0, rows = 0;
  std::string status;
};

MipStats mipChoose(const Graph &G, const std::vector<NetTerms> &nets,
                   const std::vector<std::vector<std::vector<int>>> &cand, double timeLimit, const std::string &logPath,
                   Pick &p) {
  auto t0 = std::chrono::steady_clock::now();
  const size_t E = G.edges.size(), K = nets.size();
  // candidates per net, edges sorted, duplicates dropped; the start's tree is always one of them
  std::vector<std::vector<std::vector<int>>> c(K);
  std::vector<int> startJ(K, -1);
  for (size_t k = 0; k < K; ++k) {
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
    startJ[k] = 0;
  }
  std::vector<double> fixedLoad(E, 0.0), startLoad(E, 0.0);
  std::vector<char> touched(E, 0);
  MipStats ms;
  for (size_t k = 0; k < K; ++k) {
    if (c[k].empty()) {
      continue;
    }
    for (int e : c[k][0]) {
      startLoad[e] += nets[k].demand;
    }
    if (c[k].size() == 1) {
      for (int e : c[k][0]) {
        fixedLoad[e] += nets[k].demand;
      }
    } else {
      ++ms.freeNets;
      for (const auto &t : c[k]) {
        for (int e : t) {
          touched[e] = 1;
        }
      }
    }
  }
  ms.start = regionOverflow(G, startLoad);
  // columns: x_kj for free nets, then o_e for touched edges; rows: one per free net, then one per touched edge
  std::vector<int> edgeRow(E, -1);
  HighsLp lp;
  int nRows = 0;
  std::vector<std::pair<size_t, int>> colOf; // column -> (net, candidate)
  std::vector<int> netRow(K, -1);
  for (size_t k = 0; k < K; ++k) {
    if (c[k].size() > 1) {
      netRow[k] = nRows++;
    }
  }
  for (size_t e = 0; e < E; ++e) {
    if (touched[e]) {
      edgeRow[e] = nRows++;
    }
  }
  lp.num_row_ = nRows;
  lp.row_lower_.assign(static_cast<size_t>(nRows), -kHighsInf);
  lp.row_upper_.assign(static_cast<size_t>(nRows), 0.0);
  for (size_t k = 0; k < K; ++k) {
    if (netRow[k] >= 0) {
      lp.row_lower_[netRow[k]] = lp.row_upper_[netRow[k]] = 1.0;
    }
  }
  double constant = 0;
  for (size_t e = 0; e < E; ++e) {
    if (edgeRow[e] >= 0) {
      lp.row_upper_[edgeRow[e]] = G.edges[e].cap - fixedLoad[e];
    } else {
      constant += std::max(0.0, fixedLoad[e] - G.edges[e].cap);
    }
  }
  lp.a_matrix_.format_ = MatrixFormat::kColwise;
  lp.a_matrix_.start_.assign(1, 0); // HighsSparseMatrix starts with start_ = {0}: one more push_back would shift every column
  HighsSolution start;
  for (size_t k = 0; k < K; ++k) {
    if (netRow[k] < 0) {
      continue;
    }
    for (size_t j = 0; j < c[k].size(); ++j) {
      lp.col_cost_.push_back(kWire * static_cast<double>(c[k][j].size()));
      lp.col_lower_.push_back(0.0);
      lp.col_upper_.push_back(1.0);
      lp.integrality_.push_back(HighsVarType::kInteger);
      lp.a_matrix_.index_.push_back(netRow[k]);
      lp.a_matrix_.value_.push_back(1.0);
      for (int e : c[k][j]) {
        lp.a_matrix_.index_.push_back(edgeRow[e]);
        lp.a_matrix_.value_.push_back(nets[k].demand);
      }
      lp.a_matrix_.start_.push_back(static_cast<HighsInt>(lp.a_matrix_.index_.size()));
      start.col_value.push_back(static_cast<int>(j) == startJ[k] ? 1.0 : 0.0);
      colOf.emplace_back(k, static_cast<int>(j));
    }
  }
  const size_t nx = colOf.size();
  for (size_t e = 0; e < E; ++e) {
    if (edgeRow[e] < 0) {
      continue;
    }
    lp.col_cost_.push_back(1.0);
    lp.col_lower_.push_back(0.0);
    lp.col_upper_.push_back(kHighsInf);
    lp.integrality_.push_back(HighsVarType::kContinuous);
    lp.a_matrix_.index_.push_back(edgeRow[e]);
    lp.a_matrix_.value_.push_back(-1.0);
    lp.a_matrix_.start_.push_back(static_cast<HighsInt>(lp.a_matrix_.index_.size()));
    start.col_value.push_back(std::max(0.0, startLoad[e] - G.edges[e].cap));
  }
  lp.num_col_ = static_cast<HighsInt>(lp.col_cost_.size());
  lp.a_matrix_.num_col_ = lp.num_col_;
  lp.a_matrix_.num_row_ = nRows;
  lp.offset_ = constant;
  ms.cols = nx;
  ms.rows = static_cast<size_t>(nRows);
  Pick out = p;
  if (nx > 0) {
    Highs h;
    h.setOptionValue("output_flag", !logPath.empty());
    if (!logPath.empty()) {
      h.setOptionValue("log_to_console", false);
      h.setOptionValue("log_file", logPath);
    }
    h.setOptionValue("time_limit", timeLimit);
    h.setOptionValue("mip_rel_gap", 0.0);
    h.setOptionValue("mip_abs_gap", kWire / 2);
    if (h.passModel(std::move(lp)) == HighsStatus::kError) {
      std::cerr << "mip: HiGHS refused the model\n";
      ms.status = "model refused";
      ms.overflow = ms.start;
      return ms;
    }
    h.setSolution(start);
    h.run();
    ms.status = h.modelStatusToString(h.getModelStatus());
    ms.bound = h.getInfo().mip_dual_bound;
    const HighsSolution &sol = h.getSolution();
    if (sol.value_valid && sol.col_value.size() >= nx) {
      std::vector<double> best(K, -1.0);
      for (size_t i = 0; i < nx; ++i) {
        auto [k, j] = colOf[i];
        if (sol.col_value[i] > best[k]) {
          best[k] = sol.col_value[i];
          out.tree[k] = c[k][static_cast<size_t>(j)];
        }
      }
    }
  } else {
    ms.status = "no free net";
  }
  std::vector<double> load(E, 0.0);
  for (size_t k = 0; k < K; ++k) {
    for (int e : out.tree[k]) {
      load[e] += nets[k].demand;
    }
  }
  ms.overflow = regionOverflow(G, load);
  if (ms.overflow <= ms.start + 1e-9) { // the incumbent guards this already; never hand back a worse choice
    p = std::move(out);
  } else {
    ms.overflow = ms.start;
  }
  ms.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  return ms;
}

// Part 233, the piecewise exact choice (--lns): a large-neighbourhood search over the window. Each piece starts at an
// over-capacity edge (largest overflow first) and gathers nets breadth first -- the nets whose current tree crosses
// the edge, then the full or over-capacity edges those trees use, and so on -- up to N nets; those nets choose
// exactly among their candidate trees plus a fresh tree under the current marginal costs (mipChoose, the current
// choice as the incumbent, every other net fixed). A piece is kept only if it lowers overflow + kWire x wire, so the
// objective never rises. Passes repeat over the over-capacity edges until one gains nothing or time runs out.
struct LnsStats {
  double start = 0, end = 0, secs = 0;
  int pieces = 0, improved = 0, passes = 0;
};

LnsStats lnsChoose(const Graph &G, const std::vector<NetTerms> &nets,
                   const std::vector<std::vector<std::vector<int>>> &cand, int exact, double timeLimit,
                   size_t pieceNets, double pieceTime, Pick &p, bool trace) {
  auto t0 = std::chrono::steady_clock::now();
  auto elapsed = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
  const size_t E = G.edges.size(), K = nets.size();
  std::vector<double> load(E, 0.0), len(E);
  auto reload = [&]() {
    std::fill(load.begin(), load.end(), 0.0);
    for (size_t k = 0; k < K; ++k) {
      for (int e : p.tree[k]) {
        load[e] += nets[k].demand;
      }
    }
  };
  reload();
  LnsStats ls;
  ls.start = regionOverflow(G, load);
  Scratch sc;
  Graph vb;
  std::vector<int> fresh;
  bool timeUp = false;
  while (!timeUp) {
    ++ls.passes;
    std::vector<int> seeds;
    for (size_t e = 0; e < E; ++e) {
      if (load[e] > G.edges[e].cap + 1e-9) {
        seeds.push_back(static_cast<int>(e));
      }
    }
    std::stable_sort(seeds.begin(), seeds.end(), [&](int a, int b) {
      return load[a] - G.edges[a].cap > load[b] - G.edges[b].cap;
    });
    bool gained = false;
    for (int seedEdge : seeds) {
      if (elapsed() >= timeLimit) {
        timeUp = true;
        break;
      }
      if (load[seedEdge] <= G.edges[seedEdge].cap + 1e-9) {
        continue; // an earlier piece cleared it
      }
      std::vector<std::vector<int>> onEdge(E);
      for (size_t k = 0; k < K; ++k) {
        for (int e : p.tree[k]) {
          onEdge[e].push_back(static_cast<int>(k));
        }
      }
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
          for (int e2 : p.tree[k]) {
            if (!seenE[e2] && load[e2] >= G.edges[e2].cap - 1e-9) {
              seenE[e2] = 1;
              queue.push_back(e2);
            }
          }
        }
      }
      std::vector<std::vector<std::vector<int>>> c2(K);
      size_t trees = 0;
      for (int k : piece) {
        c2[k] = cand[k];
        const double d = nets[k].demand;
        for (int e : p.tree[k]) {
          load[e] -= d;
        }
        for (size_t e = 0; e < E; ++e) {
          len[e] = std::max(0.0, load[e] + d - G.edges[e].cap) - std::max(0.0, load[e] - G.edges[e].cap) + kWire;
        }
        for (int e : p.tree[k]) {
          load[e] += d;
        }
        const Graph &V = viewOf(G, nets[k], vb);
        if (static_cast<int>(nets[k].terms.size()) <= exact) {
          dreyfusWagner(V, len, nets[k].terms, sc, &fresh);
        } else {
          shortestPathTree(V, len, nets[k].terms, sc, fresh);
        }
        std::sort(fresh.begin(), fresh.end());
        c2[k].push_back(fresh);
        trees += c2[k].size();
      }
      const double before = regionOverflow(G, load);
      MipStats ms = mipChoose(G, nets, c2, std::min(pieceTime, std::max(1.0, timeLimit - elapsed())), "", p);
      reload();
      const double after = regionOverflow(G, load);
      ++ls.pieces;
      if (after < before - 1e-9) {
        ++ls.improved;
        gained = true;
      }
      if (trace) {
        std::cerr << "lns pass " << ls.passes << " piece " << ls.pieces << ": seed edge " << seedEdge << ", "
                  << piece.size() << " nets (" << ms.freeNets << " with a choice), " << trees << " trees: " << before
                  << " -> " << after << ", " << ms.status << ", " << ms.secs << " s, at " << elapsed() << " s\n";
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
  Design d = readGr(path);
  std::remove(path.c_str());
  return d;
}

// Dreyfus-Wagner against brute force (every set of Steiner nodes: the MST of the induced subgraph, if connected)
// on a 3 x 3 grid with assorted lengths.
void testSteinerExact() {
  Graph G;
  G.w = 3;
  G.nNodes = 9;
  G.adj.assign(9, {});
  std::vector<double> len;
  unsigned seed = 7;
  auto rnd = [&]() {
    seed = seed * 1103515245u + 12345u;
    return 0.1 + (seed >> 16) % 100 / 25.0;
  };
  for (int y = 0; y < 3; ++y) {
    for (int x = 0; x < 3; ++x) {
      int v = y * 3 + x;
      if (x + 1 < 3) {
        G.adj[v].push_back({v + 1, static_cast<int>(G.edges.size())});
        G.adj[v + 1].push_back({v, static_cast<int>(G.edges.size())});
        G.edges.push_back({v, v + 1, 1});
        len.push_back(rnd());
      }
      if (y + 1 < 3) {
        G.adj[v].push_back({v + 3, static_cast<int>(G.edges.size())});
        G.adj[v + 3].push_back({v, static_cast<int>(G.edges.size())});
        G.edges.push_back({v, v + 3, 1});
        len.push_back(rnd());
      }
    }
  }
  std::vector<int> terms{0, 2, 6, 8};
  auto brute = [&]() {
    double best = kInf;
    std::vector<int> others{1, 3, 4, 5, 7};
    for (int m = 0; m < 32; ++m) {
      std::vector<char> in(9, 0);
      for (int t : terms) {
        in[t] = 1;
      }
      for (int i = 0; i < 5; ++i) {
        if (m >> i & 1) {
          in[others[i]] = 1;
        }
      }
      // Prim over the induced subgraph
      std::vector<char> done(9, 0);
      std::vector<double> key(9, kInf);
      key[0] = 0;
      double tot = 0;
      int cnt = 0, need = 0;
      for (int v = 0; v < 9; ++v) {
        need += in[v];
      }
      for (;;) {
        int u = -1;
        for (int v = 0; v < 9; ++v) {
          if (in[v] && !done[v] && key[v] < kInf && (u < 0 || key[v] < key[u])) {
            u = v;
          }
        }
        if (u < 0) {
          break;
        }
        done[u] = 1;
        tot += key[u];
        ++cnt;
        for (auto [w, e] : G.adj[u]) {
          if (in[w] && !done[w] && len[e] < key[w]) {
            key[w] = len[e];
          }
        }
      }
      if (cnt == need) {
        best = std::min(best, tot);
      }
    }
    return best;
  };
  Scratch s;
  std::vector<int> tree;
  double dw = dreyfusWagner(G, len, terms, s, &tree);
  double bf = brute();
  double tc = 0;
  for (int e : tree) {
    tc += len[e];
  }
  check(std::fabs(dw - bf) < 1e-9, "Dreyfus-Wagner equals brute force on a 3 x 3 grid, 4 corners (" +
                                       std::to_string(dw) + " vs " + std::to_string(bf) + ")");
  check(std::fabs(tc - dw) < 1e-9, "its reconstructed tree costs what it reports");
  std::vector<int> spt;
  shortestPathTree(G, len, terms, s, spt);
  double sc = 0;
  for (int e : spt) {
    sc += len[e];
  }
  check(sc >= dw - 1e-9, "the shortest-path heuristic is never below the exact Steiner tree");
}

// Three nets must cross a 1-tile-wide corridor whose edges hold one net: forced overflow 8 (lpbound's test).
void testForcedCorridor() {
  Design d = parseText("cgbound_selftest_corridor.gr",
                       "grid 3 1 2\nvertical capacity 0 0\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 3\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\nc 2 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 0};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  Settings st;
  st.trace = false;
  st.threads = 2;
  Result res = solve(G, nets, st);
  check(res.converged && std::fabs(res.lower - 8.0) < 1e-6 && std::fabs(res.master - 8.0) < 1e-6,
        "forced corridor: certified 8 = fractional optimum 8 (got " + std::to_string(res.lower) + " / " +
            std::to_string(res.master) + ")");
}

// A detour exists: two nets between the left and right ends of a 3 x 2 grid whose bottom row holds one net and
// whose top row holds one: zero overflow is reachable, so the bound must stay at 0 while the master finds 0.
void testDetourZero() {
  Design d = parseText("cgbound_selftest_detour.gr",
                       "grid 3 2 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 2\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 1};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  Settings st;
  st.trace = false;
  st.threads = 2;
  Result res = solve(G, nets, st);
  check(res.converged && res.lower <= 1e-6 && res.master <= 1e-6,
        "detour available: bound 0 and fractional routing 0 (got " + std::to_string(res.lower) + " / " +
            std::to_string(res.master) + ")");
}

// --seed: a route for the detour instance with both nets on the bottom row -- read back, it gives each net the two
// bottom-row edges, and seeded the solve still converges to 0.
void testSeed() {
  Design d = parseText("cgbound_selftest_seed.gr",
                       "grid 3 2 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 2\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 1};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  const std::string path = "cgbound_selftest_seed.route";
  std::ofstream(path) << "a 0 1\n(5,5,1)-(25,5,1)\n!\nb 1 3\n(5,5,1)-(25,5,1)\n(5,5,1)-(5,5,2)\n!\nzz 9 1\n(5,5,1)-(15,5,1)\n!\n";
  size_t found = 0;
  std::vector<std::vector<int>> seed = readSeed(path, d.grid, G, nets, found);
  std::remove(path.c_str());
  int h00 = G.gridEdge.at(Graph::key(0, 0, 0)), h10 = G.gridEdge.at(Graph::key(1, 0, 0));
  std::vector<int> want{std::min(h00, h10), std::max(h00, h10)};
  check(found == 2 && seed.size() == 2 && seed[0] == want && seed[1] == want,
        "seed route read back: both nets on the bottom-row edges, the via and the unknown net skipped");
  Settings st;
  st.trace = false;
  st.threads = 2;
  Result res = solve(G, nets, st, &seed);
  check(res.converged && res.lower <= 1e-6 && res.master <= 1e-6, "seeded with an overflowing route, still 0 / 0");
}

// The same corridor with the region cut to the middle tile: the end pins fall outside and merge into O, so every
// net costs 0 and the bound must fall to 0 (never above what the whole-chip problem forces).
void testOutsideMergeOnlyLowers() {
  Design d = parseText("cgbound_selftest_merge.gr",
                       "grid 3 1 2\nvertical capacity 0 0\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 3\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\nc 2 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{1, 0, 1, 0};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  check(nets.empty(), "middle-tile region: both ends merge into O, no net has two nodes");
}

// Random small instances: the certified bound never exceeds the fractional routing's overflow (weak duality), and
// with every net exact it reaches it at convergence.
void testRandomTight() {
  unsigned seed = 11;
  auto rnd = [&](int m) {
    seed = seed * 1103515245u + 12345u;
    return static_cast<int>((seed >> 16) % static_cast<unsigned>(m));
  };
  bool ok = true, tight = true;
  for (int trial = 0; trial < 6; ++trial) {
    std::string gr = "grid 5 5 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                     "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 14\n";
    for (int k = 0; k < 14; ++k) {
      int np = 2 + rnd(3);
      gr += "n" + std::to_string(k) + " " + std::to_string(k) + " " + std::to_string(np) + " 1\n";
      for (int p = 0; p < np; ++p) {
        gr += std::to_string(5 + 10 * rnd(5)) + " " + std::to_string(5 + 10 * rnd(5)) + " 1\n";
      }
    }
    gr += "0\n";
    Design d = parseText("cgbound_selftest_random.gr", gr);
    Region r{0, 0, 4, 4};
    Graph G = buildGraph(d.grid, r);
    std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
    Settings st;
    st.trace = false;
    st.threads = 2;
    st.gapTol = 1e-6;
    Result res = solve(G, nets, st);
    ok = ok && res.lower <= res.master + 1e-6;
    if (!(res.converged && res.allExact && std::fabs(res.lower - res.master) < 1e-4)) {
      std::cout << "    trial " << trial << ": converged " << res.converged << ", exact " << res.allExact << ", bound "
                << res.lower << ", master " << res.master << "\n";
    }
    tight = tight && res.converged && res.allExact && std::fabs(res.lower - res.master) < 1e-4;
  }
  check(ok, "random 5 x 5 instances: bound <= fractional routing overflow");
  check(tight, "and with every net exact the bound reaches the fractional optimum at convergence");
}

// Part 224: the same instances with smoothed pricing and column aging -- still a valid bound, still tight at
// convergence, and the same optimum as plain column generation.
void testStabilized() {
  unsigned seed = 11;
  auto rnd = [&](int m) {
    seed = seed * 1103515245u + 12345u;
    return static_cast<int>((seed >> 16) % static_cast<unsigned>(m));
  };
  bool ok = true, tight = true, same = true, aged = false, misp = false;
  for (int trial = 0; trial < 6; ++trial) {
    std::string gr = "grid 5 5 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                     "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 14\n";
    for (int k = 0; k < 14; ++k) {
      int np = 2 + rnd(3);
      gr += "n" + std::to_string(k) + " " + std::to_string(k) + " " + std::to_string(np) + " 1\n";
      for (int p = 0; p < np; ++p) {
        gr += std::to_string(5 + 10 * rnd(5)) + " " + std::to_string(5 + 10 * rnd(5)) + " 1\n";
      }
    }
    gr += "0\n";
    Design d = parseText("cgbound_selftest_stab.gr", gr);
    Region r{0, 0, 4, 4};
    Graph G = buildGraph(d.grid, r);
    std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
    Settings st;
    st.trace = false;
    st.threads = 2;
    st.gapTol = 1e-6;
    Result plain = solve(G, nets, st);
    st.smooth = 0.7;
    st.age = 5;
    Result res = solve(G, nets, st);
    ok = ok && res.lower <= res.master + 1e-6;
    tight = tight && res.converged && res.allExact && std::fabs(res.lower - res.master) < 1e-4;
    same = same && std::fabs(res.master - plain.master) < 1e-4;
    aged = aged || res.aged > 0;
    misp = misp || res.mispriced > 0;
    if (!(res.converged && std::fabs(res.lower - res.master) < 1e-4 && std::fabs(res.master - plain.master) < 1e-4)) {
      std::cout << "    trial " << trial << ": converged " << res.converged << ", bound " << res.lower << ", master "
                << res.master << " (plain " << plain.master << "), aged " << res.aged << ", mispriced "
                << res.mispriced << "\n";
    }
  }
  check(ok, "smoothed and aged: bound <= fractional routing overflow");
  check(tight, "smoothed and aged: the bound reaches the fractional optimum at convergence");
  check(same, "smoothed and aged: the same fractional optimum as plain column generation");
  check(aged, "the instances exercise column aging (some tree aged out)");
  check(misp, "the instances exercise a mispriced smoothed round");
}

// Part 233: rounding and repair. On random instances (solved to the fractional optimum) every start's repair never
// raises the objective, never ends below the fractional optimum (an integral routing cannot), and a sample is the
// same when drawn twice. On a 3 x 2 grid with two nets piled onto one bottom edge of capacity 1 track, repair moves
// one of them over the top and reaches 0.
void testRounding() {
  unsigned seed = 23;
  auto rnd = [&](int m) {
    seed = seed * 1103515245u + 12345u;
    return static_cast<int>((seed >> 16) % static_cast<unsigned>(m));
  };
  bool monotone = true, aboveOpt = true, same = true, sampled = false;
  for (int trial = 0; trial < 6; ++trial) {
    std::string gr = "grid 5 5 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                     "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 16\n";
    for (int k = 0; k < 16; ++k) {
      int np = 2 + rnd(3);
      gr += "n" + std::to_string(k) + " " + std::to_string(k) + " " + std::to_string(np) + " 1\n";
      for (int q = 0; q < np; ++q) {
        gr += std::to_string(5 + 10 * rnd(5)) + " " + std::to_string(5 + 10 * rnd(5)) + " 1\n";
      }
    }
    gr += "0\n";
    Design d = parseText("cgbound_selftest_round.gr", gr);
    Region r{0, 0, 4, 4};
    Graph G = buildGraph(d.grid, r);
    std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
    Settings st;
    st.trace = false;
    st.threads = 2;
    st.gapTol = 1e-6;
    Result res = solve(G, nets, st);
    for (int smp = 0; smp <= 4; ++smp) {
      Pick p = sampleMix(res, nets.size(), smp), again = sampleMix(res, nets.size(), smp);
      same = same && p.tree == again.tree;
      for (size_t k = 0; k < nets.size(); ++k) {
        sampled = sampled || (smp > 0 && res.trees[k].size() > 1);
      }
      RepairStats rs = repair(G, nets, res.trees, st.exact, 100, p);
      monotone = monotone && rs.after <= rs.before + 1e-9;
      if (res.converged && res.allExact) {
        aboveOpt = aboveOpt && rs.after >= res.master - 1e-6;
      }
      std::vector<double> load(G.edges.size(), 0.0);
      for (size_t k = 0; k < nets.size(); ++k) {
        for (int e : p.tree[k]) {
          load[e] += nets[k].demand;
        }
      }
      monotone = monotone && std::fabs(regionOverflow(G, load) - rs.after) < 1e-9;
    }
  }
  check(monotone, "repair never raises the region overflow, and reports what its trees give");
  check(aboveOpt, "no repaired sample ends below the fractional optimum");
  check(same, "a sample drawn twice is the same");
  check(sampled, "the instances exercise nets with more than one tree in the mix");
  // corridor: grid 3 x 2, horizontal capacity 2 (one track at demand 2), both nets join (0,0) and (2,0)
  Design d = parseText("cgbound_selftest_round2.gr",
                       "grid 3 2 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                       "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                       "num net 2\na 0 2 1\n5 5 1\n25 5 1\nb 1 2 1\n5 5 1\n25 5 1\n0\n");
  Region r{0, 0, 2, 1};
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  int h00 = G.gridEdge.at(Graph::key(0, 0, 0)), h10 = G.gridEdge.at(Graph::key(1, 0, 0));
  Pick p;
  p.tree = {{h00, h10}, {h00, h10}};
  std::vector<std::vector<std::vector<int>>> none(2);
  RepairStats rs = repair(G, nets, none, 7, 100, p);
  check(rs.before == 4 && rs.after == 0 && rs.moves == 1 && p.tree[0].size() + p.tree[1].size() == 6,
        "two nets on one track: repair moves one over the top (4 -> 0, one move, a 4-edge detour)");
}

void testMip() {
  // Part 233: the exact choice equals brute force over the same candidates, and never ends above its start
  unsigned seed = 7;
  auto rnd = [&](int m) {
    seed = seed * 1103515245u + 12345u;
    return static_cast<int>((seed >> 16) % static_cast<unsigned>(m));
  };
  bool exact = true, noWorse = true, chose = false;
  for (int trial = 0; trial < 8; ++trial) {
    std::string gr = "grid 4 4 2\nvertical capacity 0 2\nhorizontal capacity 2 0\nminimum width 1 1\n"
                     "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 5\n";
    for (int k = 0; k < 5; ++k) {
      gr += "n" + std::to_string(k) + " " + std::to_string(k) + " 2 1\n";
      for (int q = 0; q < 2; ++q) {
        gr += std::to_string(5 + 10 * rnd(4)) + " " + std::to_string(5 + 10 * rnd(4)) + " 1\n";
      }
    }
    gr += "0\n";
    Design d = parseText("cgbound_selftest_mip.gr", gr);
    Region r{0, 0, 3, 3};
    Graph G = buildGraph(d.grid, r);
    std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
    Settings st;
    st.trace = false;
    st.threads = 1;
    Result res = solve(G, nets, st);
    const size_t K = nets.size();
    std::vector<std::vector<std::vector<int>>> cand(K);
    for (size_t k = 0; k < K; ++k) {
      for (size_t j = 0; j < res.pool[k].size() && j < 3; ++j) {
        std::vector<int> t = res.pool[k][j];
        std::sort(t.begin(), t.end());
        if (std::find(cand[k].begin(), cand[k].end(), t) == cand[k].end()) {
          cand[k].push_back(t);
        }
      }
    }
    // brute force: overflow + kWire x wire over every combination of candidates
    auto value = [&](const std::vector<std::vector<int>> &tr) {
      std::vector<double> load(G.edges.size(), 0.0);
      size_t w = 0;
      for (size_t k = 0; k < K; ++k) {
        w += tr[k].size();
        for (int e : tr[k]) {
          load[e] += nets[k].demand;
        }
      }
      return regionOverflow(G, load) + kWire * static_cast<double>(w);
    };
    double brute = kInf;
    std::vector<size_t> ix(K, 0);
    for (;;) {
      std::vector<std::vector<int>> tr(K);
      for (size_t k = 0; k < K; ++k) {
        if (!cand[k].empty()) {
          tr[k] = cand[k][ix[k]];
        }
      }
      brute = std::min(brute, value(tr));
      size_t k = 0;
      while (k < K && (cand[k].empty() || ++ix[k] == cand[k].size())) {
        ix[k] = 0;
        ++k;
      }
      if (k == K) {
        break;
      }
    }
    Pick p;
    p.tree.resize(K);
    for (size_t k = 0; k < K; ++k) {
      if (!cand[k].empty()) {
        p.tree[k] = cand[k].back(); // start from the last candidate: usually not the best
      }
    }
    double startV = value(p.tree);
    MipStats ms = mipChoose(G, nets, cand, 60, "", p);
    exact = exact && std::fabs(value(p.tree) - brute) < 1e-7;
    noWorse = noWorse && ms.overflow <= ms.start + 1e-9 && value(p.tree) <= startV + 1e-9;
    chose = chose || ms.freeNets > 0;
  }
  check(exact, "the exact choice equals brute force over the same candidate trees (overflow, then wire)");
  check(noWorse, "the exact choice never ends above its start");
  check(chose, "the instances give some net more than one candidate");
}

void testLns() {
  // Part 233: the piecewise choice never raises the overflow, reports what its trees give, and with one piece
  // holding every net ends no higher than the whole-window exact choice over the same candidates
  unsigned seed = 11;
  auto rnd = [&](int m) {
    seed = seed * 1103515245u + 12345u;
    return static_cast<int>((seed >> 16) % static_cast<unsigned>(m));
  };
  bool monotone = true, whole = true, gained = false;
  for (int trial = 0; trial < 6; ++trial) {
    std::string gr = "grid 5 5 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                     "minimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 16\n";
    for (int k = 0; k < 16; ++k) {
      int np = 2 + rnd(3);
      gr += "n" + std::to_string(k) + " " + std::to_string(k) + " " + std::to_string(np) + " 1\n";
      for (int q = 0; q < np; ++q) {
        gr += std::to_string(5 + 10 * rnd(5)) + " " + std::to_string(5 + 10 * rnd(5)) + " 1\n";
      }
    }
    gr += "0\n";
    Design d = parseText("cgbound_selftest_lns.gr", gr);
    Region r{0, 0, 4, 4};
    Graph G = buildGraph(d.grid, r);
    std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
    Settings st;
    st.trace = false;
    st.threads = 1;
    st.rounds = 2; // a short master: a fractional mix, so the heaviest trees leave something to gain
    Result res = solve(G, nets, st);
    const size_t K = nets.size();
    for (size_t pieceNets : {size_t(3), K}) {
      Pick p = sampleMix(res, K, 0), q = p;
      std::vector<double> load(G.edges.size(), 0.0);
      for (size_t k = 0; k < K; ++k) {
        for (int e : p.tree[k]) {
          load[e] += nets[k].demand;
        }
      }
      const double start = regionOverflow(G, load);
      LnsStats ls = lnsChoose(G, nets, res.pool, st.exact, 60, pieceNets, 30, p, false);
      std::fill(load.begin(), load.end(), 0.0);
      for (size_t k = 0; k < K; ++k) {
        for (int e : p.tree[k]) {
          load[e] += nets[k].demand;
        }
      }
      monotone = monotone && ls.end <= start + 1e-9 && std::fabs(regionOverflow(G, load) - ls.end) < 1e-9 &&
                 std::fabs(ls.start - start) < 1e-9;
      gained = gained || ls.end < start - 1e-9;
      if (pieceNets == K) {
        MipStats ms = mipChoose(G, nets, res.pool, 60, "", q);
        whole = whole && ls.end <= ms.overflow + 1e-9;
      }
    }
  }
  check(monotone, "the piecewise choice never raises the overflow and reports what its trees give");
  check(whole, "one piece holding every net ends no higher than the whole-window exact choice");
  check(gained, "the instances give the piecewise choice something to gain");
}

} // namespace

// Part 225 (the push reviewer): options are numbers in full -- '0,7' or 'abc' is an error, not a silent 0.
bool parseInt(const char *s, int &out) {
  char *end = nullptr;
  errno = 0;
  long v = std::strtol(s, &end, 10);
  if (errno || end == s || *end || v < INT_MIN || v > INT_MAX) {
    return false;
  }
  out = static_cast<int>(v);
  return true;
}
bool parseReal(const char *s, double &out) {
  char *end = nullptr;
  errno = 0;
  double v = std::strtod(s, &end);
  if (errno || end == s || *end || !std::isfinite(v)) {
    return false;
  }
  out = v;
  return true;
}

int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    std::cout << "self test\n";
    testSteinerExact();
    testForcedCorridor();
    testDetourZero();
    testOutsideMergeOnlyLowers();
    testSeed();
    testRandomTight();
    testStabilized();
    testRounding();
    testMip();
    testLns();
    std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
    return failures == 0 ? 0 : 1;
  }
  if (argc < 6) {
    std::cerr << "usage: " << argv[0]
              << " <benchmark.gr> <x0> <y0> <x1> <y1> [--rounds N] [--time S] [--exact K] [--threads T] [--solver ipm|simplex] [--seed ROUTE] [--export FILE] [--smooth A] [--age N] [--sample N --sample-out PREFIX] [--repair-passes P] [--fix-outside 0|1] [--mip S [--mip-pool mix|all]] [--lns S [--lns-nets N] [--lns-piece-time S]]\n"
              << "       " << argv[0] << " --selftest\n";
    return 2;
  }
  Settings st;
  std::string seedPath, exportPath, sampleOut;
  int samples = -1, repairPasses = 100; // Part 233
  double mipTime = -1;                   // Part 233: --mip SECONDS (exact choice among the trees; needs --sample)
  bool mipAll = false;                   // --mip-pool all: every tree in the last master, not only the mix
  double lnsTime = -1, lnsPieceTime = 30; // Part 233: --lns SECONDS (piecewise exact choice; needs --sample)
  int lnsNets = 300;                      // --lns-nets N per piece, --lns-piece-time S per piece
  bool fixOutside = false;
  if ((argc - 6) % 2 != 0) {
    std::cerr << "option " << argv[argc - 1] << " has no value\n";
    return 2;
  }
  for (int i = 6; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    bool ok = true;
    if (a == "--rounds") {
      ok = parseInt(argv[i + 1], st.rounds);
    } else if (a == "--time") {
      ok = parseReal(argv[i + 1], st.timeLimit);
    } else if (a == "--exact") {
      ok = parseInt(argv[i + 1], st.exact);
    } else if (a == "--threads") {
      ok = parseInt(argv[i + 1], st.threads);
    } else if (a == "--seed") {
      seedPath = argv[i + 1];
    } else if (a == "--export") {
      exportPath = argv[i + 1];
    } else if (a == "--smooth") {
      ok = parseReal(argv[i + 1], st.smooth);
    } else if (a == "--age") {
      ok = parseInt(argv[i + 1], st.age);
    } else if (a == "--sample") {
      ok = parseInt(argv[i + 1], samples);
    } else if (a == "--sample-out") {
      sampleOut = argv[i + 1];
    } else if (a == "--repair-passes") {
      ok = parseInt(argv[i + 1], repairPasses);
    } else if (a == "--mip") {
      ok = parseReal(argv[i + 1], mipTime);
    } else if (a == "--lns") {
      ok = parseReal(argv[i + 1], lnsTime);
    } else if (a == "--lns-nets") {
      ok = parseInt(argv[i + 1], lnsNets);
    } else if (a == "--lns-piece-time") {
      ok = parseReal(argv[i + 1], lnsPieceTime);
    } else if (a == "--mip-pool" && (std::string(argv[i + 1]) == "mix" || std::string(argv[i + 1]) == "all")) {
      mipAll = std::string(argv[i + 1]) == "all";
    } else if (a == "--fix-outside" && (std::string(argv[i + 1]) == "0" || std::string(argv[i + 1]) == "1")) {
      fixOutside = std::string(argv[i + 1]) == "1";
    } else if (a == "--solver" && (std::string(argv[i + 1]) == "ipm" || std::string(argv[i + 1]) == "simplex")) {
      st.ipm = std::string(argv[i + 1]) == "ipm";
    } else {
      std::cerr << "unknown option " << a << "\n";
      return 2;
    }
    if (!ok) {
      std::cerr << a << ": '" << argv[i + 1] << "' is not a number\n";
      return 2;
    }
  }
  if (st.exact < 2 || st.exact > 12 || st.threads < 1 || st.rounds < 1 || !(st.smooth >= 0 && st.smooth < 1) ||
      st.age < 0 || st.age == 1 || st.age == 2) {
    // --age 1 and 2 cycle: a tree dropped after one or two idle solves is often the next round's cheapest again
    // (self-test, Part 224: --age 1 never converged on the random instances; 3 and 5 match plain generation)
    std::cerr << "--exact must be 2-12, --threads and --rounds at least 1, --smooth in [0, 1), --age 0 or at least 3\n";
    return 2;
  }
  if ((samples >= 0) != !sampleOut.empty() || repairPasses < 0 || (mipTime >= 0 && samples < 0) ||
      (mipTime < 0 && mipTime != -1) || (lnsTime >= 0 && samples < 0) || (lnsTime < 0 && lnsTime != -1) ||
      lnsNets < 1 || !(lnsPieceTime > 0)) {
    std::cerr << "--sample N and --sample-out PREFIX go together (N >= 0); --repair-passes at least 0 (0: no repair); "
                 "--mip SECONDS and --lns SECONDS (>= 0) need --sample; --lns-nets at least 1, --lns-piece-time above 0\n";
    return 2;
  }
  Design d = readGr(argv[1]);
  Region r{};
  if (!parseInt(argv[2], r.x0) || !parseInt(argv[3], r.y0) || !parseInt(argv[4], r.x1) || !parseInt(argv[5], r.y1)) {
    std::cerr << "the region x0 y0 x1 y1 must be four integers\n";
    return 2;
  }
  if (r.x0 < 0 || r.y0 < 0 || r.x1 >= d.grid.nx || r.y1 >= d.grid.ny || r.x0 > r.x1 || r.y0 > r.y1) {
    std::cerr << "region out of bounds\n";
    return 2;
  }
  Graph G = buildGraph(d.grid, r);
  std::vector<NetTerms> nets = buildNets(d, r, G.nNodes - 1);
  size_t big = 0;
  for (const NetTerms &n : nets) {
    big += static_cast<int>(n.terms.size()) > st.exact;
  }
  std::cerr << "region x " << r.x0 << "-" << r.x1 << " y " << r.y0 << "-" << r.y1 << ": " << G.nNodes << " nodes, "
            << G.edges.size() << " edges, " << nets.size() << " nets with two or more nodes (" << big
            << " above --exact " << st.exact << ": subset bound, heuristic trees)\n";
  std::vector<std::vector<int>> seed;
  if (fixOutside) {
    // Part 233: the window re-solved with the seed's outside wire held fixed (no free O); every net's terminals,
    // outside pieces and starting tree come from the seed; wire that only passes through is background load
    if (seedPath.empty()) {
      std::cerr << "--fix-outside 1 needs --seed\n";
      return 2;
    }
    Fixed fx = readFixed(seedPath, d, r, G);
    double bgSum = 0;
    for (size_t e = 0; e < G.edges.size(); ++e) {
      G.edges[e].cap -= fx.bg[e];
      bgSum += fx.bg[e];
    }
    const int O = G.nNodes - 1;
    G.adjIn = G.adj;
    G.adjIn[O].clear();
    for (auto &a : G.adjIn) {
      a.erase(std::remove_if(a.begin(), a.end(), [&](const std::pair<int, int> &x) { return x.first == O; }), a.end());
    }
    nets = std::move(fx.nets);
    seed = std::move(fx.seed);
    big = 0;
    for (const NetTerms &n : nets) {
      big += static_cast<int>(n.terms.size()) > st.exact;
    }
    std::cerr << "fixed outside (seed " << seedPath << "): " << fx.touched << " nets with region wire, " << nets.size()
              << " routed in the region (" << fx.pieces << " outside pieces, " << big << " above --exact), "
              << fx.background << " held as background load (" << bgSum << " units)\n";
  } else if (!seedPath.empty()) {
    size_t found = 0;
    seed = readSeed(seedPath, d.grid, G, nets, found);
    std::cerr << "seed " << seedPath << ": " << found << " of " << nets.size() << " nets found\n";
  }
  Result res = solve(G, nets, st, seedPath.empty() ? nullptr : &seed);
  std::cout << "certified lower bound on total overflow: " << res.lower << "\nfractional routing overflow (master): "
            << res.master << "\nrounds " << res.rounds << (res.converged ? ", converged" : ", not converged")
            << (res.allExact ? ", every net exact" : "") << "\n";
  if (!exportPath.empty()) {
    // --export FILE: per net, its heaviest column in the last solved master as chip edges -- 'net <name> <edges>'
    // then '<x> <y> <H|V>' lines (an H edge joins tiles (x, y) and (x + 1, y), a V edge (x, y) and (x, y + 1)); an
    // edge to the outside node is the chip edge that leaves the region. gr/cg_merge.py joins these with the seed.
    std::ofstream f(exportPath);
    f << "# cgbound export: region x " << r.x0 << "-" << r.x1 << " y " << r.y0 << "-" << r.y1 << ", master "
      << res.master << ", rounds " << res.rounds << "\n";
    size_t written = 0;
    for (size_t k = 0; k < nets.size(); ++k) {
      if (res.heaviest[k].empty()) {
        continue;
      }
      f << "net " << nets[k].name << " " << res.heaviest[k].size() << "\n";
      for (int e : res.heaviest[k]) {
        f << G.edgeXY[e][0] << " " << G.edgeXY[e][1] << " " << (G.edgeXY[e][2] == 0 ? 'H' : 'V') << "\n";
      }
      ++written;
    }
    std::cerr << "export " << exportPath << ": " << written << " nets\n";
  }
  if (samples >= 0) {
    // Part 233: starts -- the seed's own trees (the control; nets it lacks take their heaviest tree), each net's
    // heaviest tree, then samples 1..N -- each repaired; PREFIX.sample gets the best non-seed start by (overflow,
    // wire), PREFIX.base the repaired seed, both in --export's format for gr/cg_merge.py.
    struct Job {
      std::string name;
      Pick p;
      RepairStats rs;
    };
    std::vector<Job> jobs;
    if (!seed.empty()) {
      Job j{"seed", sampleMix(res, nets.size(), 0), {}};
      for (size_t k = 0; k < nets.size(); ++k) {
        if (!seed[k].empty()) {
          j.p.tree[k] = seed[k];
        }
      }
      jobs.push_back(std::move(j));
    }
    for (int s = 0; s <= samples; ++s) {
      jobs.push_back({s == 0 ? "heaviest" : "sample " + std::to_string(s), sampleMix(res, nets.size(), s), {}});
    }
    std::atomic<size_t> next{0};
    auto t0 = std::chrono::steady_clock::now();
    auto work = [&]() {
      for (size_t i; (i = next++) < jobs.size();) {
        jobs[i].rs = repair(G, nets, res.trees, st.exact, repairPasses, jobs[i].p);
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::cerr << jobs[i].name << ": " << jobs[i].rs.before << " -> " << jobs[i].rs.after << " (" << jobs[i].rs.passes
                  << " passes, " << jobs[i].rs.moves << " moves, wire " << jobs[i].rs.wire << ") at " << secs << " s\n";
      }
    };
    std::vector<std::thread> th;
    for (int i = 0; i < st.threads; ++i) {
      th.emplace_back(work);
    }
    for (auto &t : th) {
      t.join();
    }
    size_t best = jobs.size();
    std::cout << "start\tbefore\tafter\tpasses\tmoves\twire\n";
    for (size_t i = 0; i < jobs.size(); ++i) {
      const RepairStats &q = jobs[i].rs;
      std::cout << jobs[i].name << "\t" << q.before << "\t" << q.after << "\t" << q.passes << "\t" << q.moves << "\t"
                << q.wire << "\n";
      if (jobs[i].name != "seed" && (best == jobs.size() || q.after < jobs[best].rs.after - 1e-9 ||
                                     (q.after < jobs[best].rs.after + 1e-9 && q.wire < jobs[best].rs.wire))) {
        best = i;
      }
    }
    writePick(sampleOut + ".sample", r, G, nets, jobs[best].p, "Part 233 best rounded start: " + jobs[best].name + ", " +
              std::to_string(jobs[best].rs.before) + " -> " + std::to_string(jobs[best].rs.after));
    std::cout << "best rounded: " << jobs[best].name << " " << jobs[best].rs.after << "\n";
    if (!seed.empty()) {
      writePick(sampleOut + ".base", r, G, nets, jobs[0].p, "Part 233 repaired seed: " + std::to_string(jobs[0].rs.before) +
                " -> " + std::to_string(jobs[0].rs.after));
      std::cout << "repaired seed: " << jobs[0].rs.after << "\n";
    }
    if (mipTime >= 0 || lnsTime >= 0) {
      // Part 233: the exact choice among the trees -- the mix (or with --mip-pool all, the whole last master) plus
      // every start's repaired tree -- from the best start as the incumbent, then repaired once more (a fresh tree
      // can still beat the pool); PREFIX.mip
      std::vector<std::vector<std::vector<int>>> cand = mipAll ? res.pool : res.trees;
      for (const Job &j : jobs) {
        for (size_t k = 0; k < nets.size(); ++k) {
          if (!j.p.tree[k].empty()) {
            cand[k].push_back(j.p.tree[k]);
          }
        }
      }
      size_t from = best;
      if (!seed.empty() && jobs[0].rs.after < jobs[best].rs.after - 1e-9) {
        from = 0;
      }
      Pick p = jobs[from].p;
      std::string what = "Part 233 from " + jobs[from].name;
      if (mipTime >= 0) {
        MipStats ms = mipChoose(G, nets, cand, mipTime, sampleOut + ".mip.log", p);
        std::cout << "mip (" << (mipAll ? "all" : "mix") << " pool, from " << jobs[from].name << "): " << ms.freeNets
                  << " nets with a choice, " << ms.cols << " trees, " << ms.rows << " rows; start " << ms.start
                  << ", chosen " << ms.overflow << ", dual bound over the pool " << ms.bound << ", " << ms.status
                  << ", " << ms.secs << " s\n";
        what += ", exact choice " + std::to_string(ms.start) + " -> " + std::to_string(ms.overflow);
      }
      if (lnsTime >= 0) {
        LnsStats ls = lnsChoose(G, nets, cand, st.exact, lnsTime, static_cast<size_t>(lnsNets), lnsPieceTime, p, true);
        std::cout << "lns (" << (mipAll ? "all" : "mix") << " pool, " << lnsNets << " nets per piece, "
                  << lnsPieceTime << " s each): " << ls.start << " -> " << ls.end << ", " << ls.pieces << " pieces ("
                  << ls.improved << " improved), " << ls.passes << " passes, " << ls.secs << " s\n";
        what += ", piecewise " + std::to_string(ls.start) + " -> " + std::to_string(ls.end);
      }
      RepairStats rs = repair(G, nets, res.trees, st.exact, repairPasses, p);
      std::cout << "repaired " << rs.after << " (" << rs.moves << " moves, wire " << rs.wire << ")\n";
      writePick(sampleOut + ".mip", r, G, nets, p, what + ", repaired " + std::to_string(rs.after));
    }
  }
  return 0;
}
