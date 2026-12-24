// pd39_core07.h -- part 7 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 6721-7498 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

#include "pd39_region_stage.h"

inline RegionReport regionNegotiate(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &rs,
                             bool trace, const std::atomic<bool> *cancel = nullptr) {
  RegionReport first = regionNegotiateOnce(d, nets, rs, trace, cancel);
  if (!first.fallbackDue) {
    return first;
  }
  if (trace) {
    std::cerr << "region stage: " << first.roundsRun << " batched rounds improved on the entering " << first.before
              << " by less than PD39ROUTE_REGION_BATCH_FALLBACK " << rs.batchFallback << " (best "
              << first.fallbackBest << "); rerunning the stage with sequential rounds from its entry routes\n";
  }
  RegionSettings seq = rs;
  seq.batch = 0;
  RegionReport rep = regionNegotiateOnce(d, nets, seq, trace, cancel);
  rep.fallbackFrom = first.roundsRun;
  rep.fallbackBest = first.fallbackBest;
  rep.fallbackSeconds = first.seconds;
  rep.seconds += first.seconds;
  rep.pops += first.pops;
  rep.threadsMin = first.threadsMin;
  rep.threadsMax = first.threadsMax;
  return rep;
}

/// Part 162: the forced-overflow report -- CLAUDE.md's "return to placement" exit, as information. When the final
/// 2D routes still overflow, the overflowed edges are grouped into hotspots (tiles within 2 of each other), and
/// around each of the largest (PD39ROUTE_FORCED_REPORT_HOTSPOTS, default 8) the cut condition (cut_bound.h, Part
/// 91) is checked for every rectangle up to `maxSide` tiles a side inside the hotspot's box (2 tiles around it,
/// at most 48 x 48 around its worst tile). Reported per hotspot: where, its overflow, the overflow its cuts
/// certify as forced for any router, and its tightest cut (demand of the nets that must cross / boundary
/// capacity) -- 100% or more: forced by pins inside (placement must change); 90-100%: pin-bound, nearly forced;
/// below: through-traffic, not forced by any cut checked (routing could in principle detour). The certified total
/// is a greedy pack of rectangles from all hotspots with disjoint boundaries. With a file path, the crossing nets
/// of each hotspot's tightest cut are written there too. Routes are not changed.
struct ForcedHotspot {
  int x0 = 0, y0 = 0, x1 = -1, y1 = -1; ///< the overflowed tiles' box, (x0, y0) to (x1, y1)
  long long excess = 0, edges = 0; ///< excess: summed over its overflowed tiles; and its overflowed edges
  int wx = 0, wy = 0; ///< its worst tile, (wx, wy)
  long long worst = 0; ///< the worst tile's excess
};

// forcedOverflowReport, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void forcedOverflowReportPart1(T0 &g, T1 &u, T2 &tileExcess, T3 &total, T4 &nEdges) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      const size_t e = g.hIndex(x, y, 0);
      if (u.h[e] > u.capH[e]) {
        const long long ex = u.h[e] - u.capH[e];
        total += ex;
        ++nEdges;
        tileExcess[static_cast<size_t>(y) * g.nx + x] += ex;
        tileExcess[static_cast<size_t>(y) * g.nx + x + 1] += ex;
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      const size_t e = g.vIndex(x, y, 0);
      if (u.v[e] > u.capV[e]) {
        const long long ex = u.v[e] - u.capV[e];
        total += ex;
        ++nEdges;
        tileExcess[static_cast<size_t>(y) * g.nx + x] += ex;
        tileExcess[static_cast<size_t>(y + 1) * g.nx + x] += ex;
      }
    }
  }
}

/// Adds one overflowed tile to a hotspot: its excess, its place in the box, and whether it is the worst so far.
inline void addHotspotTile(ForcedHotspot &h, int x, int y, long long ex) {
  h.excess += ex;
  if (ex > h.worst) {
    h.worst = ex;
    h.wx = x;
    h.wy = y;
  }
  h.x0 = std::min(h.x0, x);
  h.x1 = std::max(h.x1, x);
  h.y0 = std::min(h.y0, y);
  h.y1 = std::max(h.y1, y);
}

/// Labels the unlabelled overflowed tiles within two of (x, y) and queues them.
inline void queueHotspotNeighbours(const RoutingGrid &g, const std::vector<long long> &tileExcess, std::vector<int> &label,
                                   std::vector<size_t> &queue, int x, int y, int id) {
  for (int ny = std::max(0, y - 2); ny <= std::min(g.ny - 1, y + 2); ++ny) {
    for (int nx = std::max(0, x - 2); nx <= std::min(g.nx - 1, x + 2); ++nx) {
      const size_t t = static_cast<size_t>(ny) * g.nx + nx;
      if (tileExcess[t] > 0 && label[t] < 0) {
        label[t] = id;
        queue.push_back(t);
      }
    }
  }
}

/// The hotspot that holds tile t0: every overflowed tile reached from it in steps of at most two tiles.
inline ForcedHotspot growHotspot(const RoutingGrid &g, const std::vector<long long> &tileExcess, std::vector<int> &label, size_t t0,
                                 int id) {
  ForcedHotspot h;
  h.x0 = h.x1 = static_cast<int>(t0 % g.nx);
  h.y0 = h.y1 = static_cast<int>(t0 / g.nx);
  std::vector<size_t> queue(1, t0);
  label[t0] = id;
  for (size_t q = 0; q < queue.size(); ++q) {
    const int x = static_cast<int>(queue[q] % g.nx), y = static_cast<int>(queue[q] / g.nx);
    addHotspotTile(h, x, y, tileExcess[queue[q]]);
    queueHotspotNeighbours(g, tileExcess, label, queue, x, y, id);
  }
  h.excess /= 2; // each overflowed edge was counted at both of its tiles
  return h;
}

/// Every hotspot of the design, most excess first.
inline std::vector<ForcedHotspot> findHotspots(const RoutingGrid &g, const std::vector<long long> &tileExcess) {
  std::vector<int> label(tileExcess.size(), -1);
  std::vector<ForcedHotspot> hs;
  for (size_t t0 = 0; t0 < tileExcess.size(); ++t0) {
    if (tileExcess[t0] != 0 && label[t0] < 0) {
      hs.push_back(growHotspot(g, tileExcess, label, t0, static_cast<int>(hs.size())));
    }
  }
  std::sort(hs.begin(), hs.end(), [](const ForcedHotspot &a, const ForcedHotspot &b) {
    return a.excess != b.excess ? a.excess > b.excess : (a.y0 != b.y0 ? a.y0 < b.y0 : a.x0 < b.x0);
  });
  return hs;
}

// forcedOverflowReport, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void forcedOverflowReportPart3(T0 &maxSide, T1 &maxHotspots, T2 &total, T3 &nEdges, T4 &hs) {
  std::cerr << "forced-overflow report: 2D overflow " << total << " on " << nEdges << " edges in " << hs.size()
            << " hotspots; the " << std::min<size_t>(hs.size(), static_cast<size_t>(maxHotspots))
            << " largest checked (cuts up to " << maxSide << " tiles a side):\n";
}
