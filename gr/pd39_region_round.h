// pd39_region_round.h -- one round of the region stage; split out of pd39_core07.h in Part 298 (2026-12-23), where it became one
// structure instead of functions passing its variables along. Included once, by pd39_region_stage.h; not a standalone header.

#pragma once

/// Part 157 (trace only): the exact dependency chains of a sequential round: each reroute reads its net's box plus the search margin
/// and writes the tiles of its old and new routes.
struct RegionChains {
  const RoutingGrid &g;            ///< the grid
  std::vector<int> chain = {};     ///< per tile: the longest chain of nets whose writes reach it, this round
  std::vector<double> weight = {}; ///< per tile: the same, weighted by each net's search work
  int maxChain = 0;                ///< the longest chain (max)
  double maxWeight = 0;            ///< the heaviest chain (max), in pops
  long long nNets = 0, pops = 0;   ///< the nets rerouted, and their pops
  int in = 0;                      ///< the chain into the net being rerouted (in)
  double weightIn = 0;             ///< the same, by weight
  std::vector<ChargeRecord> old = {}; ///< the net's old route
  std::chrono::steady_clock::time_point t0 = {}; ///< when the round's reroutes began (t0)

  /// Whether this round is measured (on).
  bool on() const { return !chain.empty(); }

  /// Starts measuring a round.
  void start() {
    chain.assign(static_cast<size_t>(g.nx) * g.ny, 0);
    weight.assign(chain.size(), 0.0);
  }

  /// Enters a net's reroute: finds the longest chain into what it can read.
  void enter(const RoutedNet &rn, int margin) {
    NetBox b = netBoxOf(g, rn);
    b.x0 = std::max(0, b.x0 - margin);
    b.y0 = std::max(0, b.y0 - margin);
    b.x1 = std::min(g.nx - 1, b.x1 + margin);
    b.y1 = std::min(g.ny - 1, b.y1 + margin);
    in = 0;
    weightIn = 0;
    for (int y = b.y0; y <= b.y1; ++y) {
      for (int x = b.x0; x <= b.x1; ++x) {
        const size_t t = static_cast<size_t>(y) * g.nx + x;
        in = std::max(in, chain[t]);
        weightIn = std::max(weightIn, weight[t]);
      }
    }
    old = rn.charges;
  }

  /// Leaves a net's reroute of p pops: every tile of its old and new routes carries its chain on.
  void leave(const RoutedNet &rn, long long p) {
    const int c = in + 1;
    const double w = weightIn + static_cast<double>(p);
    ++nNets;
    pops += p;
    maxChain = std::max(maxChain, c);
    maxWeight = std::max(maxWeight, w);
    auto mark = [&](int t) {
      const size_t i = static_cast<size_t>(t);
      chain[i] = std::max(chain[i], c);
      weight[i] = std::max(weight[i], w);
    };
    forRouteTiles(g, old, mark);
    forRouteTiles(g, rn.charges, mark);
  }

  /// Reports the round's chains.
  void report(int r) const {
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cerr << "region A1 round " << r << " sequential: " << nNets << " nets rerouted, " << seconds << " s, pops " << pops
              << "; exact dependency chain " << maxChain << " (ceiling " << (maxChain > 0 ? double(nNets) / maxChain : 0.0)
              << "x), work-weighted critical path " << maxWeight << " pops (ceiling "
              << (maxWeight > 0 ? double(pops) / maxWeight : 0.0) << "x)\n";
  }
};

/// Part 236 (PD39ROUTE_REGION_SPEC, trace only): how often a reroute would have read a tile that an earlier one of its window wrote.
struct RegionSpeculation {
  const RoutingGrid &g;                 ///< the grid
  bool on = false;                      ///< whether this round is measured (on)
  std::vector<SpecWindow> windows = {}; ///< one tally per window size
  std::vector<int> read = {};           ///< the tiles the reroute read
  std::vector<ChargeRecord> old = {};   ///< the net's old route

  /// Starts measuring a round: one empty tally per window size.
  void start() {
    on = true;
    for (int B : gRegionSpec) {
      SpecWindow w;
      w.B = B;
      w.stamp.assign(static_cast<size_t>(g.nx) * g.ny, 0);
      windows.push_back(std::move(w));
    }
  }

  /// Enters a net's reroute: its reads start with its own route (its overflow test reads it).
  void enter(const RoutedNet &rn) {
    read.clear();
    old = rn.charges;
    forRouteTiles(g, old, [&](int t) { read.push_back(t); });
    gReadNx = g.nx;
    gReadTiles = &read;
  }

  /// Leaves a net's reroute of p pops: did an earlier reroute of its window write a tile this one read?
  void leave(const RoutedNet &rn, double p) {
    gReadTiles = nullptr;
    for (SpecWindow &w : windows) {
      tallySpecReroute(w, read, p);
      auto stamp = [&](int t) { w.stamp[static_cast<size_t>(t)] = w.win + 1; };
      forRouteTiles(g, old, stamp);
      forRouteTiles(g, rn.charges, stamp);
    }
  }

  /// Reports the round's tallies and adds them to the run's.
  void report(int r) {
    if (windows.empty() || windows[0].nets == 0) {
      return;
    }
    std::cerr << "region spec round " << r << ": " << windows[0].nets << " reroutes, pops " << std::fixed << std::setprecision(0)
              << windows[0].pops << std::setprecision(1);
    for (SpecWindow &w : windows) {
      w.units += std::max(w.winSum / std::max(1, gThreads), w.winMax);
      std::cerr << "; B " << w.B << ": replayed " << w.conflicts << " (" << 100.0 * w.conflicts / w.nets << "% of reroutes, "
                << (w.pops > 0 ? 100.0 * w.conflictPops / w.pops : 0.0) << "% of pops), ceiling " << std::setprecision(2)
                << (w.units > 0 ? w.pops / w.units : 0.0) << "x on " << gThreads << " threads" << std::setprecision(1);
      std::lock_guard<std::mutex> lock(gRegionSpecMutex);
      gRegionSpecTotal[w.B].first += w.pops;
      gRegionSpecTotal[w.B].second += w.units;
    }
    std::cerr << std::defaultfloat << std::setprecision(6) << "\n";
  }
};

/// One round of the region stage: which nets it reroutes, how, and what it did.
struct RegionRound {
  RegionStage &s;                   ///< the stage
  const int r;                      ///< the round's number (r)
  const int margin;                 ///< the search margin of this round
  const bool wallOn;                ///< Part 150: whether the wall bound is on
  const bool batched;               ///< Part 159: whether the round runs in batches on several threads
  int rerouted = 0;                 ///< how many reroutes it made
  long long limited = 0, grew = 0;  ///< nets whose search box limited them, and boxes that grew
  RegionBatchStats bstats = {};     ///< the batches' statistics (stats)
  RegionChains chains{s.g};         ///< Part 157: the dependency chains
  RegionSpeculation spec{s.g};      ///< Part 236: the speculation measurement (spec)

  /// Whether every member is rerouted: round 0, unless PD39ROUTE_REGION_ROUND0 asks for the overflowed ones only.
  bool everyMember() const { return r == 0 && !gRegionRound0Over; }

  /// The box the round's reroutes are limited to, or null.
  const TileBox *box() const { return everyMember() ? &s.rep.box : nullptr; }

  /// Whether a setting is on that keeps per-net state (evidence boxes, cooldown, damping or the wall bound).
  bool keepsNetState() const { return s.rs.evidenceStep > 0 || s.rs.cooldown > 0 || s.rs.damp > 0 || wallOn; }

  /// The round's nets: overflowed at its start (every member in round 0).
  std::vector<size_t> listNets() const {
    std::vector<size_t> list;
    for (size_t i : s.members) {
      if (everyMember() || netOverflowed(s.g, s.usage, s.nets[i])) {
        list.push_back(i);
      }
    }
    return list;
  }

  /// Runs the round's reroutes, with the measurements asked for.
  void run() {
    if (s.rs.dumpTag == "A" && std::find(gRegionA1Rounds.begin(), gRegionA1Rounds.end(), r) != gRegionA1Rounds.end()) {
      replay();
    }
    chains.t0 = std::chrono::steady_clock::now();
    if (batched && keepsNetState()) {
      fail("PD39ROUTE_REGION_BATCH: a batched region stage cannot run with evidence boxes, cooldown, damping or the "
           "wall bound (a portfolio variant asked for one)");
    }
    if (!gRegionSpec.empty() && !batched && !chains.on()) {
      spec.start();
    }
    if (batched) {
      runBatched();
    } else {
      for (size_t k = 0; k < s.members.size(); ++k) {
        rerouteMember(k);
      }
    }
    if (chains.on()) {
      chains.report(r);
    }
    if (spec.on) {
      spec.report(r);
    }
  }

  /// Part 157: replays the round in batches on a copy, and starts measuring the sequential round's chains.
  void replay() {
    if (keepsNetState()) {
      std::cerr << "region A1 round " << r << ": skipped (evidence boxes, cooldown, damping or the wall bound "
                   "keep per-net state the replay does not copy)\n";
      return;
    }
    const std::vector<size_t> list = listNets();
    regionA1Replay({s.g, s.nets, list, s.usage, s.prices, s.lp, margin, box(), s.rs.pieces, r});
    chains.start();
  }

  /// Part 159: the round in batches.
  void runBatched() {
    const std::vector<size_t> list = listNets();
    bstats = regionBatchedRound({s.g, s.nets, list, s.usage, s.prices, s.lp, margin, box(), s.rs.pieces, r},
                                {s.rs.batch, s.rs.batchSpread, s.rs.batchBox});
    rerouted = static_cast<int>(bstats.rerouted);
    s.rep.threadsMin = s.rep.threadsMin > 0 ? std::min(s.rep.threadsMin, bstats.threads) : bstats.threads;
    s.rep.threadsMax = std::max(s.rep.threadsMax, bstats.threads);
  }

  /// Reroutes member k, if it is overflowed (or this round takes every member) and not sitting out.
  void rerouteMember(size_t k) {
    RoutedNet &rn = s.nets[s.members[k]];
    if (!everyMember() && !netOverflowed(s.g, s.usage, rn)) {
      return;
    }
    const int m = s.rs.evidenceStep > 0 ? s.evMargin[k] : margin;
    if (chains.on()) {
      chains.enter(rn, m);
    }
    if (s.rs.cooldown > 0) { // Part 144: sit out the rounds after a reroute
      if (r - s.lastRerouted[k] <= s.rs.cooldown) {
        return;
      }
      s.lastRerouted[k] = r;
    }
    s.beforeReroute(rn, wallOn);
    if (spec.on) {
      spec.enter(rn);
    }
    const int halo = s.dump ? netHalo(s.g, s.usage, rn, s.haloH, s.haloV) : 0;
    const long long popsBefore = gSearchPops;
    gSearchDumpHere = true; // Part 153 (trace only)
    gBoxLimited = false;
    rerouted += reroute(rn, m);
    gSearchDumpHere = false;
    afterReroute(k, m, halo, gSearchPops - popsBefore);
  }

  /// Reroutes one net. Round 0: every piece with wire in the box; later: overflowed ones; the whole net when no piece could be.
  /// Returns how many reroutes that was.
  int reroute(RoutedNet &rn, int m) {
    if (s.rs.pieces) {
      const PieceStats ps = rerouteNetPieces({s.g, s.usage, s.prices, s.lp, s.region}, rn, m, AcceptMode::kKeep, box());
      if (ps.ok) {
        return ps.pieces;
      }
    }
    rn.boxMargin = m;
    routeNetSlowMSMV(s.g, s.prices, s.usage, s.lp, s.region, 0.0, rn);
    return 1;
  }

  /// After member k's reroute of `pops` pops: the measurements, the dump's line, and the evidence for a wider box.
  void afterReroute(size_t k, int m, int halo, long long pops) {
    const RoutedNet &rn = s.nets[s.members[k]];
    if (spec.on) {
      spec.leave(rn, static_cast<double>(pops));
    }
    if (chains.on()) {
      chains.leave(rn, pops);
    }
    if (s.dump) { // Part 140: N round net margin limited pops halo
      *s.dump << "N " << r << " " << s.members[k] << " " << m << " " << (gBoxLimited ? 1 : 0) << " " << pops << " " << halo << "\n";
    }
    if (s.rs.evidenceStep <= 0) {
      return;
    }
    ++s.rep.evReroutes;
    if (gBoxLimited) {
      ++limited;
      grew += s.growMargin(k);
    }
  }
};
