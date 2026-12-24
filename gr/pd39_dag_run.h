// pd39_dag_run.h -- running a dependency graph (DAG) of tasks on several threads; split out of pd39_core11.h in Part 298 (2026-12-23),
// where it became structures instead of functions passing its variables along. Included once, by pd39_core11.h, at the place the code
// used to stand; not a standalone header.

#pragma once

/// One run of a dependency graph (DAG): what its workers share.
struct DagRun {
  const CommutingDagPlan &plan;          ///< the graph (plan)
  const std::function<void(size_t)> &f;  ///< the task (f), called once per position
  const bool trace;                      ///< whether to time the tasks for the trace
  const size_t n = plan.n;               ///< the number of positions (n)
  const float *prio = plan.prio.size() == n && n ? plan.prio.data() : nullptr; ///< the priorities (prio), or null
  const DagReadyOrder better{prio};      ///< which of two ready positions is the better one to run first
  std::vector<std::atomic<uint32_t>> waiting = std::vector<std::atomic<uint32_t>>(n); ///< per position: the tasks it is waiting for
  std::priority_queue<uint32_t, std::vector<uint32_t>, DagReadyOrder> ready{better}; ///< the ready positions, under m
  std::atomic<float> topPrio{-1.0f};     ///< the top ready position's priority
  std::mutex m = {};                     ///< the mutex (m) over the ready positions and the sleepers
  std::condition_variable cv = {};       ///< the condition variable (cv) sleepers wait on
  std::atomic<size_t> done{0};           ///< the tasks done; pd38route: atomic; the lock is taken only to queue or to finish
  int sleepers = 0;                      ///< the sleepers' number, under m
  std::atomic<size_t> readyN{0};         ///< the number of ready positions
  std::atomic<bool> finished{n == 0};    ///< whether the run is finished
  std::mutex statM = {};                 ///< the mutex over the statistics below (stat)
  std::vector<float> taskTime = std::vector<float>(trace ? n : 0); ///< trace: each task's time, for the critical path
  double sWork = 0, sWait = 0;           ///< trace: the seconds spent on work, and on waiting (wait)
  size_t sQueued = 0, sDirect = 0, sSleeps = 0; ///< trace: tasks from the queue (queued), handed on (direct), and sleeps

  /// Starts the run: queues the positions that wait for nothing.
  void start() {
    for (size_t k = 0; k < n; ++k) {
      waiting[k].store(plan.indeg[k], std::memory_order_relaxed);
      if (plan.indeg[k] == 0) {
        ready.push(static_cast<uint32_t>(k));
      }
    }
    topPrio.store(topOf());
    readyN.store(ready.size());
  }

  /// The top ready position's priority, or -1.
  float topOf() const { return prio && !ready.empty() ? prio[ready.top()] : -1.0f; }

  /// Takes the top ready position, under the lock.
  uint32_t popTop() {
    const uint32_t k = ready.top();
    ready.pop();
    return k;
  }
};

/// One worker of a dependency graph's run (DAG).
struct DagWorker {
  DagRun &r;                       ///< the run
  bool have = false;               ///< whether the worker holds (have) a position
  uint32_t k = 0;                  ///< that position (k)
  std::vector<uint32_t> freed = {}; ///< the positions its last task freed
  double tWork = 0, tWait = 0;     ///< trace: its seconds of work, and of waiting (wait)
  size_t nQueued = 0, nDirect = 0, nSleeps = 0; ///< trace: its tasks from the queue (queued), handed on (direct), and its sleeps
  using Clock = std::chrono::steady_clock; ///< the clock

  /// Adds the worker's counters to the run's totals when it ends.
  ~DagWorker() {
    guardedFlush(
        [this] {
          if (!r.trace) {
            return;
          }
          std::lock_guard<std::mutex> lk(r.statM);
          r.sWork += tWork;
          r.sWait += tWait;
          r.sQueued += nQueued;
          r.sDirect += nDirect;
          r.sSleeps += nSleeps;
        },
        "a slow-tier worker's counters");
  }

  /// The time now, when it is traced (stat).
  Clock::time_point statNow() const { return r.trace ? Clock::now() : Clock::time_point(); }

  /// Runs tasks until the run is done.
  void run() {
    while (true) {
      if (have) {
        nDirect += r.trace;
      } else if (!await()) {
        return; // done == n
      }
      const auto f0 = statNow();
      r.f(k);
      if (r.trace) {
        const double d = std::chrono::duration<double>(Clock::now() - f0).count();
        tWork += d;
        r.taskTime[k] = static_cast<float>(d);
      }
      finishTask();
    }
  }

  /// A worker with no task in hand waits for one: spins briefly, then sleeps on the condition variable until a position is ready
  /// or the plan is done. Takes the most urgent ready position into k; false when the plan is done and nothing is ready.
  bool await() {
    const auto w0 = statNow();
    for (int spin = 0;
         spin < 4000 && r.readyN.load(std::memory_order_acquire) == 0 && !r.finished.load(std::memory_order_acquire); ++spin) {
      std::this_thread::yield();
    }
    std::unique_lock<std::mutex> lk(r.m);
    while (r.ready.empty() && r.done.load(std::memory_order_acquire) < r.n) {
      ++r.sleepers;
      nSleeps += r.trace;
      r.cv.wait(lk);
      --r.sleepers;
    }
    if (r.trace) {
      tWait += std::chrono::duration<double>(Clock::now() - w0).count();
    }
    if (r.ready.empty()) {
      return false;
    }
    k = r.popTop();
    r.topPrio.store(r.topOf(), std::memory_order_relaxed);
    r.readyN.fetch_sub(1, std::memory_order_release);
    nQueued += r.trace;
    return true;
  }

  /// After task k: frees the positions that waited for it, keeps the best of them for this worker and queues the rest.
  void finishTask() {
    have = false;
    freed.clear();
    for (uint32_t e = r.plan.succStart[k]; e < r.plan.succStart[k + 1]; ++e) {
      if (r.waiting[r.plan.succ[e]].fetch_sub(1, std::memory_order_acq_rel) == 1) {
        freed.push_back(r.plan.succ[e]);
      }
    }
    // keep the best freed position for this thread (the lowest, or with
    // priorities the most urgent); queue the rest
    if (!freed.empty()) {
      k = takeBest();
      have = true;
    }
    // Part 132: a queued position more urgent than the kept one runs
    // first; the kept one goes to the queue.
    const bool swapTop = r.prio && have && r.prio[k] < r.topPrio.load(std::memory_order_relaxed);
    // pd38route: a task that frees nothing beyond the one this thread
    // keeps needs no lock (most do); sleepers recheck `done` under the
    // lock, and the last task takes it to wake them.
    const bool last = r.done.fetch_add(1, std::memory_order_acq_rel) + 1 == r.n;
    if (!freed.empty() || last || swapTop) {
      publish(swapTop, last);
    }
  }

  /// Removes and returns the best of the positions this task freed (the lowest, or with priorities the most urgent); the rest stay.
  uint32_t takeBest() {
    size_t lo = 0;
    for (size_t j = 1; j < freed.size(); ++j) {
      if (r.better(freed[lo], freed[j])) {
        lo = j;
      }
    }
    const uint32_t best = freed[lo];
    freed[lo] = freed.back();
    freed.pop_back();
    return best;
  }

  /// Publishes the freed positions in the queue (the kept one first swaps with a more urgent queued one when swapTop), marks the run finished after
  /// the last task, and wakes as many sleepers as there is work for.
  void publish(bool swapTop, bool last) {
    int wake = 0, asleep = 0;
    {
      std::lock_guard<std::mutex> lk(r.m);
      for (uint32_t s2 : freed) {
        r.ready.push(s2);
      }
      if (swapTop && !r.ready.empty() && r.better(k, r.ready.top())) {
        r.ready.push(k);
        k = r.popTop();
      }
      if (r.prio) {
        r.topPrio.store(r.topOf(), std::memory_order_relaxed);
      }
      r.readyN.fetch_add(freed.size(), std::memory_order_release);
      if (last) {
        r.finished.store(true, std::memory_order_release);
      }
      asleep = r.sleepers; // pd39route (Part 127): read under the lock (ThreadSanitizer: it was read after)
      wake = last ? asleep : std::min<int>(asleep, static_cast<int>(freed.size()));
    }
    if (wake >= asleep && wake > 0) {
      r.cv.notify_all();
      return;
    }
    for (int w = 0; w < wake; ++w) {
      r.cv.notify_one();
    }
  }
};

#include "pd39_dag_report.h"

inline void runCommutingDagPlan(const CommutingDagPlan &plan, int threads, const std::function<void(size_t)> &f) {
  DagRun r{plan, f, settings::get("PD37ROUTE_BATCH_TRACE") != nullptr};
  r.start();
  const auto tRun0 = std::chrono::steady_clock::now();
  runOnThreads(std::max(1, threads), [&](size_t) { // pd39route (Part 127): the pool
    DagWorker w{r};
    w.run();
  });
  if (r.trace) {
    DagReport{r, std::max(1, threads)}.print();
    std::cerr << "dependency graph: run " << std::chrono::duration<double>(std::chrono::steady_clock::now() - tRun0).count()
              << " s\n";
  }
}
