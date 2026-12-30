// Part 321: the slow tier's probe. Not a standalone header: pd39_selftest.h includes it.
#pragma once

/// The setting's text: known words are read, everything else is refused and changes nothing.
inline void testSlowProbeParse() {
  SlowProbeSettings p;
  check(parseSlowProbe("count", p) && p.on && !p.stale && !p.mark && p.jump == 0, "slow probe: count changes nothing");
  check(parseSlowProbe("stale,freeze,mark,forget,jump:2.5,histin:a,histout:b", p) && p.stale && p.freeze && p.mark && p.forget &&
            p.jump == 2.5 && p.histIn == "a" && p.histOut == "b", "slow probe: every word is read");
  for (const char *bad : {"", "x", "jump", "jump:", "jump:0", "jump:-1", "jump:inf", "jump:2x", "stale:1", "histin:", "count,,mark"}) {
    check(!parseSlowProbe(bad, p) && p.jump == 2.5, std::string("slow probe refuses '") + bad + "'");
  }
}

/// A row of 4 tiles, one track, with a net over all of it: what the probe does when that net's reroute is put back.
struct SlowProbeFixture {
  Design d = parse("slowprobe.gr", "grid 4 2 2\nvertical capacity 0 2\nhorizontal capacity 2 0\nminimum width 1 1\nminimum spacing 1 1\n"
                                   "via spacing 0 0\n0 0 10 10\nnum net 1\nnA 0 2 1\n5 5 1\n35 5 1\n0\n"); ///< d: the design
  Usage u{d.grid};        ///< u: the usage
  Prices prices{d.grid};  ///< the prices
  RoutedNet rn = {};      ///< rn: the routed net, on the row
  /// Lays the net on a row that another net already fills.
  explicit SlowProbeFixture(CostModel model) {
    CostSettings cs;
    cs.model = model;
    configureCostModel(prices, u, cs);
    prices.pdIter = 5;
    rn.net = &d.nets[0];
    rn.charges.push_back(ChargeRecord(true, 0, 0, 3, 0, 2));
    addCharge2D(d.grid, u, rn.charges[0]);
    addCharge2D(d.grid, u, rn.charges[0]);
  }
  /// Puts the net's reroute back through the probe, the old route being empty.
  void putBack(SlowProbe &probe) {
    probe.beforePutBack(u, rn);
    undoCharge(d.grid, u, rn.charges[0]);
    probe.afterPutBack(u);
    addCharge2D(d.grid, u, rn.charges[0]);
  }
};

/// The counts, and `mark`: history rises on the overfilled edges, up to the round count.
inline void testSlowProbeMark() {
  const SlowProbeSettings saved = gSlowProbe;
  SlowProbeFixture f(CostModel::kPresentDemand);
  SlowProbe probe{f.d.grid, f.prices};
  parseSlowProbe("mark", gSlowProbe);
  f.putBack(probe);
  const size_t e = f.d.grid.hIndex(0, 0, 0), other = f.d.grid.hIndex(0, 1, 0);
  check(f.prices.pdHistH[e] == 2 && f.prices.pdHistH[other] == 1, "slow probe mark: history on the overfilled edges only");
  check(probe.counts.fresh == 6 && probe.counts.deeper == 0, "slow probe: 3 full edges, 2 units each, counted as edges with room");
  for (int i = 0; i < 9; ++i) {
    f.putBack(probe);
  }
  check(f.prices.pdHistH[e] == 5, "slow probe mark: history never passes the round count");
  check(probe.counts.undone == 10 && probe.counts.repeated == 9, "slow probe: the same route again is counted");
  gSlowProbe = saved;
}

/// `forget` gives the rising price back exactly; `jump` acts only where the net would overfill.
inline void testSlowProbePrices() {
  const SlowProbeSettings saved = gSlowProbe;
  SlowProbeFixture f(CostModel::kLambda);
  SlowProbe probe{f.d.grid, f.prices};
  parseSlowProbe("forget", gSlowProbe);
  const std::vector<double> was = f.prices.h;
  probe.beforeSearch({});
  journalPrices(f.d.grid, f.prices, f.rn.charges[0]);
  negotiateWire(f.d.grid, f.prices, f.u, f.rn.charges[0], 0.02, 0.05);
  journalPrices(f.d.grid, f.prices, f.rn.charges[0]);
  negotiateWire(f.d.grid, f.prices, f.u, f.rn.charges[0], 0.02, 0.05);
  probe.afterSearch({});
  const bool rose = f.prices.h != was;
  f.putBack(probe);
  check(rose && f.prices.h == was && gPriceJournal == nullptr, "slow probe forget: a price raised twice comes back exactly");
  SlowProbeFixture p(CostModel::kPresentDemand);
  const size_t full = p.d.grid.hIndex(0, 0, 0), empty = p.d.grid.hIndex(0, 1, 0);
  const double a = wireCostH(p.prices, full, 2), b = wireCostH(p.prices, empty, 2);
  p.prices.capJump = 4;
  check(std::abs(wireCostH(p.prices, full, 2) - a - 4) < 1e-9 && wireCostH(p.prices, empty, 2) == b,
        "slow probe jump: only an edge the net would overfill is dearer");
  gSlowProbe = saved;
}

/// `stale`: the search reads the round's start without the net itself, and the live usage is read again after it.
inline void testSlowProbeStale() {
  const SlowProbeSettings saved = gSlowProbe;
  SlowProbeFixture f(CostModel::kPresentDemand);
  SlowProbe probe{f.d.grid, f.prices};
  parseSlowProbe("stale", gSlowProbe);
  probe.startRound(f.u);
  addCharge2D(f.d.grid, f.u, f.rn.charges[0]); // another net moves in after the round started
  const size_t e = f.d.grid.hIndex(0, 0, 0);
  probe.beforeSearch(f.rn.charges);
  const int during = liveOf(f.prices)->h[e];
  probe.afterSearch(f.rn.charges);
  check(during == 2 && liveOf(f.prices)->h[e] == 6 && probe.roundStart->h[e] == 4, "slow probe stale: prices read the round's start");
  gSlowProbe = saved;
}

/// Part 321's tests.
inline void testSlowProbe() {
  testSlowProbeParse();
  testSlowProbeMark();
  testSlowProbePrices();
  testSlowProbeStale();
}
