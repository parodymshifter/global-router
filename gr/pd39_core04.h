// pd39_core04.h -- part 4 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 4207-5045 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// bidirMSMV, part 11: Part 199: with potentials an unsettled border node b has g(b) + p(b) - pS >= the forward top, and the rest of a
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void bidirMSMVPart11(T0 &region, T1 &result, T2 &foundCost, T3 &pS, T4 &nodeOf, T5 &growX0, T6 &growX1, T7 &growY0, T8 &growY1, T9 &mu, T10 &minEdgeG, T11 &topF, T12 &nodes, T13 &end, T14 &begin, T15 &simple) {
  for (size_t k = begin; k <= end; ++k) {
    const auto it = std::find(simple.begin(), simple.end(), nodes[k]);
    if (it != simple.end()) {
      simple.erase(it + 1, simple.end());
    } else {
      simple.push_back(nodes[k]);
    }
  }
  result.found = true;
  result.sinkIndex = region.sinkAt(simple.back());
  for (int i : simple) {
    result.path.push_back(nodeOf(i));
  }
  foundCost = mu;
  // Part 199: with potentials an unsettled border node b has g(b) + p(b) - pS >= the forward top, and the rest of a
  // route through it costs at least hScale x its distance to the sinks' box, which is >= max(0, 2 p(b)); so the
  // route costs at least top + pS + |p(b)| >= top + pS.
  result.boxLimited =
      (growX0 || growX1 || growY0 || growY1) && std::min(minEdgeG, topF + pS) < mu - 1e-9 * std::max(1.0, mu);
  if (result.boxLimited) {
    gBoxLimited = true;
  }
}

bool bidirMSMV(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp, SearchRegion &region,
               const std::vector<PathNode> &sources, const std::vector<Point> &sinks, int width, int x0, int y0,
               int x1, int y1, MSMVResult &result, double &foundCost) {
  const double inf = std::numeric_limits<double>::infinity();
  const int amount = width + g.minSpacing[0];
  SearchHeap &pf = region.heap, &pb = region.heapB;
  bidirMSMVPart1(region, pf, pb);
  const double hHalf = gSearchBidirPotentials ? 0.5 * heuristicScale(prices) : 0.0;
  int tx0 = 0, tx1 = 0, ty0 = 0, ty1 = 0, ux0 = 0, ux1 = 0, uy0 = 0, uy1 = 0; // the sinks' box, the sources' box
  bool haveT = false, haveS = false;
  bidirMSMVPart2(region, sources, sinks, tx0, tx1, ty0, ty1, ux0, ux1, uy0, uy1, haveT, haveS);
  auto pot = [&](int x, int y) {
    if (hHalf == 0.0 || !haveT || !haveS) {
      return 0.0;
    }
    const int dt = std::max({0, tx0 - x, x - tx1}) + std::max({0, ty0 - y, y - ty1});
    const int ds = std::max({0, ux0 - x, x - ux1}) + std::max({0, uy0 - y, y - uy1});
    return hHalf * static_cast<double>(dt - ds);
  };
  double pS = inf, pT = -inf;
  bidirMSMVPart3(region, sources, sinks, haveT, haveS, pot, pS, pT);
  const double off = pT - pS; // reduced cost of a path = its cost + off
  int same = -1; // a source tile that is a sink: the empty route, as the one-ended search finds at its first pop
  bidirMSMVPart4(region, sources, pf, pot, pS, same);
  auto nodeOf = [&](int i) {
    int x, y;
    region.coordsOf2D(i, x, y);
    return PathNode{x, y, 0};
  };
  if (same >= 0) {
    ++gSearchPops;
    result.found = true;
    result.sinkIndex = region.sinkAt(same);
    result.path.push_back(nodeOf(same));
    foundCost = 0.0;
    return true;
  }
  bidirMSMVPart5(region, sinks, pb, pot, pT);
  const bool growX0 = x0 > 0, growX1 = x1 < g.nx - 1, growY0 = y0 > 0, growY1 = y1 < g.ny - 1;
  double mu = inf, minEdgeG = inf, topF = inf;
  int meetF = -1, meetB = -1;
  long long nf = 0, nb = 0;
  const bool isH = lp.isH(0), isV = lp.isV(0);
  bidirMSMVPart6(g, prices, region, x0, y0, x1, y1, inf, amount, pf, pb, pot, pS, pT, off, growX0, growX1, growY0, growY1, mu, minEdgeG, topF, meetF, meetB, nf, nb, isH, isV);
  bidirMSMVPart7(nf, nb);
  if (meetF < 0) {
    return false;
  }
  std::vector<int> nodes;
  bidirMSMVPart8(region, meetF, meetB, nodes);
  size_t end = nodes.size() - 1;
  bidirMSMVPart9(region, nodes, end);
  size_t begin = 0;
  bidirMSMVPart10(region, nodes, end, begin);
  std::vector<int> simple;
  bidirMSMVPart11(region, result, foundCost, pS, nodeOf, growX0, growX1, growY0, growY1, mu, minEdgeG, topF, nodes, end, begin, simple);
  return true;
}

// multiSourceDijkstra, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void multiSourceDijkstraPart1(T0 &sources, T1 &sinks, T2 &xa, T3 &xb, T4 &ya, T5 &yb) {
  for (const PathNode &s : sources) {
    xa = std::min(xa, s.x);
    xb = std::max(xb, s.x);
    ya = std::min(ya, s.y);
    yb = std::max(yb, s.y);
  }
  for (const Point &s : sinks) {
    xa = std::min(xa, s.x);
    xb = std::max(xb, s.x);
    ya = std::min(ya, s.y);
    yb = std::max(yb, s.y);
  }
}

// multiSourceDijkstra, part 2: O(1) "is this tile a sink, and which one" lookup, scoped to this call
template <class T0, class T1, class T2, class T3, class T4, class T5> void multiSourceDijkstraPart2(T0 &region, T1 &sinks, T2 &x0, T3 &x1, T4 &y0, T5 &y1) {
  region.reset(x0, y0, x1 - x0 + 1, y1 - y0 + 1, 1, gSearchBidir);

  // O(1) "is this tile a sink, and which one" lookup, scoped to this call
  // only -- sinks can number in the hundreds for a large net, and a linear
  // scan per popped node would make this quadratic in the net's pin count.
  // Part 154: a dense per-tile mark in the region instead of a hash map (later duplicates win, as they did).
  for (size_t i = 0; i < sinks.size(); ++i) {
    if (region.inRegion(sinks[i].x, sinks[i].y)) {
      region.markSink(region.idx(sinks[i].x, sinks[i].y, 0), static_cast<int>(i));
    }
  }
}

// multiSourceDijkstra, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void multiSourceDijkstraPart3(T0 &sinks, T1 &sx0, T2 &sx1, T3 &sy0, T4 &sy1) {
  for (const Point &s : sinks) {
    sx0 = std::min(sx0, s.x);
    sx1 = std::max(sx1, s.x);
    sy0 = std::min(sy0, s.y);
    sy1 = std::max(sy1, s.y);
  }
}

// multiSourceDijkstra, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void multiSourceDijkstraPart4(T0 &x0, T1 &x1, T2 &y0, T3 &y1, T4 &wall) {
  if (wall) {
    wallPrefix(*wall, x0, y0, x1, y1);
  }
}

// multiSourceDijkstraLambdaHeuristic: the body of the helper heuristic of multiSourceDijkstra.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto multiSourceDijkstraLambdaHeuristic(T0 &sinks, T1 &boxHeuristic, T2 &hScale, T3 &sx0, T4 &sx1, T5 &sy0, T6 &sy1, T7 &wall, T8 &colSum, T9 &rowSum, int x, int y) {
  if (wall) {
    if (boxHeuristic) {
      return (x < sx0 ? colSum(x, sx0) : x > sx1 ? colSum(sx1, x) : 0.0) +
             (y < sy0 ? rowSum(y, sy0) : y > sy1 ? rowSum(sy1, y) : 0.0);
    }
    double best = std::numeric_limits<double>::infinity();
    for (const Point &s : sinks) {
      best = std::min(best, colSum(x, s.x) + rowSum(y, s.y));
    }
    return best;
  }
  if (boxHeuristic) {
    return hScale * static_cast<double>(std::max({0, sx0 - x, x - sx1}) + std::max({0, sy0 - y, y - sy1}));
  }
  int best = std::numeric_limits<int>::max();
  for (const Point &s : sinks) {
    best = std::min(best, std::abs(x - s.x) + std::abs(y - s.y));
  }
  return hScale * static_cast<double>(best);
}

// multiSourceDijkstraStep: one statement of multiSourceDijkstra that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> std::optional<MSMVResult> multiSourceDijkstraStep(T0 &g, T1 &prices, T2 &lp, T3 &region, T4 &sources, T5 &sinks, T6 &width, T7 &x0, T8 &x1, T9 &y0, T10 &y1, T11 &heuristic, T12 &result, T13 &foundCost) {
if (gSearchBidir) { // Part 197
  if (!bidirMSMV(g, prices, lp, region, sources, sinks, width, x0, y0, x1, y1, result, foundCost)) {
    return std::optional<MSMVResult>(result);
  }
} else {
  SearchHeap &pq = region.heap;
  pq.start(region.heapPos.data());

  for (const PathNode &s : sources) {
    if (!region.inRegion(s.x, s.y)) {
      continue;
    }
    // vroute's s.l<0 ("reachable at any layer") case collapses to the one
    // synthetic layer, same as boundedDijkstra's own p1Layer -- there is
    // no "any layer" to search among anymore.
    {
      int i = region.idx(s.x, s.y, 0);
      region.distAt(i); // Part 154: a node's queue slot is valid once touched
      region.setDist(i, 0.0, -1);
      pq.push(heuristic(s.x, s.y), i, /*source=*/true);
    }
  }

  int foundIdx = -1;
  // Part 138: the smallest f = g + h of any popped node on a box edge that could grow (an edge on the
  // grid border cannot) -- the proof below the loop.
  const bool growX0 = x0 > 0, growX1 = x1 < g.nx - 1, growY0 = y0 > 0, growY1 = y1 < g.ny - 1;
  double minEdgeF = std::numeric_limits<double>::infinity();
  while (!pq.empty()) {
    const SearchHeap::Item top = pq.top();
    pq.pop();
    const int i = top.index;
    const double d = region.distAt(i); // Part 158: an entry's distance is its node's (decrease-key)
    ++gSearchPops;
    int x, y;
    const int l = 0;
    region.coordsOf2D(i, x, y);
    if (gReadTiles) {
      gReadTiles->push_back(y * gReadNx + x); // Part 236
    }
    if (const int sk = region.sinkAt(i); sk >= 0) {
      foundIdx = i;
      result.sinkIndex = sk;
      break;
    }
    if ((x == x0 && growX0) || (x == x1 && growX1) || (y == y0 && growY0) || (y == y1 && growY1)) {
      minEdgeF = std::min(minEdgeF, top.priority);
    }
    int amount = width + g.minSpacing[l];

    relaxNeighbours(g, prices, lp, region, pq, heuristic, x, y, l, i, d, amount);
    // No via block here -- see boundedDijkstra's own identical comment.
  }

  if (foundIdx < 0) {
    return std::optional<MSMVResult>(result);
  }

  result.found = true;
  // Part 138 (nv12route's proof, Part 54, for this cost model): every edge costs at least hScale (the
  // present-demand cost is wl + hist * cong^5 + lambda * amount with wl = hScale; lambda pricing >= 1;
  // refinement >= kRefineEps), and h is hScale x a Manhattan distance to the sinks (or to their box), so h
  // is consistent: nodes pop in nondecreasing f, each popped node's g exact within the box. A route that
  // leaves the box does so first at some growable edge node b, after a prefix inside the box, so it costs
  // at least g(b) + hScale x dist(b, nearest sink) >= f(b). If b popped before the sink, minEdgeF <= f(b);
  // if it never popped, f(b) >= C, the found cost. So unless minEdgeF < C, no route outside is cheaper.
  {
    const double found = region.distAt(foundIdx);
    result.boxLimited = minEdgeF < found - 1e-9 * std::max(1.0, found);
    if (result.boxLimited) {
      gBoxLimited = true;
    }
  }
  for (int i = foundIdx; i != -1; i = region.parent[i]) {
    int x, y, l;
    region.coordsOf(i, x, y, l);
    result.path.push_back({x, y, l});
  }
  std::reverse(result.path.begin(), result.path.end());
  foundCost = region.distAt(foundIdx);
} // one-ended
  return std::nullopt;
}

// multiSourceDijkstra, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void multiSourceDijkstraPart5(T0 &g, T1 &prices, T2 &lp, T3 &sources, T4 &sinks, T5 &width, T6 &x0, T7 &x1, T8 &y0, T9 &y1, T10 &hScale, T11 &result, T12 &foundCost, T13 &popsAtSearchStart) {
  if ((gSearchDumpHere || gSearchDump.all) && gSearchDump.every > 0 &&
      gSearchPops - popsAtSearchStart >= gSearchDump.minPops &&
      gSearchDump.seen.fetch_add(1) % gSearchDump.every == 0) { // Part 153 (trace only)
    const long long n = gSearchDump.written.fetch_add(1);
    FILE *f = std::fopen((gSearchDump.prefix + "." + std::to_string(n) + ".bin").c_str(), "wb");
    if (f) {
      const int32_t hdr[6] = {x0, y0, x1 - x0 + 1, y1 - y0 + 1, static_cast<int32_t>(sources.size()),
                              static_cast<int32_t>(sinks.size())};
      std::fwrite(hdr, sizeof hdr, 1, f);
      for (const PathNode &p : sources) {
        const int32_t xy[2] = {p.x, p.y};
        std::fwrite(xy, sizeof xy, 1, f);
      }
      for (const Point &p : sinks) {
        const int32_t xy[2] = {p.x, p.y};
        std::fwrite(xy, sizeof xy, 1, f);
      }
      const int amount = width + g.minSpacing[0];
      std::vector<double> costs;
      for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x < x1; ++x) {
          costs.push_back(lp.isH(0) ? wireCostH(prices, g.hIndex(x, y, 0), amount) : -1.0);
        }
      }
      for (int y = y0; y < y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
          costs.push_back(lp.isV(0) ? wireCostV(prices, g.vIndex(x, y, 0), amount) : -1.0);
        }
      }
      std::fwrite(costs.data(), sizeof(double), costs.size(), f);
      const double tail[4] = {foundCost, static_cast<double>(gSearchPops - popsAtSearchStart), hScale,
                              gSearchDumpHere || gRegionTaskHere ? 1.0 : gSlowTaskRoundHere >= 0 ? 2.0 : 0.0};
      std::fwrite(tail, sizeof tail, 1, f);
      std::fclose(f);
    }
  }
  if (gSearchTraceOn) { // Part 138 (trace only)
    const PathNode &a = result.path.front(), &b = result.path.back();
    const double expect = hScale * static_cast<double>(std::abs(a.x - b.x) + std::abs(a.y - b.y));
    const double cells = static_cast<double>(x1 - x0 + 1) * static_cast<double>(y1 - y0 + 1);
    const long long p = gSearchPops - popsAtSearchStart;
    const double found = foundCost;
    gSearchTrace.add(expect > 0 ? found / expect : 0.0, !(expect > 0), static_cast<double>(p) / cells, p);
  }
}

MSMVResult multiSourceDijkstra(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                                SearchRegion &region, const std::vector<PathNode> &sources,
                                const std::vector<Point> &sinks, int width, int margin,
                                bool boxHeuristic = false) {
  int xa = sources[0].x, xb = sources[0].x, ya = sources[0].y, yb = sources[0].y;
  multiSourceDijkstraPart1(sources, sinks, xa, xb, ya, yb);
  int x0 = std::max(0, xa - margin), x1 = std::min(g.nx - 1, xb + margin);
  int y0 = std::max(0, ya - margin), y1 = std::min(g.ny - 1, yb + margin);
  if (gSearchLimitOn &&
      (x0 < gSearchLimitX0 || x1 > gSearchLimitX1 || y0 < gSearchLimitY0 || y1 > gSearchLimitY1)) {
    gSearchWantedOut = true; // pd38route: outside the net's region
    return MSMVResult{};
  }
  multiSourceDijkstraPart2(region, sinks, x0, x1, y0, y1);
  const double hScale = heuristicScale(prices);
  int sx0 = sinks[0].x, sx1 = sinks[0].x, sy0 = sinks[0].y, sy1 = sinks[0].y;
  multiSourceDijkstraPart3(sinks, sx0, sx1, sy0, sy1);
  WallBound *const wall = gWall && gWall->B > 0 ? gWall : nullptr;
  multiSourceDijkstraPart4(x0, x1, y0, y1, wall);
  auto colSum = [&](int a, int b) { // columns between a and b (any order), within the box
    a = std::clamp(a, x0, x1) - wall->x0;
    b = std::clamp(b, x0, x1) - wall->x0;
    return a < b ? wall->P[b] - wall->P[a] : wall->P[a] - wall->P[b];
  };
  auto rowSum = [&](int a, int b) {
    a = std::clamp(a, y0, y1) - wall->y0;
    b = std::clamp(b, y0, y1) - wall->y0;
    return a < b ? wall->Q[b] - wall->Q[a] : wall->Q[a] - wall->Q[b];
  };
  auto heuristic = [&](int x, int y) { return multiSourceDijkstraLambdaHeuristic(sinks, boxHeuristic, hScale, sx0, sx1, sy0, sy1, wall, colSum, rowSum, x, y); };
  MSMVResult result;
  double foundCost = std::numeric_limits<double>::infinity();
  const long long popsAtSearchStart = gSearchPops; // Part 138 (trace)
  if (auto optPart = multiSourceDijkstraStep(g, prices, lp, region, sources, sinks, width, x0, x1, y0, y1, heuristic, result, foundCost)) {
    return std::move(*optPart);
  }
  multiSourceDijkstraPart5(g, prices, lp, sources, sinks, width, x0, x1, y0, y1, hScale, result, foundCost, popsAtSearchStart);
  return result;
}

// marginOverride >= 1 (this file's own mechanism: the net's own boxMargin)
// replaces VROUTE_MAX_MARGIN as the starting margin; -1 reproduces
// nv4route exactly. The no-path doubling retry is unchanged either way.
MSMVResult routeStepMSMV(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                          SearchRegion &region, const std::vector<PathNode> &sources,
                          const std::vector<Point> &sinks, int width, int marginOverride = -1,
                          bool boxHeuristic = false) {
  static const int maxMargin = [] {
    const char *m = settings::get("VROUTE_MAX_MARGIN");
    return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
  }();
  int margin = marginOverride >= 1 ? marginOverride : maxMargin;
  for (int attempt = 0; attempt < 6; ++attempt) {
    MSMVResult r = multiSourceDijkstra(g, prices, lp, region, sources, sinks, width, margin, boxHeuristic);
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

// Every tile currently occupied by this net's committed wire, one PathNode
// per tile per layer it's actually on -- the full "already part of the
// tree" source set MSMV needs, not just the original pin locations. Via
// segments (c.l1 != c.l2 at a single x,y) contribute one tile at each of
// the two layers they connect.
std::vector<PathNode> netFootprint(const std::vector<Seg> &segs) {
  std::vector<PathNode> out;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      out.push_back({s.x1, s.y1, s.l1});
      out.push_back({s.x1, s.y1, s.l2});
      continue;
    }
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        out.push_back({x, s.y1, s.l1});
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        out.push_back({s.x1, y, s.l1});
      }
    }
  }
  return out;
}

// Grows the whole net incrementally via MSMV, replacing rn.mst's fixed
// per-edge loop entirely -- the topology itself is decided by this
// process, not read from a precomputed MST. Pin order (which pin starts
// "connected") doesn't matter for correctness, only for which of several
// equal-cost trees comes out; pts[0] is as good a start as any.
void routeNetSlowMSMV(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                       SearchRegion &region, double epsilon, RoutedNet &rn) {
  NetClock netClock(rn.net, kNtMaze); // Part 131
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  std::vector<size_t> remaining;
  for (size_t i = 1; i < rn.pts.size(); ++i) {
    remaining.push_back(i);
  }
  // The starting pin is "connected" with no committed wire yet -- source at
  // "any layer," matching how a fresh pin has never been assigned one.
  std::vector<PathNode> sourceSet = {{rn.pts[0].x, rn.pts[0].y, -1}};

  while (!remaining.empty()) {
    std::vector<Point> sinks;
    for (size_t idx : remaining) {
      sinks.push_back(rn.pts[idx]);
    }

    MSMVResult r = routeStepMSMV(g, prices, lp, region, sourceSet, sinks, rn.net->minWidth,
                                 rn.boxMargin);
    if (!r.found) {
      if (gSearchWantedOut) {
        return; // pd38route: the caller puts the net back and defers it
      }
      fail("vroute: MSMV found no path to any remaining pin even after margin "
           "expansion -- this should not happen on a fully connected grid");
    }

    commitPath(g, prices, usage, epsilon, rn.net->minWidth, r.path, rn.segs, rn.charges);

    size_t reachedIdx = remaining[r.sinkIndex];
    reconcile(nodeLayer, static_cast<int>(reachedIdx), r.path.back().l, rn.pts[reachedIdx], rn.segs);
    // The other end of this path attached somewhere in the existing
    // source set -- record that attachment's layer too, in case it lands
    // on a pin's own point rather than mid-wire.
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == r.path.front().x && rn.pts[i].y == r.path.front().y) {
        reconcile(nodeLayer, static_cast<int>(i), r.path.front().l, rn.pts[i], rn.segs);
      }
    }

    remaining.erase(remaining.begin() + r.sinkIndex);
    sourceSet = netFootprint(rn.segs);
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

// Part 215 (2026-11-24): fixed-topology slow-tier searches run (VROUTE_MSMV=0) -- the self-test's evidence that its
// congested design reaches this path (review F2: the old test's design never escalated a net, so it passed at 0%).
std::atomic<long long> gFixedTopologySlowRoutes{0};

// Routes one net with the slow tier: same shape as mroute's routeNet.
void routeNetSlow(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                   SearchRegion &region, double epsilon, RoutedNet &rn) {
  gFixedTopologySlowRoutes.fetch_add(1, std::memory_order_relaxed);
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
                                    rn.boxMargin);
    if (!r.found) {
      fail("vroute: no path found between tree points even after margin expansion -- "
           "this should not happen on a fully connected grid");
    }

    commitPath(g, prices, usage, epsilon, rn.net->minWidth, r.path, rn.segs, rn.charges);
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

// ---------------------------------------------------------------------------
// The loop: phase A (fast tier, exactly nproute's algorithm including its
// cleanup pass) then phase B (escalate whatever's still overflowed to the
// slow tier and keep negotiating).
// ---------------------------------------------------------------------------

long long totalOverflow(const RoutingGrid &g, const Usage &u) {
  (void)g; // capacity now lives in Usage (u.capH/capV); g kept for call-site consistency
  long long total = 0;
  for (size_t i = 0; i < u.h.size(); ++i) {
    if (u.h[i] > u.capH[i]) {
      total += u.h[i] - u.capH[i];
    }
  }
  for (size_t i = 0; i < u.v.size(); ++i) {
    if (u.v[i] > u.capV[i]) {
      total += u.v[i] - u.capV[i];
    }
  }
  return total;
}

bool netOverflowed(const RoutingGrid &g, const Usage &u, const RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        if (u.h[g.hIndex(x, c.cross, c.layer)] > u.capH[g.hIndex(x, c.cross, c.layer)]) {
          return true;
        }
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        if (u.v[g.vIndex(c.cross, y, c.layer)] > u.capV[g.vIndex(c.cross, y, c.layer)]) {
          return true;
        }
      }
    }
  }
  return false;
}

long long overflowOverUnion(const RoutingGrid &g, const Usage &u,
                             const std::vector<ChargeRecord> &a,
                             const std::vector<ChargeRecord> &b) {
  std::vector<std::pair<bool, size_t>> edges;
  auto add = [&](const std::vector<ChargeRecord> &charges) {
    for (const ChargeRecord &c : charges) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          edges.push_back({true, g.hIndex(x, c.cross, c.layer)});
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          edges.push_back({false, g.vIndex(c.cross, y, c.layer)});
        }
      }
    }
  };
  add(a);
  add(b);
  std::sort(edges.begin(), edges.end());
  edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
  long long total = 0;
  for (auto &e : edges) {
    if (e.first) {
      total += std::max(0, u.h[e.second] - u.capH[e.second]);
    } else {
      total += std::max(0, u.v[e.second] - u.capV[e.second]);
    }
  }
  return total;
}

// ---------------------------------------------------------------------------
// pd4route's own mechanism: NTHU-Route 2.0's refinement stage
// (Post_processing.cpp), run on the finished 2D solution before layer
// assignment. See the file header.
// ---------------------------------------------------------------------------

struct RefineSettings {
  bool enabled = true;
  int iters = 20;  // NTHU's iteration_p3
  int boxInit = 10; // NTHU's init_box_size_p3
  int boxInc = 15;  // NTHU's box_size_inc_p3
  AcceptMode accept = AcceptMode::kKeep; // NTHU keeps every reroute
  // Part 213: PD39ROUTE_REFINE_KEEP_ABOVE=N (0 = off): a refinement entered at N or more units of 2D overflow keeps
  // every reroute whatever `accept` says (newblue3: revert threw away half its reroutes, 33318 -> 31434 with keep).
  long long keepAbove = 0;
  // pd5route: PD5ROUTE_REFINE_ORDER=shuffle reroutes each iteration's
  // overflowed nets in a seeded random order (seed PD5ROUTE_SEED, mixed with
  // the iteration) instead of NTHU's fixed (overflow, bbox) order, which on
  // newblue1 re-derived the same routes every iteration once it plateaued.
  bool shuffle = false;
  unsigned seed = 1;
  bool pieces = false; // pd6route: PD6ROUTE_PIECES
  int plateau = 0;            // pd12route: PD12ROUTE_REFINE_PLATEAU (0 = off)
  double plateauGain = 0.01;  // pd12route: PD12ROUTE_PLATEAU_GAIN / 100
  long long plateauMin = 0;   // pd12route: PD12ROUTE_PLATEAU_MIN
  int boxCap = 0;             // pd13route: PD13ROUTE_*_BOX_CAP (0 = uncapped)
  // Part 147: PD39ROUTE_REFINE_ANNEAL=T0,alpha (T0 0 = off): with the revert rule, a worse reroute is kept with
  // probability exp(-added local overflow / T), T = T0 x alpha^iteration; the best state is still what is kept.
  double annealT0 = 0;
  double annealAlpha = 0.9;
  // Part 152: PD39ROUTE_REFINE_SHIFT=k[,radius] (k 0 = off): before refinement's first iteration, legal nets'
  // straight pieces on full edges within `radius` parallel rows (columns) of an overflowed edge are shifted
  // sideways by up to k rows (columns) where every new edge has room -- making room for the overflowed nets.
  int shiftK = 0, shiftRadius = 2;
  // Part 191: PD39ROUTE_REFINE_EVICT=nets[,margin[,blockers[,passes]]] (nets 0 = off): before refinement's first
  // iteration, blocker eviction chains (evictChains) for up to `nets` overflowed nets per pass, `passes` passes
  // while a pass keeps a chain.
  int evictNets = 0, evictMargin = 10, evictBlockers = 8, evictPasses = 3;
  // Part 168: PD39ROUTE_REFINE_STOP=W (0 = off): below PD12ROUTE_PLATEAU_MIN, where the plateau rule does not
  // apply, refinement stops after W iterations in a row without any gain. Its overflow never rises (the revert
  // rule), and on every residue run traced its last gain came by iteration 9.
  int lowStop = 0;
};

// pd5route: parses PD5ROUTE_REFINE_ORDER (nthu | shuffle; unset = nthu) and
// PD5ROUTE_SEED (integer >= 0; unset = 1). Fails loudly on anything else.
bool parseRefineOrder(const char *order, const char *seed, RefineSettings &r, std::string &err) {
  if (order) {
    std::string o(order);
    if (o == "nthu") {
      r.shuffle = false;
    } else if (o == "shuffle") {
      r.shuffle = true;
    } else {
      err = "PD5ROUTE_REFINE_ORDER must be nthu or shuffle (got '" + o + "')";
      return false;
    }
  }
  if (seed) {
    char *end = nullptr;
    long v = std::strtol(seed, &end, 10);
    if (end == seed || *end != '\0' || v < 0 || v > 2000000000L) {
      err = std::string("PD5ROUTE_SEED must be an integer >= 0 (got '") + seed + "')";
      return false;
    }
    r.seed = static_cast<unsigned>(v);
  }
  return true;
}

// PD4ROUTE_REFINE (0|1), _ITERS (>= 0), _BOX_INIT (>= 1), _BOX_INC (>= 0),
// _ACCEPT (keep|revert). Unset = NTHU's values above. Fails loudly.
bool parseRefineSettings(const char *enabled, const char *iters, const char *boxInit,
                         const char *boxInc, const char *accept, RefineSettings &out,
                         std::string &err) {
  RefineSettings r;
  if (enabled) {
    std::string e(enabled);
    if (e == "1") {
      r.enabled = true;
    } else if (e == "0") {
      r.enabled = false;
    } else {
      err = "PD4ROUTE_REFINE must be 0 or 1 (got '" + e + "')";
      return false;
    }
  }
  auto parseInt = [&](const char *v, const char *name, int lo, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < lo || x > 1000000) {
      err = std::string(name) + " must be an integer >= " + std::to_string(lo) + " (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  if (!parseInt(iters, "PD4ROUTE_REFINE_ITERS", 0, r.iters) ||
      !parseInt(boxInit, "PD4ROUTE_REFINE_BOX_INIT", 1, r.boxInit) ||
      !parseInt(boxInc, "PD4ROUTE_REFINE_BOX_INC", 0, r.boxInc)) {
    return false;
  }
  if (accept) {
    std::string a(accept);
    if (a == "keep") {
      r.accept = AcceptMode::kKeep;
    } else if (a == "revert") {
      r.accept = AcceptMode::kRevert;
    } else {
      err = "PD4ROUTE_REFINE_ACCEPT must be keep or revert (got '" + a + "')";
      return false;
    }
  }
  out = r;
  return true;
}

// Sum over a net's charged 2D tile edges of that edge's overflow -- NTHU's
// per-path total_overflow (an edge shared by several of this net's pieces
// is counted each time, as NTHU counts per 2-pin path).
long long netOverflowAmount(const RoutingGrid &g, const Usage &u, const RoutedNet &rn) {
  long long total = 0;
  for (const ChargeRecord &c : rn.charges) {
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        size_t i = g.hIndex(x, c.cross, c.layer);
        total += std::max(0, u.h[i] - u.capH[i]);
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        size_t i = g.vIndex(c.cross, y, c.layer);
        total += std::max(0, u.v[i] - u.capV[i]);
      }
    }
  }
  return total;
}

// NTHU's refinement order (Post_processing.cpp: COUNTER sorted descending by
// (total_overflow, bsize)): most overflow first, then the larger pin
// bounding box. Only nets with overflow > 0 are returned. Stable.
std::vector<size_t> refineOrder(const std::vector<long long> &overflow, const std::vector<int> &bbox) {
  std::vector<size_t> order;
  for (size_t i = 0; i < overflow.size(); ++i) {
    if (overflow[i] > 0) {
      order.push_back(i);
    }
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    if (overflow[a] != overflow[b]) {
      return overflow[a] > overflow[b];
    }
    return bbox[a] > bbox[b];
  });
  return order;
}

// The order refine2D reroutes in, iteration `it`: NTHU's, or (shuffle) the
// same set in a seeded permutation that differs per iteration and is
// reproducible run to run.
std::vector<size_t> refineOrderFor(const std::vector<long long> &overflow, const std::vector<int> &bbox,
                                   const RefineSettings &rs, int it) {
  std::vector<size_t> order = refineOrder(overflow, bbox);
  if (rs.shuffle) {
    std::mt19937 rng(rs.seed * 1000003u + static_cast<unsigned>(it));
    // pd39route: Fisher-Yates on the engine's raw output (fully specified),
    // not std::shuffle (library-defined).
    for (size_t i = order.size(); i > 1; --i) {
      uint64_t r = (static_cast<uint64_t>(rng()) << 32) | rng();
      std::swap(order[i - 1], order[static_cast<size_t>(r % i)]);
    }
  }
  return order;
}

// Gives nets read back from a route file (readRouteAs2D: 2D wire segs
// only) what the 2D stage's own nets carry: unique pin tiles as pts, the
// giant flag, and 2D charges for every wire seg (amount = width + layer-0
// spacing, commitPath's own rule on the synthetic layer).
void prepareFor2DRefine(const Design &d, std::vector<RoutedNet> &nets) {
  const RoutingGrid &g = d.grid;
  for (RoutedNet &rn : nets) {
    rn.pts.clear();
    for (const Pin &p : rn.net->pins) {
      bool dup = false;
      for (const Point &q : rn.pts) {
        dup = dup || (q.x == p.x && q.y == p.y);
      }
      if (!dup) {
        rn.pts.push_back({p.x, p.y});
      }
    }
    rn.giant = rn.net->pins.size() > kGiantNetPins;
    rn.charges.clear();
    int amount = rn.net->minWidth + g.minSpacing[0];
    for (const Seg &sg : rn.segs) {
      if (sg.l1 != sg.l2 || (sg.x1 == sg.x2 && sg.y1 == sg.y2)) {
        continue;
      }
      bool h = sg.y1 == sg.y2;
      int lo = h ? std::min(sg.x1, sg.x2) : std::min(sg.y1, sg.y2);
      int hi = h ? std::max(sg.x1, sg.x2) : std::max(sg.y1, sg.y2);
      rn.charges.push_back({h, h ? sg.y1 : sg.x1, lo, hi, 0, amount});
    }
  }
}

Usage usageFromCharges(const RoutingGrid &g, const std::vector<RoutedNet> &nets) {
  Usage u(g);
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, u, c);
    }
  }
  return u;
}
