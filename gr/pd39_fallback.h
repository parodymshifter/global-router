// pd39_fallback.h -- path A with its gated portfolio, and the reclaim fallback that weighs path A against path B; split out of
// pd39_core09.h in Part 298 (2026-12-23), where each became one structure instead of functions passing its variables along.
// Included once, by pd39_core09.h, at the place the code used to stand; not a standalone header.

#pragma once

/// Part 135 (PD39ROUTE_PORTFOLIO_WHEN=after): path A with the run's own settings first; only if it ends above
/// the fallback's threshold (where the reclaim path is skipped anyway) do the other variants run, from path
/// A's start state saved in `start`, each on its own thread. The same variants from the same start as the
/// always-on portfolio, so the same pick and routes; a design that ends at or below the threshold gets
/// exactly the routes it gets without a portfolio, at no extra cost.
struct GatedPortfolio {
  const Design &d;                      ///< the design
  std::vector<RoutedNet> &nets;         ///< path A's nets; at the end the best variant's
  const RefineSettings &refine;         ///< the refinement's settings
  bool trace;                           ///< whether path A writes its trace
  FallbackReport &fr;                   ///< the report filled in
  long long aMax;                       ///< path A's largest (max) overflow that needs no variants: the threshold
  NetSpill &start;                      ///< path A's start state, on disk
  const std::function<void()> &onAbove; ///< called when path A ends above the threshold (may be empty)
  std::vector<PortfolioResult> res = {};            ///< each variant's result; res[0] is path A's
  std::vector<RegionSettings> rs = {};              ///< each variant's region settings (rs)
  std::vector<std::vector<RoutedNet>> copies = {};  ///< the other variants' nets, copies of the start
  ThreadShare share = {};                           ///< the thread share of all running variants (Part 165)
  std::vector<std::thread> th = {};                 ///< the threads of the other variants (th)
  std::atomic<bool> cancel{false};                  ///< Part 168: tells speculative variants to stop (cancel)
  std::atomic<int> done{0};                         ///< how many speculative variants are done
  bool started = false;                             ///< whether the speculative variants were started
  std::mutex mu = {};                               ///< guards aDone (mu)
  std::condition_variable cv = {};                  ///< wakes the launcher when path A is done (cv)
  bool aDone = false;                               ///< whether path A is done
  std::thread launcher = {};                        ///< the launcher thread: starts the variants after PD39ROUTE_PORTFOLIO_DELAY

  /// Runs path A and, as the settings say, its variants; leaves the best in nets.
  void run(const RegionSettings &region) {
    rs = portfolioSettings(region, res);
    if (gPortfolioSpec) {
      runSpeculative();
    } else {
      runAfter();
    }
  }

  /// The variants only after path A, and only if it ended above the threshold.
  void runAfter() {
    runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
    if (!aIsAbove()) {
      keepPathA();
      return;
    }
    if (onAbove) {
      onAbove(); // e.g. stop the reclaim path running alongside: its result will not be used
    }
    copyStart();
    th = startPortfolioVariants(d, copies, rs, refine, res, share);
    joinVariants();
    keepBestVariant(nets, copies, res, fr);
  }

  /// Part 168: the speculative run: the variants beside path A, cancelled if it ends at or below the threshold. Part 170: started only
  /// PD39ROUTE_PORTFOLIO_DELAY seconds into it.
  void runSpeculative() {
    share.running.store(1);
    share.primary.store(1);
    startLauncher();
    runPrimary();
    const bool above = aIsAbove();
    if (!started && !above) {
      keepPathA();
      fr.portfolioNotStarted = true;
      return;
    }
    finishSpeculative(above);
    if (!above) {
      keepPathA();
      fr.portfolioCancelled = true;
      return;
    }
    keepBestVariant(nets, copies, res, fr);
  }

  /// Whether path A ended above the threshold; Part 146: an aborted region stage gave its start back, which counts as not.
  bool aIsAbove() const { return !(res[0].overflow <= aMax || res[0].region.aborted); }

  /// Reports path A as the result, its variants skipped.
  void keepPathA() {
    fr.regionA = res[0].region;
    fr.refineA = res[0].refine;
    fr.portfolioSkipped = true;
  }

  /// Gives every other variant a copy of the start state.
  void copyStart() {
    copies.resize(res.size() - 1);
    start.read(copies[0], d.nets.data());
    for (size_t i = 1; i < copies.size(); ++i) {
      copies[i] = copies[0];
    }
  }

  /// Launches the speculative variants.
  void launch() {
    copyStart();
    th = startPortfolioVariants(d, copies, rs, refine, res, share, {&cancel, &done});
    started = true;
  }

  /// Starts the variants now, or a launcher thread that does so after the delay unless path A is done by then.
  void startLauncher() {
    const auto t0 = std::chrono::steady_clock::now();
    if (gPortfolioDelay <= 0.0) {
      fr.portfolioStartedAt = 0.0;
      launch();
      return;
    }
    launcher = std::thread([this, t0]() {
      std::unique_lock<std::mutex> lk(mu);
      if (cv.wait_for(lk, std::chrono::duration<double>(gPortfolioDelay), [&]() { return aDone; })) {
        return;
      }
      lk.unlock();
      fr.portfolioStartedAt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      launch();
    });
  }

  /// Runs path A itself (the primary) on this thread, then ends the launcher.
  void runPrimary() {
    ThreadShare *const saved = tShare;
    tShare = &share;
    tPrimary = true;
    runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
    tPrimary = false;
    tShare = saved;
    if (launcher.joinable()) {
      {
        std::lock_guard<std::mutex> lk(mu);
        aDone = true;
      }
      cv.notify_all();
      launcher.join();
    }
    share.primary.store(0);
    share.running.fetch_sub(1);
  }

  /// Cancels the speculative variants, or lets them finish if path A ended above the threshold; waits for them.
  void finishSpeculative(bool above) {
    fr.portfolioRunning = started ? res.size() - 1 - static_cast<size_t>(done.load()) : res.size() - 1;
    if (!above) {
      cancel.store(true);
    } else if (onAbove) {
      onAbove();
    }
    if (!started) {
      launch(); // path A ended above the threshold before the delay: the gated portfolio from here
    }
    joinVariants();
  }

  /// Waits for the variants' threads (joins them).
  void joinVariants() {
    for (std::thread &t : th) {
      t.join();
    }
  }
};

/// One run of the reclaim fallback: path A (standard) on the run's nets, path B (reclaimed detours first) on a copy.
struct FallbackRun {
  const Design &d;                ///< the design, only read
  std::vector<RoutedNet> &nets;   ///< path A's nets; at the end the kept path's
  const ReclaimSettings &reclaim; ///< path B's reclaim settings
  const RegionSettings &region;   ///< the region stage's settings
  const RefineSettings &refine;   ///< the refinement's settings
  bool trace;                     ///< whether the stages write their trace
  const FallbackPlan &plan;       ///< the plan: which path runs when
  FallbackReport fr = {};         ///< the report
  std::vector<RoutedNet> b = {};  ///< path B's nets
  RegionSettings regionB = {};    ///< path B's region settings
  bool gateA = false;             ///< whether path A runs a gated portfolio (Part 135)
  NetSpill startA = {};           ///< the start state (path A's), on disk where it is needed again
  std::atomic<bool> cancelB{false}; ///< tells a path B running alongside to stop (cancel)

  /// Runs the paths as planned; leaves the better one in nets.
  void run() {
    prepareRegionB();
    gateA = !gPortfolio.empty() && gPortfolioAfter && plan.aMax >= 0;
    if (gLowMem && plan.aMax >= 0) {
      runLowMemory();
      return;
    }
    b = nets;
    if (gateA) {
      startA.write(nets, d.nets.data());
    }
    if (runPaths()) {
      choose();
    }
  }

  /// Runs the paths in the planned order; false when one of them is already known to be the answer.
  bool runPaths() {
    if (plan.aMax >= 0) {
      return plan.parallel ? runParallel() : runBIfNeeded();
    }
    if (plan.bFirst) {
      return runBFirst();
    }
    runA();
    runB(trace);
    return true;
  }

  /// Path B's region settings: the run's own, with its own box cap and via capacity.
  void prepareRegionB() {
    regionB = region;
    regionB.dumpTag = "B"; // Part 140 (trace)
    if (region.boxCapB >= 0) { // Part 141
      regionB.boxCap = region.boxCapB;
    }
    if (!plan.vcapB) {
      regionB.vcapTracks = 0;
    }
  }

  /// Runs path A.
  void runA() {
    if (gateA) {
      const std::function<void()> stopB = [this]() { cancelB.store(true); };
      GatedPortfolio{d, nets, refine, trace, fr, plan.aMax, startA, stopB}.run(region);
    } else {
      runPathA(d, nets, region, refine, trace, fr);
    }
  }

  /// Runs path B, with its trace (tr) or without; `cancel`, if given, stops it early.
  void runB(bool tr, const std::atomic<bool> *cancel = nullptr) {
    ReclaimSettings rs = reclaim;
    rs.enabled = true;
    fr.reclaim = reclaimDetours(d, b, rs);
    if (region.enabled) {
      fr.regionB = regionNegotiate(d, b, regionB, tr, cancel);
    }
    if (refine.enabled && !(cancel && cancel->load())) {
      fr.refineB = refine2D(d, b, refine, tr);
    }
  }

  /// Measures path A's overflow and wire; returns whether it ended above the threshold.
  bool measureA() {
    fr.overflowA = totalOverflow(d.grid, usageFromCharges(d.grid, nets));
    fr.wireA = totalWire2D(nets);
    return fr.overflowA > plan.aMax;
  }

  /// Measures path B's overflow and wire.
  void measureB() {
    fr.overflowB = totalOverflow(d.grid, usageFromCharges(d.grid, b));
    fr.wireB = totalWire2D(b);
  }

  /// Drops path B: reports that it was not run or does not count.
  void dropB() {
    fr.ranB = false;
    fr.tookB = false;
  }

  /// pd22route: the parallel run: B on a second thread from the start; cancelled (and discarded) if A ends above the threshold. `nets`
  /// belongs to this thread, `b` to B's; `d` is read-only; each writes its own fields of fr.
  bool runParallel() {
    std::thread tb([this]() { runB(false, &cancelB); });
    runA();
    const bool above = measureA();
    if (above) {
      cancelB.store(true);
    }
    tb.join();
    fr.parallel = true;
    if (above) {
      dropB();
      fr.reclaim = ReclaimReport{};
      fr.regionB = RegionReport{};
      fr.refineB = RefineReport{};
    }
    return !above;
  }

  /// pd21route: A first; B only when A is needed to be beaten: it ended at or below the threshold.
  bool runBIfNeeded() {
    runA();
    if (measureA()) {
      dropB();
      return false;
    }
    runB(trace);
    return true;
  }

  /// pd20route: B first; at zero overflow A cannot do better on overflow.
  bool runBFirst() {
    runB(trace);
    measureB();
    if (fr.overflowB == 0) {
      fr.ranA = false;
      fr.tookB = true;
      nets = std::move(b);
      return false;
    }
    runA();
    return true;
  }

  /// Chooses between the two paths: leaves the better one in nets.
  void choose() {
    measureA();
    measureB();
    fr.tookB = fallbackPrefersB(fr.overflowA, fr.wireA, fr.overflowB, fr.wireB);
    if (fr.tookB) {
      nets = std::move(b);
    }
  }

  /// pd35route (memory): A in place; B's start state and, while B runs, A's result live in temporary files -- one state
  /// in memory at a time.
  void runLowMemory() {
    const Net *base = d.nets.data();
    NetSpill aFinal;
    startA.write(nets, base);
    runA();
    if (measureA()) {
      dropB();
      return;
    }
    aFinal.write(nets, base);
    std::vector<RoutedNet>().swap(nets);
    releaseFreedMemory();
    startA.read(b, base);
    runB(trace);
    measureB();
    fr.tookB = fallbackPrefersB(fr.overflowA, fr.wireA, fr.overflowB, fr.wireB);
    if (fr.tookB) {
      nets = std::move(b);
      return;
    }
    std::vector<RoutedNet>().swap(b);
    releaseFreedMemory();
    aFinal.read(nets, base);
  }
};

/// Runs the reclaim fallback on nets and leaves the better path's routes in them.
inline FallbackReport reclaimWithFallback(const Design &d, std::vector<RoutedNet> &nets, const ReclaimSettings &reclaim,
                                          const RegionSettings &region, const RefineSettings &refine, bool trace,
                                          const FallbackPlan &plan = {}) {
  FallbackRun r{d, nets, reclaim, region, refine, trace, plan};
  r.run();
  return std::move(r.fr);
}
