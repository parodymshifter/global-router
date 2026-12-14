// p3d_metal_bench.mm -- how much of pd39route's 3D pattern pass a GPU could take, measured on real problems
// (HISTORY_COST_SWEEP.md Part 264). A measurement tool, not part of any router: it reads instances dumped by pd39route
// (PD39ROUTE_P3D_DUMP: one pattern3DNet call's key nodes, pieces and alternative shapes, every run's wire cost per layer
// and every corner's and key node's via-demand costs as the router priced them, the program's answer, and the call's
// time in three parts), solves each on the CPU and on the GPU, checks the answers, and times both.
//
//   router:  the call's own time, split as the router measured it: tree (build the net's tree, pieces, alternatives),
//            dp (rip-up, pricing every run and corner from the grid, and the dynamic program), rest (traceback,
//            charging the new route, judging old against new).
//   CPU ref: the dynamic program alone (no pricing: the dumped costs), ported line for line, in double. Its answer --
//            the root's cost and every piece's best cost, alternative and last layer per first layer -- must equal the
//            dumped one bit for bit; that is the check that the dump and the port are both right.
//   CPU prune: the same program and answer, a node's via-stack ranges built once per node by a running minimum per
//            child and tried cheapest first with an exact stop (Part 264's layer-assignment pruning); in a chain, a
//            transition already no cheaper than the best into its layer skips its corner's via terms when they are all
//            >= 0 (float addition is monotone, so they cannot bring it below).
//   GPU:     the same program in float (Apple GPUs have no double), one SIMD group (32 lanes) per call: key nodes
//            leaves first; a node's (parent layer, range) pairs over the lanes, then each piece's (alternative, first
//            layer) chains over the lanes. Its answer is compared with the CPU's (same choices everywhere, and the root
//            cost's relative error).
//
//   ./p3d_metal_bench [--batch N] [--repeat 5] [--no-gpu] [--list FILE] FILE.bin...
//
// Build (Command Line Tools only; the kernel is compiled at run time from the source below):
//   clang++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -fobjc-arc p3d_metal_bench.mm -o p3d_metal_bench \
//       -framework Foundation -framework Metal
//
// Licence: Apache-2.0 (LICENSE).

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------------------------------------------------
// The instance (layout written by pattern3DNet under PD39ROUTE_P3D_DUMP)

struct P3 {
  std::string file;
  int L = 0, K = 0, P = 0, na = 0, m08 = 0;
  double vu = 0, kInf = 0;
  std::vector<int> kx, ky, pinLo, pinHi, pb, pe; // per key
  std::vector<int> pc, ab;                       // per piece: child key, first alt (ab has P + 1)
  std::vector<int> cb;                           // per alt: first corner (na + 1)
  std::vector<int> cx, cy;                       // corners
  std::vector<int> off;                          // per alt: offset of its R x L rows (na + 1)
  std::vector<double> rc, vd, keyVd;             // run costs, corner via demand (by alt), key via demand
  double root = 0;
  std::vector<double> G;
  std::vector<int> gA, gL;
  long long tTree = 0, tDp = 0, tRest = 0;
  int runs() const { return off[na] / L; }
};

static bool load(const std::string &fn, P3 &p) {
  std::ifstream f(fn, std::ios::binary);
  if (!f)
    return false;
  auto i32 = [&]() {
    int32_t v = 0;
    f.read(reinterpret_cast<char *>(&v), sizeof v);
    return static_cast<int>(v);
  };
  auto f64 = [&]() {
    double v = 0;
    f.read(reinterpret_cast<char *>(&v), sizeof v);
    return v;
  };
  auto i64 = [&]() {
    long long v = 0;
    f.read(reinterpret_cast<char *>(&v), sizeof v);
    return v;
  };
  p.file = fn;
  if (i32() != 0x31443350)
    return false;
  p.L = i32();
  p.K = i32();
  p.P = i32();
  p.na = i32();
  p.m08 = i32();
  p.vu = f64();
  p.kInf = f64();
  if (p.L <= 0 || p.L > 16 || p.K <= 0 || p.P < 0 || p.na < 0)
    return false;
  for (std::vector<int> *v : {&p.kx, &p.ky, &p.pinLo, &p.pinHi, &p.pb, &p.pe})
    v->resize(p.K);
  for (int k = 0; k < p.K; ++k) {
    p.kx[k] = i32();
    p.ky[k] = i32();
    p.pinLo[k] = i32();
    p.pinHi[k] = i32();
    p.pb[k] = i32();
    p.pe[k] = i32();
  }
  p.pc.resize(p.P);
  p.ab.resize(p.P + 1);
  for (int q = 0; q < p.P; ++q) {
    p.pc[q] = i32();
    p.ab[q] = i32();
  }
  p.ab[p.P] = i32();
  p.cb.resize(p.na + 1);
  for (int a = 0; a <= p.na; ++a)
    p.cb[a] = i32();
  const int nc = p.cb[p.na];
  p.cx.resize(nc);
  p.cy.resize(nc);
  for (int c = 0; c < nc; ++c) {
    p.cx[c] = i32();
    p.cy[c] = i32();
  }
  p.off.assign(p.na + 1, 0);
  for (int a = 0; a < p.na; ++a)
    p.off[a + 1] = p.off[a] + (p.cb[a + 1] - p.cb[a] - 1) * p.L;
  p.rc.resize(p.off[p.na]);
  p.vd.resize(p.off[p.na]);
  for (double &v : p.rc)
    v = f64();
  for (double &v : p.vd)
    v = f64();
  p.keyVd.resize(static_cast<size_t>(p.K) * p.L);
  for (double &v : p.keyVd)
    v = f64();
  p.root = f64();
  p.G.resize(static_cast<size_t>(p.P) * p.L);
  p.gA.resize(p.G.size());
  p.gL.resize(p.G.size());
  for (double &v : p.G)
    v = f64();
  for (int &v : p.gA)
    v = i32();
  for (int &v : p.gL)
    v = i32();
  p.tTree = i64();
  p.tDp = i64();
  p.tRest = i64();
  return static_cast<bool>(f);
}

// ---------------------------------------------------------------------------------------------------------------------
// CPU reference: pattern3DNet's dynamic program, line for line, on the dumped costs.

struct Sol {
  double root = 0;
  std::vector<double> G;
  std::vector<int> gA, gL;
};

static void solveRef(const P3 &p, Sol &s) {
  const int L = p.L, K = p.K, P = p.P;
  const double kInf = p.kInf;
  static thread_local std::vector<int> parentPiece, ch, bestCh, from;
  static thread_local std::vector<double> nodeCost, curD, nxtD, altH;
  parentPiece.assign(K, -1);
  for (int q = 0; q < P; ++q)
    parentPiece[p.pc[q]] = q;
  s.G.assign(static_cast<size_t>(P) * L, kInf);
  s.gA.assign(s.G.size(), -1);
  s.gL.assign(s.G.size(), -1);
  nodeCost.assign(static_cast<size_t>(K) * (L + 1), 0.0);
  auto resolveNode = [&](int k, int ref) {
    const double *vd = &p.keyVd[static_cast<size_t>(k) * L];
    int loMax = ref < L ? ref : L - 1, hiMin = ref < L ? ref : 0;
    if (p.pinLo[k] >= 0) {
      loMax = std::min(loMax, p.pinLo[k]);
      hiMin = std::max(hiMin, p.pinHi[k]);
    }
    double bestCost = kInf;
    const int pb = p.pb[k], nc = p.pe[k] - pb;
    ch.assign(nc, -1);
    bestCh.clear();
    for (int lo = 0; lo <= loMax; ++lo)
      for (int hi = std::max(hiMin, lo); hi < L; ++hi) {
        double c = p.vu * (hi - lo);
        std::fill(ch.begin(), ch.end(), -1);
        bool ok = true;
        for (int j = 0; j < nc && ok; ++j) {
          double b = kInf;
          const double *Gp = &s.G[static_cast<size_t>(pb + j) * L];
          for (int l = lo; l <= hi; ++l)
            if (Gp[l] < b) {
              b = Gp[l];
              ch[j] = l;
            }
          if (b >= kInf)
            ok = false;
          else
            c += b;
        }
        if (!ok)
          continue;
        for (int z = std::max(lo, 1); z < hi; ++z) {
          bool cov = ref < L && z == ref;
          for (int l : ch)
            cov = cov || l == z;
          if (!cov)
            c += vd[z];
        }
        if (c < bestCost) {
          bestCost = c;
          bestCh = ch;
        }
      }
    nodeCost[static_cast<size_t>(k) * (L + 1) + ref] = bestCost;
  };
  for (int k = K - 1; k >= 0; --k) {
    if (k != 0)
      for (int ref = 0; ref < L; ++ref)
        resolveNode(k, ref);
    else
      resolveNode(0, L);
    if (k == 0)
      break;
    const size_t q = static_cast<size_t>(parentPiece[k]);
    for (int a = p.ab[q]; a < p.ab[q + 1]; ++a) {
      const size_t R = static_cast<size_t>(p.cb[a + 1] - p.cb[a]) - 1;
      const double *rc = &p.rc[p.off[a]], *cvd = &p.vd[p.off[a]];
      altH.assign(static_cast<size_t>(L) * L, kInf);
      for (int lf = 0; lf < L; ++lf) {
        if (rc[lf] >= kInf)
          continue;
        curD.assign(L, kInf);
        from.assign(R * L, -1);
        curD[lf] = rc[lf];
        for (size_t r = 1; r < R; ++r) {
          nxtD.assign(L, kInf);
          for (int la = 0; la < L; ++la) {
            if (curD[la] >= kInf)
              continue;
            for (int lb = 0; lb < L; ++lb) {
              if (rc[r * L + lb] >= kInf)
                continue;
              double c = curD[la] + rc[r * L + lb] + p.vu * std::abs(la - lb);
              for (int z = std::max(std::min(la, lb) + 1, 1); z < std::max(la, lb); ++z)
                c += cvd[r * L + z];
              if (c < nxtD[lb]) {
                nxtD[lb] = c;
                from[r * L + lb] = la;
              }
            }
          }
          curD.swap(nxtD);
        }
        for (int ll = 0; ll < L; ++ll)
          if (curD[ll] < kInf)
            altH[lf * L + ll] = curD[ll];
      }
      const int ai = a - p.ab[q];
      for (int lf = 0; lf < L; ++lf)
        for (int ll = 0; ll < L; ++ll) {
          double nk = nodeCost[static_cast<size_t>(k) * (L + 1) + ll];
          if (altH[lf * L + ll] >= kInf || nk >= kInf)
            continue;
          double c = altH[lf * L + ll] + nk;
          if (c < s.G[q * L + lf]) {
            s.G[q * L + lf] = c;
            s.gA[q * L + lf] = ai;
            s.gL[q * L + lf] = ll;
          }
        }
    }
  }
  s.root = nodeCost[static_cast<size_t>(L)];
}

// CPU prune: the same program and the same answer; a node's ranges built by a running minimum per child (each child's
// first cheapest layer in [lo, hi], as the scan finds it), the covered layers as a bit mask, and the ranges tried
// cheapest base first, stopping at the first base above the best total when every via-demand term at the node is
// >= 0 (Part 264's layer-assignment pruning). Ties keep the lowest (lo, hi), the range the full scan keeps.
static void solvePrune(const P3 &p, Sol &s) {
  const int L = p.L, K = p.K, P = p.P;
  const double kInf = p.kInf;
  static thread_local std::vector<int> parentPiece, from, order, runLayer;
  static thread_local std::vector<double> nodeCost, curD, nxtD, altH, base, runBest;
  static thread_local std::vector<uint32_t> cov;
  static thread_local std::vector<char> okR, cnn;
  parentPiece.assign(K, -1);
  for (int q = 0; q < P; ++q)
    parentPiece[p.pc[q]] = q;
  s.G.assign(static_cast<size_t>(P) * L, kInf);
  s.gA.assign(s.G.size(), -1);
  s.gL.assign(s.G.size(), -1);
  nodeCost.assign(static_cast<size_t>(K) * (L + 1), 0.0);
  const int LL = L * L;
  base.resize(LL);
  cov.resize(LL);
  okR.resize(LL);
  for (int k = K - 1; k >= 0; --k) {
    const int pb = p.pb[k], nc = p.pe[k] - pb;
    const double *vd = &p.keyVd[static_cast<size_t>(k) * L];
    // the node's ranges, once (they do not depend on the parent layer)
    runBest.resize(nc);
    runLayer.resize(nc);
    for (int lo = 0; lo < L; ++lo) {
      for (int j = 0; j < nc; ++j) {
        runBest[j] = kInf;
        runLayer[j] = -1;
      }
      for (int hi = lo; hi < L; ++hi) {
        const int rs = lo * L + hi;
        double c = p.vu * (hi - lo);
        uint32_t cv = 0;
        bool ok = true;
        for (int j = 0; j < nc; ++j) {
          const double g = s.G[static_cast<size_t>(pb + j) * L + hi];
          if (g < runBest[j]) {
            runBest[j] = g;
            runLayer[j] = hi;
          }
        }
        for (int j = 0; j < nc && ok; ++j) {
          if (runBest[j] >= kInf)
            ok = false;
          else {
            c += runBest[j];
            cv |= 1u << runLayer[j];
          }
        }
        base[rs] = c;
        cov[rs] = cv;
        okR[rs] = ok;
      }
    }
    order.clear();
    for (int lo = 0; lo < L; ++lo)
      for (int hi = lo; hi < L; ++hi)
        if (okR[lo * L + hi])
          order.push_back(lo * L + hi);
    for (size_t i = 1; i < order.size(); ++i) { // stable insertion sort by base
      const int v = order[i];
      size_t j = i;
      for (; j > 0 && base[v] < base[order[j - 1]]; --j)
        order[j] = order[j - 1];
      order[j] = v;
    }
    bool nonneg = true;
    for (int z = 1; z < L; ++z)
      nonneg = nonneg && vd[z] >= 0;
    const int r0 = k == 0 ? L : 0, r1 = k == 0 ? L : L - 1;
    for (int ref = r0; ref <= r1; ++ref) {
      int loMax = ref < L ? ref : L - 1, hiMin = ref < L ? ref : 0;
      if (p.pinLo[k] >= 0) {
        loMax = std::min(loMax, p.pinLo[k]);
        hiMin = std::max(hiMin, p.pinHi[k]);
      }
      double best = kInf;
      int bestRs = -1;
      for (int rs : order) {
        const int lo = rs / L, hi = rs % L;
        if (lo > loMax || hi < hiMin)
          continue;
        if (nonneg && base[rs] > best)
          break;
        double c = base[rs];
        const uint32_t cv = cov[rs] | (ref < L ? 1u << ref : 0u);
        for (int z = std::max(lo, 1); z < hi; ++z)
          if (!(cv & (1u << z)))
            c += vd[z];
        if (c < best || (bestRs >= 0 && c == best && rs < bestRs)) {
          best = c;
          bestRs = rs;
        }
      }
      nodeCost[static_cast<size_t>(k) * (L + 1) + ref] = best;
    }
    if (k == 0)
      break;
    const size_t q = static_cast<size_t>(parentPiece[k]);
    for (int a = p.ab[q]; a < p.ab[q + 1]; ++a) {
      const size_t R = static_cast<size_t>(p.cb[a + 1] - p.cb[a]) - 1;
      const double *rc = &p.rc[p.off[a]], *cvd = &p.vd[p.off[a]];
      altH.assign(static_cast<size_t>(L) * L, kInf);
      cnn.assign(R, 1);
      for (size_t r = 1; r < R; ++r)
        for (int z = 1; z < L; ++z)
          cnn[r] = cnn[r] && cvd[r * L + z] >= 0;
      for (int lf = 0; lf < L; ++lf) {
        if (rc[lf] >= kInf)
          continue;
        curD.assign(L, kInf);
        curD[lf] = rc[lf];
        for (size_t r = 1; r < R; ++r) {
          nxtD.assign(L, kInf);
          for (int la = 0; la < L; ++la) {
            if (curD[la] >= kInf)
              continue;
            for (int lb = 0; lb < L; ++lb) {
              if (rc[r * L + lb] >= kInf)
                continue;
              double c = curD[la] + rc[r * L + lb] + p.vu * std::abs(la - lb);
              if (cnn[r] && !(c < nxtD[lb]))
                continue; // the via terms are >= 0 and float addition is monotone: c cannot fall below nxtD[lb]
              for (int z = std::max(std::min(la, lb) + 1, 1); z < std::max(la, lb); ++z)
                c += cvd[r * L + z];
              if (c < nxtD[lb])
                nxtD[lb] = c;
            }
          }
          curD.swap(nxtD);
        }
        for (int ll = 0; ll < L; ++ll)
          if (curD[ll] < kInf)
            altH[lf * L + ll] = curD[ll];
      }
      const int ai = a - p.ab[q];
      for (int lf = 0; lf < L; ++lf)
        for (int ll = 0; ll < L; ++ll) {
          double nk = nodeCost[static_cast<size_t>(k) * (L + 1) + ll];
          if (altH[lf * L + ll] >= kInf || nk >= kInf)
            continue;
          double c = altH[lf * L + ll] + nk;
          if (c < s.G[q * L + lf]) {
            s.G[q * L + lf] = c;
            s.gA[q * L + lf] = ai;
            s.gL[q * L + lf] = ll;
          }
        }
    }
  }
  s.root = nodeCost[static_cast<size_t>(L)];
}

static bool sameAsDump(const P3 &p, const Sol &s) {
  if (std::memcmp(&s.root, &p.root, sizeof(double)) != 0)
    return false;
  for (size_t i = 0; i < p.G.size(); ++i)
    if (std::memcmp(&s.G[i], &p.G[i], sizeof(double)) != 0 || s.gA[i] != p.gA[i] || s.gL[i] != p.gL[i])
      return false;
  return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// GPU: one SIMD group per call.

static const char *kMsl = R"MSL(
#include <metal_stdlib>
using namespace metal;

struct Inst {
  uint L, K, P, keyOff, pieceOff, altOff, runOff, outOff;
  float vu;
};

constant uint kMaxL = 16;
constant uint kMaxAltChains = 4 * kMaxL; // a piece has at most 3 alternatives

// per key (at keyOff): pinLo, pinHi, pb, pe (pieces of the call, local), parentPiece (-1 for the root); keyVd at
// keyOff * L. per piece (at pieceOff): child key, first alt (P + 1 entries, local). per alt (at altOff): first run
// (local, na + 1 entries, so alt arrays have na + 1 per call: altOff counts them). runs (at runOff): rc and vd, L each.
// out (at outOff): G (P * L floats), gA, gL (P * L uints each, in gAL as a * 32 + ll); nodeCost scratch at keyOff * (L+1).

kernel void p3d_simd(device const Inst *inst [[buffer(0)]], device const int *keyI [[buffer(1)]],
                     device const float *keyVd [[buffer(2)]], device const int *pieceI [[buffer(3)]],
                     device const int *altRun [[buffer(4)]], device const float *rc [[buffer(5)]],
                     device const float *vd [[buffer(6)]], device float *G [[buffer(7)]], device uint *gAL [[buffer(8)]],
                     device float *nodeCost [[buffer(9)]], device float *rootOut [[buffer(10)]],
                     uint gid [[threadgroup_position_in_grid]], uint lane [[thread_index_in_simdgroup]]) {
  threadgroup float candC[kMaxAltChains];
  threadgroup uint candL[kMaxAltChains];
  const Inst in = inst[gid];
  const uint L = in.L, K = in.K, P = in.P;
  const float INF = INFINITY;
  device float *Gc = G + in.outOff;
  device uint *gc = gAL + in.outOff;
  device float *nc = nodeCost + in.keyOff * (L + 1);
  for (uint q = lane; q < P * L; q += 32) {
    Gc[q] = INF;
    gc[q] = 0xffffffffu;
  }
  threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
  for (int k = int(K) - 1; k >= 0; --k) {
    device const int *ki = keyI + (in.keyOff + uint(k)) * 5;
    const int pinLo = ki[0], pinHi = ki[1], pb = ki[2], pe = ki[3], pp = ki[4];
    device const float *kvd = keyVd + (in.keyOff + uint(k)) * L;
    const uint nRef = k == 0 ? 1u : L;
    // (ref, range) pairs over the lanes; each lane keeps its best per ref it handles
    const uint R = L * (L + 1) / 2;
    for (uint r0 = 0; r0 < nRef; ++r0) {
      const uint ref = k == 0 ? L : r0;
      int loMax = ref < L ? int(ref) : int(L) - 1, hiMin = ref < L ? int(ref) : 0;
      if (pinLo >= 0) {
        loMax = min(loMax, pinLo);
        hiMin = max(hiMin, pinHi);
      }
      float best = INF;
      uint bestR = 0xffffffffu;
      for (uint r = lane; r < R; r += 32) {
        // r -> (lo, hi), lexicographic
        uint lo = 0, rem = r;
        for (uint t = 0; t < kMaxL && rem >= L - lo; ++t) {
          rem -= L - lo;
          ++lo;
        }
        const uint hi = lo + rem;
        if (int(lo) > loMax || int(hi) < hiMin)
          continue;
        float c = in.vu * float(hi - lo);
        uint cov = 0;
        bool ok = true;
        for (int j = pb; j < pe && ok; ++j) {
          device const float *Gp = Gc + uint(j) * L;
          float b = INF;
          uint bl = 0;
          for (uint l = lo; l <= hi; ++l)
            if (Gp[l] < b) {
              b = Gp[l];
              bl = l;
            }
          if (b == INF)
            ok = false;
          else {
            c += b;
            cov |= 1u << bl;
          }
        }
        if (!ok)
          continue;
        if (ref < L)
          cov |= 1u << ref;
        for (uint z = max(lo, 1u); z < hi; ++z)
          if (!(cov & (1u << z)))
            c += kvd[z];
        if (c < best || (c == best && r < bestR)) {
          best = c;
          bestR = r;
        }
      }
      // SIMD min with the lowest range among equals
      for (uint d = 16; d > 0; d >>= 1) {
        const float ob = simd_shuffle_down(best, d);
        const uint orr = simd_shuffle_down(bestR, d);
        if (lane + d < 32 && (ob < best || (ob == best && orr < bestR))) {
          best = ob;
          bestR = orr;
        }
      }
      if (lane == 0)
        nc[uint(k) * (L + 1) + ref] = best;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
    if (k == 0)
      break;
    // the piece ending at k: (alt, first layer) chains over the lanes, each lane's best (cost, last layer) into
    // threadgroup memory; then, per first layer, the alts in order (ties keep the lowest alt, as on the CPU)
    const int q = pp;
    const int a0 = pieceI[(in.pieceOff + uint(q)) * 2 + 1], a1 = pieceI[(in.pieceOff + uint(q) + 1) * 2 + 1];
    const uint nChains = uint(a1 - a0) * L;
    for (uint t = lane; t < nChains; t += 32) {
      const uint a = uint(a0) + t / L, lf = t % L;
      const int run0 = altRun[in.altOff + a], run1 = altRun[in.altOff + a + 1];
      device const float *arc = rc + (in.runOff + uint(run0)) * L;
      device const float *avd = vd + (in.runOff + uint(run0)) * L;
      const uint Rn = uint(run1 - run0);
      float b = INF;
      uint bl = 0;
      if (arc[lf] != INF) {
        float cur[kMaxL], nxt[kMaxL];
        for (uint l = 0; l < L; ++l)
          cur[l] = INF;
        cur[lf] = arc[lf];
        for (uint r = 1; r < Rn; ++r) {
          for (uint l = 0; l < L; ++l)
            nxt[l] = INF;
          for (uint la = 0; la < L; ++la) {
            if (cur[la] == INF)
              continue;
            for (uint lb = 0; lb < L; ++lb) {
              const float w = arc[r * L + lb];
              if (w == INF)
                continue;
              float c = cur[la] + w + in.vu * float(la > lb ? la - lb : lb - la);
              for (uint z = max(min(la, lb) + 1, 1u); z < max(la, lb); ++z)
                c += avd[r * L + z];
              if (c < nxt[lb])
                nxt[lb] = c;
            }
          }
          for (uint l = 0; l < L; ++l)
            cur[l] = nxt[l];
        }
        for (uint ll = 0; ll < L; ++ll) {
          const float nk = nc[uint(k) * (L + 1) + ll];
          if (cur[ll] == INF || nk == INF)
            continue;
          const float c = cur[ll] + nk;
          if (c < b) {
            b = c;
            bl = ll;
          }
        }
      }
      candC[t] = b;
      candL[t] = bl;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
    for (uint lf = lane; lf < L; lf += 32) {
      float g = INF;
      uint ch = 0xffffffffu;
      for (int a = a0; a < a1; ++a) {
        const uint t = uint(a - a0) * L + lf;
        if (candC[t] < g) {
          g = candC[t];
          ch = uint(a - a0) * 32u + candL[t];
        }
      }
      Gc[uint(q) * L + lf] = g;
      gc[uint(q) * L + lf] = ch;
    }
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
  }
  if (lane == 0)
    rootOut[gid] = nc[L];
}
)MSL";

// ---------------------------------------------------------------------------------------------------------------------

static double nowS() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

int main(int argc, char **argv) {
  @autoreleasepool {
    int repeat = 5;
    size_t batch = 0;
    bool gpu = true;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
      std::string a = argv[i];
      if (a == "--repeat" && i + 1 < argc)
        repeat = std::max(1, atoi(argv[++i]));
      else if (a == "--batch" && i + 1 < argc)
        batch = static_cast<size_t>(std::max(1, atoi(argv[++i])));
      else if (a == "--no-gpu")
        gpu = false;
      else if (a == "--list" && i + 1 < argc) {
        std::ifstream lf(argv[++i]);
        std::string s;
        while (std::getline(lf, s))
          if (!s.empty())
            files.push_back(s);
      } else
        files.push_back(a);
    }
    std::vector<P3> in;
    in.reserve(files.size());
    for (const std::string &f : files) {
      P3 p;
      if (!load(f, p)) {
        fprintf(stderr, "cannot read %s\n", f.c_str());
        return 1;
      }
      in.push_back(std::move(p));
    }
    if (in.empty()) {
      fprintf(stderr, "no instances\n");
      return 1;
    }
    // CPU reference: answers and time
    std::vector<Sol> ref(in.size());
    std::vector<double> refUs(in.size(), 1e30);
    size_t refOk = 0;
    for (int rep = 0; rep < repeat; ++rep)
      for (size_t i = 0; i < in.size(); ++i) {
        const double t0 = nowS();
        solveRef(in[i], ref[i]);
        refUs[i] = std::min(refUs[i], (nowS() - t0) * 1e6);
      }
    for (size_t i = 0; i < in.size(); ++i)
      refOk += sameAsDump(in[i], ref[i]) ? 1 : 0;
    std::vector<double> prUs(in.size(), 1e30);
    size_t prOk = 0;
    {
      Sol tmp;
      for (int rep = 0; rep < repeat; ++rep)
        for (size_t i = 0; i < in.size(); ++i) {
          const double t0 = nowS();
          solvePrune(in[i], tmp);
          prUs[i] = std::min(prUs[i], (nowS() - t0) * 1e6);
          if (rep == 0)
            prOk += sameAsDump(in[i], tmp) ? 1 : 0;
        }
    }
    double sPr = 0;
    for (double v : prUs)
      sPr += v * 1e-6;
    double sTree = 0, sDp = 0, sRest = 0, sRef = 0;
    for (size_t i = 0; i < in.size(); ++i) {
      sTree += in[i].tTree * 1e-9;
      sDp += in[i].tDp * 1e-9;
      sRest += in[i].tRest * 1e-9;
      sRef += refUs[i] * 1e-6;
    }
    // per instance lines
    for (size_t i = 0; i < in.size(); ++i)
      printf("inst %s K %d P %d alts %d runs %d tree_us %.1f dp_us %.1f rest_us %.1f ref_us %.2f ok %d\n",
             in[i].file.c_str(), in[i].K, in[i].P, in[i].na, in[i].runs(), in[i].tTree * 1e-3, in[i].tDp * 1e-3,
             in[i].tRest * 1e-3, refUs[i], sameAsDump(in[i], ref[i]) ? 1 : 0);
    printf("summary: %zu instances; CPU ref equals the router bit for bit on %zu\n", in.size(), refOk);
    printf("summary: router time %.3f s = tree %.3f + dp (with pricing) %.3f + rest %.3f; ref dp alone %.3f s\n",
           sTree + sDp + sRest, sTree, sDp, sRest, sRef);
    printf("summary: CPU prune %.3f s (%.2fx the ref), equal to the router bit for bit on %zu\n", sPr, sRef / sPr, prOk);
    if (!gpu)
      return refOk == in.size() ? 0 : 2;

    // GPU
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!dev) {
      fprintf(stderr, "no Metal device\n");
      return 1;
    }
    NSError *err = nil;
    MTLCompileOptions *opt = [MTLCompileOptions new];
    opt.mathMode = MTLMathModeSafe;
    id<MTLLibrary> lib = [dev newLibraryWithSource:[NSString stringWithUTF8String:kMsl] options:opt error:&err];
    if (!lib) {
      fprintf(stderr, "kernel: %s\n", err.localizedDescription.UTF8String);
      return 1;
    }
    id<MTLComputePipelineState> ps = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"p3d_simd"]
                                                                        error:&err];
    if (!ps) {
      fprintf(stderr, "pipeline: %s\n", err.localizedDescription.UTF8String);
      return 1;
    }
    id<MTLCommandQueue> q = [dev newCommandQueue];
    if (batch == 0)
      batch = in.size();
    struct Inst {
      uint32_t L, K, P, keyOff, pieceOff, altOff, runOff, outOff;
      float vu;
    };
    double gpuS = 1e30;
    size_t same = 0, cmpN = 0;
    double worstRel = 0;
    for (int rep = 0; rep < repeat; ++rep) {
      double tot = 0;
      size_t sameRep = 0, cmpRep = 0;
      double worstRep = 0;
      for (size_t b0 = 0; b0 < in.size(); b0 += batch) {
        const size_t b1 = std::min(in.size(), b0 + batch);
        std::vector<Inst> hi;
        std::vector<int> keyI, pieceI, altRun;
        std::vector<float> keyVd, rc, vd;
        uint32_t keyOff = 0, pieceOff = 0, altOff = 0, runOff = 0, outOff = 0;
        for (size_t i = b0; i < b1; ++i) {
          const P3 &p = in[i];
          std::vector<int> parentPiece(p.K, -1);
          for (int qq = 0; qq < p.P; ++qq)
            parentPiece[p.pc[qq]] = qq;
          hi.push_back({static_cast<uint32_t>(p.L), static_cast<uint32_t>(p.K), static_cast<uint32_t>(p.P), keyOff,
                        pieceOff, altOff, runOff, outOff, static_cast<float>(p.vu)});
          auto fl = [&](double v) { return v >= p.kInf ? INFINITY : static_cast<float>(v); };
          for (int k = 0; k < p.K; ++k) {
            keyI.insert(keyI.end(), {p.pinLo[k], p.pinHi[k], p.pb[k], p.pe[k], parentPiece[k]});
            for (int z = 0; z < p.L; ++z)
              keyVd.push_back(fl(p.keyVd[static_cast<size_t>(k) * p.L + z]));
          }
          for (int qq = 0; qq <= p.P; ++qq)
            pieceI.insert(pieceI.end(), {qq < p.P ? p.pc[qq] : -1, p.ab[qq]});
          for (int a = 0; a <= p.na; ++a)
            altRun.push_back(p.off[a] / p.L);
          for (double v : p.rc)
            rc.push_back(fl(v));
          for (double v : p.vd)
            vd.push_back(fl(v));
          keyOff += static_cast<uint32_t>(p.K);
          pieceOff += static_cast<uint32_t>(p.P + 1);
          altOff += static_cast<uint32_t>(p.na + 1);
          runOff += static_cast<uint32_t>(p.runs());
          outOff += static_cast<uint32_t>(p.P * p.L);
        }
        auto buf = [&](const void *d, size_t n) {
          return [dev newBufferWithBytes:d length:std::max<size_t>(n, 4) options:MTLResourceStorageModeShared];
        };
        size_t ncSize = 0;
        for (size_t i = b0; i < b1; ++i)
          ncSize += static_cast<size_t>(in[i].K) * (in[i].L + 1);
        const double t0 = nowS();
        id<MTLBuffer> bIn = buf(hi.data(), hi.size() * sizeof(Inst)), bKeyI = buf(keyI.data(), keyI.size() * 4),
                      bKeyVd = buf(keyVd.data(), keyVd.size() * 4), bPiece = buf(pieceI.data(), pieceI.size() * 4),
                      bAlt = buf(altRun.data(), altRun.size() * 4), bRc = buf(rc.data(), rc.size() * 4),
                      bVd = buf(vd.data(), vd.size() * 4);
        id<MTLBuffer> bG = [dev newBufferWithLength:std::max<size_t>(outOff, 1) * 4 options:MTLResourceStorageModeShared];
        id<MTLBuffer> bGal = [dev newBufferWithLength:std::max<size_t>(outOff, 1) * 4 options:MTLResourceStorageModeShared];
        id<MTLBuffer> bNc = [dev newBufferWithLength:std::max<size_t>(ncSize, 1) * 4 options:MTLResourceStorageModeShared];
        id<MTLBuffer> bRoot = [dev newBufferWithLength:hi.size() * 4 options:MTLResourceStorageModeShared];
        id<MTLCommandBuffer> cb = [q commandBuffer];
        id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
        [enc setComputePipelineState:ps];
        id<MTLBuffer> bs[] = {bIn, bKeyI, bKeyVd, bPiece, bAlt, bRc, bVd, bG, bGal, bNc, bRoot};
        for (int k = 0; k < 11; ++k)
          [enc setBuffer:bs[k] offset:0 atIndex:k];
        [enc dispatchThreadgroups:MTLSizeMake(hi.size(), 1, 1) threadsPerThreadgroup:MTLSizeMake(32, 1, 1)];
        [enc endEncoding];
        [cb commit];
        [cb waitUntilCompleted];
        tot += nowS() - t0;
        // compare with the CPU answer: same alternative and last layer for every (piece, first layer), root cost
        const float *G = static_cast<const float *>(bG.contents);
        const uint32_t *gal = static_cast<const uint32_t *>(bGal.contents);
        const float *root = static_cast<const float *>(bRoot.contents);
        for (size_t i = b0; i < b1; ++i) {
          const Inst &h = hi[i - b0];
          const Sol &s = ref[i];
          bool eq = true;
          for (size_t t = 0; t < s.G.size(); ++t) {
            const bool infC = s.G[t] >= in[i].kInf, infG = std::isinf(G[h.outOff + t]);
            if (infC != infG) {
              eq = false;
              continue;
            }
            if (infC)
              continue;
            const uint32_t v = gal[h.outOff + t];
            if (static_cast<int>(v / 32) != s.gA[t] || static_cast<int>(v % 32) != s.gL[t])
              eq = false;
          }
          sameRep += eq ? 1 : 0;
          ++cmpRep;
          if (s.root < in[i].kInf && s.root != 0)
            worstRep = std::max(worstRep, std::fabs(root[i - b0] - s.root) / std::fabs(s.root));
        }
      }
      if (tot < gpuS) {
        gpuS = tot;
        same = sameRep;
        cmpN = cmpRep;
        worstRel = worstRep;
      }
    }
    printf("summary: GPU (one SIMD group per call, batch %zu) %.3f s including buffer setup; same choices on %zu of %zu;"
           " worst root-cost rel %.2e\n",
           batch, gpuS, same, cmpN, worstRel);
    return refOk == in.size() ? 0 : 2;
  }
}
