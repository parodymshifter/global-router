// pd39_run_settings2.h -- the part of RouterRun::readSettings() that reads the settings of its topic groups, each in its own step()
// Part of pd39route.cpp (R3, Part 216; split again in Part 286): included once, by pd39_run.h, at the place its code used to stand;
// not a standalone header -- it uses the code above that point. The routes are unchanged.
#pragma once

// Group 4, part a of 5: 3 steps, from PD39ROUTE_TIMING_LAYERS to PD39ROUTE_TIMING_KMIN.
void RouterRun::readSettingsGroup4a() {
  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD39ROUTE_TIMING_LAYERS"); v) {
        if (!parseDoubleList(v, timingK) || timingK.size() != 3) {
          fail(std::string("PD39ROUTE_TIMING_LAYERS must be three numbers k1,k2,k3 (got '") + v + "')");
        }
        const char *r = settings::get("PD39ROUTE_LAYER_R");
        if (!r || !parseDoubleList(r, layerR) || layerR.empty()) {
          fail("PD39ROUTE_TIMING_LAYERS needs PD39ROUTE_LAYER_R=r1,...,rL (one resistance per layer)");
        }
        gTiming.on = true;
        if (const char *gv = settings::get("PD39ROUTE_TIMING_GATE"); gv) {
          if (std::strcmp(gv, "0") && std::strcmp(gv, "1")) {
            fail(std::string("PD39ROUTE_TIMING_GATE must be 0 or 1 (got '") + gv + "')");
          }
          gTiming.gate = gv[0] == '1';
        }
      }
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
      if (const char *km = settings::get("PD39ROUTE_TIMING_KMIN"); km) { // Part 133 calibration
        std::vector<double> v;
        if (!parseDoubleList(km, v) || v.size() != 1 || v[0] < 0) {
          fail(std::string("PD39ROUTE_TIMING_KMIN must be one number >= 0 (got '") + km + "')");
        }
        gTiming.kMin = v[0];
      }
  });
}

// Group 4, part b of 5: 4 steps, from PD39ROUTE_TIMING_SCALE to PD33ROUTE_LA_COST.
void RouterRun::readSettingsGroup4b() {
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
        std::vector<double> v;
        if (!parseDoubleList(bv, v) || v.empty() || v.size() > 4 || v[0] < 0 || v[0] > 4 ||
            (v.size() > 1 && !(v[1] >= 1 && v[1] <= 1e6)) || (v.size() > 2 && !(v[2] >= 0 && v[2] <= 1e6)) ||
            (v.size() > 3 && !(v[3] == -1 || (v[3] >= 0 && v[3] <= 1)))) {
          fail(std::string("PD39ROUTE_TIMING_BENEFIT must be g[,M[,P[,q]]] with g 0-4, M >= 1, P >= 0, q -1 or 0-1 "
                           "(got '") + bv + "')");
        }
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
      if (const char *v = settings::get("PD33ROUTE_LA_COST"); v) {
        std::string sv(v);
        if (sv != "nthu" && sv != "score") {
          fail("PD33ROUTE_LA_COST must be nthu or score (got '" + sv + "')");
        }
        if (sv == "score" && !gViaDemand.on) {
          fail("PD33ROUTE_LA_COST=score needs PD33ROUTE_VIA_DEMAND=1 (the score counts via demand)");
        }
        gScore.on = sv == "score";
      }
    }
  });
}

// Group 4, part c of 5: 4 steps, from PD34ROUTE_2D_COST to PD33ROUTE_VIA_DEMAND.
void RouterRun::readSettingsGroup4c() {
  step([&] {
    if (g24Mode) {
      if (const char *v = settings::get("PD34ROUTE_2D_COST"); v) {
        std::string sv(v);
        if (sv != "pd" && sv != "score") {
          fail("PD34ROUTE_2D_COST must be pd or score (got '" + sv + "')");
        }
        gScore2D.on = sv == "score";
      }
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
        char *end = nullptr;
        long k = std::strtol(v, &end, 10);
        if (!*v || *end || k < 0 || k > 100) {
          fail(std::string("PD35ROUTE_PATTERN3D must be a pass count 0..100 (got '") + v + "')");
        }
        if (k > 0 && !gScore.on) {
          fail("PD35ROUTE_PATTERN3D needs PD33ROUTE_LA_COST=score (it prices with the score)");
        }
        gPattern3D.passes = static_cast<int>(k);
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

// Group 4, part d of 5: 4 steps, from PD33ROUTE_LA_COST to PD35ROUTE_PATTERN3D.
void RouterRun::readSettingsGroup4d() {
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
        char *end = nullptr;
        long k = std::strtol(v, &end, 10);
        if (!*v || *end || k < 0 || k > 100) {
          fail(std::string("PD35ROUTE_PATTERN3D must be a pass count 0..100 (got '") + v + "')");
        }
        gPattern3D.passes = static_cast<int>(k);
        gPattern3D.mode2008 = k > 0;
        if (k > 0) {
          std::cerr << "3D pattern reroute passes (ISPD 2008 cost): " << k << "\n";
        }
      }
    }
  });
}

// Group 4, part e of 5: 1 steps, from PD39ROUTE_SKIP_GIANT to PD39ROUTE_SKIP_GIANT.
void RouterRun::readSettingsGroup4e() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SKIP_GIANT"); v) { // Part 212
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD39ROUTE_SKIP_GIANT must be 0 or 1 (got '" + sv + "')");
      }
      skipGiant = sv == "1";
    }
  });
}

// Group 5 of 9: 13 steps, from PD11ROUTE_PATTERN to PD9ROUTE_STOP_AT.
void RouterRun::readSettingsGroup5() {
  readSettingsGroup5a();
  readSettingsGroup5b();
  readSettingsGroup5c();
  readSettingsGroup5d();
  readSettingsGroup5e();
}

// Group 5, part a of 5: 3 steps, from PD11ROUTE_PATTERN to PD10ROUTE_PATTERN_FIRST.
void RouterRun::readSettingsGroup5a() {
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
  step([&] {
    if (const char *v = settings::get("PD10ROUTE_PATTERN_FIRST"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD10ROUTE_PATTERN_FIRST must be 0 or 1 (got '" + sv + "')");
      }
      patternFirst = sv == "1";
    }
  });
}

// Group 5, part b of 5: 3 steps, from PD39ROUTE_REGION_SPEC to PD9ROUTE_SLOW_PIECES.
void RouterRun::readSettingsGroup5b() {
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
  step([&] {
    if (const char *v = settings::get("PD9ROUTE_SLOW_PIECES"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD9ROUTE_SLOW_PIECES must be 0 or 1 (got '" + sv + "')");
      }
      slowPieces = sv == "1";
    }
  });
}

// Group 5, part c of 5: 2 steps, from PD39ROUTE_SEARCH_DUMP to PD39ROUTE_P3D_DUMP.
void RouterRun::readSettingsGroup5c() {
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
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_P3D_DUMP"); v && *v) { // Part 264 (trace only): prefix,every
      const std::string sv(v);
      const size_t c = sv.rfind(',');
      if (c == std::string::npos || c == 0) {
        fail("PD39ROUTE_P3D_DUMP must be prefix,every (got '" + sv + "')");
      }
      gP3dDump.prefix = sv.substr(0, c);
      outputOk(gP3dDump.prefix + ".0.bin", "PD39ROUTE_P3D_DUMP");
      gP3dDump.every = settings::longValue("PD39ROUTE_P3D_DUMP (every)", sv.substr(c + 1).c_str());
      if (gP3dDump.every <= 0) {
        fail("PD39ROUTE_P3D_DUMP: every must be >= 1 (got '" + sv + "')");
      }
    }
  });
}

// Group 5, part d of 5: 2 steps, from PD39ROUTE_LA_DUMP to PD39ROUTE_SLOW_PLATEAU.
void RouterRun::readSettingsGroup5d() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_LA_DUMP"); v && *v) { // Part 263 (trace only): prefix,every
      const std::string sv(v);
      const size_t c = sv.rfind(',');
      if (c == std::string::npos || c == 0) {
        fail("PD39ROUTE_LA_DUMP must be prefix,every (got '" + sv + "')");
      }
      gLaDump.prefix = sv.substr(0, c);
      outputOk(gLaDump.prefix + ".0.bin", "PD39ROUTE_LA_DUMP");
      gLaDump.every = settings::longValue("PD39ROUTE_LA_DUMP (every)", sv.substr(c + 1).c_str());
      if (gLaDump.every <= 0) {
        fail("PD39ROUTE_LA_DUMP: every must be >= 1 (got '" + sv + "')");
      }
    }
  });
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

// Group 5, part e of 5: 3 steps, from PD39ROUTE_SLOW_CUT to PD9ROUTE_STOP_AT.
void RouterRun::readSettingsGroup5e() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SLOW_CUT"); v) { // Part 173: tracks,radius,below,every,full
      SlowCutSettings c;
      int full = -1;
      char tail = 0;
      if (std::sscanf(v, "%d,%d,%lld,%d,%d%c", &c.tracks, &c.radius, &c.below, &c.every, &full, &tail) != 5 ||
          c.tracks < 0 || c.tracks > 1000 || c.radius < 0 || c.radius > 1000 || c.below < 0 || c.every < 0 ||
          (full != 0 && full != 1)) {
        fail(std::string("PD39ROUTE_SLOW_CUT must be tracks,radius,below,every,full (tracks and radius 0-1000, below "
                         "and every >= 0, full 0 or 1; got '") +
             v + "')");
      }
      c.full = full == 1;
      gSlowCut = c;
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_SLOW_OVER"); v) { // Part 186: slack[,below]
      SlowOverSettings o;
      long long below = -1;
      char tail = 0;
      const int n = std::sscanf(v, "%lf,%lld%c", &o.slack, &below, &tail);
      if (!((n == 1 && std::strchr(v, ',') == nullptr) || n == 2) || !(o.slack >= 0 && o.slack <= 1000) ||
          (n == 2 && below < 0)) {
        fail(std::string("PD39ROUTE_SLOW_OVER must be slack[,below] (slack 0-1000, below >= 0; got '") + v + "')");
      }
      if (n == 2) {
        o.below = below;
      }
      gSlowOver = o;
      std::cerr << "slow tier over-capacity cost set: slack " << o.slack << ", from the first slow round at or below "
                << (n == 2 ? std::to_string(below) : std::string("any")) << " units of 2D overflow\n";
    }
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

// Group 6 of 9: 10 steps, from PD16ROUTE_RECLAIM_RATIO to PD6ROUTE_PIECES.
void RouterRun::readSettingsGroup6() {
  readSettingsGroup6a();
  readSettingsGroup6b();
  readSettingsGroup6c();
}

// Group 6, part a of 3: 4 steps, from PD16ROUTE_RECLAIM_RATIO to PD39ROUTE_SKIP_GIANT.
void RouterRun::readSettingsGroup6a() {
  // pd18route's own mechanism: the slow tier's reclaim settings.
  step([&] {
    {
      std::string err;
      ReclaimSettings rs;
      if (!parseReclaimSettings(nullptr, settings::get("PD16ROUTE_RECLAIM_RATIO"),
                                settings::get("PD16ROUTE_RECLAIM_MIN_EXCESS"), settings::get("PD16ROUTE_RECLAIM_MU"),
                                settings::get("PD16ROUTE_RECLAIM_MARGIN"), settings::get("PD16ROUTE_RECLAIM_PASSES"),
                                rs, err) ||
          !parseReclaimAvoid(settings::get("PD17ROUTE_RECLAIM_AVOID"), rs, err) ||
          !parseSlowReclaim(settings::get("PD18ROUTE_RECLAIM_AT_STOP"), settings::get("PD18ROUTE_RECLAIM_EVERY"),
                            gSlowReclaim, err)) {
        fail(err);
      }
      rs.enabled = true;
      gSlowReclaim.settings = rs;
    }
  });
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

// Group 6, part b of 3: 3 steps, from PD39ROUTE_PRICE_SEED to PD7ROUTE_LA_PINS.
void RouterRun::readSettingsGroup6b() {
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_PRICE_SEED"); v && *v) { // Part 210: file[,scale]
      std::string sv(v), path = sv;
      const size_t comma = sv.rfind(',');
      if (comma != std::string::npos) {
        path = sv.substr(0, comma);
        char *end = nullptr;
        const std::string sc = sv.substr(comma + 1);
        gSeedScale = std::strtod(sc.c_str(), &end);
        if (sc.empty() || *end || !std::isfinite(gSeedScale) || gSeedScale < 0 || gSeedScale > 1e6) {
          fail("PD39ROUTE_PRICE_SEED must be <file>[,scale] with scale in [0, 1e6] (got '" + sv + "')");
        }
      }
      if (g24Mode) {
        fail("PD39ROUTE_PRICE_SEED is for ISPD 2008 designs (the present-demand cost); not for the 2024 / 2025 flows");
      }
      priceSeedPath = path; // read with the design
    }
  });
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_PIN_RESERVE"); v && *v) { // Part 266: alpha[,p0]
      const std::string sv(v);
      const size_t comma = sv.find(',');
      const std::string a = sv.substr(0, comma), b = comma == std::string::npos ? "0" : sv.substr(comma + 1);
      char *e1 = nullptr, *e2 = nullptr;
      const double alpha = std::strtod(a.c_str(), &e1), p0 = std::strtod(b.c_str(), &e2);
      if (a.empty() || b.empty() || *e1 || *e2 || !std::isfinite(alpha) || !std::isfinite(p0) || alpha < 0 ||
          alpha > 100 || p0 < 0 || p0 > 1e6) {
        fail("PD39ROUTE_PIN_RESERVE must be <alpha>[,p0] with alpha (tracks per pin) in [0, 100] and p0 in [0, 1e6] "
             "(got '" + sv + "')");
      }
      gPinResAlpha = alpha;
      gPinResP0 = p0;
    }
  });
  step([&] {
    if (const char *v = settings::get("PD7ROUTE_LA_PINS"); v) {
      std::string sv(v);
      if (sv != "0" && sv != "1") {
        fail("PD7ROUTE_LA_PINS must be 0 or 1 (got '" + sv + "')");
      }
      laPins = sv == "1";
    }
  });
}

// Group 6, part c of 3: 3 steps, from PD8ROUTE_REBUILD to PD6ROUTE_PIECES.
void RouterRun::readSettingsGroup6c() {
  step([&] {
    {
      auto flag = [&](const char *name, bool &dst) {
        if (const char *v = settings::get(name); v) {
          std::string sv(v);
          if (sv != "0" && sv != "1") {
            fail(std::string(name) + " must be 0 or 1 (got '" + sv + "')");
          }
          dst = sv == "1";
        }
      };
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
      flag("PD8ROUTE_REBUILD", rebuild.enabled);
      num("PD8ROUTE_REBUILD_MARGIN", 0, rebuild.margin);
      num("PD8ROUTE_REBUILD_MAX_PINS", 2, rebuild.maxPins);
    }
  });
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

// Group 7 of 9: 12 steps, from PD22ROUTE_VCAP to PD39ROUTE_REGION_LAGRANGE.
void RouterRun::readSettingsGroup7() {
  readSettingsGroup7a();
  readSettingsGroup7b();
  readSettingsGroup7c();
  readSettingsGroup7d();
  readSettingsGroup7e();
  readSettingsExpMult();
}

// Group 7, part a of 5: 3 steps, from PD22ROUTE_VCAP to PD39ROUTE_REGION_WALL_H.
void RouterRun::readSettingsGroup7a() {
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
    if (const char *v = settings::get("PD39ROUTE_REGION_ABORT"); v) { // Part 146: above,rounds
      long long above = -1;
      int rounds = -1;
      char tail = 0;
      if (std::sscanf(v, "%lld,%d%c", &above, &rounds, &tail) != 2 || above < 0 || rounds < 1) {
        fail(std::string("PD39ROUTE_REGION_ABORT must be above,rounds (above >= 0, rounds >= 1; got '") + v + "')");
      }
      region.abortAbove = above;
      region.abortRounds = rounds;
      if (above > 0) {
        std::cerr << "region abort: above " << above << " units of entering overflow, no gain by round " << rounds
                  << " -> stop\n";
      }
    }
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

// Group 7, part b of 5: 2 steps, from PD39ROUTE_REGION_DAMP to PD39ROUTE_REGION_COOLDOWN.
void RouterRun::readSettingsGroup7b() {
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
  step([&] {
    if (const char *v = settings::get("PD39ROUTE_REGION_COOLDOWN"); v) { // Part 144
      char *end = nullptr;
      const long x = std::strtol(v, &end, 10);
      if (!*v || *end || x < 0 || x > 1000) {
        fail(std::string("PD39ROUTE_REGION_COOLDOWN must be an integer 0-1000 (got '") + v + "')");
      }
      region.cooldown = static_cast<int>(x);
    }
  });
}

// PD39ROUTE_REGION_BATCH's children (_UNTIL, _MAX, _ROUNDS, _ADAPT, _FALLBACK); each acts only with the parent set.
void RouterRun::readRegionBatchChildren() {
  if (const char *u = settings::get("PD39ROUTE_REGION_BATCH_UNTIL"); u && *u) { // Part 160
    char *end = nullptr;
    const long k = std::strtol(u, &end, 10);
    if (*end || k < 0 || k > 1000000) {
      fail(std::string("PD39ROUTE_REGION_BATCH_UNTIL must be a round number 0-1000000 (got '") + u + "')");
    }
    region.batchUntil = static_cast<int>(k);
  }
  if (const char *a = settings::get("PD39ROUTE_REGION_BATCH_MAX"); a && *a) { // Part 165
    char *end = nullptr;
    const long long m = std::strtoll(a, &end, 10);
    if (*end || m < 0) {
      fail(std::string("PD39ROUTE_REGION_BATCH_MAX must be a number of overflow units >= 0 (got '") + a + "')");
    }
    region.batchMax = m;
  }
  if (const char *a = settings::get("PD39ROUTE_REGION_BATCH_ROUNDS"); a && *a) { // Part 163
    char *end = nullptr;
    const long f = std::strtol(a, &end, 10);
    if (*end || f < 0 || f > 100) {
      fail(std::string("PD39ROUTE_REGION_BATCH_ROUNDS must be a round-budget factor 0-100 (got '") + a + "')");
    }
    region.batchRounds = static_cast<int>(f);
  }
  if (const char *a = settings::get("PD39ROUTE_REGION_BATCH_ADAPT"); a && *a) { // Part 161
    char *end = nullptr;
    const long f = std::strtol(a, &end, 10);
    if (*end || f < 0 || f > 100) {
      fail(std::string("PD39ROUTE_REGION_BATCH_ADAPT must be a round-budget factor 0-100 (got '") + a + "')");
    }
    region.batchAdapt = static_cast<int>(f);
  }
  if (const char *a = settings::get("PD39ROUTE_REGION_BATCH_FALLBACK"); a && *a) { // Part 167
    char *end = nullptr;
    const long long gmin = std::strtoll(a, &end, 10);
    if (*end || gmin < 0) {
      fail(std::string("PD39ROUTE_REGION_BATCH_FALLBACK must be a number of overflow units >= 0 (got '") + a +
           "')");
    }
    region.batchFallback = gmin;
  }
}

