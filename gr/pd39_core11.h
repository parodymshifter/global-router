// pd39_core11.h -- part 11 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 9985-10759 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// pd39route (Part 132), PD37ROUTE_BATCH_TRACE only: list scheduling replayed
// on measured task times -- `threads` workers, each idle one taking the best
// ready position under `order` -- so schedules can be compared free of the
// machine's other load. Returns the simulated finish time.
inline double simulateDagSchedule(const CommutingDagPlan &plan, const std::vector<float> &taskTime, int threads,
                           const DagReadyOrder &order, std::vector<double> *busyTime = nullptr) {
  const size_t n = plan.n;
  std::vector<uint32_t> waiting(plan.indeg.begin(), plan.indeg.end());
  std::priority_queue<uint32_t, std::vector<uint32_t>, DagReadyOrder> ready(order);
  for (size_t k = 0; k < n; ++k) {
    if (waiting[k] == 0) {
      ready.push(static_cast<uint32_t>(k));
    }
  }
  using Ev = std::pair<double, uint32_t>; // (finish time, position)
  std::priority_queue<Ev, std::vector<Ev>, std::greater<Ev>> running;
  double now = 0;
  int idle = std::max(1, threads);
  size_t done = 0;
  while (done < n) {
    while (idle > 0 && !ready.empty()) {
      uint32_t k = ready.top();
      ready.pop();
      running.push({now + taskTime[k], k});
      --idle;
    }
    if (running.empty()) {
      break; // unreachable for a valid graph
    }
    Ev ev = running.top();
    running.pop();
    if (busyTime) { // time spent with each number of busy workers
      busyTime->resize(static_cast<size_t>(std::max(1, threads)) + 1, 0.0);
      (*busyTime)[running.size() + 1] += ev.first - now;
    }
    now = ev.first;
    ++idle;
    ++done;
    for (uint32_t e = plan.succStart[ev.second]; e < plan.succStart[ev.second + 1]; ++e) {
      if (--waiting[plan.succ[e]] == 0) {
        ready.push(plan.succ[e]);
      }
    }
  }
  return now;
}

inline CommutingDagPlan buildCommutingDag(size_t n, size_t nCells, const CellsOfFn &cellsOf) {
  const auto tBuild0 = std::chrono::steady_clock::now(); // pd38route: PD37ROUTE_BATCH_TRACE timing
  std::vector<int64_t> last(nCells, -1);
  std::vector<uint32_t> predStart(n + 1, 0);
  std::vector<uint32_t> pred;
  std::vector<uint32_t> mine, cellsK;
  for (size_t k = 0; k < n; ++k) {
    mine.clear();
    cellsK.clear();
    cellsOf(k, cellsK);
    for (uint32_t c : cellsK) {
      int64_t &l = last[c];
      if (l >= 0 && static_cast<size_t>(l) != k) {
        mine.push_back(static_cast<uint32_t>(l));
      }
      l = static_cast<int64_t>(k);
    }
    std::sort(mine.begin(), mine.end());
    mine.erase(std::unique(mine.begin(), mine.end()), mine.end());
    pred.insert(pred.end(), mine.begin(), mine.end());
    predStart[k + 1] = static_cast<uint32_t>(pred.size());
  }
  std::vector<int64_t>().swap(last);
  // PD37ROUTE_BATCH_TRACE=1: the longest dependency chain (positions) --
  // the speedup's ceiling is n / chain at equal work. Diagnostics only.
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::vector<uint32_t> depth(n, 1);
    uint32_t longest = n ? 1 : 0;
    for (size_t k = 0; k < n; ++k) {
      for (uint32_t e = predStart[k]; e < predStart[k + 1]; ++e) {
        depth[k] = std::max(depth[k], depth[pred[e]] + 1);
      }
      longest = std::max(longest, depth[k]);
    }
    std::cerr << "dependency graph: " << n << " positions, " << pred.size() << " edges, longest chain " << longest
              << " (n / chain " << (longest ? static_cast<double>(n) / longest : 0.0) << ")\n";
  }
  // successors (CSR) and remaining-dependency counts
  std::vector<uint32_t> succStart(n + 1, 0), succ(pred.size());
  for (uint32_t p : pred) {
    ++succStart[p + 1];
  }
  for (size_t k = 0; k < n; ++k) {
    succStart[k + 1] += succStart[k];
  }
  {
    std::vector<uint32_t> fill(succStart.begin(), succStart.end() - 1);
    for (size_t k = 0; k < n; ++k) {
      for (uint32_t e = predStart[k]; e < predStart[k + 1]; ++e) {
        succ[fill[pred[e]]++] = static_cast<uint32_t>(k);
      }
    }
  }
  CommutingDagPlan plan;
  plan.n = n;
  plan.edges = pred.size();
  plan.indeg.resize(n);
  for (size_t k = 0; k < n; ++k) {
    plan.indeg[k] = predStart[k + 1] - predStart[k];
  }
  plan.succStart = std::move(succStart);
  plan.succ = std::move(succ);
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::cerr << "dependency graph: build "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - tBuild0).count() << " s\n";
  }
  return plan;
}

// runCommutingDagPlan, part 1: the next statements of the test
template <class T0, class T1, class T2> void runCommutingDagPlanPart1(T0 &plan, T1 &n, T2 &waiting) {
  for (size_t k = 0; k < n; ++k) {
    waiting[k].store(plan.indeg[k], std::memory_order_relaxed);
  }
}

// runCommutingDagPlan, part 2: the next statements of the test
template <class T0, class T1, class T2> void runCommutingDagPlanPart2(T0 &n, T1 &waiting, T2 &ready) {
  for (size_t k = 0; k < n; ++k) {
    if (waiting[k].load(std::memory_order_relaxed) == 0) {
      ready.push(static_cast<uint32_t>(k));
    }
  }
}

/// A worker with no task in hand waits for one: spins briefly, then sleeps on the condition variable until a position is ready
/// or the plan is done. Takes the most urgent ready position into k; false when the plan is done and nothing is ready.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10,
          class T11, class T12, class T13, class T14, class T15>
static bool runCommutingDagPlanAwait(T0 &dagTrace, T1 &statNow, T2 &readyN, T3 &finished, T4 &m, T5 &ready, T6 &done, T7 &n,
                                     T8 &sleepers, T9 &cv, T10 &nSleeps, T11 &tWait, T12 &k, T13 &topPrio, T14 &topOf,
                                     T15 &nQueued) {
  const auto w0 = statNow();
  for (int spin = 0;
       spin < 4000 && readyN.load(std::memory_order_acquire) == 0 && !finished.load(std::memory_order_acquire); ++spin) {
    std::this_thread::yield();
  }
  std::unique_lock<std::mutex> lk(m);
  while (ready.empty() && done.load(std::memory_order_acquire) < n) {
    ++sleepers;
    if (dagTrace) {
      ++nSleeps;
    }
    cv.wait(lk);
    --sleepers;
  }
  if (dagTrace) {
    tWait += std::chrono::duration<double>(std::chrono::steady_clock::now() - w0).count();
  }
  if (ready.empty()) {
    return false;
  }
  k = ready.top();
  ready.pop();
  topPrio.store(topOf(), std::memory_order_relaxed);
  readyN.fetch_sub(1, std::memory_order_release);
  if (dagTrace) {
    ++nQueued;
  }
  return true;
}

/// Removes and returns the best of the positions this task freed (the lowest, or with priorities the most urgent); the rest stay.
template <class T0, class T1>
static uint32_t runCommutingDagPlanTakeBest(T0 &freed, T1 &better) {
  size_t lo = 0;
  for (size_t j = 1; j < freed.size(); ++j) {
    if (better(freed[lo], freed[j])) {
      lo = j;
    }
  }
  const uint32_t best = freed[lo];
  freed[lo] = freed.back();
  freed.pop_back();
  return best;
}

/// Under the lock: queues the positions this task freed (the kept one first swaps with a more urgent queued one when swapTop),
/// refreshes the top priority and the ready count, marks the plan finished after the last task, and says how many sleepers
/// to wake (asleep = the sleepers, read under the lock; wake = how many of them there is work for).
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10,
          class T11, class T12, class T13, class T14>
static void runCommutingDagPlanPublish(T0 &m, T1 &freed, T2 &swapTop, T3 &last, T4 &ready, T5 &better, T6 &k, T7 &prio,
                                       T8 &topPrio, T9 &topOf, T10 &readyN, T11 &finished, T12 &sleepers, T13 &asleep,
                                       T14 &wake) {
  std::lock_guard<std::mutex> lk(m);
  for (uint32_t s2 : freed) {
    ready.push(s2);
  }
  if (swapTop && !ready.empty() && better(k, ready.top())) {
    ready.push(k);
    k = ready.top();
    ready.pop();
  }
  if (prio) {
    topPrio.store(topOf(), std::memory_order_relaxed);
  }
  readyN.fetch_add(freed.size(), std::memory_order_release);
  if (last) {
    finished.store(true, std::memory_order_release);
  }
  asleep = sleepers; // pd39route (Part 127): read under the lock (ThreadSanitizer: it was read after)
  wake = std::min<int>(asleep, static_cast<int>(freed.size()));
  if (last) {
    wake = asleep;
  }
}

// runCommutingDagPlanLambdaWorker: the body of the helper worker of runCommutingDagPlan.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23> auto runCommutingDagPlanLambdaWorker(T0 &f, T1 &n, T2 &succStart, T3 &succ, T4 &waiting, T5 &prio, T6 &better, T7 &ready, T8 &topOf, T9 &topPrio, T10 &m, T11 &cv, T12 &done, T13 &sleepers, T14 &readyN, T15 &finished, T16 &dagTrace, T17 &statM, T18 &taskTime, T19 &sWork, T20 &sWait, T21 &sQueued, T22 &sDirect, T23 &sSleeps) {
  bool have = false;
  uint32_t k = 0;
  std::vector<uint32_t> freed;
  double tWork = 0, tWait = 0;
  size_t nQueued = 0, nDirect = 0, nSleeps = 0;
  auto statNow = [&]() { return dagTrace ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point(); };
  /// Adds a worker's counters to the totals when the worker ends (flush).
  struct Flush {
    std::function<void()> f; ///< f, the function that adds them
    /// Runs it (flush).
    ~Flush() { guardedFlush(f, "a slow-tier worker's counters"); }
  } flush{[&]() {
    if (!dagTrace) {
      return;
    }
    std::lock_guard<std::mutex> lk(statM);
    sWork += tWork;
    sWait += tWait;
    sQueued += nQueued;
    sDirect += nDirect;
    sSleeps += nSleeps;
  }};
  while (true) {
    if (have && dagTrace) {
      ++nDirect;
    }
    if (!have) {
      if (!runCommutingDagPlanAwait(dagTrace, statNow, readyN, finished, m, ready, done, n, sleepers, cv, nSleeps, tWait,
                                    k, topPrio, topOf, nQueued)) {
        return; // done == n
      }
      have = true;
    }
    const auto f0 = statNow();
    f(k);
    if (dagTrace) {
      double d = std::chrono::duration<double>(std::chrono::steady_clock::now() - f0).count();
      tWork += d;
      taskTime[k] = static_cast<float>(d);
    }
    have = false;
    freed.clear();
    for (uint32_t e = succStart[k]; e < succStart[k + 1]; ++e) {
      if (waiting[succ[e]].fetch_sub(1, std::memory_order_acq_rel) == 1) {
        freed.push_back(succ[e]);
      }
    }
    // keep the best freed position for this thread (the lowest, or with
    // priorities the most urgent); queue the rest
    if (!freed.empty()) {
      k = runCommutingDagPlanTakeBest(freed, better);
      have = true;
    }
    // Part 132: a queued position more urgent than the kept one runs
    // first; the kept one goes to the queue.
    const bool swapTop = prio && have && prio[k] < topPrio.load(std::memory_order_relaxed);
    int wake = 0, asleep = 0;
    // pd38route: a task that frees nothing beyond the one this thread
    // keeps needs no lock (most do); sleepers recheck `done` under the
    // lock, and the last task takes it to wake them.
    const bool last = done.fetch_add(1, std::memory_order_acq_rel) + 1 == n;
    if (!freed.empty() || last || swapTop) {
      runCommutingDagPlanPublish(m, freed, swapTop, last, ready, better, k, prio, topPrio, topOf, readyN, finished,
                                 sleepers, asleep, wake);
    }
    if (wake >= asleep && wake > 0) {
      cv.notify_all();
    } else {
      for (int w = 0; w < wake; ++w) {
        cv.notify_one();
      }
    }
  }
}

// runCommutingDagPlan, part 3: the next statements of the test
template <class T0, class T1> void runCommutingDagPlanPart3(T0 &threads, T1 &worker) {
  runOnThreads(std::max(1, threads), [&](size_t) { worker(); }); // pd39route (Part 127): the pool
}

// runCommutingDagPlanPart4Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runCommutingDagPlanPart4CasePart1(T0 &sWork, T1 &sWait, T2 &sQueued, T3 &sDirect, T4 &sSleeps) {
  std::cerr << "dependency graph: workers' task time " << sWork << " s, waiting " << sWait << " s ("
            << sSleeps << " sleeps); tasks from the queue " << sQueued << ", handed on directly " << sDirect << "\n";
}

// runCommutingDagPlanPart4Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void runCommutingDagPlanPart4CasePart2(T0 &threads, T1 &n, T2 &succStart, T3 &succ, T4 &taskTime, T5 &sWork, T6 &start, T7 &from, T8 &cp, T9 &cpEnd) {
  for (size_t k = 0; k < n; ++k) {
    double fin = start[k] + taskTime[k];
    if (fin > cp) {
      cp = fin;
      cpEnd = k;
    }
    for (uint32_t e = succStart[k]; e < succStart[k + 1]; ++e) {
      if (fin > start[succ[e]]) {
        start[succ[e]] = fin;
        from[succ[e]] = static_cast<int64_t>(k);
      }
    }
  }
  { // Part 132: what the critical path is made of
    std::vector<float> onPath;
    for (int64_t k = static_cast<int64_t>(cpEnd); k >= 0 && n; k = from[static_cast<size_t>(k)]) {
      onPath.push_back(taskTime[static_cast<size_t>(k)]);
    }
    std::sort(onPath.begin(), onPath.end(), std::greater<float>());
    double big[3] = {0, 0, 0}; // time in path tasks >= 1 ms, 10 ms, 100 ms
    size_t bigN[3] = {0, 0, 0};
    for (float t : onPath) {
      for (int b = 0; b < 3; ++b) {
        if (t >= (b == 0 ? 1e-3f : b == 1 ? 1e-2f : 1e-1f)) {
          big[b] += t, ++bigN[b];
        }
      }
    }
    std::cerr << "dependency graph: critical path " << onPath.size() << " positions; in tasks >= 1 ms " << big[0]
              << " s (" << bigN[0] << "), >= 10 ms " << big[1] << " s (" << bigN[1] << "), >= 100 ms " << big[2]
              << " s (" << bigN[2] << "); longest";
    for (size_t j = 0; j < std::min<size_t>(5, onPath.size()); ++j) {
      std::cerr << " " << onPath[j];
    }
    std::cerr << " s\n";
    std::vector<float> all(taskTime);
    std::sort(all.begin(), all.end(), std::greater<float>());
    double top = 0;
    for (size_t j = 0; j < std::min<size_t>(100, all.size()); ++j) {
      top += all[j];
    }
    std::cerr << "dependency graph: longest 100 tasks " << top << " s of " << sWork << " s; longest";
    for (size_t j = 0; j < std::min<size_t>(5, all.size()); ++j) {
      std::cerr << " " << all[j];
    }
    std::cerr << " s\n";
  }
  std::cerr << "dependency graph: time-weighted critical path " << cp << " s (ends at position " << cpEnd << " of " << n
            << "); work / threads " << sWork / std::max(1, threads) << " s\n";
}

// runCommutingDagPlanPart4Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runCommutingDagPlanPart4CasePart3(T0 &plan, T1 &threads, T2 &n, T3 &prio, T4 &taskTime) {
  {
    CommutingDagPlan oracle;
    oracle.n = n;
    oracle.succStart = plan.succStart;
    oracle.succ = plan.succ;
    oracle.indeg = plan.indeg;
    setCriticalPathPriority(oracle, [&](size_t k) { return static_cast<double>(taskTime[k]); });
    const int T = std::max(1, threads);
    std::cerr << "dependency graph: simulated schedule on " << T << " threads -- lowest position first "
              << simulateDagSchedule(plan, taskTime, T, DagReadyOrder{nullptr}) << " s";
    if (prio) {
      std::cerr << ", estimated critical path first " << simulateDagSchedule(plan, taskTime, T, DagReadyOrder{prio})
                << " s";
    }
    std::vector<double> busy;
    std::cerr << ", measured critical path first "
              << simulateDagSchedule(oracle, taskTime, T, DagReadyOrder{oracle.prio.data()}, &busy) << " s\n";
    std::cerr << "dependency graph: that schedule's time with 1.." << T << " workers busy:";
    for (size_t b = 1; b < busy.size(); ++b) {
      std::cerr << " " << busy[b];
    }
    std::cerr << " s\n";
    if (prio) { // Pearson correlation of log bottom levels, estimated vs measured
      double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
      size_t m2 = 0;
      for (size_t k = 0; k < n; ++k) {
        if (prio[k] > 0 && oracle.prio[k] > 0) {
          double x = std::log(prio[k]), y = std::log(oracle.prio[k]);
          sx += x, sy += y, sxx += x * x, syy += y * y, sxy += x * y, ++m2;
        }
      }
      double cov = sxy - sx * sy / std::max<size_t>(1, m2), vx = sxx - sx * sx / std::max<size_t>(1, m2),
             vy = syy - sy * sy / std::max<size_t>(1, m2);
      std::cerr << "dependency graph: log bottom level, estimated vs measured: correlation "
                << (vx > 0 && vy > 0 ? cov / std::sqrt(vx * vy) : 0.0) << " over " << m2 << " positions\n";
    }
  }
}

// runCommutingDagPlanPart4Case: the body of a branch of runCommutingDagPlanPart4.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void runCommutingDagPlanPart4Case(T0 &plan, T1 &threads, T2 &n, T3 &succStart, T4 &succ, T5 &prio, T6 &taskTime, T7 &sWork, T8 &sWait, T9 &sQueued, T10 &sDirect, T11 &sSleeps) {
  runCommutingDagPlanPart4CasePart1(sWork, sWait, sQueued, sDirect, sSleeps);
  std::vector<double> start(n, 0.0);
  std::vector<int64_t> from(n, -1); // Part 132: the path's previous position
  double cp = 0;
  size_t cpEnd = 0;
  runCommutingDagPlanPart4CasePart2(threads, n, succStart, succ, taskTime, sWork, start, from, cp, cpEnd);
  runCommutingDagPlanPart4CasePart3(plan, threads, n, prio, taskTime);
}

// runCommutingDagPlan, part 4: The time-weighted longest path: no schedule on any number of threads
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void runCommutingDagPlanPart4(T0 &plan, T1 &threads, T2 &n, T3 &succStart, T4 &succ, T5 &prio, T6 &dagTrace, T7 &taskTime, T8 &sWork, T9 &sWait, T10 &sQueued, T11 &sDirect, T12 &sSleeps) {
  if (dagTrace) {
    runCommutingDagPlanPart4Case(plan, threads, n, succStart, succ, prio, taskTime, sWork, sWait, sQueued, sDirect, sSleeps);
  }
}

// runCommutingDagPlan, part 5: the next statements of the test
template <class T0> void runCommutingDagPlanPart5(T0 &tRun0) {
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::cerr << "dependency graph: run " << std::chrono::duration<double>(std::chrono::steady_clock::now() - tRun0).count()
              << " s\n";
  }
}

inline void runCommutingDagPlan(const CommutingDagPlan &plan, int threads, const std::function<void(size_t)> &f) {
  const size_t n = plan.n;
  const std::vector<uint32_t> &succStart = plan.succStart, &succ = plan.succ;
  std::vector<std::atomic<uint32_t>> waiting(n);
  runCommutingDagPlanPart1(plan, n, waiting);
  const float *prio = plan.prio.size() == n && n ? plan.prio.data() : nullptr;
  const DagReadyOrder better{prio};
  std::priority_queue<uint32_t, std::vector<uint32_t>, DagReadyOrder> ready(better);
  runCommutingDagPlanPart2(n, waiting, ready);
  auto topOf = [&]() { return prio && !ready.empty() ? prio[ready.top()] : -1.0f; };
  std::atomic<float> topPrio{topOf()};
  std::mutex m;
  std::condition_variable cv;
  std::atomic<size_t> done{0}; // pd38route: atomic; the lock is taken only to queue or to finish
  int sleepers = 0;          // under m
  std::atomic<size_t> readyN{ready.size()};
  std::atomic<bool> finished{n == 0};
  const bool dagTrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  std::mutex statM;
  std::vector<float> taskTime(dagTrace ? n : 0); // per position, for the critical path
  double sWork = 0, sWait = 0;
  size_t sQueued = 0, sDirect = 0, sSleeps = 0;
  auto worker = [&]() { return runCommutingDagPlanLambdaWorker(f, n, succStart, succ, waiting, prio, better, ready, topOf, topPrio, m, cv, done, sleepers, readyN, finished, dagTrace, statM, taskTime, sWork, sWait, sQueued, sDirect, sSleeps); };
  const auto tRun0 = std::chrono::steady_clock::now();
  runCommutingDagPlanPart3(threads, worker);
  runCommutingDagPlanPart4(plan, threads, n, succStart, succ, prio, dagTrace, taskTime, sWork, sWait, sQueued, sDirect, sSleeps);
  runCommutingDagPlanPart5(tRun0);
}

/// pd37route: the pattern stage's batch coloring. Pieces (by coarse-cell
/// box, in order) go to the first batch none of whose pieces shares a cell
/// with them. patternColorFirstFit is pd36route's scan (every batch's
/// occupancy grid, first free); patternColorBatches gets the same answer
/// from a bitset of occupied batches per cell -- the first zero bit of the
/// OR over the piece's cells -- without a grid per batch.
struct PatternCellBox {
  int cx0, cy0, cx1, cy1; ///< its corners in cells, both included: (cx0, cy0) and (cx1, cy1)
};
inline std::vector<std::vector<int>> patternColorFirstFit(const std::vector<PatternCellBox> &bx, int cw, int ch) {
  std::vector<std::vector<int>> batches;
  std::vector<std::vector<char>> occ;
  for (size_t j = 0; j < bx.size(); ++j) {
    const PatternCellBox &b = bx[j];
    size_t chosen = batches.size();
    for (size_t bi = 0; bi < batches.size() && chosen == batches.size(); ++bi) {
      bool free = true;
      for (int cy = b.cy0; cy <= b.cy1 && free; ++cy) {
        for (int cx = b.cx0; cx <= b.cx1 && free; ++cx) {
          free = !occ[bi][static_cast<size_t>(cy) * cw + cx];
        }
      }
      if (free) {
        chosen = bi;
      }
    }
    if (chosen == batches.size()) {
      batches.emplace_back();
      occ.emplace_back(static_cast<size_t>(cw) * ch, 0);
    }
    batches[chosen].push_back(static_cast<int>(j));
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        occ[chosen][static_cast<size_t>(cy) * cw + cx] = 1;
      }
    }
  }
  return batches;
}
/// Per cell of the pattern stage's grid, the batches that already use it, as bits.
struct PatternCellBits {
  int cw;                     ///< cw: the grid's width in cells
  size_t cells;               ///< its cells
  size_t W = 4;               ///< words per cell (capacity 64 W batches); doubled as needed
  std::vector<uint64_t> bits; ///< bits: W words per cell

  /// An empty grid of cell bits, one bit per pattern batch.
  PatternCellBits(int width, int height) : cw(width), cells(static_cast<size_t>(width) * height), bits(cells * W, 0) {}

  /// Where (at) the words start of a cell.
  size_t at(int cx, int cy) const { return (static_cast<size_t>(cy) * cw + cx) * W; }

  /// The batches that use any cell of the box, `words` words of them, into `u`.
  void gather(const PatternCellBox &b, size_t words, std::vector<uint64_t> &u) const {
    u.assign(words, 0);
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        const uint64_t *row = &bits[at(cx, cy)];
        for (size_t w = 0; w < words && w < W; ++w) {
          u[w] |= row[w];
        }
      }
    }
  }

  /// Marks every cell of the box with a batch.
  void mark(const PatternCellBox &b, size_t batch) {
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        bits[at(cx, cy) + batch / 64] |= uint64_t(1) << (batch % 64);
      }
    }
  }

  /// Grows: doubles every cell's words, keeping its bits.
  void grow() {
    std::vector<uint64_t> wider(cells * W * 2, 0);
    for (size_t c = 0; c < cells; ++c) {
      std::copy(bits.begin() + c * W, bits.begin() + (c + 1) * W, wider.begin() + c * W * 2);
    }
    bits.swap(wider);
    W *= 2;
  }
};

/// The first of `n` batches whose bit in `used` is clear, or n.
inline size_t firstFreeBatch(const std::vector<uint64_t> &used, size_t n) {
  for (size_t w = 0; w < used.size(); ++w) {
    if (~used[w]) {
      return std::min(n, w * 64 + static_cast<size_t>(__builtin_ctzll(~used[w])));
    }
  }
  return n;
}

/// Puts each box in the first batch none of whose boxes shares a cell with it.
inline std::vector<std::vector<int>> patternColorBatches(const std::vector<PatternCellBox> &bx, int cw, int ch) {
  PatternCellBits cellBits(cw, ch);
  std::vector<std::vector<int>> batches;
  std::vector<uint64_t> used;
  for (size_t j = 0; j < bx.size(); ++j) {
    const size_t nb = batches.size();
    cellBits.gather(bx[j], nb / 64 + 1, used);
    const size_t chosen = firstFreeBatch(used, nb);
    if (chosen == nb) {
      batches.emplace_back();
      if (nb + 1 > cellBits.W * 64) {
        cellBits.grow();
      }
    }
    batches[chosen].push_back(static_cast<int>(j));
    cellBits.mark(bx[j], chosen);
  }
  return batches;
}

/// pd38route: PD38ROUTE_FRAMES=<dir> -- frames for a video trace of the run
/// (read only: routes are unchanged). Each frame is the 2D congestion map,
/// the router's own 2D view: per GCell, the worst of its four 2D edges by
/// usage / capacity (layers summed), mean-pooled into blocks so the longer
/// side has at most PD38ROUTE_FRAME_SIDE (640) tiles, and the share of each
/// block's GCells whose usage changed since the previous frame. File:
/// "GRMAP2\0\0", int32 nx, ny, nx*ny float ratio, nx*ny uint8 class (grmap's
/// classes), nx*ny float activity in [0, 1]. frames.tsv lists each frame:
/// index, file, stage, label, seconds since the start, 2D overflow, changed
/// GCells. PD38ROUTE_FRAME_SPLIT (12): pieces of the pattern stage's first
/// round per frame (its dependency graph runs in that many consecutive
/// slices: a prefix of the order holds every dependency of its positions,
/// so the routes are the same).
struct FrameDumper {
  bool on = false; ///< whether frames are written (on)
  std::string dir; ///< the folder (dir) they go to
  int side = 640, split = 12, idx = 0; ///< most tiles on the longer side, pattern pieces' slices per round (split), and the next frame's number (idx)
  int bs = 1, pnx = 0, pny = 0; ///< the block size in GCells (bs) and the frame's size in blocks (pnx, pny)
  std::chrono::steady_clock::time_point t0; ///< the run's start time (t0)
  std::vector<int64_t> prevSum; ///< the previous frame's usage per GCell, layers summed (prev sum)
  std::ofstream index; ///< the index of frames, frames.tsv
  /// tier 2 channels, per pooled tile (fNNNN.ch beside each frame): vias per GCell, the
  /// usage-weighted mean metal layer (1-based), how far that mean moved since the last
  /// 3D frame, maze searches covering the tile this round, nets carried (conflicts) here.
  std::vector<float> chVia, chLayer, chShift, chSearch, chConflict;
  std::vector<float> prevLayer; ///< previous layer's value per GCell
  /// Ensures the channels (ch) are allocated.
  void ensureCh() {
    if (chVia.empty()) {
      const size_t pn = static_cast<size_t>(pnx) * pny;
      chVia.assign(pn, 0);
      chLayer.assign(pn, 0);
      chShift.assign(pn, 0);
      chSearch.assign(pn, 0);
      chConflict.assign(pn, 0);
    }
  }
  /// Paints a box on a channel: adds one to every block it touches.
  void paint(std::vector<float> &ch, const RoutingGrid &g, int x0, int y0, int x1, int y1) {
    if (!on) {
      return;
    }
    init(g);
    ensureCh();
    x0 = std::max(0, x0) / bs;
    y0 = std::max(0, y0) / bs;
    x1 = std::min(g.nx - 1, x1) / bs;
    y1 = std::min(g.ny - 1, y1) / bs;
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        ch[static_cast<size_t>(y) * pnx + x] += 1.0f;
      }
    }
  }
  /// per GCell: vias through it, and the mean layer of its wire (< 0: none)
  void setLayerInfo(const RoutingGrid &g, const std::vector<float> &via, const std::vector<float> &layer) {
    init(g);
    ensureCh();
    const size_t pn = static_cast<size_t>(pnx) * pny;
    std::vector<double> vs(pn, 0), ls(pn, 0), sh(pn, 0);
    std::vector<int> cells(pn, 0), lc(pn, 0), sc(pn, 0);
    const bool first = prevLayer.empty();
    if (first) {
      prevLayer.assign(layer.size(), -1.0f);
    }
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        const size_t gi = static_cast<size_t>(y) * g.nx + x, o = static_cast<size_t>(y / bs) * pnx + x / bs;
        vs[o] += via[gi];
        ++cells[o];
        if (layer[gi] >= 0) {
          ls[o] += layer[gi];
          ++lc[o];
          if (!first && prevLayer[gi] >= 0) {
            sh[o] += std::fabs(layer[gi] - prevLayer[gi]);
            ++sc[o];
          }
        }
        prevLayer[gi] = layer[gi];
      }
    }
    for (size_t o = 0; o < pn; ++o) {
      chVia[o] = cells[o] ? static_cast<float>(vs[o] / cells[o]) : 0;
      chLayer[o] = lc[o] ? static_cast<float>(ls[o] / lc[o]) : 0;
      chShift[o] = sc[o] ? static_cast<float>(sh[o] / sc[o]) : 0;
    }
  }
  /// Writes the channels to a file.
  void writeChannels(const std::string &name) {
    ensureCh();
    std::ofstream f(dir + "/" + name, std::ios::binary);
    if (!f) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/" + name);
    }
    const char magic[8] = {'G', 'R', 'C', 'H', '1', 0, 0, 0};
    f.write(magic, 8);
    int32_t dims[3] = {pnx, pny, 5};
    f.write(reinterpret_cast<const char *>(dims), sizeof dims);
    const char *names[5] = {"via", "layer", "shift", "search", "conflict"};
    for (const char *nm : names) {
      char buf[16] = {0};
      std::strncpy(buf, nm, 15);
      f.write(buf, 16);
    }
    for (const std::vector<float> *c : {&chVia, &chLayer, &chShift, &chSearch, &chConflict}) {
      f.write(reinterpret_cast<const char *>(c->data()), static_cast<std::streamsize>(c->size() * sizeof(float)));
    }
    std::fill(chShift.begin(), chShift.end(), 0.0f); // per-step channels start fresh
    std::fill(chSearch.begin(), chSearch.end(), 0.0f);
    std::fill(chConflict.begin(), chConflict.end(), 0.0f);
  }
  /// Sets the frame size and opens the index, once (init).
  void init(const RoutingGrid &g) {
    if (!on || pnx) {
      return;
    }
    bs = std::max(1, (std::max(g.nx, g.ny) + side - 1) / side);
    pnx = (g.nx + bs - 1) / bs;
    pny = (g.ny + bs - 1) / bs;
    index.open(dir + "/frames.tsv");
    if (!index) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/frames.tsv");
    }
    index << "index\tfile\tstage\tlabel\tseconds\toverflow2d\tchanged\n";
  }
  /// One GCell's load over its up to four edges.
  struct CellLoad {
    double worst = 0;    ///< the worst: the highest usage ratio (3 for usage without capacity)
    int64_t used = 0;    ///< used: the usage summed
    bool blocked = true; ///< blocked: whether no edge has capacity or usage

    /// Adds one edge of usage u and capacity c.
    void add(long long u, long long c) {
      used += u;
      if (c > 0) {
        blocked = false;
        worst = std::max(worst, static_cast<double>(u) / static_cast<double>(c));
      } else if (u > 0) {
        blocked = false;
        worst = 3.0;
      }
    }
  };

  /// The load of GCell (x, y); the edge functions are those of frame().
  template <class UH, class CH, class UV, class CV>
  static CellLoad cellLoad(const RoutingGrid &g, int x, int y, const UH &uh, const CH &ch, const UV &uv, const CV &cv) {
    CellLoad load;
    const size_t h = static_cast<size_t>(y) * (g.nx - 1) + x, v = static_cast<size_t>(y) * g.nx + x;
    if (x + 1 < g.nx) {
      load.add(uh(h), ch(h));
    }
    if (x > 0) {
      load.add(uh(h - 1), ch(h - 1));
    }
    if (y + 1 < g.ny) {
      load.add(uv(v), cv(v));
    }
    if (y > 0) {
      load.add(uv(v - g.nx), cv(v - g.nx));
    }
    return load;
  }

  /// The usage over capacity of one direction's n edges.
  template <class U, class C> static long long overflowOf(size_t n, const U &use, const C &cap) {
    long long over = 0;
    for (size_t i = 0; i < n; ++i) {
      over += std::max(0LL, static_cast<long long>(use(i)) - static_cast<long long>(cap(i)));
    }
    return over;
  }

  /// One frame's figures, pooled over blocks of GCells.
  struct FramePool {
    std::vector<double> sum;  ///< per block, its GCells' worst usage ratios summed
    std::vector<int> cnt;     ///< per block, the count of GCells that are not blocked (cnt)
    std::vector<int> changed; ///< per block, the GCells whose usage changed since the last frame
    long long overflow = 0;   ///< the design's 2D overflow
    long long nChanged = 0;   ///< all the GCells that changed
  };

  /// Writes one frame. uh(i), ch(i): usage and capacity of 2D horizontal edge i (= hIndex(x, y, 0)); uv, cv likewise.
  template <class UH, class CH, class UV, class CV>
  void frame(const RoutingGrid &g, const std::string &stage, const std::string &label, UH uh, CH ch, UV uv, CV cv) {
    if (!on) {
      return;
    }
    init(g);
    const size_t n = static_cast<size_t>(g.nx) * g.ny, pn = static_cast<size_t>(pnx) * pny;
    FramePool p{std::vector<double>(pn, 0.0), std::vector<int>(pn, 0), std::vector<int>(pn, 0)};
    const bool first = prevSum.empty();
    prevSum.resize(n, 0);
    for (size_t gi = 0; gi < n; ++gi) {
      const int x = static_cast<int>(gi % g.nx), y = static_cast<int>(gi / g.nx);
      const size_t o = static_cast<size_t>(y / bs) * pnx + x / bs;
      const CellLoad load = cellLoad(g, x, y, uh, ch, uv, cv);
      p.sum[o] += load.blocked ? 0.0 : std::min(3.0, load.worst);
      p.cnt[o] += !load.blocked;
      const bool moved = !first && load.used != prevSum[gi];
      p.changed[o] += moved;
      p.nChanged += moved;
      prevSum[gi] = load.used;
    }
    p.overflow = overflowOf(h2dCount(g), uh, ch) + overflowOf(v2dCount(g), uv, cv);
    emitFrame(g, stage, label, p);
  }
  /// A usage ratio's class, 0 (up to half full) to 5 (over capacity).
  static uint8_t ratioClass(double q) { return q > 1 + 1e-9 ? 5 : q > 1 - 1e-9 ? 4 : q >= 0.9 ? 3 : q > 0.75 ? 2 : q > 0.5 ? 1 : 0; }

  /// Writes the grid file `name`: each block's mean worst ratio, its class (6: blocked) and its activity.
  void writeGrid(const RoutingGrid &g, const std::string &name, const FramePool &p) {
    const size_t pn = static_cast<size_t>(pnx) * pny;
    std::vector<float> ratio(pn, 0.0f), act(pn, 0.0f);
    std::vector<uint8_t> cls(pn, 6);
    for (size_t o = 0; o < pn; ++o) {
      int bx = static_cast<int>(o % pnx), by = static_cast<int>(o / pnx);
      int gw = std::min(bs, g.nx - bx * bs), gh = std::min(bs, g.ny - by * bs);
      act[o] = static_cast<float>(p.changed[o]) / static_cast<float>(std::max(1, gw * gh));
      if (p.cnt[o]) {
        const double q = p.sum[o] / p.cnt[o];
        ratio[o] = static_cast<float>(q);
        cls[o] = ratioClass(q);
      }
    }
    std::ofstream f(dir + "/" + name, std::ios::binary);
    if (!f) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/" + name);
    }
    const char magic[8] = {'G', 'R', 'M', 'A', 'P', '2', 0, 0};
    f.write(magic, 8);
    int32_t dims[2] = {pnx, pny};
    f.write(reinterpret_cast<const char *>(dims), sizeof dims);
    f.write(reinterpret_cast<const char *>(ratio.data()), static_cast<std::streamsize>(pn * sizeof(float)));
    f.write(reinterpret_cast<const char *>(cls.data()), static_cast<std::streamsize>(pn));
    f.write(reinterpret_cast<const char *>(act.data()), static_cast<std::streamsize>(pn * sizeof(float)));
  }

  /// Emits one frame: its grid and channel files and its line of the index.
  void emitFrame(const RoutingGrid &g, const std::string &stage, const std::string &label, const FramePool &p) {
    char name[32], cname[32];
    std::snprintf(name, sizeof name, "f%04d.grid", idx);
    std::snprintf(cname, sizeof cname, "f%04d.ch", idx);
    writeGrid(g, name, p);
    writeChannels(cname);
    index << idx << "\t" << name << "\t" << stage << "\t" << label << "\t"
          << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << "\t" << p.overflow << "\t"
          << p.nChanged << "\n";
    index.flush();
    ++idx;
  }
  /// Writes a frame of the 2D usage.
  void frame2D(const RoutingGrid &g, const Usage &u, const std::string &stage, const std::string &label) {
    frame(g, stage, label, [&](size_t i) { return static_cast<long long>(u.h[i]); },
          [&](size_t i) { return static_cast<long long>(u.capH[i]); },
          [&](size_t i) { return static_cast<long long>(u.v[i]); },
          [&](size_t i) { return static_cast<long long>(u.capV[i]); });
  }
};
FrameDumper gFrames;

// pd36route, self-tests only: 0 = the incremental refresh, 1 = a full
// refresh before every batch (pd35route), 2 = no refresh after the round's
// first batch (stale costs: proves the fixture depends on the refresh).
int gPatternRefreshTest = 0;
// pd38route: PD38ROUTE_PATTERN_DAG=1 runs each round's batches (in their
// order) on the commuting dependency graph instead of batch by batch.
bool gPatternDag = false;
