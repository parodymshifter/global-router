// pd39_core10.h -- part 10 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 9161-9984 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

#include "pd39_slow_batched.h"

// pd37route: the thread count (PD37ROUTE_THREADS) and a fixed pool of
// workers. run(n, f) calls f(i) for every i in [0, n), on the pool and the
// calling thread, and returns when all calls have returned; f must not
// depend on which thread runs it or in what order.
int gThreads = 1;

/// A pool of worker threads, kept from one call to the next.
class WorkerPool {
public:
  /// Starts a worker pool of n threads, the caller's included.
  explicit WorkerPool(int n) : n_(std::max(1, n)) {
    for (int t = 1; t < n_; ++t) {
      workers_.emplace_back([this] { loop(); });
    }
  }
  /// Stops the worker pool's threads and joins them.
  ~WorkerPool() {
    {
      std::lock_guard<std::mutex> lk(m_);
      stop_ = true;
      ++gen_;
    }
    cv_.notify_all();
    for (std::thread &w : workers_) {
      w.join();
    }
  }
  /// The size of the pool in threads.
  int size() const { return n_; }
  /// pd39route (Part 127): one caller at a time. A second caller (another
  /// thread, or a task already running on the pool) runs its calls inline
  /// instead -- results never depend on which thread runs what.
  void run(size_t n, const std::function<void(size_t)> &f) {
    if (!tryRun(n, f, kChunk)) {
      for (size_t i = 0; i < n; ++i) {
        f(i);
      }
    }
  }
  /// Calls f(i) for every i in [0, n), handing out `chunk` indices at a
  /// time; false (nothing run) if the pool is already in use.
  bool tryRun(size_t n, const std::function<void(size_t)> &f, size_t chunk) {
    bool idle = false;
    if (!busy_.compare_exchange_strong(idle, true)) {
      return false;
    }
    if (n_ <= 1 || n < 2) {
      for (size_t i = 0; i < n; ++i) {
        f(i);
      }
      busy_.store(false);
      return true;
    }
    {
      std::lock_guard<std::mutex> lk(m_);
      f_ = &f;
      total_ = n;
      chunk_ = std::max<size_t>(1, chunk);
      next_.store(0);
      active_ = n_ - 1;
      ++gen_;
    }
    cv_.notify_all();
    work();
    {
      std::unique_lock<std::mutex> lk(m_);
      done_.wait(lk, [&] { return active_ == 0; });
      f_ = nullptr;
    }
    busy_.store(false);
    return true;
  }

private:
  static constexpr size_t kChunk = 8;
  void work() {
    const size_t chunk = chunk_;
    while (true) {
      size_t b = next_.fetch_add(chunk);
      if (b >= total_) {
        return;
      }
      size_t e = std::min(total_, b + chunk);
      for (size_t i = b; i < e; ++i) {
        (*f_)(i);
      }
    }
  }
  void loop() {
    unsigned long seen = 0;
    while (true) {
      {
        std::unique_lock<std::mutex> lk(m_);
        cv_.wait(lk, [&] { return gen_ != seen; });
        seen = gen_;
        if (stop_) {
          return;
        }
      }
      work();
      {
        std::lock_guard<std::mutex> lk(m_);
        if (--active_ == 0) {
          done_.notify_one();
        }
      }
    }
  }
  int n_;
  std::vector<std::thread> workers_;
  std::mutex m_;
  std::condition_variable cv_, done_;
  const std::function<void(size_t)> *f_ = nullptr;
  size_t total_ = 0;
  size_t chunk_ = kChunk;
  std::atomic<bool> busy_{false};
  std::atomic<size_t> next_{0};
  int active_ = 0;
  unsigned long gen_ = 0;
  bool stop_ = false;
};

inline WorkerPool &workerPool() {
  static std::unique_ptr<WorkerPool> pool;
  if (!pool || pool->size() != std::max(1, gThreads)) {
    pool = std::make_unique<WorkerPool>(gThreads);
  }
  return *pool;
}

// pd39route (Part 127): f(t) for t in [0, T), all T at once -- on the
// persistent pool when it has T workers and is free (every production call:
// T = PD37ROUTE_THREADS), else on T fresh threads as before (self-tests that
// choose their own count; a pool already busy on another thread). Instruments
// (Part 126) counted 1147 thread creations in 20 s of a fast08 run when every
// batch started its own.
inline void runOnThreads(int T, const std::function<void(size_t)> &f) {
  if (T <= 1) {
    if (T == 1) {
      f(0);
    }
    return;
  }
  if (gThreads == T && workerPool().tryRun(static_cast<size_t>(T), f, 1)) {
    return;
  }
  std::vector<std::thread> th;
  for (int t = 1; t < T; ++t) {
    th.emplace_back(f, static_cast<size_t>(t));
  }
  f(0);
  for (std::thread &x : th) {
    x.join();
  }
}

// pd37route, self-tests only: every net in one batch, run sequentially in
// reverse -- an order that ignores overlap, to prove a fixture depends on it.
bool gCommuteTestIgnoreOverlap = false;

// pd37route: a net's box, in tiles (inclusive), and the commuting batches.
// gCommuteCell: the coarse cell, in tiles, overlap is tested on.
int gCommuteCell = 4; // PD37ROUTE_CELL
// pd39route (Part 132): PD39ROUTE_LA_CRIT (below) -- critical path first.
// pd39route (Part 129): PD39ROUTE_LA_CELL, the cell (tiles) of layer
// assignment's round-0 dependency graph only; 0 = PD37ROUTE_CELL. A pure
// schedule setting -- a coarser cell only adds dependencies, and the routes
// are the same under any graph that orders every overlapping pair.
int gLaCell = 0;
// pd39route (Part 132): PD39ROUTE_LA_CRIT=1 runs layer assignment's round-0
// graph critical path first, each net's work estimated as 1 + its pins +
// its 2D route's tile edges. 0 (default) = lowest position first. A pure
// schedule setting, like PD39ROUTE_LA_CELL.
int gLaCrit = 0;

// pd38route: PD38ROUTE_SLOW_SPREAD. The escalated nets, reordered so that
// consecutive positions come from different tiles of `tile` x `tile`
// GCells (by route-box center): round-robin over the non-empty tiles, in
// order of each tile's first net, each tile's nets in their own order.
// Consecutive nets tend to sit together; a batch of them lands on one
// hotspot, every member sees the same overflow at the batch start and
// reroutes, and most collide. Spread out, a batch's members rarely
// overlap, and a hotspot's nets fall in successive batches, each seeing
// the clearing the earlier ones did.
inline std::vector<size_t> spreadByTile(const RoutingGrid &g, const std::vector<RoutedNet> &nets,
                                 const std::vector<size_t> &cand, int tile) {
  if (tile <= 0 || cand.size() < 2) {
    return cand;
  }
  const int tx = (g.nx + tile - 1) / tile;
  std::vector<int> slotOf(static_cast<size_t>(tx) * ((g.ny + tile - 1) / tile), -1);
  std::vector<std::vector<size_t>> lists;
  for (size_t i : cand) {
    NetBox b = netBoxOf(g, nets[i]);
    size_t key = static_cast<size_t>((b.y0 + b.y1) / 2 / tile) * tx + (b.x0 + b.x1) / 2 / tile;
    if (slotOf[key] < 0) {
      slotOf[key] = static_cast<int>(lists.size());
      lists.emplace_back();
    }
    lists[slotOf[key]].push_back(i);
  }
  std::vector<size_t> out;
  out.reserve(cand.size());
  for (size_t r = 0; out.size() < cand.size(); ++r) {
    for (const auto &l : lists) {
      if (r < l.size()) {
        out.push_back(l[r]);
      }
    }
  }
  return out;
}

/// The A1 replay of one region round (Part 157, trace only): the round's nets and the counters to put back.
struct RegionA1Replay {
  const RegionRoundJob &job;           ///< the round's job
  std::vector<RoutedNet> sub = {};     ///< sub: copies of the round's nets, the subset replayed
  const long long popsSaved = gSearchPops; ///< the search pops before the replay
  const long long before = totalOverflow(job.g, job.usage); ///< the overflow before the round

  /// Reroutes one copy as the round would.
  void reroute(Usage &u, SearchRegion &reg, RoutedNet &rn) const {
    gA1Dry = true;
    bool done = false;
    if (job.pieces) {
      done = rerouteNetPieces({job.g, u, job.prices, job.lp, reg}, rn, job.margin, AcceptMode::kKeep, job.box).ok;
    }
    if (!done) {
      rn.boxMargin = job.margin;
      routeNetSlowMSMV(job.g, job.prices, u, job.lp, reg, 0.0, rn);
    }
    gA1Dry = false;
  }
  /// The run: replays the round in batches of B nets in the given order, and reports it.
  void run(size_t B, const std::vector<size_t> &order, const char *orderName) const {
    std::vector<RoutedNet> work = sub;
    Usage live = job.usage;
    std::vector<int> outs; // the replay needs no result per net
    const auto t0 = std::chrono::steady_clock::now();
    const SlowBatchReport br = runSlowBatched({job.g, work, order, live}, {gThreads, B}, outs,
                                              [&](Usage &u, SearchRegion &reg, RoutedNet &rn, int &) { reroute(u, reg, rn); }, [](size_t) {});
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const long long wasted = br.popsAll - (gSearchPops - popsSaved);
    gSearchPops = popsSaved;
    std::cerr << "region A1 round " << job.round << " batched B " << B << " " << orderName << ": "
              << sub.size() << " nets, " << br.batches << " batches, committed " << br.committed << ", unchanged "
              << br.unchanged << ", carried " << br.carried << " ("
              << 100.0 * double(br.carried) / double(sub.size()) << "% of nets), search pops " << br.popsAll
              << " (thrown away on carried searches " << 100.0 * double(wasted) / double(std::max(1LL, br.popsAll))
              << "%), " << secs << " s on " << gThreads << " threads, overflow " << before << " -> "
              << totalOverflow(job.g, live) << "\n";
  }
};

// Part 157 (trace only): one region round replayed through runSlowBatched on copies of the round's start (the
// round's nets and the usage), for batches of 64 and 256 in net order and spread over 64 x 64 tiles (the
// slow tier's fast08 settings). Reports the share carried as conflicts, the search work thrown away on them, the
// replay's wall time on gThreads threads, and the overflow the batched round would end at -- against which the
// sequential round's own line (printed after it) compares. The calling thread's search counters and trace are
// restored, so the stage's work-gated stops see exactly the sequential work.
inline void regionA1Replay(const RegionRoundJob &job) {
  if (job.list.empty()) {
    return;
  }
  const SearchTraceStats traceSaved = gSearchTrace;
  RegionA1Replay replay{job};
  for (size_t i : job.list) {
    replay.sub.push_back(job.nets[i]);
  }
  std::vector<size_t> netOrder(replay.sub.size());
  std::iota(netOrder.begin(), netOrder.end(), size_t(0));
  const std::vector<size_t> spread = spreadByTile(job.g, replay.sub, netOrder, 64);
  for (size_t B : {size_t(64), size_t(256)}) {
    replay.run(B, netOrder, "net order");
    replay.run(B, spread, "spread 64");
  }
  gSearchPops = replay.popsSaved;
  gSearchTrace = traceSaved;
}

/// Reroutes one net of a batched round on usage u; returns the pieces rerouted, 1 for a whole net, 0 when it was left alone.
inline int rerouteBatchedNet(const RegionRoundJob &job, Usage &u, SearchRegion &reg, RoutedNet &rn) {
  if (job.round > 0 && !netOverflowed(job.g, u, rn)) { // as the sequential loop: no longer overflowed, left alone
    return 0;
  }
  /// Part 197 (trace)
  struct Mark {
    /// Marks this thread as inside a region task.
    Mark() { gRegionTaskHere = true; }
    /// Clears the mark.
    ~Mark() { gRegionTaskHere = false; }
  } mark;
  if (job.pieces) {
    const PieceStats ps = rerouteNetPieces({job.g, u, job.prices, job.lp, reg}, rn, job.margin, AcceptMode::kKeep, job.box);
    if (ps.ok) {
      return ps.pieces;
    }
  }
  rn.boxMargin = job.margin;
  routeNetSlowMSMV(job.g, job.prices, u, job.lp, reg, 0.0, rn);
  return 1;
}

/// Part 160: what a net's reroute can read: its box plus the search margin.
inline NetBox regionReadBox(const RoutingGrid &g, const RoutedNet &rn, int margin) {
  const NetBox b = netBoxOf(g, rn);
  return NetBox{std::max(0, b.x0 - margin), std::max(0, b.y0 - margin), std::min(g.nx - 1, b.x1 + margin),
                std::min(g.ny - 1, b.y1 + margin)};
}

/// Copies the batches' counts and times from their report to the round's statistics.
inline void copyBatchReport(const SlowBatchReport &br, RegionBatchStats &st) {
  st.batches = br.batches;
  st.committed = br.committed;
  st.unchanged = br.unchanged;
  st.carried = br.carried;
  st.searchS = br.searchS;
  st.commitS = br.commitS;
  st.syncS = br.syncS;
  st.taskS = br.taskS;
  st.longestS = br.longestS;
}

inline RegionBatchStats regionBatchedRound(const RegionRoundJob &job, const RegionBatching &batching) {
  RegionBatchStats st;
  if (job.list.empty()) {
    return st;
  }
  const std::vector<size_t> order = batching.spread > 0 ? spreadByTile(job.g, job.nets, job.list, batching.spread) : job.list;
  std::vector<NetBox> readBox;
  std::vector<double> weight; // Part 164: the box's area, the work estimate that starts the biggest searches first
  for (size_t i : order) {
    const NetBox b = regionReadBox(job.g, job.nets[i], job.margin);
    weight.push_back(static_cast<double>(b.x1 - b.x0 + 1) * (b.y1 - b.y0 + 1));
    if (batching.boxRule) {
      readBox.push_back(b);
    }
  }
  std::vector<int> outs; // per reroute: what it returned
  st.threads = batchThreads();
  const SlowBatchReport br = runSlowBatched(
      {job.g, job.nets, order, job.usage},
      {st.threads, static_cast<size_t>(batching.B), gSlowBatchLpt ? &weight : nullptr, batching.boxRule ? &readBox : nullptr}, outs,
      [&](Usage &u, SearchRegion &reg, RoutedNet &rn, int &out) { out = rerouteBatchedNet(job, u, reg, rn); }, [](size_t) {});
  st.rerouted = std::accumulate(outs.begin(), outs.end(), 0LL);
  copyBatchReport(br, st);
  return st;
}

// Batches of positions 0..boxes.size()-1, taken in order: each position goes
// in the first batch after the last batch holding an earlier position whose
// box shares a coarse cell (cell x cell tiles) with its own. Positions in
// one batch have disjoint boxes; overlapping positions keep their order.
inline std::vector<std::vector<size_t>> commutingBatches(const std::vector<NetBox> &boxes, int nx, int ny, int cell) {
  const int cw = (nx + cell - 1) / cell, ch = (ny + cell - 1) / cell;
  std::vector<int> last(static_cast<size_t>(cw) * ch, -1);
  std::vector<std::vector<size_t>> batches;
  for (size_t k = 0; k < boxes.size(); ++k) {
    const NetBox &bx = boxes[k];
    int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(nx - 1, bx.x1) / cell;
    int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(ny - 1, bx.y1) / cell;
    int b = 0;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        b = std::max(b, last[static_cast<size_t>(cy) * cw + cx] + 1);
      }
    }
    if (static_cast<size_t>(b) == batches.size()) {
      batches.emplace_back();
    }
    batches[b].push_back(k);
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        last[static_cast<size_t>(cy) * cw + cx] = b;
      }
    }
  }
  return batches;
}

// pd37route: the commuting order as a dependency graph instead of batch
// barriers. Position k depends on the last earlier position to cover each
// coarse cell of its box (so, transitively, on every earlier overlapping
// position); f(k) runs once all of those have finished, on any of the
// pool's threads, so a long net holds back only the nets that overlap it.
// Every position sees exactly what it would have in sequential order.
// Returns the number of dependency edges.
// pd37route: position k's coarse cells come from cellsOf(k, out) -- called
// once per position, in order, while the graph is built, so no position's
// list is kept (a die-spanning box covers tens of thousands of cells).
using CellsOfFn = std::function<void(size_t, std::vector<uint32_t> &)>;
size_t runCommutingDagFn(size_t n, size_t nCells, const CellsOfFn &cellsOf, int threads,
                         const std::function<void(size_t)> &f,
                         const std::function<double(size_t)> *weight = nullptr);
/// pd38route: the graph built once and run any number of times (the 3D
/// passes run the same positions; a box only shrinks when its net is
/// rerouted, so the first pass's graph orders every pair that can overlap
/// later -- more edges than needed, never fewer).
struct CommutingDagPlan {
  size_t n = 0, edges = 0; ///< positions (n) and edges
  std::vector<uint32_t> succStart, succ, indeg; ///< each position's successors (succ) in CSR form, and its predecessors' number (indeg)
  /// pd39route (Part 132): priorities (prio); when set, each position's bottom level -- its own
  /// estimated work plus the longest estimated chain of work after it -- and
  /// the scheduler runs the ready position with the largest first (critical
  /// path first), not the lowest. Order only: the routes are the same.
  std::vector<float> prio;
};
CommutingDagPlan buildCommutingDag(size_t n, size_t nCells, const CellsOfFn &cellsOf);
void setCriticalPathPriority(CommutingDagPlan &plan, const std::function<double(size_t)> &weight);
void runCommutingDagPlan(const CommutingDagPlan &plan, int threads, const std::function<void(size_t)> &f);

inline size_t runCommutingDag(const std::vector<NetBox> &boxes, int nx, int ny, int cell, int threads,
                       const std::function<void(size_t)> &f) {
  const int cw = (nx + cell - 1) / cell, ch = (ny + cell - 1) / cell;
  return runCommutingDagFn(
      boxes.size(), static_cast<size_t>(cw) * ch,
      [&](size_t k, std::vector<uint32_t> &out) {
        const NetBox &bx = boxes[k];
        int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(nx - 1, bx.x1) / cell;
        int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(ny - 1, bx.y1) / cell;
        for (int cy = cy0; cy <= cy1; ++cy) {
          for (int cx = cx0; cx <= cx1; ++cx) {
            out.push_back(static_cast<uint32_t>(cy * cw + cx));
          }
        }
      },
      threads, f);
}

// Runs the commuting DAG. The graph: position k depends on the last earlier position listing each
// of its cells (duplicates in a list are harmless).
inline size_t runCommutingDagFn(size_t n, size_t nCells, const CellsOfFn &cellsOf, int threads,
                         const std::function<void(size_t)> &f, const std::function<double(size_t)> *weight) {
  CommutingDagPlan plan = buildCommutingDag(n, nCells, cellsOf);
  if (weight) {
    setCriticalPathPriority(plan, *weight);
  }
  runCommutingDagPlan(plan, threads, f);
  return plan.edges;
}

// pd39route (Part 132): the critical path priority: bottom levels, latest position first (every edge
// runs from a lower position to a higher one).
inline void setCriticalPathPriority(CommutingDagPlan &plan, const std::function<double(size_t)> &weight) {
  const size_t n = plan.n;
  std::vector<double> bl(n, 0.0);
  for (size_t k = n; k-- > 0;) {
    double after = 0;
    for (uint32_t e = plan.succStart[k]; e < plan.succStart[k + 1]; ++e) {
      after = std::max(after, bl[plan.succ[e]]);
    }
    bl[k] = std::max(0.0, weight(k)) + after;
  }
  plan.prio.assign(bl.begin(), bl.end());
}

/// pd39route (Part 132): the scheduler's ready order. With priorities, the
/// largest bottom level first, ties to the lower position; without, the
/// lowest position first (pd37route's order).
struct DagReadyOrder {
  const float *prio = nullptr; ///< the priorities (prio), or null
  /// true: a runs after b
  bool operator()(uint32_t a, uint32_t b) const {
    if (prio && prio[a] != prio[b]) {
      return prio[a] < prio[b];
    }
    return a > b;
  }
};
