// pd39_p3d_solve.h -- the 3D pattern reroute's layer program over a net's key nodes; split out of pd39_core19.h and pd39_core20.h in
// Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core19.h; not a standalone header.

#pragma once

/// The 3D state the pattern reroutes read and change.
struct Pattern3DState {
  const RoutingGrid &g;     ///< the grid
  RealUsage &ru;            ///< the real wire usage (ru)
  RealViaUsage &rvu;        ///< the real via usage (rvu)
  const RealLayerPlan &lp;  ///< the layers of each direction (the layer plan, lp)
};

/// The layer program of one net.
struct Pattern3DSolver {
  const Pattern3DState &s;     ///< the 3D state
  const int width;             ///< the net's wire width
  Pattern3DNetScratch &sc;     ///< the net's key nodes and pieces, and the program's tables (scratch)
  P3dNetDump &dump;            ///< the dump
  LayerRanges &ranges;         ///< the current key node's layer ranges
  const int L = sc.L;          ///< the number of layers (L)
  const double kInf = sc.kInf; ///< infinity (kInf)
  bool nonneg = true;          ///< whether the current key node's via demands are all at least 0 (nonnegative)

  /// Runs the program: children before parents, so in reverse key order.
  void run() {
    sizeTables();
    for (int k = sc.K - 1; k > 0; --k) {
      prepareNode(k);
      for (int ref = 0; ref < L; ++ref) {
        resolveNode(k, ref);
      }
      solvePiece(k);
    }
    prepareNode(0);
    resolveNode(0, L);
  }

  /// Sizes the program's tables. Node resolution: node[k][ref] (ref = L means root/virtual), flat.
  void sizeTables() {
    const int nAlts = sc.nAlts();
    sc.altH.assign(static_cast<size_t>(nAlts) * L * L, kInf);
    sc.layOff.assign(nAlts + 1, 0);
    for (int a = 0; a < nAlts; ++a) {
      sc.layOff[a + 1] = sc.layOff[a] + sc.runsOf(a) * L * L;
    }
    sc.altLay.assign(sc.layOff[nAlts], 0);
    sc.G.assign(sc.P * L, kInf);
    sc.gAlt.assign(sc.P * L, -1);
    sc.gLast.assign(sc.P * L, -1);
    const size_t slots = static_cast<size_t>(sc.K) * (L + 1);
    sc.nodeCost.assign(slots, 0.0);
    sc.nodeLo.assign(slots, 0);
    sc.nodeHi.assign(slots, 0);
    sc.childOff.assign(sc.K + 1, 0);
    for (int k = 0; k < sc.K; ++k) {
      sc.childOff[k + 1] = sc.childOff[k] + (L + 1) * (sc.pieceEnd[k] - sc.pieceBegin[k]);
    }
    sc.childLayer.assign(sc.childOff[sc.K], 0);
    sc.keyVd.assign(static_cast<size_t>(sc.K) * L, 0.0);
  }

  /// Fills a row: the cost of the via demand at tile (x, y) for each layer.
  void viaDemandRow(int x, int y, double *row) const {
    row[0] = 0.0;
    for (int z = 1; z < L; ++z) {
      row[z] = viaDemandCost(s.g, s.ru, x, y, z);
    }
  }

  /// Prepares key node k: its via-demand row, and its layer ranges.
  void prepareNode(int k) {
    double *vd = &sc.keyVd[static_cast<size_t>(k) * L];
    viaDemandRow(sc.xOf(sc.keys[k]), sc.yOf(sc.keys[k]), vd);
    const double *G = sc.G.data() + static_cast<size_t>(sc.pieceBegin[k]) * L; // the pieces' costs per layer
    ranges.fill(L, kInf, static_cast<size_t>(sc.pieceEnd[k] - sc.pieceBegin[k]), [&](size_t j, int l) { return G[j * L + l]; },
                [](int lo, int hi) { return viaUnit() * (hi - lo); });
    nonneg = std::all_of(vd + 1, vd + L, [](double v) { return v >= 0; });
  }

  /// Resolves key node k: its cheapest stack when its parent piece arrives on layer ref (L: the root, no parent), and its pieces' layers.
  void resolveNode(int k, int ref) {
    const double *vd = &sc.keyVd[static_cast<size_t>(k) * L];
    int loMax = ref < L ? ref : L - 1, hiMin = ref < L ? ref : 0;
    const int kn = sc.keyNode[k];
    if (sc.isPin(kn)) {
      loMax = std::min(loMax, sc.pinLo[kn]);
      hiMin = std::max(hiMin, sc.pinHi[kn]);
    }
    const uint64_t refBit = ref < L ? uint64_t(1) << ref : 0;
    const RangePick pick = ranges.cheapest(L, kInf, loMax, hiMin, nonneg, [&](int rs, int lo, int hi) {
      double c = ranges.base[rs];
      const uint64_t cov = ranges.cov[rs] | refBit;
      for (int z = std::max(lo, 1); z < hi; ++z) {
        c += (cov >> z) & 1u ? 0.0 : vd[z];
      }
      return c;
    });
    const size_t slot = static_cast<size_t>(k) * (L + 1) + ref;
    sc.nodeCost[slot] = pick.cost;
    sc.nodeLo[slot] = pick.range >= 0 ? pick.range / L : 0;
    sc.nodeHi[slot] = pick.range >= 0 ? pick.range % L : 0;
    // a never-improved resolution keeps an empty choice, as NodeSol did
    int *out = sc.childLayer.data() + sc.childOff[k] + ref * static_cast<int>(ranges.kids);
    for (size_t j = 0; j < ranges.kids; ++j) {
      out[j] = pick.range < 0 ? 0 : ranges.choice[static_cast<size_t>(pick.range) * ranges.kids + j];
    }
  }

  /// The piece that ends at key node k: its cost for each first layer, over all its alternatives.
  void solvePiece(int k) {
    Pattern3DNetPart16CasePieceBias pieceBias; // Part 227: its runs priced with the piece's own row (restored after the piece)
    if (!sc.keyRows.empty()) {
      tLayerBias = sc.keyRows.data() + static_cast<size_t>(k) * static_cast<size_t>(L);
      tLayerBiasMax = sc.keyMax[static_cast<size_t>(k)];
    }
    const size_t p = static_cast<size_t>(sc.parentPiece[k]);
    for (int a = sc.altBegin[p]; a < sc.altBegin[p + 1]; ++a) {
      priceAlt(a);
      double *ah = &sc.altH[static_cast<size_t>(a) * L * L];
      solveAltLayers(sc, L, kInf, static_cast<size_t>(sc.runsOf(a)), ah, &sc.altLay[sc.layOff[a]]);
      offerAlt(k, p, a - sc.altBegin[p], ah);
    }
  }

  /// Prices alternative a: each run on each layer, and each inner corner's via demand.
  void priceAlt(int a) {
    const Point *al = &sc.corners[sc.cornerBegin[a]];
    const size_t R = static_cast<size_t>(sc.runsOf(a));
    sc.rc.assign(R * L, kInf);
    for (size_t r = 0; r < R; ++r) {
      for (int l : al[r].y == al[r + 1].y ? s.lp.hLayers : s.lp.vLayers) {
        sc.rc[r * L + l] = runCost(s.g, s.ru, al[r], al[r + 1], l, width);
      }
    }
    // pd36route: each inner corner's via-demand row, once per alt.
    sc.cornerVd.assign(R * L, 0.0);
    for (size_t r = 1; r < R; ++r) {
      viaDemandRow(al[r].x, al[r].y, &sc.cornerVd[r * L]);
    }
    dump.keepAlt(a);
  }

  /// Offers alternative number ai, with costs ah, to piece p, whose far end is key node k.
  void offerAlt(int k, size_t p, int ai, const double *ah) {
    const double *nk = &sc.nodeCost[static_cast<size_t>(k) * (L + 1)];
    for (int lf = 0; lf < L; ++lf) {
      const size_t slot = p * L + lf;
      for (int ll = 0; ll < L; ++ll) {
        if (ah[lf * L + ll] >= kInf || nk[ll] >= kInf) {
          continue;
        }
        const double c = ah[lf * L + ll] + nk[ll];
        if (c < sc.G[slot]) {
          sc.G[slot] = c;
          sc.gAlt[slot] = ai;
          sc.gLast[slot] = ll;
        }
      }
    }
  }
};

/// Appends a via stack at (x, y) from layer lo to hi.
inline void emitStack(std::vector<Seg> &segs, int x, int y, int lo, int hi) {
  for (int l = lo; l < hi; ++l) {
    segs.push_back({x, y, l, x, y, l + 1});
  }
}

/// Appends piece p's chosen route when it leaves its upper key node on layer lf.
inline void emitPiece(const Pattern3DNetScratch &sc, int p, int lf, std::vector<Seg> &segs) {
  const size_t slot = static_cast<size_t>(p) * sc.L + lf;
  const int a = sc.altBegin[p] + sc.gAlt[slot];
  const Point *al = &sc.corners[sc.cornerBegin[a]];
  const size_t R = static_cast<size_t>(sc.runsOf(a));
  const int *lay = &sc.altLay[sc.layOff[a] + static_cast<size_t>(lf * sc.L + sc.gLast[slot]) * R];
  for (size_t r = 0; r < R; ++r) {
    const Point pa = al[r], pq = al[r + 1];
    segs.push_back({std::min(pa.x, pq.x), std::min(pa.y, pq.y), lay[r], std::max(pa.x, pq.x), std::max(pa.y, pq.y), lay[r]});
    if (r > 0 && lay[r - 1] != lay[r]) {
      emitStack(segs, pa.x, pa.y, std::min(lay[r - 1], lay[r]), std::max(lay[r - 1], lay[r]));
    }
  }
}

/// The segments (segs) chosen by the solved program.
inline std::vector<Seg> chosenSegs(Pattern3DNetScratch &sc) {
  std::vector<Seg> segs;
  sc.todo.assign(1, {0, sc.L}); // (key, ref)
  while (!sc.todo.empty()) {
    const auto [k, ref] = sc.todo.back();
    sc.todo.pop_back();
    const size_t slot = static_cast<size_t>(k) * (sc.L + 1) + ref;
    emitStack(segs, sc.xOf(sc.keys[k]), sc.yOf(sc.keys[k]), sc.nodeLo[slot], sc.nodeHi[slot]);
    const int pb = sc.pieceBegin[k], nc = sc.pieceEnd[k] - pb;
    const int *chosen = &sc.childLayer[sc.childOff[k] + ref * nc];
    for (int j = 0; j < nc; ++j) {
      emitPiece(sc, pb + j, chosen[j], segs);
      sc.todo.push_back({sc.pieceChild[pb + j], sc.gLast[static_cast<size_t>(pb + j) * sc.L + chosen[j]]});
    }
  }
  return segs;
}
