// la_metal_bench.mm -- how fast the Mac's GPU runs pd39route's layer-assignment dynamic program on real problems
// (HISTORY_COST_SWEEP.md Part 263). A measurement tool, not part of any router: it reads instances dumped by
// pd39route (PD39ROUTE_LA_DUMP: one net's tree, each node's pin layers, each edge's wire cost per layer and each
// node's via-demand terms as the router priced them, the router's answer and its own time for the call), solves each
// on the CPU and on the GPU, checks the answers, and times both.
//
//   CPU "ref":  layerAssignDP's dynamic program (score cost, via demand, pin ranges) ported line for line, in double.
//               Its answer -- root layer, cost, every edge's layer, every node's via stack -- must equal the dumped one
//               bit for bit; that is the check that the dump and the port are both right.
//   CPU "mask": the same program and the same answer, with two changes that do not alter any arithmetic: a range's
//               children's chosen layers kept as a bit mask (the "is layer z covered" test is one AND, not a scan of
//               the children), and the per-range child choices not stored (the traceback recomputes them).
//   GPU:        float (Apple GPUs have no double), the wire costs and summed via-demand terms rounded to float.
//               Kernel "simd": one SIMD group (32 lanes) per net; nodes leaves-first; each node's L(L+1)/2 via-stack
//               ranges spread over the lanes, then for each parent layer a SIMD min over the ranges. With --tg 64..1024
//               a threadgroup holds tg/32 SIMD groups that take the nodes of one tree depth at a time (node-level
//               parallelism inside one net, as InstantGR does), with a barrier between depths.
//               Kernel "thread": one thread per net, the whole program serial.
//               Each GPU answer is compared with the CPU's (same layers everywhere, and the cost's relative error).
//
//   ./la_metal_bench [--kernel simd|thread] [--tg 32] [--batch N] [--repeat 5] [--list FILE] FILE.bin...
//
// Build (Command Line Tools only; the kernel is compiled at run time from the source below):
//   clang++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -fobjc-arc la_metal_bench.mm -o la_metal_bench \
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
#include <limits>
#include <string>
#include <vector>

static const char *kMsl = R"MSL(
#include <metal_stdlib>
using namespace metal;

struct Inst {
  uint L, n, m, nodeOff, childOff, edgeOff, levelOff, nLevels, outOff;
  float viaUnit;
};

constant uint kMaxR = 136; // L <= 16

// node arrays (by node index, per instance at nodeOff): order[], parentEdge[], childStart[] (n+1 per instance, at
// nodeOff + instance index), pinLo[], pinHi[]; vdS[] at nodeOff * L. childList[] at childOff. W[], dp[], ch[] at
// edgeOff * L. levels[] at levelOff: positions in order[] where a depth starts (nLevels + 1 entries).

// range number r (lexicographic (lo, hi), hi >= lo) -> (lo, hi); a bounded loop (r < L(L+1)/2 by construction)
static inline void rangeOf(uint r, uint L, thread uint &lo, thread uint &hi) {
  uint rem = r;
  lo = 0;
  for (uint l = 0; l < L; ++l) {
    if (rem < L - l) { lo = l; break; }
    rem -= L - l;
  }
  hi = min(lo + rem, L - 1);
}

// One node's step, run by one SIMD group. ref < 0: the root (every reference layer; result to out).
static void nodeStep(const device Inst &I, uint u, int pe, device const int *childStart, device const int *childList,
                     device const int *pinLo, device const int *pinHi, device const float *vdS,
                     device const float *W, device float *dp, device ushort *ch,
                     threadgroup float *rb, threadgroup uint *rm, uint lane,
                     device float *rootCost, device int *rootLayer, device ushort *rootRange, uint inst) {
  const uint L = I.L, R = L * (L + 1) / 2;
  const int c0 = childStart[u], c1 = childStart[u + 1];
  for (uint r = lane; r < R; r += 32) {
    uint lo, hi;
    rangeOf(r, L, lo, hi);
    float total = I.viaUnit * float(hi - lo);
    uint mask = 0;
    bool ok = true;
    for (int k = c0; k < c1 && ok; ++k) {
      const uint ce = uint(childList[k]);
      float best = INFINITY;
      uint bl = 0;
      for (uint cl = lo; cl <= hi; ++cl) {
        const float d = dp[ce * L + cl];
        if (d < best) { best = d; bl = cl; }
      }
      if (best == INFINITY) ok = false;
      total += best;
      mask |= 1u << bl;
    }
    rb[r] = total;
    rm[r] = ok ? mask : 0xffffffffu;
  }
  simdgroup_barrier(mem_flags::mem_threadgroup);
  float vd[16];
  for (uint z = 0; z < L; ++z) vd[z] = vdS[u * L + z];
  const int pl = pinLo[u], ph = pinHi[u];
  float rootBest = INFINITY;
  int rootBestL = -1;
  uint rootBestR = 0;
  for (uint ref = 0; ref < L; ++ref) {
    float base = 0;
    if (pe >= 0) {
      base = W[uint(pe) * L + ref];
      if (base == INFINITY) continue;
    }
    uint loMax = ref, hiMin = ref;
    if (pl >= 0) { loMax = min(loMax, uint(pl)); hiMin = max(hiMin, uint(ph)); }
    float bv = INFINITY;
    uint br = 0xffffu;
    for (uint r = lane; r < R; r += 32) {
      uint lo, hi;
      rangeOf(r, L, lo, hi);
      const uint mask = rm[r];
      if (lo > loMax || hi < hiMin || mask == 0xffffffffu) continue;
      float total = rb[r];
      for (uint z = max(lo, 1u); z < hi; ++z) {
        if (pe >= 0 && z == ref) continue;
        if ((mask >> z) & 1u) continue;
        total += vd[z];
      }
      if (total < bv) { bv = total; br = r; }
    }
    const float mv = simd_min(bv);
    const uint mr = simd_min((bv == mv && mv < INFINITY) ? br : 0xffffu);
    if (pe >= 0) {
      if (lane == 0) {
        dp[uint(pe) * L + ref] = mv < INFINITY ? base + mv : INFINITY;
        ch[uint(pe) * L + ref] = ushort(mr);
      }
    } else if (mv < rootBest) {
      rootBest = mv; rootBestL = int(ref); rootBestR = mr;
    }
  }
  if (pe < 0 && lane == 0) {
    rootCost[inst] = rootBest;
    rootLayer[inst] = rootBestL;
    rootRange[inst] = ushort(rootBestR);
  }
  simdgroup_barrier(mem_flags::mem_threadgroup);
}

// Traceback, one thread: each edge's layer from its parent's range, the child's cheapest layer inside it.
static void traceback(const device Inst &I, device const int *order, device const int *parentEdge,
                      device const int *childStart, device const int *childList, device const float *dp,
                      device const ushort *ch, device uchar *outLayer, ushort rootR) {
  const uint L = I.L;
  for (uint i = 0; i < I.n; ++i) {
    const uint u = uint(order[i]);
    const int pe = parentEdge[u];
    uint r;
    if (pe < 0) r = rootR;
    else r = ch[uint(pe) * L + outLayer[pe]];
    if (r >= L * (L + 1) / 2) continue; // no range (an infeasible node): leave its children's layers at 0
    uint lo, hi;
    rangeOf(r, L, lo, hi);
    for (int k = childStart[u]; k < childStart[u + 1]; ++k) {
      const uint ce = uint(childList[k]);
      float best = INFINITY;
      uint bl = 0;
      for (uint cl = lo; cl <= hi; ++cl) {
        const float d = dp[ce * L + cl];
        if (d < best) { best = d; bl = cl; }
      }
      outLayer[ce] = uchar(bl);
    }
  }
}

kernel void simd_(device const Inst *inst [[buffer(0)]], device const int *order [[buffer(1)]],
                 device const int *parentEdge [[buffer(2)]], device const int *childStart [[buffer(3)]],
                 device const int *childList [[buffer(4)]], device const int *pinLo [[buffer(5)]],
                 device const int *pinHi [[buffer(6)]], device const float *vdS [[buffer(7)]],
                 device const float *W [[buffer(8)]], device float *dp [[buffer(9)]], device ushort *ch [[buffer(10)]],
                 device const int *levels [[buffer(11)]], device float *rootCost [[buffer(12)]],
                 device int *rootLayer [[buffer(13)]], device ushort *rootRange [[buffer(14)]],
                 device uchar *outLayer [[buffer(15)]], constant uint &first [[buffer(16)]],
                 uint gid [[threadgroup_position_in_grid]], uint sg [[simdgroup_index_in_threadgroup]],
                 uint nsg [[simdgroups_per_threadgroup]], uint lane [[thread_index_in_simdgroup]]) {
  threadgroup float rbAll[8 * kMaxR];
  threadgroup uint rmAll[8 * kMaxR];
  const uint k = first + gid;
  const device Inst &I = inst[k];
  const uint L = I.L;
  device const int *ord = order + I.nodeOff;
  device const int *par = parentEdge + I.nodeOff;
  device const int *cs = childStart + I.nodeOff + k;
  device const int *cl = childList + I.childOff;
  device const int *plo = pinLo + I.nodeOff, *phi = pinHi + I.nodeOff;
  device const float *vds = vdS + size_t(I.nodeOff) * L;
  device const float *w = W + size_t(I.edgeOff) * L;
  device float *d = dp + size_t(I.edgeOff) * L;
  device ushort *c = ch + size_t(I.edgeOff) * L;
  device const int *lev = levels + I.levelOff;
  threadgroup float *rb = rbAll + sg * kMaxR;
  threadgroup uint *rm = rmAll + sg * kMaxR;
  for (uint i = sg * 32 + lane; i < I.m * L; i += nsg * 32) // every layer starts infeasible, as on the CPU
    d[i] = INFINITY;
  threadgroup_barrier(mem_flags::mem_device);
  for (int li = int(I.nLevels) - 1; li >= 0; --li) {
    for (int p = lev[li] + int(sg); p < lev[li + 1]; p += int(nsg)) {
      const uint u = uint(ord[p]);
      nodeStep(I, u, par[u], cs, cl, plo, phi, vds, w, d, c, rb, rm, lane, rootCost, rootLayer, rootRange, k);
    }
    threadgroup_barrier(mem_flags::mem_device);
  }
  if (sg == 0 && lane == 0 && rootLayer[k] >= 0)
    traceback(I, ord, par, cs, cl, d, c, outLayer + I.outOff, rootRange[k]);
}

// One thread per net: the same program, serial (its own range table in device scratch, at edgeOff... per instance).
kernel void thread_(device const Inst *inst [[buffer(0)]], device const int *order [[buffer(1)]],
                    device const int *parentEdge [[buffer(2)]], device const int *childStart [[buffer(3)]],
                    device const int *childList [[buffer(4)]], device const int *pinLo [[buffer(5)]],
                    device const int *pinHi [[buffer(6)]], device const float *vdS [[buffer(7)]],
                    device const float *W [[buffer(8)]], device float *dp [[buffer(9)]], device ushort *ch [[buffer(10)]],
                    device const int *levels [[buffer(11)]], device float *rootCost [[buffer(12)]],
                    device int *rootLayer [[buffer(13)]], device ushort *rootRange [[buffer(14)]],
                    device uchar *outLayer [[buffer(15)]], constant uint &first [[buffer(16)]],
                    constant uint &count [[buffer(17)]], device float *scratchB [[buffer(18)]],
                    device uint *scratchM [[buffer(19)]], uint tid [[thread_position_in_grid]]) {
  if (tid >= count) return;
  const uint k = first + tid;
  const device Inst &I = inst[k];
  const uint L = I.L, R = L * (L + 1) / 2;
  device const int *ord = order + I.nodeOff;
  device const int *par = parentEdge + I.nodeOff;
  device const int *cs = childStart + I.nodeOff + k;
  device const int *cl = childList + I.childOff;
  device const float *vds = vdS + size_t(I.nodeOff) * L;
  device const float *w = W + size_t(I.edgeOff) * L;
  device float *d = dp + size_t(I.edgeOff) * L;
  device ushort *c = ch + size_t(I.edgeOff) * L;
  device float *rb = scratchB + size_t(tid) * kMaxR;
  device uint *rm = scratchM + size_t(tid) * kMaxR;
  rootLayer[k] = -1;
  for (uint i = 0; i < I.m * L; ++i) // every layer starts infeasible, as on the CPU
    d[i] = INFINITY;
  for (int p = int(I.n) - 1; p >= 0; --p) {
    const uint u = uint(ord[p]);
    const int pe = par[u];
    for (uint r = 0; r < R; ++r) {
      uint lo, hi;
      rangeOf(r, L, lo, hi);
      float total = I.viaUnit * float(hi - lo);
      uint mask = 0;
      bool ok = true;
      for (int q = cs[u]; q < cs[u + 1] && ok; ++q) {
        const uint ce = uint(cl[q]);
        float best = INFINITY;
        uint bl = 0;
        for (uint x = lo; x <= hi; ++x) {
          const float dv = d[ce * L + x];
          if (dv < best) { best = dv; bl = x; }
        }
        if (best == INFINITY) ok = false;
        total += best;
        mask |= 1u << bl;
      }
      rb[r] = total;
      rm[r] = ok ? mask : 0xffffffffu;
    }
    const int pl = pinLo[I.nodeOff + u], ph = pinHi[I.nodeOff + u];
    float rootBest = INFINITY;
    int rootBestL = -1;
    uint rootBestR = 0;
    for (uint ref = 0; ref < L; ++ref) {
      float base = 0;
      if (pe >= 0) {
        base = w[uint(pe) * L + ref];
        if (base == INFINITY) continue;
      }
      uint loMax = ref, hiMin = ref;
      if (pl >= 0) { loMax = min(loMax, uint(pl)); hiMin = max(hiMin, uint(ph)); }
      float bv = INFINITY;
      uint br = 0xffffu;
      for (uint r = 0; r < R; ++r) {
        uint lo, hi;
        rangeOf(r, L, lo, hi);
        const uint mask = rm[r];
        if (lo > loMax || hi < hiMin || mask == 0xffffffffu) continue;
        float total = rb[r];
        for (uint z = max(lo, 1u); z < hi; ++z) {
          if (pe >= 0 && z == ref) continue;
          if ((mask >> z) & 1u) continue;
          total += vds[u * L + z];
        }
        if (total < bv) { bv = total; br = r; }
      }
      if (pe >= 0) {
        d[uint(pe) * L + ref] = bv < INFINITY ? base + bv : INFINITY;
        c[uint(pe) * L + ref] = ushort(br);
      } else if (bv < rootBest) {
        rootBest = bv; rootBestL = int(ref); rootBestR = br;
      }
    }
    if (pe < 0) {
      rootCost[k] = rootBest;
      rootLayer[k] = rootBestL;
      rootRange[k] = ushort(rootBestR);
    }
  }
  if (rootLayer[k] >= 0)
    traceback(I, ord, par, cs, cl, d, c, outLayer + I.outOff, rootRange[k]);
}
)MSL";

struct Instance {
  std::string path;
  int L = 0, n = 0, m = 0, flags = 0;
  double viaUnit = 0, kInf = 0;
  std::vector<int> x, y, pinLo, pinHi, ea, eb, eh;
  std::vector<double> W;
  std::vector<int> vdCnt;      // n * L
  std::vector<double> vdA, vdB; // n * L * 2
  int rootLayer = 0;
  double rootCost = 0;
  std::vector<int> edgeLayer, rangeLo, rangeHi;
  long long ns = 0;
};

static bool load(const char *path, Instance &I) {
  FILE *f = std::fopen(path, "rb");
  if (!f)
    return false;
  bool ok = true;
  auto i32 = [&]() {
    int32_t v = 0;
    ok = ok && std::fread(&v, 4, 1, f) == 1;
    return int(v);
  };
  auto f64 = [&]() {
    double v = 0;
    ok = ok && std::fread(&v, 8, 1, f) == 1;
    return v;
  };
  I.path = path;
  if (i32() != 0x3144414C) {
    std::fclose(f);
    return false;
  }
  I.L = i32();
  I.n = i32();
  I.m = i32();
  I.flags = i32();
  I.viaUnit = f64();
  I.kInf = f64();
  if (!ok || I.L < 2 || I.L > 16 || I.n < 2 || I.m != I.n - 1 || I.viaUnit < 0) {
    std::fclose(f);
    return false;
  }
  for (int u = 0; u < I.n; ++u) {
    I.x.push_back(i32());
    I.y.push_back(i32());
    I.pinLo.push_back(i32());
    I.pinHi.push_back(i32());
  }
  for (int e = 0; e < I.m; ++e) {
    I.ea.push_back(i32());
    I.eb.push_back(i32());
    I.eh.push_back(i32());
  }
  I.W.resize(size_t(I.m) * I.L);
  for (double &w : I.W)
    w = f64();
  I.vdCnt.assign(size_t(I.n) * I.L, 0);
  I.vdA.assign(size_t(I.n) * I.L * 2, 0);
  I.vdB.assign(size_t(I.n) * I.L * 2, 0);
  if (I.flags & 1)
    for (size_t s = 0; s < size_t(I.n) * I.L; ++s) {
      I.vdCnt[s] = i32();
      for (int j = 0; j < 2; ++j) {
        I.vdA[s * 2 + j] = f64();
        I.vdB[s * 2 + j] = f64();
      }
    }
  I.rootLayer = i32();
  I.rootCost = f64();
  for (int e = 0; e < I.m; ++e)
    I.edgeLayer.push_back(i32());
  for (int u = 0; u < I.n; ++u) {
    I.rangeLo.push_back(i32());
    I.rangeHi.push_back(i32());
  }
  ok = ok && std::fread(&I.ns, 8, 1, f) == 1;
  std::fclose(f);
  return ok;
}

// The tree rooted at node 0, as layerAssignDP builds it: BFS order, parent edges, children (adjacency order).
struct Rooted {
  std::vector<int> order, parentEdge, childStart, childList, depth;
};
static void root(const Instance &I, Rooted &R) {
  const int n = I.n;
  std::vector<std::vector<int>> adj(n);
  for (int i = 0; i < I.m; ++i) {
    adj[I.ea[i]].push_back(i);
    adj[I.eb[i]].push_back(i);
  }
  R.parentEdge.assign(n, -1);
  R.depth.assign(n, 0);
  std::vector<char> vis(n, 0);
  R.order.assign(1, 0);
  vis[0] = 1;
  for (size_t qi = 0; qi < R.order.size(); ++qi) {
    int u = R.order[qi];
    for (int ei : adj[u]) {
      int v = I.ea[ei] == u ? I.eb[ei] : I.ea[ei];
      if (vis[v])
        continue;
      vis[v] = 1;
      R.parentEdge[v] = ei;
      R.depth[v] = R.depth[u] + 1;
      R.order.push_back(v);
    }
  }
  R.childStart.assign(n + 1, 0);
  R.childList.clear();
  for (int v = 0; v < n; ++v) {
    for (int ei : adj[v])
      if (ei != R.parentEdge[v])
        R.childList.push_back(ei);
    R.childStart[v + 1] = int(R.childList.size());
  }
}

struct Answer {
  int rootLayer = -1;
  double cost = 0;
  std::vector<int> edgeLayer, lo, hi;
};

// layerAssignDP's program, line for line (nthuCost, the dumped via-demand terms and pin ranges). mask: the two
// arithmetic-free changes described at the top.
static bool solveCpu(const Instance &I, Answer &A, bool mask) {
  Rooted R;
  root(I, R);
  if (int(R.order.size()) != I.n)
    return false;
  const int n = I.n, L = I.L;
  const double kInf = I.kInf;
  const bool vd = I.flags & 1;
  std::vector<double> dp(size_t(I.m) * L, kInf);
  std::vector<std::pair<int, int>> rangeTable(size_t(I.m) * L, {0, 0});
  std::vector<int> choiceOff(I.m, 0), choiceFlat;
  std::vector<double> rangeBase(size_t(L) * L);
  std::vector<char> rangeOk(size_t(L) * L);
  std::vector<int> rangeChoice;
  std::vector<uint32_t> rangeMask(size_t(L) * L);
  int rangeNode = -1;
  size_t kids = 0;
  auto fillRanges = [&](int u) {
    rangeNode = u;
    const int c0 = R.childStart[u], c1 = R.childStart[u + 1];
    kids = size_t(c1 - c0);
    std::fill(rangeBase.begin(), rangeBase.end(), 0.0);
    std::fill(rangeOk.begin(), rangeOk.end(), 0);
    if (!mask)
      rangeChoice.assign(size_t(L) * L * kids, 0);
    for (int lo = 0; lo < L; ++lo)
      for (int hi = lo; hi < L; ++hi) {
        size_t rs = size_t(lo) * L + hi;
        double total = lo >= hi ? 0.0 : I.viaUnit * double(hi - lo);
        bool feasible = true;
        uint32_t mk = 0;
        for (size_t k = 0; k < kids; ++k) {
          int ce = R.childList[c0 + k];
          double best = kInf;
          int bestLayer = 0;
          for (int cl = lo; cl <= hi; ++cl) {
            double d = dp[size_t(ce) * L + cl];
            if (d >= kInf)
              continue;
            if (d < best) {
              best = d;
              bestLayer = cl;
            }
          }
          if (best >= kInf) {
            feasible = false;
            break;
          }
          total += best;
          if (mask)
            mk |= 1u << bestLayer;
          else
            rangeChoice[rs * kids + k] = bestLayer;
        }
        rangeBase[rs] = total;
        rangeOk[rs] = feasible;
        rangeMask[rs] = mk;
      }
  };
  std::vector<int> outChoice;
  auto resolve = [&](int u, int ref, double &outTotal, std::pair<int, int> &outRange) -> bool {
    if (rangeNode != u)
      fillRanges(u);
    outTotal = kInf;
    bool any = false;
    int loMax = ref, hiMin = ref;
    if (I.pinLo[u] >= 0) {
      loMax = std::min(loMax, I.pinLo[u]);
      hiMin = std::max(hiMin, I.pinHi[u]);
    }
    for (int lo = 0; lo <= loMax; ++lo)
      for (int hi = hiMin; hi < L; ++hi) {
        size_t rs = size_t(lo) * L + hi;
        if (!rangeOk[rs])
          continue;
        double total = rangeBase[rs];
        const int *choice = (!mask && kids) ? &rangeChoice[rs * kids] : nullptr;
        if (vd)
          for (int z = std::max(lo, 1); z < hi; ++z) {
            if (u != 0 && z == ref)
              continue;
            bool cov;
            if (mask)
              cov = (rangeMask[rs] >> z) & 1u;
            else {
              cov = false;
              for (size_t k = 0; k < kids && !cov; ++k)
                cov = choice[k] == z;
            }
            if (cov)
              continue;
            size_t slot = size_t(u) * L + z;
            for (int k = 0; k < I.vdCnt[slot]; ++k)
              total += I.vdA[slot * 2 + k] * I.vdB[slot * 2 + k];
          }
        any = true;
        if (total < outTotal) {
          outTotal = total;
          outRange = {lo, hi};
          if (!mask)
            outChoice.assign(choice, choice + kids);
        }
      }
    return any;
  };
  for (auto it = R.order.rbegin(); it != R.order.rend(); ++it) {
    int u = *it;
    int pe = R.parentEdge[u];
    if (pe < 0)
      continue;
    const size_t nk = size_t(R.childStart[u + 1] - R.childStart[u]);
    if (!mask) {
      choiceOff[pe] = int(choiceFlat.size());
      choiceFlat.resize(choiceFlat.size() + size_t(L) * nk, 0);
    }
    for (int l = 0; l < L; ++l) {
      double base = I.W[size_t(pe) * L + l];
      if (base >= kInf)
        continue;
      double nodeTotal;
      std::pair<int, int> range;
      outChoice.clear();
      if (!resolve(u, l, nodeTotal, range))
        continue;
      dp[size_t(pe) * L + l] = base + nodeTotal;
      rangeTable[size_t(pe) * L + l] = range;
      if (!mask)
        std::copy(outChoice.begin(), outChoice.end(), choiceFlat.begin() + choiceOff[pe] + l * nk);
    }
  }
  double bestRootCost = kInf;
  int bestRootLayer = 0;
  std::pair<int, int> bestRootRange{0, 0};
  std::vector<int> bestRootChoice;
  for (int r = 0; r < L; ++r) {
    double total;
    std::pair<int, int> range;
    outChoice.clear();
    if (!resolve(0, r, total, range))
      continue;
    if (total < bestRootCost) {
      bestRootCost = total;
      bestRootLayer = r;
      bestRootRange = range;
      if (!mask)
        bestRootChoice = outChoice;
    }
  }
  if (bestRootCost >= kInf)
    return false;
  A.rootLayer = bestRootLayer;
  A.cost = bestRootCost;
  A.edgeLayer.assign(I.m, 0);
  A.lo.assign(n, 0);
  A.hi.assign(n, 0);
  A.lo[0] = bestRootRange.first;
  A.hi[0] = bestRootRange.second;
  // the child's layer inside its parent's chosen range: stored (ref) or recomputed (mask) -- the same first minimum
  auto pick = [&](int ce, int lo, int hi) {
    double best = kInf;
    int bl = 0;
    for (int cl = lo; cl <= hi; ++cl) {
      double d = dp[size_t(ce) * L + cl];
      if (d >= kInf)
        continue;
      if (d < best) {
        best = d;
        bl = cl;
      }
    }
    return bl;
  };
  std::vector<int> stack;
  for (int k = R.childStart[0]; k < R.childStart[1]; ++k) {
    int ce = R.childList[k];
    A.edgeLayer[ce] = mask ? pick(ce, bestRootRange.first, bestRootRange.second) : bestRootChoice[k - R.childStart[0]];
    stack.push_back(ce);
  }
  while (!stack.empty()) {
    int e = stack.back();
    stack.pop_back();
    int l = A.edgeLayer[e];
    int u = R.parentEdge[I.ea[e]] == e ? I.ea[e] : I.eb[e];
    const std::pair<int, int> rg = rangeTable[size_t(e) * L + l];
    A.lo[u] = rg.first;
    A.hi[u] = rg.second;
    const size_t nk = size_t(R.childStart[u + 1] - R.childStart[u]);
    for (size_t k = 0; k < nk; ++k) {
      int ce = R.childList[R.childStart[u] + k];
      A.edgeLayer[ce] = mask ? pick(ce, rg.first, rg.second) : choiceFlat[choiceOff[e] + l * nk + k];
      stack.push_back(ce);
    }
  }
  return true;
}

// CPU "prune": the same answer by a cheaper route, with every sum taken in the same order as layerAssignDP's.
//   - Each child's cheapest layer in [lo, hi] by a running minimum over hi (the first minimum, as the scan finds it),
//     so a node's range table costs O(L^2 x children) instead of O(L^3 x children).
//   - Each node's ranges sorted by their base (via span + children's best), and a parent layer's ranges tried in that
//     order, stopping at the first base above the best total so far: the via-demand terms added to a base are never
//     negative (checked per instance; an instance with a negative term is solved without the stop), so no later
//     range can win. Ties keep layerAssignDP's choice: the lowest (lo, hi) among equal totals.
static int gOrder = 0; // LA_ORDER: 0 stable, 1 insertion, 2 heap (Part 264)

static bool solvePrune(const Instance &I, Answer &A) {
  Rooted R;
  root(I, R);
  if (int(R.order.size()) != I.n)
    return false;
  const int n = I.n, L = I.L, NR = L * L;
  const double kInf = I.kInf;
  const bool vd = I.flags & 1;
  bool nonneg = true;
  for (size_t s = 0; s < I.vdCnt.size() && nonneg; ++s)
    for (int j = 0; j < I.vdCnt[s]; ++j)
      nonneg = nonneg && I.vdA[s * 2 + j] * I.vdB[s * 2 + j] >= 0;
  std::vector<double> dp(size_t(I.m) * L, kInf);
  std::vector<int> rangeTable(size_t(I.m) * L, 0); // rs = lo * L + hi
  std::vector<double> base(NR);
  std::vector<char> ok(NR);
  std::vector<uint32_t> cov(NR);
  std::vector<int> sorted, heapPart;
  auto after = [&](int a, int b) { return base[a] > base[b] || (base[a] == base[b] && a > b); };
  std::vector<double> runBest(L);
  std::vector<int> runLayer(L);
  // products a*b per (node, z), each exactly the product layerAssignDP adds
  std::vector<double> prod(size_t(n) * L * 2, 0.0);
  if (vd)
    for (size_t s = 0; s < size_t(n) * L; ++s)
      for (int j = 0; j < I.vdCnt[s]; ++j)
        prod[s * 2 + j] = I.vdA[s * 2 + j] * I.vdB[s * 2 + j];
  auto fill = [&](int u) {
    const int c0 = R.childStart[u], c1 = R.childStart[u + 1];
    for (int lo = 0; lo < L; ++lo) {
      for (int hi = lo; hi < L; ++hi) {
        const int rs = lo * L + hi;
        base[rs] = lo >= hi ? 0.0 : I.viaUnit * double(hi - lo);
        ok[rs] = 1;
        cov[rs] = 0;
      }
      for (int k = c0; k < c1; ++k) {
        const int ce = R.childList[k];
        double best = kInf;
        int bl = 0;
        for (int hi = lo; hi < L; ++hi) {
          const double d = dp[size_t(ce) * L + hi];
          if (d < kInf && d < best) {
            best = d;
            bl = hi;
          }
          const int rs = lo * L + hi;
          if (!ok[rs])
            continue;
          if (best >= kInf) {
            ok[rs] = 0;
            continue;
          }
          base[rs] += best;
          cov[rs] |= 1u << bl;
        }
      }
    }
    sorted.clear();
    for (int lo = 0; lo < L; ++lo)
      for (int hi = lo; hi < L; ++hi)
        if (ok[lo * L + hi])
          sorted.push_back(lo * L + hi);
    // Part 264: the order of the ranges, by LA_ORDER -- stable (std::stable_sort, the default), insertion (a stable
    // insertion sort), heap (a min-heap by (base, rs), popped only as far as resolve reads). All give one order.
    heapPart.clear();
    if (gOrder == 2) {
      heapPart.swap(sorted);
      std::make_heap(heapPart.begin(), heapPart.end(), after);
    } else if (gOrder == 1) {
      for (size_t i = 1; i < sorted.size(); ++i) {
        const int v = sorted[i];
        const double b = base[v];
        size_t j = i;
        for (; j > 0 && b < base[sorted[j - 1]]; --j)
          sorted[j] = sorted[j - 1];
        sorted[j] = v;
      }
    } else {
      std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) { return base[a] < base[b]; });
    }
  };
  auto resolve = [&](int u, int ref, double &outTotal, int &outRs) -> bool {
    outTotal = kInf;
    outRs = -1;
    int loMax = ref, hiMin = ref;
    if (I.pinLo[u] >= 0) {
      loMax = std::min(loMax, I.pinLo[u]);
      hiMin = std::max(hiMin, I.pinHi[u]);
    }
    for (size_t i = 0;; ++i) {
      if (i == sorted.size()) {
        if (heapPart.empty())
          break;
        std::pop_heap(heapPart.begin(), heapPart.end(), after);
        sorted.push_back(heapPart.back());
        heapPart.pop_back();
      }
      const int rs = sorted[i];
      const int lo = rs / L, hi = rs % L;
      if (lo > loMax || hi < hiMin)
        continue;
      if (nonneg && outRs >= 0 && base[rs] > outTotal)
        break;
      double total = base[rs];
      if (vd)
        for (int z = std::max(lo, 1); z < hi; ++z) {
          if ((u != 0 && z == ref) || ((cov[rs] >> z) & 1u))
            continue;
          const size_t slot = size_t(u) * L + z;
          for (int k = 0; k < I.vdCnt[slot]; ++k)
            total += prod[slot * 2 + k];
        }
      if (outRs < 0 || total < outTotal || (total == outTotal && rs < outRs)) {
        outTotal = total;
        outRs = rs;
      }
    }
    return outRs >= 0;
  };
  for (auto it = R.order.rbegin(); it != R.order.rend(); ++it) {
    const int u = *it, pe = R.parentEdge[u];
    if (pe < 0)
      continue;
    fill(u);
    for (int l = 0; l < L; ++l) {
      const double b = I.W[size_t(pe) * L + l];
      if (b >= kInf)
        continue;
      double t;
      int rs;
      if (!resolve(u, l, t, rs))
        continue;
      dp[size_t(pe) * L + l] = b + t;
      rangeTable[size_t(pe) * L + l] = rs;
    }
  }
  fill(0);
  double bestRoot = kInf;
  int bestL = 0, bestRs = -1;
  for (int r = 0; r < L; ++r) {
    double t;
    int rs;
    if (!resolve(0, r, t, rs))
      continue;
    if (t < bestRoot) {
      bestRoot = t;
      bestL = r;
      bestRs = rs;
    }
  }
  if (bestRs < 0 || bestRoot >= kInf)
    return false;
  A.rootLayer = bestL;
  A.cost = bestRoot;
  A.edgeLayer.assign(I.m, 0);
  A.lo.assign(n, 0);
  A.hi.assign(n, 0);
  auto pick = [&](int ce, int lo, int hi) {
    double best = kInf;
    int bl = 0;
    for (int cl = lo; cl <= hi; ++cl) {
      const double d = dp[size_t(ce) * L + cl];
      if (d < kInf && d < best) {
        best = d;
        bl = cl;
      }
    }
    return bl;
  };
  for (int p = 0; p < n; ++p) { // BFS order: a node's parent edge has its layer before the node is reached
    const int u = R.order[p], pe = R.parentEdge[u];
    const int rs = pe < 0 ? bestRs : rangeTable[size_t(pe) * L + A.edgeLayer[pe]];
    A.lo[u] = rs / L;
    A.hi[u] = rs % L;
    for (int k = R.childStart[u]; k < R.childStart[u + 1]; ++k)
      A.edgeLayer[R.childList[k]] = pick(R.childList[k], rs / L, rs % L);
  }
  return true;
}

static bool sameAnswer(const Instance &I, const Answer &A) {
  if (A.rootLayer != I.rootLayer || A.cost != I.rootCost || A.edgeLayer != I.edgeLayer)
    return false;
  for (int u = 0; u < I.n; ++u)
    if (A.lo[u] != I.rangeLo[u] || A.hi[u] != I.rangeHi[u])
      return false;
  return true;
}

struct GpuInst {
  uint32_t L, n, m, nodeOff, childOff, edgeOff, levelOff, nLevels, outOff;
  float viaUnit;
};

int main(int argc, char **argv) {
  @autoreleasepool {
    if (const char *o = getenv("LA_ORDER"))
      gOrder = std::string(o) == "heap" ? 2 : std::string(o) == "insertion" ? 1 : 0;
    int tg = 32, batch = 0, repeat = 5;
    std::string kernelName = "simd";
    std::vector<const char *> files;
    std::vector<std::string> listed;
    for (int i = 1; i < argc; ++i) {
      if (!std::strcmp(argv[i], "--tg") && i + 1 < argc)
        tg = std::atoi(argv[++i]);
      else if (!std::strcmp(argv[i], "--batch") && i + 1 < argc)
        batch = std::atoi(argv[++i]);
      else if (!std::strcmp(argv[i], "--repeat") && i + 1 < argc)
        repeat = std::max(1, std::atoi(argv[++i]));
      else if (!std::strcmp(argv[i], "--kernel") && i + 1 < argc)
        kernelName = argv[++i];
      else if (!std::strcmp(argv[i], "--list") && i + 1 < argc) { // one instance path per line
        FILE *lf = std::fopen(argv[++i], "r");
        if (!lf) {
          std::fprintf(stderr, "cannot read %s\n", argv[i]);
          return 2;
        }
        char line[4096];
        while (std::fgets(line, sizeof line, lf)) {
          line[std::strcspn(line, "\r\n")] = 0;
          if (*line)
            listed.push_back(line);
        }
        std::fclose(lf);
      } else
        files.push_back(argv[i]);
    }
    for (const std::string &p : listed)
      files.push_back(p.c_str());
    if (kernelName != "simd" && kernelName != "thread") {
      std::fprintf(stderr, "--kernel must be simd or thread\n");
      return 2;
    }
    if (kernelName == "simd" && (tg < 32 || tg > 256 || tg % 32)) {
      std::fprintf(stderr, "--tg must be 32..256, a multiple of 32, for simd\n");
      return 2;
    }
    std::vector<Instance> inst;
    for (const char *p : files) {
      Instance I;
      if (load(p, I))
        inst.push_back(std::move(I));
      else
        std::fprintf(stderr, "skipped %s\n", p);
    }
    if (inst.empty()) {
      std::fprintf(stderr, "no instances\n");
      return 2;
    }
    const size_t N = inst.size();
    if (batch <= 0)
      batch = int(N);

    // CPU: ref (must equal the dump), then mask (must equal ref); each timed per instance, best of 3
    std::vector<Answer> cpu(N);
    std::vector<double> refSec(N, 1e30), maskSec(N, 1e30), pruneSec(N, 1e30);
    int refOk = 0, maskOk = 0, pruneOk = 0;
    for (size_t k = 0; k < N; ++k) {
      Answer A, B, C;
      for (int r = 0; r < 3; ++r) {
        auto t0 = std::chrono::steady_clock::now();
        solveCpu(inst[k], A, false);
        auto t1 = std::chrono::steady_clock::now();
        solveCpu(inst[k], B, true);
        auto t2 = std::chrono::steady_clock::now();
        solvePrune(inst[k], C);
        auto t3 = std::chrono::steady_clock::now();
        refSec[k] = std::min(refSec[k], std::chrono::duration<double>(t1 - t0).count());
        maskSec[k] = std::min(maskSec[k], std::chrono::duration<double>(t2 - t1).count());
        pruneSec[k] = std::min(pruneSec[k], std::chrono::duration<double>(t3 - t2).count());
      }
      refOk += sameAnswer(inst[k], A);
      maskOk += sameAnswer(inst[k], B);
      pruneOk += sameAnswer(inst[k], C);
      cpu[k] = A;
    }

    // GPU inputs (host prep timed: rooting the tree, levels, float conversion)
    auto h0 = std::chrono::steady_clock::now();
    std::vector<GpuInst> gi(N);
    std::vector<int32_t> order, parentEdge, childStart, childList, pinLo, pinHi, levels;
    std::vector<float> vdS, W;
    size_t nodeTot = 0, edgeTot = 0;
    for (size_t k = 0; k < N; ++k) {
      const Instance &I = inst[k];
      Rooted R;
      root(I, R);
      GpuInst &G = gi[k];
      G.L = I.L;
      G.n = I.n;
      G.m = I.m;
      G.nodeOff = uint32_t(nodeTot);
      G.childOff = uint32_t(childList.size());
      G.edgeOff = uint32_t(edgeTot);
      G.outOff = uint32_t(edgeTot);
      G.viaUnit = float(I.viaUnit);
      order.insert(order.end(), R.order.begin(), R.order.end());
      parentEdge.insert(parentEdge.end(), R.parentEdge.begin(), R.parentEdge.end());
      childStart.insert(childStart.end(), R.childStart.begin(), R.childStart.end());
      childList.insert(childList.end(), R.childList.begin(), R.childList.end());
      pinLo.insert(pinLo.end(), I.pinLo.begin(), I.pinLo.end());
      pinHi.insert(pinHi.end(), I.pinHi.begin(), I.pinHi.end());
      for (size_t s = 0; s < size_t(I.n) * I.L; ++s) {
        double t = 0;
        for (int j = 0; j < I.vdCnt[s]; ++j)
          t += I.vdA[s * 2 + j] * I.vdB[s * 2 + j];
        vdS.push_back(float(t));
      }
      for (double w : I.W)
        W.push_back(w >= I.kInf ? INFINITY : float(w));
      G.levelOff = uint32_t(levels.size());
      levels.push_back(0);
      for (int p = 1; p < I.n; ++p)
        if (R.depth[R.order[p]] != R.depth[R.order[p - 1]])
          levels.push_back(p);
      levels.push_back(I.n);
      G.nLevels = uint32_t(levels.size() - G.levelOff - 1);
      nodeTot += I.n;
      edgeTot += size_t(I.m);
    }
    const double hostPrep = std::chrono::duration<double>(std::chrono::steady_clock::now() - h0).count();
    const size_t LMAX = 16;

    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!dev) {
      std::fprintf(stderr, "no Metal device\n");
      return 2;
    }
    NSError *e = nil;
    MTLCompileOptions *opt = [MTLCompileOptions new];
    opt.mathMode = MTLMathModeSafe; // infinities mark infeasible layers: fast math may assume there are none
    id<MTLLibrary> lib = [dev newLibraryWithSource:@(kMsl) options:opt error:&e];
    if (!lib) {
      std::fprintf(stderr, "kernel compile failed: %s\n", e.localizedDescription.UTF8String);
      return 2;
    }
    const std::string fn = kernelName == "thread" ? "thread_" : "simd_";
    id<MTLComputePipelineState> pso = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@(fn.c_str())]
                                                                         error:&e];
    if (!pso) {
      std::fprintf(stderr, "pipeline failed: %s\n", e.localizedDescription.UTF8String);
      return 2;
    }
    auto mk = [&](const void *p, size_t bytes) {
      return [dev newBufferWithBytes:p length:std::max<size_t>(bytes, 8) options:MTLResourceStorageModeShared];
    };
    auto mkz = [&](size_t bytes) {
      return [dev newBufferWithLength:std::max<size_t>(bytes, 8) options:MTLResourceStorageModeShared];
    };
    id<MTLBuffer> bInst = mk(gi.data(), gi.size() * sizeof(GpuInst));
    id<MTLBuffer> bOrd = mk(order.data(), order.size() * 4), bPar = mk(parentEdge.data(), parentEdge.size() * 4);
    id<MTLBuffer> bCs = mk(childStart.data(), childStart.size() * 4), bCl = mk(childList.data(), childList.size() * 4);
    id<MTLBuffer> bPlo = mk(pinLo.data(), pinLo.size() * 4), bPhi = mk(pinHi.data(), pinHi.size() * 4);
    id<MTLBuffer> bVd = mk(vdS.data(), vdS.size() * 4), bW = mk(W.data(), W.size() * 4);
    id<MTLBuffer> bDp = mkz(W.size() * 4), bCh = mkz(W.size() * 2);
    id<MTLBuffer> bLev = mk(levels.data(), levels.size() * 4);
    id<MTLBuffer> bRc = mkz(N * 4), bRl = mkz(N * 4), bRr = mkz(N * 2), bOut = mkz(edgeTot);
    id<MTLBuffer> bSb = mkz(size_t(batch) * 136 * 4), bSm = mkz(size_t(batch) * 136 * 4);
    id<MTLCommandQueue> queue = [dev newCommandQueue];
    (void)LMAX;

    auto run = [&](size_t from, size_t count, double &gpuSec) {
      id<MTLCommandBuffer> cb = [queue commandBuffer];
      id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
      [enc setComputePipelineState:pso];
      id<MTLBuffer> bufs[] = {bInst, bOrd, bPar, bCs, bCl, bPlo, bPhi, bVd, bW, bDp, bCh, bLev, bRc, bRl, bRr, bOut};
      for (int i = 0; i < 16; ++i)
        [enc setBuffer:bufs[i] offset:0 atIndex:i];
      const uint32_t first = uint32_t(from), cnt = uint32_t(count);
      [enc setBytes:&first length:4 atIndex:16];
      if (kernelName == "thread") {
        [enc setBytes:&cnt length:4 atIndex:17];
        [enc setBuffer:bSb offset:0 atIndex:18];
        [enc setBuffer:bSm offset:0 atIndex:19];
        const size_t t = std::min<size_t>(64, pso.maxTotalThreadsPerThreadgroup);
        [enc dispatchThreadgroups:MTLSizeMake((count + t - 1) / t, 1, 1) threadsPerThreadgroup:MTLSizeMake(t, 1, 1)];
      } else {
        [enc dispatchThreadgroups:MTLSizeMake(count, 1, 1) threadsPerThreadgroup:MTLSizeMake(size_t(tg), 1, 1)];
      }
      [enc endEncoding];
      [cb commit];
      [cb waitUntilCompleted];
      gpuSec = cb.GPUEndTime - cb.GPUStartTime;
      if (cb.error || cb.status != MTLCommandBufferStatusCompleted)
        std::fprintf(stderr, "GPU error (status %d): %s\n", int(cb.status),
                     cb.error ? cb.error.localizedDescription.UTF8String : "-");
    };
    double dummy;
    run(0, std::min<size_t>(N, 4), dummy);
    double gpuSec = 1e30, gpuWall = 1e30;
    for (int r = 0; r < repeat; ++r) {
      double sec = 0;
      auto w0 = std::chrono::steady_clock::now();
      for (size_t from = 0; from < N; from += size_t(batch)) {
        double s;
        run(from, std::min<size_t>(size_t(batch), N - from), s);
        sec += s;
      }
      gpuSec = std::min(gpuSec, sec);
      gpuWall = std::min(gpuWall, std::chrono::duration<double>(std::chrono::steady_clock::now() - w0).count());
    }

    // check and report
    const float *rc = static_cast<const float *>(bRc.contents);
    const int32_t *rl = static_cast<const int32_t *>(bRl.contents);
    const uint8_t *ol = static_cast<const uint8_t *>(bOut.contents);
    if (std::getenv("LA_DEBUG"))
      for (size_t k = 0; k < std::min<size_t>(N, 3); ++k)
        std::fprintf(stderr, "debug %zu: gpu root %d cost %g out0 %d | cpu root %d cost %g e0 %d\n", k, rl[k], double(rc[k]),
                     int(ol[gi[k].outOff]), cpu[k].rootLayer, cpu[k].cost, cpu[k].edgeLayer[0]);
    if (std::getenv("LA_DEBUG")) {
      const float *dpv = static_cast<const float *>(bDp.contents);
      for (int l = 0; l < inst[0].L; ++l)
        std::fprintf(stderr, "  l%d W %g gpuW %g dp %g vd %g\n", l, inst[0].W[l], double(W[l]), double(dpv[l]), double(vdS[l]));
    }
    int gpuSame = 0, gpuFail = 0;
    double worstRel = 0, refTot = 0, maskTot = 0, pruneTot = 0, routerTot = 0, nodes = 0;
    std::printf("file\tn\tL\trouterUs\trefUs\tmaskUs\trefOk\tmaskOk\tgpuSame\trel\tpruneUs\n");
    for (size_t k = 0; k < N; ++k) {
      const Instance &I = inst[k];
      const Answer &A = cpu[k];
      bool same = rl[k] == A.rootLayer;
      for (int ed = 0; ed < I.m && same; ++ed)
        same = int(ol[gi[k].outOff + ed]) == A.edgeLayer[ed];
      const double rel = std::fabs(double(rc[k]) - A.cost) / std::max(1e-300, std::fabs(A.cost));
      gpuSame += same;
      gpuFail += rl[k] < 0;
      if (std::isfinite(rel))
        worstRel = std::max(worstRel, rel);
      refTot += refSec[k];
      maskTot += maskSec[k];
      pruneTot += pruneSec[k];
      routerTot += double(I.ns) * 1e-9;
      nodes += I.n;
      const char *base = std::strrchr(I.path.c_str(), '/');
      std::printf("%s\t%d\t%d\t%.1f\t%.1f\t%.1f\t%d\t%d\t%d\t%.2e\t%.1f\n", base ? base + 1 : I.path.c_str(), I.n, I.L,
                  double(I.ns) * 1e-3, refSec[k] * 1e6, maskSec[k] * 1e6, int(sameAnswer(I, A)), 1, int(same), rel,
                  pruneSec[k] * 1e6);
    }
    std::fprintf(stderr,
                 "instances %zu (%.0f nodes)  kernel %s  threadgroup %d  batch %d\n"
                 "CPU ref = dumped answer on %d of %zu; CPU mask = dumped answer on %d; CPU prune = dumped answer on %d\n"
                 "GPU (float) same layers as CPU on %d of %zu (%d found no answer); worst cost rel %.2e\n"
                 "router's own calls (incl. pricing, 8-thread run): %.4f s\n"
                 "CPU ref (one thread): %.4f s   CPU mask: %.4f s   CPU prune: %.4f s\n"
                 "GPU host prep: %.4f s   GPU (best of %d): %.4f s GPU time, %.4f s wall\n",
                 N, nodes, kernelName.c_str(), tg, batch, refOk, N, maskOk, pruneOk, gpuSame, N, gpuFail, worstRel, routerTot,
                 refTot, maskTot, pruneTot, hostPrep, repeat, gpuSec, gpuWall);
  }
  return 0;
}
