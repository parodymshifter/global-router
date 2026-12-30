// pd39_slow_rounds.h -- the slow tier's loop over its rounds: what each reports and when the tier stops; split out of pd39_core13.h in
// Part 298 (2026-12-23). Included once, by pd39_slow_tier.h; not a standalone header.

#pragma once

/// The slow tier: its rounds, and what they switch on as the overflow falls.
struct SlowTier {
  RouteRun &s;                       ///< route()'s state
  bool reclaimedAtStop = false;      ///< pd18route: whether the stop already had its reclaim pass
  int reclaims = 0;                  ///< pd18route: the reclaim passes run
  std::vector<long long> bestAfter = {}; ///< Part 148: the best overflow after each slow round
  SlowCut cut = {};                  ///< Part 173: the capacity cut
  bool quotaOn = false;              ///< Part 195: whether the search quota is on
  SlowProbe probe{s.g, s.prices};    ///< Part 321: the probe, used only when PD39ROUTE_SLOW_PROBE is set

  /// Escalates the overflowed nets and runs the rounds.
  void run() {
    s.escalateOverflowed();
    if (s.trace) {
      std::cerr << "escalating " << countEscalated(s.nets) << " of " << s.nets.size() << " nets\n";
    }
    memTrace("escalation (rep.nets is the best snapshot)", &s.nets);
    s.sinceImprovement = 0;
    if (gSlowProbe.on) {
      s.probe = &probe;
      probe.start();
    }
    const long long overflow = cut.realOverflow(s.g, s.usage);
    stepOver(0, overflow);
    stepQuota(0, overflow);
    for (int round = 0; round < s.set.maxSlowRounds; ++round) {
      if (runRound(round)) {
        break;
      }
    }
  }

  /// The number of escalated nets (count).
  static int countEscalated(const std::vector<RoutedNet> &nets) {
    return static_cast<int>(std::count_if(nets.begin(), nets.end(), [](const RoutedNet &rn) { return rn.escalated; }));
  }

  /// Part 186: from a low enough overflow on, prices demand over capacity (over) at most as PD39ROUTE_SLOW_OVER says.
  void stepOver(int next, long long overflow) {
    if (gSlowOver.slack < 0 || s.rep.slowOverRound >= 0 || overflow > gSlowOver.below) {
      return;
    }
    s.prices.overSlack = gSlowOver.slack;
    s.rep.slowOverRound = next;
    if (s.trace) {
      std::cerr << "slow tier over-capacity cost: from round " << next << " (2D overflow " << overflow
                << "), demand priced at most capacity + " << gSlowOver.slack << " x capacity\n";
    }
  }

  /// Part 195: from a low enough overflow on, turns the batches' search quota on.
  void stepQuota(int next, long long overflow) {
    if (gSlowBatchSearches <= 0 || quotaOn || overflow > gSlowBatchSearchesBelow) {
      return;
    }
    quotaOn = true;
    if (s.trace && gSlowBatchSearchesBelow != std::numeric_limits<long long>::max()) {
      std::cerr << "slow tier search quota: from round " << next << " (2D overflow " << overflow << " <= " << gSlowBatchSearchesBelow
                << "), batches hold at least " << gSlowBatchSearches << " nets that need a search\n";
    }
  }

  /// Records a round for the tools that watch a run: the Instruments marker, the self-test's history and the video frame.
  void recordRound(const SlowRound &r, long long overflow) const {
    grprof::event("slow round", r.round); // Part 126: Instruments marker
    if (gSlowHistory) {                   // pd38route: test hook (Part 122)
      gSlowHistory->push_back({overflow, r.tally.accepted, r.tally.rejected, routeHashOf(s.nets)});
    }
    gFrames.frame2D(s.g, s.usage, "slow tier", // pd38route: video trace
                    "round " + std::to_string(r.round) + ": " + std::to_string(r.tally.accepted) + " reroutes kept");
  }

  /// Runs one round; true when the tier stops after it.
  bool runRound(int round) {
    const long long pops0 = gSearchPops; // pd38route: trace
    auto t = std::chrono::steady_clock::now();
    if (s.probe) {
      probe.startRound(s.usage);
    }
    SlowRound r{s, round, quotaOn};
    r.run();
    updateHistory(s.prices, s.usage, s.set.hist);
    probe.advance(s.usage); // Part 321: advancePresentDemand, unless the probe freezes the history
    const long long overflow = cut.realOverflow(s.g, s.usage); // Part 173: real capacity, cut or not
    s.rep.roundsRun += 1;
    recordRound(r, overflow);
    if (s.trace) {
      printRound(r, overflow, gSearchPops - pops0, PatternTimes::lap(t));
      if (s.probe) {
        probe.print(round);
      }
    }
    keepIfBest(overflow);
    if (hasConverged(r.tally)) {
      return true;
    }
    if (reclaimAfter(round, overflow)) {
      return false;
    }
    if (stops(round, overflow)) {
      return true;
    }
    stepAll(round, overflow);
    return false;
  }

  /// The round's trace line.
  void printRound(const SlowRound &r, long long overflow, long long pops, double seconds) const {
    const SlowTally &t = r.tally;
    std::cerr << "slow round " << r.round << " overflow " << overflow << " (accepted " << t.accepted << ", rejected " << t.rejected;
    if (s.set.accept == AcceptMode::kKeep) {
      std::cerr << ", kept-worse " << t.keptWorse;
    }
    std::cerr << ")";
    if (t.marginCount > 0) {
      std::cerr << " box margin mean " << (t.marginSum / t.marginCount) << ", at cap " << t.atCap << " of " << t.marginCount;
    }
    std::cerr << ", pops " << pops << ", round " << seconds << " s"; // pd38route: committed searches' expansions
    if (gSlowBatch > 0) { // pd38route
      const SlowBatchReport &b = t.batches;
      std::cerr << ", pops incl. carried " << b.popsAll << ", batches " << b.batches << ": committed " << b.committed << ", unchanged "
                << b.unchanged << ", carried " << b.carried << "; " << t.tDag << " s (search " << b.searchS << ", commit " << b.commitS
                << ", sync " << b.syncS << "; task sum " << b.taskS << ", batches' longest tasks " << b.longestS << ", longest "
                << b.topS << ")";
    } else if (gSlowDag) { // pd38route
      std::cerr << ", " << t.deferred << " deferred; graph " << t.tDag << " s, deferred " << t.tDeferred << " s, round " << seconds
                << " s";
    }
    s.printNextPrice();
    if (cut.on() && gSlowCut.full) { // Part 173
      std::cerr << " (against the cut " << totalOverflow(s.g, s.usage) << ")";
    }
    std::cerr << "\n";
  }

  /// Keeps the round's state if it is the best so far.
  void keepIfBest(long long overflow) {
    if (overflow >= s.rep.bestOverflow) {
      ++s.sinceImprovement;
      return;
    }
    s.rep.bestOverflow = overflow;
    s.sinceImprovement = 0;
    if (s.patternOn) {
      s.slowBest.mark();
    } else {
      s.rep.nets = s.nets;
    }
  }

  /// Whether the tier has converged: nothing overflows, or (where worse reroutes are put back) nothing moves any more.
  bool hasConverged(const SlowTally &t) {
    s.rep.convergedToZero = s.rep.bestOverflow == 0;
    s.rep.stalled = !s.rep.convergedToZero && s.set.accept == AcceptMode::kRevert &&
                    (t.accepted == 0 || s.sinceImprovement >= kSlowPatience);
    return s.rep.convergedToZero || s.rep.stalled;
  }

  /// Whether the overflow is at or below PD9ROUTE_STOP_AT (reached).
  bool reachedStop(long long overflow) const { return s.set.stopAt >= 0 && overflow <= s.set.stopAt; }

  /// pd18route: runs a reclaim pass after the round when one is due; returns whether it did (the tier then goes on).
  bool reclaimAfter(int round, long long overflow) {
    const bool stopNow = reachedStop(overflow);
    const bool atStop = stopNow && gSlowReclaim.atStop && !reclaimedAtStop;
    const bool every = !stopNow && gSlowReclaim.every > 0 && (round + 1) % gSlowReclaim.every == 0;
    if (round + 1 >= s.set.maxSlowRounds || (!atStop && !every)) {
      return false;
    }
    reclaimedAtStop = reclaimedAtStop || stopNow;
    if (s.patternOn) {
      s.slowBest.saveAll(s.nets); // reclaim may change any net
    }
    const ReclaimReport rr = reclaimDetours(s.d, s.nets, gSlowReclaim.settings);
    s.usage = usageFromCharges(s.g, s.nets);
    cut.reapply(s.usage); // Part 173
    s.rep.bestOverflow = std::numeric_limits<long long>::max(); // post-reclaim states are what counts
    ++reclaims;
    if (s.trace) {
      std::cerr << "slow-tier reclaim after round " << round << ": " << rr.kept << " of " << rr.candidates << " kept (" << rr.avoided
                << " skipped near overflow), 2D wire " << rr.wireBefore << " -> " << rr.wireAfter << ", 2D overflow "
                << rr.overflowBefore << " -> " << rr.overflowAfter << "\n";
    }
    return true;
  }

  /// Whether the tier stops here: at PD9ROUTE_STOP_AT, or on a plateau (Part 148).
  bool stops(int round, long long overflow) {
    if (reachedStop(overflow)) {
      if (s.trace) {
        std::cerr << "slow tier stopped: 2D overflow " << overflow << " <= PD9ROUTE_STOP_AT " << s.set.stopAt << "\n";
      }
      return true;
    }
    if (gSlowPlateau.window <= 0) {
      return false;
    }
    bestAfter.push_back(s.rep.bestOverflow);
    if (!plateauReached(bestAfter, gSlowPlateau.window, gSlowPlateau.gain, gSlowPlateau.floor)) {
      return false;
    }
    s.rep.slowPlateaued = true;
    if (s.trace) {
      std::cerr << "slow tier stopped: best " << s.rep.bestOverflow << " fell less than " << 100 * gSlowPlateau.gain
                << "% over the last " << gSlowPlateau.window << " rounds (PD39ROUTE_SLOW_PLATEAU), after round " << round << "\n";
    }
    return true;
  }

  /// Steps all that changes before the next round: the capacity cut, the over-capacity cost and the search quota.
  void stepAll(int round, long long overflow) {
    cut.step(s.g, s.usage, s.prices, round, overflow, s.trace); // Part 173
    stepOver(round + 1, overflow);                              // Part 186
    stepQuota(round + 1, overflow);                             // Part 195
  }

  /// Finishes: leaves the best state in the report.
  void finish() {
    if (s.probe) {
      probe.finish();
      s.probe = nullptr;
    }
    s.rep.slowCutRound = cut.startRound();
    if (s.patternOn) { // the best state, from the delta
      s.slowBest.restore(s.nets);
      s.rep.nets = std::move(s.nets);
    }
    s.rep.slowReclaims = reclaims;
    s.rep.escalatedCount = countEscalated(s.rep.nets);
  }
};
