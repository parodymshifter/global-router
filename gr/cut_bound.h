// cut_bound.h -- the cut-condition lower bound on overflow (HISTORY_COST_SWEEP.md Part 91), shared by the
// cutbound analysis tool and pd39route's forced-overflow report (Part 162). See cutbound.cpp's header for the
// argument: a rectangle's boundary must carry every net with a pin inside and a pin outside, so
// max(0, demand - boundary capacity) of overflow on that boundary is forced for any router; bounds of
// rectangles whose boundaries share no edge add up.
#pragma once

#include <algorithm>
#include <climits>
#include <cstdio>
#include <vector>

#include "gr_io.h"

namespace cut {

/// A rectangle (rect) of tiles and the overflow its boundary forces.
struct Rect {
  int x0, y0, x1, y1; ///< its corner tiles, (x0, y0) and (x1, y1)
  long long demand = 0, capacity = 0, bound = 0, nets = 0; ///< demand that must cross its boundary, the boundary's capacity, the bound (forced overflow), and the nets crossing
};

/// The result of the scan.
struct Result {
  std::vector<Rect> best;      ///< the best rectangles: positive bounds, largest first
  long long packed = 0;        ///< packed bound: greedy sum over rectangles with disjoint boundaries
  std::vector<Rect> packedSet; ///< the packed set: the rectangles counted in the packed bound
  long long rects = 0; ///< rectangles looked at (rects)
  std::vector<Rect> tightest; ///< the tightest cuts: highest demand / capacity, whatever the bound (how close a cut comes)
};

inline long long hCap2(const gr_io::RoutingGrid &g, int x, int y) {
  long long c = 0;
  for (int l = 0; l < g.nLayers; ++l) {
    c += g.hcap[g.hIndex(x, y, l)];
  }
  return c;
}
inline long long vCap2(const gr_io::RoutingGrid &g, int x, int y) {
  long long c = 0;
  for (int l = 0; l < g.nLayers; ++l) {
    c += g.vcap[g.vIndex(x, y, l)];
  }
  return c;
}

// Boundary edges of a rectangle as (horizontal?, x, y) of the edge's
// lower/left tile; edges on the grid border do not exist and are skipped.
template <class F> void forBoundary(const gr_io::RoutingGrid &g, const Rect &r, F f) {
  for (int y = r.y0; y <= r.y1; ++y) {
    if (r.x0 > 0) {
      f(true, r.x0 - 1, y);
    }
    if (r.x1 + 1 < g.nx) {
      f(true, r.x1, y);
    }
  }
  for (int x = r.x0; x <= r.x1; ++x) {
    if (r.y0 > 0) {
      f(false, x, r.y0 - 1);
    }
    if (r.y1 + 1 < g.ny) {
      f(false, x, r.y1);
    }
  }
}

/// Nets with a pin tile in the region: their pin bounding box, demand, and the list of distinct pin tiles per region tile.
struct NetInfo {
  int bx0, by0, bx1, by1; ///< the net's pin box: (bx0, by0) to (bx1, by1)
  long long dk; ///< the net's demand (dk)
};

/// The nets of a region.
struct RegionNets {
  std::vector<NetInfo> info; ///< info per net
  std::vector<std::vector<int>> tileNets; ///< [(y - ry0) * W + (x - rx0)] -> the tile's nets, as ids into info
  int W, H; ///< the region's width W and height H, in tiles
};

/// A net's pin box and its demand: its width plus the smallest spacing.
inline NetInfo pinBox(const gr_io::Net &n, int minSp) {
  NetInfo b{INT_MAX, INT_MAX, INT_MIN, INT_MIN, static_cast<long long>(n.minWidth) + minSp};
  for (const gr_io::Pin &p : n.pins) {
    b.bx0 = std::min(b.bx0, p.x);
    b.by0 = std::min(b.by0, p.y);
    b.bx1 = std::max(b.bx1, p.x);
    b.by1 = std::max(b.by1, p.y);
  }
  return b;
}

inline RegionNets collectRegionNets(const gr_io::Design &d, int rx0, int ry0, int rx1, int ry1, int minSp) {
  RegionNets rn;
  rn.W = rx1 - rx0 + 1;
  rn.H = ry1 - ry0 + 1;
  rn.tileNets.resize(static_cast<size_t>(rn.W) * rn.H);
  for (const gr_io::Net &n : d.nets) {
    if (n.pins.size() > 1000 || n.pins.size() < 2) {
      continue;
    }
    const NetInfo box = pinBox(n, minSp);
    if (box.bx0 == box.bx1 && box.by0 == box.by1) {
      continue; // all pins in one tile
    }
    int id = -1;
    for (const gr_io::Pin &p : n.pins) {
      if (p.x < rx0 || p.x > rx1 || p.y < ry0 || p.y > ry1) {
        continue;
      }
      if (id < 0) {
        id = static_cast<int>(rn.info.size());
        rn.info.push_back(box);
      }
      std::vector<int> &v = rn.tileNets[static_cast<size_t>(p.y - ry0) * rn.W + (p.x - rx0)];
      if (v.empty() || v.back() != id) {
        v.push_back(id);
      }
    }
  }
  return rn;
}

/// Counts a net with a pin in rectangle r as crossing its boundary, unless all its pins are inside.
inline void countCrossing(const NetInfo &ni, Rect &r) {
  bool inside = ni.bx0 >= r.x0 && ni.bx1 <= r.x1 && ni.by0 >= r.y0 && ni.by1 <= r.y1;
  if (!inside) {
    r.demand += ni.dk;
    ++r.nets;
  }
}

/// Counts the nets of one tile that rectangle r has not counted yet; stamp marks those counted, with stampId.
inline void countTileNets(const RegionNets &rn, const std::vector<int> &ids, std::vector<int> &stamp, int stampId,
                          Rect &r) {
  for (int id : ids) {
    if (stamp[id] != stampId) {
      stamp[id] = stampId;
      countCrossing(rn.info[id], r);
    }
  }
}

// Measures rectangle r: fills its crossing-net count, demand, boundary capacity and bound. stamp / stampId mark nets already counted.
inline void measureRect(const gr_io::RoutingGrid &g, const RegionNets &rn, int rx0, int ry0, std::vector<int> &stamp,
                        int stampId, Rect &r) {
  for (int y = r.y0; y <= r.y1; ++y) {
    for (int x = r.x0; x <= r.x1; ++x) {
      countTileNets(rn, rn.tileNets[static_cast<size_t>(y - ry0) * rn.W + (x - rx0)], stamp, stampId, r);
    }
  }
  forBoundary(g, r, [&](bool hz, int x, int y) { r.capacity += hz ? hCap2(g, x, y) : vCap2(g, x, y); });
  r.bound = std::max(0LL, r.demand - r.capacity);
}

// Greedy packing of the rectangles (already sorted, best first) with disjoint boundary edges.
inline void packDisjoint(const gr_io::RoutingGrid &g, const std::vector<Rect> &all, Result &res) {
  std::vector<char> usedH(static_cast<size_t>(g.nx) * g.ny, 0), usedV(static_cast<size_t>(g.nx) * g.ny, 0);
  for (const Rect &r : all) {
    bool clash = false;
    forBoundary(g, r, [&](bool hz, int x, int y) {
      if ((hz ? usedH : usedV)[static_cast<size_t>(y) * g.nx + x]) {
        clash = true;
      }
    });
    if (clash) {
      continue;
    }
    forBoundary(g, r, [&](bool hz, int x, int y) { (hz ? usedH : usedV)[static_cast<size_t>(y) * g.nx + x] = 1; });
    res.packed += r.bound;
    res.packedSet.push_back(r);
  }
}

// Keeps r among the rectangles with the highest demand to capacity (trimmed to the best 5 whenever 64 pile up).
inline void keepTightest(Result &res, const Rect &r) {
  if (r.capacity <= 0) {
    return;
  }
  res.tightest.push_back(r);
  if (res.tightest.size() > 64) {
    std::sort(res.tightest.begin(), res.tightest.end(),
              [](const Rect &a, const Rect &b) { return a.demand * b.capacity > b.demand * a.capacity; });
    res.tightest.resize(5);
  }
}

/// Calls visit(r) for every rectangle in the region with sides of at most maxSide tiles, the smallest first.
template <class Visit> void forEachRect(int rx0, int ry0, int rx1, int ry1, int maxSide, Visit visit) {
  for (int k = 0; k < maxSide * maxSide; ++k) {
    const int h = k / maxSide + 1, w = k % maxSide + 1;
    for (int y0 = ry0; y0 + h - 1 <= ry1; ++y0) {
      for (int x0 = rx0; x0 + w - 1 <= rx1; ++x0) {
        visit(Rect{x0, y0, x0 + w - 1, y0 + h - 1});
      }
    }
  }
}

/// Sorts rectangles by bound, largest first; of equal ones the smaller area first.
inline void sortByBound(std::vector<Rect> &all) {
  std::sort(all.begin(), all.end(), [](const Rect &a, const Rect &b) {
    if (a.bound != b.bound) {
      return a.bound > b.bound;
    }
    return (a.x1 - a.x0 + 1) * (a.y1 - a.y0 + 1) < (b.x1 - b.x0 + 1) * (b.y1 - b.y0 + 1);
  });
}

inline Result analyze(const gr_io::Design &d, int rx0, int ry0, int rx1, int ry1, int maxSide) {
  const gr_io::RoutingGrid &g = d.grid;
  int minSp = INT_MAX;
  for (int s : g.minSpacing) {
    minSp = std::min(minSp, s);
  }
  const RegionNets rn = collectRegionNets(d, rx0, ry0, rx1, ry1, minSp);
  Result res;
  std::vector<int> stamp(rn.info.size(), -1);
  int stampId = 0;
  std::vector<Rect> all;
  forEachRect(rx0, ry0, rx1, ry1, maxSide, [&](Rect r) {
    ++res.rects;
    measureRect(g, rn, rx0, ry0, stamp, ++stampId, r);
    if (r.bound > 0) {
      all.push_back(r);
    }
    keepTightest(res, r);
  });
  sortByBound(all);
  packDisjoint(g, all, res);
  std::sort(res.tightest.begin(), res.tightest.end(),
            [](const Rect &a, const Rect &b) { return a.demand * b.capacity > b.demand * a.capacity; });
  if (res.tightest.size() > 5) {
    res.tightest.resize(5);
  }
  if (all.size() > 20) {
    all.resize(20);
  }
  res.best = all;
  return res;
}

inline void print(const Result &r, int maxSide) {
  std::printf("rectangles checked: %lld (sides 1-%d); with a positive bound: %zu shown below (largest first)\n",
              r.rects, maxSide, r.best.size());
  for (const Rect &x : r.best) {
    std::printf("  x %d-%d y %d-%d: %lld crossing nets, demand %lld, boundary capacity %lld -> forced >= %lld\n",
                x.x0, x.x1, x.y0, x.y1, x.nets, x.demand, x.capacity, x.bound);
  }
  std::printf("certified lower bound (greedy, disjoint boundaries): %lld over %zu rectangles\n", r.packed,
              r.packedSet.size());
  for (const Rect &x : r.packedSet) {
    std::printf("  packed: x %d-%d y %d-%d: forced >= %lld\n", x.x0, x.x1, x.y0, x.y1, x.bound);
  }
  std::printf("tightest cuts (demand / boundary capacity):\n");
  for (const Rect &x : r.tightest) {
    std::printf("  x %d-%d y %d-%d: %lld crossing nets, demand %lld / capacity %lld = %.1f%%\n", x.x0, x.x1, x.y0,
                x.y1, x.nets, x.demand, x.capacity, 100.0 * x.demand / std::max(1LL, x.capacity));
  }
}

} // namespace cut
