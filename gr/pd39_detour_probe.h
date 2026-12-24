// pd39_detour_probe.h -- the detour probe (trace only): prices the one-detour routes between a piece's two ends; split out of
// pd39_core05.h in Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core05.h, at the place the code used to
// stand; not a standalone header.

#pragma once

/// One detour probe: the piece's ends, and running sums of cost and of edges without room over the box around them.
struct DetourProbe {
  const RoutingGrid &g;   ///< the grid
  const Usage &usage;     ///< the usage
  const Prices &prices;   ///< the prices
  const int amount;       ///< the net's amount of usage per edge
  const Point a, b;       ///< the piece's two ends, a and b
  const int margin;       ///< the search margin
  const TileList &tree;   ///< the tiles of the net's tree
  const int x0 = std::max(0, std::min(a.x, b.x) - margin), x1 = std::min(g.nx - 1, std::max(a.x, b.x) + margin); ///< the box, x0 to x1
  const int y0 = std::max(0, std::min(a.y, b.y) - margin), y1 = std::min(g.ny - 1, std::max(a.y, b.y) + margin); ///< the box, y0 to y1
  const int W = x1 - x0 + 1, H = y1 - y0 + 1; ///< the box's width (W) and height (H)
  using Costs = std::vector<double>;          ///< running sums of costs
  using Counts = std::vector<int>;            ///< counts, as running sums
  Costs ph = Costs(static_cast<size_t>(W) * H), pv = ph;   ///< the prices summed along each row (ph) and column (pv)
  Counts bh = Counts(static_cast<size_t>(W) * H), bv = bh; ///< the edges without room (blocked), summed the same way (bh, bv)

  /// The tile's key.
  static long long key(int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); }

  /// Compares the cheapest one-detour route with the maze's, given by its edges and the time it took in ns.
  void compare(const std::vector<std::array<int, 3>> &mazeEdges, long long mazeNs) {
    const auto t0 = std::chrono::steady_clock::now();
    double mazeCost = 0;
    bool mazeFits = true;
    for (const auto &e : mazeEdges) {
      const size_t i = e[0] ? g.hIndex(e[1], e[2], 0) : g.vIndex(e[1], e[2], 0);
      mazeCost += e[0] ? wireCostH(prices, i, amount) : wireCostV(prices, i, amount);
      mazeFits = mazeFits && (e[0] ? usage.capH[i] - usage.h[i] : usage.capV[i] - usage.v[i]) >= amount;
    }
    sumRows();
    sumColumns();
    const double best = cheapestValid(candidates());
    DetourProbeStats &st = gDetourStats;
    st.mazeFits += mazeFits;
    st.mazeNs += mazeNs;
    tally(st, best, mazeCost);
    st.probeNs += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
  }

  /// Sums the prices and the blocked edges along every row.
  void sumRows() {
    for (int y = y0; y <= y1; ++y) {
      const size_t r = static_cast<size_t>(y - y0) * W;
      for (int x = x0; x < x1; ++x) {
        const size_t i = g.hIndex(x, y, 0), at = r + (x - x0);
        ph[at + 1] = ph[at] + wireCostH(prices, i, amount);
        bh[at + 1] = bh[at] + (usage.capH[i] - usage.h[i] < amount ? 1 : 0);
      }
    }
  }

  /// Sums them along every column.
  void sumColumns() {
    for (int x = x0; x <= x1; ++x) {
      const size_t c = static_cast<size_t>(x - x0) * H;
      for (int y = y0; y < y1; ++y) {
        const size_t i = g.vIndex(x, y, 0), at = c + (y - y0);
        pv[at + 1] = pv[at] + wireCostV(prices, i, amount);
        bv[at + 1] = bv[at] + (usage.capV[i] - usage.v[i] < amount ? 1 : 0);
      }
    }
  }

  /// A run along row y from xa to xb: its cost; adds its blocked edges to `blocked`.
  double row(int y, int xa, int xb, int &blocked) const {
    const size_t r = static_cast<size_t>(y - y0) * W;
    blocked += std::abs(bh[r + (xb - x0)] - bh[r + (xa - x0)]);
    return std::fabs(ph[r + (xb - x0)] - ph[r + (xa - x0)]);
  }

  /// A run along column x from ya to yb: its cost; adds its blocked edges to `blocked`.
  double column(int x, int ya, int yb, int &blocked) const {
    const size_t c = static_cast<size_t>(x - x0) * H;
    blocked += std::abs(bv[c + (yb - y0)] - bv[c + (ya - y0)]);
    return std::fabs(pv[c + (yb - y0)] - pv[c + (ya - y0)]);
  }

  /// The cost of an L from p to q; adds its blocked edges to `blocked`.
  double lCost(Point p, Point q, bool hFirst, int &blocked) const {
    if (hFirst) {
      const double along = row(p.y, p.x, q.x, blocked);
      return along + column(q.x, p.y, q.y, blocked);
    }
    const double up = column(p.x, p.y, q.y, blocked);
    return up + row(q.y, p.x, q.x, blocked);
  }

  /// The 64 cheapest candidates whose edges all have room, cheapest first.
  std::vector<DetourProbeCand> candidates() const {
    std::priority_queue<DetourProbeCand> keep; // largest on top
    for (int at = 0; at < W * H * 4; ++at) {
      const int k = at % 4;
      const Point d{x0 + at / 4 % W, y0 + at / 4 / W};
      int blocked = 0;
      double c = lCost(a, d, k & 1, blocked);
      c += lCost(d, b, k & 2, blocked);
      if (blocked != 0 || (keep.size() >= 64 && !(c < keep.top().cost))) {
        continue;
      }
      if (keep.size() >= 64) {
        keep.pop();
      }
      keep.push({c, d.x, d.y, (k & 1) != 0, (k & 2) != 0});
    }
    std::vector<DetourProbeCand> cands;
    for (; !keep.empty(); keep.pop()) {
      cands.push_back(keep.top());
    }
    std::sort(cands.begin(), cands.end());
    return cands;
  }

  /// The cost of the first candidate that is a valid path; infinity when none is.
  double cheapestValid(const std::vector<DetourProbeCand> &cands) const {
    const auto it = std::find_if(cands.begin(), cands.end(), [&](const DetourProbeCand &cd) { return valid(tilesOf(cd)); });
    return it == cands.end() ? std::numeric_limits<double>::infinity() : it->cost;
  }

  /// The tiles a candidate's path walks, in order.
  std::vector<long long> tilesOf(const DetourProbeCand &cd) const {
    std::vector<long long> tiles{key(a.x, a.y)};
    Point cur = a;
    auto run = [&](Point to) {
      while (cur.x != to.x || cur.y != to.y) {
        if (cur.x != to.x) {
          cur.x += to.x > cur.x ? 1 : -1;
        } else {
          cur.y += to.y > cur.y ? 1 : -1;
        }
        tiles.push_back(key(cur.x, cur.y));
      }
    };
    const Point d{cd.dx, cd.dy};
    run(cd.h1 ? Point{d.x, a.y} : Point{a.x, d.y});
    run(d);
    run(cd.h2 ? Point{b.x, d.y} : Point{d.x, b.y});
    run(b);
    return tiles;
  }

  /// Whether the path is valid: repeats no tile and meets the net's tree at its two ends only.
  bool valid(std::vector<long long> tiles) const {
    for (size_t i = 1; i + 1 < tiles.size(); ++i) {
      if (tree.count(tiles[i])) {
        return false;
      }
    }
    std::sort(tiles.begin(), tiles.end());
    return std::adjacent_find(tiles.begin(), tiles.end()) == tiles.end();
  }

  /// Adds the comparison to the tallies st.
  void tally(DetourProbeStats &st, double best, double mazeCost) const {
    st.sampled++;
    st.cells += static_cast<long long>(W) * H;
    if (best == std::numeric_limits<double>::infinity()) {
      return;
    }
    const double tol = 1e-9 * std::max(1.0, std::fabs(mazeCost));
    st.fit++;
    st.tie += best <= mazeCost + tol;
    st.cheaper += best < mazeCost - tol;
    st.within1 += best <= mazeCost * 1.01 + tol;
    st.within5 += best <= mazeCost * 1.05 + tol;
  }
};
