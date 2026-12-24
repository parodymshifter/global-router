// pd39_multi_search.h -- the multi-source multi-sink search (MSMV); split out of pd39_core04.h in Part 298 (2026-12-23), where it became
// a structure. Included once, by pd39_core04.h, at the place the code used to stand; not a standalone header.

#pragma once

/// The one-ended search's heuristic: a lower bound on the cost from a tile to its nearest sink.
struct SinkHeuristic {
  const std::vector<Point> &sinks;      ///< the sinks
  const bool boxHeuristic;              ///< whether the bound is to the sinks' box, not to each sink (the box heuristic)
  const double hScale;                  ///< the least cost of a step (the heuristic's scale)
  const SearchBox box;                  ///< the search's box
  const SearchBox near;                 ///< the sinks' box (what is near)
  const WallBound *const wall;          ///< the wall bound, or null

  /// The columns' cost between a and b (any order), within the box (a sum).
  double colSum(int a, int b) const {
    a = std::clamp(a, box.x0, box.x1) - wall->x0;
    b = std::clamp(b, box.x0, box.x1) - wall->x0;
    return a < b ? wall->P[b] - wall->P[a] : wall->P[a] - wall->P[b];
  }
  /// The rows' cost between a and b, likewise (a sum).
  double rowSum(int a, int b) const {
    a = std::clamp(a, box.y0, box.y1) - wall->y0;
    b = std::clamp(b, box.y0, box.y1) - wall->y0;
    return a < b ? wall->Q[b] - wall->Q[a] : wall->Q[a] - wall->Q[b];
  }

  /// The bound at tile (x, y).
  GR_INLINE double operator()(int x, int y) const {
    if (wall) {
      return atWall(x, y);
    }
    if (boxHeuristic) {
      return hScale * static_cast<double>(near.distance(x, y));
    }
    int best = std::numeric_limits<int>::max();
    for (const Point &s : sinks) {
      best = std::min(best, std::abs(x - s.x) + std::abs(y - s.y));
    }
    return hScale * static_cast<double>(best);
  }

  /// The bound at tile (x, y) with the wall bound's sums.
  double atWall(int x, int y) const {
    if (boxHeuristic) {
      return (x < near.x0 ? colSum(x, near.x0) : x > near.x1 ? colSum(near.x1, x) : 0.0) +
             (y < near.y0 ? rowSum(y, near.y0) : y > near.y1 ? rowSum(near.y1, y) : 0.0);
    }
    double best = std::numeric_limits<double>::infinity();
    for (const Point &s : sinks) {
      best = std::min(best, colSum(x, s.x) + rowSum(y, s.y));
    }
    return best;
  }
};

/// One search from all the sources to the cheapest sink, in a box.
struct MultiSearch {
  const SearchIn &in;                   ///< what the search reads (its input)
  const SearchEnds &ends;               ///< the sources and sinks (ends)
  const SearchBox box;                  ///< the box
  const int width;                      ///< the net's wire width
  const SinkHeuristic heuristic;        ///< the heuristic
  MSMVResult result = {};               ///< the result
  double foundCost = std::numeric_limits<double>::infinity(); ///< the cost found
  const long long popsAtStart = gSearchPops; ///< Part 138 (trace): the pops at the start

  /// Runs the search.
  void run() {
    if (gSearchBidir) { // Part 197
      BidirSearch{in, ends, box, width + in.g.minSpacing[0], result, foundCost}.run();
    } else {
      runOneEnded();
    }
    if (result.found) {
      dumpInstance();
      traceSearch();
    }
  }

  /// The one-ended search. Part 138 (nv12route's proof, Part 54, for this cost model): every edge costs at least hScale (the
  /// present-demand cost is wl + hist * cong^5 + lambda * amount with wl = hScale; lambda pricing >= 1; refinement >= kRefineEps), and
  /// h is hScale x a Manhattan distance to the sinks (or to their box), so h is consistent: nodes pop in nondecreasing f, each popped
  /// node's g exact within the box. A route that leaves the box does so first at some growable edge node b, after a prefix inside the
  /// box, so it costs at least g(b) + hScale x dist(b, nearest sink) >= f(b). If b popped before the sink, minEdgeF <= f(b); if it
  /// never popped, f(b) >= C, the found cost. So unless minEdgeF < C, no route outside is cheaper.
  void runOneEnded() {
    double minEdgeF = std::numeric_limits<double>::infinity();
    const int foundIdx = popUntilSink(minEdgeF);
    if (foundIdx < 0) {
      return;
    }
    result.found = true;
    foundCost = in.region.distAt(foundIdx);
    result.boxLimited = minEdgeF < foundCost - 1e-9 * std::max(1.0, foundCost);
    gBoxLimited = gBoxLimited || result.boxLimited;
    result.path = tracePath(in.region, foundIdx);
  }

  /// Opens every source inside the box.
  void openSources(const NeighbourRelaxer<SinkHeuristic> &relaxer) const {
    for (const PathNode &s : ends.sources) {
      if (in.region.inRegion(s.x, s.y)) {
        relaxer.open(s.x, s.y);
      }
    }
  }

  /// Pops nodes until one is a sink; returns it, or -1. minEdgeF gets the smallest f = g + h of any popped node on a box edge that
  /// could grow (an edge on the grid's border cannot).
  int popUntilSink(double &minEdgeF) {
    SearchRegion &region = in.region;
    SearchHeap &pq = region.heap;
    pq.start(region.heapPos.data());
    const NeighbourRelaxer<SinkHeuristic> relaxer{in, pq, heuristic};
    openSources(relaxer);
    const bool growX0 = box.x0 > 0, growX1 = box.x1 < in.g.nx - 1, growY0 = box.y0 > 0, growY1 = box.y1 < in.g.ny - 1;
    const int amount = width + in.g.minSpacing[0];
    while (!pq.empty()) {
      const SearchHeap::Item top = pq.top();
      pq.pop();
      const double d = region.distAt(top.index); // Part 158: an entry's distance is its node's (decrease-key)
      ++gSearchPops;
      int x, y;
      region.coordsOf2D(top.index, x, y);
      if (gReadTiles) {
        gReadTiles->push_back(y * gReadNx + x); // Part 236
      }
      if (const int sk = region.sinkAt(top.index); sk >= 0) {
        result.sinkIndex = sk;
        return top.index;
      }
      if ((x == box.x0 && growX0) || (x == box.x1 && growX1) || (y == box.y0 && growY0) || (y == box.y1 && growY1)) {
        minEdgeF = std::min(minEdgeF, top.priority);
      }
      relaxer.relax(top.index, {x, y, 0}, d, amount);
    }
    return -1;
  }

  /// Dumps the search's instance, when it is one to dump: Part 153 (trace only).
  void dumpInstance() const {
    if (!(gSearchDumpHere || gSearchDump.all) || gSearchDump.every <= 0 || gSearchPops - popsAtStart < gSearchDump.minPops ||
        gSearchDump.seen.fetch_add(1) % gSearchDump.every != 0) {
      return;
    }
    const long long n = gSearchDump.written.fetch_add(1);
    FILE *f = std::fopen((gSearchDump.prefix + "." + std::to_string(n) + ".bin").c_str(), "wb");
    if (!f) {
      return;
    }
    std::vector<int32_t> head = {box.x0, box.y0, box.w(), box.h(), static_cast<int32_t>(ends.sources.size()),
                                 static_cast<int32_t>(ends.sinks.size())};
    for (const PathNode &p : ends.sources) {
      head.insert(head.end(), {p.x, p.y});
    }
    for (const Point &p : ends.sinks) {
      head.insert(head.end(), {p.x, p.y});
    }
    std::fwrite(head.data(), sizeof(int32_t), head.size(), f);
    const std::vector<double> costs = boxCosts();
    std::fwrite(costs.data(), sizeof(double), costs.size(), f);
    const double tail[4] = {foundCost, static_cast<double>(gSearchPops - popsAtStart), heuristic.hScale,
                            gSearchDumpHere || gRegionTaskHere ? 1.0 : gSlowTaskRoundHere >= 0 ? 2.0 : 0.0};
    std::fwrite(tail, sizeof tail, 1, f);
    std::fclose(f);
  }

  /// The costs of the box's edges, horizontal then vertical; -1 where the layer has no such direction.
  std::vector<double> boxCosts() const {
    const int amount = width + in.g.minSpacing[0];
    std::vector<double> costs;
    for (int y = box.y0; y <= box.y1; ++y) {
      for (int x = box.x0; x < box.x1; ++x) {
        costs.push_back(in.lp.isH(0) ? wireCostH(in.prices, in.g.hIndex(x, y, 0), amount) : -1.0);
      }
    }
    for (int y = box.y0; y < box.y1; ++y) {
      for (int x = box.x0; x <= box.x1; ++x) {
        costs.push_back(in.lp.isV(0) ? wireCostV(in.prices, in.g.vIndex(x, y, 0), amount) : -1.0);
      }
    }
    return costs;
  }

  /// Adds the search to the trace: Part 138 (trace only).
  void traceSearch() const {
    if (!gSearchTraceOn) {
      return;
    }
    const PathNode &a = result.path.front(), &b = result.path.back();
    const double expect = heuristic.hScale * static_cast<double>(std::abs(a.x - b.x) + std::abs(a.y - b.y));
    const double cells = static_cast<double>(box.w()) * static_cast<double>(box.h());
    const long long p = gSearchPops - popsAtStart;
    gSearchTrace.add(expect > 0 ? foundCost / expect : 0.0, !(expect > 0), static_cast<double>(p) / cells, p);
  }
};

/// Readies the region for a search of the box: empty, with every sink marked. Part 154: a dense per-tile mark instead of a hash map or
/// a scan per popped node, which would be quadratic in a large net's pins (a later duplicate wins).
inline void readyRegion(SearchRegion &region, const SearchBox &box, const std::vector<Point> &sinks) {
  region.reset(box.x0, box.y0, box.w(), box.h(), 1, gSearchBidir);
  for (size_t i = 0; i < sinks.size(); ++i) {
    if (region.inRegion(sinks[i].x, sinks[i].y)) {
      region.markSink(region.idx(sinks[i].x, sinks[i].y, 0), static_cast<int>(i));
    }
  }
}

/// The cheapest route from any source to any sink, within `margin` tiles of the box around them all.
inline MSMVResult multiSourceDijkstra(const SearchIn &in, const std::vector<PathNode> &sources, const std::vector<Point> &sinks,
                                      int width, int margin, bool boxHeuristic = false) {
  SearchBox near{sinks[0].x, sinks[0].y, sinks[0].x, sinks[0].y};
  for (const Point &s : sinks) {
    near.take(s.x, s.y);
  }
  SearchBox all = near;
  for (const PathNode &s : sources) {
    all.take(s.x, s.y);
  }
  const SearchBox box = all.grown(in.g, margin);
  if (gSearchLimitOn && (box.x0 < gSearchLimitX0 || box.x1 > gSearchLimitX1 || box.y0 < gSearchLimitY0 || box.y1 > gSearchLimitY1)) {
    gSearchWantedOut = true; // pd38route: outside the net's region
    return MSMVResult{};
  }
  readyRegion(in.region, box, sinks);
  WallBound *const wall = gWall && gWall->B > 0 ? gWall : nullptr;
  if (wall) {
    wallPrefix(*wall, box.x0, box.y0, box.x1, box.y1);
  }
  const SearchEnds ends{sources, sinks};
  MultiSearch search{in, ends, box, width, {sinks, boxHeuristic, heuristicScale(in.prices), box, near, wall}};
  search.run();
  return std::move(search.result);
}

/// One step of a net's growth: the cheapest connection of any sink, in a box that doubles its margin until there is one.
/// marginOverride >= 1 (the net's own boxMargin) replaces VROUTE_MAX_MARGIN as the starting margin.
inline MSMVResult routeStepMSMV(const SearchIn &in, const std::vector<PathNode> &sources, const std::vector<Point> &sinks, int width,
                                int marginOverride = -1, bool boxHeuristic = false) {
  int margin = marginOverride >= 1 ? marginOverride : searchMaxMargin();
  for (int attempt = 0; attempt < 6; ++attempt) {
    MSMVResult r = multiSourceDijkstra(in, sources, sinks, width, margin, boxHeuristic);
    if (r.found) {
      return r;
    }
    if (gSearchLimitOn) { // pd38route: a retry would widen the box -- defer instead
      gSearchWantedOut = true;
      return MSMVResult{};
    }
    gBoxLimited = true; // Part 138: no path inside the box at all
    margin *= 2;
  }
  return MSMVResult{};
}
