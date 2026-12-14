// maze_metal_bench.mm -- how fast the Mac's GPU solves pd39route's real maze searches (HISTORY_COST_SWEEP.md Part 262;
// recaps/unexplored-2026-11-26.md idea #13). A measurement tool, not part of any router: it reads search instances
// dumped by pd39route (PD39ROUTE_SEARCH_DUMP: the box, its 2D edge costs as the search saw them, sources, sinks, the
// cost the search found, its expansions, and -- since Part 197 -- the stage it ran in), solves each on the CPU and on
// the GPU, checks the costs agree, and times both.
//
//   CPU: multi-source Dijkstra in double, stopped when the first sink settles (the router's one-ended search without
//        its heuristic; Part 153 found the heuristic prunes nothing late in a run). Its cost must equal the dumped one.
//   GPU: "sweeping" Bellman-Ford, one threadgroup per search, distances in float in device memory: each iteration
//        scans every row left-to-right and right-to-left (one thread per row), then every column both ways (one
//        thread per column), until an iteration changes nothing. A fixed point of the relaxations is the shortest-
//        path distance, so it is exact up to float rounding; it solves the whole box (no early stop at the sink), and
//        the number of iterations is set by how often the cheapest routes turn between rows and columns.
//
// Modes (all instances in one dispatch = throughput, as a batched slow tier or region stage would use it; one
// dispatch per search = latency, as the sequential region stage would):
//
//   ./maze_metal_bench [--kernel sweep|diag|nearfar] [--delta M] [--tg 256] [--batch N] [--repeat 5] [--latency K]
//                      FILE.bin...
//
// Build (Command Line Tools only; the kernel is compiled at run time from the source below):
//   clang++ -std=c++17 -O2 -Wall -Wextra -fobjc-arc maze_metal_bench.mm -o maze_metal_bench \
//       -framework Foundation -framework Metal
//
// Licence: Apache-2.0 (LICENSE).

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <queue>
#include <string>
#include <vector>

static const char *kMsl = R"MSL(
#include <metal_stdlib>
using namespace metal;

struct Inst {
  uint w, h;
  uint hcOff, vcOff, dOff;
  uint srcOff, ns, snkOff, nk;
  uint qOff;
};

kernel void sweep(device const Inst *inst [[buffer(0)]], device const float *hc [[buffer(1)]],
                  device const float *vc [[buffer(2)]], device float *dist [[buffer(3)]],
                  device const uint *nodes [[buffer(4)]], device float *outCost [[buffer(5)]],
                  device uint *outIters [[buffer(6)]], constant uint &first [[buffer(7)]],
                  uint tgi [[threadgroup_position_in_grid]], uint tid [[thread_index_in_threadgroup]],
                  uint T [[threads_per_threadgroup]]) {
  const Inst I = inst[first + tgi];
  device float *d = dist + I.dOff;
  device const float *H = hc + I.hcOff;
  device const float *V = vc + I.vcOff;
  const uint w = I.w, h = I.h, n = w * h;
  threadgroup atomic_uint changed;
  for (uint i = tid; i < n; i += T)
    d[i] = INFINITY;
  threadgroup_barrier(mem_flags::mem_device);
  for (uint k = tid; k < I.ns; k += T)
    d[nodes[I.srcOff + k]] = 0.0f;
  uint it = 0;
  while (true) {
    if (tid == 0)
      atomic_store_explicit(&changed, 0u, memory_order_relaxed);
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
    bool ch = false;
    for (uint y = tid; y < h; y += T) {
      device float *r = d + y * w;
      device const float *hr = H + y * (w - 1);
      float c = r[0];
      for (uint x = 1; x < w; ++x) {
        float v = r[x];
        const float nd = c + hr[x - 1];
        if (nd < v) { r[x] = nd; v = nd; ch = true; }
        c = v;
      }
      c = r[w - 1];
      for (int x = int(w) - 2; x >= 0; --x) {
        float v = r[x];
        const float nd = c + hr[x];
        if (nd < v) { r[x] = nd; v = nd; ch = true; }
        c = v;
      }
    }
    threadgroup_barrier(mem_flags::mem_device);
    for (uint x = tid; x < w; x += T) {
      float c = d[x];
      for (uint y = 1; y < h; ++y) {
        float v = d[y * w + x];
        const float nd = c + V[(y - 1) * w + x];
        if (nd < v) { d[y * w + x] = nd; v = nd; ch = true; }
        c = v;
      }
      c = d[(h - 1) * w + x];
      for (int y = int(h) - 2; y >= 0; --y) {
        float v = d[uint(y) * w + x];
        const float nd = c + V[uint(y) * w + x];
        if (nd < v) { d[uint(y) * w + x] = nd; v = nd; ch = true; }
        c = v;
      }
    }
    if (ch)
      atomic_store_explicit(&changed, 1u, memory_order_relaxed);
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
    ++it;
    const uint any = atomic_load_explicit(&changed, memory_order_relaxed);
    threadgroup_barrier(mem_flags::mem_threadgroup);
    if (any == 0u)
      break;
  }
  if (tid == 0) {
    float best = INFINITY;
    for (uint k = 0; k < I.nk; ++k)
      best = min(best, d[nodes[I.snkOff + k]]);
    outCost[first + tgi] = best;
    outIters[first + tgi] = it;
  }
}

// Diagonal sweeps (the fast-sweeping order): four Gauss-Seidel passes, one per quadrant direction, each visiting
// the box anti-diagonal by anti-diagonal; a cell takes the better of its two upstream neighbours (left or right,
// below or above, by the pass), so every route that is monotone in x and y within one quadrant is found in one
// pass, and an iteration (four passes) is needed only per reversal of direction. Cells on one diagonal are
// independent: one barrier per diagonal.
kernel void diag(device const Inst *inst [[buffer(0)]], device const float *hc [[buffer(1)]],
                 device const float *vc [[buffer(2)]], device float *dist [[buffer(3)]],
                 device const uint *nodes [[buffer(4)]], device float *outCost [[buffer(5)]],
                 device uint *outIters [[buffer(6)]], constant uint &first [[buffer(7)]],
                 uint tgi [[threadgroup_position_in_grid]], uint tid [[thread_index_in_threadgroup]],
                 uint T [[threads_per_threadgroup]]) {
  const Inst I = inst[first + tgi];
  device float *d = dist + I.dOff;
  device const float *H = hc + I.hcOff;
  device const float *V = vc + I.vcOff;
  const uint w = I.w, h = I.h, n = w * h;
  threadgroup atomic_uint changed;
  for (uint i = tid; i < n; i += T)
    d[i] = INFINITY;
  threadgroup_barrier(mem_flags::mem_device);
  for (uint k = tid; k < I.ns; k += T)
    d[nodes[I.srcOff + k]] = 0.0f;
  uint it = 0;
  while (true) {
    if (tid == 0)
      atomic_store_explicit(&changed, 0u, memory_order_relaxed);
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
    bool ch = false;
    for (uint q = 0; q < 4; ++q) {
      const bool fx = (q & 1u) == 0u, fy = (q & 2u) == 0u;
      for (uint s = 0; s + 1 < w + h; ++s) {
        const uint lo = s >= h ? s - (h - 1) : 0u, hi = min(s, w - 1);
        for (uint xr = lo + tid; xr <= hi; xr += T) {
          const uint yr = s - xr;
          const uint x = fx ? xr : w - 1 - xr, y = fy ? yr : h - 1 - yr;
          const uint i = y * w + x;
          const float v = d[i];
          float best = v;
          if (xr > 0) {
            const uint xp = fx ? x - 1 : x + 1;
            best = min(best, d[y * w + xp] + H[y * (w - 1) + min(x, xp)]);
          }
          if (yr > 0) {
            const uint yp = fy ? y - 1 : y + 1;
            best = min(best, d[yp * w + x] + V[min(y, yp) * w + x]);
          }
          if (best < v) { d[i] = best; ch = true; }
        }
        threadgroup_barrier(mem_flags::mem_device);
      }
    }
    if (ch)
      atomic_store_explicit(&changed, 1u, memory_order_relaxed);
    threadgroup_barrier(mem_flags::mem_device | mem_flags::mem_threadgroup);
    ++it;
    const uint any = atomic_load_explicit(&changed, memory_order_relaxed);
    threadgroup_barrier(mem_flags::mem_threadgroup);
    if (any == 0u)
      break;
  }
  if (tid == 0) {
    float best = INFINITY;
    for (uint k = 0; k < I.nk; ++k)
      best = min(best, d[nodes[I.snkOff + k]]);
    outCost[first + tgi] = best;
    outIters[first + tgi] = it;
  }
}
// Near-far (Davidson et al.), one search per 32-lane SIMD group: work in proportion to the nodes the search reaches,
// not to its box. dist holds float bit patterns (non-negative floats order as unsigned integers), pre-set to +inf
// as the router's generation stamps would; relaxations use an atomic minimum. Nodes whose new distance is below the
// threshold `thr` go to the near queue, processed Bellman-Ford fashion until empty (then every node closer than thr
// is final); the rest wait in the far queue. A sink found at cost `best` prunes every relaxation at or above it; the
// search ends when the near queue empties with best <= thr. Exact up to float rounding. Lanes share queue slots by
// SIMD prefix sums, so no barrier is ever needed beyond the SIMD group's own lockstep.
kernel void nearfar(device const Inst *inst [[buffer(0)]], device const float *hc [[buffer(1)]],
                    device const float *vc [[buffer(2)]], device atomic_uint *dist [[buffer(3)]],
                    device const uint *nodes [[buffer(4)]], device float *outCost [[buffer(5)]],
                    device uint *outIters [[buffer(6)]], constant uint &first [[buffer(7)]],
                    device const uchar *isSink [[buffer(8)]], device uint *qbuf [[buffer(9)]],
                    device const float *delta [[buffer(10)]], constant uint &count [[buffer(11)]],
                    device uint *outWork [[buffer(12)]],
                    uint tgi [[threadgroup_position_in_grid]], uint sg [[simdgroup_index_in_threadgroup]],
                    uint nsg [[simdgroups_per_threadgroup]], uint lane [[thread_index_in_simdgroup]]) {
  uint k = tgi * nsg + sg;
  if (k >= count)
    return;
  k += first;
  const Inst I = inst[k];
  device atomic_uint *d = dist + I.dOff;
  device const uchar *sk = isSink + I.dOff;
  device const float *H = hc + I.hcOff;
  device const float *V = vc + I.vcOff;
  const uint w = I.w, h = I.h, cells = w * h, cap = 2 * cells + 64;
  device uint *nearA = qbuf + I.qOff;
  device uint *nearB = nearA + cap;
  device uint *far = nearB + cap;
  const float D = delta[k];
  float thr = D, best = INFINITY;
  bool overflow = false;
  for (uint i = lane; i < I.ns; i += 32) {
    const uint s = nodes[I.srcOff + i];
    atomic_store_explicit(&d[s], 0u, memory_order_relaxed);
    nearA[i] = s;
  }
  simdgroup_barrier(mem_flags::mem_device);
  uint nA = I.ns, nF = 0, phases = 0, work = 0;
  float settledBelow = 0.0f; // every node closer than this is final
  while (true) {
    while (nA > 0) {
      ++phases;
      uint nB = 0;
      for (uint base = 0; base < nA; base += 32) {
        const uint i = base + lane;
        const bool valid = i < nA;
        const uint v = valid ? nearA[i] : 0u;
        const float dv = valid ? as_type<float>(atomic_load_explicit(&d[v], memory_order_relaxed)) : INFINITY;
        best = min(best, simd_min(valid && sk[v] ? dv : INFINITY));
        const bool act = valid && dv < best;
        const uint x = v % w, y = v / w;
        for (uint dir = 0; dir < 4; ++dir) {
          bool ok = act;
          uint u = 0;
          float c = INFINITY;
          if (ok) {
            if (dir == 0) { ok = x > 0; if (ok) { u = v - 1; c = H[y * (w - 1) + x - 1]; } }
            else if (dir == 1) { ok = x + 1 < w; if (ok) { u = v + 1; c = H[y * (w - 1) + x]; } }
            else if (dir == 2) { ok = y > 0; if (ok) { u = v - w; c = V[(y - 1) * w + x]; } }
            else { ok = y + 1 < h; if (ok) { u = v + w; c = V[y * w + x]; } }
          }
          const float nd = dv + c;
          ok = ok && c < INFINITY && nd < best;
          bool imp = false;
          if (ok) {
            const uint nb = as_type<uint>(nd);
            const uint old = atomic_fetch_min_explicit(&d[u], nb, memory_order_relaxed);
            imp = nb < old;
          }
          const bool toNear = imp && nd < thr, toFar = imp && !(nd < thr);
          const uint pn = simd_prefix_exclusive_sum(toNear ? 1u : 0u), tn = simd_sum(toNear ? 1u : 0u);
          const uint pf = simd_prefix_exclusive_sum(toFar ? 1u : 0u), tf = simd_sum(toFar ? 1u : 0u);
          if (toNear && nB + pn < cap) nearB[nB + pn] = u;
          if (toFar && nF + pf < cap) far[nF + pf] = u;
          nB += tn;
          nF += tf;
          work += simd_sum(ok ? 1u : 0u);
        }
      }
      simdgroup_barrier(mem_flags::mem_device);
      if (nB > cap || nF > cap) { overflow = true; nB = min(nB, cap); nF = min(nF, cap); }
      device uint *t = nearA; nearA = nearB; nearB = t;
      nA = nB;
    }
    settledBelow = thr;
    if (best <= thr || nF == 0)
      break;
    // next threshold: past the nearest waiting node, at least one Delta on
    float mn = INFINITY;
    for (uint base = 0; base < nF; base += 32) {
      const uint i = base + lane;
      if (i < nF) {
        const float dv = as_type<float>(atomic_load_explicit(&d[far[i]], memory_order_relaxed));
        if (dv >= settledBelow) mn = min(mn, dv);
      }
    }
    mn = simd_min(mn);
    if (!(mn < best))
      break;                    // nothing waiting can improve the sink: best is final
    thr = max(thr, mn) + D;
    // split far: settled (stale) entries dropped, those now below thr to near, the rest kept (compacted in place)
    uint keep = 0;
    nA = 0;
    for (uint base = 0; base < nF; base += 32) {
      const uint i = base + lane;
      const bool valid = i < nF;
      const uint v = valid ? far[i] : 0u;
      const float dv = valid ? as_type<float>(atomic_load_explicit(&d[v], memory_order_relaxed)) : INFINITY;
      const bool live = valid && dv >= settledBelow && dv < best;
      const bool toNear = live && dv < thr, stay = live && !(dv < thr);
      const uint pn = simd_prefix_exclusive_sum(toNear ? 1u : 0u), tn = simd_sum(toNear ? 1u : 0u);
      const uint ps = simd_prefix_exclusive_sum(stay ? 1u : 0u), ts = simd_sum(stay ? 1u : 0u);
      simdgroup_barrier(mem_flags::mem_device);
      if (toNear) nearA[nA + pn] = v;
      if (stay) far[keep + ps] = v;
      nA += tn;
      keep += ts;
    }
    simdgroup_barrier(mem_flags::mem_device);
    nF = keep;
  }
  if (lane == 0) {
    outCost[k] = best;
    outIters[k] = overflow ? 0xffffffffu : phases;
    outWork[k] = work;
  }
}
)MSL";

struct Instance {
  std::string path;
  int w = 0, h = 0;
  std::vector<int> src, snk;     // node indices inside the box
  std::vector<double> hc, vc;    // negative = no edge
  double C = 0, pops = 0, hs = 0;
  int tag = -1;                  // 1 region stage, 2 slow tier, 0 elsewhere, -1 not recorded (before Part 197)
};

static bool load(const char *path, Instance &I) {
  FILE *f = std::fopen(path, "rb");
  if (!f)
    return false;
  std::vector<char> b;
  char buf[1 << 16];
  size_t r;
  while ((r = std::fread(buf, 1, sizeof buf, f)) > 0)
    b.insert(b.end(), buf, buf + r);
  std::fclose(f);
  if (b.size() < 24)
    return false;
  int32_t hdr[6];
  std::memcpy(hdr, b.data(), 24);
  const int x0 = hdr[0], y0 = hdr[1], w = hdr[2], h = hdr[3], ns = hdr[4], nk = hdr[5];
  size_t o = 24;
  const size_t nh = size_t(w - 1) * h, nv = size_t(w) * (h - 1);
  const size_t need = o + 8 * size_t(ns + nk) + 8 * (nh + nv) + 24;
  if (w < 1 || h < 1 || b.size() < need)
    return false;
  I.path = path;
  I.w = w;
  I.h = h;
  auto inBox = [&](int x, int y) { return x >= x0 && x < x0 + w && y >= y0 && y < y0 + h; };
  for (int i = 0; i < ns + nk; ++i) {
    int32_t xy[2];
    std::memcpy(xy, b.data() + o, 8);
    o += 8;
    if (!inBox(xy[0], xy[1]))
      continue;
    const int node = (xy[0] - x0) + (xy[1] - y0) * w;
    (i < ns ? I.src : I.snk).push_back(node);
  }
  I.hc.resize(nh);
  I.vc.resize(nv);
  std::memcpy(I.hc.data(), b.data() + o, 8 * nh);
  o += 8 * nh;
  std::memcpy(I.vc.data(), b.data() + o, 8 * nv);
  o += 8 * nv;
  double tail[4] = {0, 0, 0, -1};
  const size_t left = (b.size() - o) / 8;
  std::memcpy(tail, b.data() + o, 8 * std::min<size_t>(left, 4));
  I.C = tail[0];
  I.pops = tail[1];
  I.hs = tail[2];
  I.tag = left >= 4 ? int(tail[3]) : -1;
  return !I.src.empty() && !I.snk.empty();
}

// Dijkstra to the first settled sink; returns the cost, counts settled nodes.
static double dijkstra(const Instance &I, long long &pops, std::vector<double> &dist, std::vector<char> &isSink) {
  const int w = I.w, h = I.h, n = w * h;
  dist.assign(n, std::numeric_limits<double>::infinity());
  isSink.assign(n, 0);
  for (int s : I.snk)
    isSink[s] = 1;
  using QE = std::pair<double, int>;
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
  for (int s : I.src) {
    dist[s] = 0;
    q.push({0.0, s});
  }
  pops = 0;
  while (!q.empty()) {
    const double dv = q.top().first;
    const int v = q.top().second;
    q.pop();
    if (dv > dist[v])
      continue;
    ++pops;
    if (isSink[v])
      return dv;
    const int x = v % w, y = v / w;
    auto relax = [&](int u, double c) {
      if (c < 0)
        return;
      const double nd = dv + c;
      if (nd < dist[u]) {
        dist[u] = nd;
        q.push({nd, u});
      }
    };
    if (x > 0)
      relax(v - 1, I.hc[size_t(y) * (w - 1) + x - 1]);
    if (x + 1 < w)
      relax(v + 1, I.hc[size_t(y) * (w - 1) + x]);
    if (y > 0)
      relax(v - w, I.vc[size_t(y - 1) * w + x]);
    if (y + 1 < h)
      relax(v + w, I.vc[size_t(y) * w + x]);
  }
  return std::numeric_limits<double>::infinity();
}

struct GpuInst {
  uint32_t w, h, hcOff, vcOff, dOff, srcOff, ns, snkOff, nk, qOff;
};

int main(int argc, char **argv) {
  @autoreleasepool {
    int tg = 256, batch = 0, latency = 0;
    double deltaMult = 1.0;
    int repeat = 5;
    std::string kernelName = "sweep";
    std::vector<const char *> files;
    for (int i = 1; i < argc; ++i) {
      if (!std::strcmp(argv[i], "--tg") && i + 1 < argc)
        tg = std::atoi(argv[++i]);
      else if (!std::strcmp(argv[i], "--batch") && i + 1 < argc)
        batch = std::atoi(argv[++i]);
      else if (!std::strcmp(argv[i], "--repeat") && i + 1 < argc)
        repeat = std::max(1, std::atoi(argv[++i]));
      else if (!std::strcmp(argv[i], "--delta") && i + 1 < argc)
        deltaMult = std::atof(argv[++i]);
      else if (!std::strcmp(argv[i], "--kernel") && i + 1 < argc)
        kernelName = argv[++i];
      else if (!std::strcmp(argv[i], "--latency") && i + 1 < argc)
        latency = std::atoi(argv[++i]);
      else
        files.push_back(argv[i]);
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

    // CPU reference
    std::vector<double> cpuCost(N);
    std::vector<long long> cpuPops(N);
    std::vector<double> cpuSec(N);
    {
      std::vector<double> dist;
      std::vector<char> isSink;
      for (size_t k = 0; k < N; ++k) {
        auto t0 = std::chrono::steady_clock::now();
        cpuCost[k] = dijkstra(inst[k], cpuPops[k], dist, isSink);
        cpuSec[k] = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      }
    }

    // GPU buffers
    std::vector<GpuInst> gi(N);
    std::vector<float> hcAll, vcAll;
    std::vector<uint32_t> nodes;
    size_t dTotal = 0, qTotal = 0;
    std::vector<float> deltas(N);
    for (size_t k = 0; k < N; ++k) {
      const Instance &I = inst[k];
      GpuInst &G = gi[k];
      G.w = I.w;
      G.h = I.h;
      G.hcOff = uint32_t(hcAll.size());
      for (double c : I.hc)
        hcAll.push_back(c < 0 ? INFINITY : float(c));
      G.vcOff = uint32_t(vcAll.size());
      for (double c : I.vc)
        vcAll.push_back(c < 0 ? INFINITY : float(c));
      G.dOff = uint32_t(dTotal);
      dTotal += size_t(I.w) * I.h;
      G.srcOff = uint32_t(nodes.size());
      G.ns = uint32_t(I.src.size());
      nodes.insert(nodes.end(), I.src.begin(), I.src.end());
      G.snkOff = uint32_t(nodes.size());
      G.nk = uint32_t(I.snk.size());
      nodes.insert(nodes.end(), I.snk.begin(), I.snk.end());
      G.qOff = uint32_t(qTotal);
      qTotal += 3 * (2 * size_t(I.w) * I.h + 64);
      std::vector<double> fin;
      for (double c : I.hc)
        if (c >= 0) fin.push_back(c);
      for (double c : I.vc)
        if (c >= 0) fin.push_back(c);
      std::nth_element(fin.begin(), fin.begin() + fin.size() / 2, fin.end());
      deltas[k] = float((fin.empty() ? 1.0 : fin[fin.size() / 2]) * deltaMult);
    }
    std::vector<uint8_t> isSink(std::max<size_t>(dTotal, 1), 0);
    for (size_t k = 0; k < N; ++k)
      for (int t : inst[k].snk)
        isSink[gi[k].dOff + t] = 1;
    const bool nearfar = kernelName == "nearfar";
    if (hcAll.empty())
      hcAll.push_back(0);
    if (vcAll.empty())
      vcAll.push_back(0);

    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!dev) {
      std::fprintf(stderr, "no Metal device\n");
      return 2;
    }
    NSError *e = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:@(kMsl) options:nil error:&e];
    if (!lib) {
      std::fprintf(stderr, "kernel compile failed: %s\n", e.localizedDescription.UTF8String);
      return 2;
    }
    id<MTLComputePipelineState> pso = [dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@(kernelName.c_str())]
                                                                         error:&e];
    if (!pso) {
      std::fprintf(stderr, "pipeline failed: %s\n", e.localizedDescription.UTF8String);
      return 2;
    }
    tg = std::min<int>(tg, int(pso.maxTotalThreadsPerThreadgroup));
    auto mk = [&](const void *p, size_t bytes) {
      return [dev newBufferWithBytes:p length:std::max<size_t>(bytes, 8) options:MTLResourceStorageModeShared];
    };
    id<MTLBuffer> bInst = mk(gi.data(), gi.size() * sizeof(GpuInst));
    id<MTLBuffer> bH = mk(hcAll.data(), hcAll.size() * 4), bV = mk(vcAll.data(), vcAll.size() * 4);
    id<MTLBuffer> bD = [dev newBufferWithLength:std::max<size_t>(dTotal * 4, 8) options:MTLResourceStorageModeShared];
    id<MTLBuffer> bN = mk(nodes.data(), nodes.size() * 4);
    id<MTLBuffer> bC = [dev newBufferWithLength:N * 4 options:MTLResourceStorageModeShared];
    id<MTLBuffer> bI = [dev newBufferWithLength:N * 4 options:MTLResourceStorageModeShared];
    id<MTLBuffer> bS = mk(isSink.data(), isSink.size());
    id<MTLBuffer> bQ = [dev newBufferWithLength:std::max<size_t>((nearfar ? qTotal : 1) * 4, 8)
                                        options:MTLResourceStorageModeShared];
    id<MTLBuffer> bDelta = mk(deltas.data(), N * 4);
    id<MTLBuffer> bW = [dev newBufferWithLength:N * 4 options:MTLResourceStorageModeShared];
    id<MTLCommandQueue> queue = [dev newCommandQueue];

    auto run = [&](size_t from, size_t count, double &gpuSec) {
      id<MTLCommandBuffer> cb = [queue commandBuffer];
      id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
      [enc setComputePipelineState:pso];
      [enc setBuffer:bInst offset:0 atIndex:0];
      [enc setBuffer:bH offset:0 atIndex:1];
      [enc setBuffer:bV offset:0 atIndex:2];
      [enc setBuffer:bD offset:0 atIndex:3];
      [enc setBuffer:bN offset:0 atIndex:4];
      [enc setBuffer:bC offset:0 atIndex:5];
      [enc setBuffer:bI offset:0 atIndex:6];
      const uint32_t first = uint32_t(from);
      [enc setBytes:&first length:4 atIndex:7];
      size_t groups = count;
      if (nearfar) { // the router's generation stamps make every node +inf at a search's start
        uint32_t *dd = static_cast<uint32_t *>(bD.contents);
        std::fill(dd, dd + dTotal, 0x7f800000u);
        const uint32_t cnt = uint32_t(count);
        [enc setBuffer:bS offset:0 atIndex:8];
        [enc setBuffer:bQ offset:0 atIndex:9];
        [enc setBuffer:bDelta offset:0 atIndex:10];
        [enc setBytes:&cnt length:4 atIndex:11];
        [enc setBuffer:bW offset:0 atIndex:12];
        groups = (count + size_t(tg / 32) - 1) / size_t(tg / 32);
      }
      [enc dispatchThreadgroups:MTLSizeMake(groups, 1, 1) threadsPerThreadgroup:MTLSizeMake(tg, 1, 1)];
      [enc endEncoding];
      [cb commit];
      [cb waitUntilCompleted];
      gpuSec = cb.GPUEndTime - cb.GPUStartTime;
      if (cb.error)
        std::fprintf(stderr, "GPU error: %s\n", cb.error.localizedDescription.UTF8String);
    };

    // warm-up
    double dummy;
    run(0, std::min<size_t>(N, 4), dummy);

    // throughput: batches of `batch`
    // throughput, best of `repeat` passes (the GPU's clock ramps up from idle; Part 262 saw 1.5x between runs)
    double gpuBatchSec = 1e30, gpuBatchWall = 1e30;
    for (int r = 0; r < repeat; ++r) {
      double sec = 0;
      auto w0 = std::chrono::steady_clock::now();
      for (size_t from = 0; from < N; from += batch) {
        double s;
        run(from, std::min<size_t>(batch, N - from), s);
        sec += s;
      }
      gpuBatchSec = std::min(gpuBatchSec, sec);
      gpuBatchWall = std::min(gpuBatchWall,
                              std::chrono::duration<double>(std::chrono::steady_clock::now() - w0).count());
    }

    std::vector<float> gCost(N);
    std::vector<uint32_t> gIt(N);
    std::memcpy(gCost.data(), bC.contents, N * 4);
    std::memcpy(gIt.data(), bI.contents, N * 4);
    std::vector<uint32_t> gWork(N);
    std::memcpy(gWork.data(), bW.contents, N * 4);
    double workSum = 0;
    int overflowed = 0;
    for (size_t k = 0; k < N; ++k) {
      workSum += gWork[k];
      overflowed += gIt[k] == 0xffffffffu;
    }
    if (nearfar)
      std::fprintf(stderr, "near-far: %.0f relaxations, %d queue overflows, Delta = %.2f x median edge cost\n",
                   workSum, overflowed, deltaMult);

    // latency: one search per dispatch, the first `latency` instances
    double latGpu = 0, latWall = 0;
    size_t latN = std::min<size_t>(N, size_t(std::max(latency, 0)));
    if (latN) {
      auto l0 = std::chrono::steady_clock::now();
      for (size_t k = 0; k < latN; ++k) {
        double s;
        run(k, 1, s);
        latGpu += s;
      }
      latWall = std::chrono::duration<double>(std::chrono::steady_clock::now() - l0).count();
    }

    // report
    int cpuOk = 0, gpuOk = 0;
    double worstRel = 0, cpuTot = 0, popsRec = 0, popsCpu = 0, cells = 0, cellIters = 0;
    std::vector<uint32_t> its;
    std::printf("file\ttag\tw\th\tdumpedC\tcpuC\tgpuC\trel\trouterPops\tcpuPops\tcpuUs\tgpuIters\n");
    for (size_t k = 0; k < N; ++k) {
      const Instance &I = inst[k];
      const double C = I.C;
      const bool cOk = std::fabs(cpuCost[k] - C) <= 1e-9 * std::max(1.0, std::fabs(C));
      const double rel = std::fabs(double(gCost[k]) - cpuCost[k]) / std::max(1e-300, std::fabs(cpuCost[k]));
      cpuOk += cOk;
      gpuOk += rel <= 1e-4;
      worstRel = std::max(worstRel, rel);
      cpuTot += cpuSec[k];
      popsRec += I.pops;
      popsCpu += double(cpuPops[k]);
      cells += double(I.w) * I.h;
      cellIters += double(I.w) * I.h * gIt[k];
      its.push_back(gIt[k]);
      const char *base = std::strrchr(I.path.c_str(), '/');
      std::printf("%s\t%d\t%d\t%d\t%.9g\t%.9g\t%.9g\t%.2e\t%.0f\t%lld\t%.1f\t%u\n", base ? base + 1 : I.path.c_str(),
                  I.tag, I.w, I.h, C, cpuCost[k], double(gCost[k]), rel, I.pops, cpuPops[k], cpuSec[k] * 1e6,
                  gIt[k]);
    }
    std::sort(its.begin(), its.end());
    std::fprintf(stderr,
                 "instances %zu  kernel %s  threadgroup %d  batch %d\n"
                 "cost check: CPU Dijkstra = dumped cost on %d of %zu; GPU within 1e-4 of CPU on %d (worst rel %.2e)\n"
                 "CPU Dijkstra (one thread): %.3f s, %.0f settled (router recorded %.0f expansions)\n"
                 "GPU sweeps: iterations median %u, p90 %u, max %u; %.0f cells, %.0f cell-iterations\n"
                 "GPU batched (best of %d): %.4f s GPU time, %.4f s wall\n",
                 N, kernelName.c_str(), tg, batch, cpuOk, N, gpuOk, worstRel, cpuTot, popsCpu, popsRec, its[its.size() / 2],
                 its[its.size() * 9 / 10], its.back(), cells, cellIters, repeat, gpuBatchSec, gpuBatchWall);
    if (latN)
      std::fprintf(stderr, "GPU one per dispatch (%zu): %.3f s GPU time, %.3f s wall, %.1f us wall per search\n", latN,
                   latGpu, latWall, latWall / latN * 1e6);
  }
  return 0;
}
