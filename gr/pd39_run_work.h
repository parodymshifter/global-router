// pd39_run_work.h -- RouterRun::work(): the routing stages, the solution and the report
// Part of pd39route.cpp (R3, Part 216; split again in Part 286): included once, by pd39_run.h, at the place its code used to stand;
// not a standalone header -- it uses the code above that point. The routes are unchanged.
#pragma once

// PD39ROUTE_SLOW_TASKS (Part 192, trace only): opens the file the slow tier writes its tasks to.
inline void RouterRun::openSlowTaskDump() {
  if (!slowTaskPath.empty()) { // Part 192 (trace only)
    gSlowTaskDump = std::fopen(slowTaskPath.c_str(), "w");
    if (!gSlowTaskDump) {
      fail("PD39ROUTE_SLOW_TASKS: cannot write " + slowTaskPath);
    }
  }
}

// The 2D routing (or, with PD3ROUTE_LA_FROM, the reading of 2D routes), the memory trim and the region stage's work gate.
inline void RouterRun::routeTwoD() {
  if (!laFrom) {
    if (netTimes) { // Part 131: per-net time, by the input's net order
      gNetBase = d.nets.data();
      gNetTime.assign(d.nets.size(), std::array<float, 4>{0, 0, 0, 0});
    }
    rep = route(d, {maxFastRounds, maxSlowRounds, epsilon, {histStep, histMode, histFactor,
                streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation},
                useMSMV, useSteinerize, useExactSteiner, maxExactPins, box, cost, accept, slowPieces, stopAt,
                &pattern});
  }
  // pd35route (memory): the slow tier's nets carry their vectors' growth
  // slack (the old full-copy snapshots used to compact them as a side
  // effect, ~28% of their size); compact them once here.
  for (RoutedNet &rn : rep.nets) {
    rn.pts.shrink_to_fit();
    rn.mst.shrink_to_fit();
    rn.segs.shrink_to_fit();
    rn.charges.shrink_to_fit();
  }
  detourTrace("slow tier", rep.nets);
  gStages.mark(laFrom ? "read 2D routes" : "escalation + slow tier", &rep.nets, laFrom ? -1 : rep.bestOverflow,
               std::numeric_limits<double>::quiet_NaN(),
               laFrom ? "" : std::to_string(rep.escalatedCount) + " nets escalated, " + std::to_string(rep.roundsRun) +
                                  " rounds in all");
  if (costRel > 0.0 && region.enabled && region.costWindow > 0) { // pd38route: the work gate scaled to the design
    long long before = gSearchPops; // this thread's count: every search so far
    long long scaled = relativeCostPops(region.costPops, costRel, before);
    std::cerr << "region work gate: " << before << " search expansions before the region stage, threshold "
              << region.costPops << " -> " << scaled << " (PD38ROUTE_REGION_COST_REL " << costRel << ")\n";
    region.costPops = scaled;
  }
}

/// What became of the speculative variants when path A made them unnecessary.
static inline std::string variantsNotRun(const FallbackReport &fr) {
  if (fr.portfolioCancelled) { // Part 168: they were started and are cancelled rather than never run
    return "speculative variants cancelled (" + std::to_string(fr.portfolioRunning) + " still running when path A ended)";
  }
  return fr.portfolioNotStarted // Part 170
             ? "speculative variants not started (path A ended within PD39ROUTE_PORTFOLIO_DELAY; no copies made)"
             : "variants not run";
}

/// Why the late-stage portfolio was skipped, or how its variants ran beside path A.
static inline void printPortfolioRun(const FallbackReport &fr, long long aMax) {
  if (fr.portfolioSkipped && fr.regionA.aborted) {
    std::cerr << "late-stage portfolio: path A's region stage stopped without gain (PD39ROUTE_REGION_ABORT), "
              << variantsNotRun(fr) << "\n";
  } else if (fr.portfolioSkipped) {
    std::cerr << "late-stage portfolio: path A ended at " << fr.overflowA << " <= " << aMax << ", " << variantsNotRun(fr) << "\n";
  }
  if (gPortfolioSpec && !fr.portfolio.empty()) {
    std::cerr << "late-stage portfolio: variants ran beside path A ("
              << (fr.portfolioStartedAt < 0.0 ? std::string("started after it ended, ")
                  : gPortfolioDelay > 0.0       ? "started " + std::to_string(static_cast<long long>(fr.portfolioStartedAt + 0.5)) + " s into it, "
                                                : std::string())
              << fr.portfolioRunning << " still running when path A ended)\n";
  }
}

/// One portfolio variant's result (Part 135).
static inline void printPortfolioVariant(const FallbackReport &fr, size_t i) {
  const auto &v = fr.portfolio[i];
  std::cerr << "late-stage portfolio: variant " << i << " (" << v.spec << "): region " << v.region.before << " -> " << v.region.after
            << " in " << v.region.roundsRun << " rounds";
  if (v.region.fallbackFrom >= 0) { // Part 167
    std::cerr << " (sequential, after " << v.region.fallbackFrom << " batched rounds that reached only " << v.region.fallbackBest << ")";
  }
  std::cerr << ", then 2D overflow " << v.overflow << " (refinement: " << refineGains(v.refine) << "), wire " << v.wire;
  if (v.region.threadsMax > 0) {
    std::cerr << ", batched on " << v.region.threadsMin << "-" << v.region.threadsMax << " threads";
  }
  std::cerr << (i == fr.portfolioPick ? "  <- kept" : "") << "\n";
}

/// What paths A and B each reached.
static inline void printFallbackPaths(const FallbackReport &fr) {
  std::cerr << "reclaim fallback: path A (standard) region " << fr.regionA.before << " -> " << fr.regionA.after
            << " (" << fr.regionA.roundsRun << " rounds, " << fr.regionA.seconds << "s";
  if (fr.regionA.fallbackFrom >= 0) { // Part 167
    std::cerr << "; sequential after " << fr.regionA.fallbackFrom << " batched rounds, "
              << static_cast<long long>(fr.regionA.fallbackSeconds) << "s";
  }
  std::cerr << "), refinement -> "
            << fr.refineA.after << " (" << refineGains(fr.refineA) << "); path B (reclaim " << fr.reclaim.kept << " of " << fr.reclaim.candidates
            << ", 2D overflow " << fr.reclaim.overflowBefore << " -> " << fr.reclaim.overflowAfter << ") region "
            << fr.regionB.before << " -> " << fr.regionB.after << " (" << fr.regionB.roundsRun << " rounds, "
            << fr.regionB.seconds << "s), refinement -> " << fr.refineB.after << " ("
            << refineGains(fr.refineB) << ")\n";
}

/// Prints the fallback's choice: which path's result was kept, and why.
static inline void printFallbackChoice(const FallbackReport &fr) {
  if (!fr.ranB) {
    std::cerr << "reclaim fallback: A overflow " << fr.overflowA << " wire " << fr.wireA
              << " above PD21ROUTE_FALLBACK_A_MAX -> kept A (standard); B not run\n";
  } else if (fr.ranA) {
    std::cerr << "reclaim fallback: A overflow " << fr.overflowA << " wire " << fr.wireA << ", B overflow "
              << fr.overflowB << " wire " << fr.wireB << " -> kept " << (fr.tookB ? "B (reclaim)" : "A (standard)")
              << "\n";
  } else {
    std::cerr << "reclaim fallback: B overflow 0 wire " << fr.wireB << " -> kept B (reclaim); A not run\n";
  }
}

/// The reclaim fallback's report: how the paths and the portfolio ran and which result was kept.
inline void RouterRun::printFallbackReport(const FallbackReport &fr) {
  if (fr.parallel) {
    std::cerr << "reclaim fallback: path B ran on a second thread (its per-round trace suppressed)\n";
  }
  printPortfolioRun(fr, aMax);
  for (size_t i = 0; i < fr.portfolio.size(); ++i) {
    printPortfolioVariant(fr, i);
  }
  if (region.vcapTracks > 0) {
    std::cerr << "region virtual capacity: path A " << fr.regionA.vcapEdges << " edges, path B "
              << fr.regionB.vcapEdges << " edges, " << region.vcapTracks << " tracks (" << fr.regionA.vcapReduction
              << " units), radius " << region.vcapRadius << "\n";
  }
  printFallbackPaths(fr);
  printFallbackChoice(fr);
}

// The reclaim fallback: path A (standard) and path B (reclaim), each with region and refinement, and the pick of the better.
inline void RouterRun::runReclaimFallback(RegionReport &regRep, RefineReport &refRep) {
  FallbackReport fr = reclaimWithFallback(d, rep.nets, reclaimFb, region, refine, settings::get("VROUTE_TRACE") != nullptr,
                                          {bFirst, aMax, fallbackParallel, vcapB});
  printFallbackReport(fr);
  regRep = fr.tookB ? fr.regionB : fr.regionA;
  refRep = fr.tookB ? fr.refineB : fr.refineA;
  detourTrace("reclaim fallback (kept path)", rep.nets);
  gStages.mark("fallback (region + refinement, paths A/B)", &rep.nets, fr.tookB ? fr.overflowB : fr.overflowA,
               std::numeric_limits<double>::quiet_NaN(),
               std::string("kept ") + (fr.tookB ? "B" : "A") +
                   (fr.portfolio.empty() ? std::string()
                                         : " (portfolio of " + std::to_string(fr.portfolio.size()) + ", variant " +
                                               std::to_string(fr.portfolioPick) + ")") +
                   "; region rounds A " +
                   std::to_string(fr.regionA.roundsRun) + ", B " + std::to_string(fr.regionB.roundsRun) +
                   "; expansions " + std::to_string(fr.regionA.pops + fr.regionB.pops));
}

// The detour reclaim and the region stage, the 2D stages that run before refinement.
inline void RouterRun::reclaimAndRegion(RegionReport &regRep) {
  // pd16route's own mechanism: the detour reclaim pass, before the region stage.
  if (!reclaimFallback) {
    if (reclaim.enabled) {
      ReclaimReport rr = reclaimDetours(d, rep.nets, reclaim);
      std::cerr << "detour reclaim: " << rr.kept << " of " << rr.candidates << " candidate reroutes kept ("
                << rr.avoided << " skipped near overflow), 2D wire "
                << rr.wireBefore << " -> " << rr.wireAfter << ", 2D overflow " << rr.overflowBefore << " -> "
                << rr.overflowAfter << " (" << rr.seconds << "s)\n";
      detourTrace("detour reclaim", rep.nets);
      gStages.mark("detour reclaim", &rep.nets, rr.overflowAfter, std::numeric_limits<double>::quiet_NaN(),
                   std::to_string(rr.kept) + " of " + std::to_string(rr.candidates) + " reroutes kept");
    }
  }
  // pd5route: hotspot rip-up first (if on), then refinement polishes.
  if (region.enabled && !reclaimFallback) {
    regRep = regionNegotiate(d, rep.nets, region, settings::get("VROUTE_TRACE") != nullptr);
    detourTrace("region stage", rep.nets);
    gStages.mark("region stage", &rep.nets, regRep.after, std::numeric_limits<double>::quiet_NaN(),
                 std::to_string(regRep.roundsRun) + " rounds, " + std::to_string(regRep.pops) + " expansions");
    std::cerr << "region: box x " << regRep.box.x0 << "-" << regRep.box.x1 << " y " << regRep.box.y0 << "-"
              << regRep.box.y1 << ", " << regRep.regionNets << " nets, 2D overflow " << regRep.before
              << " -> " << regRep.after << " (" << regRep.roundsRun << " rounds"
              << (regRep.plateaued ? ", plateau stop" : "") << (regRep.costStopped ? ", work-gated plateau stop" : "")
              << ", " << regRep.seconds << "s, " << regRep.pops << " search expansions"
              << (region.vcapTracks > 0 ? ", virtual capacity on " + std::to_string(regRep.vcapEdges) + " edges" : "")
              << ")\n";
  }
}

// Refinement, the tree rebuild and the wirelength recovery, the 2D stages that run last.
inline void RouterRun::refineRebuildWl(RefineReport &refRep) {
  if (refine.enabled && !reclaimFallback) {
    refRep = refine2D(d, rep.nets, refine, settings::get("VROUTE_TRACE") != nullptr);
  }
  if (refine.enabled && !reclaimFallback) {
    detourTrace("refinement", rep.nets);
    gStages.mark("refinement", &rep.nets, refRep.after, std::numeric_limits<double>::quiet_NaN(),
                 std::to_string(refRep.itersRun) + " iterations");
  }
  // pd8route: whole-net tree rebuild, before piece recovery polishes.
  if (rebuild.enabled) {
    RebuildReport rb = rebuild2D(d, rep.nets, wl.bend, rebuild, settings::get("VROUTE_TRACE") != nullptr);
    detourTrace("tree rebuild", rep.nets);
    gStages.mark("tree rebuild", &rep.nets, -1, std::numeric_limits<double>::quiet_NaN(),
                 std::to_string(rb.rebuilt) + " nets rebuilt");
    std::cerr << "tree rebuild: 2D wire " << rb.wireBefore << " -> " << rb.wireAfter << " (" << rb.rebuilt
              << " nets rebuilt)\n";
  }
  // pd7route: overflow-safe wirelength and bend recovery, last 2D stage.
  WlReport wlRep;
  if (wl.enabled) {
    wlRep = wlRecover2D(d, rep.nets, wl, settings::get("VROUTE_TRACE") != nullptr);
    detourTrace("WL recovery", rep.nets);
    gStages.mark("wirelength recovery", &rep.nets, -1, std::numeric_limits<double>::quiet_NaN(),
                 std::to_string(wlRep.piecesImproved) + " pieces improved");
    std::cerr << "wl recovery: 2D wire " << wlRep.wireBefore << " -> " << wlRep.wireAfter << " ("
              << wlRep.piecesImproved << " pieces improved)\n";
  }
}

// Frees the 2D-only data and runs the via negotiation (layer assignment).
inline void RouterRun::assignLayers(ViaNegotiationReport &viaRep) {
  // pd35route (memory): layer assignment and everything after it read only
  // each net's segments and pins; its 2D charge log, spanning tree and pin
  // points are freed first.
  if (!twoDOnly) {
    for (RoutedNet &rn : rep.nets) {
      std::vector<ChargeRecord>().swap(rn.charges);
      std::vector<std::pair<int, int>>().swap(rn.mst);
      std::vector<Point>().swap(rn.pts);
    }
    releaseFreedMemory();
    memTrace("freeing the 2D-only net data", &rep.nets);
  }
  if (!twoDOnly) {
    viaRep = negotiateViaAssignment(d.grid, rep.nets, {viaRounds, viaPatience, viaWeight, viaKnobs,
                                     wireKnobs, laMode, laPins});
  }
}

// Writes the solution file (the ISPD 2024 / 2025 writer reports what it added) and notes it in the stage table.
inline void RouterRun::writeSolutionFile() {
  if (g24Mode) {
    g24::SolutionReport sr = writeG24Solution(outPath, g24In, rep.nets);
    std::cerr << (g24In.res.ppa ? "ISPD 2025 solution (DEF units): " : "ISPD 2024 solution: ") << sr.nets
              << " nets, " << sr.wires << " wires, " << sr.vias << " vias, " << sr.pinFixes << " pins given a via, "
              << sr.unroutedNets << " single-GCell nets given a via stack, " << sr.droppedZero
              << " zero-length pieces dropped";
    if (g24In.res.ppa) { // Part 125: the evaluator rejects bottom-layer wires
      std::cerr << ", " << sr.layer0Wires << " bottom-layer wires; PPA weights " << g24In.res.ppaWeight[0] << " "
                << g24In.res.ppaWeight[1] << " " << g24In.res.ppaWeight[2] << " " << g24In.res.ppaWeight[3];
    }
    std::cerr << "\n";
    // Part 220 (2026-11-29): the score with what the writer adds -- a via stack for every single-GCell net and a via
    // for every pin the routes miss (the evaluator counts both, the routed nets' score cannot). Before this the
    // report's last score row read 0.31% below the official evaluator on mempool_tile_rank: exactly its 10612
    // single-GCell nets' vias (wire and overflow agreed to the unit). Report only; nothing routes differently.
    double written = std::numeric_limits<double>::quiet_NaN();
    std::string what;
    if (gScore.on && !gStages.rows.empty() && !std::isnan(gStages.rows.back().objective) &&
        gStages.rows.back().vias >= 0) {
      const long long added = sr.vias - gStages.rows.back().vias;
      written = gStages.rows.back().objective + gScore.unitVia * static_cast<double>(added);
      what = "score with the writer's " + std::to_string(added) + " added vias (" + std::to_string(sr.unroutedNets) +
             " single-GCell nets, " + std::to_string(sr.pinFixes) + " pins)";
    }
    gStages.mark("write solution", nullptr, -1, written, what);
  } else {
    writeSolution(outPath, d.grid, rep.nets);
    gStages.mark("write solution", nullptr);
  }
}

// PD39ROUTE_NET_TIMES (Part 131): writes the per-net times.
inline void RouterRun::writeNetTimes() {
  if (const char *path = netTimes; path && !gNetTime.empty()) { // Part 131
    std::FILE *f = std::fopen(path, "wb");
    if (!f) {
      fail(std::string("PD39ROUTE_NET_TIMES: cannot write ") + path);
    }
    const uint64_t n = gNetTime.size();
    bool ok = std::fwrite("GRNT1\n", 1, 6, f) == 6 && std::fwrite(&n, sizeof n, 1, f) == 1 &&
              std::fwrite(gNetTime.data(), sizeof(std::array<float, 4>), gNetTime.size(), f) == gNetTime.size();
    if (std::fclose(f) != 0 || !ok) {
      fail(std::string("PD39ROUTE_NET_TIMES: write failed: ") + path);
    }
    std::cerr << "per-net times: " << n << " nets written to " << path << "\n";
  }
}

// The traces that show a mechanism acted: the pin reserve, the price seed, the two-ended search.
inline void RouterRun::reportTraces() {
  if (!gPinResH.empty()) { // Part 266 (trace): evidence the reservation acted
    std::cerr << "pin reserve: " << countTotal(gPinResReads, gPinResAny) << " wire-cost reads priced against a reserved capacity (counted per thread in blocks of 1024)\n";
  }
  if (!gSeedH.empty()) { // Part 210 (trace): evidence the seed acted
    std::cerr << "price seed: " << countTotal(gSeedReads, gSeedAny) << " wire-cost reads paid a seeded price (counted per thread in blocks of 1024)\n";
  }
  if (gSearchBidir) { // Part 197 (trace)
    std::cerr << "two-ended search: " << gBidirSearches.load() << " searches, " << gBidirFwd.load()
              << " nodes settled from the sources, " << gBidirBwd.load() << " from the sinks\n";
  }
}

/// Reports the refinement and its evictions.
inline void reportRefinement(const RefineReport &refRep) {
  std::cerr << "refinement: 2D overflow " << refRep.before << " -> " << refRep.after << " ("
            << refRep.itersRun << " iterations run" << (refRep.plateaued ? ", plateau stop" : "")
            << (refRep.lowStopped ? ", PD39ROUTE_REFINE_STOP" : "") << ", last gain at iteration "
            << refRep.lastGain << ", longest wait before a gain " << refRep.longestWait << ", " << refRep.seconds
            << "s)\n";
  if (refRep.evictBefore >= 0) { // Part 191
    std::cerr << "refine evict: 2D overflow " << refRep.evictBefore << " -> " << refRep.evictAfter << " ("
              << refRep.evictKept << " of " << refRep.evictTried << " chains kept, " << refRep.evictMoved
              << " blockers moved, +" << refRep.evictWire << " wire)\n";
  }
}

/// Reports the speculative region rounds' totals.
inline void reportRegionSpec() {
  for (const auto &kv : gRegionSpecTotal) { // Part 236
    std::cerr << "region spec total: B " << kv.first << ": pops " << std::fixed << std::setprecision(0) << kv.second.first
              << ", ceiling " << std::setprecision(2) << (kv.second.second > 0 ? kv.second.first / kv.second.second : 0.0)
              << "x on " << gThreads << " threads (sequential region rounds, speculative-exact)\n"
              << std::defaultfloat << std::setprecision(6);
  }
}

// The routing rounds, refinement, piece reroutes and region-spec totals.
inline void RouterRun::reportRounds(const RefineReport &refRep) {
  std::cerr << "routed " << rep.nets.size() << " nets, " << rep.escalatedCount
            << " escalated to the slow tier\n";
  // "2D overflow" here is still the 2D-collapsed search's own convergence
  // metric (measured against the summed cross-layer capacity, Usage::capH/
  // capV) -- it is what the 2D pricing loop actually converges against, and
  // remains meaningful as that. It is a different number from the real
  // per-layer total overflow (wire + via) the negotiation loop's own report
  // tracks below, which is what gr_verify reports on this file's actual
  // output (unless FR1ROUTE_TWOD_ONLY is set, in which case the output is
  // fr4route's old single-layer one and neither number below is comparable,
  // same as every prior generation).
  if (laFrom) {
    std::cerr << "layer assignment only (PD3ROUTE_LA_FROM=" << laFrom << "), "
              << (laMode == LaMode::kNthu ? "nthu" : "inherited") << " mode\n";
  } else {
    std::cerr << "2D overflow" << (twoDOnly ? " (FR1ROUTE_TWOD_ONLY set: no layer assignment ran)" : "")
              << ": " << rep.bestOverflow << " (" << rep.roundsRun << " total rounds run)\n";
    std::cerr << (rep.convergedToZero ? "converged to zero overflow\n"
                                       : rep.stalled ? "stalled: no improvement for "
                                                         "several rounds, stopping\n"
                                                     : "hit the round cap\n");
  }
  if (refine.enabled) {
    reportRefinement(refRep);
  }
  if (piecesTotal > 0) {
    std::cerr << "piece reroutes: " << piecesTotal << ", by L/Z pattern (no maze): " << patternedTotal << "\n";
  }
  if (gDetourProbe > 0) { // Part 235
    reportDetourProbe(std::cerr);
  }
  reportRegionSpec();
}

// The real (wire + via) overflow the via negotiation reached.
inline void RouterRun::reportVia(const ViaNegotiationReport &viaRep) {
  if (!twoDOnly) {
    std::cerr << "real (wire+via) overflow: " << viaRep.bestOverflow << " (best at round "
              << viaRep.bestRound << " of " << viaRep.roundsRun << " run)\n";
    std::cerr << (viaRep.convergedToZero
                      ? "via negotiation converged to zero overflow\n"
                      : viaRep.stalled ? "via negotiation stalled: no improvement for "
                                          "several rounds, stopping\n"
                                       : "via negotiation hit the round cap\n");
  }
}

inline int RouterRun::work() {
  openSlowTaskDump();
  routeTwoD();
  RegionReport regRep;
  RefineReport refRep;
  if (reclaimFallback) {
    runReclaimFallback(regRep, refRep);
  }
  reclaimAndRegion(regRep);
  refineRebuildWl(refRep);
  // Part 162: the forced-overflow report, on the final 2D routes (layer assignment frees them below)
  if (!g24Mode && !laFrom) {
    const char *fr = forcedReport;
    if (!(fr && std::string(fr) == "0")) {
      if (forcedOverflowReport(d, rep.nets, forcedSide, forcedSpots, fr && *fr && std::string(fr) != "1" ? fr : "")) {
        gStages.mark("forced-overflow report", nullptr);
      }
    }
  }
  ViaNegotiationReport viaRep;
  assignLayers(viaRep);
  memTrace("layer assignment", &rep.nets);
  writeSolutionFile();
  writeNetTimes();
  gStages.print(std::cerr);
  auto t1 = std::chrono::steady_clock::now();
  reportTraces();
  reportRounds(refRep);
  reportVia(viaRep);
  std::cerr << std::chrono::duration<double>(t1 - t0).count() << "s\n";
  return 0;
}
