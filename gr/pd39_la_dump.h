// pd39_la_dump.h -- PD39ROUTE_LA_DUMP (Part 263, trace only): writes one layer-assignment instance and its answer to a file. Cut into
// one function per block of the file in Part 291. Included once, by pd39_core16.h; not a standalone header: it uses the types the
// code before it declares.
#pragma once

/// The dump file, and the two number formats it holds.
struct LaDumpFile {
  std::ofstream f; ///< the open file

  /// Writes a 32-bit integer (i32).
  void i32(int32_t v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); }
  /// Writes a 64-bit real (f64).
  void f64(double v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); }
};

/// Every edge's wire cost on every layer, priced again from the same (unchanged) usage.
template <class WireCost> std::vector<double> laDumpWireCosts(int m, int L, const WireCost &wireCostForEdge) {
  std::vector<double> W(static_cast<size_t>(m) * L);
  for (int e = 0; e < m; ++e) {
    for (int l = 0; l < L; ++l) {
      W[static_cast<size_t>(e) * L + l] = wireCostForEdge(e, l);
    }
  }
  return W;
}

/// The tree: each node's tile and pin layers, then each edge's ends and direction.
inline void laDumpTree(LaDumpFile &out, const NetTree &t, const std::vector<std::pair<int, int>> *nodePinRange) {
  for (size_t u = 0; u < t.nodes.size(); ++u) {
    out.i32(t.nodes[u].x);
    out.i32(t.nodes[u].y);
    out.i32(nodePinRange ? (*nodePinRange)[u].first : -1);
    out.i32(nodePinRange ? (*nodePinRange)[u].second : -1);
  }
  for (const NetTree::Edge &e : t.edges) {
    out.i32(e.a);
    out.i32(e.b);
    out.i32(e.horizontal ? 1 : 0);
  }
}

/// The via-demand terms of every node and layer: a count, then two pairs (zeros where there are fewer).
inline void laDumpViaTerms(LaDumpFile &out, const LayerAssignDPLaScratch &sc, int n, int L) {
  for (size_t slot = 0; slot < static_cast<size_t>(n) * L; ++slot) {
    const int c = slot % L == 0 ? 0 : sc.vdCount[slot];
    out.i32(c);
    for (int j = 0; j < 2; ++j) {
      out.f64(j < c ? sc.vdTerm[slot][j].first : 0.0);
      out.f64(j < c ? sc.vdTerm[slot][j].second : 0.0);
    }
  }
}

/// What the dynamic program was given besides the tree and its costs.
struct LaDumpProblem {
  int L;          ///< the number of layers (L)
  double kInf;    ///< infinity (kInf): the cost that stands for "not possible"
  double viaUnit; ///< the cost of one via; -1 for usage-priced vias (not dumped)
  bool vdCache;   ///< whether the via-demand terms were cached
  const std::vector<std::pair<int, int>> *nodePinRange; ///< each node's pin layers (range), or null
};

/// The dynamic program's answer.
struct LaDumpAnswer {
  const std::vector<int> &edgeLayer; ///< each edge's layer
  int rootLayer;                     ///< the root's layer
  double rootCost;                   ///< the root's cost, the whole tree's
  const std::vector<std::pair<int, int>> &nodeStackRange; ///< each node's via stack: its layer range
  long long ns;                      ///< the time the solution took, in nanoseconds (ns)
};

/// The answer: the root's layer and cost, each edge's layer, each node's stack range.
inline void laDumpAnswer(LaDumpFile &out, const LaDumpAnswer &a) {
  out.i32(a.rootLayer);
  out.f64(a.rootCost);
  for (int l : a.edgeLayer) {
    out.i32(l);
  }
  for (const auto &[lo, hi] : a.nodeStackRange) {
    out.i32(lo);
    out.i32(hi);
  }
}

/// Fills the via-demand terms of the nodes the dynamic program never asked about.
template <class VdFill> void laDumpFillTerms(const NetTree &t, const LayerAssignDPLaScratch &sc, const VdFill &vdFill) {
  for (int u = 0; u < static_cast<int>(t.nodes.size()); ++u) {
    if (!sc.vdReady[u]) {
      vdFill(u, t.nodes[u].x, t.nodes[u].y);
    }
  }
}

/// Writes one instance.
template <class WireCost, class VdFill>
void laDumpInstance(const NetTree &t, const LaDumpProblem &p, const LayerAssignDPLaScratch &sc, const LaDumpAnswer &a,
                    const WireCost &wireCostForEdge, const VdFill &vdFill) {
  const int n = static_cast<int>(t.nodes.size()), m = static_cast<int>(t.edges.size());
  const std::vector<double> W = laDumpWireCosts(m, p.L, wireCostForEdge);
  if (p.vdCache) {
    laDumpFillTerms(t, sc, vdFill);
  }
  const long long k = gLaDump.written.fetch_add(1, std::memory_order_relaxed);
  LaDumpFile out{std::ofstream(gLaDump.prefix + "." + std::to_string(k) + ".bin", std::ios::binary)};
  for (int v : {0x3144414C, p.L, n, m, (p.vdCache ? 1 : 0) | (p.nodePinRange ? 2 : 0)}) { // the first: "LAD1"
    out.i32(v);
  }
  out.f64(p.viaUnit);
  out.f64(p.kInf);
  laDumpTree(out, t, p.nodePinRange);
  for (double w : W) {
    out.f64(w);
  }
  if (p.vdCache) {
    laDumpViaTerms(out, sc, n, p.L);
  }
  laDumpAnswer(out, a);
  out.f.write(reinterpret_cast<const char *>(&a.ns), sizeof a.ns);
}
