// pd39_core02.h -- part 2 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 2467-3306 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// The exact rectilinear Steiner point for 3 terminals: the median of the
// three x-coordinates and the median of the three y-coordinates,
// independently -- a classical result (x and y are separable in
// Manhattan distance, so each axis's total span is minimized by its own
// median regardless of the other axis). A plain 3-element sort, not
// hand-branched comparisons, to keep this obviously correct.
inline int median3(int a, int b, int c) {
  int arr[3] = {a, b, c};
  std::sort(arr, arr + 3);
  return arr[1];
}

/// The result of a Steiner tree solver: the tree's points and edges.
struct SteinerResult {
  std::vector<Point> pts; ///< pts: the tree's points
  std::vector<std::pair<int, int>> edges; ///< the tree's edges, as pairs of indices into pts
};

/// Finds the Steiner point s, the median of a node and its two neighbours; false when joining all three there is no shorter.
inline bool shorterThroughMedian(const Point &p, const Point &a, const Point &b, Point &s) {
  s = Point{median3(p.x, a.x, b.x), median3(p.y, a.y, b.y)};
  if (s.x == p.x && s.y == p.y) {
    return false; // the median coincides with the node itself -- nothing to gain
  }
  return manhattan(p, s) + manhattan(a, s) + manhattan(b, s) < manhattan(p, a) + manhattan(p, b);
}

/// Per node of a tree: its neighbours, each with the edge's index (the adjacency).
inline std::vector<std::vector<std::pair<int, int>>> adjacencyOf(size_t n, const std::vector<std::pair<int, int>> &tree) {
  std::vector<std::vector<std::pair<int, int>>> adj(n);
  for (size_t e = 0; e < tree.size(); ++e) {
    adj[tree[e].first].push_back({tree[e].second, static_cast<int>(e)});
    adj[tree[e].second].push_back({tree[e].first, static_cast<int>(e)});
  }
  return adj;
}

// For every degree-2 node i (tree-neighbors a, b): compute the median
// Steiner point S. If S is a genuinely new point and connecting all
// three of {i, a, b} through S has strictly less total Manhattan span
// than the plain MST's own two edges (i,a) and (i,b), replace those two
// edges with three new ones through a newly-appended point S. Every
// other node (degree 1 leaves, degree >= 3 branch points, or a degree-2
// node whose edges were already consumed by an earlier transformation in
// this same pass) is left exactly as the plain MST already had it --
// processing happens in a fixed order (point index), so two *adjacent*
// degree-2 nodes are Steinerized greedily front-to-back, not jointly
// optimized (a disclosed, deliberate simplification, not a bug).
inline SteinerResult steinerizeTree(const std::vector<Point> &pts,
                              const std::vector<std::pair<int, int>> &mst) {
  SteinerResult result;
  result.pts = pts;
  const auto adj = adjacencyOf(pts.size(), mst);
  std::vector<bool> edgeConsumed(mst.size(), false);
  for (size_t i = 0; i < pts.size(); ++i) {
    if (adj[i].size() != 2) {
      continue; // only degree-2 nodes qualify -- see the function's own header
    }
    const auto [a, e0] = adj[i][0];
    const auto [b, e1] = adj[i][1];
    Point s;
    if (edgeConsumed[e0] || edgeConsumed[e1] || !shorterThroughMedian(pts[i], pts[a], pts[b], s)) {
      continue; // an earlier node claimed one of these edges, or not strictly better: leave the plain MST edges alone
    }
    edgeConsumed[e0] = edgeConsumed[e1] = true;
    const int sIdx = static_cast<int>(result.pts.size());
    result.pts.push_back(s);
    for (const int v : {static_cast<int>(i), a, b}) {
      result.edges.push_back({v, sIdx});
    }
  }
  for (size_t e = 0; e < mst.size(); ++e) {
    if (!edgeConsumed[e]) {
      result.edges.push_back(mst[e]);
    }
  }
  return result;
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: an exact rectilinear Steiner minimal tree
// (RSMT) via the classical Dreyfus-Wagner dynamic program over the Hanan
// grid. See the file header for the full derivation and the framing
// decision (why this, not literal FLUTE's own lookup tables). Applied to
// nets with unique terminal count in [3, FR4ROUTE_EXACT_MAX_PINS];
// steinerizeTree (above) remains the fallback for larger nets.
// ---------------------------------------------------------------------------

// Exact RSMT for a small terminal set `pts` (3 <= pts.size() <= ~8 in
// practice -- the DP is correct for any k, but cost is exponential in k).
// Returns the reconstructed tree, not just its cost: new Steiner points
// that don't coincide with an existing point get appended to result.pts,
// mirroring steinerizeTree's own append pattern.
// exactSteinerTree, part 1: the next statements of the test
template <class T0, class T1, class T2> void exactSteinerTreePart1(T0 &pts, T1 &k, T2 &verts) {
  verts.reserve(static_cast<size_t>(k) * static_cast<size_t>(k));
  for (const Point &px : pts) {
    for (const Point &py : pts) {
      verts.push_back({px.x, py.y});
    }
  }
}

/// The Steiner program's tables: per set of terminals (a bit mask) and meeting vertex.
struct SteinerTables {
  std::vector<std::vector<long long>> &dp;    ///< dp: the least cost of a tree that joins the set at the vertex
  std::vector<std::vector<int>> &parentSub;   ///< the parent subset: the half the set was split into there, or -1
  std::vector<std::vector<int>> &relayFrom;   ///< the vertex the meeting point moved from, or -1
};

/// Merge: splits the mask's terminals into two nonempty parts that both reach the same meeting point v, for every v.
inline void mergeSteinerParts(SteinerTables &t, int mask, long long kInf) {
  for (size_t v = 0; v < t.dp[mask].size(); ++v) {
    long long best = kInf;
    int bestSub = -1;
    for (int sub = (mask - 1) & mask; sub > 0; sub = (sub - 1) & mask) {
      const int comp = mask ^ sub;
      if (sub > comp) {
        continue; // process each unordered split once
      }
      const long long cand = t.dp[sub][v] + t.dp[comp][v];
      if (cand < best) {
        best = cand;
        bestSub = sub;
      }
    }
    t.dp[mask][v] = best;
    t.parentSub[mask][v] = bestSub;
  }
}

/// The cheapest vertex not done yet, the first of equals; -1 when all are done.
inline int cheapestOpenVertex(const std::vector<long long> &cost, const std::vector<bool> &done) {
  int u = -1;
  for (int v = 0; v < static_cast<int>(cost.size()); ++v) {
    if (!done[v] && (u < 0 || cost[v] < cost[u])) {
      u = v;
    }
  }
  return u;
}

/// Relax: lets a cheaper nearby vertex take over as the meeting point -- a plain O(V^2) array Dijkstra over the complete
/// Hanan-vertex graph, seeded with the merge step's own costs. V stays small (<= 64 at the default 8-pin cap), so no heap is needed.
template <class Dist>
void relaxMeetingPoint(std::vector<long long> &cost, std::vector<int> &from, const std::vector<Point> &verts, const Dist &dist,
                       long long kInf) {
  const int V = static_cast<int>(verts.size());
  std::vector<bool> done(V, false);
  for (int iter = 0; iter < V; ++iter) {
    const int u = cheapestOpenVertex(cost, done);
    if (u < 0 || cost[u] >= kInf) {
      break;
    }
    done[u] = true;
    for (int v = 0; v < V; ++v) {
      const long long cand = cost[u] + dist(verts[u], verts[v]);
      if (!done[v] && cand < cost[v]) {
        cost[v] = cand;
        from[v] = u;
      }
    }
  }
}

/// exactSteinerTree: fills the tables for every set of the terminals, small sets first.
template <class Dist>
void solveSteinerSets(SteinerTables t, const std::vector<Point> &pts, const std::vector<Point> &verts, const Dist &dist, long long kInf) {
  for (size_t i = 0; i < pts.size(); ++i) {
    for (size_t v = 0; v < verts.size(); ++v) {
      t.dp[size_t(1) << i][v] = dist(pts[i], verts[v]);
    }
    // No relax pass for singletons: a direct Manhattan edge from a lone
    // terminal to v is already optimal -- no intermediate hop can beat it.
  }
  for (int mask = 3; mask < static_cast<int>(t.dp.size()); ++mask) {
    if ((mask & (mask - 1)) != 0) { // more than one terminal
      mergeSteinerParts(t, mask, kInf);
      relaxMeetingPoint(t.dp[mask], t.relayFrom[mask], verts, dist, kInf);
    }
  }
}

/// Rebuilds the cheapest tree from the program's tables; a vertex becomes a point of the result when an edge first needs it.
struct SteinerRebuild {
  const std::vector<Point> &pts;   ///< pts: the terminals
  const std::vector<Point> &verts; ///< verts: the meeting vertices
  const SteinerTables &t;          ///< the tables (t)
  SteinerResult result = {};       ///< the result

  /// The index of point p in the result, where it is added when new.
  int pointIndexOf(const Point &p) {
    for (size_t i = 0; i < result.pts.size(); ++i) {
      if (result.pts[i].x == p.x && result.pts[i].y == p.y) {
        return static_cast<int>(i);
      }
    }
    result.pts.push_back(p);
    return static_cast<int>(result.pts.size()) - 1;
  }
  /// Joins two points, unless they are one.
  void join(int from, int to) {
    if (from != to) {
      result.edges.push_back({from, to});
    }
  }
  /// Builds the tree that joins mask's terminals at vertex v.
  void build(int mask, int v) {
    if (const int u = t.relayFrom[mask][v]; u >= 0) {
      const int vi = pointIndexOf(verts[v]);
      join(pointIndexOf(verts[u]), vi);
      build(mask, u);
      return;
    }
    if ((mask & (mask - 1)) == 0) {
      int i = 0;
      while (!((mask >> i) & 1)) {
        ++i;
      }
      const int ti = pointIndexOf(pts[i]);
      join(ti, pointIndexOf(verts[v]));
      return;
    }
    const int part = t.parentSub[mask][v];
    build(part, v);
    build(mask ^ part, v);
  }
};

inline SteinerResult exactSteinerTree(const std::vector<Point> &pts) {
  int k = static_cast<int>(pts.size());
  std::vector<Point> verts;
  exactSteinerTreePart1(pts, k, verts);
  int V = static_cast<int>(verts.size());
  auto dist = [](const Point &a, const Point &b) {
    return std::abs(a.x - b.x) + std::abs(a.y - b.y);
  };
  int numMasks = 1 << k;
  const long long kInf = std::numeric_limits<long long>::max() / 4;
  std::vector<std::vector<long long>> dp(numMasks, std::vector<long long>(V, kInf));
  std::vector<std::vector<int>> parentSub(numMasks, std::vector<int>(V, -1));
  std::vector<std::vector<int>> relayFrom(numMasks, std::vector<int>(V, -1));
  const SteinerTables tables{dp, parentSub, relayFrom};
  solveSteinerSets(tables, pts, verts, dist, kInf);
  const std::vector<long long> &full = dp[numMasks - 1]; // every terminal joined
  const int bestV = static_cast<int>(std::min_element(full.begin(), full.end()) - full.begin());
  SteinerRebuild rebuild{pts, verts, tables};
  rebuild.result.pts = pts;
  rebuild.build(numMasks - 1, bestV);
  return std::move(rebuild.result);
}

/// pd35route (memory, Part 113): 16-bit fields (were int). A route keeps a
/// Seg and a ChargeRecord per tile edge -- ~320M of each on
/// mempool_cluster_ranking, 15.3 GB at 48 bytes a pair -- and every tile
/// coordinate, layer and charge amount here fits 16 bits (checkSegRange
/// refuses a design where one would not). The int constructors keep every
/// existing brace initialisation working; arithmetic promotes to int.
struct Seg {
  int16_t x1, y1, l1, x2, y2, l2; ///< its two ends (x1, y1, l1) and (x2, y2, l2): column, row, layer
  /// An empty segment (seg).
  Seg() = default;
  /// The segment (seg) between two ends.
  Seg(int ax1, int ay1, int al1, int ax2, int ay2, int al2)
      : x1(static_cast<int16_t>(ax1)), y1(static_cast<int16_t>(ay1)), l1(static_cast<int16_t>(al1)),
        x2(static_cast<int16_t>(ax2)), y2(static_cast<int16_t>(ay2)), l2(static_cast<int16_t>(al2)) {}
};
/// What one straight run of a route charges: the amount, on every edge from a to b.
struct ChargeRecord {
  bool horizontal; ///< whether the run is horizontal
  /// pd38route: the byte the compiler would leave as padding after the bool,
  /// named and always zero, so a record has no uninitialised bytes (NetSpill
  /// writes records whole; Valgrind flagged the padding). Same size and layout.
  uint8_t pad = 0;
  int16_t cross, a, b, layer, amount; ///< the row (column) it crosses at, its ends a and b, its layer, and the amount charged per edge
  /// An empty charge record.
  ChargeRecord() = default;
  /// The charge record of one run.
  ChargeRecord(bool h, int c, int aa, int bb, int l, int am)
      : horizontal(h), cross(static_cast<int16_t>(c)), a(static_cast<int16_t>(aa)), b(static_cast<int16_t>(bb)),
        layer(static_cast<int16_t>(l)), amount(static_cast<int16_t>(am)) {}
};
static_assert(sizeof(ChargeRecord) == 12, "ChargeRecord: a bool, a zero byte and five int16 -- no hidden padding");

// Fails loudly on a design whose tile coordinates, layers or per-net charge
// amounts (width + spacing) would not fit Seg's and ChargeRecord's 16 bits.
inline void checkSegRange(const Design &d) {
  const int lim = 32767;
  bool ok = d.grid.nx <= lim && d.grid.ny <= lim && d.grid.nLayers <= lim;
  int maxSpacing = 0;
  for (int sp : d.grid.minSpacing) {
    maxSpacing = std::max(maxSpacing, sp);
  }
  for (const Net &n : d.nets) {
    ok = ok && static_cast<long long>(n.minWidth) + maxSpacing <= lim;
  }
  if (!ok) {
    fail("design too large for 16-bit route records (grid, layers or width + spacing above 32767)");
  }
}

/// Adds a charge record back onto the 2D usage (the inverse of undoCharge); defined below.
void addCharge2D(const RoutingGrid &g, Usage &u, const ChargeRecord &c); // adds one charge record (2D); defined below
inline void undoCharge(const RoutingGrid &g, Usage &u, const ChargeRecord &c) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      u.h[g.hIndex(x, c.cross, c.layer)] -= c.amount;
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      u.v[g.vIndex(c.cross, y, c.layer)] -= c.amount;
    }
  }
}

inline void reconcile(std::vector<int> &nodeLayer, int idx, int layer, Point at,
               std::vector<Seg> &out) {
  if (nodeLayer[idx] == -1) {
    nodeLayer[idx] = layer;
  } else if (nodeLayer[idx] != layer) {
    out.push_back({at.x, at.y, nodeLayer[idx], at.x, at.y, layer});
    nodeLayer[idx] = layer;
  }
}

/// A net with its current route.
struct RoutedNet {
  const Net *net = nullptr; ///< the net routed
  std::vector<Point> pts; ///< pts: the distinct pin tiles
  std::vector<std::pair<int, int>> mst; ///< mst: the tree's topology, as pairs of indices into pts
  std::vector<Seg> segs; ///< segs: the route's segments
  std::vector<ChargeRecord> charges; ///< the charges the route put on the usage
  bool giant = false; ///< whether it is a giant net, above the pin limit
  /// Escalated: once true, this net is always routed by the Dijkstra tier from here on
  /// -- see the file header for why there's no reason to downgrade back.
  bool escalated = false;
  /// This file's own mechanism: the slow tier's search-box margin for this
  /// net, in tiles. -1 means "not set" -- the searches then fall back to
  /// VROUTE_MAX_MARGIN exactly as nv4route does (BoxMode::Fixed).
  int boxMargin = -1;
};

/// pd39route (Part 131): per-net routing time, for the difficulty analysis
/// (PD39ROUTE_NET_TIMES=<file>; off by default, routes unchanged). Each
/// stage's per-net work runs inside a NetClock, which adds its wall time to
/// that net's total in one of four kinds; a NetClock inside another on the
/// same thread counts nothing (the outer one already does). The pattern
/// stage's batched round-0 solve is split evenly over its batch's pieces.
/// The file: "GRNT1\n", uint64 net count, then per net (the input's order)
/// four float seconds: pattern, maze search, layer assignment, 3D passes.
enum NetTimeKind { kNtPattern = 0, kNtMaze = 1, kNtLayer = 2, kNt3D = 3 };
const Net *gNetBase = nullptr;
std::vector<std::array<float, 4>> gNetTime;
thread_local int tNetClockDepth = 0;
inline void addNetTime(const Net *net, int kind, double secs) {
  if (gNetTime.empty() || !net) {
    return;
  }
  size_t k = static_cast<size_t>(net - gNetBase);
  if (k < gNetTime.size()) {
    gNetTime[k][static_cast<size_t>(kind)] += static_cast<float>(secs);
  }
}
// Part 133: the calling thread's CPU time, seconds. The clock was
// steady_clock (elapsed time) until Part 133, which counted time a thread
// spent waiting for a core and time the Mac slept: per-net totals came to
// 97-1530% of the run's CPU time on the 2008 designs.
inline double threadCpuSeconds() {
  timespec ts{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
  return static_cast<double>(ts.tv_sec) + 1e-9 * static_cast<double>(ts.tv_nsec);
}
/// Times the work on one net, from construction to destruction (PD39ROUTE_NET_TIMES).
struct NetClock {
  const Net *net = nullptr; ///< the net timed
  int kind = 0; ///< the kind of work
  bool counted = false, outer = false; ///< whether it is counted, and whether it is the outer clock of this thread
  double t0 = 0; ///< the start time (t0), in seconds of thread time
  /// Starts the net clock.
  NetClock(const Net *n, int k) : net(n), kind(k) {
    if (gNetTime.empty() || !n) {
      return;
    }
    counted = true;
    outer = tNetClockDepth++ == 0;
    if (outer) {
      t0 = threadCpuSeconds();
    }
  }
  /// Stops the net clock and adds the time to the net.
  ~NetClock() {
    if (!counted) {
      return;
    }
    --tNetClockDepth;
    if (outer) {
      addNetTime(net, kind, threadCpuSeconds() - t0);
    }
  }
  NetClock(const NetClock &) = delete;
  NetClock &operator=(const NetClock &) = delete;
};

/// This file's own mechanism: how the slow tier's search-box margin is
/// chosen. Fixed reproduces nv4route (VROUTE_MAX_MARGIN for every search).
/// Round mirrors NTHU-Route 2.0's main stage: every net's margin in slow
/// round k is init + k*grow. PerNet widens only the nets that stay
/// overflowed: a net starts at init and grows by grow after each round it
/// is still overflowed. Both non-Fixed modes clamp at cap.
/// pd35route (memory): a delta snapshot of a vector of routed nets. Instead
/// of copying every net at a "best state so far" point, it keeps the
/// original of each net only when that net is first modified after the
/// point -- the state at the point is the current nets with those originals
/// put back. Callers must save(i) before *any* change to nets[i] (route,
/// charges, flags, margin). mark() makes the current state the snapshot;
/// restore() returns nets to it exactly. Memory scales with the nets a
/// stage actually changes, not with the design (Part 110).
struct NetDelta {
  std::unordered_map<size_t, RoutedNet> orig; ///< the original routes (orig), by net index
  /// Saves net i's route, once.
  void save(const std::vector<RoutedNet> &nets, size_t i) {
    if (orig.find(i) == orig.end()) {
      orig.emplace(i, nets[i]);
    }
  }
  /// Saves every net's route.
  void saveAll(const std::vector<RoutedNet> &nets) {
    for (size_t i = 0; i < nets.size(); ++i) {
      save(nets, i);
    }
  }
  /// Marks the present state as the best: forgets the saved routes.
  void mark() { orig.clear(); }
  /// Restores the saved routes.
  void restore(std::vector<RoutedNet> &nets) {
    for (auto &kv : orig) {
      nets[kv.first] = std::move(kv.second);
    }
    orig.clear();
  }
};

/// How the search box's margin grows: not at all, with the round, or per net (box mode).
enum class BoxMode { Fixed, Round, PerNet };

/// How the box growth goes: margins in tiles.
struct BoxGrowth {
  BoxMode mode = BoxMode::Fixed; ///< the growth mode
  int init = 24; ///< the margin at the start (init)
  int grow = 4; ///< the tiles it may grow by at a time
  int cap = 160; ///< the cap: the largest margin
};

inline int boxMarginForRound(const BoxGrowth &box, int round) {
  long long m = static_cast<long long>(box.init) + static_cast<long long>(round) * box.grow;
  return static_cast<int>(std::min<long long>(box.cap, m));
}

inline int grownBoxMargin(const BoxGrowth &box, int current) {
  long long m = static_cast<long long>(current) + box.grow;
  return static_cast<int>(std::min<long long>(box.cap, m));
}

// Phase B, before a net's slow-tier search: Fixed leaves boxMargin at -1
// (nv4route's VROUTE_MAX_MARGIN); Round sets it from the round index for
// every net alike; PerNet sets init the first time and otherwise keeps
// whatever growBoxMarginIfStillOverflowed left it at.
inline void assignBoxMarginForSearch(const BoxGrowth &box, int round, RoutedNet &rn) {
  if (box.mode == BoxMode::Round) {
    rn.boxMargin = boxMarginForRound(box, round);
  } else if (box.mode == BoxMode::PerNet && rn.boxMargin < 1) {
    rn.boxMargin = box.init;
  }
}

// Phase B, after a net's supervised reroute (PerNet only): widen the box
// for next round if the net is still overflowed; leave it alone otherwise.
inline void growBoxMarginIfStillOverflowed(const BoxGrowth &box, bool stillOverflowed, RoutedNet &rn) {
  if (box.mode == BoxMode::PerNet && stillOverflowed) {
    rn.boxMargin = grownBoxMargin(box, rn.boxMargin);
  }
}

/// Reads the box growth's mode, fixed, round or pernet; an unset one keeps the default.
inline bool parseBoxMode(const char *mode, BoxMode &out, std::string &err) {
  const std::string m(mode ? mode : "");
  if (m == "fixed") {
    out = BoxMode::Fixed;
  } else if (m == "round") {
    out = BoxMode::Round;
  } else if (m == "pernet") {
    out = BoxMode::PerNet;
  } else if (mode) {
    err = "NV11ROUTE_BOX_MODE must be fixed, round, or pernet (got '" + m + "')";
    return false;
  }
  return true;
}

/// Reads one whole number of the box growth's settings; an unset one keeps v.
inline bool parseBoxInt(const char *s, const char *name, int &v, std::string &err) {
  if (!s) {
    return true;
  }
  char *end = nullptr;
  long x = std::strtol(s, &end, 10);
  if (end == s || *end != '\0' || x < INT_MIN || x > INT_MAX) {
    err = std::string(name) + " must be an integer (got '" + s + "')";
    return false;
  }
  v = static_cast<int>(x);
  return true;
}

// Parses NV11ROUTE_BOX_{MODE,INIT,GROW,CAP} (any may be null = default).
// Returns false with a message in *err on invalid input rather than
// silently clamping: an unintended margin quietly changes routing quality
// and runtime, the "wrong code still runs" failure this project guards
// against. Rules: mode is fixed|round|pernet; init >= 1; grow >= 0;
// cap >= init. Non-numeric or trailing-garbage numbers are rejected.
inline bool parseBoxGrowth(const char *mode, const char *init, const char *grow, const char *cap,
                    BoxGrowth &out, std::string &err) {
  BoxGrowth b;
  if (!parseBoxMode(mode, b.mode, err) || !parseBoxInt(init, "NV11ROUTE_BOX_INIT", b.init, err) ||
      !parseBoxInt(grow, "NV11ROUTE_BOX_GROW", b.grow, err) || !parseBoxInt(cap, "NV11ROUTE_BOX_CAP", b.cap, err)) {
    return false;
  }
  if (b.init < 1) {
    err = "NV11ROUTE_BOX_INIT must be >= 1 (got " + std::to_string(b.init) + ")";
    return false;
  }
  if (b.grow < 0) {
    err = "NV11ROUTE_BOX_GROW must be >= 0 (got " + std::to_string(b.grow) + ")";
    return false;
  }
  if (b.cap < b.init) {
    err = "NV11ROUTE_BOX_CAP (" + std::to_string(b.cap) + ") must be >= NV11ROUTE_BOX_INIT (" +
          std::to_string(b.init) + ")";
    return false;
  }
  out = b;
  return true;
}

/// pd2route's own mechanism: what the slow tier does with a reroute that
/// made its local overflow worse. kRevert (default) is the inherited
/// supervision rule: undo it. kKeep is NTHU-Route 2.0's rule: keep every new
/// route and let history pricing move nets off over later rounds.
enum class AcceptMode { kRevert, kKeep };

/// Part 147: annealed acceptance (PD39ROUTE_REFINE_ANNEAL). While `on` (set by refine2D on its own thread
/// only), a reroute that adds dl > 0 units of local overflow is kept with probability exp(-dl / T) instead of
/// always reverted; the draws come from a seeded splitmix64 stream, so a run is reproducible.
struct AnnealState {
  bool on = false; ///< whether annealing is on
  double T = 0; ///< the temperature, in units of overflow
  uint64_t rng = 0; ///< the state of the random stream (rng)
  long long worse = 0, kept = 0; ///< worse reroutes seen, and kept, since the last reset
};
thread_local AnnealState gAnneal;

inline double annealUniform(uint64_t &state) { // splitmix64 -> [0, 1)
  uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  z ^= z >> 31;
  return static_cast<double>(z >> 11) * (1.0 / 9007199254740992.0);
}

inline bool revertReroute(AcceptMode mode, long long localBefore, long long localAfter) {
  if (mode != AcceptMode::kRevert || localAfter <= localBefore) {
    return false;
  }
  if (gAnneal.on && gAnneal.T > 0) {
    ++gAnneal.worse;
    const double dl = static_cast<double>(localAfter - localBefore);
    if (annealUniform(gAnneal.rng) < detmath::exp(-dl / gAnneal.T)) {
      ++gAnneal.kept;
      return false;
    }
  }
  return true;
}

// Parses PD2ROUTE_ACCEPT (revert | keep; unset = revert). Fails loudly on
// anything else.
inline bool parseAcceptMode(const char *v, AcceptMode &out, std::string &err) {
  out = v ? out : AcceptMode::kRevert;
  return parseWord<AcceptMode>(v, "PD2ROUTE_ACCEPT", {"revert", AcceptMode::kRevert}, {"keep", AcceptMode::kKeep}, out, err);
}

#include "fast_tier_shared.h"

inline LayerChoice bestHLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int y, int a, int b, int width) {
  return cheapestLayer(g, layers, a, b, width, [&](int x, int l, int amount) { return wireCostH(pr, g.hIndex(x, y, l), amount); });
}
inline LayerChoice bestVLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int x, int a, int b, int width) {
  return cheapestLayer(g, layers, a, b, width, [&](int y, int l, int amount) { return wireCostV(pr, g.vIndex(x, y, l), amount); });
}

/// A priced candidate: its cost and the layers behind it.
struct Priced {
  double cost; ///< the candidate's cost
  std::vector<int> legLayer; ///< the layer of each leg
};

inline Priced priceCandidate(const RoutingGrid &g, const Prices &pr, const LayerPlan &lp,
                       const Candidate &cand, int width) {
  Priced p;
  p.cost = 0;
  int prevLayer = -1;
  for (const Leg &leg : cand) {
    LayerChoice lc = leg.horizontal
                          ? bestHLayer(g, pr, lp.hLayers, leg.cross, leg.a, leg.b, width)
                          : bestVLayer(g, pr, lp.vLayers, leg.cross, leg.a, leg.b, width);
    p.cost += lc.cost;
    if (prevLayer != -1 && prevLayer != lc.layer) {
      p.cost += 1.0;
    }
    prevLayer = lc.layer;
    p.legLayer.push_back(lc.layer);
  }
  return p;
}

inline EdgeResult commitCandidate(const Candidate &cand, const std::vector<int> &legLayer,
                            const RoutingGrid &g, Usage &u, int width, std::vector<Seg> &segs,
                            std::vector<ChargeRecord> &charges) {
  return layCandidate(cand, legLayer, g, width, segs, [&](const Leg &leg, int l, int amount) {
    charges.push_back({leg.horizontal, leg.cross, leg.a, leg.b, l, amount});
    for (int i = leg.a; i < leg.b; ++i) {
      (leg.horizontal ? u.h[g.hIndex(i, leg.cross, l)] : u.v[g.vIndex(leg.cross, i, l)]) += amount;
    }
  });
}

inline void negotiateWire(const RoutingGrid &g, Prices &pr, const Usage &u, const ChargeRecord &c,
                    double epsilon, double threshold) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      size_t i = g.hIndex(x, c.cross, c.layer);
      if (u.capH[i] <= 0) {
        pr.h[i] = kForbiddenPrice;
      } else {
        // Clamped at kForbiddenPrice, the same finite deterrent a
        // hard-blocked edge already gets: ported from mroute.cpp, where an
        // edge under sustained deep overflow for enough rounds was found to
        // compound std::exp(...) past DBL_MAX to literal infinity. inf is
        // never "<" a search's own infinity sentinel, so the slow tier's
        // Dijkstra can't relax that edge at all -- and if every alternative
        // is in the same state, the search reports no path on a grid that
        // is in fact still connected. See mroute.cpp's negotiateWire
        // comment and testPriceClampPreventsInfinity for the full story;
        // the bug is in the shared price-update pattern, not anything
        // mroute-specific, so it applies here too even though the fast
        // tier's own routeNetFast doesn't route by real search.
        pr.h[i] = std::min(kForbiddenPrice, pr.h[i] * detmath::exp(epsilon * priceExponentTerm(u.h[i], u.capH[i], threshold)));
      }
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      size_t i = g.vIndex(c.cross, y, c.layer);
      if (u.capV[i] <= 0) {
        pr.v[i] = kForbiddenPrice;
      } else {
        pr.v[i] = std::min(kForbiddenPrice, pr.v[i] * detmath::exp(epsilon * priceExponentTerm(u.v[i], u.capV[i], threshold)));
      }
    }
  }
}

/// The cheapest of the candidate paths, the first of equals; best gets its price.
template <class Candidates>
size_t cheapestCandidate(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp, const Candidates &candidates, int width, Priced &best) {
  size_t bestIdx = 0;
  best = priceCandidate(g, prices, lp, candidates[0], width);
  for (size_t i = 1; i < candidates.size(); ++i) {
    Priced pr = priceCandidate(g, prices, lp, candidates[i], width);
    if (pr.cost < best.cost) {
      best = std::move(pr);
      bestIdx = i;
    }
  }
  return bestIdx;
}

/// Stacks vias from each pin's layer to its node's wire; nodeLayer holds the layer each node has.
inline void stackPinLayers(RoutedNet &rn, std::vector<int> &nodeLayer) {
  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

// Routes one net with the fast tier: same shape as nproute's routeNet.
inline void routeNetFast(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                   double epsilon, double threshold, RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
  std::vector<int> nodeLayer(rn.pts.size(), -1);
  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    auto candidates = generateCandidates(p1, p2);
    Priced bestPriced;
    const size_t bestIdx = cheapestCandidate(g, prices, lp, candidates, rn.net->minWidth, bestPriced);
    size_t chargesBefore = rn.charges.size();
    EdgeResult r = commitCandidate(candidates[bestIdx], bestPriced.legLayer, g, usage,
                                    rn.net->minWidth, rn.segs, rn.charges);
    for (size_t i = chargesBefore; i < rn.charges.size(); ++i) {
      negotiateWire(g, prices, usage, rn.charges[i], epsilon, threshold);
    }
    reconcile(nodeLayer, e.first, r.layerAtP1, p1, rn.segs);
    reconcile(nodeLayer, e.second, r.layerAtP2, p2, rn.segs);
  }
  stackPinLayers(rn, nodeLayer);
}

// ---------------------------------------------------------------------------
// Slow tier: mroute's bounded Dijkstra, verbatim (including the margin cap
// and A* fixes that brought it from 105s to 20s per round on adaptec1).
// ---------------------------------------------------------------------------
