// pd39_read_slow.h -- the readers of the 2D cost, the slow tier, the reclaim passes, the rebuild and the price seed (Part 299): each parses the settings
// it names and reports a bad value through fail(), which the calling step() records. Included once, by pd39_run.h, before RouterRun; not a
// standalone header.
#pragma once

/// Reads the slow tier's searches per batch, K[,below] (PD39ROUTE_SLOW_SEARCHES).
inline void readSlowSearches() {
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
}

/// Reads how the search box grows (NV11ROUTE_BOX_...).
inline void readBoxGrowth(BoxGrowth &box) {
  std::string err;
  if (!parseBoxGrowth(settings::get("NV11ROUTE_BOX_MODE"), settings::get("NV11ROUTE_BOX_INIT"),
                      settings::get("NV11ROUTE_BOX_GROW"), settings::get("NV11ROUTE_BOX_CAP"), box, err)) {
    fail(err);
  }
}

/// Reads the 2D cost model's settings (PD1ROUTE_COST, PD1ROUTE_WL_FLOOR).
inline void readCostSettings(CostSettings &cost) {
  std::string err;
  if (!parseCostSettings(settings::get("PD1ROUTE_COST"), settings::get("PD1ROUTE_WL_FLOOR"), cost, err)) {
    fail(err);
  }
}

/// Reads the layer assignment's mode (PD3ROUTE_LA).
inline void readLaMode(LaMode &laMode) {
  std::string err;
  if (!parseLaMode(settings::get("PD3ROUTE_LA"), laMode, err)) {
    fail(err);
  }
}

/// Reads the slow tier's capacity cut, tracks,radius,below,every,full (PD39ROUTE_SLOW_CUT).
inline void readSlowCut() {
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
}

/// Reads the slow tier's over-capacity cost, slack[,below] (PD39ROUTE_SLOW_OVER).
inline void readSlowOver() {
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
}

/// Whether a setting is given and is not `off`.
inline bool setOtherThan(const char *name, const char *off) {
  const char *v = settings::get(name);
  return v != nullptr && std::string(v) != off;
}

/// Reads the slow tier's probe (PD39ROUTE_SLOW_PROBE, Part 321) and refuses what it cannot act on.
inline void readSlowProbe() {
  const char *v = settings::get("PD39ROUTE_SLOW_PROBE");
  if (v == nullptr) {
    return;
  }
  SlowProbeSettings p;
  if (!parseSlowProbe(v, p)) {
    fail(std::string("PD39ROUTE_SLOW_PROBE must be words of count, stale, freeze, forget, mark, jump:X (0 < X <= 1e6), histin:FILE "
                     "and histout:FILE, separated by commas (got '") + v + "')");
  }
  if (setOtherThan("PD9ROUTE_SLOW_PIECES", "0")) {
    fail("PD39ROUTE_SLOW_PROBE needs PD9ROUTE_SLOW_PIECES=0 (it follows whole-net reroutes)");
  }
  if (setOtherThan("PD38ROUTE_SLOW_BATCH", "0") || setOtherThan("PD38ROUTE_SLOW_DAG", "0")) {
    fail("PD39ROUTE_SLOW_PROBE needs PD38ROUTE_SLOW_BATCH=0 and PD38ROUTE_SLOW_DAG=0 (it follows one net at a time)");
  }
  const bool rising = !setOtherThan("PD1ROUTE_COST", "lambda") && settings::get("PD1ROUTE_COST") != nullptr;
  if (rising ? p.stale || p.freeze || p.mark || p.jump > 0 || !p.histIn.empty() || !p.histOut.empty() : p.forget) {
    fail("PD39ROUTE_SLOW_PROBE: forget needs PD1ROUTE_COST=lambda; stale, freeze, mark, jump, histin and histout need pd");
  }
  gSlowProbe = p;
}

/// Reads the slow tier's reclaim settings (PD16ROUTE_RECLAIM_..., PD18ROUTE_RECLAIM_...).
inline void readSlowReclaim() {
  std::string err;
  ReclaimSettings rs;
  if (!parseReclaimSettings({nullptr, settings::get("PD16ROUTE_RECLAIM_RATIO"),
                            settings::get("PD16ROUTE_RECLAIM_MIN_EXCESS"), settings::get("PD16ROUTE_RECLAIM_MU"),
                            settings::get("PD16ROUTE_RECLAIM_MARGIN"), settings::get("PD16ROUTE_RECLAIM_PASSES")},
                            rs, err) ||
      !parseReclaimAvoid(settings::get("PD17ROUTE_RECLAIM_AVOID"), rs, err) ||
      !parseSlowReclaim(settings::get("PD18ROUTE_RECLAIM_AT_STOP"), settings::get("PD18ROUTE_RECLAIM_EVERY"),
                        gSlowReclaim, err)) {
    fail(err);
  }
  rs.enabled = true;
  gSlowReclaim.settings = rs;
}

/// Reads the price seed's path and scale, file[,scale] (PD39ROUTE_PRICE_SEED).
inline void readPriceSeed(bool g24Mode, std::string &priceSeedPath) {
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
}

/// Reads the pin reserve, alpha[,p0] (PD39ROUTE_PIN_RESERVE).
inline void readPinReserve() {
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
}

/// Reads the reclaim settings of the fallback's path B.
inline void readFallbackReclaim(ReclaimSettings &reclaimFb) {
  std::string err;
  if (!parseReclaimSettings({nullptr, settings::get("PD16ROUTE_RECLAIM_RATIO"),
                            settings::get("PD16ROUTE_RECLAIM_MIN_EXCESS"), settings::get("PD16ROUTE_RECLAIM_MU"),
                            settings::get("PD16ROUTE_RECLAIM_MARGIN"), settings::get("PD16ROUTE_RECLAIM_PASSES")},
                            reclaimFb, err) ||
      !parseReclaimAvoid(settings::get("PD17ROUTE_RECLAIM_AVOID"), reclaimFb, err)) {
    fail(err);
  }
}

/// Reads the stand-alone reclaim pass.
inline void readReclaim(ReclaimSettings &reclaim) {
  std::string err;
  if (!parseReclaimSettings({settings::get("PD16ROUTE_RECLAIM"), settings::get("PD16ROUTE_RECLAIM_RATIO"),
                            settings::get("PD16ROUTE_RECLAIM_MIN_EXCESS"), settings::get("PD16ROUTE_RECLAIM_MU"),
                            settings::get("PD16ROUTE_RECLAIM_MARGIN"), settings::get("PD16ROUTE_RECLAIM_PASSES")},
                            reclaim, err) ||
      !parseReclaimAvoid(settings::get("PD17ROUTE_RECLAIM_AVOID"), reclaim, err)) {
    fail(err);
  }
}

/// Reads the tree rebuild's settings (PD8ROUTE_REBUILD, _MARGIN, _MAX_PINS).
inline void readRebuild(RebuildSettings &rebuild) {
  const auto num = [](const char *name, long long lo, int &dst) {
    if (const char *v = settings::get(name); v) {
      dst = static_cast<int>(wholeNumber(name, v, lo, 1000000, "an integer >= " + std::to_string(lo)));
    }
  };
  readFlag("PD8ROUTE_REBUILD", rebuild.enabled);
  num("PD8ROUTE_REBUILD_MARGIN", 0, rebuild.margin);
  num("PD8ROUTE_REBUILD_MAX_PINS", 2, rebuild.maxPins);
}
