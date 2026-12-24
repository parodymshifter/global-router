// pd39_region_stage.h -- the region stage: rip-up rounds on the nets around the 2D overflow; split out of pd39_core07.h in Part 298
// (2026-12-23), where it became one structure instead of functions passing its variables along. Included once, by pd39_core07.h, at
// the place the code used to stand; not a standalone header.

#pragma once

/// Calls f(tile) for every tile of a route, tile by tile along each charge.
template <class F> void forRouteTiles(const RoutingGrid &g, const std::vector<ChargeRecord> &route, const F &f) {
  for (const ChargeRecord &ch : route) {
    for (int t = ch.a; t <= ch.b; ++t) {
      f((ch.horizontal ? ch.cross : t) * g.nx + (ch.horizontal ? t : ch.cross));
    }
  }
}

/// Part 236: counts one reroute of `p` expansions in a window size's tally; `read` is what it read, and a conflict is a tile of it
/// that an earlier reroute of the same window wrote.
inline void tallySpecReroute(SpecWindow &w, const std::vector<int> &read, double p) {
  if (w.inWin == w.B) { // the window closes: its parallel phase
    const double T = std::max(1, gThreads);
    w.units += std::max(w.winSum / T, w.winMax);
    ++w.win;
    w.inWin = 0;
    w.winSum = w.winMax = 0;
  }
  ++w.nets;
  ++w.inWin;
  w.pops += p;
  w.winSum += p; // every net is searched speculatively
  w.winMax = std::max(w.winMax, p);
  if (std::any_of(read.begin(), read.end(), [&](int t) { return w.stamp[static_cast<size_t>(t)] == w.win + 1; })) {
    ++w.conflicts; // and searched again, in order, at commit
    w.conflictPops += p;
    w.units += p;
  }
}

/// How many rounds the region stage may run, and how.
struct RegionPlan {
  bool pathA = false;      ///< whether this is the fallback's path A
  bool batchEntry = false; ///< Part 165: whether the entering overflow is low enough for batched rounds
  bool adaptive = false;   ///< Part 161: whether the batching is adaptive: batched rounds give way to sequential ones once they stall
  int budget = 0;          ///< the rounds' budget, in sequential rounds (Part 163)
  int roundCap = 0;        ///< the most (cap) rounds

  /// The plan for a stage entered with `before` units of overflow.
  RegionPlan(const RegionSettings &rs, long long before)
      : pathA(!rs.dumpTag.empty() && rs.dumpTag[0] == 'A'), batchEntry(rs.batchMax <= 0 || before <= rs.batchMax),
        adaptive(rs.batch > 0 && rs.batchAdapt > 0 && pathA && batchEntry), budget(rs.rounds) {
    const long long most = 1000000;
    if (rs.batch > 0 && pathA && batchEntry && rs.batchRounds > 0) {
      budget = static_cast<int>(std::min(most, 1LL * rs.rounds * rs.batchRounds));
    }
    roundCap = adaptive ? static_cast<int>(std::min(most, 1LL * budget * rs.batchAdapt)) : budget;
  }
};

/// How the rounds have gone so far.
struct RegionProgress {
  std::vector<long long> bestAfter;           ///< the best overflow after each round
  long long popsAtStart = gSearchPops;        ///< the thread's pops when the stage began
  std::vector<long long> popsAfter{gSearchPops}; ///< the pops after each round
  std::vector<long long> reroutesAfter{0};    ///< Part 199: cumulative reroutes, alongside popsAfter
  double spent = 0;                           ///< Part 161: the budget used (spent), in sequential rounds
  std::vector<long long> trajBest = {};       ///< Part 161: the best round total so far, per round: the stage's own trajectory
  bool switched = false;                      ///< Part 161: whether batched rounds gave way (switched) to sequential ones
};

/// The region stage's state, and what a round changes in it.
struct RegionStage {
  const RoutingGrid &g;                      ///< the grid
  std::vector<RoutedNet> &nets;              ///< all the nets
  const RegionSettings &rs;                  ///< the stage's settings (rs)
  const bool trace;                          ///< whether to write the trace
  Usage &usage;                              ///< the live usage
  RegionReport &rep;                         ///< the stage's report (rep)
  const RegionPlan plan{rs, rep.before};     ///< the plan of its rounds
  RegionProgress prog{{rep.after}};          ///< the rounds' progress (prog)
  std::vector<size_t> members = {};          ///< the members: the nets that touch the region's box
  Prices prices{g};                          ///< the edge prices
  std::vector<int> vredH = {}, vredV = {};   ///< the virtual capacity's reduction (vred) per edge
  std::vector<double> lagH = {}, lagV = {};  ///< the Lagrange multipliers (lag) per edge
  LayerPlan lp{g};                           ///< the 2D stage's layer plan (lp)
  SearchRegion region = {};                  ///< the searches' scratch region
  std::vector<std::pair<std::vector<ChargeRecord>, std::vector<Seg>>> best = {}; ///< each member's best route
  std::unique_ptr<std::ofstream> dump = nullptr; ///< Part 140 (trace): the dump file, or null
  std::vector<int> haloH = {}, haloV = {};   ///< the overflow's halo per edge, for the dump
  std::vector<uint32_t> incH = {}, incV = {}; ///< Part 144: the stamp (inc) of the net whose route holds the edge
  uint32_t incStamp = 0;                     ///< the current net's stamp
  std::vector<int> lastRerouted = {};        ///< per member: the round it was last rerouted in
  WallBound wall = {};                       ///< Part 150: the wall bound's tables
  WallBound *const savedWall = gWall;        ///< the wall bound in force before, put back at the end
  const int evCap = rs.boxCap > 0 ? rs.boxCap : std::numeric_limits<int>::max(); ///< the evidence margins' cap
  std::vector<int> evMargin = {};            ///< Part 138: per member, its margin grown on evidence
  std::vector<RoutedNet> entryRoutes = {};   ///< Part 167: the members' routes at entry, for a sequential rerun

  /// Prepares the stage: picks the members and sets the prices and the state up.
  void prepare() {
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!nets[i].giant && nets[i].pts.size() >= 2 && netTouchesBox(nets[i], rep.box)) {
        members.push_back(i);
      }
    }
    rep.regionNets = static_cast<int>(members.size());
    preparePrices();
    for (size_t i : members) {
      best.push_back({nets[i].charges, nets[i].segs});
    }
    gSearchTrace = SearchTraceStats{}; // Part 138 (trace): this stage's rounds only
    openDump();
    lastRerouted.assign(rs.cooldown > 0 ? members.size() : 0, -1000000);
    wall.B = rs.wallB;
    wall.amount = 1 + g.minSpacing[0];
    evMargin.assign(rs.evidenceStep > 0 ? members.size() : 0, std::min(rs.boxInit, evCap));
    prepareBatches();
  }

  /// Prepares the prices: the cost model, then what the settings add to it: virtual capacity, multipliers, the over-capacity cost and damping.
  void preparePrices() {
    CostSettings cs;
    cs.model = CostModel::kPresentDemand;
    cs.wlFloor = rs.wlFloor; // Part 138 (0 = NTHU's decay, as before)
    configureCostModel(prices, usage, cs);
    reserveCapacity();
    startMultipliers(rs.expMult, rs.lagrange, usage, prices, lagH, lagV);
    if (rs.expMult.rho > 0 && trace) {
      std::cerr << "region exponential multipliers: rate " << rs.expMult.rho << " start " << rs.expMult.start << "\n";
    }
    prices.overSlack = rs.overSlack; // Part 179
    if (rs.overSlack >= 0 && trace) {
      std::cerr << "region over-capacity cost: demand priced at most capacity + " << rs.overSlack << " x capacity\n";
    }
    if (rs.damp > 0) {
      incH.assign(usage.h.size(), 0);
      incV.assign(usage.v.size(), 0);
      prices.incH = &incH;
      prices.incV = &incV;
      prices.incBeta = rs.damp;
    }
  }

  /// Virtual capacity: prices the edges near the overflow as if they had less room.
  void reserveCapacity() {
    if (rs.vcapTracks <= 0) {
      return;
    }
    rep.vcapReduction = rs.vcapTracks * (1 + g.minSpacing[0]);
    rep.vcapEdges = virtualCapZone(g, usage, rep.vcapReduction, rs.vcapRadius, vredH, vredV);
    prices.vredH = &vredH;
    prices.vredV = &vredV;
    if (trace) {
      std::cerr << "region virtual capacity: " << rep.vcapEdges << " edges within " << rs.vcapRadius
                << " tiles of the overflow priced " << rep.vcapReduction << " capacity units lower (" << rs.vcapTracks
                << " tracks)\n";
    }
  }

  /// Part 140 (PD39ROUTE_REGION_DUMP): opens the dump file and writes its first line.
  void openDump() {
    if (gRegionDumpPrefix.empty()) {
      return;
    }
    const std::string path = gRegionDumpPrefix + "." + rs.dumpTag + ".txt";
    dump = std::make_unique<std::ofstream>(path);
    if (!*dump) {
      fail("PD39ROUTE_REGION_DUMP: cannot write " + path);
    }
    *dump << "G " << g.nx << " " << g.ny << " members " << members.size() << " start " << rep.before << " lagrange "
          << rs.lagrange << " vcap " << rs.vcapTracks << " over " << rs.overSlack << "\n";
  }

  /// Part 159: says whether path A's rounds run in batches, and keeps the entry routes when a rerun may need them.
  void prepareBatches() {
    if (rs.batch <= 0 || !plan.pathA) {
      return;
    }
    if (trace) {
      std::cerr << "region stage: " << rep.before << " units of 2D overflow entering; "
                << (plan.batchEntry
                        ? "batched rounds on " + std::to_string(batchThreads()) + " threads"
                        : "sequential rounds (above PD39ROUTE_REGION_BATCH_MAX " + std::to_string(rs.batchMax) + ")")
                << "\n";
    }
    if (rs.batchFallback > 0 && plan.batchEntry) {
      entryRoutes.reserve(members.size());
      for (size_t i : members) {
        entryRoutes.push_back(nets[i]);
      }
    }
  }

  /// Before a net's reroute: stamps its current route (damping) and lowers the wall bound along it.
  void beforeReroute(const RoutedNet &rn, bool wallOn) {
    if (rs.damp > 0) { // Part 144
      stampRoute(rn);
    }
    if (wallOn) { // Part 150: what the net's own rip-up will make cheaper
      wallLower(wall, g, prices, usage, rn.charges);
    }
  }

  /// Part 144: stamps the edges of the net's current route.
  void stampRoute(const RoutedNet &rn) {
    if (++incStamp == 0) { // wrapped: clear and restart
      std::fill(incH.begin(), incH.end(), 0);
      std::fill(incV.begin(), incV.end(), 0);
      incStamp = 1;
    }
    prices.incStamp = incStamp;
    for (const ChargeRecord &c : rn.charges) {
      for (int t = c.a; t < c.b; ++t) {
        if (c.horizontal) {
          incH[g.hIndex(t, c.cross, 0)] = incStamp;
        } else {
          incV[g.vIndex(c.cross, t, 0)] = incStamp;
        }
      }
    }
  }

  /// Grows member k's margin when its box limited it and it is still overflowed; returns whether it grew.
  bool growMargin(size_t k) {
    if (evMargin[k] >= evCap || !netOverflowed(g, usage, nets[members[k]])) {
      return false;
    }
    evMargin[k] = static_cast<int>(std::min<long long>(evCap, static_cast<long long>(evMargin[k]) + rs.evidenceStep));
    return true;
  }
};

#include "pd39_region_round.h"
#include "pd39_region_rounds.h"
