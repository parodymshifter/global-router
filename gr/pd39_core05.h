// pd39_core05.h -- part 5 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 5046-5880 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// pd13route: a stage's search margin in round k -- init + k * step, never
// above cap when cap > 0 (computed in 64 bits, so a long run cannot wrap).
inline int stageMargin(int init, int step, int k, int cap) {
  long long m = static_cast<long long>(init) + static_cast<long long>(step) * k;
  if (cap > 0 && m > cap) {
    m = cap;
  }
  return static_cast<int>(std::min<long long>(m, std::numeric_limits<int>::max()));
}

// pd13route: PD13ROUTE_REGION_BOX_CAP and PD13ROUTE_REFINE_BOX_CAP, integers
// >= 0 (0 = uncapped). Unset leaves a value as it is.
inline bool parseBoxCaps(const char *region, const char *refine, int &regionCap, int &refineCap, std::string &err) {
  return parseAtLeast(region, "PD13ROUTE_REGION_BOX_CAP", 0, regionCap, err) &&
         parseAtLeast(refine, "PD13ROUTE_REFINE_BOX_CAP", 0, refineCap, err);
}

/// What refinement did (its report).
struct RefineReport {
  long long before = 0, after = 0; ///< 2D overflow before and after
  int itersRun = 0; ///< iterations run (iters)
  bool plateaued = false; ///< pd12route: stopped by the plateau rule
  double seconds = 0;     ///< pd12route: wall time of the stage in seconds
  int lastMargin = 0;     ///< pd13route: the margin of the last round run
  long long annealWorse = 0, annealKept = 0; ///< Part 147: worse reroutes seen / kept by annealing
  long long shiftCandidates = 0, shiftShifted = 0, shiftWire = 0; ///< Part 152: the lateral-shift probe
  long long evictTried = 0, evictKept = 0, evictMoved = 0, evictWire = 0; ///< Part 191: eviction chains
  long long evictBefore = -1, evictAfter = -1; ///< overflow before and after the eviction chains (evict), or -1
  bool cancelled = false; ///< Part 168: stopped by a cancel flag
  bool lowStopped = false; ///< Part 168: stopped by PD39ROUTE_REFINE_STOP
  int lastGain = -1;       ///< Part 168 (trace): the last iteration that lowered the best (-1: none)
  int longestWait = 0;     ///< Part 168 (trace): the longest wait: the most iterations without gain that a later gain ended
};

// Part 168 (trace): how a refinement's gains were spread over its iterations.
inline std::string refineGains(const RefineReport &r) {
  return std::to_string(r.itersRun) + " iterations, last gain at " +
         (r.lastGain >= 0 ? "iteration " + std::to_string(r.lastGain) : std::string("none")) +
         ", longest wait before a gain " + std::to_string(r.longestWait) +
         (r.lowStopped ? ", PD39ROUTE_REFINE_STOP" : r.plateaued ? ", plateau stop" : "");
}

// pd12route: the plateau rule. bestAfter[k] is the best overflow after k
// rounds (bestAfter[0] = the stage's starting overflow). With window N > 0,
// the stage stops after round k >= N when the best has not fallen by at
// least max(1, gain * bestAfter[k - N]) over those N rounds -- and only
// while that best is still >= minOverflow. Window 0: never.
inline bool plateauReached(const std::vector<long long> &bestAfter, int window, double gain, long long minOverflow = 0) {
  if (window <= 0 || bestAfter.size() < static_cast<size_t>(window) + 1) {
    return false;
  }
  size_t k = bestAfter.size() - 1;
  long long then = bestAfter[k - window], now = bestAfter[k];
  if (now < minOverflow) {
    return false;
  }
  double need = std::max(1.0, gain * static_cast<double>(then));
  return static_cast<double>(then - now) < need;
}

// pd12route: PD12ROUTE_REGION_PLATEAU, PD12ROUTE_REFINE_PLATEAU (rounds,
// >= 0) and PD12ROUTE_PLATEAU_GAIN (percent, 0-100). Unset leaves a value
// as it is.
/// The plateau settings as given, each a text or null.
struct PlateauTexts {
  const char *region = nullptr;      ///< PD12ROUTE_REGION_PLATEAU, the region stage's window
  const char *refine = nullptr;      ///< PD12ROUTE_REFINE_PLATEAU, the refinement's window (refine)
  const char *gain = nullptr;        ///< PD12ROUTE_PLATEAU_GAIN, in percent
  const char *minOverflow = nullptr; ///< PD12ROUTE_PLATEAU_MIN, the smallest (min) overflow the stop acts at
};

inline bool parsePlateauSettings(const PlateauTexts &text, int &regionWindow, int &refineWindow, double &gainFrac,
                                 long long &minOut, std::string &err) {
  const char *const gain = text.gain, *const minOverflow = text.minOverflow;
  if (!parseAtLeast(text.region, "PD12ROUTE_REGION_PLATEAU", 0, regionWindow, err) ||
      !parseAtLeast(text.refine, "PD12ROUTE_REFINE_PLATEAU", 0, refineWindow, err)) {
    return false;
  }
  if (gain) {
    char *end = nullptr;
    double x = std::strtod(gain, &end);
    if (end == gain || *end != '\0' || !(x >= 0.0 && x <= 100.0)) {
      err = std::string("PD12ROUTE_PLATEAU_GAIN must be a percentage in [0, 100] (got '") + gain + "')";
      return false;
    }
    gainFrac = x / 100.0;
  }
  if (minOverflow) {
    char *end = nullptr;
    long long x = std::strtoll(minOverflow, &end, 10);
    if (end == minOverflow || *end != '\0' || x < 0) {
      err = std::string("PD12ROUTE_PLATEAU_MIN must be an integer >= 0 (got '") + minOverflow + "')";
      return false;
    }
    minOut = x;
  }
  return true;
}

// NTHU's refinement, on whole nets (this project's MSMV reroutes a net, not
// a 2-pin piece): each iteration, every non-giant net whose route crosses
// an overflowed edge -- most overflow first, then largest bounding box --
// is ripped up and regrown by MSMV under refineCost (fewest full edges;
// length only breaks ties), with a search-box margin of boxInit + it *
// boxInc. kKeep keeps every reroute (NTHU); kRevert undoes one whose local
// overflow got worse. The best whole-grid state seen is what `nets` ends
// holding.
// pd6route's own mechanism: 2-pin-piece reroutes (defined after the tree
// helpers it needs, buildNetTree/splitToUnitEdges; see its definition).
struct TileBox;
/// The piece reroutes' tallies (stats) for one net.
struct PieceStats {
  bool ok = true; ///< ok; false: the net's wiring is not a tree -- caller falls back to a whole-net reroute
  int pieces = 0, reverted = 0; ///< pieces rerouted, and of them reverted
  int patterned = 0; ///< pd10route: pieces rerouted by an L/Z shape, no maze search
};

// Part 235 (idea #11, trace only): PD39ROUTE_DETOUR_PROBE=N. For 1 in N of the piece reroutes that reach the maze
// search (no L/Z fits), chosen by a hash of the piece's ends, the probe prices every one-detour route between the
// piece's two ends -- an L from end A to a detour tile d, then an L from d to end B, d anywhere in the ends' bounding
// box grown by the search margin -- on the same costs the maze search saw, under pattern-first's rules (every tile
// edge has room for the net; no tile but the two ends already on the net's tree; the path visits no tile twice), and
// compares the cheapest with the maze's route. Z legs are not tried. Nothing it computes reaches the route.
int gDetourProbe = 0;
/// The detour probe's tallies (stats).
struct DetourProbeStats {
  std::atomic<long long> sampled{0}, fit{0}, tie{0}, cheaper{0}, within1{0}, within5{0}, mazeFits{0}, cells{0}; ///< pieces sampled; with a detour that fits; no dearer than the maze's (tie); cheaper; within 1% and 5%; maze routes that fit; cells priced
  std::atomic<long long> mazeNs{0}, probeNs{0}; ///< time in the maze searches and in the probe, in ns
};
DetourProbeStats gDetourStats;
inline bool detourProbeSample(long long endA, long long endB) {
  if (gDetourProbe <= 0) {
    return false;
  }
  unsigned long long h = static_cast<unsigned long long>(endA) * 0x9E3779B97F4A7C15ULL ^
                         (static_cast<unsigned long long>(endB) + 0x632BE59BD9B4E019ULL);
  h ^= h >> 31;
  h *= 0xBF58476D1CE4E5B9ULL;
  h ^= h >> 29;
  return h % static_cast<unsigned long long>(gDetourProbe) == 0;
}
/// mazeEdges: the maze route's unit tile edges as (horizontal, x, y), (x,y)-(x+1,y) or (x,y)-(x,y+1).
struct DetourProbeCand {
  double cost; ///< its cost
  int dx, dy; ///< the detour tile, (dx, dy)
  bool h1, h2; ///< whether the first and the second L start horizontally (h1, h2)
  /// Orders candidates by cost.
  bool operator<(const DetourProbeCand &o) const { return cost < o.cost; }
};

// detourProbe, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart1(T0 &g, T1 &prices, T2 &amount, T3 &mazeEdges, T4 &roomH, T5 &roomV, T6 &mazeCost, T7 &mazeFits) {
  for (const auto &e : mazeEdges) {
    if (e[0]) {
      mazeCost += wireCostH(prices, g.hIndex(e[1], e[2], 0), amount);
      mazeFits = mazeFits && roomH(e[1], e[2]) >= amount;
    } else {
      mazeCost += wireCostV(prices, g.vIndex(e[1], e[2], 0), amount);
      mazeFits = mazeFits && roomV(e[1], e[2]) >= amount;
    }
  }
}

// detourProbe, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void detourProbePart2(T0 &g, T1 &usage, T2 &prices, T3 &amount, T4 &x0, T5 &x1, T6 &y0, T7 &y1, T8 &W, T9 &H, T10 &ph, T11 &pv, T12 &bh, T13 &bv) {
  for (int y = y0; y <= y1; ++y) {
    size_t r = static_cast<size_t>(y - y0) * W;
    ph[r] = 0;
    bh[r] = 0;
    for (int x = x0; x < x1; ++x) {
      size_t i = g.hIndex(x, y, 0);
      ph[r + (x - x0) + 1] = ph[r + (x - x0)] + wireCostH(prices, i, amount);
      bh[r + (x - x0) + 1] = bh[r + (x - x0)] + (usage.capH[i] - usage.h[i] < amount ? 1 : 0);
    }
  }
  for (int x = x0; x <= x1; ++x) {
    size_t c = static_cast<size_t>(x - x0) * H;
    pv[c] = 0;
    bv[c] = 0;
    for (int y = y0; y < y1; ++y) {
      size_t i = g.vIndex(x, y, 0);
      pv[c + (y - y0) + 1] = pv[c + (y - y0)] + wireCostV(prices, i, amount);
      bv[c + (y - y0) + 1] = bv[c + (y - y0)] + (usage.capV[i] - usage.v[i] < amount ? 1 : 0);
    }
  }
}

// detourProbe, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart3(T0 &a, T1 &b, T2 &x0, T3 &x1, T4 &y0, T5 &y1, T6 &lCost, T7 &keep) {
  for (int dy = y0; dy <= y1; ++dy) {
    for (int dx = x0; dx <= x1; ++dx) {
      for (int k = 0; k < 4; ++k) {
        double c = 0;
        Point d{dx, dy};
        if (lCost(a, d, k & 1, c) + lCost(d, b, k & 2, c) != 0) {
          continue;
        }
        if (keep.size() < 64) {
          keep.push({c, dx, dy, (k & 1) != 0, (k & 2) != 0});
        } else if (c < keep.top().cost) {
          keep.pop();
          keep.push({c, dx, dy, (k & 1) != 0, (k & 2) != 0});
        }
      }
    }
  }
}

// detourProbe, part 4: the next statements of the test
template <class T0, class T1> void detourProbePart4(T0 &keep, T1 &cands) {
  while (!keep.empty()) {
    cands.push_back(keep.top());
    keep.pop();
  }
  std::sort(cands.begin(), cands.end());
}

// detourProbe, part 5: walk the path's tiles: no repeats, no tree tile but the two ends
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart5(T0 &a, T1 &b, T2 &tree, T3 &key, T4 &cands, T5 &best, T6 &ka, T7 &kb) {
  for (const DetourProbeCand &cd : cands) {
    // walk the path's tiles: no repeats, no tree tile but the two ends
    std::vector<long long> tiles;
    Point cur = a;
    tiles.push_back(ka);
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
    Point d{cd.dx, cd.dy};
    run(cd.h1 ? Point{d.x, a.y} : Point{a.x, d.y});
    run(d);
    run(cd.h2 ? Point{b.x, d.y} : Point{d.x, b.y});
    run(b);
    bool ok = true;
    for (size_t i = 1; i + 1 < tiles.size() && ok; ++i) {
      ok = !tree.count(tiles[i]) && tiles[i] != ka && tiles[i] != kb;
    }
    if (ok) {
      std::vector<long long> s = tiles;
      std::sort(s.begin(), s.end());
      ok = std::adjacent_find(s.begin(), s.end()) == s.end();
    }
    if (ok) {
      best = cd.cost;
      break;
    }
  }
}

// detourProbe, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart6(T0 &mazeNs, T1 &t0, T2 &mazeCost, T3 &mazeFits, T4 &W, T5 &H, T6 &best, T7 &st) {
  st.sampled++;
  st.cells += static_cast<long long>(W) * H;
  st.mazeNs += mazeNs;
  if (mazeFits) {
    st.mazeFits++;
  }
  if (best < std::numeric_limits<double>::infinity()) {
    st.fit++;
    const double tol = 1e-9 * std::max(1.0, std::fabs(mazeCost));
    if (best <= mazeCost + tol) {
      st.tie++;
    }
    if (best < mazeCost - tol) {
      st.cheaper++;
    }
    if (best <= mazeCost * 1.01 + tol) {
      st.within1++;
    }
    if (best <= mazeCost * 1.05 + tol) {
      st.within5++;
    }
  }
  st.probeNs += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
}

/// A net's tiles as sorted keys.
struct TileList {
  std::vector<long long> keys; ///< the tiles' keys, sorted
  /// The count of tile t: 1 when it is in the list, else 0.
  size_t count(long long t) const { return std::binary_search(keys.begin(), keys.end(), t) ? 1 : 0; }
};

inline void detourProbe(const RoutingGrid &g, const Usage &usage, const Prices &prices, int amount, Point a, Point b,
                 int margin, const TileList &tree, const std::vector<std::array<int, 3>> &mazeEdges,
                 long long mazeNs) {
  auto t0 = std::chrono::steady_clock::now();
  auto key = [](int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); };
  auto roomH = [&](int x, int y) {
    size_t i = g.hIndex(x, y, 0);
    return usage.capH[i] - usage.h[i];
  };
  auto roomV = [&](int x, int y) {
    size_t i = g.vIndex(x, y, 0);
    return usage.capV[i] - usage.v[i];
  };
  double mazeCost = 0;
  bool mazeFits = true;
  detourProbePart1(g, prices, amount, mazeEdges, roomH, roomV, mazeCost, mazeFits);
  const int x0 = std::max(0, std::min(a.x, b.x) - margin), x1 = std::min(g.nx - 1, std::max(a.x, b.x) + margin);
  const int y0 = std::max(0, std::min(a.y, b.y) - margin), y1 = std::min(g.ny - 1, std::max(a.y, b.y) + margin);
  const int W = x1 - x0 + 1, H = y1 - y0 + 1;
  std::vector<double> ph(static_cast<size_t>(W) * H), pv(static_cast<size_t>(W) * H);
  std::vector<int> bh(static_cast<size_t>(W) * H), bv(static_cast<size_t>(W) * H);
  detourProbePart2(g, usage, prices, amount, x0, x1, y0, y1, W, H, ph, pv, bh, bv);
  auto rowC = [&](int y, int xa, int xb) {
    size_t r = static_cast<size_t>(y - y0) * W;
    return std::fabs(ph[r + (xb - x0)] - ph[r + (xa - x0)]);
  };
  auto rowB = [&](int y, int xa, int xb) {
    size_t r = static_cast<size_t>(y - y0) * W;
    return std::abs(bh[r + (xb - x0)] - bh[r + (xa - x0)]);
  };
  auto colC = [&](int x, int ya, int yb) {
    size_t c = static_cast<size_t>(x - x0) * H;
    return std::fabs(pv[c + (yb - y0)] - pv[c + (ya - y0)]);
  };
  auto colB = [&](int x, int ya, int yb) {
    size_t c = static_cast<size_t>(x - x0) * H;
    return std::abs(bv[c + (yb - y0)] - bv[c + (ya - y0)]);
  };
  auto lCost = [&](Point p, Point q, bool hFirst, double &cost) {
    if (hFirst) {
      cost += rowC(p.y, p.x, q.x) + colC(q.x, p.y, q.y);
      return rowB(p.y, p.x, q.x) + colB(q.x, p.y, q.y);
    }
    cost += colC(p.x, p.y, q.y) + rowC(q.y, p.x, q.x);
    return colB(p.x, p.y, q.y) + rowB(q.y, p.x, q.x);
  };
  std::priority_queue<DetourProbeCand> keep; // the 64 cheapest that fit, largest on top
  detourProbePart3(a, b, x0, x1, y0, y1, lCost, keep);
  std::vector<DetourProbeCand> cands;
  detourProbePart4(keep, cands);
  double best = std::numeric_limits<double>::infinity();
  const long long ka = key(a.x, a.y), kb = key(b.x, b.y);
  detourProbePart5(a, b, tree, key, cands, best, ka, kb);
  DetourProbeStats &st = gDetourStats;
  detourProbePart6(mazeNs, t0, mazeCost, mazeFits, W, H, best, st);
}
inline void reportDetourProbe(std::ostream &os) {
  const DetourProbeStats &st = gDetourStats;
  auto pct = [&](long long v) { return st.sampled ? 100.0 * static_cast<double>(v) / static_cast<double>(st.sampled) : 0.0; };
  os << std::fixed << std::setprecision(1) << "detour probe: 1 in " << gDetourProbe << ", " << st.sampled.load()
     << " maze piece reroutes sampled; a one-detour route fits " << pct(st.fit) << "%, as cheap as the maze's "
     << pct(st.tie) << "% (cheaper " << pct(st.cheaper) << "%), within 1% " << pct(st.within1) << "%, within 5% "
     << pct(st.within5) << "%; the maze's own route fits " << pct(st.mazeFits) << "%; maze "
     << std::setprecision(3) << 1e-9 * static_cast<double>(st.mazeNs.load()) << " s, probe "
     << 1e-9 * static_cast<double>(st.probeNs.load()) << " s, " << st.cells.load() << " box tiles\n"
     << std::defaultfloat;
}

// pd10route: PD10ROUTE_PATTERN_FIRST (set once in main()).
bool patternFirst = false;
std::atomic<long long> patternedTotal{0}, piecesTotal{0}; // run-wide totals of patterned pieces and all pieces (pd38route: atomic)
PieceStats rerouteNetPieces(const RoutingGrid &g, Usage &usage, const Prices &prices, const LayerPlan &lp,
                            SearchRegion &region, RoutedNet &rn, int margin, AcceptMode accept,
                            const TileBox *box);

/// Part 152: lateral shifts ("make room", Part 151's option 1). For each legal net (none of its edges over
/// capacity), in net order: if a straight piece of its tree -- a maximal run of unit edges in one row (column)
/// between key tiles (pins, or tiles of degree other than 2) -- uses a target edge (one with no room for one more
/// net, lying within `radius` parallel rows (columns) of an over-capacity edge, or over capacity itself), try
/// replacing the piece by a U of the same two ends shifted s = 1, -1, 2, -2, ... k rows (columns) over. The first
/// U whose every edge has room for this net and whose tiles, other than the two ends, are not already on the net
/// is kept: the net stays a connected tree, no edge goes over capacity (every new edge had room; the old ones only
/// lose usage), and the net's wire grows by 2|s|. At most one shift per net. Overflow is unchanged by the pass
/// itself; it frees tracks next to the overflow for refinement to use.
struct ShiftOutcome {
  long long candidates = 0, shifted = 0, wireAdded = 0; ///< candidates looked at, nets shifted, wire added
};

/// A unit edge (UE) among a shift's legal pieces.
struct ShiftLegalPiecesUE {
  bool h; ///< h: whether it is horizontal
  int x, y; ///< its left (lower) tile, x and y
};

/// Marks horizontal edge (x, y) and those up to R rows above and below it.
inline void markRowsNear(const RoutingGrid &g, int x, int y, int R, std::vector<char> &nearH) {
  for (int r = std::max(0, y - R); r <= std::min(g.ny - 1, y + R); ++r) {
    nearH[g.hIndex(x, r, 0)] = 1;
  }
}

/// Marks vertical edge (x, y) and those up to R columns to its left and right.
inline void markColumnsNear(const RoutingGrid &g, int x, int y, int R, std::vector<char> &nearV) {
  for (int c = std::max(0, x - R); c <= std::min(g.nx - 1, x + R); ++c) {
    nearV[g.vIndex(c, y, 0)] = 1;
  }
}

/// shiftLegalPieces: marks every edge within R parallel rows (columns) of an edge over capacity.
inline void markNearOverflow(const RoutingGrid &g, const Usage &usage, int R, std::vector<char> &nearH, std::vector<char> &nearV) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      const size_t e = g.hIndex(x, y, 0);
      if (usage.h[e] > usage.capH[e]) {
        markRowsNear(g, x, y, R, nearH);
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      const size_t e = g.vIndex(x, y, 0);
      if (usage.v[e] > usage.capV[e]) {
        markColumnsNear(g, x, y, R, nearV);
      }
    }
  }
}

// shiftLegalPiecesPart2Case, part 1: the next statements of the test
template <class T0, class T1> void shiftLegalPiecesPart2CasePart1(T0 &rn, T1 &ue) {
  for (const ChargeRecord &c : rn.charges) {
    for (int t = c.a; t < c.b; ++t) {
      ue.push_back(c.horizontal ? ShiftLegalPiecesUE{true, t, c.cross} : ShiftLegalPiecesUE{false, c.cross, t});
    }
  }
}

// shiftLegalPiecesPart2Case, part 2: the next statements of the test
template <class T0, class T1, class T2> void shiftLegalPiecesPart2CasePart2(T0 &ue, T1 &target, T2 &any) {
  for (const ShiftLegalPiecesUE &u : ue) {
    any = any || target(u);
  }
}

// shiftLegalPiecesPart2Case, part 3: the next statements of the test
template <class T0> void shiftLegalPiecesPart2CasePart3(T0 &out) {
  ++out.candidates;
}

// shiftLegalPiecesPart2Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void shiftLegalPiecesPart2CasePart4(T0 &key, T1 &ue, T2 &adj, T3 &seenE, T4 &dup) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    const long long a = key(ue[i].x, ue[i].y), b = ue[i].h ? key(ue[i].x + 1, ue[i].y) : key(ue[i].x, ue[i].y + 1);
    dup = dup || !seenE.insert({a, b}).second;
    adj[a].push_back(i);
    adj[b].push_back(i);
  }
}

// shiftLegalPiecesPart2Case, part 5: the next statements of the test
template <class T0, class T1, class T2> void shiftLegalPiecesPart2CasePart5(T0 &key, T1 &rn, T2 &pins) {
  for (const Point &p : rn.pts) {
    pins.insert(key(p.x, p.y));
  }
}

// shiftLegalPiecesPart2CasePart6CasePart1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void shiftLegalPiecesPart2CasePart6CasePart1CasePart1(T0 &adj, T1 &isKey, T2 &other, T3 &done, T4 &piece, T5 &t, T6 &e) {
  while (true) {
    piece.push_back(e);
    done[e] = 1;
    t = other(e, t);
    if (isKey(t)) {
      break;
    }
    e = adj[t][0] == e ? adj[t][1] : adj[t][0];
  }
}

// shiftLegalPiecesPart2CasePart6CasePart1Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void shiftLegalPiecesPart2CasePart6CasePart1CasePart2(T0 &ue, T1 &target, T2 &piece, T3 &horiz, T4 &cross, T5 &straight, T6 &hasTarget, T7 &lo, T8 &hi) {
  for (int i : piece) {
    straight = straight && ue[i].h == horiz && (horiz ? ue[i].y : ue[i].x) == cross;
    hasTarget = hasTarget || target(ue[i]);
    const int at = horiz ? ue[i].x : ue[i].y;
    lo = std::min(lo, at);
    hi = std::max(hi, at + 1);
  }
}

/// A straight piece of a net: its direction, the row or column it lies in, and its two ends along it.
struct ShiftRun {
  bool horiz; ///< horiz: whether it runs along a row
  int cross;  ///< the line it crosses at: its row (column)
  int lo, hi; ///< its two ends, lo and hi

  /// The edge from `a` to `a + 1` along the run's direction, in row (column) c.
  ShiftLegalPiecesUE along(int a, int c) const { return horiz ? ShiftLegalPiecesUE{true, a, c} : ShiftLegalPiecesUE{false, c, a}; }
  /// The edge across: from row (column) c to c + 1, at position a along the run.
  ShiftLegalPiecesUE across(int a, int c) const { return horiz ? ShiftLegalPiecesUE{false, a, c} : ShiftLegalPiecesUE{true, c, a}; }
};

/// The detour, a U that takes the run to row (column) c2: a jog at each end and the run between them.
inline std::vector<ShiftLegalPiecesUE> shiftDetour(const ShiftRun &run, int c2) {
  std::vector<ShiftLegalPiecesUE> fresh;
  auto jog = [&](int a) { // the edges from (a, cross) to (a, c2)
    for (int c = std::min(run.cross, c2); c < std::max(run.cross, c2); ++c) {
      fresh.push_back(run.across(a, c));
    }
  };
  jog(run.lo);
  for (int a = run.lo; a < run.hi; ++a) {
    fresh.push_back(run.along(a, c2));
  }
  jog(run.hi);
  return fresh;
}

/// Whether every edge of the U has room, and its tiles other than its two ends are not on the net already.
template <class Key, class Room, class Adj>
bool shiftDetourFits(const Key &key, const Room &room, const Adj &adj, const ShiftRun &run, const std::vector<ShiftLegalPiecesUE> &fresh) {
  const long long endA = run.horiz ? key(run.lo, run.cross) : key(run.cross, run.lo);
  const long long endB = run.horiz ? key(run.hi, run.cross) : key(run.cross, run.hi);
  auto isFree = [&](long long t) { return t == endA || t == endB || !adj.count(t); };
  return std::all_of(fresh.begin(), fresh.end(), room) &&
         std::all_of(fresh.begin(), fresh.end(), [&](const ShiftLegalPiecesUE &u) {
           return isFree(key(u.x, u.y)) && isFree(u.h ? key(u.x + 1, u.y) : key(u.x, u.y + 1));
         });
}

/// Moves the net's usage from the piece to the U, and the net's edges with it.
template <class EdgeOf>
void commitShift(Usage &usage, const EdgeOf &edgeOf, int amount, std::vector<ShiftLegalPiecesUE> &ue, const std::vector<int> &piece,
                 const std::vector<ShiftLegalPiecesUE> &fresh) {
  std::vector<char> inPiece(ue.size(), 0);
  for (int i : piece) {
    (ue[i].h ? usage.h : usage.v)[edgeOf(ue[i])] -= amount;
    inPiece[i] = 1;
  }
  for (const ShiftLegalPiecesUE &u : fresh) {
    (u.h ? usage.h : usage.v)[edgeOf(u)] += amount;
  }
  std::vector<ShiftLegalPiecesUE> next;
  for (size_t i = 0; i < ue.size(); ++i) {
    if (!inPiece[i]) {
      next.push_back(ue[i]);
    }
  }
  next.insert(next.end(), fresh.begin(), fresh.end());
  ue = std::move(next);
}

/// Moves a straight piece to the nearest row (column) within k that takes it; true when it moved.
template <class Key, class EdgeOf, class Room, class Adj>
bool shiftRunAside(const RoutingGrid &g, Usage &usage, int k, ShiftOutcome &out, const Key &key, int amount,
                   std::vector<ShiftLegalPiecesUE> &ue, const EdgeOf &edgeOf, const Room &room, const Adj &adj,
                   const std::vector<int> &piece, const ShiftRun &run) {
  for (int m = 1; m <= k; ++m) {
    for (int c2 : {run.cross + m, run.cross - m}) {
      if (c2 < 0 || c2 >= (run.horiz ? g.ny : g.nx)) {
        continue;
      }
      const std::vector<ShiftLegalPiecesUE> fresh = shiftDetour(run, c2);
      if (!shiftDetourFits(key, room, adj, run, fresh)) {
        continue;
      }
      commitShift(usage, edgeOf, amount, ue, piece, fresh);
      out.wireAdded += static_cast<long long>(fresh.size()) - static_cast<long long>(piece.size());
      ++out.shifted;
      return true;
    }
  }
  return false;
}

// shiftLegalPiecesPart2CasePart6CasePart1Case: the body of a loop of shiftLegalPiecesPart2CasePart6CasePart1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> void shiftLegalPiecesPart2CasePart6CasePart1Case(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done, T15 &it, T16 &start) {
  if (done[start] || shifted) {
    return;
  }
  std::vector<int> piece;
  long long t = it->first;
  int e = start;
  shiftLegalPiecesPart2CasePart6CasePart1CasePart1(adj, isKey, other, done, piece, t, e);
  const bool horiz = ue[piece[0]].h;
  const int cross = horiz ? ue[piece[0]].y : ue[piece[0]].x;
  bool straight = true, hasTarget = false;
  int lo = std::numeric_limits<int>::max(), hi = std::numeric_limits<int>::min();
  shiftLegalPiecesPart2CasePart6CasePart1CasePart2(ue, target, piece, horiz, cross, straight, hasTarget, lo, hi);
  if (!straight || !hasTarget) {
    return;
  }
  shifted = shiftRunAside(g, usage, k, out, key, amount, ue, edgeOf, room, adj, piece, ShiftRun{horiz, cross, lo, hi});
}

// shiftLegalPiecesPart2CasePart6Case, part 1: the U's tiles other than its two ends must not be on the net already
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void shiftLegalPiecesPart2CasePart6CasePart1(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done, T15 &it) {
  for (int start : it->second) {
    shiftLegalPiecesPart2CasePart6CasePart1Case(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done, it, start);
  }
}

// shiftLegalPiecesPart2CasePart6Case: the body of a loop of shiftLegalPiecesPart2CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void shiftLegalPiecesPart2CasePart6Case(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done, T15 &it) {
  if (!isKey(it->first)) {
    return;
  }
  shiftLegalPiecesPart2CasePart6CasePart1(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done, it);
}

// shiftLegalPiecesPart2Case, part 6: the U's tiles other than its two ends must not be on the net already
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void shiftLegalPiecesPart2CasePart6(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done) {
  for (auto it = adj.begin(); it != adj.end() && !shifted; ++it) {
    shiftLegalPiecesPart2CasePart6Case(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done, it);
  }
}

// shiftLegalPiecesPart2Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3> void shiftLegalPiecesPart2CasePart7(T0 &rn, T1 &amount, T2 &ue, T3 &shifted) {
  if (shifted) {
    rn.segs.clear();
    rn.charges.clear();
    for (const ShiftLegalPiecesUE &u : ue) {
      rn.charges.push_back(u.h ? ChargeRecord{true, u.y, u.x, u.x + 1, 0, amount} : ChargeRecord{false, u.x, u.y, u.y + 1, 0, amount});
      rn.segs.push_back(u.h ? Seg{u.x, u.y, 0, u.x + 1, u.y, 0} : Seg{u.x, u.y, 0, u.x, u.y + 1, 0});
    }
  }
}

// shiftLegalPiecesPart2Case: the body of a loop of shiftLegalPiecesPart2.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void shiftLegalPiecesPart2Case(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &nearH, T5 &nearV, T6 &key, T7 &rn) {
  if (rn.giant || rn.pts.size() < 2 || netOverflowed(g, usage, rn)) {
    return;
  }
  const int amount = rn.net->minWidth + g.minSpacing[0];
  std::vector<ShiftLegalPiecesUE> ue;
  shiftLegalPiecesPart2CasePart1(rn, ue);
  auto edgeOf = [&](const ShiftLegalPiecesUE &u) { return u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0); };
  auto room = [&](const ShiftLegalPiecesUE &u) {
    const size_t e = edgeOf(u);
    return u.h ? usage.h[e] + amount <= usage.capH[e] : usage.v[e] + amount <= usage.capV[e];
  };
  auto target = [&](const ShiftLegalPiecesUE &u) {
    const size_t e = edgeOf(u);
    return !room(u) && (u.h ? nearH[e] : nearV[e]);
  };
  bool any = false;
  shiftLegalPiecesPart2CasePart2(ue, target, any);
  if (!any) {
    return;
  }
  shiftLegalPiecesPart2CasePart3(out);
  std::map<long long, std::vector<int>> adj;
  std::set<std::pair<long long, long long>> seenE;
  bool dup = false;
  shiftLegalPiecesPart2CasePart4(key, ue, adj, seenE, dup);
  if (dup || adj.size() != ue.size() + 1) {
    return; // a repeated edge or a cycle: leave this net alone
  }
  std::set<long long> pins;
  shiftLegalPiecesPart2CasePart5(key, rn, pins);
  auto isKey = [&](long long t) { return pins.count(t) || adj[t].size() != 2; };
  auto other = [&](int i, long long t) {
    const long long a = key(ue[i].x, ue[i].y);
    return a == t ? (ue[i].h ? key(ue[i].x + 1, ue[i].y) : key(ue[i].x, ue[i].y + 1)) : a;
  };
  bool shifted = false;
  std::vector<char> done(ue.size(), 0);
  shiftLegalPiecesPart2CasePart6(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done);
  shiftLegalPiecesPart2CasePart7(rn, amount, ue, shifted);
}

// shiftLegalPieces, part 2: the tree: tiles, adjacency, key tiles; skip anything that is not a tree
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void shiftLegalPiecesPart2(T0 &g, T1 &usage, T2 &nets, T3 &k, T4 &out, T5 &nearH, T6 &nearV, T7 &key) {
  for (RoutedNet &rn : nets) {
    shiftLegalPiecesPart2Case(g, usage, k, out, nearH, nearV, key, rn);
  }
}

inline ShiftOutcome shiftLegalPieces(const RoutingGrid &g, Usage &usage, std::vector<RoutedNet> &nets, int k, int radius) {
  ShiftOutcome out;
  const int R = std::max(0, radius);
  std::vector<char> nearH(usage.h.size(), 0), nearV(usage.v.size(), 0);
  markNearOverflow(g, usage, R, nearH, nearV);
  auto key = [](int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); };
  shiftLegalPiecesPart2(g, usage, nets, k, out, nearH, nearV, key);
  return out;
}


/// Part 191: blocker eviction chains ("make room", Part 151's option 2). Lateral shifts (Part 152) could move 2 of
/// ~1500 legal nets: the parallel rows beside a hotspot are full along the whole run. A chain sends the blockers
/// further away. For an overflowed net N (most overflow first, then smallest box):
///   1. its wanted route: N rerouted against a copy of the usage in which every legal edge (at or under capacity
///      with N on the grid) has room for N -- as if the legal nets on it could move -- while the edges already over
///      capacity keep their demand (refinement's cost: a full edge costs 1, any other kRefineEps);
///   2. N's wanted route is committed to the real usage, pushing the edges it takes from legal nets over capacity;
///   3. the nets on the edges it pushed over capacity -- edges that were full but legal before ("blockers",
///      longest box first, at most `blockers` of them) -- are rerouted one by one under refinement's own cost, each
///      while it still has an edge over capacity, and each kept only if the overflow over its old and new edges does
///      not rise (refinement's revert rule);
///   4. the chain is kept only if the design's total 2D overflow fell; otherwise N and every blocker are put back
///      exactly (supervised, CLAUDE.md: a new move class is accepted per move, never as a batch).
/// At most `nets` candidates per pass; each search uses box margin `margin`. Deterministic (one thread, fixed order).
struct EvictOutcome {
  long long tried = 0, kept = 0, blockersTried = 0, blockersMoved = 0, wireAdded = 0; ///< chains tried and kept, blockers tried and moved, wire added
  long long before = 0, after = 0; ///< overflow before and after
  /// diagnostics (trace): chains whose wanted route needed no one to move; blocker reroutes kept inside chains that
  /// were then undone; failed chains whose blockers all left the wanted route's edges (the total still did not fall)
  long long noBlockers = 0, movedInFailed = 0, clearedButFailed = 0;
};

/// A net's saved route, to undo an eviction chain.
struct EvictChainsSaved {
  int id; ///< the net's id
  std::vector<ChargeRecord> charges; ///< its charges
  std::vector<Seg> segs; ///< its segments (segs)
};

// evictChains, part 1: the next statements of the test
template <class T0, class T1, class T2> void evictChainsPart1(T0 &g, T1 &usage, T2 &out) {
  out.before = out.after = totalOverflow(g, usage);
}

// evictChains, part 2: the next statements of the test
template <class T0, class T1> void evictChainsPart2(T0 &nets, T1 &indexAdd) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant) {
      indexAdd(static_cast<int>(i));
    }
  }
}

// evictChains, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void evictChainsPart3(T0 &g, T1 &usage, T2 &nets, T3 &maxNets, T4 &bboxOf, T5 &cand) {
  for (size_t i = 0; i < nets.size(); ++i) {
    const RoutedNet &rn = nets[i];
    if (rn.giant || rn.pts.size() < 2) {
      continue;
    }
    const long long ov = netOverflowAmount(g, usage, rn);
    if (ov > 0) {
      cand.emplace_back(-ov, bboxOf(rn), static_cast<int>(i));
    }
  }
  std::sort(cand.begin(), cand.end());
  if (cand.size() > static_cast<size_t>(maxNets)) {
    cand.resize(static_cast<size_t>(maxNets));
  }
}

// evictChainsPart4Case, part 1: the next statements of the test
template <class T0> void evictChainsPart4CasePart1(T0 &out) {
  ++out.tried;
}

// evictChainsPart4Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void evictChainsPart4CasePart2(T0 &g, T1 &usage, T2 &rn, T3 &amount, T4 &rel) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, rel, c);
  }
  for (size_t e = 0; e < rel.h.size(); ++e) {
    if (usage.h[e] <= usage.capH[e] && rel.capH[e] - amount >= 0) {
      rel.h[e] = std::min(rel.h[e], rel.capH[e] - amount);
    }
  }
  for (size_t e = 0; e < rel.v.size(); ++e) {
    if (usage.v[e] <= usage.capV[e] && rel.capV[e] - amount >= 0) {
      rel.v[e] = std::min(rel.v[e], rel.capV[e] - amount);
    }
  }
}

// evictChainsPart4Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void evictChainsPart4CasePart3(T0 &g, T1 &prices, T2 &lp, T3 &region, T4 &margin, T5 &liveBefore, T6 &rel, T7 &want) {
  want.charges.clear(); // already off `rel`
  want.segs.clear();
  want.boxMargin = margin;
  gLiveOverride = &rel;
  routeNetSlowMSMV(g, prices, rel, lp, region, 0.0, want);
  gLiveOverride = liveBefore;
}

// evictChainsPart4Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void evictChainsPart4CasePart4(T0 &usage, T1 &onH, T2 &onV, T3 &forEdges, T4 &id, T5 &amount, T6 &want, T7 &blockers) {
  {
    Usage &u = usage;
    forEdges(want.charges, [&](bool h, size_t e) {
      const int cap = h ? u.capH[e] : u.capV[e];
      const int now = h ? u.h[e] : u.v[e];
      if (now > cap) { // already over: its nets are overflowed, not blockers
        return;
      }
      if (now + amount <= cap) {
        return; // room for N here even with everyone staying
      }
      for (int b : (h ? onH : onV)[e]) {
        if (b != id && std::find(blockers.begin(), blockers.end(), b) == blockers.end()) {
          blockers.push_back(b);
        }
      }
    });
  }
}

// evictChainsPart4Case, part 5: the next statements of the test
template <class T0, class T1, class T2> void evictChainsPart4CasePart5(T0 &nets, T1 &bboxOf, T2 &blockers) {
  std::stable_sort(blockers.begin(), blockers.end(), [&](int a, int b) {
    return bboxOf(nets[static_cast<size_t>(a)]) > bboxOf(nets[static_cast<size_t>(b)]);
  });
}

// evictChainsPart4Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void evictChainsPart4CasePart6(T0 &g, T1 &usage, T2 &indexAdd, T3 &indexRemove, T4 &id, T5 &rn, T6 &want, T7 &undo) {
  undo.push_back({id, rn.charges, rn.segs});
  indexRemove(id);
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.charges = want.charges;
  rn.segs = want.segs;
  for (const ChargeRecord &c : rn.charges) {
    addCharge2D(g, usage, c);
  }
  indexAdd(id);
}

// evictChainsPart4Case, part 7: 4. keep the chain only if the total fell
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void evictChainsPart4CasePart7(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &nets, T6 &margin, T7 &maxBlockers, T8 &out, T9 &forEdges, T10 &indexAdd, T11 &indexRemove, T12 &wireOf, T13 &putBack, T14 &rn, T15 &tot0, T16 &wire0, T17 &blockers, T18 &undo, T19 &wireB, T20 &moved, T21 &triedB) {
  for (int b : blockers) {
    if (triedB >= maxBlockers) {
      break;
    }
    RoutedNet &bn = nets[static_cast<size_t>(b)];
    if (!netOverflowed(g, usage, bn)) {
      continue; // the edges it shared with N have room again
    }
    ++triedB;
    EvictChainsSaved s{b, bn.charges, bn.segs};
    const long long localBefore = overflowOverUnion(g, usage, s.charges, s.charges);
    const long long w0 = wireOf(bn.charges);
    indexRemove(b);
    const int savedMargin = bn.boxMargin;
    bn.boxMargin = margin;
    routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, bn);
    bn.boxMargin = savedMargin;
    indexAdd(b);
    if (overflowOverUnion(g, usage, s.charges, bn.charges) > localBefore) {
      putBack(s);
      continue;
    }
    undo.push_back(std::move(s));
    wireB += wireOf(bn.charges) - w0;
    ++moved;
  }
  out.blockersTried += triedB;
  // 4. keep the chain only if the total fell
  if (totalOverflow(g, usage) < tot0) {
    ++out.kept;
    out.blockersMoved += moved;
    out.wireAdded += wireOf(rn.charges) - wire0 + wireB;
  } else {
    out.movedInFailed += moved;
    bool cleared = true;
    forEdges(rn.charges, [&](bool h, size_t e) {
      cleared = cleared && (h ? usage.h[e] <= usage.capH[e] : usage.v[e] <= usage.capV[e]);
    });
    out.clearedButFailed += cleared;
    for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
      putBack(*it);
    }
  }
}
