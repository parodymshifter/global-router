// pd39_selftest_lowmem.h -- the self-test of the low-memory fallback and its portfolio; split out of pd39_selftest10.h in Part 298
// (2026-12-23), where it became a structure. Included once, inside namespace selftest, by pd39_selftest10.h; not a standalone header.
#pragma once

/// One fallback run: its report and the routes it kept.
struct KeptRun {
  FallbackReport rep;                 ///< the report (rep)
  std::vector<std::vector<Seg>> segs; ///< per net: its segments (segs)
};

/// Whether two runs have the same variant results: three each, equal in overflow and wire.
inline bool sameVariants(const KeptRun &a, const KeptRun &b) {
  const auto &pa = a.rep.portfolio, &pb = b.rep.portfolio;
  bool same = pa.size() == 3 && pb.size() == 3;
  for (size_t i = 0; same && i < 3; ++i) {
    same = pa[i].overflow == pb[i].overflow && pa[i].wire == pb[i].wire;
  }
  return same;
}

/// Whether two runs have the same variant results, pick and routes.
inline bool samePick(const KeptRun &a, const KeptRun &b) {
  return sameVariants(a, b) && a.rep.portfolioPick == b.rep.portfolioPick && sameSegLists(a.segs, b.segs);
}

/// pd35route (memory): the low-memory fallback keeps exactly the routes the sequential fallback keeps: A at 0 <= threshold (B runs and
/// wins) and A above it (B never runs) -- and so do its portfolio's forms.
struct LowMemFallbackTest {
  RegionSettings region;   ///< the region stage's settings
  RefineSettings refine;   ///< the refinement's settings (refine)
  ReclaimSettings rs;      ///< the reclaim's settings (rs)
  KeptRun none, always;    ///< at the threshold without a portfolio (none); above it with the portfolio always on

  /// The settings of every run of the test.
  LowMemFallbackTest() {
    region.enabled = true;
    region.rounds = 20;
    region.expand = 0;
    refine.iters = 5;
    rs.ratio = 1.2;
    rs.minExcess = 2;
  }

  /// What the fallback keeps of `nets` of design d, with threshold aMax.
  KeptRun keep(Design &d, std::vector<RoutedNet> &nets, bool lowMem, long long aMax) const {
    const bool saved = gLowMem;
    gLowMem = lowMem;
    KeptRun out;
    out.rep = reclaimWithFallback(d, nets, rs, region, refine, false, {false, aMax});
    for (const RoutedNet &rn : nets) {
      out.segs.push_back(rn.segs);
    }
    gLowMem = saved;
    return out;
  }

  /// A run where path A ends at the threshold.
  KeptRun atThreshold(bool lowMem) const {
    Design d = parse("pd35route_selftest_lowmem.gr", kDetourGr);
    std::vector<RoutedNet> nets = detourNets(d);
    return keep(d, nets, lowMem, 0);
  }

  /// A run where path A ends above the threshold: three nets on a one-row, two-track grid.
  KeptRun above(bool lowMem) const {
    Design d = parse("pd35route_selftest_lowmem_row.gr",
                     "grid 8 1 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                     "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                     "num net 3\nnA 0 2 1\n5 5 1\n75 5 1\nnB 1 2 1\n5 5 1\n75 5 1\n"
                     "nC 2 2 1\n5 5 1\n75 5 1\n0\n");
    std::vector<RoutedNet> nets(3);
    for (int i = 0; i < 3; ++i) {
      nets[i].net = &d.nets[i];
      nets[i].segs = {{0, 0, 0, 7, 0, 0}};
    }
    prepareFor2DRefine(d, nets);
    return keep(d, nets, lowMem, 10);
  }

  /// The plain fallback, without a portfolio.
  void plain() const {
    const KeptRun f0 = atThreshold(false), f1 = atThreshold(true);
    check(f1.rep.ranB && f1.rep.tookB == f0.rep.tookB && f1.rep.overflowA == f0.rep.overflowA && f1.rep.wireB == f0.rep.wireB &&
              sameSegLists(f0.segs, f1.segs),
          "low-memory fallback, B runs: same choice and the same kept routes");
    const KeptRun g0 = above(false), g1 = above(true);
    check(!g1.rep.ranB && !g1.rep.tookB && g1.rep.overflowA == g0.rep.overflowA && g1.rep.overflowA > 10 &&
              sameSegLists(g0.segs, g1.segs),
          "low-memory fallback, A above the threshold: B never runs, the same A kept");
  }

  /// The portfolio always on, then gated: run only after path A, above the threshold.
  void gated() {
    gPortfolio = {"lagr=0.2", "rounds=3"};
    gPortfolioAfter = false;
    always = above(false);
    const KeptRun p1 = above(true);
    gPortfolioAfter = true;
    const KeptRun p2 = above(false), p3 = above(true);
    check(p1.rep.portfolio.size() == 3 && always.rep.portfolio.size() == 3 && p1.rep.portfolioPick == always.rep.portfolioPick &&
              p1.rep.overflowA == always.rep.overflowA && sameSegLists(always.segs, p1.segs),
          "low-memory fallback with a portfolio: every variant runs, the same pick and routes");
    check(samePick(p2, always) && samePick(p3, always) && !p2.rep.portfolioSkipped,
          "gated portfolio, A above the threshold: the same variant results, pick and routes as always-on");
  }

  /// Part 168: the speculative portfolio -- variants started beside path A -- gives the gated portfolio's results exactly: above the
  /// threshold the same variant results, pick and routes; at it, the variants are cancelled and the no-portfolio routes kept.
  void speculative() const {
    gPortfolioSpec = true;
    const KeptRun v0 = above(false), v1 = above(true), w1 = atThreshold(false), w2 = atThreshold(true);
    gPortfolioSpec = false;
    check(samePick(v0, always) && samePick(v1, always) && !v0.rep.portfolioSkipped && !v0.rep.portfolioCancelled,
          "speculative portfolio, A above the threshold: the same variant results, pick and routes as gated");
    check(w1.rep.portfolioSkipped && w1.rep.portfolioCancelled && w2.rep.portfolioCancelled && keptWithoutPortfolio(w1) &&
              sameSegLists(none.segs, w2.segs),
          "speculative portfolio, A at the threshold: the variants cancelled, B runs, the no-portfolio routes kept");
  }

  /// Whether run r, at the threshold, kept what the run without a portfolio did: no variant's result, B run, the same choice and routes.
  bool keptWithoutPortfolio(const KeptRun &r) const {
    return r.rep.portfolio.empty() && r.rep.ranB && r.rep.tookB == none.rep.tookB && sameSegLists(none.segs, r.segs);
  }

  /// Whether the speculative portfolio, its variants started `delay` seconds after path A, gives the same results.
  bool sameWithDelay(double delay) const {
    gPortfolioSpec = true;
    gPortfolioDelay = delay;
    const KeptRun x0 = above(false), x1 = above(true), y1 = atThreshold(false), y2 = atThreshold(true);
    gPortfolioSpec = false;
    gPortfolioDelay = 0.0;
    const bool late = delay > 1.0;
    const FallbackReport &r = y1.rep;
    const bool atThr = late ? r.portfolioNotStarted && y2.rep.portfolioNotStarted && !r.portfolioCancelled
                            : r.portfolioSkipped && (r.portfolioCancelled || r.portfolioNotStarted);
    return samePick(x0, always) && samePick(x1, always) && (!late || x0.rep.portfolioStartedAt < 0.0) && atThr &&
           keptWithoutPortfolio(y1) && sameSegLists(none.segs, y2.segs);
  }

  /// Runs the whole test.
  void run() {
    plain();
    const std::vector<std::string> savedPf = gPortfolio;
    const bool savedAfter = gPortfolioAfter;
    gated();
    gPortfolio = {};
    none = atThreshold(false);
    gPortfolio = {"lagr=0.2", "rounds=3"};
    const KeptRun q1 = atThreshold(false), q2 = atThreshold(true);
    speculative();
    const bool late = sameWithDelay(1e9), soon = sameWithDelay(1e-9);
    check(late && soon, "PD39ROUTE_PORTFOLIO_DELAY: variants started late or after path A give the same results, pick "
                        "and routes; at the threshold within the delay they never start");
    gPortfolio = savedPf;
    gPortfolioAfter = savedAfter;
    check(q1.rep.portfolioSkipped && q2.rep.portfolioSkipped && keptWithoutPortfolio(q1) && sameSegLists(none.segs, q2.segs),
          "gated portfolio, A at the threshold: no variants run, B runs, the no-portfolio routes kept");
  }
};

/// Part 168: while path A's own variant runs it keeps its full thread share; the variants beside it split the rest.
inline void testThreadShare() {
  ThreadShare share;
  share.running.store(4);
  share.primary.store(1);
  ThreadShare *const savedShare = tShare;
  tShare = &share;
  tPrimary = true;
  const int own = batchThreads();
  tPrimary = false;
  const int other = batchThreads();
  share.primary.store(0);
  share.running.store(3);
  const int after = batchThreads();
  tShare = savedShare;
  const int cores = shareCores();
  check(own == std::max(1, std::min(gThreads, cores)) && other == std::max(1, std::min(gThreads, (cores - own) / 3)) &&
            after == std::max(1, std::min(gThreads, cores / 3)),
        "thread share: path A's own variant keeps its share beside speculative variants, which split the rest");
}

/// The low-memory fallback's test, and the thread share's.
inline void testLowMemFallbackMatches() {
  LowMemFallbackTest().run();
  testThreadShare();
}
