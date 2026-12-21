// pd39_core03.h -- part 3 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 3307-4206 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

// Part 154: the search queue. A 4-ary min-heap with decrease-key, ordered by (priority, index) -- the same total
// order the std::priority_queue it replaces used (priority, then index, then dist) -- so the searches expand the
// same nodes in the same order:
//  - the old queue was lazy: an improved node was pushed again and its older, costlier entries popped later and
//    were skipped as stale (37% of all pops on real region-stage searches). Here a node holds one entry, moved up
//    in place when its distance improves (`pos`, kept in the SearchRegion), so the minimum entry is always the
//    old queue's minimum live one, and stale entries never pop;
//  - two entries with equal priority and index are the same node at the same distance; whichever pops first, the
//    search does the same thing;
//  - a node pushed again at an unchanged distance -- only a source listed twice; relaxations push strictly
//    shorter distances -- gets a second entry (`ghost`, not position-tracked), as the old queue had: the search
//    expanded it twice, and the expansion count drives the work-gated stops.
// Why: Instruments found the search branch-bound (Part 153: 51% of its cycles discarded on mispredicted
// branches, 1% waiting on memory), and the old queue took 58% of its time (Part 154). Here the order is one
// integer key -- the priority's bits made order-preserving, then the index -- the smallest of four children is
// picked by selects, not branches, and the storage is kept across searches.
struct SearchHeap {
  struct Item {
    double priority;
    int index;
  };
  // Part 158: 16 bytes, no distance -- with decrease-key an entry's distance is always its node's current one
  // (a duplicated source's too: 0), so the search reads it from the node. Four entries -- one node's children --
  // fill one 64-byte line: the buffer is 64-byte aligned and the root sits at slot 3, so the children of heap
  // position p (4p+1..4p+4) are slots 4p+4..4p+7.
  struct Entry {
    uint64_t key; // orderedBits(priority)
    int index;
    int ghost; // 1: a second entry for a node already in the heap (a source listed twice; not in pos)
  };
  static_assert(sizeof(Entry) == 16, "four heap entries per 64-byte line");
  static constexpr size_t kOff = 3;
  int *pos = nullptr; // pos[node]: its entry's slot, -1 if none; valid for nodes the search has touched

  SearchHeap() = default;
  SearchHeap(const SearchHeap &) {} // scratch storage: a copy starts empty
  SearchHeap &operator=(const SearchHeap &o) {
    if (this != &o) {
      n_ = 0;
      pos = nullptr;
    }
    return *this;
  }
  ~SearchHeap() { release(); }

  static uint64_t orderedBits(double p) {
    p += 0.0; // -0.0 -> +0.0: they compare equal as doubles
    uint64_t u;
    std::memcpy(&u, &p, sizeof u);
    return u ^ ((0 - (u >> 63)) | 0x8000000000000000ULL); // negatives: flip all bits; others: flip the sign bit
  }
  static double fromOrdered(uint64_t u) {
    u = (u >> 63) ? (u ^ 0x8000000000000000ULL) : ~u;
    double p;
    std::memcpy(&p, &u, sizeof p);
    return p;
  }
  static bool less(const Entry &a, const Entry &b) {
    return (a.key < b.key) | ((a.key == b.key) & (a.index < b.index));
  }
  bool empty() const { return n_ == 0; }
  size_t size() const { return n_; }
  void start(int *positions) { // a new search: pos must read -1 for every node it has not pushed
    n_ = 0;
    pos = positions;
  }
  Item top() const { return {fromOrdered(at(0).key), at(0).index}; }
  // A relaxation's push (a strictly shorter distance than the node had): a node already in the heap has its key
  // lowered in place. A source's push (`source`): a node already in the heap gets a second entry, as the lazy
  // queue had (the search expands it twice; the expansion count drives the work-gated stops).
  void push(double priority, int index, bool source = false) {
    Entry e{orderedBits(priority), index, 0};
    const int at0 = pos[index];
    size_t i;
    if (at0 >= 0 && !source) {
      i = static_cast<size_t>(at0); // decrease-key: a shorter distance, so a key no larger
    } else {
      e.ghost = at0 >= 0;
      if (n_ + kOff + 4 > cap_) {
        grow();
      }
      i = n_++;
    }
    while (i > 0) {
      const size_t parent = (i - 1) >> 2;
      if (!less(e, at(parent))) {
        break;
      }
      place(i, at(parent));
      i = parent;
    }
    place(i, e);
  }
  void pop() {
    if (!at(0).ghost) {
      pos[at(0).index] = -1;
    }
    const Entry last = at(n_ - 1);
    const size_t n = --n_;
    if (n == 0) {
      return;
    }
    size_t i = 0;
    for (;;) {
      const size_t c = 4 * i + 1;
      if (c >= n) {
        break;
      }
      size_t best;
      if (c + 4 <= n) {
        const size_t b01 = less(at(c + 1), at(c)) ? c + 1 : c;
        const size_t b23 = less(at(c + 3), at(c + 2)) ? c + 3 : c + 2;
        best = less(at(b23), at(b01)) ? b23 : b01;
      } else {
        best = c;
        for (size_t k = c + 1; k < n; ++k) {
          best = less(at(k), at(best)) ? k : best;
        }
      }
      if (!less(at(best), last)) {
        break;
      }
      if (4 * best + 1 < n) {
        __builtin_prefetch(&at(4 * best + 1)); // the next level's four children, one line
      }
      place(i, at(best));
      i = best;
    }
    place(i, last);
  }

private:
  Entry *buf_ = nullptr;
  size_t cap_ = 0, n_ = 0;
  const Entry &at(size_t i) const { return buf_[i + kOff]; }
  Entry &at(size_t i) { return buf_[i + kOff]; }
  void place(size_t i, const Entry &e) {
    at(i) = e;
    if (!e.ghost) {
      pos[e.index] = static_cast<int>(i);
    }
  }
  void grow() {
    const size_t cap = std::max<size_t>(256, 2 * cap_);
    Entry *nb = static_cast<Entry *>(::operator new(cap * sizeof(Entry), std::align_val_t(64)));
    if (buf_) {
      std::memcpy(nb, buf_, (n_ + kOff) * sizeof(Entry));
    }
    release();
    buf_ = nb;
    cap_ = cap;
  }
  void release() {
    if (buf_) {
      ::operator delete(buf_, std::align_val_t(64));
    }
    buf_ = nullptr;
    cap_ = 0;
  }
};

struct SearchRegion {
  int x0 = 0, y0 = 0, w = 0, h = 0, nLayers = 0;
  std::vector<double> dist;
  std::vector<int> parent;
  std::vector<int> stamp;
  int generation = 0;
  SearchHeap heap;               // Part 154: the search queue's storage, kept across searches
  std::vector<int> heapPos;      // Part 154: the queue's slot of each node (-1: none), reset with dist
  std::vector<int> sinkOf, sinkStamp; // Part 154: which sink a tile is, valid where sinkStamp == generation
  // Part 197: the backward side of a two-ended search (PD39ROUTE_SEARCH_BIDIR), valid where stampB == generation
  std::vector<double> distB;
  std::vector<int> parentB, stampB, heapPosB;
  SearchHeap heapB;

  void reset(int x0_, int y0_, int w_, int h_, int nLayers_, bool bidir = false) {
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
      sinkOf.resize(needed);
      sinkStamp.resize(needed, -1);
      heapPos.resize(needed, -1);
    }
    if (bidir && distB.size() < needed) { // Part 197: only searches that use the backward side pay for it
      distB.resize(needed);
      parentB.resize(needed);
      stampB.resize(needed, -1);
      heapPosB.resize(needed, -1);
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
  // Part 154: coordsOf for a one-layer region (the 2D searches), one division
  void coordsOf2D(int i, int &x, int &y) const {
    const int q = i / w;
    y = y0 + q;
    x = x0 + (i - q * w);
  }
  void markSink(int i, int s) {
    sinkOf[i] = s;
    sinkStamp[i] = generation;
  }
  int sinkAt(int i) const { return sinkStamp[i] == generation ? sinkOf[i] : -1; }

  double distAt(int i) {
    if (stamp[i] != generation) {
      stamp[i] = generation;
      dist[i] = std::numeric_limits<double>::infinity();
      parent[i] = -1;
      heapPos[i] = -1;
    }
    return dist[i];
  }
  void setDist(int i, double d, int p) {
    stamp[i] = generation;
    dist[i] = d;
    parent[i] = p;
  }
  // Part 197: the backward side, and reads of either side that do not touch a node
  double distAtB(int i) {
    if (stampB[i] != generation) {
      stampB[i] = generation;
      distB[i] = std::numeric_limits<double>::infinity();
      parentB[i] = -1;
      heapPosB[i] = -1;
    }
    return distB[i];
  }
  void setDistB(int i, double d, int p) {
    stampB[i] = generation;
    distB[i] = d;
    parentB[i] = p;
  }
  double peek(int i) const { return stamp[i] == generation ? dist[i] : std::numeric_limits<double>::infinity(); }
  double peekB(int i) const { return stampB[i] == generation ? distB[i] : std::numeric_limits<double>::infinity(); }
};

struct PathNode {
  int x, y, l;
};
struct DijkstraResult {
  bool found = false;
  std::vector<PathNode> path;
};

/// Relaxes the in-region neighbours of the popped node (x, y, l) of a search collapsed to one synthetic layer: the two
/// horizontal ones on a horizontal layer, the two vertical ones on a vertical layer (boundedDijkstra and multiSourceDijkstra).
template <class H>
static void relaxNeighbours(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp, SearchRegion &region,
                            SearchHeap &pq, const H &heuristic, int x, int y, int l, int i, double d, int amount) {
  if (lp.isH(l)) {
    for (int nx : {x - 1, x + 1}) {
      if (!region.inRegion(nx, y)) {
        continue;
      }
      int ex = std::min(x, nx);
      size_t e = g.hIndex(ex, y, l);
      double w = wireCostH(prices, e, amount);
      int ni = region.idx(nx, y, l);
      if (d + w < region.distAt(ni)) {
        region.setDist(ni, d + w, i);
        pq.push(d + w + heuristic(nx, y), ni);
      }
    }
  }
  if (lp.isV(l)) {
    for (int ny : {y - 1, y + 1}) {
      if (!region.inRegion(x, ny)) {
        continue;
      }
      int ey = std::min(y, ny);
      size_t e = g.vIndex(x, ey, l);
      double w = wireCostV(prices, e, amount);
      int ni = region.idx(x, ny, l);
      if (d + w < region.distAt(ni)) {
        region.setDist(ni, d + w, i);
        pq.push(d + w + heuristic(x, ny), ni);
      }
    }
  }
}

DijkstraResult boundedDijkstra(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                                SearchRegion &region, Point p1, int p1Layer, Point p2, int width,
                                int margin) {
  int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
  int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
  int x0 = std::max(0, xa - margin), x1 = std::min(g.nx - 1, xb + margin);
  int y0 = std::max(0, ya - margin), y1 = std::min(g.ny - 1, yb + margin);
  // This file's own new mechanism: one synthetic layer (see LayerPlan's
  // own comment) -- SearchRegion is sized for nLayers=1, not g.nLayers,
  // and every node lives at l=0.
  region.reset(x0, y0, x1 - x0 + 1, y1 - y0 + 1, 1);

  const double hScale = heuristicScale(prices);
  auto heuristic = [&](int x, int y) {
    return hScale * static_cast<double>(std::abs(x - p2.x) + std::abs(y - p2.y));
  };
  // pd39route: a total order, so ties leave the queue the same way on every standard library; Part 154: the
  // same order in a faster heap (SearchHeap).
  SearchHeap &pq = region.heap;
  pq.start(region.heapPos.data());

  // vroute's p1Layer<0 ("reachable at any layer") case collapses to a
  // single push at the one synthetic layer -- there is no "any layer" to
  // search among anymore, so p1Layer's value (0 or -1, per reconcile's
  // own convention) no longer changes anything.
  {
    int i = region.idx(p1.x, p1.y, 0);
    region.distAt(i); // Part 154: a node's queue slot is valid once touched
    region.setDist(i, 0.0, -1);
    pq.push(heuristic(p1.x, p1.y), i, /*source=*/true);
  }
  (void)p1Layer;

  DijkstraResult result;
  int foundIdx = -1;
  while (!pq.empty()) {
    const SearchHeap::Item top = pq.top();
    pq.pop();
    const int i = top.index;
    const double d = region.distAt(i); // Part 158: an entry's distance is its node's (decrease-key)
    int x, y, l;
    region.coordsOf(i, x, y, l);
    if (x == p2.x && y == p2.y) {
      foundIdx = i;
      break;
    }
    int amount = width + g.minSpacing[l];

    relaxNeighbours(g, prices, lp, region, pq, heuristic, x, y, l, i, d, amount);
    // No via block here -- this file's own 2D collapse has exactly one
    // synthetic layer, so there is no layer to change to. See this file's
    // header for why via cost/placement is deferred to a later
    // generation's layer-assignment stage entirely.
  }

  if (foundIdx < 0) {
    return result;
  }

  result.found = true;
  for (int i = foundIdx; i != -1; i = region.parent[i]) {
    int x, y, l;
    region.coordsOf(i, x, y, l);
    result.path.push_back({x, y, l});
  }
  std::reverse(result.path.begin(), result.path.end());
  return result;
}

// marginOverride >= 1 (this file's own mechanism: the net's own boxMargin)
// replaces VROUTE_MAX_MARGIN as the cap; -1 reproduces nv4route exactly.
DijkstraResult routeSegment(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                             SearchRegion &region, Point p1, int p1Layer, Point p2, int width,
                             int marginOverride = -1) {
  static const int maxMargin = [] {
    const char *m = settings::get("VROUTE_MAX_MARGIN");
    return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
  }();
  int cap = marginOverride >= 1 ? marginOverride : maxMargin;
  int span = std::abs(p1.x - p2.x) + std::abs(p1.y - p2.y);
  int margin = std::min(cap, std::max(4, span / 8));
  for (int attempt = 0; attempt < 6; ++attempt) {
    DijkstraResult r = boundedDijkstra(g, prices, lp, region, p1, p1Layer, p2, width, margin);
    if (r.found) {
      return r;
    }
    margin *= 2;
  }
  return DijkstraResult{};
}

void commitPath(const RoutingGrid &g, Prices &prices, Usage &usage, double epsilon, int width,
                const std::vector<PathNode> &path, std::vector<Seg> &segs,
                std::vector<ChargeRecord> &charges) {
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
    ChargeRecord c{horizontal, horizontal ? a.y : a.x, lo, hi, l, amount};
    if (horizontal) {
      for (int x = lo; x < hi; ++x) {
        usage.h[g.hIndex(x, c.cross, l)] += amount;
      }
    } else {
      for (int y = lo; y < hi; ++y) {
        usage.v[g.vIndex(c.cross, y, l)] += amount;
      }
    }
    charges.push_back(c);
    negotiateWire(g, prices, usage, c, epsilon, defaultThreshold());
    segs.push_back({horizontal ? lo : a.x, horizontal ? a.y : lo, l, horizontal ? hi : a.x,
                     horizontal ? a.y : hi, l});
    i = j;
  }
}

// ---------------------------------------------------------------------------
// Multi-source multi-sink (MSMV) maze routing -- this file's own new
// mechanism. See the file header for the full motivation. Every prior
// router in this lineage builds a net's Steiner topology once, up front,
// from an abstract Manhattan-distance MST over the pins (`mstEdges`), then
// routes each fixed tree edge as an independent 2-terminal search between
// its two specific endpoint pins. That has two structural limits real
// competition routers (FastRoute, NTHU-Route) avoid: the topology itself is
// decided before any congestion information exists, and a tree edge can
// only attach at its two designated pin endpoints, never at some other
// point along wire the net has *already* committed elsewhere.
//
// MSMV routing removes both limits by growing the tree incrementally with
// real search instead of committing to an abstract topology at all: start
// connected with just one pin; repeatedly treat every tile the net has
// committed so far as a simultaneous source and every not-yet-connected
// pin as a simultaneous sink, and run one Dijkstra wave to find the
// genuinely cheapest next connection, wherever it attaches. Whichever pin
// is reached first joins "connected"; repeat until every pin is in the
// tree. This is literally Prim's algorithm, but each step's edge weight is
// a real congestion-aware grid search instead of an abstract Manhattan
// distance, and reconnection can tap into the middle of already-built wire
// (see testMSMVAttachesToExistingWireNotJustPinEndpoints below for a fixture
// where this measurably shortens the tree relative to a fixed topology).
// ---------------------------------------------------------------------------

struct MSMVResult {
  bool found = false;
  std::vector<PathNode> path;
  int sinkIndex = -1;
  bool boxLimited = false; // Part 138: the box may have kept a cheaper route out (see multiSourceDijkstra)
};

// `sources` are tiles already part of the growing tree; `layer == -1` means
// "reachable at any layer" (used for a pin that hasn't been routed to yet),
// matching boundedDijkstra's own p1Layer convention exactly. `sinks` are
// the remaining unconnected pin locations (2D only -- like boundedDijkstra,
// a sink is reached at whatever layer is cheapest; reconcile() stitches the
// layer afterward). The search stops at the first sink node popped off the
// queue, which by Dijkstra's own correctness guarantee is the cheapest
// reachable sink from the whole source set combined -- exactly "which pin
// is cheapest to connect next," decided by real cost, not distance.
// pd14route: search-node expansions, the deterministic work measure the
// region stage's work-gated plateau stop counts (never read by routing).
// pd22route: per thread, so each fallback path counts only its own work.
thread_local long long gSearchPops = 0;
// Part 236 (trace only): PD39ROUTE_REGION_SPEC. While non-null, every node a search pops appends its tile (y * nx + x)
// here, and rerouteNetPieces appends each attempted piece's bounding box (pattern-first reads its L / Z edges) -- what
// a reroute read, for the speculative-exact ceiling.
thread_local std::vector<int> *gReadTiles = nullptr;
thread_local int gReadNx = 0;
std::map<int, std::pair<double, double>> gRegionSpecTotal; // Part 236: per B, pops and time units summed
std::mutex gRegionSpecMutex; // portfolio variants run region stages on other threads
std::vector<int> gRegionSpec; // Part 236: PD39ROUTE_REGION_SPEC window sizes (empty: off)
struct SpecWindow { // one window size's tally, per round
  int B = 0;
  long long win = 0, inWin = 0, nets = 0, conflicts = 0;
  double pops = 0, conflictPops = 0, units = 0, winSum = 0, winMax = 0;
  std::vector<long long> stamp; // per tile: 1 + the window that last wrote it
};
// Part 138: set when a search's box may have limited it (MSMVResult::boxLimited, or the no-path retry);
// a caller clears it before a reroute and reads it after. Never read by routing itself.
thread_local bool gBoxLimited = false;
// Part 138 (trace only, PD39ROUTE_SEARCH_TRACE=1): per thread, what each successful search cost against
// what its heuristic expected. ratio = found cost / (hScale x Manhattan length from the path's source end
// to its sink); fill = pops / box cells. Buckets weight both by count and by pops (where the work is).
// Never read by routing.
bool gSearchTraceOn = false;
struct SearchTraceStats {
  static constexpr int kR = 6; // ratio < 2, 2-10, 10-100, 100-1e3, >= 1e3, heuristic 0 (scale or length)
  static constexpr int kF = 4; // fill < 0.1, 0.1-0.5, 0.5-0.9, >= 0.9
  long long n = 0, pops = 0;
  long long nR[kR] = {}, popsR[kR] = {}, nF[kF] = {}, popsF[kF] = {};
  void add(double ratio, bool zero, double fill, long long p) {
    const int r = zero ? 5 : ratio < 2 ? 0 : ratio < 10 ? 1 : ratio < 100 ? 2 : ratio < 1000 ? 3 : 4;
    const int f = fill < 0.1 ? 0 : fill < 0.5 ? 1 : fill < 0.9 ? 2 : 3;
    ++n;
    pops += p;
    ++nR[r];
    popsR[r] += p;
    ++nF[f];
    popsF[f] += p;
  }
};
thread_local SearchTraceStats gSearchTrace;

// pd38route: a search region limit (slow tier on the dependency graph).
// While gSearchLimitOn, a search whose box would leave gSearchLimit, or
// that would need the no-path retry, sets gSearchWantedOut and finds
// nothing; the caller puts its net back and defers it.
thread_local bool gSearchLimitOn = false, gSearchWantedOut = false;
thread_local int gSearchLimitX0 = 0, gSearchLimitY0 = 0, gSearchLimitX1 = -1, gSearchLimitY1 = -1;

// Part 153 (trace only): PD39ROUTE_SEARCH_DUMP=prefix,every,minpops writes every `every`-th region-stage search
// that expanded at least `minpops` nodes as a binary instance (prefix.<n>.bin) -- the box, its 2D edge costs as the
// search saw them, sources, sinks, the cost it found and its pops -- so a parallel scheme's ceiling can be measured
// offline on real searches (gr/search_parallel_sim.py). Never read by routing.
// Part 197: a fourth field `all` (prefix,every,minpops,all) samples every MSMV search of the run, not only the
// sequential region stage's, and each instance's tail carries a fourth value: 1 if the search ran inside a region
// stage's reroute, 2 inside a slow-tier batch, 0 elsewhere.
struct SearchDump {
  std::string prefix;
  long long every = 0, minPops = 0;
  bool all = false;
  std::atomic<long long> seen{0}, written{0};
};
SearchDump gSearchDump;
thread_local bool gSearchDumpHere = false; // set by the region stage around its reroutes
thread_local int gSlowTaskRoundHere = -1;  // Part 197 (trace): the slow round whose batch task this thread is in
thread_local bool gRegionTaskHere = false; // Part 197 (trace): this thread is in a batched region stage's task
// Part 157 (BEST_RESULTS_PLAN.md track A, step A1; trace only): PD39ROUTE_REGION_A1=r1,r2,... -- at the start of
// each listed round, path A's region stage replays the round's reroutes through the slow tier's batched
// executor (runSlowBatched: snapshots, commit in net order, "fresh" conflicts carried) on copies of its state,
// and measures the sequential round's exact dependency chain. Nothing of the replay is kept: routes are
// byte-identical with it on.
std::vector<int> gRegionA1Rounds;
thread_local bool gA1Dry = false; // inside a replay: run-wide counters are left alone
// Part 165: the threads a batched region stage may use on this thread (0 = PD37ROUTE_THREADS). Portfolio
// variants that run at once each get an equal share, instead of all the threads each (Part 163: four variants
// at 8 threads each oversubscribed the machine). Results do not depend on the thread count.
// Part 165: the late-stage portfolio's variants running at the same time share the machine's cores. Every
// batched round asks again: cores / (variants still running), at most PD37ROUTE_THREADS -- so the threads of a
// variant that has finished go to the ones still running. Batched results do not depend on the thread count.
struct ThreadShare {
  std::atomic<int> running{0};
  std::atomic<int> primary{0}; // Part 168: 1 while path A's own variant runs beside speculative ones
};
thread_local ThreadShare *tShare = nullptr;
thread_local bool tPrimary = false; // Part 168: this thread runs path A's own variant
extern int gThreads; // PD37ROUTE_THREADS, defined with the worker pool
int shareCores() {
  static const int cores = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
  return cores;
}
int batchThreads() {
  if (!tShare) {
    return gThreads;
  }
  const int running = std::max(1, tShare->running.load(std::memory_order_relaxed));
  // Part 168: while path A's own variant runs, it keeps its full share and the speculative variants beside it
  // split what is left; the routes are the same at any thread count, so this changes only the time.
  if (tShare->primary.load(std::memory_order_relaxed) > 0) {
    const int own = std::max(1, std::min(gThreads, shareCores()));
    if (tPrimary) {
      return own;
    }
    return std::max(1, std::min(gThreads, (shareCores() - own) / std::max(1, running - 1)));
  }
  return std::max(1, std::min(gThreads, shareCores() / running));
}

// Part 150: the wall-aware heuristic (PD39ROUTE_REGION_WALL_H=B[,from]). A route from (x, y) to a sink at (sx, sy)
// crosses every column boundary between x and sx on some horizontal edge, and every row boundary between y and sy
// on some vertical edge -- different edges -- so the sum, over those columns, of the cheapest horizontal edge in
// the column, plus the same over the rows with vertical edges, is a lower bound on its remaining cost (Manhattan
// distance x the cheapest edge anywhere is the special case). Consistent: a step along a horizontal edge changes
// the bound by at most its column's minimum, which is at most that edge's cost. The minimum is taken over the rows
// (columns) the search box covers, from a table of minima per block of B rows (columns), so a gapless congested
// wall is charged in full while a cheap gap still counts as one. The table must stay a lower bound while costs
// move: costs only fall when usage falls, so regionNegotiate rebuilds it at each round start and, before each
// reroute, lowers the blocks on the net's current route to their cost without the net.
struct WallBound {
  int B = 0, nbx = 0, nby = 0, amount = 2;
  std::vector<double> minH; // minH[x * nby + by]: cheapest H edge x -> x+1 in rows of block by
  std::vector<double> minV; // minV[y * nbx + bx]: cheapest V edge y -> y+1 in columns of block bx
  std::vector<double> P, Q; // per search: prefix sums of the column / row minima across the box
  int x0 = 0, y0 = 0;       // per search: the box origin P and Q are indexed from
  long long builds = 0, lowered = 0;
};
thread_local WallBound *gWall = nullptr;

double wireCostH(const Prices &pr, size_t e, int amount);
double wireCostV(const Prices &pr, size_t e, int amount);

void wallBuild(WallBound &wb, const RoutingGrid &g, const Prices &pr) {
  const int B = wb.B;
  wb.nbx = (g.nx + B - 1) / B;
  wb.nby = (g.ny + B - 1) / B;
  const double inf = std::numeric_limits<double>::infinity();
  wb.minH.assign(static_cast<size_t>(std::max(g.nx - 1, 0)) * wb.nby, inf);
  wb.minV.assign(static_cast<size_t>(std::max(g.ny - 1, 0)) * wb.nbx, inf);
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      double &m = wb.minH[static_cast<size_t>(x) * wb.nby + y / B];
      m = std::min(m, wireCostH(pr, g.hIndex(x, y, 0), wb.amount));
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      double &m = wb.minV[static_cast<size_t>(y) * wb.nbx + x / B];
      m = std::min(m, wireCostV(pr, g.vIndex(x, y, 0), wb.amount));
    }
  }
  ++wb.builds;
}

// Lowers the blocks holding `charges`' edges to those edges' cost with the charges' own usage removed (what they
// will cost once the net is ripped up). `usage` is the live usage the prices read; restored before returning.
void wallLower(WallBound &wb, const RoutingGrid &g, const Prices &pr, Usage &usage,
               const std::vector<ChargeRecord> &charges) {
  for (const ChargeRecord &c : charges) {
    for (int t = c.a; t < c.b; ++t) {
      if (c.horizontal) {
        const size_t e = g.hIndex(t, c.cross, 0);
        usage.h[e] -= c.amount;
        const double v = wireCostH(pr, e, wb.amount);
        usage.h[e] += c.amount;
        double &m = wb.minH[static_cast<size_t>(t) * wb.nby + c.cross / wb.B];
        if (v < m) {
          m = v;
          ++wb.lowered;
        }
      } else {
        const size_t e = g.vIndex(c.cross, t, 0);
        usage.v[e] -= c.amount;
        const double v = wireCostV(pr, e, wb.amount);
        usage.v[e] += c.amount;
        double &m = wb.minV[static_cast<size_t>(t) * wb.nbx + c.cross / wb.B];
        if (v < m) {
          m = v;
          ++wb.lowered;
        }
      }
    }
  }
}

// Per search: P[i] = sum of the column minima of columns x0 .. x0+i-1 over the box's rows; Q likewise for rows.
void wallPrefix(WallBound &wb, int x0, int y0, int x1, int y1) {
  wb.x0 = x0;
  wb.y0 = y0;
  const int by0 = y0 / wb.B, by1 = y1 / wb.B, bx0 = x0 / wb.B, bx1 = x1 / wb.B;
  wb.P.assign(static_cast<size_t>(x1 - x0 + 1), 0.0);
  for (int x = x0; x < x1; ++x) {
    double m = std::numeric_limits<double>::infinity();
    for (int by = by0; by <= by1; ++by) {
      m = std::min(m, wb.minH[static_cast<size_t>(x) * wb.nby + by]);
    }
    wb.P[x - x0 + 1] = wb.P[x - x0] + m;
  }
  wb.Q.assign(static_cast<size_t>(y1 - y0 + 1), 0.0);
  for (int y = y0; y < y1; ++y) {
    double m = std::numeric_limits<double>::infinity();
    for (int bx = bx0; bx <= bx1; ++bx) {
      m = std::min(m, wb.minV[static_cast<size_t>(y) * wb.nbx + bx]);
    }
    wb.Q[y - y0 + 1] = wb.Q[y - y0] + m;
  }
}

// Part 197: PD39ROUTE_SEARCH_BIDIR=1 -- the MSMV search from both ends. Part 196 measured why the late searches
// flood their boxes: the sink pin sits in a small expensive pocket (the hotspot) and the tree in cheap open ground,
// so 99.7% of the median heavy search's box is cheaper to reach from the sources than the route found while 0.19%
// is cheaper to finish from; exact two-ended search needed 27.6x fewer expansions on 188 real searches.
//
// Bidirectional Dijkstra inside the same box: one search from the sources, one from the sinks, the side with fewer
// settled nodes expanded next (so the work is about twice the cheaper side's, whichever that is); `mu` is the
// cheapest meeting seen when an edge is relaxed onto a node the other side has reached; stop when the two queue
// tops sum to at least mu (or, with one queue empty, when the other's top reaches mu). Exact: the route costs what
// the one-ended search's does (the self-test compares them); among equal-cost routes it may be another one, so a
// run with the setting is not byte-identical to one without. No heuristic is used (the Manhattan bound explains
// 0.0000% of a late found cost, Part 196), so the wall bound and the evidence-driven boxes, which rest on it, are
// refused with this setting; boxLimited is still a proof: a route leaving the box passes a growable border node b
// after a prefix inside the box, so it costs at least g(b) -- the smallest forward distance settled on such a
// border, or the forward queue's top if the cheapest such node was never settled (so a box with a growable side
// is reported limited more often than the one-ended proof would; a box covering the grid never is).
bool gSearchBidir = false;
// Part 199: PD39ROUTE_SEARCH_BIDIR=2 -- the two-ended search with the one-ended search's heuristic on both sides
// (bidirectional A*, consistent average potentials). Part 198: without it the fallback of the zero-overflow designs
// did 20-60% more expansions, their region stages ending while the WL term still guides a search; on uniform samples
// (adaptec3 5.72 M one-ended, 3.31 M two-ended, 2.60 M with potentials; newblue1 17.99 / 1.67 / 1.58 M) it is as
// good as choosing the better search per search. With t(v) = hScale x the Manhattan distance to the sinks' bounding
// box and s(v) likewise to the sources', p = (t - s) / 2 changes by at most hScale per step and every edge costs at
// least hScale, so the reduced costs c(u, v) - p(u) + p(v) are >= 0. A super source at pS = min over sources of p
// and a super sink at pT = max over sinks keep their zero-cost entry edges non-negative. Forward key d + p - pS,
// backward key d - p + pT; a path's reduced cost is its cost + pT - pS, so the stop compares with mu + pT - pS.
// With hScale 0 (the WL term underflowed) p is 0 and this is value 1's search.
bool gSearchBidirPotentials = false;
std::atomic<long long> gBidirSearches{0}, gBidirFwd{0}, gBidirBwd{0}; // trace: searches and settled nodes per side

// bidirMSMV, part 1: the next statements of the test
template <class T0, class T1, class T2> void bidirMSMVPart1(T0 &region, T1 &pf, T2 &pb) {
  pf.start(region.heapPos.data());
  pb.start(region.heapPosB.data());
}

// bidirMSMV, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void bidirMSMVPart2(T0 &region, T1 &sources, T2 &sinks, T3 &tx0, T4 &tx1, T5 &ty0, T6 &ty1, T7 &ux0, T8 &ux1, T9 &uy0, T10 &uy1, T11 &haveT, T12 &haveS) {
  for (const Point &q : sinks) {
    if (region.inRegion(q.x, q.y)) {
      tx0 = haveT ? std::min(tx0, q.x) : q.x;
      tx1 = haveT ? std::max(tx1, q.x) : q.x;
      ty0 = haveT ? std::min(ty0, q.y) : q.y;
      ty1 = haveT ? std::max(ty1, q.y) : q.y;
      haveT = true;
    }
  }
  for (const PathNode &q : sources) {
    if (region.inRegion(q.x, q.y)) {
      ux0 = haveS ? std::min(ux0, q.x) : q.x;
      ux1 = haveS ? std::max(ux1, q.x) : q.x;
      uy0 = haveS ? std::min(uy0, q.y) : q.y;
      uy1 = haveS ? std::max(uy1, q.y) : q.y;
      haveS = true;
    }
  }
}

// bidirMSMV, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void bidirMSMVPart3(T0 &region, T1 &sources, T2 &sinks, T3 &haveT, T4 &haveS, T5 &pot, T6 &pS, T7 &pT) {
  for (const PathNode &q : sources) {
    if (region.inRegion(q.x, q.y)) {
      pS = std::min(pS, pot(q.x, q.y));
    }
  }
  for (const Point &q : sinks) {
    if (region.inRegion(q.x, q.y)) {
      pT = std::max(pT, pot(q.x, q.y));
    }
  }
  if (!haveS || !haveT) {
    pS = pT = 0.0;
  }
}

// bidirMSMV, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void bidirMSMVPart4(T0 &region, T1 &sources, T2 &pf, T3 &pot, T4 &pS, T5 &same) {
  for (const PathNode &s : sources) {
    if (!region.inRegion(s.x, s.y)) {
      continue;
    }
    const int i = region.idx(s.x, s.y, 0);
    if (region.sinkAt(i) >= 0 && (same < 0 || i < same)) {
      same = i;
    }
    if (region.distAt(i) != 0.0) { // a source listed twice enters once
      region.setDist(i, 0.0, -1);
      pf.push(pot(s.x, s.y) - pS, i);
    }
  }
}

// bidirMSMV, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void bidirMSMVPart5(T0 &region, T1 &sinks, T2 &pb, T3 &pot, T4 &pT) {
  for (size_t k = 0; k < sinks.size(); ++k) {
    if (!region.inRegion(sinks[k].x, sinks[k].y)) {
      continue;
    }
    const int i = region.idx(sinks[k].x, sinks[k].y, 0);
    if (region.sinkAt(i) != static_cast<int>(k)) {
      continue; // a tile listed twice: its last listing owns it (markSink)
    }
    region.distAtB(i);
    region.setDistB(i, 0.0, -1);
    pb.push(pT - pot(sinks[k].x, sinks[k].y), i);
  }
}

// bidirMSMV, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27> void bidirMSMVPart6(T0 &g, T1 &prices, T2 &region, T3 &x0, T4 &y0, T5 &x1, T6 &y1, T7 &inf, T8 &amount, T9 &pf, T10 &pb, T11 &pot, T12 &pS, T13 &pT, T14 &off, T15 &growX0, T16 &growX1, T17 &growY0, T18 &growY1, T19 &mu, T20 &minEdgeG, T21 &topF, T22 &meetF, T23 &meetB, T24 &nf, T25 &nb, T26 &isH, T27 &isV) {
  for (;;) {
    const bool ef = pf.empty(), eb = pb.empty();
    topF = ef ? inf : pf.top().priority;
    const double tb = eb ? inf : pb.top().priority;
    if (ef && eb) {
      break;
    }
    if (ef ? tb >= mu + off : eb ? topF >= mu + off : topF + tb >= mu + off) {
      break;
    }
    const bool fwd = eb || (!ef && nf <= nb);
    SearchHeap &pq = fwd ? pf : pb;
    const int i = pq.top().index;
    pq.pop();
    ++gSearchPops;
    int x, y;
    region.coordsOf2D(i, x, y);
    if (gReadTiles) {
      gReadTiles->push_back(y * gReadNx + x); // Part 236
    }
    const double d = fwd ? region.distAt(i) : region.distAtB(i);
    if (fwd) {
      ++nf;
      if ((x == x0 && growX0) || (x == x1 && growX1) || (y == y0 && growY0) || (y == y1 && growY1)) {
        minEdgeG = std::min(minEdgeG, d);
      }
    } else {
      ++nb;
    }
    auto relax = [&](int ni, int nx_, int ny_, double w) {
      const double nd = d + w;
      if (fwd) {
        if (nd < region.distAt(ni)) {
          region.setDist(ni, nd, i);
          pf.push(nd + pot(nx_, ny_) - pS, ni);
        }
        const double od = region.peekB(ni);
        if (nd + od < mu) {
          mu = nd + od;
          meetF = i;
          meetB = ni;
        }
      } else {
        if (nd < region.distAtB(ni)) {
          region.setDistB(ni, nd, i);
          pb.push(nd - pot(nx_, ny_) + pT, ni);
        }
        const double od = region.peek(ni);
        if (nd + od < mu) {
          mu = nd + od;
          meetF = ni;
          meetB = i;
        }
      }
    };
    if (isH) {
      if (region.inRegion(x - 1, y)) {
        relax(i - 1, x - 1, y, wireCostH(prices, g.hIndex(x - 1, y, 0), amount));
      }
      if (region.inRegion(x + 1, y)) {
        relax(i + 1, x + 1, y, wireCostH(prices, g.hIndex(x, y, 0), amount));
      }
    }
    if (isV) {
      if (region.inRegion(x, y - 1)) {
        relax(i - region.w, x, y - 1, wireCostV(prices, g.vIndex(x, y - 1, 0), amount));
      }
      if (region.inRegion(x, y + 1)) {
        relax(i + region.w, x, y + 1, wireCostV(prices, g.vIndex(x, y, 0), amount));
      }
    }
  }
}

// bidirMSMV, part 7: the next statements of the test
template <class T0, class T1> void bidirMSMVPart7(T0 &nf, T1 &nb) {
  gBidirSearches.fetch_add(1, std::memory_order_relaxed);
  gBidirFwd.fetch_add(nf, std::memory_order_relaxed);
  gBidirBwd.fetch_add(nb, std::memory_order_relaxed);
}

// bidirMSMV, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3> void bidirMSMVPart8(T0 &region, T1 &meetF, T2 &meetB, T3 &nodes) {
  for (int i = meetF; i != -1; i = region.parent[i]) {
    nodes.push_back(i);
  }
  std::reverse(nodes.begin(), nodes.end());
  for (int i = meetB; i != -1; i = region.parentB[i]) {
    nodes.push_back(i);
  }
}

// bidirMSMV, part 9: the next statements of the test
template <class T0, class T1, class T2> void bidirMSMVPart9(T0 &region, T1 &nodes, T2 &end) {
  for (size_t k = 0; k < nodes.size(); ++k) {
    if (region.sinkAt(nodes[k]) >= 0) {
      end = k;
      break;
    }
  }
}

// bidirMSMV, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3> void bidirMSMVPart10(T0 &region, T1 &nodes, T2 &end, T3 &begin) {
  for (size_t k = 0; k <= end; ++k) {
    if (region.peek(nodes[k]) == 0.0 && region.parent[nodes[k]] == -1) {
      begin = k;
    }
  }
}
