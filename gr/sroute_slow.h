// sroute_slow.h -- the slow tier (bounded A* search) and the giant-net exemption
// Part of sroute.cpp (Part 286: split so no file or function exceeds Teamscale's size limits); included once,
// from sroute.cpp, after its includes.

#pragma once

// ---------------------------------------------------------------------------
// Slow tier: mroute's bounded Dijkstra, verbatim (including the margin cap
// and A* fixes that brought it from 105s to 20s per round on adaptec1).
// ---------------------------------------------------------------------------

#include "search_region_shared.h"

/// The search region: a box of tiles over all layers, with each node's search state.
struct SearchRegion : RegionBox {
  std::vector<double> dist; ///< distance (dist) of each node
  std::vector<int> parent; ///< parent of each node
  std::vector<int> stamp; ///< stamp: the search that last touched each node
  int generation = 0; ///< the current search's number (generation)

  /// Resets the region to a new box, for a new search.
  void reset(int x0_, int y0_, int w_, int h_, int nLayers_) {
    const size_t needed = place(x0_, y0_, w_, h_, nLayers_);
    if (dist.size() < needed) {
      dist.resize(needed);
      parent.resize(needed);
      stamp.resize(needed, -1);
    }
    ++generation;
  }


  /// The distance of node i (dist at); infinite if this search has not reached it.
  double distAt(int i) {
    if (stamp[i] != generation) {
      stamp[i] = generation;
      dist[i] = std::numeric_limits<double>::infinity();
      parent[i] = -1;
    }
    return dist[i];
  }
  /// Sets node i's distance (dist) to d and its parent to p.
  void setDist(int i, double d, int p) {
    stamp[i] = generation;
    dist[i] = d;
    parent[i] = p;
  }
};

/// An entry of the search queue: A* priority, distance so far, node index.
struct QueueEntry {
  double priority, dist; ///< priority (distance plus the estimate to the goal), and distance so far (dist)
  int index; ///< the node's index
};
/// Orders the queue: least priority value first (queue cmp).
struct QueueCmp {
  /// Whether a comes after b.
  bool operator()(const QueueEntry &a, const QueueEntry &b) const { return a.priority > b.priority; }
};

/// One bounded A* search from p1 to p2 over the search region (all layers), with the nested-capacity edge costs.
class BoundedSearch {
 public:
  /// A bounded search towards p2 for a net of this width, class and weight.
  BoundedSearch(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp, SearchRegion &region, Point p2,
                int width, bool longRange, double weight)
      : g(g), prices(prices), lp(lp), region(region), p2(p2), width(width), longRange(longRange), weight(weight) {}
  /// Runs the search from p1.
  DijkstraResult run(Point p1, int p1Layer);

 private:
  double heuristic(int x, int y) const { return static_cast<double>(std::abs(x - p2.x) + std::abs(y - p2.y)); }
  void seed(Point p1, int p1Layer);
  void relax(int from, double d, int nx, int ny, int nl, double w);
  void expand(int i, double d, int x, int y, int l);
  DijkstraResult pathTo(int foundIdx) const;

  const RoutingGrid &g;
  const Prices &prices;
  const LayerPlan &lp;
  SearchRegion &region;
  const Point p2;
  const int width;
  const bool longRange;
  const double weight;
  std::priority_queue<QueueEntry, std::vector<QueueEntry>, QueueCmp> pq;
};

// Seeds the search: puts the start node (at p1Layer, or on every layer when it is negative) in the queue at distance 0.
inline void BoundedSearch::seed(Point p1, int p1Layer) {
  if (p1Layer >= 0) {
    int i = region.idx(p1.x, p1.y, p1Layer);
    region.setDist(i, 0.0, -1);
    pq.push({heuristic(p1.x, p1.y), 0.0, i});
  } else {
    for (int l = 0; l < g.nLayers; ++l) {
      int i = region.idx(p1.x, p1.y, l);
      region.setDist(i, 0.0, -1);
      pq.push({heuristic(p1.x, p1.y), 0.0, i});
    }
  }
}

// Relaxes an edge: offers node (nx, ny, nl) distance d + w through node `from`.
inline void BoundedSearch::relax(int from, double d, int nx, int ny, int nl, double w) {
  int ni = region.idx(nx, ny, nl);
  if (d + w < region.distAt(ni)) {
    region.setDist(ni, d + w, from);
    pq.push({d + w + heuristic(nx, ny), d + w, ni});
  }
}

// The neighbours of node i = (x, y, l) at distance d: along the layer's direction, and the layers above and below.
inline void BoundedSearch::expand(int i, double d, int x, int y, int l) {
  int amount = width + g.minSpacing[l];
  if (lp.isH(l)) {
    for (int nx : {x - 1, x + 1}) {
      if (!region.inRegion(nx, y)) {
        continue;
      }
      size_t e = g.hIndex(std::min(x, nx), y, l);
      relax(i, d, nx, y, l, edgeCost(prices.h[e], prices.muH[e], longRange, amount, weight));
    }
  }
  if (lp.isV(l)) {
    for (int ny : {y - 1, y + 1}) {
      if (!region.inRegion(x, ny)) {
        continue;
      }
      size_t e = g.vIndex(x, std::min(y, ny), l);
      relax(i, d, x, ny, l, edgeCost(prices.v[e], prices.muV[e], longRange, amount, weight));
    }
  }
  for (int nl : {l - 1, l + 1}) {
    if (nl < 0 || nl >= g.nLayers) {
      continue;
    }
    relax(i, d, x, y, nl, 1.0); // via base cost only -- no via price yet, matching mroute step 1
  }
}

// The path ending at node foundIdx, walked back through the parents.
inline DijkstraResult BoundedSearch::pathTo(int foundIdx) const {
  DijkstraResult result;
  result.found = true;
  for (int i = foundIdx; i != -1; i = region.parent[i]) {
    int x, y, l;
    region.coordsOf(i, x, y, l);
    result.path.push_back({x, y, l});
  }
  std::reverse(result.path.begin(), result.path.end());
  return result;
}

// Runs the search; found is false when p2 is not reached inside the region.
inline DijkstraResult BoundedSearch::run(Point p1, int p1Layer) {
  seed(p1, p1Layer);
  while (!pq.empty()) {
    QueueEntry top = pq.top();
    pq.pop();
    double d = top.dist;
    int i = top.index;
    if (d > region.distAt(i)) {
      continue;
    }
    int x, y, l;
    region.coordsOf(i, x, y, l);
    if (x == p2.x && y == p2.y) {
      return pathTo(i);
    }
    expand(i, d, x, y, l);
  }
  return DijkstraResult{};
}

inline DijkstraResult boundedDijkstra(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                                SearchRegion &region, Point p1, int p1Layer, Point p2, int width,
                                bool longRange, double weight, int margin) {
  int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
  int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
  int x0 = std::max(0, xa - margin), x1 = std::min(g.nx - 1, xb + margin);
  int y0 = std::max(0, ya - margin), y1 = std::min(g.ny - 1, yb + margin);
  region.reset(x0, y0, x1 - x0 + 1, y1 - y0 + 1, g.nLayers);
  BoundedSearch search(g, prices, lp, region, p2, width, longRange, weight);
  return search.run(p1, p1Layer);
}

inline DijkstraResult routeSegment(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                             SearchRegion &region, Point p1, int p1Layer, Point p2, int width,
                             bool longRange, double weight) {
  static const int maxMargin = [] {
    const char *m = std::getenv("SROUTE_MAX_MARGIN");
    return m ? std::atoi(m) : 6;
  }();
  int span = std::abs(p1.x - p2.x) + std::abs(p1.y - p2.y);
  int margin = std::min(maxMargin, std::max(4, span / 8));
  for (int attempt = 0; attempt < 6; ++attempt) {
    DijkstraResult r =
        boundedDijkstra(g, prices, lp, region, p1, p1Layer, p2, width, longRange, weight, margin);
    if (r.found) {
      return r;
    }
    margin *= 2;
  }
  return DijkstraResult{};
}

inline void commitPath(const RoutingGrid &g, Prices &prices, Usage &usage, double epsilon, int width,
                bool longRange, const std::vector<double> &alphaH,
                const std::vector<double> &alphaV, const std::vector<PathNode> &path,
                std::vector<Seg> &segs, std::vector<ChargeRecord> &charges) {
  layPath(path, segs, [&](bool horizontal, int cross, int lo, int hi, int l) {
    const ChargeRecord c{horizontal, cross, lo, hi, l, width + g.minSpacing[l], longRange};
    chargeWire(g, usage, c);
    charges.push_back(c);
    negotiateWire(g, prices, usage, c, epsilon, defaultThreshold(), alphaH, alphaV);
  });
}

// Routes one net with the slow tier: same shape as mroute's routeNet.
inline void routeNetSlow(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                   SearchRegion &region, double epsilon, const std::vector<double> &alphaH,
                   const std::vector<double> &alphaV, RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    int p1Layer = nodeLayer[e.first];
    DijkstraResult r = routeSegment(g, prices, lp, region, p1, p1Layer, p2, rn.net->minWidth,
                                     rn.longRange, rn.priorityWeight);
    if (!r.found) {
      fail("sroute: no path found between tree points even after margin expansion -- "
           "this should not happen on a fully connected grid");
    }

    commitPath(g, prices, usage, epsilon, rn.net->minWidth, rn.longRange, alphaH, alphaV, r.path,
               rn.segs, rn.charges);
    reconcile(nodeLayer, e.first, r.path.front().l, p1, rn.segs);
    reconcile(nodeLayer, e.second, r.path.back().l, p2, rn.segs);
  }

  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

#include "giant_net_shared.h"

