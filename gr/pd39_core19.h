// pd39_core19.h -- part 19 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 16780-17505 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// Fills the timing rows of the net's key nodes, when it has a timing entry and every sink lies on a key node.
inline void fillKeyRows(const RoutedNet &rn, Pattern3DNetScratch &sc) {
  if (!sc.tte || static_cast<size_t>(sc.L) != gTimingTree.R.size()) {
    return;
  }
  static thread_local std::vector<int> kOrder, kParent, kLen;
  static thread_local std::vector<double> kCap, kCrit;
  kCap.assign(sc.K, 0.0);
  kCrit.assign(sc.K, 0.0);
  const std::vector<Pin> &pns = rn.net->pins;
  for (uint32_t q = sc.tte->s0; q < sc.tte->s1; ++q) {
    const TimingTree::Sink &sk = gTimingTree.sinks[q];
    const size_t pin = static_cast<size_t>(sk.pin);
    const int v = pin < pns.size() ? sc.nodeOf(key2(pns[pin].x, pns[pin].y)) : -1;
    const int ki = v < 0 ? -1 : sc.keyIdx[v];
    if (ki < 0) {
      gTimingTree.fellBack.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    kCap[static_cast<size_t>(ki)] += sk.cap;
    kCrit[static_cast<size_t>(ki)] += sk.crit;
  }
  kOrder.resize(sc.K); // the key tree's root is pin 0's node, the driver; keys are discovered parent first
  std::iota(kOrder.begin(), kOrder.end(), 0);
  kParent.assign(sc.K, -1);
  kLen.assign(sc.K, 0);
  for (int k = 1; k < sc.K; ++k) {
    kParent[k] = sc.pieceParent[sc.parentPiece[k]];
    kLen[k] = sc.pieceLen[sc.parentPiece[k]];
  }
  gTimingTree.edgeRows(*sc.tte, {kOrder, kParent, kLen, kCap, kCrit}, sc.keyRows, sc.keyMax);
  gTimingTree.used.fetch_add(1, std::memory_order_relaxed);
}

/// Restores the layer bias after a piece was priced (piece bias).
struct Pattern3DNetPart16CasePieceBias {
  const double *b = tLayerBias; ///< b: the bias row to put back
  double m = tLayerBiasMax; ///< m: its largest value
  /// Restores the bias.
  ~Pattern3DNetPart16CasePieceBias() {
    tLayerBias = b;
    tLayerBiasMax = m;
  }
};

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

#include "pd39_p3d_dump.h"
#include "pd39_p3d_solve.h"
#include "pd39_p3d_judge.h"
