// pd39_search_pair.h -- what every 2D search reads, the relaxing of a tile's neighbours, the search between two tiles and the
// laying of a found path; split out of pd39_core03.h in Part 298 (2026-12-23), where the long parameter lists became structures.
// Included once, by pd39_core03.h, at the place the code used to stand; not a standalone header.

#pragma once

/// What a search reads, and the scratch region it works in (its input).
struct SearchIn {
  const RoutingGrid &g;     ///< the grid
  const Prices &prices;     ///< the edge prices
  const LayerPlan &lp;      ///< the layer plan (lp)
  SearchRegion &region;     ///< the search's scratch region
};

/// A search's box of tiles, corners included.
struct SearchBox {
  int x0, y0, x1, y1; ///< the corners (x0, y0) and (x1, y1)

  /// The box grown by `margin` tiles on every side, within the grid.
  SearchBox grown(const RoutingGrid &g, int margin) const {
    return {std::max(0, x0 - margin), std::max(0, y0 - margin), std::min(g.nx - 1, x1 + margin), std::min(g.ny - 1, y1 + margin)};
  }
  /// Takes tile (x, y) in.
  void take(int x, int y) { *this = {std::min(x0, x), std::min(y0, y), std::max(x1, x), std::max(y1, y)}; }
  /// The width in tiles.
  int w() const { return x1 - x0 + 1; }
  /// The height in tiles.
  int h() const { return y1 - y0 + 1; }
  /// The Manhattan distance from tile (x, y) to the box.
  GR_INLINE int distance(int x, int y) const { return std::max({0, x0 - x, x - x1}) + std::max({0, y0 - y, y - y1}); }
};

/// The relaxing of a popped node's neighbours, in a search collapsed to one synthetic layer.
template <class H> struct NeighbourRelaxer {
  const SearchIn &in;       ///< what the search reads (its input)
  SearchHeap &pq;           ///< the queue (pq)
  const H &heuristic;       ///< the heuristic: a lower bound on the cost left

  /// Relaxes the in-region neighbours of node i = (x, y, l), at distance d: the two horizontal ones on a horizontal layer, the two
  /// vertical ones on a vertical layer.
  GR_INLINE void relax(int i, const PathNode &at, double d, int amount) const {
    const auto [x, y, l] = at;
    if (in.lp.isH(l)) {
      for (int nx : {x - 1, x + 1}) {
        if (in.region.inRegion(nx, y)) {
          offer(i, {nx, y, l}, d + wireCostH(in.prices, in.g.hIndex(std::min(x, nx), y, l), amount));
        }
      }
    }
    if (in.lp.isV(l)) {
      for (int ny : {y - 1, y + 1}) {
        if (in.region.inRegion(x, ny)) {
          offer(i, {x, ny, l}, d + wireCostV(in.prices, in.g.vIndex(x, std::min(y, ny), l), amount));
        }
      }
    }
  }

  /// Offers node `to` the distance nd by way of node i.
  GR_INLINE void offer(int i, const PathNode &to, double nd) const {
    const int ni = in.region.idx(to.x, to.y, to.l);
    if (nd < in.region.distAt(ni)) {
      in.region.setDist(ni, nd, i);
      pq.push(nd + heuristic(to.x, to.y), ni);
    }
  }

  /// Opens a source: tile (x, y) at distance 0.
  void open(int x, int y) const {
    const int i = in.region.idx(x, y, 0);
    in.region.distAt(i); // Part 154: a node's queue slot is valid once touched
    in.region.setDist(i, 0.0, -1);
    pq.push(heuristic(x, y), i, /*source=*/true);
  }
};

/// The path that ends at node `found`, source first.
inline std::vector<PathNode> tracePath(const SearchRegion &region, int found) {
  std::vector<PathNode> path;
  for (int i = found; i != -1; i = region.parent[i]) {
    int x, y, l;
    region.coordsOf(i, x, y, l);
    path.push_back({x, y, l});
  }
  std::reverse(path.begin(), path.end());
  return path;
}

/// Dijkstra's search, bounded by a box: the cheapest path between two tiles within `margin` tiles of their box. One synthetic layer (see LayerPlan's own comment): every
/// node lives at l = 0, and there is no via to consider -- layer assignment places the vias.
inline DijkstraResult boundedDijkstra(const SearchIn &in, Point p1, Point p2, int width, int margin) {
  SearchRegion &region = in.region;
  SearchBox box{p1.x, p1.y, p1.x, p1.y};
  box.take(p2.x, p2.y);
  box = box.grown(in.g, margin);
  region.reset(box.x0, box.y0, box.w(), box.h(), 1);
  const double hScale = heuristicScale(in.prices);
  auto heuristic = [&](int x, int y) { return hScale * static_cast<double>(std::abs(x - p2.x) + std::abs(y - p2.y)); };
  // pd39route: a total order, so ties leave the queue the same way on every standard library; Part 154: the same order in a faster
  // heap (SearchHeap).
  SearchHeap &pq = region.heap;
  pq.start(region.heapPos.data());
  const NeighbourRelaxer<decltype(heuristic)> relaxer{in, pq, heuristic};
  relaxer.open(p1.x, p1.y);
  DijkstraResult result;
  while (!pq.empty()) {
    const int i = pq.top().index;
    pq.pop();
    const double d = region.distAt(i); // Part 158: an entry's distance is its node's (decrease-key)
    int x, y, l;
    region.coordsOf(i, x, y, l);
    if (x == p2.x && y == p2.y) {
      result.found = true;
      result.path = tracePath(region, i);
      break;
    }
    relaxer.relax(i, {x, y, l}, d, width + in.g.minSpacing[l]);
  }
  return result;
}

/// VROUTE_MAX_MARGIN: the margin a search starts from (or is capped at) when its net has none of its own; at most (max) this.
inline int searchMaxMargin() {
  static const int maxMargin = [] {
    const char *m = settings::get("VROUTE_MAX_MARGIN");
    return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
  }();
  return maxMargin;
}

/// Routes one segment between two tiles, in a box that doubles its margin until a path is found. marginOverride >= 1 (the net's own
/// boxMargin) replaces VROUTE_MAX_MARGIN as the cap.
inline DijkstraResult routeSegment(const SearchIn &in, Point p1, Point p2, int width, int marginOverride = -1) {
  const int cap = marginOverride >= 1 ? marginOverride : searchMaxMargin();
  const int span = std::abs(p1.x - p2.x) + std::abs(p1.y - p2.y);
  int margin = std::min(cap, std::max(4, span / 8));
  for (int attempt = 0; attempt < 6; ++attempt) {
    DijkstraResult r = boundedDijkstra(in, p1, p2, width, margin);
    if (r.found) {
      return r;
    }
    margin *= 2;
  }
  return DijkstraResult{};
}

/// What a committed path changes, and how strongly its prices rise.
struct PathCharging {
  const RoutingGrid &g;     ///< the grid
  Prices &prices;           ///< the prices
  Usage &usage;             ///< the usage
  double epsilon;           ///< the price step (epsilon)
};

/// Commits a path of a net `width` wide: lays its segments, charges its usage and raises its prices.
inline void commitPath(const PathCharging &to, int width, const std::vector<PathNode> &path, std::vector<Seg> &segs,
                       std::vector<ChargeRecord> &charges) {
  layPath(path, segs, [&](bool horizontal, int cross, int lo, int hi, int l) {
    const ChargeRecord c{horizontal, cross, lo, hi, l, width + to.g.minSpacing[l]};
    addCharge2D(to.g, to.usage, c);
    charges.push_back(c);
    if (gPriceJournal) { // Part 321
      journalPrices(to.g, to.prices, c);
    }
    negotiateWire(to.g, to.prices, to.usage, c, to.epsilon, defaultThreshold());
  });
}
