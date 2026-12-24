// pd39_slow_batched_run.h -- the batched executor's run: its replicas of the usage, and each batch's searches and commits; split out of
// pd39_core10.h in Part 298 (2026-12-23). Included once, by pd39_slow_batched.h; not a standalone header.

#pragma once

/// One run of the batched executor.
template <class Out, class Task, class Save> struct SlowBatchedRun {
  const SlowBatchJob &job;       ///< the job
  const SlowBatchOptions &opt;   ///< the options (opt)
  std::vector<Out> &outs;        ///< per position: what its task wrote (its out record)
  Task &task;                    ///< the task: reroutes one net
  Save &save;                    ///< called (save) before a net changes
  const int T = std::max(1, opt.threads); ///< the number of threads (T)
  const size_t B = std::max<size_t>(1, opt.size); ///< a batch's size (B)
  const size_t needK = opt.needs ? static_cast<size_t>(std::max(0, gSlowBatchSearches)) : 0; ///< the searches a batch needs at least
  SlowBatchReport br = {};                    ///< the batches' report
  BatchDirt dirt{job.g};                      ///< what the current batch changed (its dirt)
  std::vector<std::unique_ptr<Usage>> rep = {}; ///< per thread: its replica (rep) of the usage
  std::vector<SearchRegion> regs = std::vector<SearchRegion>(T); ///< per thread: its search region (regs)
  size_t nextFresh = 0;                       ///< the next fresh position of the order
  std::vector<size_t> carried = {};           ///< the positions carried to the next batch
  std::vector<RunSlowBatchedDelta> pendingSync = {}; ///< the changes the replicas have yet to apply (pending sync)
  using Clock = std::chrono::steady_clock;    ///< the clock

  /// Runs batches until every net is committed.
  void runAll() {
    dirt.resize(job.live, opt.readBox != nullptr);
    for (int t = 0; t < T; ++t) {
      rep.push_back(std::make_unique<Usage>(job.live));
    }
    while (nextFresh < job.order.size() || !carried.empty()) {
      runBatch();
    }
    gSlowBatchCarried += br.carried;
    gSlowBatchesRun += br.batches;
  }

  /// Fills a batch: the carried positions first, then fresh ones up to its size and its quota of searches.
  std::vector<size_t> fill() {
    std::vector<size_t> pending = std::move(carried);
    carried.clear();
    size_t searches = 0; // Part 193
    if (needK > 0) {
      for (size_t pos : pending) {
        searches += (*opt.needs)(job.order[pos]) ? 1 : 0;
      }
    }
    while (nextFresh < job.order.size() && (pending.size() < B || (needK > 0 && searches < needK))) {
      if (needK > 0) {
        searches += (*opt.needs)(job.order[nextFresh]) ? 1 : 0;
      }
      pending.push_back(nextFresh++);
    }
    return pending;
  }

  /// Runs one batch: the searches on the threads, the commits in net order, then the replicas' sync.
  void runBatch() {
    SlowBatch<Out> b{fill()};
    ++br.batches;
    ++dirt.stamp;
    b.sortTake(opt.weight);
    const auto tS0 = Clock::now();
    runOnThreads(T, [&](size_t t) { work(b, static_cast<int>(t)); }); // pd39route: the pool, not new threads
    pendingSync.clear();
    const auto tC0 = Clock::now();
    const double searchS = std::chrono::duration<double>(tC0 - tS0).count();
    tallySearches(b, searchS);
    for (size_t k = 0; k < b.n; ++k) {
      commit(b, k);
    }
    if (!carried.empty() && carried.size() == b.n) {
      fail("pd38route: a slow batch committed nothing (its first changed net cannot conflict)");
    }
    dumpTasks(b, searchS);
    const auto tY0 = Clock::now();
    br.commitS += std::chrono::duration<double>(tY0 - tC0).count();
    sync(b);
    br.syncS += std::chrono::duration<double>(Clock::now() - tY0).count();
  }

  /// A thread t's work on batch b: reroutes nets on its replica, which it puts back after each.
  void work(SlowBatch<Out> &b, int t) {
    Usage &u = *rep[t];
    applySync(u, pendingSync); // Part 164
    for (size_t kk = b.next.fetch_add(1); kk < b.n; kk = b.next.fetch_add(1)) {
      const size_t k = b.take[kk], i = job.order[b.pending[k]];
      const auto tT0 = Clock::now();
      RoutedNet tmp = job.nets[i];
      const long long p0 = gSearchPops;
      gLiveOverride = &u;
      task(u, regs[t], tmp, b.o[k]);
      gLiveOverride = nullptr;
      b.pops[k] = gSearchPops - p0;
      gSearchPops = p0;
      for (const ChargeRecord &c : tmp.charges) {
        undoCharge(job.g, u, c);
      }
      for (const ChargeRecord &c : job.nets[i].charges) {
        addCharge2D(job.g, u, c);
      }
      b.res[k] = std::move(tmp);
      b.dur[k] = std::chrono::duration<double>(Clock::now() - tT0).count();
    }
  }

  /// Applies the committed changes ds to usage u (sync).
  void applySync(Usage &u, const std::vector<RunSlowBatchedDelta> &ds) const {
    for (const RunSlowBatchedDelta &dl : ds) {
      for (const ChargeRecord &c : dl.oldC) {
        undoCharge(job.g, u, c);
      }
      for (const ChargeRecord &c : dl.newC) {
        addCharge2D(job.g, u, c);
      }
    }
  }

  /// Adds the batch's searches to the report (tally).
  void tallySearches(const SlowBatch<Out> &b, double searchS) {
    br.searchS += searchS;
    br.popsAll = std::accumulate(b.pops.begin(), b.pops.end(), br.popsAll);
    double mx = 0;
    for (double d : b.dur) {
      br.taskS += d;
      mx = std::max(mx, d);
    }
    br.longestS += mx;
    br.topS = std::max(br.topS, mx);
  }

  /// Carries net k of batch b to the next batch.
  void carry(SlowBatch<Out> &b, size_t k) {
    b.outcome[k] = 'x';
    carried.push_back(b.pending[k]);
    ++br.carried;
    if (gRecordCarried) {
      br.carriedNets.push_back(job.order[b.pending[k]]);
    }
  }

  /// Accepts net k's result from batch b.
  void accept(SlowBatch<Out> &b, size_t k) {
    const size_t pos = b.pending[k], i = job.order[pos];
    save(i);
    job.nets[i] = std::move(b.res[k]);
    outs[pos] = b.o[k];
    gSearchPops += b.pops[k];
  }

  /// Adds the charges to the live usage.
  void addLive(const std::vector<ChargeRecord> &charges) {
    for (const ChargeRecord &c : charges) {
      addCharge2D(job.g, job.live, c);
    }
  }
  /// Takes the charges off the live usage: undoes them.
  void undoLive(const std::vector<ChargeRecord> &charges) {
    for (const ChargeRecord &c : charges) {
      undoCharge(job.g, job.live, c);
    }
  }

  /// Commits net k of batch b, or carries it when an earlier commit of the batch got in its way.
  void commit(SlowBatch<Out> &b, size_t k) {
    const size_t pos = b.pending[k];
    RoutedNet &rn = job.nets[job.order[pos]];
    if (opt.readBox && dirt.touches((*opt.readBox)[pos])) { // Part 160: before anything is kept (an unchanged result is stale too)
      carry(b, k);
      return;
    }
    const std::vector<ChargeRecord> &fresh = b.res[k].charges;
    if (sameCharges2D(rn.charges, fresh)) {
      accept(b, k);
      ++br.unchanged;
      b.outcome[k] = 'u';
      return;
    }
    undoLive(rn.charges);
    if (gSlowConflict &&
        std::any_of(fresh.begin(), fresh.end(), [&](const ChargeRecord &c) { return dirt.conflicts(job.live, c); })) {
      addLive(rn.charges);
      carry(b, k);
      return;
    }
    RunSlowBatchedDelta dl;
    dl.oldC = rn.charges;
    addLive(fresh);
    accept(b, k);
    ++br.committed;
    dl.newC = rn.charges;
    dirt.add(dl);
    b.deltas.push_back(std::move(dl));
  }

  /// Part 192 trace: writes the batch's tasks to the dump.
  void dumpTasks(const SlowBatch<Out> &b, double searchS) const {
    if (!gSlowTaskDump || gSlowTaskRound < 0 || gSlowTaskRound % gSlowTaskEvery != 0) {
      return;
    }
    std::fprintf(gSlowTaskDump, "B %d %lld %zu %.6f", gSlowTaskRound, br.batches - 1, b.n, searchS);
    for (size_t k : b.take) {
      std::fprintf(gSlowTaskDump, " %.0f:%lld:%c", b.dur[k] * 1e6, b.pops[k], b.outcome[k]);
    }
    std::fputc('\n', gSlowTaskDump);
  }

  /// Hands the batch's changes to the replicas (sync).
  void sync(SlowBatch<Out> &b) {
    if (!gSlowBatchCheck) {
      pendingSync = std::move(b.deltas); // Part 164: applied at the start of the next batch's searches
      return;
    }
    for (const std::unique_ptr<Usage> &u : rep) { // self-test: sync now and check every replica against the live state
      applySync(*u, b.deltas);
      if (u->h != job.live.h || u->v != job.live.v) {
        fail("pd38route: a slow-tier usage replica diverged from the live state after a batch");
      }
    }
  }
};
