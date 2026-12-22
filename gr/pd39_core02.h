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
int median3(int a, int b, int c) {
  int arr[3] = {a, b, c};
  std::sort(arr, arr + 3);
  return arr[1];
}

struct SteinerResult {
  std::vector<Point> pts;
  std::vector<std::pair<int, int>> edges;
};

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
SteinerResult steinerizeTree(const std::vector<Point> &pts,
                              const std::vector<std::pair<int, int>> &mst) {
  SteinerResult result;
  result.pts = pts;
  size_t n = pts.size();

  std::vector<std::vector<std::pair<int, int>>> adj(n); // node -> (neighbor, edge index)
  for (size_t e = 0; e < mst.size(); ++e) {
    int a = mst[e].first, b = mst[e].second;
    adj[a].push_back({b, static_cast<int>(e)});
    adj[b].push_back({a, static_cast<int>(e)});
  }

  std::vector<bool> edgeConsumed(mst.size(), false);
  std::vector<std::pair<int, int>> outEdges;

  for (size_t i = 0; i < n; ++i) {
    if (adj[i].size() != 2) {
      continue; // only degree-2 nodes qualify -- see the function's own header
    }
    int e0 = adj[i][0].second, e1 = adj[i][1].second;
    if (edgeConsumed[e0] || edgeConsumed[e1]) {
      continue; // an earlier node's transformation already claimed one of these edges
    }
    int a = adj[i][0].first, b = adj[i][1].first;
    Point pi = pts[i], pa = pts[a], pb = pts[b];
    Point s{median3(pi.x, pa.x, pb.x), median3(pi.y, pa.y, pb.y)};
    if (s.x == pi.x && s.y == pi.y) {
      continue; // the median coincides with the node itself -- nothing to gain
    }
    int before = manhattan(pi, pa) + manhattan(pi, pb);
    int after = manhattan(pi, s) + manhattan(pa, s) + manhattan(pb, s);
    if (after >= before) {
      continue; // not strictly better -- leave the plain MST edges alone
    }

    edgeConsumed[e0] = true;
    edgeConsumed[e1] = true;
    int sIdx = static_cast<int>(result.pts.size());
    result.pts.push_back(s);
    outEdges.push_back({static_cast<int>(i), sIdx});
    outEdges.push_back({a, sIdx});
    outEdges.push_back({b, sIdx});
  }

  for (size_t e = 0; e < mst.size(); ++e) {
    if (!edgeConsumed[e]) {
      outEdges.push_back(mst[e]);
    }
  }

  result.edges = std::move(outEdges);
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

// exactSteinerTree, part 2: No relax pass for singletons: a direct Manhattan edge from a lone
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void exactSteinerTreePart2(T0 &pts, T1 &k, T2 &verts, T3 &V, T4 &dist, T5 &numMasks, T6 &kInf, T7 &dp, T8 &parentSub, T9 &relayFrom) {
  for (int i = 0; i < k; ++i) {
    int mask = 1 << i;
    for (int v = 0; v < V; ++v) {
      dp[mask][v] = dist(pts[i], verts[v]);
    }
    // No relax pass for singletons: a direct Manhattan edge from a lone
    // terminal to v is already optimal -- no intermediate hop can beat it.
  }

  for (int mask = 3; mask < numMasks; ++mask) {
    if ((mask & (mask - 1)) == 0) {
      continue; // singleton -- already seeded above
    }

    // Merge: split mask's terminals into two nonempty parts that both
    // reach the same meeting point v.
    for (int v = 0; v < V; ++v) {
      long long best = kInf;
      int bestSub = -1;
      for (int sub = (mask - 1) & mask; sub > 0; sub = (sub - 1) & mask) {
        int comp = mask ^ sub;
        if (sub > comp) {
          continue; // process each unordered split once
        }
        long long cand = dp[sub][v] + dp[comp][v];
        if (cand < best) {
          best = cand;
          bestSub = sub;
        }
      }
      dp[mask][v] = best;
      parentSub[mask][v] = bestSub;
    }

    // Relax: let a cheaper nearby vertex take over as the meeting point --
    // a plain O(V^2) array Dijkstra over the complete Hanan-vertex graph,
    // seeded with the merge step's own dp[mask][*] values. V stays small
    // (<= 64 at the default 8-pin cap), so no heap is needed.
    std::vector<bool> done(V, false);
    for (int iter = 0; iter < V; ++iter) {
      int u = -1;
      for (int v = 0; v < V; ++v) {
        if (!done[v] && (u < 0 || dp[mask][v] < dp[mask][u])) {
          u = v;
        }
      }
      if (u < 0 || dp[mask][u] >= kInf) {
        break;
      }
      done[u] = true;
      for (int v = 0; v < V; ++v) {
        if (done[v]) {
          continue;
        }
        long long cand = dp[mask][u] + dist(verts[u], verts[v]);
        if (cand < dp[mask][v]) {
          dp[mask][v] = cand;
          relayFrom[mask][v] = u;
        }
      }
    }
  }
}

// exactSteinerTree, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void exactSteinerTreePart3(T0 &V, T1 &dp, T2 &fullMask, T3 &bestV) {
  for (int v = 1; v < V; ++v) {
    if (dp[fullMask][v] < dp[fullMask][bestV]) {
      bestV = v;
    }
  }
}

// exactSteinerTree, part 4: the next statements of the test
template <class T0, class T1> void exactSteinerTreePart4(T0 &pts, T1 &result) {
  result.pts = pts;
}

// exactSteinerTree, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void exactSteinerTreePart5(T0 &fullMask, T1 &bestV, T2 &result, T3 &edges, T4 &build) {
  build(fullMask, bestV);

  result.edges = std::move(edges);
}

SteinerResult exactSteinerTree(const std::vector<Point> &pts) {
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
  exactSteinerTreePart2(pts, k, verts, V, dist, numMasks, kInf, dp, parentSub, relayFrom);
  int fullMask = numMasks - 1;
  int bestV = 0;
  exactSteinerTreePart3(V, dp, fullMask, bestV);
  SteinerResult result;
  exactSteinerTreePart4(pts, result);
  std::vector<std::pair<int, int>> edges;
  auto pointIndexOf = [&](const Point &p) -> int {
    for (size_t i = 0; i < result.pts.size(); ++i) {
      if (result.pts[i].x == p.x && result.pts[i].y == p.y) {
        return static_cast<int>(i);
      }
    }
    result.pts.push_back(p);
    return static_cast<int>(result.pts.size()) - 1;
  };
  std::function<void(int, int)> build = [&](int mask, int v) {
    if (relayFrom[mask][v] >= 0) {
      int u = relayFrom[mask][v];
      int vi = pointIndexOf(verts[v]);
      int ui = pointIndexOf(verts[u]);
      if (vi != ui) {
        edges.push_back({ui, vi});
      }
      build(mask, u);
      return;
    }
    if ((mask & (mask - 1)) == 0) {
      int i = 0;
      while (!((mask >> i) & 1)) {
        ++i;
      }
      int ti = pointIndexOf(pts[i]);
      int vi = pointIndexOf(verts[v]);
      if (ti != vi) {
        edges.push_back({ti, vi});
      }
      return;
    }
    int sub = parentSub[mask][v];
    build(sub, v);
    build(mask ^ sub, v);
  };
  exactSteinerTreePart5(fullMask, bestV, result, edges, build);
  return result;
}

// pd35route (memory, Part 113): 16-bit fields (were int). A route keeps a
// Seg and a ChargeRecord per tile edge -- ~320M of each on
// mempool_cluster_ranking, 15.3 GB at 48 bytes a pair -- and every tile
// coordinate, layer and charge amount here fits 16 bits (checkSegRange
// refuses a design where one would not). The int constructors keep every
// existing brace initialisation working; arithmetic promotes to int.
struct Seg {
  int16_t x1, y1, l1, x2, y2, l2;
  Seg() = default;
  Seg(int ax1, int ay1, int al1, int ax2, int ay2, int al2)
      : x1(static_cast<int16_t>(ax1)), y1(static_cast<int16_t>(ay1)), l1(static_cast<int16_t>(al1)),
        x2(static_cast<int16_t>(ax2)), y2(static_cast<int16_t>(ay2)), l2(static_cast<int16_t>(al2)) {}
};
struct ChargeRecord {
  bool horizontal;
  // pd38route: the byte the compiler would leave as padding after the bool,
  // named and always zero, so a record has no uninitialised bytes (NetSpill
  // writes records whole; Valgrind flagged the padding). Same size and layout.
  uint8_t pad = 0;
  int16_t cross, a, b, layer, amount;
  ChargeRecord() = default;
  ChargeRecord(bool h, int c, int aa, int bb, int l, int am)
      : horizontal(h), cross(static_cast<int16_t>(c)), a(static_cast<int16_t>(aa)), b(static_cast<int16_t>(bb)),
        layer(static_cast<int16_t>(l)), amount(static_cast<int16_t>(am)) {}
};
static_assert(sizeof(ChargeRecord) == 12, "ChargeRecord: a bool, a zero byte and five int16 -- no hidden padding");

// Fails loudly on a design whose tile coordinates, layers or per-net charge
// amounts (width + spacing) would not fit Seg's and ChargeRecord's 16 bits.
void checkSegRange(const Design &d) {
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
void addCharge2D(const RoutingGrid &g, Usage &u, const ChargeRecord &c); // defined below
void undoCharge(const RoutingGrid &g, Usage &u, const ChargeRecord &c) {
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

void reconcile(std::vector<int> &nodeLayer, int idx, int layer, Point at,
               std::vector<Seg> &out) {
  if (nodeLayer[idx] == -1) {
    nodeLayer[idx] = layer;
  } else if (nodeLayer[idx] != layer) {
    out.push_back({at.x, at.y, nodeLayer[idx], at.x, at.y, layer});
    nodeLayer[idx] = layer;
  }
}

struct RoutedNet {
  const Net *net = nullptr;
  std::vector<Point> pts;
  std::vector<std::pair<int, int>> mst;
  std::vector<Seg> segs;
  std::vector<ChargeRecord> charges;
  bool giant = false;
  // Once true, this net is always routed by the Dijkstra tier from here on
  // -- see the file header for why there's no reason to downgrade back.
  bool escalated = false;
  // This file's own mechanism: the slow tier's search-box margin for this
  // net, in tiles. -1 means "not set" -- the searches then fall back to
  // VROUTE_MAX_MARGIN exactly as nv4route does (BoxMode::Fixed).
  int boxMargin = -1;
};

// pd39route (Part 131): per-net routing time, for the difficulty analysis
// (PD39ROUTE_NET_TIMES=<file>; off by default, routes unchanged). Each
// stage's per-net work runs inside a NetClock, which adds its wall time to
// that net's total in one of four kinds; a NetClock inside another on the
// same thread counts nothing (the outer one already does). The pattern
// stage's batched round-0 solve is split evenly over its batch's pieces.
// The file: "GRNT1\n", uint64 net count, then per net (the input's order)
// four float seconds: pattern, maze search, layer assignment, 3D passes.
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
struct NetClock {
  const Net *net = nullptr;
  int kind = 0;
  bool counted = false, outer = false;
  double t0 = 0;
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

// This file's own mechanism: how the slow tier's search-box margin is
// chosen. Fixed reproduces nv4route (VROUTE_MAX_MARGIN for every search).
// Round mirrors NTHU-Route 2.0's main stage: every net's margin in slow
// round k is init + k*grow. PerNet widens only the nets that stay
// overflowed: a net starts at init and grows by grow after each round it
// is still overflowed. Both non-Fixed modes clamp at cap.
// pd35route (memory): a delta snapshot of a vector of routed nets. Instead
// of copying every net at a "best state so far" point, it keeps the
// original of each net only when that net is first modified after the
// point -- the state at the point is the current nets with those originals
// put back. Callers must save(i) before *any* change to nets[i] (route,
// charges, flags, margin). mark() makes the current state the snapshot;
// restore() returns nets to it exactly. Memory scales with the nets a
// stage actually changes, not with the design (Part 110).
struct NetDelta {
  std::unordered_map<size_t, RoutedNet> orig;
  void save(const std::vector<RoutedNet> &nets, size_t i) {
    if (orig.find(i) == orig.end()) {
      orig.emplace(i, nets[i]);
    }
  }
  void saveAll(const std::vector<RoutedNet> &nets) {
    for (size_t i = 0; i < nets.size(); ++i) {
      save(nets, i);
    }
  }
  void mark() { orig.clear(); }
  void restore(std::vector<RoutedNet> &nets) {
    for (auto &kv : orig) {
      nets[kv.first] = std::move(kv.second);
    }
    orig.clear();
  }
};

enum class BoxMode { Fixed, Round, PerNet };

struct BoxGrowth {
  BoxMode mode = BoxMode::Fixed;
  int init = 24;
  int grow = 4;
  int cap = 160;
};

int boxMarginForRound(const BoxGrowth &box, int round) {
  long long m = static_cast<long long>(box.init) + static_cast<long long>(round) * box.grow;
  return static_cast<int>(std::min<long long>(box.cap, m));
}

int grownBoxMargin(const BoxGrowth &box, int current) {
  long long m = static_cast<long long>(current) + box.grow;
  return static_cast<int>(std::min<long long>(box.cap, m));
}

// Phase B, before a net's slow-tier search: Fixed leaves boxMargin at -1
// (nv4route's VROUTE_MAX_MARGIN); Round sets it from the round index for
// every net alike; PerNet sets init the first time and otherwise keeps
// whatever growBoxMarginIfStillOverflowed left it at.
void assignBoxMarginForSearch(const BoxGrowth &box, int round, RoutedNet &rn) {
  if (box.mode == BoxMode::Round) {
    rn.boxMargin = boxMarginForRound(box, round);
  } else if (box.mode == BoxMode::PerNet && rn.boxMargin < 1) {
    rn.boxMargin = box.init;
  }
}

// Phase B, after a net's supervised reroute (PerNet only): widen the box
// for next round if the net is still overflowed; leave it alone otherwise.
void growBoxMarginIfStillOverflowed(const BoxGrowth &box, bool stillOverflowed, RoutedNet &rn) {
  if (box.mode == BoxMode::PerNet && stillOverflowed) {
    rn.boxMargin = grownBoxMargin(box, rn.boxMargin);
  }
}

// Parses NV11ROUTE_BOX_{MODE,INIT,GROW,CAP} (any may be null = default).
// Returns false with a message in *err on invalid input rather than
// silently clamping: an unintended margin quietly changes routing quality
// and runtime, the "wrong code still runs" failure this project guards
// against. Rules: mode is fixed|round|pernet; init >= 1; grow >= 0;
// cap >= init. Non-numeric or trailing-garbage numbers are rejected.
bool parseBoxGrowth(const char *mode, const char *init, const char *grow, const char *cap,
                    BoxGrowth &out, std::string &err) {
  BoxGrowth b;
  if (mode) {
    std::string m(mode);
    if (m == "fixed") {
      b.mode = BoxMode::Fixed;
    } else if (m == "round") {
      b.mode = BoxMode::Round;
    } else if (m == "pernet") {
      b.mode = BoxMode::PerNet;
    } else {
      err = "NV11ROUTE_BOX_MODE must be fixed, round, or pernet (got '" + m + "')";
      return false;
    }
  }
  auto parseInt = [&](const char *s, const char *name, int &v) {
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
  };
  if (!parseInt(init, "NV11ROUTE_BOX_INIT", b.init) || !parseInt(grow, "NV11ROUTE_BOX_GROW", b.grow) ||
      !parseInt(cap, "NV11ROUTE_BOX_CAP", b.cap)) {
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

// pd2route's own mechanism: what the slow tier does with a reroute that
// made its local overflow worse. kRevert (default) is the inherited
// supervision rule: undo it. kKeep is NTHU-Route 2.0's rule: keep every new
// route and let history pricing move nets off over later rounds.
enum class AcceptMode { kRevert, kKeep };

// Part 147: annealed acceptance (PD39ROUTE_REFINE_ANNEAL). While `on` (set by refine2D on its own thread
// only), a reroute that adds dl > 0 units of local overflow is kept with probability exp(-dl / T) instead of
// always reverted; the draws come from a seeded splitmix64 stream, so a run is reproducible.
struct AnnealState {
  bool on = false;
  double T = 0;
  uint64_t rng = 0;
  long long worse = 0, kept = 0; // worse reroutes seen, and kept, since the last reset
};
thread_local AnnealState gAnneal;

double annealUniform(uint64_t &state) { // splitmix64 -> [0, 1)
  uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  z ^= z >> 31;
  return static_cast<double>(z >> 11) * (1.0 / 9007199254740992.0);
}

bool revertReroute(AcceptMode mode, long long localBefore, long long localAfter) {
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
bool parseAcceptMode(const char *v, AcceptMode &out, std::string &err) {
  if (!v) {
    out = AcceptMode::kRevert;
    return true;
  }
  std::string m(v);
  if (m == "revert") {
    out = AcceptMode::kRevert;
  } else if (m == "keep") {
    out = AcceptMode::kKeep;
  } else {
    err = "PD2ROUTE_ACCEPT must be revert or keep (got '" + m + "')";
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Fast tier: nproute's L/Z pattern candidates, verbatim.
// ---------------------------------------------------------------------------

struct Leg {
  bool horizontal;
  int cross;
  int a, b;
  int entry;
};
using Candidate = std::vector<Leg>;

std::vector<int> jogPositions(int lo, int hi) {
  std::vector<int> out;
  int span = hi - lo;
  if (span < 2) {
    return out;
  }
  for (int num : {1, 2, 3}) {
    int p = lo + (span * num) / 4;
    if (p > lo && p < hi) {
      out.push_back(p);
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::vector<Candidate> generateCandidates(Point p1, Point p2) {
  std::vector<Candidate> out;
  int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
  int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
  bool dx = xa != xb, dy = ya != yb;

  if (!dx && !dy) {
    return out;
  }
  if (!dy) {
    out.push_back({{true, p1.y, xa, xb, p1.x}});
    return out;
  }
  if (!dx) {
    out.push_back({{false, p1.x, ya, yb, p1.y}});
    return out;
  }

  out.push_back({{true, p1.y, xa, xb, p1.x}, {false, p2.x, ya, yb, p1.y}});
  out.push_back({{false, p1.x, ya, yb, p1.y}, {true, p2.y, xa, xb, p1.x}});

  for (int mid : jogPositions(xa, xb)) {
    Candidate c;
    c.push_back({true, p1.y, std::min(p1.x, mid), std::max(p1.x, mid), p1.x});
    c.push_back({false, mid, ya, yb, p1.y});
    c.push_back({true, p2.y, std::min(mid, p2.x), std::max(mid, p2.x), mid});
    out.push_back(std::move(c));
  }
  for (int mid : jogPositions(ya, yb)) {
    Candidate c;
    c.push_back({false, p1.x, std::min(p1.y, mid), std::max(p1.y, mid), p1.y});
    c.push_back({true, mid, xa, xb, p1.x});
    c.push_back({false, p2.x, std::min(mid, p2.y), std::max(mid, p2.y), mid});
    out.push_back(std::move(c));
  }
  return out;
}

struct LayerChoice {
  int layer;
  double cost;
};

LayerChoice bestHLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int y, int a, int b, int width) {
  LayerChoice best{layers.front(), std::numeric_limits<double>::max()};
  for (int l : layers) {
    int amount = width + g.minSpacing[l];
    double cost = 0;
    for (int x = a; x < b; ++x) {
      size_t idx = g.hIndex(x, y, l);
      cost += wireCostH(pr, idx, amount);
    }
    if (cost < best.cost) {
      best = {l, cost};
    }
  }
  return best;
}
LayerChoice bestVLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int x, int a, int b, int width) {
  LayerChoice best{layers.front(), std::numeric_limits<double>::max()};
  for (int l : layers) {
    int amount = width + g.minSpacing[l];
    double cost = 0;
    for (int y = a; y < b; ++y) {
      size_t idx = g.vIndex(x, y, l);
      cost += wireCostV(pr, idx, amount);
    }
    if (cost < best.cost) {
      best = {l, cost};
    }
  }
  return best;
}

struct Priced {
  double cost;
  std::vector<int> legLayer;
};

Priced priceCandidate(const RoutingGrid &g, const Prices &pr, const LayerPlan &lp,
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

struct EdgeResult {
  int layerAtP1, layerAtP2;
};

EdgeResult commitCandidate(const Candidate &cand, const std::vector<int> &legLayer,
                            const RoutingGrid &g, Usage &u, int width, std::vector<Seg> &segs,
                            std::vector<ChargeRecord> &charges) {
  int curLayer = -1;
  int layerAtP1 = -1;
  for (size_t i = 0; i < cand.size(); ++i) {
    const Leg &leg = cand[i];
    int l = legLayer[i];
    if (curLayer != -1 && curLayer != l) {
      if (leg.horizontal) {
        segs.push_back({leg.entry, leg.cross, curLayer, leg.entry, leg.cross, l});
      } else {
        segs.push_back({leg.cross, leg.entry, curLayer, leg.cross, leg.entry, l});
      }
    }
    curLayer = l;
    if (i == 0) {
      layerAtP1 = l;
    }

    int amount = width + g.minSpacing[l];
    if (leg.horizontal) {
      for (int x = leg.a; x < leg.b; ++x) {
        u.h[g.hIndex(x, leg.cross, l)] += amount;
      }
      segs.push_back({leg.a, leg.cross, l, leg.b, leg.cross, l});
    } else {
      for (int y = leg.a; y < leg.b; ++y) {
        u.v[g.vIndex(leg.cross, y, l)] += amount;
      }
      segs.push_back({leg.cross, leg.a, l, leg.cross, leg.b, l});
    }
    charges.push_back({leg.horizontal, leg.cross, leg.a, leg.b, l, amount});
  }
  return {layerAtP1, curLayer};
}

void negotiateWire(const RoutingGrid &g, Prices &pr, const Usage &u, const ChargeRecord &c,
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

// Routes one net with the fast tier: same shape as nproute's routeNet.
void routeNetFast(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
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

    size_t bestIdx = 0;
    Priced bestPriced = priceCandidate(g, prices, lp, candidates[0], rn.net->minWidth);
    for (size_t i = 1; i < candidates.size(); ++i) {
      Priced pr = priceCandidate(g, prices, lp, candidates[i], rn.net->minWidth);
      if (pr.cost < bestPriced.cost) {
        bestPriced = std::move(pr);
        bestIdx = i;
      }
    }

    size_t chargesBefore = rn.charges.size();
    EdgeResult r = commitCandidate(candidates[bestIdx], bestPriced.legLayer, g, usage,
                                    rn.net->minWidth, rn.segs, rn.charges);
    for (size_t i = chargesBefore; i < rn.charges.size(); ++i) {
      negotiateWire(g, prices, usage, rn.charges[i], epsilon, threshold);
    }

    reconcile(nodeLayer, e.first, r.layerAtP1, p1, rn.segs);
    reconcile(nodeLayer, e.second, r.layerAtP2, p2, rn.segs);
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
// Slow tier: mroute's bounded Dijkstra, verbatim (including the margin cap
// and A* fixes that brought it from 105s to 20s per round on adaptec1).
// ---------------------------------------------------------------------------
