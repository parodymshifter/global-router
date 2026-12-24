// pd39_run_settings2.h -- the part of RouterRun::readSettings() that reads the settings of its topic groups, each in its own step()
// Part of pd39route.cpp (R3, Part 216; split again in Part 286): included once, by pd39_run.h, at the place its code used to stand;
// not a standalone header -- it uses the code above that point. The routes are unchanged.
#pragma once

// Reads settings group 4a: 3 steps, from PD39ROUTE_TIMING_LAYERS to PD39ROUTE_TIMING_KMIN.
inline void RouterRun::readSettingsGroup4a() {
  step([&] {
    if (g24Mode) {
      readTimingLayers(timingK, layerR);
    }
  });
  step([&] {
    if (const char *mv = settings::get("PD39ROUTE_TIMING_SLACK_MODE"); mv) { // checked here; applied with the slack
      const std::string mode = mv;
      if (mode != "replace" && mode != "min") {
        fail("PD39ROUTE_TIMING_SLACK_MODE must be replace or min (got '" + mode + "')");
      }
    }
  });
  step([&] {
      readTimingKmin();
  });
}

// Reads settings group 4b: 4 steps, from PD39ROUTE_TIMING_SCALE to PD33ROUTE_LA_COST.
inline void RouterRun::readSettingsGroup4b() {
  step([&] {
    {
      const char *sc = settings::get("PD39ROUTE_TIMING_SCALE");
      std::string scale = sc ? sc : "1";
      if (scale != "1" && scale != "weights") {
        fail("PD39ROUTE_TIMING_SCALE must be 1 or weights (got '" + scale + "')");
      }
    }
  });
  step([&] {
    if (const char *bv = settings::get("PD39ROUTE_TIMING_BENEFIT"); bv && *bv) { // checked here; applied with the timing set-up
      timingBenefit(bv);
    }
  });
  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD33ROUTE_VIA_DEMAND"); v) {
        std::string sv(v);
        if (sv != "0" && sv != "1") {
          fail("PD33ROUTE_VIA_DEMAND must be 0 or 1 (got '" + sv + "')");
        }
        gViaDemand.on = sv == "1";
      }
    }
  });
  step([&] {
    if (g24Mode) {
      readLaCost();
    }
  });
}

// Reads settings group 4c: 4 steps, from PD34ROUTE_2D_COST to PD33ROUTE_VIA_DEMAND.
inline void RouterRun::readSettingsGroup4c() {
  step([&] {
    if (g24Mode) {
      readScoreCost2D();
    }
  });
  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD34ROUTE_2D_HIST"); v) {
        std::string sv(v);
        if (sv != "0" && sv != "1") {
          fail("PD34ROUTE_2D_HIST must be 0 or 1 (got '" + sv + "')");
        }
        gScore2D.hist = sv == "1";
      }
    }
  });
  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD35ROUTE_PATTERN3D"); v) {
        const int k = pattern3DPasses(v);
        if (k > 0 && !gScore.on) {
          fail("PD35ROUTE_PATTERN3D needs PD33ROUTE_LA_COST=score (it prices with the score)");
        }
        gPattern3D.passes = k;
      }
    }
  });
  step([&] {
    if (!g24Mode) {
      if (const char *v = settings::get("PD33ROUTE_VIA_DEMAND"); v && std::string(v) != "0") {
        fail("PD33ROUTE_VIA_DEMAND needs an ISPD 2024 design (.cap .net solution)");
      }
    }
  });
}

// Reads settings group 4d: 4 steps, from PD33ROUTE_LA_COST to PD35ROUTE_PATTERN3D.
inline void RouterRun::readSettingsGroup4d() {
  step([&] {
    if (!g24Mode) {
      if (const char *v = settings::get("PD33ROUTE_LA_COST"); v && std::string(v) != "nthu") {
        fail("PD33ROUTE_LA_COST=score needs an ISPD 2024 design (.cap .net solution)");
      }
    }
  });
  step([&] {
    if (!g24Mode) {
      if (const char *v = settings::get("PD33ROUTE_AP"); v && std::string(v) != "first") {
        fail("PD33ROUTE_AP=align needs an ISPD 2024 design (.cap .net solution)");
      }
    }
  });
  step([&] {
    if (!g24Mode) {
      if (const char *v = settings::get("PD34ROUTE_2D_COST"); v && std::string(v) != "pd") {
        fail("PD34ROUTE_2D_COST=score needs an ISPD 2024 design (.cap .net solution)");
      }
    }
  });
  step([&] {
    if (!g24Mode) {
      if (const char *v = settings::get("PD35ROUTE_PATTERN3D"); v) {
        const int k = pattern3DPasses(v);
        gPattern3D.passes = k;
        gPattern3D.mode2008 = k > 0;
        if (k > 0) {
          std::cerr << "3D pattern reroute passes (ISPD 2008 cost): " << k << "\n";
        }
      }
    }
  });
}

// Reads settings group 4e: 1 step, PD39ROUTE_SKIP_GIANT.
inline void RouterRun::readSettingsGroup4e() {
  step([&] { readFlag("PD39ROUTE_SKIP_GIANT", skipGiant); }); // Part 212
}

// Reads settings group 5: 13 steps, from PD11ROUTE_PATTERN to PD9ROUTE_STOP_AT.
inline void RouterRun::readSettingsGroup5() {
  readSettingsGroup5a();
  readSettingsGroup5b();
  readSettingsGroup5c();
  readSettingsGroup5d();
  readSettingsGroup5e();
}

// Reads settings group 5a: 3 steps, from PD11ROUTE_PATTERN to PD10ROUTE_PATTERN_FIRST.
inline void RouterRun::readSettingsGroup5a() {
  // pd11route's own mechanism: the batched pattern stage.
  step([&] {
    {
      if (const char *v = settings::get("PD11ROUTE_PATTERN"); v) {
        std::string sv(v);
        if (sv != "0" && sv != "1") {
          fail("PD11ROUTE_PATTERN must be 0 or 1 (got '" + sv + "')");
        }
        pattern.enabled = sv == "1";
      }
      auto num = [&](const char *name, int lo, int &dst) {
        if (const char *v = settings::get(name); v) {
          char *end = nullptr;
          long x = std::strtol(v, &end, 10);
          if (end == v || *end != '\0' || x < lo || x > 1000000) {
            fail(std::string(name) + " must be an integer >= " + std::to_string(lo) + " (got '" + v + "')");
          }
          dst = static_cast<int>(x);
        }
      };
      num("PD11ROUTE_PATTERN_ROUNDS", 1, pattern.rounds);
      num("PD11ROUTE_PATTERN_CELL", 1, pattern.cell);
    }
  });
  // pd10route's own mechanism: pattern-first piece reroutes (default on).
  step([&] {
    patternFirst = true;
  });
  step([&] { readFlag("PD10ROUTE_PATTERN_FIRST", patternFirst); });
}

// Reads settings group 5b: 3 steps, from PD39ROUTE_REGION_SPEC to PD9ROUTE_SLOW_PIECES.
inline void RouterRun::readSettingsGroup5b() {
  step([&] { // Part 236: trace only -- routes unchanged
    if (const char *v = settings::get("PD39ROUTE_REGION_SPEC"); v) {
      std::stringstream ss(v);
      std::string item;
      while (std::getline(ss, item, ',')) {
        char *end = nullptr;
        const long b = std::strtol(item.c_str(), &end, 10);
        if (item.empty() || *end != '\0' || b < 1 || b > 1000000) {
          fail("PD39ROUTE_REGION_SPEC must be window sizes, comma-separated, each 1 or more (got '" + std::string(v) + "')");
        }
        gRegionSpec.push_back(static_cast<int>(b));
      }
    }
  });
  step([&] { // Part 235: trace only -- routes unchanged
    if (const char *v = settings::get("PD39ROUTE_DETOUR_PROBE"); v) {
      gDetourProbe = settings::intValue("PD39ROUTE_DETOUR_PROBE", v);
      if (gDetourProbe < 0) {
        fail("PD39ROUTE_DETOUR_PROBE must be 0 (off) or a positive sampling interval (got '" + std::string(v) + "')");
      }
    }
  });
  // pd9route's own mechanisms: search-stage piece reroutes and a threshold stop.
  step([&] { readFlag("PD9ROUTE_SLOW_PIECES", slowPieces); });
}

// Reads settings group 5c: 2 steps, from PD39ROUTE_SEARCH_DUMP to PD39ROUTE_P3D_DUMP.
inline void RouterRun::readSettingsGroup5c() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SEARCH_DUMP"); v && *v) { // Part 153 (trace only): prefix,every,minpops; Part 197: read before route(), so `all` covers the slow tier
      std::string sv(v);
      if (sv.size() > 4 && sv.compare(sv.size() - 4, 4, ",all") == 0) { // Part 197: every search of the run
        gSearchDump.all = true;
        sv.erase(sv.size() - 4);
      }
      const size_t c1 = sv.rfind(','), c0 = c1 == std::string::npos ? std::string::npos : sv.rfind(',', c1 - 1);
      if (c0 == std::string::npos) {
        fail("PD39ROUTE_SEARCH_DUMP must be prefix,every,minpops (got '" + sv + "')");
      }
      gSearchDump.prefix = sv.substr(0, c0);
      outputOk(gSearchDump.prefix + ".0.txt", "PD39ROUTE_SEARCH_DUMP");
      gSearchDump.every = settings::longValue("PD39ROUTE_SEARCH_DUMP (every)", sv.substr(c0 + 1, c1 - c0 - 1).c_str());
      gSearchDump.minPops = settings::longValue("PD39ROUTE_SEARCH_DUMP (minpops)", sv.substr(c1 + 1).c_str());
      if (gSearchDump.every <= 0 || gSearchDump.minPops < 0) {
        fail("PD39ROUTE_SEARCH_DUMP: every must be >= 1 and minpops >= 0 (got '" + sv + "')");
      }
    }
  });
  step([&] { readDump("PD39ROUTE_P3D_DUMP", gP3dDump, outputOk); }); // Part 264 (trace only): prefix,every
}

// Reads settings group 5d: 2 steps, from PD39ROUTE_LA_DUMP to PD39ROUTE_SLOW_PLATEAU.
inline void RouterRun::readSettingsGroup5d() {
  step([&] { readDump("PD39ROUTE_LA_DUMP", gLaDump, outputOk); }); // Part 263 (trace only): prefix,every
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SLOW_PLATEAU"); v) { // Part 148: window,gain%,floor -- read before route() runs the slow tier
      int w = -1;
      double gp = -1;
      long long fl = -1;
      char tail = 0;
      if (std::sscanf(v, "%d,%lf,%lld%c", &w, &gp, &fl, &tail) != 3 || w < 0 || !(gp >= 0 && gp <= 100) || fl < 0) {
        fail(std::string("PD39ROUTE_SLOW_PLATEAU must be window,gain%,floor (window >= 0, gain 0-100, floor >= 0; got '") +
             v + "')");
      }
      gSlowPlateau.window = w;
      gSlowPlateau.gain = gp / 100.0;
      gSlowPlateau.floor = fl;
      if (w > 0) {
        std::cerr << "slow tier plateau stop: best down < " << gp << "% over " << w << " rounds while >= " << fl << "\n";
      }
    }
  });
}

// Reads settings group 5e: 3 steps, from PD39ROUTE_SLOW_CUT to PD9ROUTE_STOP_AT.
inline void RouterRun::readSettingsGroup5e() {
  step([&] {
    readSlowCut();
  });
  step([&] {
    readSlowOver();
  });
  step([&] {
    if (const char *v = settings::get("PD9ROUTE_STOP_AT"); v) {
      char *end = nullptr;
      long long x = std::strtoll(v, &end, 10);
      if (end == v || *end != '\0' || x < 0) {
        fail(std::string("PD9ROUTE_STOP_AT must be an integer >= 0 (got '") + v + "')");
      }
      stopAt = x;
    }
  });
}

// Reads settings group 6: 10 steps, from PD16ROUTE_RECLAIM_RATIO to PD6ROUTE_PIECES.
inline void RouterRun::readSettingsGroup6() {
  readSettingsGroup6a();
  readSettingsGroup6b();
  readSettingsGroup6c();
}

// Reads settings group 6a: 4 steps, from PD16ROUTE_RECLAIM_RATIO to PD39ROUTE_SKIP_GIANT.
inline void RouterRun::readSettingsGroup6a() {
  // pd18route's own mechanism: the slow tier's reclaim settings.
  step([&] { readSlowReclaim(); });
  step([&] {
    {
      lowMem = settings::get("PD35ROUTE_LOWMEM") ? settings::get("PD35ROUTE_LOWMEM") : "auto";
      if (lowMem != "auto" && lowMem != "0" && lowMem != "1") {
        fail("PD35ROUTE_LOWMEM must be auto, 0 or 1 (got '" + lowMem + "')");
      }
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_ROUND0"); v && *v) { // Part 210
      const std::string sv(v);
      if (sv != "all" && sv != "over") {
        fail("PD39ROUTE_REGION_ROUND0 must be all or over (got '" + sv + "')");
      }
      gRegionRound0Over = sv == "over";
      if (gRegionRound0Over) {
        std::cerr << "region stage: round 0 reroutes only nets on over-capacity edges (PD39ROUTE_REGION_ROUND0=over)\n";
      }
    }
  });
  step([&] {
    if (g24Mode && settings::get("PD39ROUTE_SKIP_GIANT")) { // Part 212: the 2024 / 2025 contests route every net
      fail("PD39ROUTE_SKIP_GIANT is for ISPD 2008 designs (that contest exempts nets above 1000 pins)");
    }
  });
}

// Reads settings group 6b: 3 steps, from PD39ROUTE_PRICE_SEED to PD7ROUTE_LA_PINS.
inline void RouterRun::readSettingsGroup6b() {
  step([&] {
    readPriceSeed(g24Mode, priceSeedPath);
  });
  step([&] {
    readPinReserve();
  });
  step([&] { readFlag("PD7ROUTE_LA_PINS", laPins); });
}

// Reads settings group 6c: 3 steps, from PD8ROUTE_REBUILD to PD6ROUTE_PIECES.
inline void RouterRun::readSettingsGroup6c() {
  step([&] { readRebuild(rebuild); });
  step([&] {
    {
      std::string err;
      if (!parseWlSettings(settings::get("PD7ROUTE_WL"), settings::get("PD7ROUTE_WL_PASSES"),
                           settings::get("PD7ROUTE_WL_BEND"), settings::get("PD7ROUTE_WL_MARGIN"), wl, err)) {
        fail(err);
      }
    }
  });
  step([&] {
    if (const char *pv = settings::get("PD6ROUTE_PIECES"); pv) {
      std::string v(pv);
      if (v != "0" && v != "1") {
        fail("PD6ROUTE_PIECES must be 0 or 1 (got '" + v + "')");
      }
      refine.pieces = region.pieces = v == "1";
    }
  });
}

// Reads settings group 7: 12 steps, from PD22ROUTE_VCAP to PD39ROUTE_REGION_LAGRANGE.
inline void RouterRun::readSettingsGroup7() {
  readSettingsGroup7a();
  readSettingsGroup7b();
  readSettingsGroup7c();
  readSettingsGroup7d();
  readSettingsGroup7e();
  readSettingsExpMult();
}

// Reads settings group 7a: 3 steps, from PD22ROUTE_VCAP to PD39ROUTE_REGION_WALL_H.
inline void RouterRun::readSettingsGroup7a() {
  // pd22route's own mechanisms: virtual capacity in the region stage, and
  // the fallback's paths on two threads.
  step([&] {
    {
      std::string err;
      if (!parseVirtualCap(settings::get("PD22ROUTE_VCAP"), settings::get("PD22ROUTE_VCAP_RADIUS"), region, err)) {
        fail(err);
      }
    }
  });
  step([&] {
    readRegionAbort(region);
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_WALL_H"); v) { // Part 150: B[,from]
      int B = -1, from = 0;
      char tail = 0;
      const int n = std::sscanf(v, "%d,%d%c", &B, &from, &tail);
      if (!(n == 1 || n == 2) || B < 0 || B > 100000 || from < 0) {
        fail(std::string("PD39ROUTE_REGION_WALL_H must be B[,from] (B 0-100000, from >= 0; got '") + v + "')");
      }
      region.wallB = B;
      region.wallFrom = from;
    }
  });
}

// Reads settings group 7b: 2 steps, from PD39ROUTE_REGION_DAMP to PD39ROUTE_REGION_COOLDOWN.
inline void RouterRun::readSettingsGroup7b() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_DAMP"); v) { // Part 144
      char *end = nullptr;
      const double x = std::strtod(v, &end);
      if (!*v || *end || !(x >= 0 && x <= 1)) {
        fail(std::string("PD39ROUTE_REGION_DAMP must be a number 0-1 (got '") + v + "')");
      }
      region.damp = x;
    }
  });
  step([&] { readWhole("PD39ROUTE_REGION_COOLDOWN", 0, 1000, "an integer 0-1000", region.cooldown); }); // Part 144
}

// PD39ROUTE_REGION_BATCH's children (_UNTIL, _MAX, _ROUNDS, _ADAPT, _FALLBACK); each acts only with the parent set.
inline void RouterRun::readRegionBatchChildren() {
  readWholeOrEmpty("PD39ROUTE_REGION_BATCH_UNTIL", 0, 1000000, "a round number 0-1000000", region.batchUntil); // Part 160
  readWholeOrEmpty("PD39ROUTE_REGION_BATCH_MAX", 0, LLONG_MAX, "a number of overflow units >= 0", region.batchMax); // Part 165
  readWholeOrEmpty("PD39ROUTE_REGION_BATCH_ROUNDS", 0, 100, "a round-budget factor 0-100", region.batchRounds); // Part 163
  readWholeOrEmpty("PD39ROUTE_REGION_BATCH_ADAPT", 0, 100, "a round-budget factor 0-100", region.batchAdapt); // Part 161
  readWholeOrEmpty("PD39ROUTE_REGION_BATCH_FALLBACK", 0, LLONG_MAX, "a number of overflow units >= 0", region.batchFallback); // Part 167
}

