// pd39_core03.h -- part 3 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 3307-4206 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// Part 154: the search queue. A 4-ary min-heap with decrease-key, ordered by (priority, index) -- the same total
/// order the std::priority_queue it replaces used (priority, then index, then dist) -- so the searches expand the
/// same nodes in the same order:
///  - the old queue was lazy: an improved node was pushed again and its older, costlier entries popped later and
///    were skipped as stale (37% of all pops on real region-stage searches). Here a node holds one entry, moved up
///    in place when its distance improves (`pos`, kept in the SearchRegion), so the minimum entry is always the
///    old queue's minimum live one, and stale entries never pop;
///  - two entries with equal priority and index are the same node at the same distance; whichever pops first, the
///    search does the same thing;
///  - a node pushed again at an unchanged distance -- only a source listed twice; relaxations push strictly
///    shorter distances -- gets a second entry (`ghost`, not position-tracked), as the old queue had: the search
///    expanded it twice, and the expansion count drives the work-gated stops.
/// Why: Instruments found the search branch-bound (Part 153: 51% of its cycles discarded on mispredicted
/// branches, 1% waiting on memory), and the old queue took 58% of its time (Part 154). Here the order is one
/// integer key -- the priority's bits made order-preserving, then the index -- the smallest of four children is
/// picked by selects, not branches, and the storage is kept across searches.
struct SearchHeap {
  /// A heap item: a node and its priority.
  struct Item {
    double priority; ///< the priority: the smallest comes out first
    int index; ///< the node's index
  };
  /// Part 158: 16 bytes, no distance -- with decrease-key an entry's distance is always its node's current one
  /// (a duplicated source's too: 0), so the search reads it from the node. Four entries -- one node's children --
  /// fill one 64-byte line: the buffer is 64-byte aligned and the root sits at slot 3, so the children of heap
  /// position p (4p+1..4p+4) are slots 4p+4..4p+7.
  struct Entry {
    uint64_t key; ///< the key: orderedBits(priority)
    int index; ///< the node's index
    int ghost; ///< ghost entry (1): a second entry for a node already in the heap (a source listed twice; not in pos)
  };
  static_assert(sizeof(Entry) == 16, "four heap entries per 64-byte line");
  static constexpr size_t kOff = 3; ///< k off: the slot of the root
  int *pos = nullptr; ///< pos[node]: its entry's slot, -1 if none; valid for nodes the search has touched

  /// An empty search heap.
  SearchHeap() = default;
  /// a search heap is scratch storage: a copy starts empty
  SearchHeap(const SearchHeap &) {}
  /// Assigning a search heap copies nothing: it only empties this one.
  SearchHeap &operator=(const SearchHeap &o) {
    if (this != &o) {
      n_ = 0;
      pos = nullptr;
    }
    return *this;
  }
  /// Frees the search heap's storage.
  ~SearchHeap() { release(); }

  /// The bits of a double, ordered: as unsigned numbers they compare as the doubles do.
  static uint64_t orderedBits(double p) {
    p += 0.0; // -0.0 -> +0.0: they compare equal as doubles
    uint64_t u;
    std::memcpy(&u, &p, sizeof u);
    return u ^ ((0 - (u >> 63)) | 0x8000000000000000ULL); // negatives: flip all bits; others: flip the sign bit
  }
  /// The double from its ordered bits.
  static double fromOrdered(uint64_t u) {
    u = (u >> 63) ? (u ^ 0x8000000000000000ULL) : ~u;
    double p;
    std::memcpy(&p, &u, sizeof p);
    return p;
  }
  /// Whether entry a comes out before (is less than) b: by key, then index.
  static bool less(const Entry &a, const Entry &b) {
    return (a.key < b.key) | ((a.key == b.key) & (a.index < b.index));
  }
  /// Whether the heap is empty.
  bool empty() const { return n_ == 0; }
  /// The size of the heap, in entries.
  size_t size() const { return n_; }
  /// starts a new search: pos must read -1 for every node it has not pushed
  void start(int *positions) {
    n_ = 0;
    pos = positions;
  }
  /// The top item, the one with the least priority.
  Item top() const { return {fromOrdered(at(0).key), at(0).index}; }
  /// A relaxation's push (a strictly shorter distance than the node had): a node already in the heap has its key
  /// lowered in place. A source's push (`source`): a node already in the heap gets a second entry, as the lazy
  /// queue had (the search expands it twice; the expansion count drives the work-gated stops).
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
  /// The best (least) of the up to four children from c on, in a heap of n.
  size_t bestChild(size_t c, size_t n) const {
    if (c + 4 <= n) {
      const size_t b01 = less(at(c + 1), at(c)) ? c + 1 : c;
      const size_t b23 = less(at(c + 3), at(c + 2)) ? c + 3 : c + 2;
      return less(at(b23), at(b01)) ? b23 : b01;
    }
    size_t best = c;
    for (size_t k = c + 1; k < n; ++k) {
      best = less(at(k), at(best)) ? k : best;
    }
    return best;
  }
  /// Pops the top item.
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
      const size_t best = bestChild(c, n);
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

#include "search_region_shared.h"

/// The search region: a box of nodes with the distances, parents and queue of one search.
struct SearchRegion : RegionBox {
  std::vector<double> dist; ///< dist: distance per node, valid where stamp == generation
  std::vector<int> parent; ///< the parent each node was reached from
  std::vector<int> stamp; ///< stamp per node: the generation that last wrote it
  int generation = 0; ///< the generation: this search's number
  SearchHeap heap;               ///< Part 154: the heap: the search queue's storage, kept across searches
  std::vector<int> heapPos;      ///< Part 154: the heap position (slot) of each node (-1: none), reset with dist
  std::vector<int> sinkOf, sinkStamp; ///< Part 154: which sink a tile is, valid where sinkStamp == generation
  /// Part 197: the backward side of a two-ended search (PD39ROUTE_SEARCH_BIDIR), valid where stampB == generation
  std::vector<double> distB;
  std::vector<int> parentB, stampB, heapPosB; ///< the backward side's parent, stamp and heap position per node
  SearchHeap heapB; ///< the backward side's heap

  /// Resets the region to a box for a new search; bidir: with the backward side.
  void reset(int x0_, int y0_, int w_, int h_, int nLayers_, bool bidir = false) {
    const size_t needed = place(x0_, y0_, w_, h_, nLayers_);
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

  /// Part 154: coordsOf for a one-layer region (the 2D searches), one division
  void coordsOf2D(int i, int &x, int &y) const {
    const int q = i / w;
    y = y0 + q;
    x = x0 + (i - q * w);
  }
  /// Marks node i as sink s.
  void markSink(int i, int s) {
    sinkOf[i] = s;
    sinkStamp[i] = generation;
  }
  /// The sink at node i, or -1.
  int sinkAt(int i) const { return sinkStamp[i] == generation ? sinkOf[i] : -1; }

  /// The forward distance (dist) at node i.
  double distAt(int i) { return touch(i, dist, parent, stamp, heapPos); }
  /// Sets node i's forward distance (dist) d and parent p.
  void setDist(int i, double d, int p) {
    stamp[i] = generation;
    dist[i] = d;
    parent[i] = p;
  }
  /// Part 197: the backward side (B: distance, parent, stamp), and reads of either side that do not touch a node
  double distAtB(int i) { return touch(i, distB, parentB, stampB, heapPosB); }
  /// Sets node i's backward distance (dist) d and parent p.
  void setDistB(int i, double d, int p) {
    stampB[i] = generation;
    distB[i] = d;
    parentB[i] = p;
  }
  /// Peeks at node i's forward distance; infinity if not reached.
  double peek(int i) const { return stamp[i] == generation ? dist[i] : std::numeric_limits<double>::infinity(); }
  /// Peeks at node i's backward distance; infinity if not reached.
  double peekB(int i) const { return stampB[i] == generation ? distB[i] : std::numeric_limits<double>::infinity(); }

private:
  /// Touches node i: its distance on one side of the search; its first use in this search starts it at infinity, unqueued.
  double touch(int i, std::vector<double> &ds, std::vector<int> &from, std::vector<int> &seen, std::vector<int> &pos) const {
    if (seen[i] != generation) {
      seen[i] = generation;
      ds[i] = std::numeric_limits<double>::infinity();
      from[i] = -1;
      pos[i] = -1;
    }
    return ds[i];
  }
};

#include "pd39_slow_probe_state.h" // Part 321
#include "pd39_search_pair.h"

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

/// The result of one multi-source search (MSMV).
struct MSMVResult {
  bool found = false; ///< whether a path was found
  std::vector<PathNode> path; ///< the path's nodes
  int sinkIndex = -1; ///< the index of the sink reached
  bool boxLimited = false; ///< Part 138: the box may have kept a cheaper route out (see multiSourceDijkstra)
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
std::map<int, std::pair<double, double>> gRegionSpecTotal; // Part 236: region-spec totals: per B, pops and time units summed
std::mutex gRegionSpecMutex; // portfolio variants run region stages on other threads
std::vector<int> gRegionSpec; // Part 236: PD39ROUTE_REGION_SPEC window sizes (empty: off)
/// one window size's tally, per round
struct SpecWindow {
  int B = 0; ///< the window's size in nets (B)
  long long win = 0, inWin = 0, nets = 0, conflicts = 0; ///< windows (win), nets in the open one, nets seen, conflicts
  double pops = 0, conflictPops = 0, units = 0, winSum = 0, winMax = 0; ///< pops in all and by conflicts, time units, and the open window's sum and maximum of pops
  std::vector<long long> stamp; ///< stamp per tile: 1 + the window that last wrote it
};
// Part 138: set when a search's box may have limited it (MSMVResult::boxLimited, or the no-path retry);
// a caller clears it before a reroute and reads it after. Never read by routing itself.
thread_local bool gBoxLimited = false;
// Part 138 (trace only, PD39ROUTE_SEARCH_TRACE=1): per thread, what each successful search cost against
// what its heuristic expected. ratio = found cost / (hScale x Manhattan length from the path's source end
// to its sink); fill = pops / box cells. Buckets weight both by count and by pops (where the work is).
// Never read by routing.
bool gSearchTraceOn = false;
/// The search trace's tallies (stats), by ratio and by fill.
struct SearchTraceStats {
  static constexpr int kR = 6; ///< kR bins of the ratio: < 2, 2-10, 10-100, 100-1e3, >= 1e3, heuristic 0 (scale or length)
  static constexpr int kF = 4; ///< kF bins of the fill: < 0.1, 0.1-0.5, 0.5-0.9, >= 0.9
  long long n = 0, pops = 0; ///< searches (n) and pops
  long long nR[kR] = {}, popsR[kR] = {}, nF[kF] = {}, popsF[kF] = {}; ///< searches and pops per bin of the ratio (R) and of the fill (F)
  /// Adds one search: its ratio, whether its heuristic was zero, its fill and its pops p.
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

/// Part 153 (trace only): PD39ROUTE_SEARCH_DUMP=prefix,every,minpops writes every `every`-th region-stage search
/// that expanded at least `minpops` nodes as a binary instance (prefix.<n>.bin) -- the box, its 2D edge costs as the
/// search saw them, sources, sinks, the cost it found and its pops -- so a parallel scheme's ceiling can be measured
/// offline on real searches (gr/search_parallel_sim.py). Never read by routing.
/// Part 197: a fourth field `all` (prefix,every,minpops,all) samples every MSMV search of the run, not only the
/// sequential region stage's, and each instance's tail carries a fourth value: 1 if the search ran inside a region
/// stage's reroute, 2 inside a slow-tier batch, 0 elsewhere.
struct SearchDump {
  std::string prefix; ///< the prefix of the files written
  long long every = 0, minPops = 0; ///< write every so many searches, of those with at least the minimum of pops
  bool all = false; ///< whether all searches of the run are sampled, not only the region stage's
  std::atomic<long long> seen{0}, written{0}; ///< searches seen, and written
};
SearchDump gSearchDump;
thread_local bool gSearchDumpHere = false; // search dump on in this thread; set by the region stage around its reroutes
thread_local int gSlowTaskRoundHere = -1;  // Part 197 (trace): the slow round whose batch task this thread is in
thread_local bool gRegionTaskHere = false; // Part 197 (trace): this thread is in a batched region stage's task
// Part 157 (BEST_RESULTS_PLAN.md track A, step A1; trace only): PD39ROUTE_REGION_A1=r1,r2,... -- at the start of
// each listed round, path A's region stage replays the round's reroutes through the slow tier's batched
// executor (runSlowBatched: snapshots, commit in net order, "fresh" conflicts carried) on copies of its state,
// and measures the sequential round's exact dependency chain. Nothing of the replay is kept: routes are
// byte-identical with it on.
std::vector<int> gRegionA1Rounds;
thread_local bool gA1Dry = false; // inside a replay: run-wide counters are left alone
/// Part 165: the threads a batched region stage may use on this thread (0 = PD37ROUTE_THREADS). Portfolio
/// variants that run at once each get an equal share, instead of all the threads each (Part 163: four variants
/// at 8 threads each oversubscribed the machine). Results do not depend on the thread count.
/// Part 165: the late-stage portfolio's variants running at the same time share the machine's cores. Every
/// batched round asks again: cores / (variants still running), at most PD37ROUTE_THREADS -- so the threads of a
/// variant that has finished go to the ones still running. Batched results do not depend on the thread count.
struct ThreadShare {
  std::atomic<int> running{0}; ///< variants running now
  std::atomic<int> primary{0}; ///< Part 168: the primary path: 1 while path A's own variant runs beside speculative ones
};
thread_local ThreadShare *tShare = nullptr;
thread_local bool tPrimary = false; // Part 168: primary: this thread runs path A's own variant
extern int gThreads; // PD37ROUTE_THREADS, defined with the worker pool
inline int shareCores() {
  static const int cores = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
  return cores;
}
inline int batchThreads() {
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

/// Part 150: the wall-aware heuristic (PD39ROUTE_REGION_WALL_H=B[,from]). A route from (x, y) to a sink at (sx, sy)
/// crosses every column boundary between x and sx on some horizontal edge, and every row boundary between y and sy
/// on some vertical edge -- different edges -- so the sum, over those columns, of the cheapest horizontal edge in
/// the column, plus the same over the rows with vertical edges, is a lower bound on its remaining cost (Manhattan
/// distance x the cheapest edge anywhere is the special case). Consistent: a step along a horizontal edge changes
/// the bound by at most its column's minimum, which is at most that edge's cost. The minimum is taken over the rows
/// (columns) the search box covers, from a table of minima per block of B rows (columns), so a gapless congested
/// wall is charged in full while a cheap gap still counts as one. The table must stay a lower bound while costs
/// move: costs only fall when usage falls, so regionNegotiate rebuilds it at each round start and, before each
/// reroute, lowers the blocks on the net's current route to their cost without the net.
struct WallBound {
  int B = 0, nbx = 0, nby = 0, amount = 2; ///< the block size B, the blocks per direction (nbx, nby), and the amount a net takes
  std::vector<double> minH; ///< minH[x * nby + by]: cheapest H edge x -> x+1 in rows of block by
  std::vector<double> minV; ///< minV[y * nbx + bx]: cheapest V edge y -> y+1 in columns of block bx
  std::vector<double> P, Q; ///< per search: prefix sums of the column / row minima across the box
  int x0 = 0, y0 = 0;       ///< per search: x0, y0: the box origin P and Q are indexed from
  long long builds = 0, lowered = 0; ///< table builds, and blocks lowered
};
thread_local WallBound *gWall = nullptr;

inline void wallBuild(WallBound &wb, const RoutingGrid &g, const Prices &pr) {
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

/// Lowers a block's least cost m to v, when v is less.
inline void lowerBlock(WallBound &wb, double &m, double v) {
  if (v < m) {
    m = v;
    ++wb.lowered;
  }
}

// Lowers the blocks holding `charges`' edges to those edges' cost with the charges' own usage removed (what they
// will cost once the net is ripped up). `usage` is the live usage the prices read; restored before returning.
inline void wallLower(WallBound &wb, const RoutingGrid &g, const Prices &pr, Usage &usage,
               const std::vector<ChargeRecord> &charges) {
  for (const ChargeRecord &c : charges) {
    for (int t = c.a; t < c.b; ++t) {
      if (c.horizontal) {
        const size_t e = g.hIndex(t, c.cross, 0);
        usage.h[e] -= c.amount;
        const double v = wireCostH(pr, e, wb.amount);
        usage.h[e] += c.amount;
        lowerBlock(wb, wb.minH[static_cast<size_t>(t) * wb.nby + c.cross / wb.B], v);
      } else {
        const size_t e = g.vIndex(c.cross, t, 0);
        usage.v[e] -= c.amount;
        const double v = wireCostV(pr, e, wb.amount);
        usage.v[e] += c.amount;
        lowerBlock(wb, wb.minV[static_cast<size_t>(t) * wb.nbx + c.cross / wb.B], v);
      }
    }
  }
}

// The wall bound's prefix sums, per search: P[i] = sum of the column minima of columns x0 .. x0+i-1 over the box's rows; Q likewise for rows.
inline void wallPrefix(WallBound &wb, int x0, int y0, int x1, int y1) {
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

#include "pd39_bidir_search.h"
