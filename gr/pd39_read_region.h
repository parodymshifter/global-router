// pd39_read_region.h -- the readers of the region stage and its portfolio (Part 299): each parses the settings it names and
// reports a bad value through fail(), which the calling step() records. Included once, by pd39_run.h, before RouterRun; not a standalone header.
#pragma once

/// Reads the region box's cap in path B (PD39ROUTE_REGION_BOX_CAP_B).
inline void readRegionBoxCapB(RegionSettings &region) {
  if (const char *v = settings::get("PD39ROUTE_REGION_BOX_CAP_B"); v) { // Part 141
    char *end = nullptr;
    const long x = std::strtol(v, &end, 10);
    if (!*v || *end || x < 0 || x > 1000000) {
      fail(std::string("PD39ROUTE_REGION_BOX_CAP_B must be an integer >= 0 (got '") + v + "')");
    }
    region.boxCapB = static_cast<int>(x);
  }
}

/// Reads the reroutes of the region stage's cost gate (PD39ROUTE_REGION_COST_REROUTES).
inline void readRegionCostReroutes(RegionSettings &region) {
  if (const char *v = settings::get("PD39ROUTE_REGION_COST_REROUTES"); v) { // Part 199
    char *end = nullptr;
    const long long n = std::strtoll(v, &end, 10);
    if (!*v || *end || n < 0) {
      fail(std::string("PD39ROUTE_REGION_COST_REROUTES must be an integer >= 0 (got '") + v + "')");
    }
    region.costReroutes = n;
  }
}

/// Reads the plateau stops and box caps of the region stage and of the refinement.
inline void readPlateaus(RegionSettings &region, RefineSettings &refine) {
  std::string err;
  double gain = 0.01;
  long long minOverflow = 0;
  if (!parsePlateauSettings({settings::get("PD12ROUTE_REGION_PLATEAU"), settings::get("PD12ROUTE_REFINE_PLATEAU"),
                            settings::get("PD12ROUTE_PLATEAU_GAIN"), settings::get("PD12ROUTE_PLATEAU_MIN")},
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
  readRegionBoxCapB(region);
  // pd14route's own mechanism: the work-gated region plateau stop.
  if (!parseCostPlateau(settings::get("PD14ROUTE_REGION_COST_WINDOW"), settings::get("PD14ROUTE_REGION_COST_POPS"),
                        region.costWindow, region.costPops, err)) {
    fail(err);
  }
  readRegionCostReroutes(region);
}

/// Reads the region stage's early stop (abort), above,rounds (PD39ROUTE_REGION_ABORT).
inline void readRegionAbort(RegionSettings &region) {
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
}

/// Reads the rounds of the region stage's A1 replay, a trace (PD39ROUTE_REGION_A1).
inline void readRegionA1() {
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
}

/// Reads when the portfolio runs (PD39ROUTE_PORTFOLIO_WHEN).
inline void readPortfolioWhen() {
  if (const char *w = settings::get("PD39ROUTE_PORTFOLIO_WHEN"); w) {
    const std::string sw(w);
    if (sw != "after" && sw != "always" && sw != "speculative") {
      fail("PD39ROUTE_PORTFOLIO_WHEN must be after, always or speculative (got '" + sw + "')");
    }
    gPortfolioAfter = sw != "always";
    gPortfolioSpec = sw == "speculative";
  }
}

/// Reads the speculative portfolio's delay in seconds (PD39ROUTE_PORTFOLIO_DELAY).
inline void readPortfolioDelay() {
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

/// Reads the late-stage portfolio's variants (PD39ROUTE_PORTFOLIO).
inline void readPortfolio(const RegionSettings &region) {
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
    readPortfolioWhen();
    readPortfolioDelay();
  }
}

/// Stops a two-ended (bidir) search beside region settings or portfolio variants that rest on the one-ended search's heuristic.
inline void checkBidirVariants(const RegionSettings &region) {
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
}
