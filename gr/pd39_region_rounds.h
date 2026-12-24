// pd39_region_rounds.h -- the region stage's loop over its rounds: what each reports, when the stage stops, and the stage itself; split
// out of pd39_core07.h in Part 298 (2026-12-23). Included once, by pd39_region_stage.h; not a standalone header.

#pragma once

/// Part 159: the batches' part of a round's trace line.
inline void printRegionBatches(const RegionSettings &rs, const RegionBatchStats &b) {
  std::cerr << " batched B " << rs.batch << " spread " << rs.batchSpread << (rs.batchBox ? " box rule" : "") << ": " << b.batches
            << " batches, committed " << b.committed << ", unchanged " << b.unchanged << ", carried " << b.carried << std::fixed
            << std::setprecision(3) << " (search " << b.searchS << " s, commit " << b.commitS << " s, sync " << b.syncS
            << " s; task sum " << b.taskS << " s, batches' longest " << b.longestS << " s)" << std::defaultfloat
            << std::setprecision(6);
}

/// Part 138: a round's searches, by cost ratio and box fill (share of pops).
inline void printRegionSearches(const SearchTraceStats &t) {
  auto pct = [&](long long x) { return t.pops > 0 ? 100.0 * double(x) / double(t.pops) : 0.0; };
  std::cerr << std::fixed << std::setprecision(1) << " searches " << t.n << ", pops% by ratio <2 " << pct(t.popsR[0]) << " 2-10 "
            << pct(t.popsR[1]) << " 10-100 " << pct(t.popsR[2]) << " 100-1e3 " << pct(t.popsR[3]) << " >=1e3 " << pct(t.popsR[4])
            << " h=0 " << pct(t.popsR[5]) << "; by box fill <0.1 " << pct(t.popsF[0]) << " 0.1-0.5 " << pct(t.popsF[1])
            << " 0.5-0.9 " << pct(t.popsF[2]) << " >=0.9 " << pct(t.popsF[3]) << "; searches by ratio";
  for (int ri = 0; ri < SearchTraceStats::kR; ++ri) {
    std::cerr << " " << t.nR[ri];
  }
  std::cerr << std::defaultfloat << std::setprecision(6);
}

/// The region stage's rounds, from its prepared state to its report.
struct RegionRounds {
  RegionStage &s;                 ///< the stage
  const std::atomic<bool> *cancel; ///< set by another thread to stop (cancel) the stage, or null

  /// Runs rounds until the budget is used or a stop applies.
  void run() {
    for (int r = 0; r < s.plan.roundCap && s.prog.spent < s.plan.budget - 1e-9; ++r) {
      if (cancel && cancel->load()) {
        s.rep.cancelled = true;
        return;
      }
      if (runRound(r)) {
        return;
      }
    }
  }

  /// Runs round r; true when the stage stops after it.
  bool runRound(int r) {
    const int margin = s.rep.lastMargin = stageMargin(s.rs.boxInit, s.rs.boxGrow, r, s.rs.boxCap);
    if (s.dump) {
      edgeHalo(s.g, s.usage, 1 + s.g.minSpacing[0], s.haloH, s.haloV); // Part 140: at the round's start
    }
    const bool wallOn = s.rs.wallB > 0 && r >= s.rs.wallFrom; // Part 150
    if (wallOn) {
      wallBuild(s.wall, s.g, s.prices);
    }
    gWall = wallOn ? &s.wall : nullptr;
    RegionRound round{s, r, margin, wallOn, isBatched(r)};
    round.run();
    s.rep.evLimited += round.limited;
    s.rep.evGrew += round.grew;
    advancePresentDemand(s.prices, s.usage);
    stepMultipliers(s.rs.expMult, s.rs.lagrange, s.usage, s.lagH, s.lagV);
    const long long total = totalOverflow(s.g, s.usage);
    endRound(round, total);
    if (total == 0) {
      return true;
    }
    note(round, total);
    return !switchToSequential(round) && stops(r);
  }

  /// Part 159: whether round r runs in batches: path A only; Part 165: entry gate; Part 160: up to batchUntil; Part 161: not once switched.
  bool isBatched(int r) const {
    return s.rs.batch > 0 && s.plan.pathA && s.plan.batchEntry && (s.rs.batchUntil == 0 || r < s.rs.batchUntil) && !s.prog.switched;
  }

  /// Reports a finished round and keeps its routes when they are the best so far.
  void endRound(const RegionRound &round, long long total) {
    s.rep.roundsRun = round.r + 1;
    if (s.dump) {
      dumpRound(round.r, total);
    }
    grprof::event("region round", round.r); // Part 126: Instruments marker
    if (s.trace) {
      printRound(round, total);
    }
    gSearchTrace = SearchTraceStats{};
    if (total < s.rep.after) {
      s.rep.after = total;
      for (size_t k = 0; k < s.members.size(); ++k) {
        s.best[k] = {s.nets[s.members[k]].charges, s.nets[s.members[k]].segs};
      }
    }
  }

  /// Part 140: R round total, then O h|v edge excess for every edge over capacity.
  void dumpRound(int r, long long total) {
    *s.dump << "R " << r << " " << total << "\n";
    dumpExcess('h', s.usage.h, s.usage.capH);
    dumpExcess('v', s.usage.v, s.usage.capV);
  }

  /// The excess of one direction's edges, for the dump.
  void dumpExcess(char dir, const std::vector<int> &use, const std::vector<int> &cap) {
    for (size_t e = 0; e < use.size(); ++e) {
      if (use[e] > cap[e]) {
        *s.dump << "O " << dir << " " << e << " " << use[e] - cap[e] << "\n";
      }
    }
  }

  /// The round's trace line.
  void printRound(const RegionRound &round, long long total) const {
    std::cerr << "region round " << round.r << ": 2D overflow " << total << " (rerouted " << round.rerouted << ", pops "
              << gSearchPops - s.prog.popsAfter.back() << ")";
    if (round.wallOn) { // Part 150
      std::cerr << " wall-h B " << s.wall.B << " (lowered " << s.wall.lowered << ")";
    }
    if (round.batched) {
      printRegionBatches(s.rs, round.bstats);
    }
    if (s.rs.evidenceStep > 0) {
      const int mx = s.evMargin.empty() ? 0 : std::max(0, *std::max_element(s.evMargin.begin(), s.evMargin.end()));
      std::cerr << " box evidence: limited " << round.limited << ", grew " << round.grew << ", margin mean " << meanMargin()
                << " max " << mx;
    }
    if (gSearchTraceOn) {
      printRegionSearches(gSearchTrace);
    }
    std::cerr << "\n";
  }

  /// The mean of the evidence margins.
  double meanMargin() const {
    const long long sum = std::accumulate(s.evMargin.begin(), s.evMargin.end(), 0LL);
    return s.evMargin.empty() ? 0.0 : double(sum) / s.evMargin.size();
  }

  /// Notes a round's totals in the progress.
  void note(const RegionRound &round, long long total) {
    RegionProgress &p = s.prog;
    p.bestAfter.push_back(s.rep.after);
    p.popsAfter.push_back(gSearchPops);
    p.reroutesAfter.push_back(p.reroutesAfter.back() + round.rerouted); // Part 199
    p.spent += round.batched && s.plan.adaptive ? 1.0 / s.rs.batchAdapt : 1.0; // Part 161
    p.trajBest.push_back(p.trajBest.empty() ? total : std::min(p.trajBest.back(), total));
  }

  /// Part 161: gives batched rounds up for sequential ones once they stall; returns whether it did.
  bool switchToSequential(const RegionRound &round) {
    RegionProgress &p = s.prog;
    if (!s.plan.adaptive || !round.batched || !plateauReached(p.trajBest, s.rs.plateau, s.rs.plateauGain, 0)) {
      return false;
    }
    p.switched = true;
    s.rep.switchedAt = round.r + 1;
    p.bestAfter.assign(1, s.rep.after);
    p.popsAfter.assign(1, gSearchPops);
    p.reroutesAfter.assign(1, 0);
    if (s.trace) {
      std::cerr << "region stage: batched rounds stopped improving (best " << p.trajBest.back() << ", under "
                << 100 * s.rs.plateauGain << "% in " << s.rs.plateau << " rounds) after round " << round.r
                << "; sequential rounds from round " << round.r + 1 << ", " << s.plan.budget - p.spent << " of the "
                << s.plan.budget << "-round budget left\n";
    }
    return true;
  }

  /// Whether the stage stops after round r: a plateau, too little gain for the work, or no gain on a large start.
  bool stops(int r) {
    const RegionProgress &p = s.prog;
    const RegionSettings &rs = s.rs;
    if (plateauReached(p.bestAfter, rs.plateau, rs.plateauGain, rs.plateauMin)) {
      return s.rep.plateaued = true;
    }
    if (workGatedPlateau(p.bestAfter, p.popsAfter, rs.costWindow, rs.costPops, rs.plateauGain) ||
        (rs.costReroutes > 0 && // Part 199
         workGatedPlateau(p.bestAfter, p.reroutesAfter, rs.costWindow, rs.costReroutes, rs.plateauGain))) {
      return s.rep.costStopped = true;
    }
    if (rs.abortAbove > 0 && s.rep.before > rs.abortAbove && r + 1 >= rs.abortRounds && s.rep.after >= s.rep.before) {
      return s.rep.aborted = true; // Part 146: no gain on a large start by now
    }
    return false;
  }

  /// Finishes: puts the best routes back, or the entry routes when a sequential rerun is due, and completes the report.
  void finish() {
    gWall = s.savedWall; // Part 150
    s.rep.wallBuilds = s.wall.builds;
    s.rep.wallLowered = s.wall.lowered;
    for (size_t k = 0; k < s.members.size(); ++k) {
      s.nets[s.members[k]].charges = s.best[k].first;
      s.nets[s.members[k]].segs = s.best[k].second;
    }
    if (!s.entryRoutes.empty() && !s.prog.switched && !s.rep.cancelled && s.rep.before - s.rep.after < s.rs.batchFallback) {
      for (size_t k = 0; k < s.members.size(); ++k) { // Part 167: back to the entry routes for the sequential rerun
        s.nets[s.members[k]] = std::move(s.entryRoutes[k]);
      }
      s.rep.fallbackDue = true;
      s.rep.fallbackBest = s.prog.trajBest.empty() ? s.rep.before : s.prog.trajBest.back();
    }
    if (!s.evMargin.empty()) {
      s.rep.evMeanMargin = meanMargin();
    }
    s.rep.pops = gSearchPops - s.prog.popsAtStart;
  }
};

/// One region stage as configured; regionNegotiate (below) adds Part 167's sequential rerun.
inline RegionReport regionNegotiateOnce(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &rs, bool trace,
                                        const std::atomic<bool> *cancel) {
  RegionReport rep;
  const auto stageStart = std::chrono::steady_clock::now();
  Usage usage = usageFromCharges(d.grid, nets);
  rep.before = rep.after = totalOverflow(d.grid, usage);
  if (!overflowRegion(d.grid, usage, rs.expand, rep.box)) {
    return rep;
  }
  RegionStage stage{d.grid, nets, rs, trace, usage, rep};
  stage.prepare();
  RegionRounds rounds{stage, cancel};
  rounds.run();
  rounds.finish();
  rep.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
  return rep;
}
