// sroute_slow.h -- the slow tier (bounded A* search) and the giant-net exemption
// Part of sroute.cpp (Part 286: split so no file or function exceeds Teamscale's size limits); included once,
// from sroute.cpp, after its includes.

#pragma once

// ---------------------------------------------------------------------------
// Slow tier: mroute's bounded Dijkstra, verbatim (including the margin cap
// and A* fixes that brought it from 105s to 20s per round on adaptec1).
// ---------------------------------------------------------------------------

struct SearchRegion {
  int x0 = 0, y0 = 0, w = 0, h = 0, nLayers = 0;
  std::vector<double> dist;
  std::vector<int> parent;
  std::vector<int> stamp;
  int generation = 0;

  void reset(int x0_, int y0_, int w_, int h_, int nLayers_) {
    x0 = x0_;
    y0 = y0_;
    w = w_;
    h = h_;
    nLayers = nLayers_;
    size_t needed = static_cast<size_t>(w) * h * nLayers;
    if (dist.size() < needed) {
      dist.resize(needed);
      parent.resize(needed);
      stamp.resize(needed, -1);
    }
    ++generation;
  }

  bool inRegion(int x, int y) const { return x >= x0 && x < x0 + w && y >= y0 && y < y0 + h; }
  int idx(int x, int y, int l) const { return (l * h + (y - y0)) * w + (x - x0); }
  void coordsOf(int i, int &x, int &y, int &l) const {
    l = i / (w * h);
    int rem = i % (w * h);
    y = y0 + rem / w;
    x = x0 + rem % w;
  }

  double distAt(int i) {
    if (stamp[i] != generation) {
      stamp[i] = generation;
      dist[i] = std::numeric_limits<double>::infinity();
      parent[i] = -1;
    }
    return dist[i];
  }
  void setDist(int i, double d, int p) {
    stamp[i] = generation;
    dist[i] = d;
    parent[i] = p;
  }
};

struct PathNode {
  int x, y, l;
};
struct DijkstraResult {
  bool found = false;
  std::vector<PathNode> path;
};

// An entry of the search queue: A* priority, distance so far, node index.
struct QueueEntry {
  double priority, dist;
  int index;
};
struct QueueCmp {
  bool operator()(const QueueEntry &a, const QueueEntry &b) const { return a.priority > b.priority; }
};

// One bounded A* search from p1 to p2 over the search region (all layers), with the nested-capacity edge costs.
class BoundedSearch {
 public:
  BoundedSearch(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp, SearchRegion &region, Point p2,
                int width, bool longRange, double weight)
      : g(g), prices(prices), lp(lp), region(region), p2(p2), width(width), longRange(longRange), weight(weight) {}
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

// Puts the start node (at p1Layer, or on every layer when it is negative) in the queue at distance 0.
void BoundedSearch::seed(Point p1, int p1Layer) {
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

// Offers node (nx, ny, nl) distance d + w through node `from`.
void BoundedSearch::relax(int from, double d, int nx, int ny, int nl, double w) {
  int ni = region.idx(nx, ny, nl);
  if (d + w < region.distAt(ni)) {
    region.setDist(ni, d + w, from);
    pq.push({d + w + heuristic(nx, ny), d + w, ni});
  }
}

// The neighbours of node i = (x, y, l) at distance d: along the layer's direction, and the layers above and below.
void BoundedSearch::expand(int i, double d, int x, int y, int l) {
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
DijkstraResult BoundedSearch::pathTo(int foundIdx) const {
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
DijkstraResult BoundedSearch::run(Point p1, int p1Layer) {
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

DijkstraResult boundedDijkstra(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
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

DijkstraResult routeSegment(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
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

void commitPath(const RoutingGrid &g, Prices &prices, Usage &usage, double epsilon, int width,
                bool longRange, const std::vector<double> &alphaH,
                const std::vector<double> &alphaV, const std::vector<PathNode> &path,
                std::vector<Seg> &segs, std::vector<ChargeRecord> &charges) {
  size_t i = 0;
  while (i + 1 < path.size()) {
    const PathNode &a = path[i];
    const PathNode &b = path[i + 1];
    if (a.l != b.l) {
      segs.push_back({a.x, a.y, a.l, b.x, b.y, b.l});
      ++i;
      continue;
    }
    bool horizontal = a.y == b.y;
    int l = a.l;
    size_t j = i + 1;
    while (j + 1 < path.size() && path[j + 1].l == l &&
           (horizontal ? (path[j + 1].y == a.y) : (path[j + 1].x == a.x))) {
      ++j;
    }
    int aCoord = horizontal ? a.x : a.y;
    int bCoord = horizontal ? path[j].x : path[j].y;
    int lo = std::min(aCoord, bCoord), hi = std::max(aCoord, bCoord);
    int amount = width + g.minSpacing[l];
    ChargeRecord c{horizontal, horizontal ? a.y : a.x, lo, hi, l, amount, longRange};
    if (horizontal) {
      for (int x = lo; x < hi; ++x) {
        usage.h[g.hIndex(x, c.cross, l)] += amount;
        if (longRange) {
          usage.longRangeH[g.hIndex(x, c.cross, l)] += amount;
        }
      }
    } else {
      for (int y = lo; y < hi; ++y) {
        usage.v[g.vIndex(c.cross, y, l)] += amount;
        if (longRange) {
          usage.longRangeV[g.vIndex(c.cross, y, l)] += amount;
        }
      }
    }
    charges.push_back(c);
    negotiateWire(g, prices, usage, c, epsilon, defaultThreshold(), alphaH, alphaV);
    segs.push_back({horizontal ? lo : a.x, horizontal ? a.y : lo, l, horizontal ? hi : a.x,
                     horizontal ? a.y : hi, l});
    i = j;
  }
}

// Routes one net with the slow tier: same shape as mroute's routeNet.
void routeNetSlow(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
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

// Giant nets: same fixed-shape, usage-charging exemption as mroute's, using
// whichever tier's charging convention (the two are identical) since giant
// nets never search either way.
void routeGiantNet(const RoutingGrid &g, Usage &usage, const LayerPlan &lp, RoutedNet &rn) {
  std::vector<int> nodeLayer(rn.pts.size(), -1);
  auto chargeH = [&](int y, int a, int b, int l) {
    if (a == b) {
      return;
    }
    int amount = rn.net->minWidth + g.minSpacing[l];
    for (int x = a; x < b; ++x) {
      usage.h[g.hIndex(x, y, l)] += amount;
    }
    rn.charges.push_back({true, y, a, b, l, amount});
  };
  auto chargeV = [&](int x, int a, int b, int l) {
    if (a == b) {
      return;
    }
    int amount = rn.net->minWidth + g.minSpacing[l];
    for (int y = a; y < b; ++y) {
      usage.v[g.vIndex(x, y, l)] += amount;
    }
    rn.charges.push_back({false, x, a, b, l, amount});
  };
  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    int hl = lp.hLayers.front(), vl = lp.vLayers.front();
    int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
    int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
    int layerAtP1 = hl, layerAtP2 = vl;
    if (xa != xb) {
      chargeH(p1.y, xa, xb, hl);
      rn.segs.push_back({xa, p1.y, hl, xb, p1.y, hl});
    } else {
      layerAtP1 = layerAtP2 = (ya != yb) ? vl : hl;
    }
    if (ya != yb) {
      if (xa != xb) {
        rn.segs.push_back({p2.x, p1.y, hl, p2.x, p1.y, vl});
      }
      chargeV(p2.x, ya, yb, vl);
      rn.segs.push_back({p2.x, ya, vl, p2.x, yb, vl});
    }
    reconcile(nodeLayer, e.first, layerAtP1, p1, rn.segs);
    reconcile(nodeLayer, e.second, layerAtP2, p2, rn.segs);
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

