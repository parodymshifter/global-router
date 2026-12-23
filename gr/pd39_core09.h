// pd39_core09.h -- part 9 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 8333-9160 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// pd18route: PD18ROUTE_RECLAIM_AT_STOP (0/1) and PD18ROUTE_RECLAIM_EVERY
// (integer >= 0, 0 = off). Unset leaves a value as it is.
inline bool parseSlowReclaim(const char *atStop, const char *every, SlowReclaim &out, std::string &err) {
  if (atStop) {
    std::string v(atStop);
    if (v != "0" && v != "1") {
      err = "PD18ROUTE_RECLAIM_AT_STOP must be 0 or 1 (got '" + v + "')";
      return false;
    }
    out.atStop = v == "1";
  }
  if (every) {
    char *end = nullptr;
    long x = std::strtol(every, &end, 10);
    if (end == every || *end != '\0' || x < 0 || x > 1000000) {
      err = std::string("PD18ROUTE_RECLAIM_EVERY must be an integer >= 0 (got '") + every + "')";
      return false;
    }
    out.every = static_cast<int>(x);
  }
  return true;
}

// pd19route: the fallback prefers B (the reclaim path); it is kept only if it is no worse on
// overflow and, when tied, shorter.
inline bool fallbackPrefersB(long long overflowA, long long wireA, long long overflowB, long long wireB) {
  return overflowB < overflowA || (overflowB == overflowA && wireB < wireA);
}

inline long long totalWire2D(const std::vector<RoutedNet> &nets) {
  long long w = 0;
  for (const RoutedNet &rn : nets) {
    w += netWire(rn);
  }
  return w;
}

// pd39route (Part 135): the late-stage portfolio (PD39ROUTE_PORTFOLIO). A 2008 run keeps ~1-2 of 14
// cores busy in its region stage, so path A (region stage + refinement) runs as several variants at once,
// each on its own thread and its own copy of the routes, and the best is kept: least overflow, then least
// 2D wire, then the earliest listed (variant 0 is the run's own settings) -- deterministic whatever the
// threads' timing. A variant is a comma-separated list of key=value overrides of the region settings:
// vcap (tracks), vcapr (radius), boxinit, boxgrow, boxcap, rounds, expand, lagr (the Lagrangian step), over
// (Part 179: the over-capacity cost's slack); variants are separated by ';'.
inline bool applyRegionVariant(const std::string &spec, RegionSettings &rs, std::string &err) {
  std::stringstream ss(spec);
  std::string kv;
  while (std::getline(ss, kv, ',')) {
    if (kv.empty()) {
      continue;
    }
    const size_t eq = kv.find('=');
    if (eq == std::string::npos) {
      err = "portfolio variant '" + spec + "': expected key=value, got '" + kv + "'";
      return false;
    }
    const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
    char *end = nullptr;
    const double x = std::strtod(v.c_str(), &end);
    if (v.empty() || *end != '\0' || !std::isfinite(x) || x < 0) {
      err = "portfolio variant '" + spec + "': " + k + " needs a number >= 0 (got '" + v + "')";
      return false;
    }
    auto asInt = [&](int &dst, int lo, int hi) {
      if (x != std::floor(x) || x < lo || x > hi) {
        err = "portfolio variant '" + spec + "': " + k + " must be an integer " + std::to_string(lo) + "-" +
              std::to_string(hi);
        return false;
      }
      dst = static_cast<int>(x);
      return true;
    };
    bool ok = true;
    if (k == "vcap") {
      ok = asInt(rs.vcapTracks, 0, 1000);
    } else if (k == "vcapr") {
      ok = asInt(rs.vcapRadius, 0, 1000);
    } else if (k == "boxinit") {
      ok = asInt(rs.boxInit, 1, 100000);
    } else if (k == "boxgrow") {
      ok = asInt(rs.boxGrow, 0, 100000);
    } else if (k == "boxcap") {
      ok = asInt(rs.boxCap, 0, 100000);
    } else if (k == "rounds") {
      ok = asInt(rs.rounds, 1, 1000000);
    } else if (k == "evidence") { // Part 138
      ok = asInt(rs.evidenceStep, 0, 100000);
    } else if (k == "wlfloor") { // Part 138
      rs.wlFloor = x;
    } else if (k == "damp") { // Part 144
      if (x > 1) {
        err = "portfolio variant '" + spec + "': damp must be 0-1";
        return false;
      }
      rs.damp = x;
    } else if (k == "cool") { // Part 144
      ok = asInt(rs.cooldown, 0, 1000);
    } else if (k == "wall") { // Part 150
      ok = asInt(rs.wallB, 0, 100000);
    } else if (k == "expand") {
      ok = asInt(rs.expand, 0, 100000);
    } else if (k == "lagr") {
      rs.lagrange = x;
    } else if (k == "over") { // Part 179
      rs.overSlack = x;
    } else {
      err = "portfolio variant '" + spec + "': unknown key '" + k + "'";
      return false;
    }
    if (!ok) {
      return false;
    }
  }
  return true;
}

std::vector<std::string> gPortfolio; // PD39ROUTE_PORTFOLIO's variants (empty = off)
// PD39ROUTE_PORTFOLIO_WHEN: after (default) = the variants run only once path A ends above the fallback's
// threshold, from path A's saved start state; always = alongside path A from the start (Part 135's runs).
bool gPortfolioAfter = true;
// Part 168: PD39ROUTE_PORTFOLIO_WHEN=speculative -- the gated rule (variants count only if path A ends above the
// threshold), but the variants start beside path A from the same start state and are cancelled if it does not:
// the same results as after, without waiting for path A first.
bool gPortfolioSpec = false;
// Part 170 (PD39ROUTE_PORTFOLIO_DELAY, seconds; 0 = at once): the speculative variants' copies are made and the
// variants started only once path A has run this long without ending -- a design whose path A ends sooner never
// holds them. The variants start from the same saved state whenever they start, so only the memory and the time
// change, never a route.
double gPortfolioDelay = 0.0;

/// The result of one portfolio variant.
struct PortfolioResult {
  std::string spec; ///< the variant's settings, as written (spec)
  long long overflow = 0, wire = 0; ///< its overflow and wire
  RegionReport region; ///< its region stage's report
  RefineReport refine; ///< its refinement's report (refine)
};

// Picks from the portfolio: index of the best result: least overflow, then least wire, then the earliest.
inline size_t pickPortfolio(const std::vector<PortfolioResult> &res) {
  size_t best = 0;
  for (size_t i = 1; i < res.size(); ++i) {
    if (res[i].overflow < res[best].overflow ||
        (res[i].overflow == res[best].overflow && res[i].wire < res[best].wire)) {
      best = i;
    }
  }
  return best;
}

/// The reclaim fallback's report.
struct FallbackReport {
  long long overflowA = 0, wireA = 0, overflowB = 0, wireB = 0; ///< overflow and wire of path A and of path B
  bool tookB = false; ///< whether path B was taken (took B)
  bool ranA = true; ///< pd20route: whether A ran; false when B reached zero first and A was skipped
  bool ranB = true; ///< pd21route: whether B ran; false when A ended above the threshold and B was skipped
  bool parallel = false; ///< pd22route: in parallel: B ran on a second thread alongside A
  ReclaimReport reclaim; ///< path B's reclaim
  RegionReport regionA, regionB; ///< the region stage of path A and of path B
  RefineReport refineA, refineB; ///< the refinement (refine) of path A and of path B
  std::vector<PortfolioResult> portfolio; ///< Part 135: the portfolio, path A's variants (empty = off)
  size_t portfolioPick = 0; ///< the portfolio's pick
  bool portfolioSkipped = false; ///< gated portfolio: path A ended at or below the threshold, no variants run
  bool portfolioCancelled = false; ///< Part 168: speculative variants were running and were cancelled
  size_t portfolioRunning = 0;     ///< Part 168: speculative variants still running when path A ended
  bool portfolioNotStarted = false; ///< Part 170: path A ended within PD39ROUTE_PORTFOLIO_DELAY; no copies made
  double portfolioStartedAt = -1.0; ///< Part 170: seconds into path A when the variants started (-1: after it)
};

// Part 135: the portfolio's region settings (variant 0 = the run's own) and result slots.
inline std::vector<RegionSettings> portfolioSettings(const RegionSettings &region, std::vector<PortfolioResult> &res) {
  const size_t k = gPortfolio.size() + 1;
  res.assign(k, PortfolioResult());
  std::vector<RegionSettings> rs(k, region);
  res[0].spec = "(own settings)";
  for (size_t i = 0; i < k; ++i) {
    rs[i].dumpTag = "A" + std::to_string(i); // Part 140 (trace): one dump file per variant
  }
  for (size_t i = 1; i < k; ++i) {
    res[i].spec = gPortfolio[i - 1];
    std::string err;
    if (!applyRegionVariant(gPortfolio[i - 1], rs[i], err)) { // parsed in main already; defensive
      fail(err);
    }
  }
  return rs;
}

inline void runPortfolioVariant(const Design &d, std::vector<RoutedNet> &mine, const RegionSettings &rs,
                         const RefineSettings &refine, bool tr, PortfolioResult &r,
                         const std::atomic<bool> *cancel = nullptr) {
  if (rs.enabled) {
    r.region = regionNegotiate(d, mine, rs, tr, cancel);
  }
  if (cancel && cancel->load()) {
    return; // Part 168: cancelled; the result is discarded
  }
  if (refine.enabled) {
    r.refine = refine2D(d, mine, refine, tr, cancel);
  }
  r.overflow = totalOverflow(d.grid, usageFromCharges(d.grid, mine));
  r.wire = totalWire2D(mine);
}

// Variants 1.. on `copies` (one start state each), each on its own thread; the caller joins them. `share`
// counts every variant running (these, and ungated variant 0 on the calling thread, which the caller adds);
// each variant leaves it when it finishes (Part 165).
inline std::vector<std::thread> startPortfolioVariants(const Design &d, std::vector<std::vector<RoutedNet>> &copies,
                                                const std::vector<RegionSettings> &rs, const RefineSettings &refine,
                                                std::vector<PortfolioResult> &res, ThreadShare &share,
                                                const std::atomic<bool> *cancel = nullptr,
                                                std::atomic<int> *done = nullptr) {
  std::vector<std::thread> th;
  share.running.fetch_add(static_cast<int>(res.size()) - 1);
  for (size_t i = 1; i < res.size(); ++i) {
    th.emplace_back([&d, &copies, &rs, &refine, &res, &share, cancel, done, i]() {
      tShare = &share;
      runPortfolioVariant(d, copies[i - 1], rs[i], refine, false, res[i], cancel);
      if (done) {
        done->fetch_add(1);
      }
      share.running.fetch_sub(1);
    });
  }
  return th;
}

// Leaves the best of all the variants (variant 0's routes in `nets`, the others' in `copies`) in `nets`.
inline void keepBestVariant(std::vector<RoutedNet> &nets, std::vector<std::vector<RoutedNet>> &copies,
                     std::vector<PortfolioResult> &res, FallbackReport &fr) {
  const size_t pick = pickPortfolio(res);
  if (pick > 0) {
    nets = std::move(copies[pick - 1]);
  }
  fr.regionA = res[pick].region;
  fr.refineA = res[pick].refine;
  fr.portfolioPick = pick;
  fr.portfolio = std::move(res);
}

// Part 135: path A as a portfolio -- variant 0 (the run's own region settings) on `nets` in this thread,
// the rest on copies, each on its own thread; the best is left in `nets`. Without variants, path A as before.
inline void runPathA(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &region,
              const RefineSettings &refine, bool trace, FallbackReport &fr) {
  if (gPortfolio.empty()) {
    if (region.enabled) {
      fr.regionA = regionNegotiate(d, nets, region, trace);
    }
    if (refine.enabled) {
      fr.refineA = refine2D(d, nets, refine, trace);
    }
    return;
  }
  std::vector<PortfolioResult> res;
  const std::vector<RegionSettings> rs = portfolioSettings(region, res);
  std::vector<std::vector<RoutedNet>> copies(res.size() - 1, nets);
  ThreadShare share; // Part 165: variant 0 here and the rest on their threads
  share.running.store(1);
  std::vector<std::thread> th = startPortfolioVariants(d, copies, rs, refine, res, share);
  ThreadShare *const saved = tShare;
  tShare = &share;
  runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
  share.running.fetch_sub(1);
  tShare = saved;
  for (std::thread &t : th) {
    t.join();
  }
  keepBestVariant(nets, copies, res, fr);
}

/// Nets written out (spilled) to a temporary file to save memory.
struct NetSpill {
  FILE *f = nullptr; ///< the temporary file (f), or null
  /// An empty net spill.
  NetSpill() = default;
  NetSpill(const NetSpill &) = delete;
  NetSpill &operator=(const NetSpill &) = delete;
  /// Closes the net spill's file, which deletes it.
  ~NetSpill() {
    if (f) {
      std::fclose(f);
    }
  }
  /// Puts a vector (vec) in the file: its length, then its values.
  template <class T> void putVec(const std::vector<T> &v) {
    uint64_t n = v.size();
    std::fwrite(&n, sizeof n, 1, f);
    if (n) {
      std::fwrite(v.data(), sizeof(T), n, f);
    }
  }
  /// Gets a vector (vec) back from the file.
  template <class T> void getVec(std::vector<T> &v) {
    uint64_t n = 0;
    if (std::fread(&n, sizeof n, 1, f) != 1) {
      fail("net spill: short read");
    }
    v.resize(n);
    if (n && std::fread(v.data(), sizeof(T), n, f) != n) {
      fail("net spill: short read");
    }
  }
  /// Writes the nets to a new file.
  void write(const std::vector<RoutedNet> &nets, const Net *base) {
    if (f) {
      std::fclose(f);
    }
    f = std::tmpfile();
    if (!f) {
      fail("net spill: cannot create a temporary file");
    }
    uint64_t n = nets.size();
    std::fwrite(&n, sizeof n, 1, f);
    for (const RoutedNet &rn : nets) {
      int64_t idx = rn.net ? static_cast<int64_t>(rn.net - base) : -1;
      int8_t flags = static_cast<int8_t>((rn.giant ? 1 : 0) | (rn.escalated ? 2 : 0));
      int32_t margin = rn.boxMargin;
      std::fwrite(&idx, sizeof idx, 1, f);
      std::fwrite(&flags, sizeof flags, 1, f);
      std::fwrite(&margin, sizeof margin, 1, f);
      putVec(rn.pts);
      putVec(rn.mst);
      putVec(rn.segs);
      putVec(rn.charges);
    }
    if (std::fflush(f) != 0 || std::ferror(f)) {
      fail("net spill: write failed (disk full?)");
    }
  }
  /// Reads the nets back.
  void read(std::vector<RoutedNet> &nets, const Net *base) {
    if (std::fseek(f, 0, SEEK_SET) != 0) { // Part 215 (review F5): rewind cannot report a failure
      fail("net spill: seek failed");
    }
    uint64_t n = 0;
    if (std::fread(&n, sizeof n, 1, f) != 1) {
      fail("net spill: short read");
    }
    nets.assign(n, RoutedNet());
    for (RoutedNet &rn : nets) {
      int64_t idx = 0;
      int8_t flags = 0;
      int32_t margin = 0;
      if (std::fread(&idx, sizeof idx, 1, f) != 1 || std::fread(&flags, sizeof flags, 1, f) != 1 ||
          std::fread(&margin, sizeof margin, 1, f) != 1) {
        fail("net spill: short read");
      }
      rn.net = idx >= 0 ? base + idx : nullptr;
      rn.giant = flags & 1;
      rn.escalated = flags & 2;
      rn.boxMargin = margin;
      getVec(rn.pts);
      getVec(rn.mst);
      getVec(rn.segs);
      getVec(rn.charges);
    }
  }
};

// Part 135 (PD39ROUTE_PORTFOLIO_WHEN=after): path A with the run's own settings first; only if it ends above
// the fallback's threshold (where the reclaim path is skipped anyway) do the other variants run, from path
// A's start state saved in `start`, each on its own thread. The same variants from the same start as the
// always-on portfolio, so the same pick and routes; a design that ends at or below the threshold gets
// exactly the routes it gets without a portfolio, at no extra cost.
// runPathAGatedEarly, part 1: the next statements of the test
template <class T0> void runPathAGatedEarlyPart1(T0 &share) {
  share.running.store(1);
  share.primary.store(1);
}

// runPathAGatedEarly, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void runPathAGatedEarlyPart2(T0 &fr, T1 &t0, T2 &launch, T3 &mu, T4 &cv, T5 &aDone, T6 &launcher) {
  if (gPortfolioDelay > 0.0) {
    launcher = std::thread([&]() {
      std::unique_lock<std::mutex> lk(mu);
      if (cv.wait_for(lk, std::chrono::duration<double>(gPortfolioDelay), [&]() { return aDone; })) {
        return;
      }
      lk.unlock();
      fr.portfolioStartedAt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      launch();
    });
  } else {
    fr.portfolioStartedAt = 0.0;
    launch();
  }
}

// runPathAGatedEarly, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void runPathAGatedEarlyPart3(T0 &d, T1 &nets, T2 &refine, T3 &trace, T4 &res, T5 &rs, T6 &share, T7 &mu, T8 &cv, T9 &aDone, T10 &launcher, T11 &saved) {
  tShare = &share;
  tPrimary = true;
  runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
  tPrimary = false;
  tShare = saved;
  if (launcher.joinable()) {
    {
      std::lock_guard<std::mutex> lk(mu);
      aDone = true;
    }
    cv.notify_all();
    launcher.join();
  }
  share.primary.store(0);
  share.running.fetch_sub(1);
}

// runPathAGatedEarly, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runPathAGatedEarlyPart4(T0 &fr, T1 &onAbove, T2 &res, T3 &cancel, T4 &done, T5 &th, T6 &started, T7 &launch, T8 &above) {
  fr.portfolioRunning = started ? res.size() - 1 - static_cast<size_t>(done.load()) : res.size() - 1;
  if (!above) {
    cancel.store(true);
  } else if (onAbove) {
    onAbove();
  }
  if (!started) {
    launch(); // path A ended above the threshold before the delay: the gated portfolio from here
  }
  for (std::thread &t : th) {
    t.join();
  }
}

// runPathAGatedEarly, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void runPathAGatedEarlyPart5(T0 &nets, T1 &fr, T2 &res, T3 &copies) {
  keepBestVariant(nets, copies, res, fr);
}

// runPathAGatedEarly: the early branch of runPathAGated, which ends its run.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void runPathAGatedEarly(T0 &d, T1 &nets, T2 &refine, T3 &trace, T4 &fr, T5 &aMax, T6 &start, T7 &onAbove, T8 &res, T9 &rs) {
  std::vector<std::vector<RoutedNet>> copies(res.size() - 1);
  ThreadShare share;
  runPathAGatedEarlyPart1(share);
  std::atomic<bool> cancel{false};
  std::atomic<int> done{0};
  std::vector<std::thread> th;
  bool started = false;
  const auto t0 = std::chrono::steady_clock::now();
  auto launch = [&]() {
    start.read(copies[0], d.nets.data());
    for (size_t i = 1; i < copies.size(); ++i) {
      copies[i] = copies[0];
    }
    th = startPortfolioVariants(d, copies, rs, refine, res, share, &cancel, &done);
    started = true;
  };
  std::mutex mu;
  std::condition_variable cv;
  bool aDone = false;
  std::thread launcher;
  runPathAGatedEarlyPart2(fr, t0, launch, mu, cv, aDone, launcher);
  ThreadShare *const saved = tShare;
  runPathAGatedEarlyPart3(d, nets, refine, trace, res, rs, share, mu, cv, aDone, launcher, saved);
  const bool above = !(res[0].overflow <= aMax || res[0].region.aborted);
  if (!started && !above) {
    fr.regionA = res[0].region;
    fr.refineA = res[0].refine;
    fr.portfolioSkipped = true;
    fr.portfolioNotStarted = true;
    return;
  }
  runPathAGatedEarlyPart4(fr, onAbove, res, cancel, done, th, started, launch, above);
  if (!above) {
    fr.regionA = res[0].region;
    fr.refineA = res[0].refine;
    fr.portfolioSkipped = true;
    fr.portfolioCancelled = true;
    return;
  }
  runPathAGatedEarlyPart5(nets, fr, res, copies);
  return;
}

// runPathAGated, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void runPathAGatedPart1(T0 &d, T1 &nets, T2 &refine, T3 &trace, T4 &res, T5 &rs) {
  runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
}

// runPathAGated, part 2: the next statements of the test
template <class T0> void runPathAGatedPart2(T0 &onAbove) {
  if (onAbove) {
    onAbove(); // e.g. stop the reclaim path running alongside: its result will not be used
  }
}

// runPathAGated, part 3: the next statements of the test
template <class T0, class T1, class T2> void runPathAGatedPart3(T0 &d, T1 &start, T2 &copies) {
  start.read(copies[0], d.nets.data());
  for (size_t i = 1; i < copies.size(); ++i) {
    copies[i] = copies[0];
  }
}

// runPathAGated, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runPathAGatedPart4(T0 &nets, T1 &fr, T2 &res, T3 &copies, T4 &th) {
  for (std::thread &t : th) {
    t.join();
  }
  keepBestVariant(nets, copies, res, fr);
}

inline void runPathAGated(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &region,
                   const RefineSettings &refine, bool trace, FallbackReport &fr, long long aMax, NetSpill &start,
                   const std::function<void()> &onAbove = {}) {
  std::vector<PortfolioResult> res;
  const std::vector<RegionSettings> rs = portfolioSettings(region, res);
  if (gPortfolioSpec) {
    runPathAGatedEarly(d, nets, refine, trace, fr, aMax, start, onAbove, res, rs);
    return;
  }
  runPathAGatedPart1(d, nets, refine, trace, res, rs);
  if (res[0].overflow <= aMax || res[0].region.aborted) { // Part 146: an aborted stage gave its start back
    fr.regionA = res[0].region;
    fr.refineA = res[0].refine;
    fr.portfolioSkipped = true;
    return;
  }
  runPathAGatedPart2(onAbove);
  std::vector<std::vector<RoutedNet>> copies(res.size() - 1);
  runPathAGatedPart3(d, start, copies);
  ThreadShare share; // Part 165
  std::vector<std::thread> th = startPortfolioVariants(d, copies, rs, refine, res, share);
  runPathAGatedPart4(nets, fr, res, copies, th);
}

// pd35route (memory): low-memory mode (PD35ROUTE_LOWMEM = auto (default:
// on above kLowMemNets nets) | 0 | 1). The reclaim fallback then runs its
// paths in sequence (A, then B only at or below the threshold -- the same
// routes as the parallel order, Part 89) and keeps the states it is not
// working on in a temporary file instead of in memory.
constexpr size_t kLowMemNets = 2000000;
bool gLowMem = false;

// reclaimWithFallbackEarly: the early branch of reclaimWithFallback, which ends its run.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> FallbackReport reclaimWithFallbackEarly(T0 &d, T1 &nets, T2 &reclaim, T3 &region, T4 &refine, T5 &trace, T6 &aMax, T7 &vcapB, T8 &fr, T9 &g) {
  // pd35route (memory): A in place; B's start state and, while B runs,
  // A's result live in temporary files -- one state in memory at a time.
  const Net *base = d.nets.data();
  NetSpill start, aFinal;
  start.write(nets, base);
  if (!gPortfolio.empty() && gPortfolioAfter) { // Part 135: the portfolio's copies too, if set
    runPathAGated(d, nets, region, refine, trace, fr, aMax, start);
  } else {
    runPathA(d, nets, region, refine, trace, fr);
  }
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.wireA = totalWire2D(nets);
  if (fr.overflowA > aMax) {
    fr.ranB = false;
    fr.tookB = false;
    return fr;
  }
  aFinal.write(nets, base);
  std::vector<RoutedNet>().swap(nets);
  releaseFreedMemory();
  std::vector<RoutedNet> b;
  start.read(b, base);
  RegionSettings regionB = region;
  regionB.dumpTag = "B"; // Part 140 (trace)
  if (region.boxCapB >= 0) { // Part 141
    regionB.boxCap = region.boxCapB;
  }
  if (!vcapB) {
    regionB.vcapTracks = 0;
  }
  ReclaimSettings rs = reclaim;
  rs.enabled = true;
  fr.reclaim = reclaimDetours(d, b, rs);
  if (region.enabled) {
    fr.regionB = regionNegotiate(d, b, regionB, trace);
  }
  if (refine.enabled) {
    fr.refineB = refine2D(d, b, refine, trace);
  }
  fr.overflowB = totalOverflow(g, usageFromCharges(g, b));
  fr.wireB = totalWire2D(b);
  fr.tookB = fallbackPrefersB(fr.overflowA, fr.wireA, fr.overflowB, fr.wireB);
  if (fr.tookB) {
    nets = std::move(b);
  } else {
    std::vector<RoutedNet>().swap(b);
    releaseFreedMemory();
    aFinal.read(nets, base);
  }
  return fr;
}

// reclaimWithFallback, part 1: the next statements of the test
template <class T0, class T1, class T2> void reclaimWithFallbackPart1(T0 &region, T1 &vcapB, T2 &regionB) {
  regionB.dumpTag = "B"; // Part 140 (trace)
  if (region.boxCapB >= 0) { // Part 141
    regionB.boxCap = region.boxCapB;
  }
  if (!vcapB) {
    regionB.vcapTracks = 0;
  }
}

// reclaimWithFallback, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimWithFallbackPart2(T0 &d, T1 &nets, T2 &gateA, T3 &startA) {
  if (gateA) {
    startA.write(nets, d.nets.data());
  }
}

// reclaimWithFallbackStep: one statement of reclaimWithFallback that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> std::optional<FallbackReport> reclaimWithFallbackStep(T0 &d, T1 &nets, T2 &reclaim, T3 &region, T4 &refine, T5 &bFirst, T6 &aMax, T7 &parallel, T8 &fr, T9 &g, T10 &b, T11 &regionB, T12 &cancelB, T13 &runA, T14 &runB) {
if (aMax >= 0 && parallel) {
  // pd22route: B on a second thread from the start; cancelled (and
  // discarded) if A ends above the threshold. `nets` belongs to this
  // thread, `b` to B's; `d` is read-only; each writes its own fields of fr.
  std::thread tb([&]() {
    ReclaimSettings rs = reclaim;
    rs.enabled = true;
    fr.reclaim = reclaimDetours(d, b, rs);
    if (region.enabled) {
      fr.regionB = regionNegotiate(d, b, regionB, false, &cancelB);
    }
    if (refine.enabled && !cancelB.load()) {
      fr.refineB = refine2D(d, b, refine, false);
    }
  });
  runA();
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.wireA = totalWire2D(nets);
  if (fr.overflowA > aMax) {
    cancelB.store(true);
  }
  tb.join();
  fr.parallel = true;
  if (fr.overflowA > aMax) {
    fr.ranB = false;
    fr.tookB = false;
    fr.reclaim = ReclaimReport{};
    fr.regionB = RegionReport{};
    fr.refineB = RefineReport{};
    return std::optional<FallbackReport>(fr);
  }
} else if (aMax >= 0) {
  // pd21route: A first; B only when A is at or below the threshold.
  runA();
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.wireA = totalWire2D(nets);
  if (fr.overflowA > aMax) {
    fr.ranB = false;
    fr.tookB = false;
    return std::optional<FallbackReport>(fr);
  }
  runB();
} else if (bFirst) {
  // pd20route: B first; at zero overflow A cannot do better on overflow.
  runB();
  fr.overflowB = totalOverflow(g, usageFromCharges(g, b));
  fr.wireB = totalWire2D(b);
  if (fr.overflowB == 0) {
    fr.ranA = false;
    fr.tookB = true;
    nets = std::move(b);
    return std::optional<FallbackReport>(fr);
  }
  runA();
} else {
  runA();
  runB();
}
  return std::nullopt;
}

// reclaimWithFallback, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimWithFallbackPart3(T0 &nets, T1 &fr, T2 &g, T3 &b) {
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.overflowB = totalOverflow(g, usageFromCharges(g, b));
  fr.wireA = totalWire2D(nets);
  fr.wireB = totalWire2D(b);
  fr.tookB = fallbackPrefersB(fr.overflowA, fr.wireA, fr.overflowB, fr.wireB);
  if (fr.tookB) {
    nets = std::move(b);
  }
}

inline FallbackReport reclaimWithFallback(const Design &d, std::vector<RoutedNet> &nets, const ReclaimSettings &reclaim,
                                   const RegionSettings &region, const RefineSettings &refine, bool trace,
                                   bool bFirst = false, long long aMax = -1, bool parallel = false,
                                   bool vcapB = true) {
  FallbackReport fr;
  const RoutingGrid &g = d.grid;
  if (gLowMem && aMax >= 0) {
    return reclaimWithFallbackEarly(d, nets, reclaim, region, refine, trace, aMax, vcapB, fr, g);
  }
  std::vector<RoutedNet> b = nets;
  RegionSettings regionB = region;
  reclaimWithFallbackPart1(region, vcapB, regionB);
  const bool gateA = !gPortfolio.empty() && gPortfolioAfter && aMax >= 0;
  NetSpill startA;
  reclaimWithFallbackPart2(d, nets, gateA, startA);
  std::atomic<bool> cancelB{false};
  auto runA = [&]() {
    if (gateA) {
      runPathAGated(d, nets, region, refine, trace, fr, aMax, startA, [&]() { cancelB.store(true); });
    } else {
      runPathA(d, nets, region, refine, trace, fr);
    }
  };
  auto runB = [&]() {
    ReclaimSettings rs = reclaim;
    rs.enabled = true;
    fr.reclaim = reclaimDetours(d, b, rs);
    if (region.enabled) {
      fr.regionB = regionNegotiate(d, b, regionB, trace);
    }
    if (refine.enabled) {
      fr.refineB = refine2D(d, b, refine, trace);
    }
  };
  if (auto optPart = reclaimWithFallbackStep(d, nets, reclaim, region, refine, bFirst, aMax, parallel, fr, g, b, regionB, cancelB, runA, runB)) {
    return std::move(*optPart);
  }
  reclaimWithFallbackPart3(nets, fr, g, b);
  return fr;
}

/// The pattern stage's settings.
struct PatternStageSettings {
  bool enabled = true; ///< enabled by PD11ROUTE_PATTERN
  int rounds = 30;     ///< PD11ROUTE_PATTERN_ROUNDS
  int cell = 8;        ///< PD11ROUTE_PATTERN_CELL
};

/// What the pattern stage did (its report).
struct PatternStageReport {
  int rounds = 0; ///< rounds run
  long long overflow = 0; ///< 2D overflow at the end
  size_t pieces = 0; ///< two-pin pieces routed
  std::string backend; ///< the backend that ran them
};

// pd38route: PD38ROUTE_SLOW_DAG (see the file header).
bool gSlowDag = false;
int gSlowBatch = 0;              // PD38ROUTE_SLOW_BATCH
bool gSlowBatchCheck = false;    // self-test: replicas checked against the live state after every batch
long long gSlowBatchCarried = 0; // self-test: carried nets, run-wide
bool gSlowBatchLpt = true;       // PD38ROUTE_SLOW_LPT (1): biggest searches first within a batch
int gSlowSpread = 0;             // PD38ROUTE_SLOW_SPREAD: tile size for spreading batches (0 = net order)
bool gSlowConflict = true;       // PD38ROUTE_SLOW_CONFLICT (1): the "fresh" conflict rule; 0 commits every net as searched
// Part 193: PD39ROUTE_SLOW_SEARCHES=K -- a slow-tier batch also holds at least K nets that need a search (it closes when
// it has >= PD38ROUTE_SLOW_BATCH nets *and* >= K of them need one). Part 192b: late in a round most of a 256-net batch's
// nets are no longer overflowed and return at once, leaving 9-14 searches for 8 workers, so each batch waits on its
// last one. A net needs a search if the task's own early return would not fire -- judged against the live usage at
// batch formation, which every replica equals when the batch's searches start. 0 = off (batches as before).
int gSlowBatchSearches = 0;
// Part 195: PD39ROUTE_SLOW_SEARCHES=K,below -- the quota starts with the first slow round entered at <= `below` units of
// 2D overflow and stays on (as Part 186's over-capacity cost). Part 194: on newblue3 (slow tier never below ~42000) fuller
// batches collide 2-19x as often and the slow tier ran 23% longer; the designs that gained ran their late rounds at a
// few hundred to a few thousand units. Without `below`, on from round 0 (Part 193's setting, unchanged).
long long gSlowBatchSearchesBelow = std::numeric_limits<long long>::max();
long long gSlowBatchesRun = 0; // self-test: slow batches run, run-wide
// Part 192 (trace only): PD39ROUTE_SLOW_TASKS=file[,every] -- for every `every`-th slow round, one line per batch:
// "B round batch n searchWall" then each task in the order the workers took them, "dur_us:pops:outcome" (outcome c
// committed, u unchanged, x carried). Lets a simulator replay the batches under other scheduling rules. Routes
// unchanged.
FILE *gSlowTaskDump = nullptr;
int gSlowTaskEvery = 1;
int gSlowTaskRound = -1; // set by the slow tier around its runSlowBatched call; -1 elsewhere (region stage)


/// pd38route: PD38ROUTE_SLOW_BATCH -- pd27route's batched executor (carry +
/// "fresh" conflicts), adapted: replicas copy usage only (prices are shared
/// and read through gLiveOverride), the per-net task writes its own result
/// record, and `save(i)` runs on the main thread before net i changes (the
/// best-snapshot delta). `task(u, region, rn, out)` may change only `rn` and
/// `u` (by charging and undoing rn's routes).
struct SlowBatchReport {
  long long batches = 0, committed = 0, unchanged = 0, carried = 0; ///< batches; reroutes committed; unchanged; carried to a later batch
  double searchS = 0, commitS = 0, syncS = 0; ///< trace: search, commit and sync times in seconds
  double taskS = 0, longestS = 0, topS = 0;      ///< trace: all tasks, each batch's longest, the run's longest
  long long popsAll = 0;                         ///< trace: search pops of every task, carried ones included
  std::vector<size_t> carriedNets;               ///< video trace (gRecordCarried): nets carried, in commit order
};
bool gRecordCarried = false; // pd38route: record what is carried; set when PD38ROUTE_FRAMES is on

inline void addCharge2D(const RoutingGrid &g, Usage &u, const ChargeRecord &c) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      u.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      u.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
    }
  }
}

inline bool sameCharges2D(const std::vector<ChargeRecord> &a, const std::vector<ChargeRecord> &b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].horizontal != b[i].horizontal || a[i].cross != b[i].cross || a[i].a != b[i].a || a[i].b != b[i].b ||
        a[i].layer != b[i].layer || a[i].amount != b[i].amount) {
      return false;
    }
  }
  return true;
}

// Runs a batch on T threads. Within a batch, every net is searched against the same batch-start state
// and commits in net order, so the order workers take them in changes
// nothing; `weight[pos]` (the caller's work estimate) puts the biggest
// first, so a long search does not start last and hold the batch.
void runOnThreads(int T, const std::function<void(size_t)> &f); // pd39route (Part 127), defined below

/// Part 160: `readBox` (per position in `order`, optional): the box conflict rule -- a net is carried when an
/// earlier commit in its batch touched any tile of its box (tiles of the old and new routes of every changed net).
struct RunSlowBatchedDelta {
  std::vector<ChargeRecord> oldC, newC; ///< the net's old and new charges
};

// runSlowBatched, part 1: the next statements of the test
template <class Out, class Task, class Save, class T0, class T1> void runSlowBatchedPart1(T0 &order, T1 &outs) {
  outs.assign(order.size(), Out{});
}

// runSlowBatched, part 2: the next statements of the test
template <class T0> void runSlowBatchedPart2(T0 &B) {
  B = std::max<size_t>(1, B);
}

// runSlowBatched, part 3: the next statements of the test
template <class T0, class T1, class T2> void runSlowBatchedPart3(T0 &live, T1 &T, T2 &rep) {
  for (int t = 0; t < T; ++t) {
    rep.push_back(std::make_unique<Usage>(live));
  }
}

// runSlowBatchedPart4Case, part 1: the next statements of the test
template <class T0> void runSlowBatchedPart4CasePart1(T0 &carried) {
  carried.clear();
}
