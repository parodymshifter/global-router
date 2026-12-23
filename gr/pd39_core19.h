// pd39_core19.h -- part 19 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 16780-17505 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// pattern3DNet, part 10: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart10(T0 &sc, T1 &P, T2 &K) {
  using namespace p3d;
  sc.parentPiece.assign(K, -1);
  for (size_t p = 0; p < P; ++p) {
    sc.parentPiece[sc.pieceChild[p]] = static_cast<int>(p);
  }
}

// pattern3DNet, part 11: the next statements of the test
template <class T0> void pattern3DNetPart11(T0 &keyRows) {
  using namespace p3d;
  keyRows.clear();
}

// pattern3DNet, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetPart12(T0 &rn, T1 &L, T2 &sc, T3 &nodeOf, T4 &pieceLen, T5 &K, T6 &keyRows, T7 &keyMax, T8 &tte) {
  using namespace p3d;
  if (tte && static_cast<size_t>(L) == gTimingTree.R.size()) {
    static thread_local std::vector<int> kOrder, kParent, kLen;
    static thread_local std::vector<double> kCap, kCrit;
    bool ok = true; // the key tree's root is pin 0's node, the driver
    kCap.assign(K, 0.0);
    kCrit.assign(K, 0.0);
    const std::vector<Pin> &pns = rn.net->pins;
    for (uint32_t q = tte->s0; ok && q < tte->s1; ++q) {
      const TimingTree::Sink &sk = gTimingTree.sinks[q];
      const int v = static_cast<size_t>(sk.pin) < pns.size()
                        ? nodeOf(key2(pns[static_cast<size_t>(sk.pin)].x, pns[static_cast<size_t>(sk.pin)].y))
                        : -1;
      const int ki = v < 0 ? -1 : sc.keyIdx[v];
      if (ki < 0) {
        ok = false;
        break;
      }
      kCap[static_cast<size_t>(ki)] += sk.cap;
      kCrit[static_cast<size_t>(ki)] += sk.crit;
    }
    if (ok) {
      kOrder.resize(K);
      kParent.assign(K, -1);
      kLen.assign(K, 0);
      for (int k = 0; k < K; ++k) {
        kOrder[k] = k; // keys are discovered parent first
        if (k > 0) {
          const int pp = sc.parentPiece[k];
          kParent[k] = sc.pieceParent[pp];
          kLen[k] = pieceLen[pp];
        }
      }
      gTimingTree.edgeRows(*tte, kOrder, kParent, kLen, kCap, kCrit, keyRows, keyMax);
      gTimingTree.used.fetch_add(1, std::memory_order_relaxed);
    } else {
      gTimingTree.fellBack.fetch_add(1, std::memory_order_relaxed);
    }
  }
}

// pattern3DNet, part 13: 2. Rip the net up, then the DP (children before parents: reverse key order).
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetPart13(T0 &ru, T1 &rvu, T2 &charge, T3 &L, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd) {
  using namespace p3d;
  if (p3dDumpThis) {
    const int na = static_cast<int>(sc.cornerBegin.size()) - 1;
    dumpOff.assign(na + 1, 0);
    for (int a = 0; a < na; ++a) {
      dumpOff[a + 1] = dumpOff[a] + (sc.cornerBegin[a + 1] - sc.cornerBegin[a] - 1) * L;
    }
    dumpRc.assign(dumpOff[na], 0.0);
    dumpVd.assign(dumpOff[na], 0.0);
  }
  // 2. Rip the net up, then the DP (children before parents: reverse key order).
  undoCharge(ru, rvu, charge);
}

// pattern3DNet, part 14: node resolution: node[k][ref] (ref = L means root/virtual), flat
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetPart14(T0 &L, T1 &kInf, T2 &sc, T3 &P, T4 &K, T5 &nAlts) {
  using namespace p3d;
  sc.altH.assign(static_cast<size_t>(nAlts) * L * L, kInf);
  sc.layOff.assign(nAlts + 1, 0);
  for (int a = 0; a < nAlts; ++a) {
    sc.layOff[a + 1] = sc.layOff[a] + (sc.cornerBegin[a + 1] - sc.cornerBegin[a] - 1) * L * L;
  }
  sc.altLay.assign(sc.layOff[nAlts], 0);
  sc.G.assign(P * L, kInf);
  sc.gAlt.assign(P * L, -1);
  sc.gLast.assign(P * L, -1);
  // node resolution: node[k][ref] (ref = L means root/virtual), flat
  sc.nodeCost.assign(static_cast<size_t>(K) * (L + 1), 0.0);
  sc.nodeLo.assign(static_cast<size_t>(K) * (L + 1), 0);
  sc.nodeHi.assign(static_cast<size_t>(K) * (L + 1), 0);
  sc.childOff.assign(K + 1, 0);
  for (int k = 0; k < K; ++k) {
    sc.childOff[k + 1] = sc.childOff[k] + (L + 1) * (sc.pieceEnd[k] - sc.pieceBegin[k]);
  }
  sc.childLayer.assign(sc.childOff[K], 0);
}

// pattern3DNet, part 15: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart15(T0 &L, T1 &sc, T2 &K) {
  using namespace p3d;
  sc.keyVd.assign(static_cast<size_t>(K) * L, 0.0);
  sc.keyVdReady.assign(K, 0);
}

// pattern3DNetLambdaPrepareNode: the body of the helper prepareNode of pattern3DNet.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> auto pattern3DNetLambdaPrepareNode(T0 &L, T1 &kInf, T2 &sc, T3 &xOf, T4 &yOf, T5 &viaDemandRow, T6 &rBase, T7 &runBest, T8 &rCov, T9 &rOk, T10 &rOrder, T11 &rChoice, T12 &runLayer, T13 &keyNonneg, int k) {
  using namespace p3d;
  long long kv = sc.keys[k];
  if (!sc.keyVdReady[k]) {
    viaDemandRow(xOf(kv), yOf(kv), &sc.keyVd[static_cast<size_t>(k) * L]);
    sc.keyVdReady[k] = 1;
  }
  const double *vd = &sc.keyVd[static_cast<size_t>(k) * L];
  keyNonneg = true;
  for (int z = 1; z < L; ++z) {
    keyNonneg = keyNonneg && vd[z] >= 0;
  }
  const int pb = sc.pieceBegin[k], nc = sc.pieceEnd[k] - pb;
  const size_t LL = static_cast<size_t>(L) * L;
  rBase.resize(LL);
  rCov.resize(LL);
  rOk.assign(LL, 0);
  rChoice.resize(LL * static_cast<size_t>(nc));
  runBest.resize(nc);
  runLayer.resize(nc);
  for (int lo = 0; lo < L; ++lo) {
    for (int j = 0; j < nc; ++j) {
      runBest[j] = kInf;
      runLayer[j] = -1;
    }
    for (int hi = lo; hi < L; ++hi) {
      const size_t rs = static_cast<size_t>(lo) * L + hi;
      for (int j = 0; j < nc; ++j) {
        const double gv = sc.G[static_cast<size_t>(pb + j) * L + hi];
        if (gv < runBest[j]) {
          runBest[j] = gv;
          runLayer[j] = hi;
        }
      }
      double c = viaUnit() * (hi - lo);
      uint64_t cov = 0;
      bool ok = true;
      for (int j = 0; j < nc; ++j) {
        if (runBest[j] >= kInf) {
          ok = false;
          break;
        }
        c += runBest[j];
        cov |= uint64_t(1) << runLayer[j];
        rChoice[rs * nc + j] = runLayer[j];
      }
      rBase[rs] = c;
      rCov[rs] = cov;
      rOk[rs] = ok;
    }
  }
  rOrder.clear();
  for (int rs = 0; rs < static_cast<int>(LL); ++rs) {
    if (rOk[rs]) {
      rOrder.push_back(rs);
    }
  }
  sortByBase(rOrder, rBase);
}

// pattern3DNetLambdaResolveNode: the body of the helper resolveNode of pattern3DNet.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto pattern3DNetLambdaResolveNode(T0 &L, T1 &kInf, T2 &sc, T3 &isPin, T4 &keyNode, T5 &rBase, T6 &rCov, T7 &rOrder, T8 &rChoice, T9 &keyNonneg, int k, int ref) {
  using namespace p3d;
  const double *vd = &sc.keyVd[static_cast<size_t>(k) * L];
  int loMax = ref < L ? ref : L - 1, hiMin = ref < L ? ref : 0;
  int kn = keyNode[k];
  if (isPin(kn)) {
    loMax = std::min(loMax, sc.pinLo[kn]);
    hiMin = std::max(hiMin, sc.pinHi[kn]);
  }
  double bestCost = kInf;
  int bestRs = -1;
  const uint64_t refBit = ref < L ? uint64_t(1) << ref : 0;
  for (int rs : rOrder) {
    const int lo = rs / L, hi = rs % L;
    if (lo > loMax || hi < hiMin) {
      continue;
    }
    if (keyNonneg && rBase[rs] > bestCost) {
      break;
    }
    double c = rBase[rs];
    const uint64_t cov = rCov[rs] | refBit;
    for (int z = std::max(lo, 1); z < hi; ++z) {
      if (!(cov & (uint64_t(1) << z))) {
        c += vd[z];
      }
    }
    if (c < bestCost || (bestRs >= 0 && c == bestCost && rs < bestRs)) {
      bestCost = c;
      bestRs = rs;
    }
  }
  const int pb = sc.pieceBegin[k], nc = sc.pieceEnd[k] - pb;
  size_t slot = static_cast<size_t>(k) * (L + 1) + ref;
  sc.nodeCost[slot] = bestCost;
  sc.nodeLo[slot] = bestRs >= 0 ? bestRs / L : 0;
  sc.nodeHi[slot] = bestRs >= 0 ? bestRs % L : 0;
  // a never-improved resolution keeps an empty choice, as NodeSol did
  int *out = &sc.childLayer[sc.childOff[k] + ref * nc];
  for (int j = 0; j < nc; ++j) {
    out[j] = bestRs < 0 ? 0 : rChoice[static_cast<size_t>(bestRs) * nc + j];
  }
}

struct Pattern3DNetPart16CasePieceBias {
  const double *b = tLayerBias;
  double m = tLayerBiasMax;
  ~Pattern3DNetPart16CasePieceBias() {
    tLayerBias = b;
    tLayerBiasMax = m;
  }
};

// pattern3DNetPart16Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart16CasePart1(T0 &L, T1 &prepareNode, T2 &resolveNode, T3 &k) {
  using namespace p3d;
  prepareNode(k);
  if (k != 0) {
    for (int ref = 0; ref < L; ++ref) {
      resolveNode(k, ref);
    }
  } else {
    resolveNode(0, L);
  }
}

// pattern3DNetPart16Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart16CasePart2(T0 &L, T1 &keyRows, T2 &keyMax, T3 &k) {
  using namespace p3d;
  if (!keyRows.empty()) {
    tLayerBias = keyRows.data() + static_cast<size_t>(k) * static_cast<size_t>(L);
    tLayerBiasMax = keyMax[static_cast<size_t>(k)];
  }
}

// pattern3DNetPart16CasePart3Case, part 1: pd36route: each inner corner's via-demand row, once per alt.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void pattern3DNetPart16CasePart3CasePart1(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd, T9 &width, T10 &candidates, T11 &viaDemandRow, T12 &a, T13 &al, T14 &R) {
  using namespace p3d;
  sc.rc.assign(R * L, kInf);
  for (size_t r = 0; r < R; ++r) {
    bool hr = al[r].y == al[r + 1].y;
    for (int l : candidates(hr)) {
      sc.rc[r * L + l] = runCost(g, ru, al[r], al[r + 1], l, width);
    }
  }
  // pd36route: each inner corner's via-demand row, once per alt.
  sc.cornerVd.assign(R * L, 0.0);
  for (size_t r = 1; r < R; ++r) {
    viaDemandRow(al[r].x, al[r].y, &sc.cornerVd[r * L]);
  }
  if (p3dDumpThis) { // Part 264 (trace only)
    std::copy(sc.rc.begin(), sc.rc.end(), dumpRc.begin() + dumpOff[a]);
    std::copy(sc.cornerVd.begin(), sc.cornerVd.end(), dumpVd.begin() + dumpOff[a]);
  }
}

/// The vias of the corner before run r, from layer la to lb: their own cost and the demand at the layers between.
GR_INLINE inline double cornerViaCost(const Pattern3DNetScratch &sc, int L, size_t r, double base, int la, int lb) {
  double c = base + sc.rc[r * L + lb] + p3d::viaUnit() * std::abs(la - lb);
  for (int z = std::max(std::min(la, lb) + 1, 1); z < std::max(la, lb); ++z) {
    c += sc.cornerVd[r * L + z];
  }
  return c;
}

/// One step of the program: the least cost of having run r on each layer (sc.nxtD), from run r - 1's (sc.curD).
GR_INLINE inline void stepToRun(Pattern3DNetScratch &sc, int L, double kInf, size_t r) {
  sc.nxtD.assign(L, kInf);
  for (int la = 0; la < L; ++la) {
    if (sc.curD[la] >= kInf) {
      continue;
    }
    for (int lb = 0; lb < L; ++lb) {
      if (sc.rc[r * L + lb] >= kInf) {
        continue;
      }
      const double c = cornerViaCost(sc, L, r, sc.curD[la], la, lb);
      if (c < sc.nxtD[lb]) {
        sc.nxtD[lb] = c;
        sc.from[r * L + lb] = la;
      }
    }
  }
}

/// Stores the costs of an alternative whose first run is on layer lf, one per last layer, and every run's layer.
GR_INLINE inline void storeAltLayers(const Pattern3DNetScratch &sc, int L, double kInf, size_t R, int lf, double *ah, int *alay) {
  for (int ll = 0; ll < L; ++ll) {
    if (sc.curD[ll] >= kInf) {
      continue;
    }
    ah[lf * L + ll] = sc.curD[ll];
    int *lay = &alay[static_cast<size_t>(lf * L + ll) * R];
    lay[R - 1] = ll;
    for (size_t r = R - 1; r > 0; --r) {
      lay[r - 1] = sc.from[r * L + lay[r]];
    }
  }
}

/// An alternative's least cost for each first and last layer (ah), and the layers of its R runs (alay).
inline void solveAltLayers(Pattern3DNetScratch &sc, int L, double kInf, size_t R, double *ah, int *alay) {
  for (int lf = 0; lf < L; ++lf) {
    if (sc.rc[lf] >= kInf) {
      continue;
    }
    sc.curD.assign(L, kInf);
    sc.from.assign(R * L, -1);
    sc.curD[lf] = sc.rc[lf];
    for (size_t r = 1; r < R; ++r) {
      stepToRun(sc, L, kInf, r);
      sc.curD.swap(sc.nxtD);
    }
    storeAltLayers(sc, L, kInf, R, lf, ah, alay);
  }
}

// pattern3DNetPart16CasePart3Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void pattern3DNetPart16CasePart3CasePart3(T0 &L, T1 &kInf, T2 &sc, T3 &k, T4 &p, T5 &ah, T6 &ai) {
  using namespace p3d;
  for (int lf = 0; lf < L; ++lf) {
    for (int ll = 0; ll < L; ++ll) {
      double nk = sc.nodeCost[static_cast<size_t>(k) * (L + 1) + ll];
      if (ah[lf * L + ll] >= kInf || nk >= kInf) {
        continue;
      }
      double c = ah[lf * L + ll] + nk;
      if (c < sc.G[p * L + lf]) {
        sc.G[p * L + lf] = c;
        sc.gAlt[p * L + lf] = ai;
        sc.gLast[p * L + lf] = ll;
      }
    }
  }
}

// pattern3DNetPart16CasePart3Case: the body of a loop of pattern3DNetPart16CasePart3.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void pattern3DNetPart16CasePart3Case(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd, T9 &width, T10 &candidates, T11 &viaDemandRow, T12 &k, T13 &p, T14 &a) {
  using namespace p3d;
  const Point *al = &sc.corners[sc.cornerBegin[a]];
  const size_t R = static_cast<size_t>(sc.cornerBegin[a + 1] - sc.cornerBegin[a]) - 1;
  pattern3DNetPart16CasePart3CasePart1(g, ru, L, kInf, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, a, al, R);
  double *ah = &sc.altH[static_cast<size_t>(a) * L * L];
  int *alay = &sc.altLay[sc.layOff[a]];
  solveAltLayers(sc, L, kInf, R, ah, alay);
  const int ai = a - sc.altBegin[p];
  pattern3DNetPart16CasePart3CasePart3(L, kInf, sc, k, p, ah, ai);
}

// pattern3DNetPart16Case, part 3: pd36route: each inner corner's via-demand row, once per alt.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void pattern3DNetPart16CasePart3(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd, T9 &width, T10 &candidates, T11 &viaDemandRow, T12 &k, T13 &p) {
  using namespace p3d;
  for (int a = sc.altBegin[p]; a < sc.altBegin[p + 1]; ++a) {
    pattern3DNetPart16CasePart3Case(g, ru, L, kInf, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, k, p, a);
  }
}

// pattern3DNetPart16Case: the body of a loop of pattern3DNetPart16.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> bool pattern3DNetPart16Case(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &keyRows, T6 &keyMax, T7 &p3dDumpThis, T8 &dumpOff, T9 &dumpRc, T10 &dumpVd, T11 &width, T12 &candidates, T13 &viaDemandRow, T14 &prepareNode, T15 &resolveNode, T16 &k) {
  using namespace p3d;
  Pattern3DNetPart16CasePieceBias pieceBias; // Part 227: its runs priced with the piece's own row (restored after the piece)
  pattern3DNetPart16CasePart1(L, prepareNode, resolveNode, k);
  if (k == 0) {
    return true;
  }
  const size_t p = static_cast<size_t>(sc.parentPiece[k]);
  pattern3DNetPart16CasePart2(L, keyRows, keyMax, k);
  pattern3DNetPart16CasePart3(g, ru, L, kInf, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, k, p);
  return false;
}

// pattern3DNet, part 16: the piece ending at k: compute G
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> void pattern3DNetPart16(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &K, T6 &keyRows, T7 &keyMax, T8 &p3dDumpThis, T9 &dumpOff, T10 &dumpRc, T11 &dumpVd, T12 &width, T13 &candidates, T14 &viaDemandRow, T15 &prepareNode, T16 &resolveNode) {
  using namespace p3d;
  for (int k = K - 1; k >= 0; --k) {
    if (pattern3DNetPart16Case(g, ru, L, kInf, sc, keyRows, keyMax, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, prepareNode, resolveNode, k)) {
      break;
    }
  }
}

// pattern3DNet, part 17: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void pattern3DNetPart17(T0 &dumpT0, T1 &L, T2 &kInf, T3 &sc, T4 &isPin, T5 &xOf, T6 &yOf, T7 &keyNode, T8 &P, T9 &K, T10 &p3dDumpThis, T11 &dumpT1, T12 &dumpRc, T13 &dumpVd, T14 &dumpT2, T15 &p3dDumpWriter) {
  using namespace p3d;
  if (p3dDumpThis) {
    p3dDumpWriter.f = [&]() {
      const DumpClock::time_point t3 = DumpClock::now();
      auto ns = [](DumpClock::duration d) {
        return static_cast<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
      };
      const long long k = gP3dDump.written.fetch_add(1, std::memory_order_relaxed);
      std::ofstream f(gP3dDump.prefix + "." + std::to_string(k) + ".bin", std::ios::binary);
      auto i32 = [&](int32_t v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
      auto f64 = [&](double v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
      auto i64 = [&](long long v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
      const int na = static_cast<int>(sc.cornerBegin.size()) - 1;
      i32(0x31443350); // "P3D1"
      i32(L);
      i32(K);
      i32(static_cast<int32_t>(P));
      i32(na);
      i32(mode2008() ? 1 : 0);
      f64(viaUnit());
      f64(kInf);
      for (int k2 = 0; k2 < K; ++k2) {
        const int kn = keyNode[k2];
        i32(xOf(sc.keys[k2]));
        i32(yOf(sc.keys[k2]));
        i32(isPin(kn) ? sc.pinLo[kn] : -1);
        i32(isPin(kn) ? sc.pinHi[kn] : -1);
        i32(sc.pieceBegin[k2]);
        i32(sc.pieceEnd[k2]);
      }
      for (size_t p = 0; p < P; ++p) {
        i32(sc.pieceChild[p]);
        i32(sc.altBegin[p]);
      }
      i32(sc.altBegin[P]);
      for (int a = 0; a <= na; ++a) {
        i32(sc.cornerBegin[a]);
      }
      for (int c = 0; c < sc.cornerBegin[na]; ++c) {
        i32(sc.corners[c].x);
        i32(sc.corners[c].y);
      }
      for (double v : dumpRc) {
        f64(v);
      }
      for (double v : dumpVd) {
        f64(v);
      }
      for (int k2 = 0; k2 < K; ++k2) {
        for (int z = 0; z < L; ++z) {
          f64(sc.keyVd[static_cast<size_t>(k2) * L + z]);
        }
      }
      f64(sc.nodeCost[static_cast<size_t>(L)]);
      for (size_t q = 0; q < P * L; ++q) {
        f64(sc.G[q]);
      }
      for (size_t q = 0; q < P * L; ++q) {
        i32(sc.gAlt[q]);
      }
      for (size_t q = 0; q < P * L; ++q) {
        i32(sc.gLast[q]);
      }
      i64(ns(dumpT1 - dumpT0));
      i64(ns(dumpT2 - dumpT1));
      i64(ns(t3 - dumpT2));
    };
  }
}

// pattern3DNet, part 18: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetPart18(T0 &L, T1 &sc, T2 &xOf, T3 &yOf, T4 &segs, T5 &emitStack) {
  using namespace p3d;
  sc.todo.assign(1, {0, L}); // (key, ref)
  while (!sc.todo.empty()) {
    auto [k, ref] = sc.todo.back();
    sc.todo.pop_back();
    size_t slot = static_cast<size_t>(k) * (L + 1) + ref;
    emitStack(xOf(sc.keys[k]), yOf(sc.keys[k]), sc.nodeLo[slot], sc.nodeHi[slot]);
    const int pb = sc.pieceBegin[k], nc = sc.pieceEnd[k] - pb;
    const int *chosen = &sc.childLayer[sc.childOff[k] + ref * nc];
    for (int j = 0; j < nc; ++j) {
      int p = pb + j, lf = chosen[j];
      int ai = sc.gAlt[static_cast<size_t>(p) * L + lf], ll = sc.gLast[static_cast<size_t>(p) * L + lf];
      int a = sc.altBegin[p] + ai;
      const Point *al = &sc.corners[sc.cornerBegin[a]];
      const size_t R = static_cast<size_t>(sc.cornerBegin[a + 1] - sc.cornerBegin[a]) - 1;
      const int *lay = &sc.altLay[sc.layOff[a] + static_cast<size_t>(lf * L + ll) * R];
      for (size_t r = 0; r < R; ++r) {
        Point pa = al[r], pq = al[r + 1];
        segs.push_back({std::min(pa.x, pq.x), std::min(pa.y, pq.y), lay[r], std::max(pa.x, pq.x), std::max(pa.y, pq.y), lay[r]});
        if (r > 0 && lay[r - 1] != lay[r]) {
          emitStack(pa.x, pa.y, std::min(lay[r - 1], lay[r]), std::max(lay[r - 1], lay[r]));
        }
      }
      sc.todo.push_back({sc.pieceChild[p], ll});
    }
  }
}

// pattern3DNetLambdaChargeSegs: the body of the helper chargeSegs of pattern3DNet.
template <class T0, class T1, class T2, class T3> auto pattern3DNetLambdaChargeSegs(T0 &g, T1 &ru, T2 &rvu, T3 &rn, const std::vector<Seg> &ss, NetCharge &c) {
  using namespace p3d;
  for (const Seg &s : ss) {
    if (s.l1 == s.l2) {
      int am = rn.net->minWidth + g.minSpacing[s.l1];
      if (s.y1 == s.y2) {
        for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
          size_t idx = g.hIndex(x, s.y1, s.l1);
          ru.h[idx] += am;
          c.ruH.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(am)});
        }
      } else {
        for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
          size_t idx = g.vIndex(s.x1, y, s.l1);
          ru.v[idx] += am;
          c.ruV.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(am)});
        }
      }
    } else {
      for (int l = std::min(s.l1, s.l2); l < std::max(s.l1, s.l2); ++l) {
        size_t idx = viaIndex(g, s.x1, s.y1, l);
        rvu.usage[idx] += 1;
        c.rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
    }
  }
  chargeViaDemand(g, ru, ss, &c);
}

// pattern3DNetLambdaBuildStepAB: the body of the helper buildStepAB of pattern3DNet.
// pattern3DNetLambdaBuildStepAB, part 1: the next statements of the test
template <class T0> void pattern3DNetLambdaBuildStepABPart1(T0 &stepAB) {
  using namespace p3d;
  stepAB.clear();
}

// pattern3DNetLambdaBuildStepAB, part 2: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetLambdaBuildStepABPart2(T0 &id, T1 &at, T2 &nb) {
  id.clear();
  at.clear();
  nb.clear();
}

// pattern3DNetLambdaBuildStepAB, part 3: the next statements of the test
template <class T0> void pattern3DNetLambdaBuildStepABPart3(T0 &seen) {
  seen.clear();
}

// pattern3DNetLambdaBuildStepAB, part 4: the next statements of the test
template <class T0, class T1> void pattern3DNetLambdaBuildStepABPart4(T0 &ss, T1 &link) {
  for (const Seg &sg : ss) {
    if (sg.l1 != sg.l2) {
      continue;
    }
    if (sg.y1 == sg.y2) {
      for (int x = std::min(sg.x1, sg.x2); x < std::max(sg.x1, sg.x2); ++x) {
        link(x, sg.y1, x + 1, sg.y1, true);
      }
    } else {
      for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
        link(sg.x1, y, sg.x1, y + 1, false);
      }
    }
  }
}

// pattern3DNetLambdaBuildStepAB, part 5: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetLambdaBuildStepABPart5(T0 &N, T1 &cap, T2 &crit) {
  cap.assign(N, 0.0);
  crit.assign(N, 0.0);
}

// pattern3DNetLambdaBuildStepAB, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetLambdaBuildStepABPart6(T0 &nb, T1 &it, T2 &N, T3 &order, T4 &parent, T5 &len) {
  parent.assign(N, -2);
  len.assign(N, 1);
  order.assign(1, it->second);
  parent[static_cast<size_t>(it->second)] = -1;
  for (size_t q = 0; q < order.size(); ++q) {
    for (int v : nb[static_cast<size_t>(order[q])]) {
      if (parent[static_cast<size_t>(v)] == -2) {
        parent[static_cast<size_t>(v)] = order[q];
        order.push_back(v);
      }
    }
  }
}

// pattern3DNetLambdaBuildStepAB, part 7: a cycle's closing step is not a tree edge: it is weighed like the tree step into its far end
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void pattern3DNetLambdaBuildStepABPart7(T0 &tte, T1 &stepAB, T2 &stepKey, T3 &at, T4 &nb, T5 &N, T6 &order, T7 &parent, T8 &len, T9 &cap, T10 &crit, T11 &A, T12 &B) {
  gTimingTree.nodeAB(*tte, order, parent, len, cap, crit, A, B);
  for (size_t q = 1; q < order.size(); ++q) {
    const size_t v = static_cast<size_t>(order[q]), u = static_cast<size_t>(parent[v]);
    const bool h = at[u].y == at[v].y;
    stepAB[stepKey(std::min(at[u].x, at[v].x), std::min(at[u].y, at[v].y), h)] = {A[v], B[v]};
  }
  // a cycle's closing step is not a tree edge: it is weighed like the tree step into its far end
  for (size_t a = 0; a < N; ++a) {
    for (int v : nb[a]) {
      const size_t b = static_cast<size_t>(v);
      const bool h = at[a].y == at[b].y;
      const long long sk = stepKey(std::min(at[a].x, at[b].x), std::min(at[a].y, at[b].y), h);
      if (!stepAB.count(sk)) {
        stepAB[sk] = {A[b], B[b]};
      }
    }
  }
}

template <class T0, class T1, class T2, class T3> auto pattern3DNetLambdaBuildStepAB(T0 &rn, T1 &tte, T2 &stepAB, T3 &stepKey, const std::vector<Seg> &ss) -> bool {
  pattern3DNetLambdaBuildStepABPart1(stepAB);
  if (!tte) {
    return false;
  }
  static thread_local std::unordered_map<long long, int> id;
  static thread_local std::vector<Point> at;
  static thread_local std::vector<std::vector<int>> nb;
  pattern3DNetLambdaBuildStepABPart2(id, at, nb);
  auto node = [&](int x, int y) {
    auto ins = id.emplace(key2(x, y), static_cast<int>(at.size()));
    if (ins.second) {
      at.push_back({x, y});
      nb.emplace_back();
    }
    return ins.first->second;
  };
  static thread_local std::unordered_set<long long> seen;
  pattern3DNetLambdaBuildStepABPart3(seen);
  auto link = [&](int x1, int y1, int x2, int y2, bool h) {
    if (!seen.insert(stepKey(std::min(x1, x2), std::min(y1, y2), h)).second) {
      return; // the same step on another layer
    }
    const int a = node(x1, y1), b = node(x2, y2);
    nb[static_cast<size_t>(a)].push_back(b);
    nb[static_cast<size_t>(b)].push_back(a);
  };
  pattern3DNetLambdaBuildStepABPart4(ss, link);
  const std::vector<Pin> &pns = rn.net->pins;
  auto it = id.find(key2(pns[0].x, pns[0].y));
  if (it == id.end()) {
    return false;
  }
  const size_t N = at.size();
  static thread_local std::vector<int> order, parent, len;
  static thread_local std::vector<double> cap, crit;
  pattern3DNetLambdaBuildStepABPart5(N, cap, crit);
  for (uint32_t q = tte->s0; q < tte->s1; ++q) {
    const TimingTree::Sink &sk = gTimingTree.sinks[q];
    if (static_cast<size_t>(sk.pin) >= pns.size()) {
      return false;
    }
    auto jt = id.find(key2(pns[static_cast<size_t>(sk.pin)].x, pns[static_cast<size_t>(sk.pin)].y));
    if (jt == id.end()) {
      return false;
    }
    cap[static_cast<size_t>(jt->second)] += sk.cap;
    crit[static_cast<size_t>(jt->second)] += sk.crit;
  }
  pattern3DNetLambdaBuildStepABPart6(nb, it, N, order, parent, len);
  for (size_t v = 0; v < N; ++v) {
    if (parent[v] == -2) { // wire not connected to the driver: judge with the net's row
      return false;
    }
  }
  static thread_local std::vector<double> A, B;
  pattern3DNetLambdaBuildStepABPart7(tte, stepAB, stepKey, at, nb, N, order, parent, len, cap, crit, A, B);
  return true;
}

// pattern3DNetLambdaStepBias: the body of the helper stepBias of pattern3DNet.
template <class T0, class T1, class T2> auto pattern3DNetLambdaStepBias(T0 &tte, T1 &stepAB, T2 &stepKey, bool useAB, int x, int y, bool h, int l, long long demand, double capT) -> double {
  using namespace p3d;
  if (useAB) {
    auto it = stepAB.find(stepKey(x, y, h));
    if (it != stepAB.end()) {
      const TimingTree &tt = gTimingTree;
      auto w = [&](size_t z) { return tt.rowAt(*tte, it->second.first, it->second.second, z); };
      if (gTiming.gate && static_cast<double>(demand) > 2.0 * capT) {
        double mx = 0;
        for (size_t z = 0; z < tt.R.size(); ++z) {
          mx = std::max(mx, w(z));
        }
        return mx;
      }
      return w(static_cast<size_t>(l));
    }
  }
  return layerBiasAt(l, demand, capT);
}

// pattern3DNetLambdaWlAndVias: the body of the helper wlAndVias of pattern3DNet.
template <class T0, class T1, class T2, class T3, class T4> auto pattern3DNetLambdaWlAndVias(T0 &g, T1 &ru, T2 &tte, T3 &buildStepAB, T4 &stepBias, const std::vector<Seg> &ss) {
  using namespace p3d;
  const bool useAB = tte && tLayerBias && !mode2008() && buildStepAB(ss);
  double t = 0;
  for (const Seg &s : ss) {
    if (s.l1 != s.l2) {
      t += viaUnit() * std::abs(s.l2 - s.l1);
      continue;
    }
    // Part 133: a critical net's wire is weighed as the DP weighed it
    // (usage here already holds the net being judged)
    const bool biased = tLayerBias && !mode2008();
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        const size_t idx = g.hIndex(x, s.y1, s.l1);
        const double mult = biased ? 1.0 + stepBias(useAB, x, s.y1, true, s.l1, ru.h[idx], gScore.capOf(true, idx)) : 1.0;
        t += mult * wlEdge(true, x, s.y1);
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        const size_t idx = g.vIndex(s.x1, y, s.l1);
        const double mult = biased ? 1.0 + stepBias(useAB, s.x1, y, false, s.l1, ru.v[idx], gScore.capOf(false, idx)) : 1.0;
        t += mult * wlEdge(false, s.x1, y);
      }
    }
  }
  return t;
}

// pattern3DNet, part 19: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart19(T0 &segs, T1 &chargeSegs, T2 &fresh) {
  using namespace p3d;
  chargeSegs(segs, fresh);
}

// pattern3DNet, part 20: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart20(T0 &ru, T1 &rvu, T2 &charge, T3 &fresh) {
  using namespace p3d;
  undoCharge(ru, rvu, fresh);
  applyCharge(ru, rvu, charge);
}

// pattern3DNet, part 21: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetPart21(T0 &ru, T1 &rvu, T2 &rn, T3 &charge, T4 &gainOut, T5 &segs, T6 &fresh, T7 &sNew, T8 &sOld) {
  using namespace p3d;
  undoCharge(ru, rvu, charge);
  applyCharge(ru, rvu, fresh);
  charge = std::move(fresh);
  rn.segs = std::move(segs);
  gainOut += sOld - sNew;
}
