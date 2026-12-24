// pd39_selftest_bidir.h -- the self-test of the two-ended search (PD39ROUTE_SEARCH_BIDIR, Part 197) against the one-ended one, search by
// search; split out of pd39_selftest9.h in Part 298 (2026-12-23), where it became a structure. Included once, inside namespace
// selftest, by pd39_selftest9.h; not a standalone header.
#pragma once

/// The three searches compared.
enum class SearchKind { kOneEnded, kTwoEnded, kPotentials };

/// One search's result and work.
struct SearchedRoute {
  MSMVResult r;        ///< the result (r)
  long long pops = 0;  ///< the nodes expanded (pops)
  double cost = -1;    ///< the route's cost, -1 without one
};

/// One search problem: usage, prices, sources and sinks. Built in place: the prices point into the usage.
struct SearchFixture {
  const RoutingGrid &g;       ///< the grid
  Usage u;                    ///< the usage (u)
  Prices pr;                  ///< the prices (pr)
  std::vector<PathNode> src = {}; ///< the sources (src)
  std::vector<Point> snk = {};    ///< the sinks (snk)

  /// A fixture under present-demand pricing at iteration iter.
  SearchFixture(const RoutingGrid &grid, int iter) : g(grid), u(usageFromCharges(grid, std::vector<RoutedNet>{})), pr(grid) {
    CostSettings cs;
    cs.model = CostModel::kPresentDemand;
    configureCostModel(pr, u, cs);
    pr.pdIter = iter;
    pr.pdFactor = pdFactorForIter(pr.pdIter);
  }
  SearchFixture(const SearchFixture &) = delete;
  SearchFixture &operator=(const SearchFixture &) = delete;

  /// The cost of a route's path.
  double costOf(const std::vector<PathNode> &path) const {
    const int amount = 1 + g.minSpacing[0];
    double c = 0;
    for (size_t k = 0; k + 1 < path.size(); ++k) {
      const PathNode &a = path[k], &b = path[k + 1];
      c += a.y == b.y ? wireCostH(pr, g.hIndex(std::min(a.x, b.x), a.y, 0), amount)
                      : wireCostV(pr, g.vIndex(a.x, std::min(a.y, b.y), 0), amount);
    }
    return c;
  }

  /// Searches with the given kind of search and margin; the settings are restored.
  SearchedRoute search(SearchKind kind, SearchRegion &region, int margin) const {
    const bool saved = gSearchBidir, savedPot = gSearchBidirPotentials;
    gSearchBidir = kind != SearchKind::kOneEnded;
    gSearchBidirPotentials = kind == SearchKind::kPotentials;
    const long long before = gSearchPops;
    SearchedRoute out;
    out.r = multiSourceDijkstra({g, pr, LayerPlan(g), region}, src, snk, 1, margin);
    out.pops = gSearchPops - before;
    out.cost = out.r.found ? costOf(out.r.path) : -1;
    gSearchBidir = saved;
    gSearchBidirPotentials = savedPot;
    return out;
  }

  /// Whether tile n is a source.
  bool isSrc(const PathNode &n) const {
    return std::any_of(src.begin(), src.end(), [&](const PathNode &q) { return q.x == n.x && q.y == n.y; });
  }
  /// Whether tile n is a sink.
  bool isSnk(const PathNode &n) const {
    return std::any_of(snk.begin(), snk.end(), [&](const Point &q) { return q.x == n.x && q.y == n.y; });
  }

  /// Whether result r is well formed: a simple path of neighbouring tiles from a source to its sink, with neither in between.
  bool wellFormed(const MSMVResult &r) const {
    if (!r.found || r.path.empty() || r.sinkIndex < 0 || r.sinkIndex >= static_cast<int>(snk.size())) {
      return false;
    }
    const std::vector<PathNode> &p = r.path;
    bool ok = isSrc(p.front()) && snk[r.sinkIndex].x == p.back().x && snk[r.sinkIndex].y == p.back().y;
    std::set<std::pair<int, int>> seen;
    for (size_t k = 0; ok && k + 1 < p.size(); ++k) {
      ok = std::abs(p[k].x - p[k + 1].x) + std::abs(p[k].y - p[k + 1].y) == 1 && !isSnk(p[k]) && (k == 0 || !isSrc(p[k])) &&
           seen.insert({p[k].x, p[k].y}).second;
    }
    return ok;
  }

  /// Congests the horizontal edge at (x, y): `quarters` quarters of its capacity used, with history hist.
  void congestH(int x, int y, int quarters, int hist) {
    const size_t e = g.hIndex(x, y, 0);
    u.h[e] = u.capH[e] * quarters / 4;
    pr.pdHistH[e] = hist;
  }
  /// Congests the vertical edge at (x, y), likewise.
  void congestV(int x, int y, int quarters, int hist) {
    const size_t e = g.vIndex(x, y, 0);
    u.v[e] = u.capV[e] * quarters / 4;
    pr.pdHistV[e] = hist;
  }

  /// Puts a pocket of congestion of radius r around (cx, cy); f varies it.
  void pocket(int f, int cx, int cy, int r) {
    for (int y = std::max(0, cy - r); y <= std::min(g.ny - 1, cy + r); ++y) {
      for (int x = std::max(0, cx - r); x <= std::min(g.nx - 1, cx + r); ++x) {
        if (x + 1 < g.nx) {
          congestH(x, y, 5 + (x + f) % 3, 1 + (x + 2 * y + f) % 8);
        }
        if (y + 1 < g.ny) {
          congestV(x, y, 5 + (y + f) % 3, 1 + (2 * x + y + f) % 8);
        }
      }
    }
  }

  /// Puts up fixture f's wall of congestion, three columns thick: with a gap when f is even, without one when it is odd.
  void wall(int f) {
    const int wx = 16 + f % 6, gap = 3 + (f * 7) % 33;
    for (int y = 0; y < g.ny; ++y) {
      for (int x = wx; x < wx + 3 && (f % 2 == 1 || std::abs(y - gap) > 1); ++x) {
        congestH(x, y, 5 + f % 3, 1 + (x + y + f) % 8);
      }
    }
  }
};

/// Whether two searches found routes of the same cost.
inline bool sameRouteCost(const SearchedRoute &a, const SearchedRoute &b) {
  return a.r.found && b.r.found && std::abs(a.cost - b.cost) <= 1e-9 * std::max(1.0, a.cost);
}

/// The two-ended search's test (Part 197).
struct BidirSearchTest {
  const RoutingGrid &g;       ///< the grid
  SearchRegion region = {};   ///< the searches' scratch region
  int cases = 0, sameCost = 0, valid = 0, sameFound = 0, zeroCases = 0, pocketCases = 0, potOk = 0; ///< the cases, and how many of them agree
  long long popsOne = 0, popsTwo = 0, popsPot = 0;    ///< the expansions (pops) of each kind of search
  long long pocketOne = 0, pocketTwo = 0;             ///< the same with the sink in a pocket and the whole grid
  std::string firstBad = {};  ///< the first bad fixture

  /// Places fixture s's sources and sinks. kind 0: a wall (with or without a gap); 1: the sink in a pocket; 2: both ends in pockets.
  void place(SearchFixture &s, int f, int kind) const {
    s.src = {{3 + f % 5, 5 + (f * 3) % 30, 0}};
    s.snk = {{34 + f % 4, 4 + (f * 11) % 32}};
    if (kind == 1) { // the real case (Part 196): a short connection in a box many times its span
      s.snk[0] = {s.src[0].x + 7 + f % 3, std::min(g.ny - 2, std::max(1, s.src[0].y + f % 5 - 2))};
    }
    if (f % 5 == 0) { // a tree as the source set, one tile listed twice
      for (int k = 1; k <= 4; ++k) {
        s.src.push_back({s.src[0].x + k, s.src[0].y, 0});
      }
      s.src.push_back(PathNode(s.src[1]));
    }
    if (f % 7 == 0) { // several sinks, one tile listed twice
      s.snk.push_back({30, (s.snk[0].y + 9) % 38 + 1});
      s.snk.push_back({s.snk[0].x, s.snk[0].y});
    }
    if (kind == 0) {
      s.wall(f);
      return;
    }
    s.pocket(f, s.snk[0].x, s.snk[0].y, 2 + f % 3);
    if (kind == 2) {
      s.pocket(f, s.src[0].x, s.src[0].y, 2);
    }
  }

  /// Compares the three searches on fixture f.
  void compare(int f) {
    const bool zero = f % 4 == 3; // the WL term underflowed to 0: free edges cost exactly nothing
    const int kind = f % 3, margin = f % 6 == 5 ? 6 : 60; // a small box now and then (some of its sides can grow)
    SearchFixture s(g, zero ? 600 : 40);
    place(s, f, kind);
    const SearchedRoute a = s.search(SearchKind::kOneEnded, region, margin), b = s.search(SearchKind::kTwoEnded, region, margin),
                        c = s.search(SearchKind::kPotentials, region, margin);
    const bool same = sameRouteCost(a, b), wf = s.wellFormed(b.r);
    ++cases;
    zeroCases += zero;
    sameFound += a.r.found == b.r.found;
    potOk += sameRouteCost(a, c) && s.wellFormed(c.r);
    sameCost += same;
    valid += wf;
    if ((!same || !wf) && firstBad.empty()) {
      firstBad = "fixture " + std::to_string(f) + ": cost " + std::to_string(a.cost) + " vs " + std::to_string(b.cost) +
                 (wf ? "" : ", route not a simple source-to-sink path");
    }
    popsOne += a.pops;
    popsTwo += b.pops;
    popsPot += c.pops;
    if (kind == 1 && margin == 60) {
      ++pocketCases;
      pocketOne += a.pops;
      pocketTwo += b.pops;
    }
  }

  /// Checks the comparisons' tallies.
  void checkTallies() const {
    check(cases == 120 && sameFound == 120 && sameCost == 120,
          "two-ended search: the one-ended search's cost on 120 fixtures (" + std::to_string(sameCost) + "/120; " +
              std::to_string(zeroCases) + " with free edges at cost 0)" + (firstBad.empty() ? "" : " -- " + firstBad));
    check(valid == 120, "two-ended search: every route a simple path from a source tile to its sink (" + std::to_string(valid) +
                            "/120)");
    check(potOk == 120, "two-ended search with potentials (value 2): the same cost and a simple source-to-sink path on " +
                            std::to_string(potOk) + "/120 fixtures (" + std::to_string(popsPot) + " expansions; value 1 " +
                            std::to_string(popsTwo) + ", one-ended " + std::to_string(popsOne) + ")");
  }

  /// Open ground, the heuristic at full strength (the early rounds): the potentials must take back what the heuristic-free search loses
  /// to one-ended A* there.
  void openGround() {
    long long one = 0, two = 0, pot = 0;
    int ok = 0;
    for (int f = 0; f < 30; ++f) {
      SearchFixture s(g, 1);
      s.src = {{2 + f % 7, 3 + (f * 5) % 33, 0}};
      s.snk = {{22 + (f * 3) % 16, 2 + (f * 13) % 36}};
      const SearchedRoute a = s.search(SearchKind::kOneEnded, region, 60), b = s.search(SearchKind::kTwoEnded, region, 60),
                          c = s.search(SearchKind::kPotentials, region, 60);
      ok += sameRouteCost(a, b) && sameRouteCost(a, c);
      one += a.pops;
      two += b.pops;
      pot += c.pops;
    }
    check(ok == 30 && pot * 2 < two && pot < one * 2,
          "two-ended search with potentials: on open ground under half of value 1's expansions and under twice "
          "one-ended A*'s (" + std::to_string(pot) + " vs " + std::to_string(two) + " vs " + std::to_string(one) + ")");
    check(pocketCases > 20 && pocketTwo * 4 < pocketOne,
          "two-ended search: a sink in a pocket takes under a quarter of the expansions (" + std::to_string(pocketTwo) + " vs " +
              std::to_string(pocketOne) + " on " + std::to_string(pocketCases) + " fixtures; all 120: " + std::to_string(popsTwo) +
              " vs " + std::to_string(popsOne) + ")");
  }

  /// The box-limit proof: a wall whose only gap is outside a margin-6 box -> limited; the whole grid -> never.
  void boxLimit() {
    SearchFixture s(g, 40);
    for (int y = 0; y < std::min(g.ny, 30); ++y) {
      for (int x = 18; x < 21; ++x) {
        s.congestH(x, y, 8, 8);
      }
    }
    s.src = {{10, 10, 0}};
    s.snk = {{30, 10}};
    const SearchedRoute narrow = s.search(SearchKind::kTwoEnded, region, 6), whole = s.search(SearchKind::kTwoEnded, region, 60);
    check(narrow.r.found && narrow.r.boxLimited && whole.r.found && !whole.r.boxLimited,
          "two-ended search: box-limited when the wall's gap lies outside a margin-6 box, never with the whole grid");
  }
};

/// The two-ended search against the one-ended one.
inline void testBidirSearch() {
  Design d = parse("pd39route_selftest_bidir.gr", "grid 40 40 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                                                  "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                                                  "num net 1\nn0 0 2 1\n5 5 1\n15 5 1\n0\n");
  BidirSearchTest t{d.grid};
  for (int f = 0; f < 120; ++f) {
    t.compare(f);
  }
  t.checkTallies();
  t.openGround();
  t.boxLimit();
}
