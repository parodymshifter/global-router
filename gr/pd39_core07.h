// pd39_core07.h -- part 7 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 6721-7498 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// regionNegotiateOnce, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void regionNegotiateOncePart4(T0 &rs, T1 &trace, T2 &g, T3 &rep, T4 &usage, T5 &prices, T6 &vredH, T7 &vredV) {
  if (rs.vcapTracks > 0) {
    rep.vcapReduction = rs.vcapTracks * (1 + g.minSpacing[0]);
    rep.vcapEdges = virtualCapZone(g, usage, rep.vcapReduction, rs.vcapRadius, vredH, vredV);
    prices.vredH = &vredH;
    prices.vredV = &vredV;
    if (trace) {
      std::cerr << "region virtual capacity: " << rep.vcapEdges << " edges within " << rs.vcapRadius
                << " tiles of the overflow priced " << rep.vcapReduction << " capacity units lower ("
                << rs.vcapTracks << " tracks)\n";
    }
  }
}

// regionNegotiateOnce, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void regionNegotiateOncePart5(T0 &rs, T1 &trace, T2 &usage, T3 &prices, T4 &lagH, T5 &lagV) {
  startMultipliers(rs.expMult, rs.lagrange, usage, prices, lagH, lagV);
  if (rs.expMult.rho > 0 && trace) {
    std::cerr << "region exponential multipliers: rate " << rs.expMult.rho << " start " << rs.expMult.start << "\n";
  }
  prices.overSlack = rs.overSlack; // Part 179
  if (rs.overSlack >= 0 && trace) {
    std::cerr << "region over-capacity cost: demand priced at most capacity + " << rs.overSlack << " x capacity\n";
  }
}

// regionNegotiateOnce, part 6: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart6(T0 &nets, T1 &members, T2 &best) {
  for (size_t i : members) {
    best.push_back({nets[i].charges, nets[i].segs});
  }
  gSearchTrace = SearchTraceStats{}; // Part 138 (trace): this stage's rounds only
}

// regionNegotiateOnce, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart7(T0 &rs, T1 &g, T2 &rep, T3 &members, T4 &dump) {
  if (!gRegionDumpPrefix.empty()) {
    dump = std::make_unique<std::ofstream>(gRegionDumpPrefix + "." + rs.dumpTag + ".txt");
    if (!*dump) {
      fail("PD39ROUTE_REGION_DUMP: cannot write " + gRegionDumpPrefix + "." + rs.dumpTag + ".txt");
    }
    *dump << "G " << g.nx << " " << g.ny << " members " << members.size() << " start " << rep.before
          << " lagrange " << rs.lagrange << " vcap " << rs.vcapTracks << " over " << rs.overSlack << "\n";
  }
}

// regionNegotiateOnce, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart8(T0 &rs, T1 &usage, T2 &prices, T3 &incH, T4 &incV) {
  if (rs.damp > 0) {
    incH.assign(usage.h.size(), 0);
    incV.assign(usage.v.size(), 0);
    prices.incH = &incH;
    prices.incV = &incV;
    prices.incBeta = rs.damp;
  }
}

// regionNegotiateOnce, part 9: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart9(T0 &rs, T1 &g, T2 &wall) {
  wall.B = rs.wallB;
  wall.amount = 1 + g.minSpacing[0];
}

// regionNegotiateOnce, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart10(T0 &rs, T1 &trace, T2 &rep, T3 &pathA, T4 &batchEntry) {
  if (rs.batch > 0 && pathA && trace) {
    std::cerr << "region stage: " << rep.before << " units of 2D overflow entering; "
              << (batchEntry ? "batched rounds on " + std::to_string(batchThreads()) + " threads"
                             : "sequential rounds (above PD39ROUTE_REGION_BATCH_MAX " + std::to_string(rs.batchMax) + ")")
              << "\n";
  }
}

// regionNegotiateOnce, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void regionNegotiateOncePart11(T0 &nets, T1 &rs, T2 &members, T3 &pathA, T4 &batchEntry, T5 &entryRoutes) {
  if (rs.batchFallback > 0 && rs.batch > 0 && pathA && batchEntry) {
    entryRoutes.reserve(members.size());
    for (size_t i : members) {
      entryRoutes.push_back(nets[i]);
    }
  }
}

// regionNegotiateOncePart12Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void regionNegotiateOncePart12CasePart1(T0 &rs, T1 &g, T2 &rep, T3 &usage, T4 &dump, T5 &haloH, T6 &haloV, T7 &haloUnit, T8 &r) {
  rep.lastMargin = stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap);
  if (dump) {
    edgeHalo(g, usage, haloUnit, haloH, haloV); // Part 140: at the round's start
  }
}

// regionNegotiateOncePart12Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void regionNegotiateOncePart12CasePart2(T0 &g, T1 &prices, T2 &wall, T3 &wallOn) {
  if (wallOn) {
    wallBuild(wall, g, prices);
  }
  gWall = wallOn ? &wall : nullptr;
}

// regionNegotiateOncePart12Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void regionNegotiateOncePart12CasePart3(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T7 &lp, T8 &r, T9 &wallOn, T10 &a1, T11 &a1Chain, T12 &a1Weight) {
  if (a1) {
    if (rs.evidenceStep > 0 || rs.cooldown > 0 || rs.damp > 0 || wallOn) {
      std::cerr << "region A1 round " << r << ": skipped (evidence boxes, cooldown, damping or the wall bound "
                   "keep per-net state the replay does not copy)\n";
    } else {
      std::vector<size_t> list;
      for (size_t k = 0; k < members.size(); ++k) {
        if ((r == 0 && !gRegionRound0Over) || netOverflowed(g, usage, nets[members[k]])) {
          list.push_back(members[k]);
        }
      }
      regionA1Replay(g, nets, list, usage, prices, lp, stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap),
                     (r == 0 && !gRegionRound0Over) ? &rep.box : nullptr, rs.pieces, r);
      a1Chain.assign(static_cast<size_t>(g.nx) * g.ny, 0);
      a1Weight.assign(a1Chain.size(), 0.0);
    }
  }
}

// regionNegotiateOncePart12Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart12CasePart4(T0 &rs, T1 &wallOn, T2 &batched) {
  if (batched && (rs.evidenceStep > 0 || rs.cooldown > 0 || rs.damp > 0 || wallOn)) {
    fail("PD39ROUTE_REGION_BATCH: a batched region stage cannot run with evidence boxes, cooldown, damping or the "
         "wall bound (a portfolio variant asked for one)");
  }
}

// regionNegotiateOncePart12Case, part 5: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart12CasePart5(T0 &g, T1 &spec, T2 &specW) {
  if (spec) {
    for (int B : gRegionSpec) {
      SpecWindow w;
      w.B = B;
      w.stamp.assign(static_cast<size_t>(g.nx) * g.ny, 0);
      specW.push_back(std::move(w));
    }
  }
}

// regionNegotiateOncePart12CasePart6Case: the body of a branch of regionNegotiateOncePart12CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void regionNegotiateOncePart12CasePart6Case(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T7 &lp, T8 &r, T9 &rerouted, T10 &bstats) {
  std::vector<size_t> list; // the round's nets: overflowed at its start (every member in round 0)
  for (size_t k = 0; k < members.size(); ++k) {
    if ((r == 0 && !gRegionRound0Over) || netOverflowed(g, usage, nets[members[k]])) {
      list.push_back(members[k]);
    }
  }
  bstats = regionBatchedRound(g, nets, list, usage, prices, lp, stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap),
                              (r == 0 && !gRegionRound0Over) ? &rep.box : nullptr, rs.pieces, r, rs.batch, rs.batchSpread, rs.batchBox);
  rerouted = static_cast<int>(bstats.rerouted);
  rep.threadsMin = rep.threadsMin > 0 ? std::min(rep.threadsMin, bstats.threads) : bstats.threads;
  rep.threadsMax = std::max(rep.threadsMax, bstats.threads);
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void regionNegotiateOncePart12CasePart6Case2Part1CasePart1(T0 &g, T1 &a1Chain, T2 &a1Weight, T3 &a1Seq, T4 &rn, T5 &margin, T6 &a1Box, T7 &a1In, T8 &a1WIn, T9 &a1Old) {
  if (a1Seq) {
    a1Box = netBoxOf(g, rn);
    a1Box.x0 = std::max(0, a1Box.x0 - margin);
    a1Box.y0 = std::max(0, a1Box.y0 - margin);
    a1Box.x1 = std::min(g.nx - 1, a1Box.x1 + margin);
    a1Box.y1 = std::min(g.ny - 1, a1Box.y1 + margin);
    for (int y = a1Box.y0; y <= a1Box.y1; ++y) {
      for (int x = a1Box.x0; x <= a1Box.x1; ++x) {
        const size_t t = static_cast<size_t>(y) * g.nx + x;
        a1In = std::max(a1In, a1Chain[t]);
        a1WIn = std::max(a1WIn, a1Weight[t]);
      }
    }
    a1Old = rn.charges;
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void regionNegotiateOncePart12CasePart6Case2Part1CasePart2(T0 &rs, T1 &g, T2 &usage, T3 &prices, T4 &incH, T5 &incV, T6 &incStamp, T7 &wall, T8 &wallOn, T9 &rn) {
  if (rs.damp > 0) {       // Part 144: stamp the net's current route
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
  if (wallOn) { // Part 150: what the net's own rip-up will make cheaper
    wallLower(wall, g, prices, usage, rn.charges);
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void regionNegotiateOncePart12CasePart6Case2Part1CasePart3(T0 &g, T1 &spec, T2 &specRead, T3 &specTiles, T4 &rn, T5 &specOld) {
  if (spec) { // Part 236: the reroute's reads start with its own route (its overflow test reads it)
    specRead.clear();
    specOld = rn.charges;
    specTiles(specOld, [&](int t) { specRead.push_back(t); });
    gReadNx = g.nx;
    gReadTiles = &specRead;
  }
  gSearchDumpHere = true; // Part 153 (trace only)
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 4: the next statements of the test
inline void regionNegotiateOncePart12CasePart6Case2Part1CasePart4() {
  gBoxLimited = false;
}

/// Reroutes one net of the region stage. Round 0: every piece with wire in the box; later: overflowed ones; the whole net when no
/// piece could be. Returns how many reroutes that was.
template <class Settings, class Report, class LayerPlanT, class Region>
int rerouteRegionNet(const RoutingGrid &g, const Settings &rs, Report &rep, Usage &usage, Prices &prices, LayerPlanT &lp, Region &region,
                     int r, int margin, RoutedNet &rn) {
  if (rs.pieces) {
    const PieceStats ps = rerouteNetPieces(g, usage, prices, lp, region, rn, margin, AcceptMode::kKeep,
                                           (r == 0 && !gRegionRound0Over) ? &rep.box : nullptr);
    if (ps.ok) {
      return ps.pieces;
    }
  }
  rn.boxMargin = margin;
  routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, rn);
  return 1;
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

/// Part 236: tallies one reroute in every window size, then marks the tiles of its old and new routes as written.
template <class SpecTiles>
void tallySpecWindows(std::vector<SpecWindow> &windows, const std::vector<int> &read, const SpecTiles &specTiles,
                      const std::vector<ChargeRecord> &oldRoute, const std::vector<ChargeRecord> &newRoute, double p) {
  for (SpecWindow &w : windows) {
    tallySpecReroute(w, read, p);
    auto stamp = [&](int t) { w.stamp[static_cast<size_t>(t)] = w.win + 1; };
    specTiles(oldRoute, stamp);
    specTiles(newRoute, stamp);
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26> void regionNegotiateOncePart12CasePart6Case2Part1CasePart6(T0 &rs, T1 &g, T2 &rep, T3 &usage, T4 &members, T6 &dump, T7 &evCap, T8 &evMargin, T9 &r, T10 &roundLimited, T11 &roundGrew, T12 &a1Chain, T13 &a1Weight, T14 &a1MaxChain, T15 &a1MaxWeight, T16 &a1Nets, T17 &a1Pops, T18 &a1Seq, T19 &k, T20 &rn, T21 &margin, T22 &a1In, T23 &a1WIn, T24 &a1Old, T25 &haloNow, T26 &popsBefore) {
  if (a1Seq) { // Part 157: the net's writes -- every tile of its old and new routes -- carry its chain on
    const long long p = gSearchPops - popsBefore;
    const int c = a1In + 1;
    const double w = a1WIn + static_cast<double>(p);
    ++a1Nets;
    a1Pops += p;
    a1MaxChain = std::max(a1MaxChain, c);
    a1MaxWeight = std::max(a1MaxWeight, w);
    auto mark = [&](const std::vector<ChargeRecord> &cs) {
      for (const ChargeRecord &ch : cs) {
        for (int t = ch.a; t <= ch.b; ++t) {
          const int x = ch.horizontal ? t : ch.cross, y = ch.horizontal ? ch.cross : t;
          const size_t i = static_cast<size_t>(y) * g.nx + x;
          a1Chain[i] = std::max(a1Chain[i], c);
          a1Weight[i] = std::max(a1Weight[i], w);
        }
      }
    };
    mark(a1Old);
    mark(rn.charges);
  }
  if (dump) { // Part 140: N round net margin limited pops halo
    *dump << "N " << r << " " << members[k] << " " << margin << " " << (gBoxLimited ? 1 : 0) << " "
          << gSearchPops - popsBefore << " " << haloNow << "\n";
  }
  if (rs.evidenceStep > 0) {
    ++rep.evReroutes;
    if (gBoxLimited) {
      ++roundLimited;
      if (evMargin[k] < evCap && netOverflowed(g, usage, rn)) {
        evMargin[k] =
            static_cast<int>(std::min<long long>(evCap, static_cast<long long>(evMargin[k]) + rs.evidenceStep));
        ++roundGrew;
      }
    }
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case: the body of a loop of regionNegotiateOncePart12CasePart6Case2Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36> void regionNegotiateOncePart12CasePart6Case2Part1Case(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &spec, T33 &specW, T34 &specRead, T35 &specTiles, T36 &k) {
  RoutedNet &rn = nets[members[k]];
  if ((r > 0 || gRegionRound0Over) && !netOverflowed(g, usage, rn)) {
    return;
  }
  const int margin = rs.evidenceStep > 0 ? evMargin[k] : stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap);
  NetBox a1Box;
  int a1In = 0;
  double a1WIn = 0;
  std::vector<ChargeRecord> a1Old;
  regionNegotiateOncePart12CasePart6Case2Part1CasePart1(g, a1Chain, a1Weight, a1Seq, rn, margin, a1Box, a1In, a1WIn, a1Old);
  if (rs.cooldown > 0) { // Part 144: sit out the rounds after a reroute
    if (r - lastRerouted[k] <= rs.cooldown) {
      return;
    }
    lastRerouted[k] = r;
  }
  regionNegotiateOncePart12CasePart6Case2Part1CasePart2(rs, g, usage, prices, incH, incV, incStamp, wall, wallOn, rn);
  std::vector<ChargeRecord> specOld;
  regionNegotiateOncePart12CasePart6Case2Part1CasePart3(g, spec, specRead, specTiles, rn, specOld);
  const int haloNow = dump ? netHalo(g, usage, rn, haloH, haloV) : 0;
  const long long popsBefore = gSearchPops;
  regionNegotiateOncePart12CasePart6Case2Part1CasePart4();
  rerouted += rerouteRegionNet(g, rs, rep, usage, prices, lp, region, r, margin, rn);
  gSearchDumpHere = false; // Part 153
  if (spec) {              // Part 236: did an earlier reroute of this window write a tile this one read?
    gReadTiles = nullptr;
    tallySpecWindows(specW, specRead, specTiles, specOld, rn.charges, static_cast<double>(gSearchPops - popsBefore));
  }
  regionNegotiateOncePart12CasePart6Case2Part1CasePart6(rs, g, rep, usage, members, dump, evCap, evMargin, r, roundLimited, roundGrew, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, k, rn, margin, a1In, a1WIn, a1Old, haloNow, popsBefore);
}

// regionNegotiateOncePart12CasePart6Case2, part 1: Part 157: what this reroute can read -- the net's box plus the search margin -- and the chain into it
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35> void regionNegotiateOncePart12CasePart6Case2Part1(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &spec, T33 &specW, T34 &specRead, T35 &specTiles) {
  for (size_t k = 0; k < members.size(); ++k) {
    regionNegotiateOncePart12CasePart6Case2Part1Case(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, spec, specW, specRead, specTiles, k);
  }
}

// regionNegotiateOncePart12CasePart6Case2: the body of a branch of regionNegotiateOncePart12CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35> void regionNegotiateOncePart12CasePart6Case2(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &spec, T33 &specW, T34 &specRead, T35 &specTiles) {
  regionNegotiateOncePart12CasePart6Case2Part1(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, spec, specW, specRead, specTiles);
}

// regionNegotiateOncePart12Case, part 6: Part 157: what this reroute can read -- the net's box plus the search margin -- and the chain into it
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36, class T37> void regionNegotiateOncePart12CasePart6(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &batched, T33 &spec, T34 &specW, T35 &specRead, T36 &specTiles, T37 &bstats) {
  if (batched) {
    regionNegotiateOncePart12CasePart6Case(nets, rs, g, rep, usage, members, prices, lp, r, rerouted, bstats);
  } else {
    regionNegotiateOncePart12CasePart6Case2(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, spec, specW, specRead, specTiles);
  }
}

// regionNegotiateOncePart12Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void regionNegotiateOncePart12CasePart7(T0 &rs, T1 &rep, T2 &usage, T3 &prices, T4 &lagH, T5 &lagV, T6 &r, T7 &roundLimited, T8 &roundGrew, T9 &a1MaxChain, T10 &a1MaxWeight, T11 &a1Seconds, T12 &a1Nets, T13 &a1Pops, T14 &a1Seq, T15 &a1T0, T16 &spec, T17 &specW) {
  if (a1Seq) { // Part 157
    a1Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - a1T0).count();
    std::cerr << "region A1 round " << r << " sequential: " << a1Nets << " nets rerouted, " << a1Seconds
              << " s, pops " << a1Pops << "; exact dependency chain " << a1MaxChain << " (ceiling "
              << (a1MaxChain > 0 ? double(a1Nets) / a1MaxChain : 0.0) << "x), work-weighted critical path "
              << a1MaxWeight << " pops (ceiling " << (a1MaxWeight > 0 ? double(a1Pops) / a1MaxWeight : 0.0)
              << "x)\n";
  }
  if (spec && !specW.empty() && specW[0].nets > 0) { // Part 236
    std::cerr << "region spec round " << r << ": " << specW[0].nets << " reroutes, pops " << std::fixed
              << std::setprecision(0) << specW[0].pops << std::setprecision(1);
    for (SpecWindow &w : specW) {
      w.units += std::max(w.winSum / std::max(1, gThreads), w.winMax);
      std::cerr << "; B " << w.B << ": replayed " << w.conflicts << " (" << 100.0 * w.conflicts / w.nets
                << "% of reroutes, " << (w.pops > 0 ? 100.0 * w.conflictPops / w.pops : 0.0) << "% of pops), ceiling "
                << std::setprecision(2) << (w.units > 0 ? w.pops / w.units : 0.0) << "x on " << gThreads
                << " threads" << std::setprecision(1);
      std::lock_guard<std::mutex> lock(gRegionSpecMutex);
      gRegionSpecTotal[w.B].first += w.pops;
      gRegionSpecTotal[w.B].second += w.units;
    }
    std::cerr << std::defaultfloat << std::setprecision(6) << "\n";
  }
  rep.evLimited += roundLimited;
  rep.evGrew += roundGrew;
  advancePresentDemand(prices, usage);
  stepMultipliers(rs.expMult, rs.lagrange, usage, lagH, lagV);
}

// regionNegotiateOncePart12Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart12CasePart8(T0 &rep, T1 &usage, T2 &dump, T3 &r, T4 &total) {
  rep.roundsRun = r + 1;
  if (dump) { // Part 140: R round total, then O h|v edge excess for every edge over capacity
    *dump << "R " << r << " " << total << "\n";
    for (size_t e = 0; e < usage.h.size(); ++e) {
      if (usage.h[e] > usage.capH[e]) {
        *dump << "O h " << e << " " << usage.h[e] - usage.capH[e] << "\n";
      }
    }
    for (size_t e = 0; e < usage.v.size(); ++e) {
      if (usage.v[e] > usage.capV[e]) {
        *dump << "O v " << e << " " << usage.v[e] - usage.capV[e] << "\n";
      }
    }
  }
  grprof::event("region round", r); // Part 126: Instruments marker
}

// regionNegotiateOncePart12Case, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void regionNegotiateOncePart12CasePart9(T0 &nets, T1 &rs, T2 &trace, T3 &rep, T4 &popsAtStart, T5 &popsAfter, T6 &members, T7 &best, T8 &wall, T9 &evMargin, T10 &r, T11 &rerouted, T12 &roundLimited, T13 &roundGrew, T14 &wallOn, T15 &batched, T16 &bstats, T17 &total) {
  if (trace) {
    std::cerr << "region round " << r << ": 2D overflow " << total << " (rerouted " << rerouted << ", pops "
              << gSearchPops - (popsAfter.empty() ? popsAtStart : popsAfter.back()) << ")";
    if (wallOn) { // Part 150
      std::cerr << " wall-h B " << wall.B << " (lowered " << wall.lowered << ")";
    }
    if (batched) { // Part 159
      std::cerr << " batched B " << rs.batch << " spread " << rs.batchSpread << (rs.batchBox ? " box rule" : "")
                << ": " << bstats.batches
                << " batches, committed " << bstats.committed << ", unchanged " << bstats.unchanged << ", carried "
                << bstats.carried << std::fixed << std::setprecision(3) << " (search " << bstats.searchS << " s, commit "
                << bstats.commitS << " s, sync " << bstats.syncS << " s; task sum " << bstats.taskS
                << " s, batches' longest " << bstats.longestS << " s)" << std::defaultfloat << std::setprecision(6);
    }
    if (rs.evidenceStep > 0) {
      long long sum = 0;
      int mx = 0;
      for (int m : evMargin) {
        sum += m;
        mx = std::max(mx, m);
      }
      std::cerr << " box evidence: limited " << roundLimited << ", grew " << roundGrew << ", margin mean "
                << (evMargin.empty() ? 0.0 : double(sum) / evMargin.size()) << " max " << mx;
    }
    if (gSearchTraceOn) { // Part 138: this round's searches, by cost ratio and box fill (share of pops)
      const SearchTraceStats &t = gSearchTrace;
      auto pct = [&](long long x) { return t.pops > 0 ? 100.0 * double(x) / double(t.pops) : 0.0; };
      std::cerr << std::fixed << std::setprecision(1) << " searches " << t.n << ", pops% by ratio <2 "
                << pct(t.popsR[0]) << " 2-10 " << pct(t.popsR[1]) << " 10-100 " << pct(t.popsR[2]) << " 100-1e3 "
                << pct(t.popsR[3]) << " >=1e3 " << pct(t.popsR[4]) << " h=0 " << pct(t.popsR[5])
                << "; by box fill <0.1 " << pct(t.popsF[0]) << " 0.1-0.5 " << pct(t.popsF[1]) << " 0.5-0.9 "
                << pct(t.popsF[2]) << " >=0.9 " << pct(t.popsF[3]) << "; searches by ratio";
      for (int ri = 0; ri < SearchTraceStats::kR; ++ri) {
        std::cerr << " " << t.nR[ri];
      }
      std::cerr << std::defaultfloat << std::setprecision(6);
    }
    std::cerr << "\n";
  }
  gSearchTrace = SearchTraceStats{};
  if (total < rep.after) {
    rep.after = total;
    for (size_t k = 0; k < members.size(); ++k) {
      best[k] = {nets[members[k]].charges, nets[members[k]].segs};
    }
  }
}

// regionNegotiateOncePart12Case, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void regionNegotiateOncePart12CasePart10(T0 &rs, T1 &rep, T2 &bestAfter, T3 &popsAfter, T4 &reroutesAfter, T5 &adaptive, T6 &spent, T7 &trajBest, T8 &rerouted, T9 &batched, T10 &total) {
  bestAfter.push_back(rep.after);
  popsAfter.push_back(gSearchPops);
  reroutesAfter.push_back(reroutesAfter.back() + rerouted); // Part 199
  spent += batched && adaptive ? 1.0 / rs.batchAdapt : 1.0; // Part 161
  trajBest.push_back(trajBest.empty() ? total : std::min(trajBest.back(), total));
}

// regionNegotiateOncePart12CaseStep: one statement of regionNegotiateOncePart12Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> std::optional<bool> regionNegotiateOncePart12CaseStep(T0 &rs, T1 &trace, T2 &rep, T3 &bestAfter, T4 &popsAfter, T5 &reroutesAfter, T6 &adaptive, T7 &budget, T8 &switched, T9 &spent, T10 &trajBest, T11 &r, T12 &batched) {
if (adaptive && batched && plateauReached(trajBest, rs.plateau, rs.plateauGain, 0)) { // Part 161: stalled
  switched = true;
  rep.switchedAt = r + 1;
  bestAfter.assign(1, rep.after);
  popsAfter.assign(1, gSearchPops);
  reroutesAfter.assign(1, 0);
  if (trace) {
    std::cerr << "region stage: batched rounds stopped improving (best " << trajBest.back() << ", under "
              << 100 * rs.plateauGain << "% in " << rs.plateau << " rounds) after round " << r
              << "; sequential rounds from round " << r + 1 << ", " << budget - spent
              << " of the " << budget << "-round budget left\n";
  }
  return std::optional<bool>(false);
}
  return std::nullopt;
}

// regionNegotiateOncePart12Case: the body of a loop of regionNegotiateOncePart12.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36, class T37> bool regionNegotiateOncePart12Case(T0 &nets, T1 &rs, T2 &trace, T3 &cancel, T4 &g, T5 &rep, T6 &usage, T7 &bestAfter, T8 &popsAtStart, T9 &popsAfter, T10 &reroutesAfter, T11 &members, T12 &prices, T14 &lagH, T15 &lagV, T16 &lp, T17 &region, T18 &best, T19 &dump, T20 &haloH, T21 &haloV, T22 &haloUnit, T23 &incH, T24 &incV, T25 &incStamp, T26 &lastRerouted, T27 &wall, T28 &evCap, T29 &evMargin, T30 &pathA, T31 &batchEntry, T32 &adaptive, T33 &budget, T34 &switched, T35 &spent, T36 &trajBest, T37 &r) {
  if (cancel && cancel->load()) {
    rep.cancelled = true;
    return true;
  }
  int rerouted = 0;
  long long roundLimited = 0, roundGrew = 0;
  regionNegotiateOncePart12CasePart1(rs, g, rep, usage, dump, haloH, haloV, haloUnit, r);
  const bool wallOn = rs.wallB > 0 && r >= rs.wallFrom; // Part 150
  regionNegotiateOncePart12CasePart2(g, prices, wall, wallOn);
  const bool a1 = rs.dumpTag == "A" &&
                  std::find(gRegionA1Rounds.begin(), gRegionA1Rounds.end(), r) != gRegionA1Rounds.end();
  std::vector<int> a1Chain;     // per tile: the longest chain of nets whose writes reach it, this round
  std::vector<double> a1Weight; // per tile: the same, weighted by each net's search work
  int a1MaxChain = 0;
  double a1MaxWeight = 0, a1Seconds = 0;
  long long a1Nets = 0, a1Pops = 0;
  regionNegotiateOncePart12CasePart3(nets, rs, g, rep, usage, members, prices, lp, r, wallOn, a1, a1Chain, a1Weight);
  const bool a1Seq = !a1Chain.empty();
  const auto a1T0 = std::chrono::steady_clock::now();
  const bool batched = rs.batch > 0 && pathA && batchEntry &&  // Part 159: path A only; Part 165: entry gate
                       (rs.batchUntil == 0 || r < rs.batchUntil) && // Part 160
                       !switched;                                    // Part 161
  regionNegotiateOncePart12CasePart4(rs, wallOn, batched);
  const bool spec = !gRegionSpec.empty() && !batched && !a1Seq;
  std::vector<SpecWindow> specW;
  regionNegotiateOncePart12CasePart5(g, spec, specW);
  std::vector<int> specRead;
  auto specTiles = [&](const std::vector<ChargeRecord> &cs, const std::function<void(int)> &f) {
    for (const ChargeRecord &ch : cs) {
      for (int t = ch.a; t <= ch.b; ++t) {
        f((ch.horizontal ? ch.cross : t) * g.nx + (ch.horizontal ? t : ch.cross));
      }
    }
  };
  RegionBatchStats bstats;
  regionNegotiateOncePart12CasePart6(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, batched, spec, specW, specRead, specTiles, bstats);
  regionNegotiateOncePart12CasePart7(rs, rep, usage, prices, lagH, lagV, r, roundLimited, roundGrew, a1MaxChain, a1MaxWeight, a1Seconds, a1Nets, a1Pops, a1Seq, a1T0, spec, specW);
  long long total = totalOverflow(g, usage);
  regionNegotiateOncePart12CasePart8(rep, usage, dump, r, total);
  regionNegotiateOncePart12CasePart9(nets, rs, trace, rep, popsAtStart, popsAfter, members, best, wall, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, batched, bstats, total);
  if (total == 0) {
    return true;
  }
  regionNegotiateOncePart12CasePart10(rs, rep, bestAfter, popsAfter, reroutesAfter, adaptive, spent, trajBest, rerouted, batched, total);
  if (auto optPart = regionNegotiateOncePart12CaseStep(rs, trace, rep, bestAfter, popsAfter, reroutesAfter, adaptive, budget, switched, spent, trajBest, r, batched)) {
    return std::move(*optPart);
  }
  const bool plateau = plateauReached(bestAfter, rs.plateau, rs.plateauGain, rs.plateauMin);
  const bool workStop =
      !plateau &&
      (workGatedPlateau(bestAfter, popsAfter, rs.costWindow, rs.costPops, rs.plateauGain) ||
       (rs.costReroutes > 0 && // Part 199
        workGatedPlateau(bestAfter, reroutesAfter, rs.costWindow, rs.costReroutes, rs.plateauGain)));
  if (plateau) {
    rep.plateaued = true;
    return true;
  }
  if (workStop) {
    rep.costStopped = true;
    return true;
  }
  if (rs.abortAbove > 0 && rep.before > rs.abortAbove && r + 1 >= rs.abortRounds && rep.after >= rep.before) {
    rep.aborted = true; // Part 146: no gain on a large start by now
    return true;
  }
  return false;
}

// regionNegotiateOnce, part 12: Part 157 (trace only): the A1 measurements, on path A's own stage, in rounds without per-net state
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36, class T37> void regionNegotiateOncePart12(T0 &nets, T1 &rs, T2 &trace, T3 &cancel, T4 &g, T5 &rep, T6 &usage, T7 &bestAfter, T8 &popsAtStart, T9 &popsAfter, T10 &reroutesAfter, T11 &members, T12 &prices, T14 &lagH, T15 &lagV, T16 &lp, T17 &region, T18 &best, T19 &dump, T20 &haloH, T21 &haloV, T22 &haloUnit, T23 &incH, T24 &incV, T25 &incStamp, T26 &lastRerouted, T27 &wall, T28 &evCap, T29 &evMargin, T30 &pathA, T31 &batchEntry, T32 &adaptive, T33 &budget, T34 &roundCap, T35 &switched, T36 &spent, T37 &trajBest) {
  for (int r = 0; r < roundCap && spent < budget - 1e-9; ++r) {
    if (regionNegotiateOncePart12Case(nets, rs, trace, cancel, g, rep, usage, bestAfter, popsAtStart, popsAfter, reroutesAfter, members, prices, lagH, lagV, lp, region, best, dump, haloH, haloV, haloUnit, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, pathA, batchEntry, adaptive, budget, switched, spent, trajBest, r)) {
      break;
    }
  }
}

// regionNegotiateOnce, part 13: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void regionNegotiateOncePart13(T0 &nets, T1 &rs, T2 &rep, T3 &stageStart, T4 &popsAtStart, T5 &members, T6 &best, T7 &wall, T8 &savedWall, T9 &evMargin, T10 &switched, T11 &entryRoutes, T12 &trajBest) {
  gWall = savedWall; // Part 150
  rep.wallBuilds = wall.builds;
  rep.wallLowered = wall.lowered;
  for (size_t k = 0; k < members.size(); ++k) {
    nets[members[k]].charges = best[k].first;
    nets[members[k]].segs = best[k].second;
  }
  if (!entryRoutes.empty() && !switched && !rep.cancelled && rep.before - rep.after < rs.batchFallback) {
    for (size_t k = 0; k < members.size(); ++k) { // Part 167: back to the entry routes for the sequential rerun
      nets[members[k]] = std::move(entryRoutes[k]);
    }
    rep.fallbackDue = true;
    rep.fallbackBest = trajBest.empty() ? rep.before : trajBest.back();
  }
  if (!evMargin.empty()) {
    long long sum = 0;
    for (int m : evMargin) {
      sum += m;
    }
    rep.evMeanMargin = double(sum) / evMargin.size();
  }
  rep.pops = gSearchPops - popsAtStart;
  rep.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
}

inline RegionReport regionNegotiateOnce(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &rs,
                                 bool trace, const std::atomic<bool> *cancel) {
  const RoutingGrid &g = d.grid;
  RegionReport rep;
  auto stageStart = std::chrono::steady_clock::now();
  Usage usage = usageFromCharges(g, nets);
  regionNegotiateOncePart1(g, rep, usage);
  if (!overflowRegion(g, usage, rs.expand, rep.box)) {
    return rep;
  }
  std::vector<long long> bestAfter{rep.after};
  long long popsAtStart = gSearchPops;
  std::vector<long long> popsAfter{gSearchPops};
  std::vector<long long> reroutesAfter{0}; // Part 199: cumulative reroutes, alongside popsAfter
  std::vector<size_t> members;
  regionNegotiateOncePart2(nets, rep, members);
  Prices prices(g);
  CostSettings cs;
  regionNegotiateOncePart3(rs, usage, prices, cs);
  std::vector<int> vredH, vredV;
  regionNegotiateOncePart4(rs, trace, g, rep, usage, prices, vredH, vredV);
  std::vector<double> lagH, lagV;
  regionNegotiateOncePart5(rs, trace, usage, prices, lagH, lagV);
  LayerPlan lp(g);
  SearchRegion region;
  std::vector<std::pair<std::vector<ChargeRecord>, std::vector<Seg>>> best;
  regionNegotiateOncePart6(nets, members, best);
  std::unique_ptr<std::ofstream> dump;
  std::vector<int> haloH, haloV;
  const int haloUnit = 1 + g.minSpacing[0];
  regionNegotiateOncePart7(rs, g, rep, members, dump);
  std::vector<uint32_t> incH, incV;
  uint32_t incStamp = 0;
  regionNegotiateOncePart8(rs, usage, prices, incH, incV);
  std::vector<int> lastRerouted(rs.cooldown > 0 ? members.size() : 0, -1000000);
  WallBound wall;
  regionNegotiateOncePart9(rs, g, wall);
  WallBound *const savedWall = gWall;
  const int evCap = rs.boxCap > 0 ? rs.boxCap : std::numeric_limits<int>::max();
  std::vector<int> evMargin(rs.evidenceStep > 0 ? members.size() : 0, std::min(rs.boxInit, evCap));
  const bool pathA = !rs.dumpTag.empty() && rs.dumpTag[0] == 'A';
  const bool batchEntry = rs.batchMax <= 0 || rep.before <= rs.batchMax; // Part 165
  regionNegotiateOncePart10(rs, trace, rep, pathA, batchEntry);
  const bool adaptive = rs.batch > 0 && rs.batchAdapt > 0 && pathA && batchEntry;
  const int budget = rs.batch > 0 && pathA && batchEntry && rs.batchRounds > 0 // Part 163
                         ? static_cast<int>(std::min<long long>(1000000, 1LL * rs.rounds * rs.batchRounds))
                         : rs.rounds;
  const int roundCap = adaptive ? static_cast<int>(std::min<long long>(1000000, 1LL * budget * rs.batchAdapt))
                                : budget;
  bool switched = false;
  std::vector<RoutedNet> entryRoutes;
  regionNegotiateOncePart11(nets, rs, members, pathA, batchEntry, entryRoutes);
  double spent = 0;                 // Part 161: the budget used, in sequential rounds
  std::vector<long long> trajBest; // Part 161: the best round total so far, per round -- the stage's own
  regionNegotiateOncePart12(nets, rs, trace, cancel, g, rep, usage, bestAfter, popsAtStart, popsAfter, reroutesAfter, members, prices, lagH, lagV, lp, region, best, dump, haloH, haloV, haloUnit, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, pathA, batchEntry, adaptive, budget, roundCap, switched, spent, trajBest);
  regionNegotiateOncePart13(nets, rs, rep, stageStart, popsAtStart, members, best, wall, savedWall, evMargin, switched, entryRoutes, trajBest);
  return rep;
}

inline RegionReport regionNegotiate(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &rs,
                             bool trace, const std::atomic<bool> *cancel = nullptr) {
  RegionReport first = regionNegotiateOnce(d, nets, rs, trace, cancel);
  if (!first.fallbackDue) {
    return first;
  }
  if (trace) {
    std::cerr << "region stage: " << first.roundsRun << " batched rounds improved on the entering " << first.before
              << " by less than PD39ROUTE_REGION_BATCH_FALLBACK " << rs.batchFallback << " (best "
              << first.fallbackBest << "); rerunning the stage with sequential rounds from its entry routes\n";
  }
  RegionSettings seq = rs;
  seq.batch = 0;
  RegionReport rep = regionNegotiateOnce(d, nets, seq, trace, cancel);
  rep.fallbackFrom = first.roundsRun;
  rep.fallbackBest = first.fallbackBest;
  rep.fallbackSeconds = first.seconds;
  rep.seconds += first.seconds;
  rep.pops += first.pops;
  rep.threadsMin = first.threadsMin;
  rep.threadsMax = first.threadsMax;
  return rep;
}

/// Part 162: the forced-overflow report -- CLAUDE.md's "return to placement" exit, as information. When the final
/// 2D routes still overflow, the overflowed edges are grouped into hotspots (tiles within 2 of each other), and
/// around each of the largest (PD39ROUTE_FORCED_REPORT_HOTSPOTS, default 8) the cut condition (cut_bound.h, Part
/// 91) is checked for every rectangle up to `maxSide` tiles a side inside the hotspot's box (2 tiles around it,
/// at most 48 x 48 around its worst tile). Reported per hotspot: where, its overflow, the overflow its cuts
/// certify as forced for any router, and its tightest cut (demand of the nets that must cross / boundary
/// capacity) -- 100% or more: forced by pins inside (placement must change); 90-100%: pin-bound, nearly forced;
/// below: through-traffic, not forced by any cut checked (routing could in principle detour). The certified total
/// is a greedy pack of rectangles from all hotspots with disjoint boundaries. With a file path, the crossing nets
/// of each hotspot's tightest cut are written there too. Routes are not changed.
struct ForcedHotspot {
  int x0 = 0, y0 = 0, x1 = -1, y1 = -1; ///< the overflowed tiles' box, (x0, y0) to (x1, y1)
  long long excess = 0, edges = 0; ///< excess: summed over its overflowed tiles; and its overflowed edges
  int wx = 0, wy = 0; ///< its worst tile, (wx, wy)
  long long worst = 0; ///< the worst tile's excess
};

// forcedOverflowReport, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void forcedOverflowReportPart1(T0 &g, T1 &u, T2 &tileExcess, T3 &total, T4 &nEdges) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      const size_t e = g.hIndex(x, y, 0);
      if (u.h[e] > u.capH[e]) {
        const long long ex = u.h[e] - u.capH[e];
        total += ex;
        ++nEdges;
        tileExcess[static_cast<size_t>(y) * g.nx + x] += ex;
        tileExcess[static_cast<size_t>(y) * g.nx + x + 1] += ex;
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      const size_t e = g.vIndex(x, y, 0);
      if (u.v[e] > u.capV[e]) {
        const long long ex = u.v[e] - u.capV[e];
        total += ex;
        ++nEdges;
        tileExcess[static_cast<size_t>(y) * g.nx + x] += ex;
        tileExcess[static_cast<size_t>(y + 1) * g.nx + x] += ex;
      }
    }
  }
}

/// Adds one overflowed tile to a hotspot: its excess, its place in the box, and whether it is the worst so far.
inline void addHotspotTile(ForcedHotspot &h, int x, int y, long long ex) {
  h.excess += ex;
  if (ex > h.worst) {
    h.worst = ex;
    h.wx = x;
    h.wy = y;
  }
  h.x0 = std::min(h.x0, x);
  h.x1 = std::max(h.x1, x);
  h.y0 = std::min(h.y0, y);
  h.y1 = std::max(h.y1, y);
}

/// Labels the unlabelled overflowed tiles within two of (x, y) and queues them.
inline void queueHotspotNeighbours(const RoutingGrid &g, const std::vector<long long> &tileExcess, std::vector<int> &label,
                                   std::vector<size_t> &queue, int x, int y, int id) {
  for (int ny = std::max(0, y - 2); ny <= std::min(g.ny - 1, y + 2); ++ny) {
    for (int nx = std::max(0, x - 2); nx <= std::min(g.nx - 1, x + 2); ++nx) {
      const size_t t = static_cast<size_t>(ny) * g.nx + nx;
      if (tileExcess[t] > 0 && label[t] < 0) {
        label[t] = id;
        queue.push_back(t);
      }
    }
  }
}

/// The hotspot that holds tile t0: every overflowed tile reached from it in steps of at most two tiles.
inline ForcedHotspot growHotspot(const RoutingGrid &g, const std::vector<long long> &tileExcess, std::vector<int> &label, size_t t0,
                                 int id) {
  ForcedHotspot h;
  h.x0 = h.x1 = static_cast<int>(t0 % g.nx);
  h.y0 = h.y1 = static_cast<int>(t0 / g.nx);
  std::vector<size_t> queue(1, t0);
  label[t0] = id;
  for (size_t q = 0; q < queue.size(); ++q) {
    const int x = static_cast<int>(queue[q] % g.nx), y = static_cast<int>(queue[q] / g.nx);
    addHotspotTile(h, x, y, tileExcess[queue[q]]);
    queueHotspotNeighbours(g, tileExcess, label, queue, x, y, id);
  }
  h.excess /= 2; // each overflowed edge was counted at both of its tiles
  return h;
}

/// Every hotspot of the design, most excess first.
inline std::vector<ForcedHotspot> findHotspots(const RoutingGrid &g, const std::vector<long long> &tileExcess) {
  std::vector<int> label(tileExcess.size(), -1);
  std::vector<ForcedHotspot> hs;
  for (size_t t0 = 0; t0 < tileExcess.size(); ++t0) {
    if (tileExcess[t0] != 0 && label[t0] < 0) {
      hs.push_back(growHotspot(g, tileExcess, label, t0, static_cast<int>(hs.size())));
    }
  }
  std::sort(hs.begin(), hs.end(), [](const ForcedHotspot &a, const ForcedHotspot &b) {
    return a.excess != b.excess ? a.excess > b.excess : (a.y0 != b.y0 ? a.y0 < b.y0 : a.x0 < b.x0);
  });
  return hs;
}

// forcedOverflowReport, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void forcedOverflowReportPart3(T0 &maxSide, T1 &maxHotspots, T2 &total, T3 &nEdges, T4 &hs) {
  std::cerr << "forced-overflow report: 2D overflow " << total << " on " << nEdges << " edges in " << hs.size()
            << " hotspots; the " << std::min<size_t>(hs.size(), static_cast<size_t>(maxHotspots))
            << " largest checked (cuts up to " << maxSide << " tiles a side):\n";
}
