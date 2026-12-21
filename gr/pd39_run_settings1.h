// pd39_run_settings1.h -- the part of RouterRun::readSettings() that reads the settings of its topic groups, each in its own step()
// Part of pd39route.cpp (R3, Part 216; split again in Part 286): included once, by pd39_run.h, at the place its code used to stand;
// not a standalone header -- it uses the code above that point. The routes are unchanged.
#pragma once

// Group 1 of 9: 20 steps, from PD37ROUTE_THREADS to VROUTE_HIST_STEP.
void RouterRun::readSettingsGroup1() {
  readSettingsGroup1a();
  readSettingsGroup1b();
  readSettingsGroup1c();
  readSettingsGroup1d();
  readSettingsGroup1e();
}

// Group 1, part a of 5: 4 steps, from PD37ROUTE_THREADS to PD38ROUTE_P3D_REUSE.
void RouterRun::readSettingsGroup1a() {
  step([&] {
    if (const char *v = settings::get("PD37ROUTE_THREADS"); v) {
      char *end = nullptr;
      long t = std::strtol(v, &end, 10);
      if (!*v || *end || t < 1 || t > 256) {
        fail(std::string("PD37ROUTE_THREADS must be 1..256 (got '") + v + "')");
      }
      gThreads = static_cast<int>(t);
    }
  });
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_SLOW_DAG"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD38ROUTE_SLOW_DAG must be 0 or 1 (got '" + sv + "')");
      }
      gSlowDag = sv == "1";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_FRAMES"); v && *v) {
      gFrames.on = true;
      gRecordCarried = true;
      gFrames.dir = v;
      folderOk(v, "PD38ROUTE_FRAMES");
      gFrames.t0 = std::chrono::steady_clock::now();
      if (const char *w = settings::get("PD38ROUTE_FRAME_SIDE"); w) {
        gFrames.side = std::max(16, settings::intValue("PD38ROUTE_FRAME_SIDE", w));
      }
      if (const char *w = settings::get("PD38ROUTE_FRAME_SPLIT"); w) {
        gFrames.split = std::max(1, settings::intValue("PD38ROUTE_FRAME_SPLIT", w));
      }
    }
  });
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_P3D_REUSE"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD38ROUTE_P3D_REUSE must be 0 or 1 (got '" + sv + "')");
      }
      gP3dReuse = sv == "1";
    }
  });
}

// Group 1, part b of 5: 4 steps, from PD38ROUTE_P3D_SKIP to PD38ROUTE_SLOW_SPREAD.
void RouterRun::readSettingsGroup1b() {
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_P3D_SKIP"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD38ROUTE_P3D_SKIP must be 0 or 1 (got '" + sv + "')");
      }
      gP3dSkip = sv == "1";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_PATTERN_DAG"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD38ROUTE_PATTERN_DAG must be 0 or 1 (got '" + sv + "')");
      }
      gPatternDag = sv == "1";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_SLOW_BATCH"); v) {
      char *end = nullptr;
      long b = std::strtol(v, &end, 10);
      if (!*v || *end || b < 0 || b > 1000000) {
        fail(std::string("PD38ROUTE_SLOW_BATCH must be 0..1000000 (got '") + v + "')");
      }
      gSlowBatch = static_cast<int>(b);
    }
  });
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_SLOW_SPREAD"); v) {
      char *end = nullptr;
      long t = std::strtol(v, &end, 10);
      if (!*v || *end || t < 0 || t > 100000) {
        fail(std::string("PD38ROUTE_SLOW_SPREAD must be 0..100000 GCells (got '") + v + "')");
      }
      gSlowSpread = static_cast<int>(t);
    }
  });
}

// Group 1, part c of 5: 3 steps, from PD38ROUTE_SLOW_CONFLICT to PD39ROUTE_SLOW_SEARCHES.
void RouterRun::readSettingsGroup1c() {
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_SLOW_CONFLICT"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD38ROUTE_SLOW_CONFLICT must be 0 or 1 (got '" + sv + "')");
      }
      gSlowConflict = sv == "1";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SEARCH_BIDIR"); v) { // Part 197: read before route()
      const std::string sv(v);
      if (sv != "0" && sv != "1" && sv != "2") {
        fail("PD39ROUTE_SEARCH_BIDIR must be 0, 1 or 2 (got '" + sv + "')");
      }
      gSearchBidir = sv != "0";
      gSearchBidirPotentials = sv == "2"; // Part 199
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SLOW_SEARCHES"); v) { // Part 193: K; Part 195: K,below
      char *end = nullptr;
      const long k = std::strtol(v, &end, 10);
      long long below = std::numeric_limits<long long>::max();
      bool ok = *v && end != v && k >= 0 && k <= 1000000;
      if (ok && *end == ',') {
        char *e2 = nullptr;
        below = std::strtoll(end + 1, &e2, 10);
        ok = e2 != end + 1 && !*e2 && below >= 0;
      } else if (ok) {
        ok = !*end;
      }
      if (!ok) {
        fail(std::string("PD39ROUTE_SLOW_SEARCHES must be K[,below] with K 0..1000000 and below >= 0 (got '") + v + "')");
      }
      gSlowBatchSearches = static_cast<int>(k);
      gSlowBatchSearchesBelow = below;
    }
  });
}

// Group 1, part d of 5: 3 steps, from PD39ROUTE_SLOW_TASKS to PD37ROUTE_CELL.
void RouterRun::readSettingsGroup1d() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SLOW_TASKS"); v && *v) { // Part 192 (trace only): file[,every]
      std::string sv(v), file = sv;
      const size_t c = sv.rfind(',');
      if (c != std::string::npos) {
        file = sv.substr(0, c);
        char *end = nullptr;
        const long e = std::strtol(sv.c_str() + c + 1, &end, 10);
        if (c + 1 == sv.size() || *end || e < 1) {
          fail("PD39ROUTE_SLOW_TASKS must be file[,every] with every >= 1 (got '" + sv + "')");
        }
        gSlowTaskEvery = static_cast<int>(e);
      }
      slowTaskPath = file; // opened when the work starts
      outputOk(file, "PD39ROUTE_SLOW_TASKS");
    }
  });
  step([&] {
    if (const char *v = settings::get("PD38ROUTE_SLOW_LPT"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD38ROUTE_SLOW_LPT must be 0 or 1 (got '" + sv + "')");
      }
      gSlowBatchLpt = sv == "1";
    }
  });
  step([&] {
    if (const char *v = settings::get("PD37ROUTE_CELL"); v) {
      char *end = nullptr;
      long c = std::strtol(v, &end, 10);
      if (!*v || *end || c < 1 || c > 1024) {
        fail(std::string("PD37ROUTE_CELL must be 1..1024 (got '") + v + "')");
      }
      gCommuteCell = static_cast<int>(c);
    }
  });
}

// Group 1, part e of 5: 6 steps, from PD39ROUTE_LA_CELL to VROUTE_HIST_STEP.
void RouterRun::readSettingsGroup1e() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_LA_CELL"); v) { // Part 129
      char *end = nullptr;
      long c = std::strtol(v, &end, 10);
      if (!*v || *end || c < 0 || c > 1024) {
        fail(std::string("PD39ROUTE_LA_CELL must be 0..1024 (got '") + v + "')");
      }
      gLaCell = static_cast<int>(c);
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_LA_CRIT"); v) { // Part 132
      if (std::strcmp(v, "0") && std::strcmp(v, "1")) {
        fail(std::string("PD39ROUTE_LA_CRIT must be 0 or 1 (got '") + v + "')");
      }
      gLaCrit = v[0] == '1';
    }
  });
  step([&] {
    if (const char *e = settings::get("VROUTE_EPS"); e) {
      epsilon = settings::realValue("VROUTE_EPS", e);
    }
  });
  step([&] {
    if (const char *r = settings::get("VROUTE_FAST_ROUNDS"); r) {
      maxFastRounds = settings::intValue("VROUTE_FAST_ROUNDS", r);
    }
  });
  step([&] {
    if (const char *r = settings::get("VROUTE_SLOW_ROUNDS"); r) {
      maxSlowRounds = settings::intValue("VROUTE_SLOW_ROUNDS", r);
    }
  });
  step([&] {
    if (const char *s = settings::get("VROUTE_HIST_STEP"); s) {
      histStep = settings::realValue("VROUTE_HIST_STEP", s);
    }
  });
}

// Group 2 of 9: 17 steps, from VROUTE_HIST_FACTOR to PD4ROUTE_REFINE.
void RouterRun::readSettingsGroup2() {
  readSettingsGroup2a();
  readSettingsGroup2b();
  readSettingsGroup2c();
  readSettingsGroup2d();
}

// Group 2, part a of 4: 8 steps, from VROUTE_HIST_FACTOR to VROUTE_MSMV.
void RouterRun::readSettingsGroup2a() {
  step([&] {
    if (const char *f = settings::get("VROUTE_HIST_FACTOR"); f) {
      histFactor = settings::realValue("VROUTE_HIST_FACTOR", f);
    }
  });
  step([&] {
    if (const char *m = settings::get("VROUTE_HIST_MODE"); m && std::string(m) == "mult") {
      histMode = HistMode::kMultiplicative;
    } else if (m && std::string(m) == "ratio") { // m: the if's own (Part 215, review F5)
      histMode = HistMode::kRatio;
    }
  });
  step([&] {
    if (const char *s = settings::get("VROUTE_HIST_STREAK"); s) {
      streakThreshold = std::max(1, settings::intValue("VROUTE_HIST_STREAK", s));
    }
  });
  step([&] {
    if (const char *s = settings::get("VROUTE_HIST_SCALE"); s && std::string(s) == "overflow") {
      scaleByOverflow = true;
    }
  });
  step([&] {
    if (const char *r = settings::get("VROUTE_HIST_RELAX"); r) {
      relaxEnabled = std::string(r) != "0";
    }
  });
  step([&] {
    if (const char *r = settings::get("VROUTE_HIST_RATIO_EXPONENT"); r) {
      ratioExponent = settings::realValue("VROUTE_HIST_RATIO_EXPONENT", r);
    }
  });
  step([&] {
    if (const char *r = settings::get("VROUTE_HIST_EXPONENT_ESCALATION"); r) {
      exponentEscalation = settings::realValue("VROUTE_HIST_EXPONENT_ESCALATION", r);
    }
  });
  step([&] {
    if (const char *r = settings::get("VROUTE_MSMV"); r) {
      useMSMV = std::string(r) != "0";
    }
  });
}

// Group 2, part b of 4: 7 steps, from FR3ROUTE_STEINERIZE to PD3ROUTE_LA_FROM.
void RouterRun::readSettingsGroup2b() {
  // fr3route's own mechanism: FR3ROUTE_STEINERIZE=0 reproduces fr1route's
  // exact plain-MST topology for direct comparison. Still governs the
  // fallback path below this file's own exact solve (either the nets it
  // skips by degree cap, or all nets if the exact solve itself is off).
  step([&] {
    if (const char *r = settings::get("FR3ROUTE_STEINERIZE"); r) {
      useSteinerize = std::string(r) != "0";
    }
  });
  // This file's own new mechanism: FR4ROUTE_EXACT_STEINER=0 disables the
  // exact Dreyfus-Wagner solve entirely, reproducing fr3route's own exact
  // behavior for direct comparison.
  step([&] {
    if (const char *r = settings::get("FR4ROUTE_EXACT_STEINER"); r) {
      useExactSteiner = std::string(r) != "0";
    }
  });
  step([&] {
    if (const char *r = settings::get("FR4ROUTE_EXACT_MAX_PINS"); r) {
      maxExactPins = settings::intValue("FR4ROUTE_EXACT_MAX_PINS", r);
    }
  });
  // This file's own mechanism: slow-tier search-box growth.
  step([&] {
    {
      std::string err;
      if (!parseBoxGrowth(settings::get("NV11ROUTE_BOX_MODE"), settings::get("NV11ROUTE_BOX_INIT"),
                          settings::get("NV11ROUTE_BOX_GROW"), settings::get("NV11ROUTE_BOX_CAP"), box, err)) {
        fail(err);
      }
    }
  });
  // This file's own mechanism: the 2D pricing model.
  step([&] {
    {
      std::string err;
      if (!parseCostSettings(settings::get("PD1ROUTE_COST"), settings::get("PD1ROUTE_WL_FLOOR"), cost, err)) {
        fail(err);
      }
    }
  });
  // pd3route's own mechanism: layer-assignment mode, and the
  // layer-assignment-only rerun from an existing route file.
  step([&] {
    {
      std::string err;
      if (!parseLaMode(settings::get("PD3ROUTE_LA"), laMode, err)) {
        fail(err);
      }
    }
  });
  step([&] {
    laFrom = settings::get("PD3ROUTE_LA_FROM");
  });
}

// Group 2, part c of 4: 1 steps, from PD5ROUTE_REGION to PD5ROUTE_REGION.
void RouterRun::readSettingsGroup2c() {
  // pd5route's own mechanism 2: hotspot rip-up.
  step([&] {
    {
      std::string err;
      if (!parseRegionSettings(settings::get("PD5ROUTE_REGION"), settings::get("PD5ROUTE_REGION_EXPAND"),
                               settings::get("PD5ROUTE_REGION_ROUNDS"), settings::get("PD5ROUTE_REGION_BOX_INIT"),
                               settings::get("PD5ROUTE_REGION_BOX_GROW"), region, err)) {
        fail(err);
      }
    }
  });
}

// Group 2, part d of 4: 1 steps, from PD4ROUTE_REFINE to PD4ROUTE_REFINE.
void RouterRun::readSettingsGroup2d() {
  // pd4route's own mechanism: the refinement stage.
  step([&] {
    {
      std::string err;
      if (!parseRefineSettings(settings::get("PD4ROUTE_REFINE"), settings::get("PD4ROUTE_REFINE_ITERS"),
                               settings::get("PD4ROUTE_REFINE_BOX_INIT"), settings::get("PD4ROUTE_REFINE_BOX_INC"),
                               settings::get("PD4ROUTE_REFINE_ACCEPT"), refine, err) ||
          !parseRefineOrder(settings::get("PD5ROUTE_REFINE_ORDER"), settings::get("PD5ROUTE_SEED"), refine, err)) {
        fail(err);
      }
      if (const char *v = settings::get("PD39ROUTE_REFINE_SHIFT"); v) { // Part 152: k[,radius]
        int k = -1, r = 2;
        char tail = 0;
        const int n = std::sscanf(v, "%d,%d%c", &k, &r, &tail);
        if (!(n == 1 || n == 2) || k < 0 || k > 1000 || r < 0 || r > 1000) {
          fail(std::string("PD39ROUTE_REFINE_SHIFT must be k[,radius] (0-1000 each; got '") + v + "')");
        }
        refine.shiftK = k;
        refine.shiftRadius = r;
      }
      if (const char *v = settings::get("PD39ROUTE_REFINE_EVICT"); v) { // Part 191: nets[,margin[,blockers[,passes]]]
        int n = -1, m = 10, b = 8, p = 3;
        char tail = 0;
        const int got = std::sscanf(v, "%d,%d,%d,%d%c", &n, &m, &b, &p, &tail);
        if (got < 1 || got > 4 || n < 0 || n > 10000000 || m < 0 || m > 10000 || b < 1 || b > 10000 || p < 1 ||
            p > 1000) {
          fail(std::string("PD39ROUTE_REFINE_EVICT must be nets[,margin[,blockers[,passes]]] (nets 0-1e7, margin "
                           "0-1e4, blockers 1-1e4, passes 1-1000; got '") + v + "')");
        }
        refine.evictNets = n;
        refine.evictMargin = m;
        refine.evictBlockers = b;
        refine.evictPasses = p;
      }
      if (const char *v = settings::get("PD39ROUTE_REFINE_KEEP_ABOVE"); v) { // Part 213: N
        char *end = nullptr;
        const long long x = std::strtoll(v, &end, 10);
        if (!*v || *end || x < 0) {
          fail(std::string("PD39ROUTE_REFINE_KEEP_ABOVE must be an integer >= 0 (got '") + v + "')");
        }
        refine.keepAbove = x;
      }
      if (const char *v = settings::get("PD39ROUTE_REFINE_STOP"); v) { // Part 168: W
        char *end = nullptr;
        const long x = std::strtol(v, &end, 10);
        if (!*v || *end || x < 0 || x > 1000000) {
          fail(std::string("PD39ROUTE_REFINE_STOP must be an integer >= 0 (got '") + v + "')");
        }
        refine.lowStop = static_cast<int>(x);
        if (x > 0) {
          std::cerr << "refinement: below PD12ROUTE_PLATEAU_MIN, stop after " << x
                    << " iterations in a row without gain (PD39ROUTE_REFINE_STOP)\n";
        }
      }
      if (const char *v = settings::get("PD39ROUTE_REFINE_ANNEAL"); v) { // Part 147: T0,alpha
        double t0 = -1, alpha = -1;
        char tail = 0;
        if (std::sscanf(v, "%lf,%lf%c", &t0, &alpha, &tail) != 2 || !(t0 >= 0) || !(alpha > 0 && alpha <= 1)) {
          fail(std::string("PD39ROUTE_REFINE_ANNEAL must be T0,alpha (T0 >= 0, 0 < alpha <= 1; got '") + v + "')");
        }
        refine.annealT0 = t0;
        refine.annealAlpha = alpha;
        if (t0 > 0 && refine.accept != AcceptMode::kRevert) {
          fail("PD39ROUTE_REFINE_ANNEAL needs PD4ROUTE_REFINE_ACCEPT=revert (it softens the revert rule)");
        }
        if (t0 > 0) {
          std::cerr << "refinement annealing: T0 " << t0 << ", x" << alpha << " per iteration\n";
        }
      }
    }
  });
}

// Group 3 of 9: 26 steps, from PD12ROUTE_REGION_PLATEAU to PD39ROUTE_TIMING_REF.
void RouterRun::readSettingsGroup3() {
  readSettingsGroup3a();
  readSettingsGroup3b();
  readSettingsGroup3c();
  readSettingsGroup3d();
  readSettingsGroup3e();
}

// Group 3, part a of 5: 2 steps, from PD12ROUTE_REGION_PLATEAU to ?.
void RouterRun::readSettingsGroup3a() {
  // pd12route's own mechanism: the plateau stop for both stages.
  step([&] {
    {
      std::string err;
      double gain = 0.01;
      long long minOverflow = 0;
      if (!parsePlateauSettings(settings::get("PD12ROUTE_REGION_PLATEAU"), settings::get("PD12ROUTE_REFINE_PLATEAU"),
                                settings::get("PD12ROUTE_PLATEAU_GAIN"), settings::get("PD12ROUTE_PLATEAU_MIN"),
                                region.plateau, refine.plateau, gain, minOverflow, err)) {
        fail(err);
      }
      region.plateauGain = refine.plateauGain = gain;
      region.plateauMin = refine.plateauMin = minOverflow;
      // pd13route's own mechanism: the stage margin caps.
      if (!parseBoxCaps(settings::get("PD13ROUTE_REGION_BOX_CAP"), settings::get("PD13ROUTE_REFINE_BOX_CAP"),
                        region.boxCap, refine.boxCap, err)) {
        fail(err);
      }
      if (const char *v = settings::get("PD39ROUTE_REGION_BOX_CAP_B"); v) { // Part 141
        char *end = nullptr;
        const long x = std::strtol(v, &end, 10);
        if (!*v || *end || x < 0 || x > 1000000) {
          fail(std::string("PD39ROUTE_REGION_BOX_CAP_B must be an integer >= 0 (got '") + v + "')");
        }
        region.boxCapB = static_cast<int>(x);
      }
      // pd14route's own mechanism: the work-gated region plateau stop.
      if (!parseCostPlateau(settings::get("PD14ROUTE_REGION_COST_WINDOW"), settings::get("PD14ROUTE_REGION_COST_POPS"),
                            region.costWindow, region.costPops, err)) {
        fail(err);
      }
      if (const char *v = settings::get("PD39ROUTE_REGION_COST_REROUTES"); v) { // Part 199
        char *end = nullptr;
        const long long n = std::strtoll(v, &end, 10);
        if (!*v || *end || n < 0) {
          fail(std::string("PD39ROUTE_REGION_COST_REROUTES must be an integer >= 0 (got '") + v + "')");
        }
        region.costReroutes = n;
      }
    }
  });
  step([&] {
    if (laFrom && !*laFrom) {
      fail("PD3ROUTE_LA_FROM is set but empty");
    }
  });
}

// Group 3, part b of 5: 8 steps, from PD2ROUTE_ACCEPT to NV2ROUTE_HIST_SCALE.
void RouterRun::readSettingsGroup3b() {
  // pd2route's own mechanism: slow-tier acceptance rule.
  step([&] {
    {
      std::string err;
      if (!parseAcceptMode(settings::get("PD2ROUTE_ACCEPT"), accept, err)) {
        fail(err);
      }
    }
  });
  // This file's own new mechanism, finally making this long-reserved flag
  // functional: FR1ROUTE_TWOD_ONLY=1 skips negotiateViaAssignment() entirely,
  // reproducing fr4route's exact single-layer, zero-via output.
  step([&] {
    twoDOnly = settings::get("FR1ROUTE_TWOD_ONLY") != nullptr;
  });

  // This file's own new mechanism: the via-negotiation loop's own knobs,
  // independent of the 2D stage's VROUTE_HIST_* above (separate ViaPrices
  // instance) -- see the file header for each one's role. Carried over
  // from nv1route's own NV1ROUTE_* vars, renamed NV2ROUTE_* for this
  // file's own functional reads.
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_VIA_WEIGHT"); r) {
      viaWeight = settings::realValue("NV2ROUTE_VIA_WEIGHT", r);
    }
  });
  step([&] {
    if (const char *s = settings::get("NV2ROUTE_HIST_STEP"); s) {
      viaKnobs.step = settings::realValue("NV2ROUTE_HIST_STEP", s);
    }
  });
  step([&] {
    if (const char *f = settings::get("NV2ROUTE_HIST_FACTOR"); f) {
      viaKnobs.factor = settings::realValue("NV2ROUTE_HIST_FACTOR", f);
    }
  });
  step([&] {
    if (const char *m = settings::get("NV2ROUTE_HIST_MODE"); m && std::string(m) == "mult") {
      viaKnobs.mode = HistMode::kMultiplicative;
    } else if (m && std::string(m) == "ratio") { // m: the if's own (Part 215, review F5)
      viaKnobs.mode = HistMode::kRatio;
    }
  });
  step([&] {
    if (const char *s = settings::get("NV2ROUTE_HIST_STREAK"); s) {
      viaKnobs.streakThreshold = std::max(1, settings::intValue("NV2ROUTE_HIST_STREAK", s));
    }
  });
  step([&] {
    if (const char *s = settings::get("NV2ROUTE_HIST_SCALE"); s && std::string(s) == "overflow") {
      viaKnobs.scaleByOverflow = true;
    }
  });
}

// Group 3, part c of 5: 8 steps, from NV2ROUTE_HIST_RELAX to NV2ROUTE_WIRE_HIST_MODE.
void RouterRun::readSettingsGroup3c() {
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_HIST_RELAX"); r) {
      viaKnobs.relaxEnabled = std::string(r) != "0";
    }
  });
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_HIST_RATIO_EXPONENT"); r) {
      viaKnobs.ratioExponent = settings::realValue("NV2ROUTE_HIST_RATIO_EXPONENT", r);
    }
  });
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_HIST_EXPONENT_ESCALATION"); r) {
      viaKnobs.exponentEscalation = settings::realValue("NV2ROUTE_HIST_EXPONENT_ESCALATION", r);
    }
  });
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_VIA_ROUNDS"); r) {
      viaRounds = settings::intValue("NV2ROUTE_VIA_ROUNDS", r);
    }
  });
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_VIA_PATIENCE"); r) {
      viaPatience = settings::intValue("NV2ROUTE_VIA_PATIENCE", r);
    }
  });

  // This file's own new mechanism: the wire-history knobs, same roles as
  // the via ones above, independent WirePrices instance.
  step([&] {
    if (const char *s = settings::get("NV2ROUTE_WIRE_HIST_STEP"); s) {
      wireKnobs.step = settings::realValue("NV2ROUTE_WIRE_HIST_STEP", s);
    }
  });
  step([&] {
    if (const char *f = settings::get("NV2ROUTE_WIRE_HIST_FACTOR"); f) {
      wireKnobs.factor = settings::realValue("NV2ROUTE_WIRE_HIST_FACTOR", f);
    }
  });
  step([&] {
    if (const char *m = settings::get("NV2ROUTE_WIRE_HIST_MODE"); m && std::string(m) == "mult") {
      wireKnobs.mode = HistMode::kMultiplicative;
    } else if (m && std::string(m) == "ratio") { // m: the if's own (Part 215, review F5)
      wireKnobs.mode = HistMode::kRatio;
    }
  });
}

// Group 3, part d of 5: 6 steps, from NV2ROUTE_WIRE_HIST_STREAK to PD33ROUTE_AP.
void RouterRun::readSettingsGroup3d() {
  step([&] {
    if (const char *s = settings::get("NV2ROUTE_WIRE_HIST_STREAK"); s) {
      wireKnobs.streakThreshold = std::max(1, settings::intValue("NV2ROUTE_WIRE_HIST_STREAK", s));
    }
  });
  step([&] {
    if (const char *s = settings::get("NV2ROUTE_WIRE_HIST_SCALE"); s && std::string(s) == "overflow") {
      wireKnobs.scaleByOverflow = true;
    }
  });
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_WIRE_HIST_RELAX"); r) {
      wireKnobs.relaxEnabled = std::string(r) != "0";
    }
  });
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_WIRE_HIST_RATIO_EXPONENT"); r) {
      wireKnobs.ratioExponent = settings::realValue("NV2ROUTE_WIRE_HIST_RATIO_EXPONENT", r);
    }
  });
  step([&] {
    if (const char *r = settings::get("NV2ROUTE_WIRE_HIST_EXPONENT_ESCALATION"); r) {
      wireKnobs.exponentEscalation = settings::realValue("NV2ROUTE_WIRE_HIST_EXPONENT_ESCALATION", r);
    }
  });

  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD33ROUTE_AP"); v) {
        std::string sv(v);
        if (sv != "first" && sv != "align") {
          fail("PD33ROUTE_AP must be first or align (got '" + sv + "')");
        }
        align = sv == "align";
        std::cerr << "ISPD 2024 access points: " << sv << "\n";
      }
    }
  });
}

// Group 3, part e of 5: 2 steps, from PD39ROUTE_POWER_LAYERS to PD39ROUTE_TIMING_REF.
void RouterRun::readSettingsGroup3e() {
  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD39ROUTE_POWER_LAYERS"); v) { // Part 133
        std::vector<double> pk;
        if (!parseDoubleList(v, pk) || pk.size() != 1 || pk[0] < 0) {
          fail(std::string("PD39ROUTE_POWER_LAYERS must be one number kp >= 0 (got '") + v + "')");
        }
        powerK = pk[0];
        const char *c = settings::get("PD39ROUTE_LAYER_C");
        if (!c || !parseDoubleList(c, layerC) || layerC.empty()) {
          fail("PD39ROUTE_POWER_LAYERS needs PD39ROUTE_LAYER_C=c1,...,cL (one capacitance per layer)");
        }
        gTiming.on = true;
      }
    }
  });
  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD39ROUTE_TIMING_REF"); v) { // Part 133
        std::string sv(v);
        std::vector<double> q;
        if (sv == "worst") {
          gTiming.refQ = -1;
        } else if (parseDoubleList(v, q) && q.size() == 1 && q[0] >= 0 && q[0] < 1) {
          gTiming.refQ = q[0];
        } else {
          fail("PD39ROUTE_TIMING_REF must be worst or a fraction 0 <= q < 1 (got '" + sv + "')");
        }
      }
    }
  });
}

// Group 4 of 9: 16 steps, from PD39ROUTE_TIMING_LAYERS to PD39ROUTE_SKIP_GIANT.
void RouterRun::readSettingsGroup4() {
  readSettingsGroup4a();
  readSettingsGroup4b();
  readSettingsGroup4c();
  readSettingsGroup4d();
  readSettingsGroup4e();
}

