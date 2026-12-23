// pd39_run_settings3.h -- the part of RouterRun::readSettings() that reads the settings of its topic groups, each in its own step()
// Part of pd39route.cpp (R3, Part 216; split again in Part 286): included once, by pd39_run.h, at the place its code used to stand;
// not a standalone header -- it uses the code above that point. The routes are unchanged.
#pragma once

// The start-up trace of the batched region stage: B nets per batch, spread over sp-tile cells, and the children set.
void RouterRun::printRegionBatch(int B, int sp) {
  std::cerr << "region stage batched (path A): " << B << " nets per batch, "
            << (sp > 0 ? "spread over " + std::to_string(sp) + "-tile cells" : std::string("net order"))
            << (region.batchBox ? ", box conflict rule" : "")
            << (region.batchUntil > 0 ? ", rounds before " + std::to_string(region.batchUntil) + " only"
                                      : std::string())
            << (region.batchRounds > 0 ? ", " + std::to_string(region.batchRounds) + "x the rounds"
                                       : std::string())
            << (region.batchMax > 0 ? ", stages entering with at most " + std::to_string(region.batchMax) +
                                          " units of overflow only"
                                    : std::string())
            << (region.batchAdapt > 0 ? ", adaptive: " + std::to_string(region.batchAdapt) +
                                            "x the rounds, sequential once batched rounds stop improving"
                                      : std::string())
            << (region.batchFallback > 0 ? ", rerun sequentially if the batched rounds gain less than " +
                                               std::to_string(region.batchFallback) + " units"
                                         : std::string())
            << "\n";
}

// Group 7, part c of 5: 1 steps, from PD39ROUTE_REGION_BATCH to PD39ROUTE_REGION_BATCH.
void RouterRun::readSettingsGroup7c() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_BATCH"); v && *v) { // Part 159: B[,spread]
      int B = -1, sp = 0, bx = 0;
      char tail = 0;
      const int n = std::sscanf(v, "%d,%d,%d%c", &B, &sp, &bx, &tail);
      if (!(n >= 1 && n <= 3) || B < 0 || B > 100000 || sp < 0 || sp > 100000 || (bx != 0 && bx != 1)) {
        fail(std::string("PD39ROUTE_REGION_BATCH must be B[,spread[,box]] (B 0-100000, spread 0-100000, box 0 or 1; "
                         "got '") + v + "')");
      }
      region.batch = B;
      region.batchSpread = sp;
      region.batchBox = bx == 1;
      readRegionBatchChildren();
      if (B > 0) {
        printRegionBatch(B, sp);
      }
    }
  });
}

// Group 7, part d of 5: 4 steps, from PD39ROUTE_REGION_A1 to PD39ROUTE_REGION_WL_FLOOR.
void RouterRun::readSettingsGroup7d() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_A1"); v && *v) { // Part 157 (trace only): rounds r1,r2,...
      std::stringstream ss(v);
      std::string t;
      while (std::getline(ss, t, ',')) {
        char *end = nullptr;
        const long k = std::strtol(t.c_str(), &end, 10);
        if (t.empty() || *end || k < 0) {
          fail(std::string("PD39ROUTE_REGION_A1 must be a list of round numbers r1,r2,... (got '") + v + "')");
        }
        gRegionA1Rounds.push_back(static_cast<int>(k));
      }
      std::cerr << "region A1 replay (trace only) at rounds " << v << "\n";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_DUMP"); v && *v) { // Part 140 (trace only)
      gRegionDumpPrefix = v;
      outputOk(gRegionDumpPrefix + ".A.txt", "PD39ROUTE_REGION_DUMP");
      std::cerr << "region dump: " << gRegionDumpPrefix << ".<A|A<variant>|B>.txt\n";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SEARCH_TRACE"); v && std::string(v) == "1") { // Part 138
      gSearchTraceOn = true;
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_WL_FLOOR"); v) { // Part 138
      char *end = nullptr;
      const double x = std::strtod(v, &end);
      if (!*v || *end || !std::isfinite(x) || x < 0) {
        fail(std::string("PD39ROUTE_REGION_WL_FLOOR must be a number >= 0 (got '") + v + "')");
      }
      region.wlFloor = x;
      if (x > 0) {
        std::cerr << "region WL floor: the region stage's WL term is max(NTHU's factor, " << x << ")\n";
      }
    }
  });
}

// Group 7, part e of 5: 2 steps, from PD39ROUTE_REGION_BOX_EVIDENCE to PD39ROUTE_REGION_LAGRANGE.
void RouterRun::readSettingsGroup7e() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_BOX_EVIDENCE"); v) { // Part 138
      char *end = nullptr;
      const long x = std::strtol(v, &end, 10);
      if (!*v || *end || x < 0 || x > 100000) {
        fail(std::string("PD39ROUTE_REGION_BOX_EVIDENCE must be an integer 0-100000 (got '") + v + "')");
      }
      region.evidenceStep = static_cast<int>(x);
      if (region.evidenceStep > 0) {
        std::cerr << "region box evidence: each net's margin from " << region.boxInit << ", +" << region.evidenceStep
                  << " after a box-limited reroute that left it overflowed (to the region box cap)\n";
      }
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_LAGRANGE"); v) {
      char *end = nullptr;
      const double x = std::strtod(v, &end);
      if (!*v || *end || !std::isfinite(x) || x < 0) {
        fail(std::string("PD39ROUTE_REGION_LAGRANGE must be a number >= 0 (got '") + v + "')");
      }
      region.lagrange = x;
    }
  });
}

// Group 7, the exponential multipliers (Part 289), read after the additive step they replace.
void RouterRun::readSettingsExpMult() {
  step([&] {
    const char *v = settings::get("PD39ROUTE_REGION_EXPMULT");
    if (!v) {
      return;
    }
    if (!parseExpMult(v, region.expMult)) {
      fail(std::string("PD39ROUTE_REGION_EXPMULT must be rate[,start], rate >= 0, start > 0 (got '") + v + "')");
    }
    if (region.expMult.rho > 0 && region.lagrange > 0) {
      fail("PD39ROUTE_REGION_EXPMULT cannot be combined with PD39ROUTE_REGION_LAGRANGE (one rule prices the edges)");
    }
  });
}

// Group 8 of 9: 22 steps, from PD39ROUTE_REGION_OVER to (none).
void RouterRun::readSettingsGroup8() {
  readSettingsGroup8a();
  readSettingsGroup8b();
  readSettingsGroup8c();
  readSettingsGroup8d();
  readSettingsGroup8e();
}

// Group 8, part a of 5: 2 steps, from PD39ROUTE_REGION_OVER to PD39ROUTE_PORTFOLIO.
void RouterRun::readSettingsGroup8a() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_OVER"); v) { // Part 179: the over-capacity cost's slack
      char *end = nullptr;
      const double x = std::strtod(v, &end);
      if (!*v || *end || !std::isfinite(x) || x < 0 || x > 1000) {
        fail(std::string("PD39ROUTE_REGION_OVER must be a number 0-1000 (got '") + v + "')");
      }
      region.overSlack = x;
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_PORTFOLIO"); v && *v) {
      std::stringstream ss(v);
      std::string spec;
      while (std::getline(ss, spec, ';')) {
        RegionSettings probe = region;
        std::string err;
        if (!applyRegionVariant(spec, probe, err)) {
          fail("PD39ROUTE_PORTFOLIO: " + err);
        }
        gPortfolio.push_back(spec);
      }
      if (const char *w = settings::get("PD39ROUTE_PORTFOLIO_WHEN"); w) {
        const std::string sw(w);
        if (sw != "after" && sw != "always" && sw != "speculative") {
          fail("PD39ROUTE_PORTFOLIO_WHEN must be after, always or speculative (got '" + sw + "')");
        }
        gPortfolioAfter = sw != "always";
        gPortfolioSpec = sw == "speculative";
      }
      if (const char *w = settings::get("PD39ROUTE_PORTFOLIO_DELAY"); w) { // Part 170
        char *end = nullptr;
        const double x = std::strtod(w, &end);
        if (end == w || *end != '\0' || !(x >= 0.0) || x > 1e9) {
          fail(std::string("PD39ROUTE_PORTFOLIO_DELAY must be a number of seconds >= 0 (got '") + w + "')");
        }
        if (x > 0.0 && !gPortfolioSpec) {
          fail("PD39ROUTE_PORTFOLIO_DELAY needs PD39ROUTE_PORTFOLIO_WHEN=speculative");
        }
        gPortfolioDelay = x;
      }
    }
  });
}

// Group 8, part b of 5: 5 steps, from ? to ?.
void RouterRun::readSettingsGroup8b() {
  // Settings that cannot run together -- checked after every region setting is parsed (Part 159: the
  // WALL_H / BOX_EVIDENCE check used to sit before BOX_EVIDENCE was read, so it never fired).
  step([&] {
    if (region.wallB > 0 && region.damp > 0) { // Part 150: damping discounts edges below the table's minimum
      fail("PD39ROUTE_REGION_WALL_H cannot be combined with PD39ROUTE_REGION_DAMP (the bound would not hold)");
    }
  });
  step([&] {
    if (region.wallB > 0 && region.evidenceStep > 0) { // Part 150: its bound covers paths inside the box only
      fail("PD39ROUTE_REGION_WALL_H cannot be combined with PD39ROUTE_REGION_BOX_EVIDENCE (the box-limit proof "
           "needs a bound that also holds outside the box)");
    }
  });
  step([&] {
    if (gSearchBidir) { // Part 197: both rest on the one-ended search's heuristic
      std::vector<std::string> specs = gPortfolio;
      specs.insert(specs.begin(), std::string());
      for (const std::string &spec : specs) {
        RegionSettings v = region;
        std::string err;
        if (!spec.empty() && !applyRegionVariant(spec, v, err)) {
          continue; // reported where the portfolio is parsed
        }
        if (v.wallB > 0 || v.evidenceStep > 0) {
          fail("PD39ROUTE_SEARCH_BIDIR cannot be combined with PD39ROUTE_REGION_WALL_H or PD39ROUTE_REGION_BOX_EVIDENCE"
               " (or the portfolio keys wall= / evidence=): both rest on the one-ended search's heuristic");
        }
      }
    }
  });
  step([&] {
    if (region.batch > 0 && (region.evidenceStep > 0 || region.cooldown > 0 || region.damp > 0 || region.wallB > 0)) {
      fail("PD39ROUTE_REGION_BATCH cannot be combined with PD39ROUTE_REGION_BOX_EVIDENCE, _COOLDOWN, _DAMP or "
           "_WALL_H (they keep per-net state the batched round does not carry)");
    }
  });
  step([&] {
    if (region.batch > 0 && !gRegionA1Rounds.empty()) {
      fail("PD39ROUTE_REGION_BATCH cannot be combined with PD39ROUTE_REGION_A1 (the replay measures the "
           "sequential round)");
    }
  });
}

// Group 8, part c of 5: 5 steps, from ? to PD38ROUTE_REGION_COST_REL.
void RouterRun::readSettingsGroup8c() {
  step([&] {
    if (region.damp > 0 || region.cooldown > 0) {
      std::cerr << "region damping: route-change discount " << region.damp << ", cooldown " << region.cooldown
                << " rounds\n";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD23ROUTE_VCAP_B"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD23ROUTE_VCAP_B must be 0 or 1 (got '" + sv + "')");
      }
      vcapB = sv == "1";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD22ROUTE_FALLBACK_PARALLEL"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD22ROUTE_FALLBACK_PARALLEL must be 0 or 1 (got '" + sv + "')");
      }
      fallbackParallel = sv == "1";
    }
  });
  // pd19route's own mechanism: the reclaim with a fallback.
  step([&] {
    if (const char *v = settings::get("PD19ROUTE_RECLAIM_FALLBACK"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD19ROUTE_RECLAIM_FALLBACK must be 0 or 1 (got '" + sv + "')");
      }
      reclaimFallback = sv == "1";
    }
  });
  step([&] {
    {
      std::string err;
      if (!parseCostRel(settings::get("PD38ROUTE_REGION_COST_REL"), costRel, err)) {
        fail(err);
      }
    }
  });
}

// Group 8, part d of 5: 4 steps, from PD16ROUTE_RECLAIM_RATIO to ?.
void RouterRun::readSettingsGroup8d() {
  step([&] {
    {
    std::string err;
    if (!parseReclaimSettings(nullptr, settings::get("PD16ROUTE_RECLAIM_RATIO"),
                              settings::get("PD16ROUTE_RECLAIM_MIN_EXCESS"), settings::get("PD16ROUTE_RECLAIM_MU"),
                              settings::get("PD16ROUTE_RECLAIM_MARGIN"), settings::get("PD16ROUTE_RECLAIM_PASSES"),
                              reclaimFb, err) ||
        !parseReclaimAvoid(settings::get("PD17ROUTE_RECLAIM_AVOID"), reclaimFb, err)) {
      fail(err);
    }
    }
  });
  step([&] {
    if (const char *v = settings::get("PD20ROUTE_FALLBACK_ORDER"); v) {
      std::string sv(v);
      if (sv != "both" && sv != "bfirst") {
        fail("PD20ROUTE_FALLBACK_ORDER must be both or bfirst (got '" + sv + "')");
      }
      bFirst = sv == "bfirst";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD21ROUTE_FALLBACK_A_MAX"); v) {
      char *end = nullptr;
      long long x = std::strtoll(v, &end, 10);
      if (end == v || *end != '\0' || x < -1) {
        fail(std::string("PD21ROUTE_FALLBACK_A_MAX must be an integer >= -1 (got '") + v + "')");
      }
      aMax = x;
    }
  });
  step([&] {
    if (reclaimFallback && fallbackParallel && aMax < 0) {
      fail("PD22ROUTE_FALLBACK_PARALLEL=1 needs PD21ROUTE_FALLBACK_A_MAX >= 0");
    }
  });
}

// Group 8, part e of 5: 6 steps, from PD16ROUTE_RECLAIM to PD39ROUTE_FORCED_REPORT.
void RouterRun::readSettingsGroup8e() {
  step([&] {
    {
    std::string err;
    if (!parseReclaimSettings(settings::get("PD16ROUTE_RECLAIM"), settings::get("PD16ROUTE_RECLAIM_RATIO"),
                              settings::get("PD16ROUTE_RECLAIM_MIN_EXCESS"), settings::get("PD16ROUTE_RECLAIM_MU"),
                              settings::get("PD16ROUTE_RECLAIM_MARGIN"), settings::get("PD16ROUTE_RECLAIM_PASSES"),
                              reclaim, err) ||
        !parseReclaimAvoid(settings::get("PD17ROUTE_RECLAIM_AVOID"), reclaim, err)) {
      fail(err);
    }
    }
  });
  step([&] {
    forcedReport = settings::get("PD39ROUTE_FORCED_REPORT");
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_FORCED_REPORT_SIDE"); v && *v) {
      forcedSide = settings::intValue("PD39ROUTE_FORCED_REPORT_SIDE", v);
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_FORCED_REPORT_HOTSPOTS"); v && *v) {
      forcedSpots = settings::intValue("PD39ROUTE_FORCED_REPORT_HOTSPOTS", v);
    }
  });
  step([&] {
    if (forcedSide < 1 || forcedSide > 64 || forcedSpots < 0 || forcedSpots > 1000) {
      fail("PD39ROUTE_FORCED_REPORT_SIDE must be 1-64 and PD39ROUTE_FORCED_REPORT_HOTSPOTS 0-1000");
    }
  });
  step([&] {
    if (forcedReport && *forcedReport && std::string(forcedReport) != "0" && std::string(forcedReport) != "1") {
      outputOk(forcedReport, "PD39ROUTE_FORCED_REPORT");
    }
  });
}

// Group 9 of 9: 4 steps, from PD39ROUTE_NET_TIMES to (none).
void RouterRun::readSettingsGroup9() {
  step([&] {
    netTimes = settings::get("PD39ROUTE_NET_TIMES"); // Part 131
  });
  step([&] {
    if (netTimes) {
      outputOk(netTimes, "PD39ROUTE_NET_TIMES");
    }
  });
  step([&] { // Part 258: whether a launcher sealed these settings (a mismatch is a problem, settings::sealProblems)
    size_t n = 0;
    for (const settings::Info &i : settings::kTable) {
      n += std::strcmp(i.name, "GR_SETTINGS_SEAL") != 0 && settings::envValue(environ, i.name) != nullptr;
    }
    if (settings::get("GR_SETTINGS_SEAL")) {
      std::cerr << "settings: sealed, " << n << " settings, every one given by the launcher\n";
    } else {
      std::cerr << "settings: unsealed, " << n << " settings from the environment (not checked against a launcher's "
                   "list; the flows seal theirs, gr/settings_env.py)\n";
    }
  });
  step([&] { // Part 257 (the user, 2026-12-12): every setting that is set but will not act, named in the log
    for (const std::string &s : settings::ignored(environ, g24Mode ? 1 : 0)) {
      std::cerr << "setting ignored: " << s << "\n";
    }
  });
}

