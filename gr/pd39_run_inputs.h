// pd39_run_inputs.h -- RouterRun::readInputs(): the design, the design-size checks and the files settings name
// Part of pd39route.cpp (R3, Part 216; split again in Part 286): included once, by pd39_run.h, at the place its code used to stand;
// not a standalone header -- it uses the code above that point. The routes are unchanged.
#pragma once

#include "pd39_run_timing_inputs.h"
#include "pd39_run_score_model.h"

// The ISPD 2024 / 2025 cost models that the settings switch on, reported as they are built.
inline void RouterRun::setUpG24Costs() {
  gViaDemand.dir.assign(g24In.res.nLayers, -1);
  for (int z = 1; z < g24In.res.nLayers; ++z) {
    gViaDemand.dir[z] = g24In.res.layers[z].dir;
  }
  std::cerr << "ISPD 2024 via demand in layer assignment: " << (gViaDemand.on ? "on" : "off") << "\n";
  if (gScore.on) {
    buildG24ScoreModel();
  }
  std::cerr << "ISPD 2024 layer assignment cost: " << (gScore.on ? "score" : "nthu") << "\n";
  if (settings::get("PD39ROUTE_LA_SOFT")) {
    std::cerr << "ISPD 2024 layer assignment soft prices, in vias: " << 2 * gLaPrices.overflow << " per track over capacity, "
              << gLaPrices.fill << " per GCell times its fill\n";
  }
  if (gScore2D.on) {
    buildScore2D(g24In.res, d.grid);
  }
  std::cerr << "ISPD 2024 3D pattern reroute passes: " << gPattern3D.passes << "\n";
  std::cerr << "ISPD 2024 2D cost: " << (gScore2D.on ? "score" : "pd")
            << (gScore2D.on && !gScore2D.hist ? " (no history)" : "") << "\n";
}

// The ISPD 2024 / 2025 design, streamed, with the layer-assignment and score models built from it; false if it could not be read.
inline bool RouterRun::readG24Input(bool settingsOk) {
  bool read = false;
  step([&] {
    readG24Streaming(inCap, inNet, align, g24In, d);
    read = true;
  });
  if (!read) {
    return false;
  }
  g24Input = &g24In;
  if (settingsOk) {
    step([&] {
      if (gTiming.on) {
        readTimingFiles();
      }
    });
  } else {
    timingFilesSkipped = gTiming.on;
  }
  setUpG24Costs();
  // pd35route (memory): the per-GCell capacity table has been copied
  // into the Design, the score model and the 2D score model; nothing
  // reads it after setup (the solution writer needs only the layer count).
  std::vector<double>().swap(g24In.res.cap);
  std::cerr << "ISPD 2024 input: " << g24In.res.xSize << " x " << g24In.res.ySize << " x " << g24In.res.nLayers
            << ", " << g24In.nNets << " nets\n";
  memTrace("input and Design");
  gStages.mark("read input", nullptr, -1, std::numeric_limits<double>::quiet_NaN(),
               std::to_string(d.nets.size()) + " nets");
  return true;
}

// The ISPD 2008 design, with the exempt giant nets dropped (Part 212); false if it could not be read.
inline bool RouterRun::readGrInput() {
  bool read = false;
  step([&] {
    d = readGr(inGr);
    read = true;
  });
  if (!read) {
    return false;
  }
  if (skipGiant) { // Part 212
      size_t k = dropGiantNets(d, gSkippedIds);
      std::cerr << "skip giant nets: " << k << " nets with more than " << kGiantNetPins
                << " pins left unrouted (the contest exempts them; PD39ROUTE_SKIP_GIANT)\n";
  }
  gStages.mark("read input", nullptr, -1, std::numeric_limits<double>::quiet_NaN(),
               std::to_string(d.nets.size()) + " nets");
  return true;
}

/// Reads the price seed's file (PD39ROUTE_PRICE_SEED) into the seed prices and reports them.
inline void loadSeedPrices(const std::string &path, const RoutingGrid &g) {
  std::string err;
  size_t listed = 0;
  if (!loadPriceSeed(path, g, gSeedH, gSeedV, listed, err)) {
    fail("PD39ROUTE_PRICE_SEED: " + err);
  }
  double mx = 0;
  size_t pos = 0;
  for (const std::vector<float> *seed : {&gSeedH, &gSeedV}) {
    for (float x : *seed) {
      mx = std::max(mx, static_cast<double>(x));
      pos += x > 0;
    }
  }
  std::cerr << "price seed: " << listed << " edges listed in " << path << ", " << pos << " priced (max " << mx
            << "), scale " << gSeedScale << "\n";
}

/// Prints which variants of path A the portfolio runs, and when.
inline void printPortfolioNotice() {
  std::cerr << "late-stage portfolio: path A runs as " << gPortfolio.size() + 1
            << " variants on their own threads (variant 0 = the run's own settings)"
            << (gPortfolioSpec ? ", the others started beside it and kept only if path A ends above the "
                                 "fallback threshold (cancelled otherwise)" +
                                 (gPortfolioDelay > 0.0
                                      ? ", once path A has run " +
                                            std::to_string(static_cast<long long>(gPortfolioDelay + 0.5)) +
                                            " s (PD39ROUTE_PORTFOLIO_DELAY)"
                                      : std::string())
                : gPortfolioAfter ? ", the others only if path A ends above the fallback threshold"
                                  : ", all from the start")
            << (gLowMem ? "; low-memory mode keeps a copy per variant while they run" : "") << "\n";
}

// The checks on the design and the inputs that need it: the price seed, the pin reserve, the 2D routes and the portfolio notice.
inline void RouterRun::readExtraInputs() {
  gLowMem = lowMem == "1" || (lowMem == "auto" && d.nets.size() > kLowMemNets);
  if (gLowMem) {
    std::cerr << "low-memory mode: on (" << d.nets.size() << " nets)\n";
  }
  if (!priceSeedPath.empty()) {
    step([&] { loadSeedPrices(priceSeedPath, d.grid); });
  }
  if (gPinResAlpha > 0) {
    step([&] { // Part 266: after the exempt nets are dropped, so their pins do not count
      int maxRed = 0;
      const size_t edges = buildPinReserve(d.grid, d.nets, gPinResAlpha, gPinResP0, gPinResH, gPinResV, maxRed);
      std::cerr << "pin reserve: " << edges << " 2D edges priced lower, up to " << maxRed
                << " capacity units (alpha " << gPinResAlpha << " tracks per pin above " << gPinResP0 << ")\n";
    });
  }
  if (laFrom) {
    step([&] {
      rep.nets = readRouteAs2D(d, laFrom);
      prepareFor2DRefine(d, rep.nets);
    });
  }
  if (!gPortfolio.empty()) {
    printPortfolioNotice();
  }
}

inline void RouterRun::readInputs() {
  gStages.begin(g24Mode ? "score (router's own)" : "real overflow"); // pd36route
  t0 = std::chrono::steady_clock::now();
  const bool settingsOk = problems.empty(); // the set-up below reads settings only when they are all valid
  if (!(g24Mode ? readG24Input(settingsOk) : readGrInput())) {
    return;
  }
  step([&] { checkSegRange(d); }); // pd35route: 16-bit route records
  step([&] { checkLayerCount(d.grid); }); // Part 264: 64-bit covered-layer masks
  if (!twoDOnly) {
    step([&] { checkIndexWidth(d.grid); }); // 32-bit indices (was checked before layer assignment)
  }
  readExtraInputs();
}
