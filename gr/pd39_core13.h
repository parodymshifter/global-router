// pd39_core13.h -- part 13 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 11604-12446 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// routePart11CasePart1Part1Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart1Part1CasePart3(T0 &box, T1 &g, T2 &nets, T3 &round, T4 &cand, T5 &wt) {
  for (size_t k = 0; k < cand.size(); ++k) {
    const RoutedNet &rn = nets[cand[k]];
    int m = box.mode == BoxMode::Round    ? boxMarginForRound(box, round)
            : box.mode == BoxMode::PerNet ? (rn.boxMargin < 1 ? box.init : rn.boxMargin)
                                          : 6;
    NetBox b = netBoxOf(g, rn);
    wt[k] = static_cast<double>(b.x1 - b.x0 + 1 + 2 * m) * (b.y1 - b.y0 + 1 + 2 * m);
  }
}

// routePart11CasePart1Part1Case, part 4: the next statements of the test
template <class T0> void routePart11CasePart1Part1CasePart4(T0 &round) {
  gSlowTaskRound = round; // Part 192 trace
}

// routePart11CasePart1Part1Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> void routePart11CasePart1Part1CasePart5(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &nets, T10 &deltaBest, T11 &slowBest, T12 &quotaOn, T13 &round, T14 &sbr, T15 &cand, T16 &bouts, T17 &wt, T18 &needsSearch) {
  sbr = runSlowBatched(
      g, nets, cand, usage, gThreads, static_cast<size_t>(gSlowBatch), bouts,
      [&](Usage &u, SearchRegion &reg, RoutedNet &rn, RoutePart11CasePart1Part1CaseBatchOut &o) {
        if (round > 0 && !netOverflowed(g, u, rn)) {
          return;
        }
        struct Mark { // Part 197 (trace): this thread is in a slow-tier task until the task returns
          Mark(int r) { gSlowTaskRoundHere = r; }
          ~Mark() { gSlowTaskRoundHere = -1; }
        } mark(round);
        assignBoxMarginForSearch(box, round, rn);
        o.ran = true;
        o.margin = rn.boxMargin;
        if (slowPieces && useMSMV) {
          PieceStats ps = rerouteNetPieces(g, u, prices, lp, reg, rn, rn.boxMargin >= 1 ? rn.boxMargin : 6,
                                           accept, nullptr);
          if (ps.ok) {
            o.accepted += ps.pieces - ps.reverted;
            o.rejected += ps.reverted;
            if (box.mode == BoxMode::PerNet) {
              growBoxMarginIfStillOverflowed(box, netOverflowed(g, u, rn), rn);
            }
            return;
          }
        }
        std::vector<ChargeRecord> oldCharges = rn.charges;
        std::vector<Seg> oldSegs = rn.segs;
        long long localBefore = overflowOverUnion(g, u, oldCharges, oldCharges);
        if (useMSMV) {
          routeNetSlowMSMV(g, prices, u, lp, reg, epsilon, rn);
        } else {
          routeNetSlow(g, prices, u, lp, reg, epsilon, rn);
        }
        long long localAfter = overflowOverUnion(g, u, oldCharges, rn.charges);
        if (revertReroute(accept, localBefore, localAfter)) {
          for (const ChargeRecord &c : rn.charges) {
            undoCharge(g, u, c);
          }
          rn.charges = oldCharges;
          rn.segs = oldSegs;
          for (const ChargeRecord &c : rn.charges) {
            addCharge2D(g, u, c);
          }
          ++o.rejected;
        } else {
          ++o.accepted;
          if (localAfter > localBefore) {
            ++o.keptWorse;
          }
        }
        if (box.mode == BoxMode::PerNet) {
          growBoxMarginIfStillOverflowed(box, netOverflowed(g, u, rn), rn);
        }
      },
      [&](size_t i) {
        if (deltaBest) {
          slowBest.save(nets, i);
        }
      },
      gSlowBatchLpt ? &wt : nullptr, nullptr, quotaOn ? &needsSearch : nullptr);
}

// routePart11CasePart1Part1Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void routePart11CasePart1Part1CasePart6(T0 &box, T1 &g, T2 &nets, T3 &accepted, T4 &rejected, T5 &keptWorse, T6 &marginSum, T7 &marginCount, T8 &atCap, T9 &tDag, T10 &sbr, T11 &cand, T12 &bouts, T13 &tDag0) {
  gSlowTaskRound = -1; // Part 192 trace
  if (gSlowTaskDump) {
    std::fflush(gSlowTaskDump);
  }
  tDag = std::chrono::duration<double>(std::chrono::steady_clock::now() - tDag0).count();
  if (gFrames.on) { // pd38route: video trace -- search boxes and conflicts this round
    for (size_t k = 0; k < cand.size(); ++k) {
      if (bouts[k].ran) {
        NetBox b = netBoxOf(g, nets[cand[k]]);
        int m = std::max(0, bouts[k].margin);
        gFrames.paint(gFrames.chSearch, g, b.x0 - m, b.y0 - m, b.x1 + m, b.y1 + m);
      }
    }
    for (size_t i : sbr.carriedNets) {
      NetBox b = netBoxOf(g, nets[i]);
      gFrames.paint(gFrames.chConflict, g, b.x0, b.y0, b.x1, b.y1);
    }
  }
  for (const RoutePart11CasePart1Part1CaseBatchOut &o : bouts) {
    accepted += o.accepted;
    rejected += o.rejected;
    keptWorse += o.keptWorse;
    if (o.ran && o.margin >= 1) {
      marginSum += o.margin;
      ++marginCount;
      if (o.margin >= box.cap) {
        ++atCap;
      }
    }
  }
}

// routePart11CasePart1Part1Case: the body of a branch of routePart11CasePart1Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void routePart11CasePart1Part1Case(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &nets, T10 &deltaBest, T11 &slowBest, T12 &quotaOn, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap, T20 &tDag, T21 &sbr) {
  routePart11CasePart1Part1CasePart1(g, prices, usage, nets, deltaBest, slowBest);
  std::vector<size_t> cand;
  routePart11CasePart1Part1CasePart2(g, nets, cand);
  std::vector<RoutePart11CasePart1Part1CaseBatchOut> bouts;
  std::vector<double> wt(cand.size()); // work estimate: the search box's area
  routePart11CasePart1Part1CasePart3(box, g, nets, round, cand, wt);
  const auto tDag0 = std::chrono::steady_clock::now();
  const std::function<bool(size_t)> needsSearch = [&](size_t i) {
    return round == 0 || netOverflowed(g, usage, nets[i]);
  };
  routePart11CasePart1Part1CasePart4(round);
  routePart11CasePart1Part1CasePart5(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, nets, deltaBest, slowBest, quotaOn, round, sbr, cand, bouts, wt, needsSearch);
  routePart11CasePart1Part1CasePart6(box, g, nets, accepted, rejected, keptWorse, marginSum, marginCount, atCap, tDag, sbr, cand, bouts, tDag0);
}

struct RoutePart11CasePart1Part1Case2SlowOut {
  int accepted = 0, rejected = 0, keptWorse = 0, margin = -1;
  bool ran = false, deferred = false;
};

// routePart11CasePart1Part1Case2, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void routePart11CasePart1Part1Case2Part1(T0 &g, T1 &usage, T2 &nets, T3 &deltaBest, T4 &slowBest) {
  for (RoutedNet &rn : nets) {
    if (rn.giant) {
      continue;
    }
    if (!rn.escalated && netOverflowed(g, usage, rn)) {
      if (deltaBest) {
        slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
      }
      rn.escalated = true;
    }
  }
}

// routePart11CasePart1Part1Case2, part 2: the next statements of the test
template <class T0, class T1> void routePart11CasePart1Part1Case2Part2(T0 &nets, T1 &cand) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant && nets[i].escalated) {
      cand.push_back(i);
    }
  }
}

// routePart11CasePart1Part1Case2LambdaSlowOne: the body of the helper slowOne of routePart11CasePart1Part1Case2.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> auto routePart11CasePart1Part1Case2LambdaSlowOne(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &nets, T10 &deltaBest, T11 &slowBest, T12 &round, T13 &saveM, size_t i, SearchRegion &reg, RoutePart11CasePart1Part1Case2SlowOut &o) {
  RoutedNet &rn = nets[i];
  if (round > 0 && !netOverflowed(g, usage, rn)) {
    return;
  }
  if (deltaBest) {
    std::lock_guard<std::mutex> lk(saveM);
    slowBest.save(nets, i);
  }
  assignBoxMarginForSearch(box, round, rn);
  o.ran = true;
  o.margin = rn.boxMargin;
  if (slowPieces && useMSMV) {
    PieceStats ps = rerouteNetPieces(g, usage, prices, lp, reg, rn, rn.boxMargin >= 1 ? rn.boxMargin : 6,
                                     accept, nullptr);
    if (ps.ok) {
      o.accepted += ps.pieces - ps.reverted;
      o.rejected += ps.reverted;
      if (box.mode == BoxMode::PerNet) {
        growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
      }
      return;
    }
  }
  std::vector<ChargeRecord> oldCharges = rn.charges;
  std::vector<Seg> oldSegs = rn.segs;
  long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
  if (useMSMV) {
    routeNetSlowMSMV(g, prices, usage, lp, reg, epsilon, rn);
  } else {
    routeNetSlow(g, prices, usage, lp, reg, epsilon, rn);
  }
  if (gSearchWantedOut) {
    return; // put back by the caller
  }
  long long localAfter = overflowOverUnion(g, usage, oldCharges, rn.charges);
  if (revertReroute(accept, localBefore, localAfter)) {
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    rn.charges = oldCharges;
    rn.segs = oldSegs;
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, usage, c);
    }
    ++o.rejected;
  } else {
    ++o.accepted;
    if (localAfter > localBefore) {
      ++o.keptWorse;
    }
  }
  if (box.mode == BoxMode::PerNet) {
    growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
  }
}

// routePart11CasePart1Part1Case2, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void routePart11CasePart1Part1Case2Part3(T0 &box, T1 &g, T2 &nets, T3 &round, T4 &cand, T5 &envMaxMargin, T6 &regionOf) {
  for (size_t k = 0; k < cand.size(); ++k) {
    const RoutedNet &rn = nets[cand[k]];
    int m = box.mode == BoxMode::Round    ? boxMarginForRound(box, round)
            : box.mode == BoxMode::PerNet ? (rn.boxMargin < 1 ? box.init : rn.boxMargin)
                                          : -1;
    int me = m >= 1 ? m : std::max(6, envMaxMargin);
    NetBox b = netBoxOf(g, rn);
    regionOf[k] = {std::max(0, b.x0 - me), std::max(0, b.y0 - me), std::min(g.nx - 1, b.x1 + me),
                   std::min(g.ny - 1, b.y1 + me)};
  }
}

// routePart11CasePart1Part1Case2, part 4: put the net back exactly as it was; it runs after the graph
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void routePart11CasePart1Part1Case2Part4(T0 &g, T1 &usage, T2 &nets, T3 &cand, T4 &outs, T5 &slowOne, T6 &regionOf) {
  runCommutingDag(regionOf, g.nx, g.ny, gCommuteCell, gThreads, [&](size_t k) {
    RoutedNet &rn = nets[cand[k]];
    static thread_local SearchRegion reg;
    RoutedNet snap = rn;
    const NetBox &rb = regionOf[k];
    gSearchLimitX0 = rb.x0;
    gSearchLimitY0 = rb.y0;
    gSearchLimitX1 = rb.x1;
    gSearchLimitY1 = rb.y1;
    gSearchLimitOn = true;
    gSearchWantedOut = false;
    RoutePart11CasePart1Part1Case2SlowOut o;
    slowOne(cand[k], reg, o);
    gSearchLimitOn = false;
    if (gSearchWantedOut) {
      // put the net back exactly as it was; it runs after the graph
      for (const ChargeRecord &c : rn.charges) {
        undoCharge(g, usage, c);
      }
      rn = std::move(snap);
      for (const ChargeRecord &c : rn.charges) {
        addCharge2D(g, usage, c);
      }
      gSearchWantedOut = false;
      o = RoutePart11CasePart1Part1Case2SlowOut{};
      o.deferred = true;
    }
    outs[k] = o;
  });
}

// routePart11CasePart1Part1Case2, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void routePart11CasePart1Part1Case2Part5(T0 &box, T1 &region, T2 &accepted, T3 &rejected, T4 &keptWorse, T5 &marginSum, T6 &marginCount, T7 &atCap, T8 &deferredCount, T9 &tDag, T10 &tDeferred, T11 &cand, T12 &outs, T13 &slowOne, T14 &tDag0, T15 &tDef0) {
  tDag = std::chrono::duration<double>(tDef0 - tDag0).count();
  for (size_t k = 0; k < cand.size(); ++k) {
    if (outs[k].deferred) {
      ++deferredCount;
      RoutePart11CasePart1Part1Case2SlowOut o;
      slowOne(cand[k], region, o); // no limit: the search may retry as before
      o.deferred = true;
      outs[k] = o;
    }
  }
  tDeferred = std::chrono::duration<double>(std::chrono::steady_clock::now() - tDef0).count();
  for (const RoutePart11CasePart1Part1Case2SlowOut &o : outs) {
    accepted += o.accepted;
    rejected += o.rejected;
    keptWorse += o.keptWorse;
    if (o.ran && o.margin >= 1) {
      marginSum += o.margin;
      ++marginCount;
      if (o.margin >= box.cap) {
        ++atCap;
      }
    }
  }
}

// routePart11CasePart1Part1Case2: the body of a branch of routePart11CasePart1Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22> void routePart11CasePart1Part1Case2(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap, T20 &deferredCount, T21 &tDag, T22 &tDeferred) {
  routePart11CasePart1Part1Case2Part1(g, usage, nets, deltaBest, slowBest);
  std::vector<size_t> cand;
  routePart11CasePart1Part1Case2Part2(nets, cand);
  std::vector<RoutePart11CasePart1Part1Case2SlowOut> outs(cand.size());
  std::mutex saveM;
  auto slowOne = [&](size_t i, SearchRegion &reg, RoutePart11CasePart1Part1Case2SlowOut &o) { return routePart11CasePart1Part1Case2LambdaSlowOne(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, nets, deltaBest, slowBest, round, saveM, i, reg, o); };
  static const int envMaxMargin = [] {
    const char *m = settings::get("VROUTE_MAX_MARGIN");
    return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
  }();
  std::vector<NetBox> regionOf(cand.size());
  routePart11CasePart1Part1Case2Part3(box, g, nets, round, cand, envMaxMargin, regionOf);
  const auto tDag0 = std::chrono::steady_clock::now();
  routePart11CasePart1Part1Case2Part4(g, usage, nets, cand, outs, slowOne, regionOf);
  const auto tDef0 = std::chrono::steady_clock::now();
  routePart11CasePart1Part1Case2Part5(box, region, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, cand, outs, slowOne, tDag0, tDef0);
}

// routePart11CasePart1Part1Case3Part1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart1Part1Case3Part1CasePart1(T0 &g, T1 &usage, T2 &nets, T3 &deltaBest, T4 &slowBest, T5 &rn) {
  if (!rn.escalated && netOverflowed(g, usage, rn)) {
    if (deltaBest) {
      slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
    }
    rn.escalated = true;
  }
}

// routePart11CasePart1Part1Case3Part1Case, part 2: This file's own mechanism: pick this search's box margin.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void routePart11CasePart1Part1Case3Part1CasePart2(T0 &box, T1 &nets, T2 &deltaBest, T3 &slowBest, T4 &round, T5 &marginSum, T6 &marginCount, T7 &atCap, T8 &rn) {
  if (deltaBest) { // before the margin, the route, anything
    slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
  }

  // This file's own mechanism: pick this search's box margin.
  assignBoxMarginForSearch(box, round, rn);
  if (rn.boxMargin >= 1) {
    marginSum += rn.boxMargin;
    ++marginCount;
    if (rn.boxMargin >= box.cap) {
      ++atCap;
    }
  }
}

// routePart11CasePart1Part1Case3Part1Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void routePart11CasePart1Part1Case3Part1CasePart3(T0 &epsilon, T1 &useMSMV, T2 &g, T3 &prices, T4 &usage, T5 &lp, T6 &region, T7 &rn) {
  if (useMSMV) {
    routeNetSlowMSMV(g, prices, usage, lp, region, epsilon, rn);
  } else {
    routeNetSlow(g, prices, usage, lp, region, epsilon, rn);
  }
}

// routePart11CasePart1Part1Case3Part1Case, part 4: This file's own mechanism: a net still overflowed after this
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void routePart11CasePart1Part1Case3Part1CasePart4(T0 &box, T1 &accept, T2 &g, T3 &usage, T4 &accepted, T5 &rejected, T6 &keptWorse, T7 &rn, T8 &oldCharges, T9 &oldSegs, T10 &localBefore, T11 &localAfter) {
  if (revertReroute(accept, localBefore, localAfter)) {
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    rn.charges = oldCharges;
    rn.segs = oldSegs;
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, usage, c);
    }
    ++rejected;
  } else {
    ++accepted;
    if (localAfter > localBefore) {
      ++keptWorse; // only possible under kKeep
    }
  }

  // This file's own mechanism: a net still overflowed after this
  // round's supervised reroute (whether its new route was kept or
  // reverted) gets a wider box next round, up to the cap. Judged
  // against the live usage at this point in the round, the same state
  // the accept/reject decision above just used.
  if (box.mode == BoxMode::PerNet) {
    growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
  }
}

// routePart11CasePart1Part1Case3Part1Case: the body of a loop of routePart11CasePart1Part1Case3Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20> void routePart11CasePart1Part1Case3Part1Case(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap, T20 &rn) {
  if (rn.giant) {
    return;
  }
  routePart11CasePart1Part1Case3Part1CasePart1(g, usage, nets, deltaBest, slowBest, rn);
  if (!rn.escalated) {
    return; // fast tier already has this net legal; leave it alone
  }
  if (round > 0 && !netOverflowed(g, usage, rn)) {
    return; // already resolved by an earlier round's accepted move
  }
  routePart11CasePart1Part1Case3Part1CasePart2(box, nets, deltaBest, slowBest, round, marginSum, marginCount, atCap, rn);
  if (slowPieces && useMSMV) {
    PieceStats ps =
        rerouteNetPieces(g, usage, prices, lp, region, rn, rn.boxMargin >= 1 ? rn.boxMargin : 6, accept, nullptr);
    if (ps.ok) {
      accepted += ps.pieces - ps.reverted;
      rejected += ps.reverted;
      if (box.mode == BoxMode::PerNet) {
        growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
      }
      return;
    }
  }
  std::vector<ChargeRecord> oldCharges = rn.charges;
  std::vector<Seg> oldSegs = rn.segs;
  long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
  routePart11CasePart1Part1Case3Part1CasePart3(epsilon, useMSMV, g, prices, usage, lp, region, rn);
  long long localAfter = overflowOverUnion(g, usage, oldCharges, rn.charges);
  routePart11CasePart1Part1Case3Part1CasePart4(box, accept, g, usage, accepted, rejected, keptWorse, rn, oldCharges, oldSegs, localBefore, localAfter);
}

// routePart11CasePart1Part1Case3, part 1: This file's own mechanism: pick this search's box margin.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void routePart11CasePart1Part1Case3Part1(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap) {
  for (RoutedNet &rn : nets) {
    routePart11CasePart1Part1Case3Part1Case(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, rn);
  }
}

// routePart11CasePart1Part1Case3: the body of a branch of routePart11CasePart1Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void routePart11CasePart1Part1Case3(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap) {
  routePart11CasePart1Part1Case3Part1(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap);
}

// routePart11CasePart1, part 1: the per-net body of pd37route's loop from its overflow check on,
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void routePart11CasePart1Part1(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &quotaOn, T14 &round, T15 &accepted, T16 &rejected, T17 &keptWorse, T18 &marginSum, T19 &marginCount, T20 &atCap, T21 &deferredCount, T22 &tDag, T23 &tDeferred, T24 &sbr) {
  if (gSlowBatch > 0) {
    routePart11CasePart1Part1Case(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, nets, deltaBest, slowBest, quotaOn, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, tDag, sbr);
  } else if (gSlowDag) {
    routePart11CasePart1Part1Case2(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred);
  } else {
    routePart11CasePart1Part1Case3(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap);
  }
}

template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void routePart11CasePart1(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &quotaOn, T14 &round, T15 &accepted, T16 &rejected, T17 &keptWorse, T18 &marginSum, T19 &marginCount, T20 &atCap, T21 &deferredCount, T22 &tDag, T23 &tDeferred, T24 &sbr) {
  routePart11CasePart1Part1(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, quotaOn, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, sbr);
}

// routePart11Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void routePart11CasePart2(T0 &histStep, T1 &histMode, T2 &histFactor, T3 &streakThreshold, T4 &scaleByOverflow, T5 &relaxEnabled, T6 &ratioExponent, T7 &exponentEscalation, T8 &g, T9 &prices, T10 &usage) {
  updateHistory(g, prices, usage, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
  advancePresentDemand(prices, usage);
}

// routePart11Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void routePart11CasePart3(T0 &accept, T1 &g, T2 &rep, T3 &prices, T4 &usage, T5 &trace, T6 &nets, T7 &slowCut, T8 &round, T9 &accepted, T10 &rejected, T11 &keptWorse, T12 &popsRound0, T13 &marginSum, T14 &marginCount, T15 &atCap, T16 &deferredCount, T17 &tDag, T18 &tDeferred, T19 &tRound0, T20 &sbr, T21 &overflow) {
  rep.roundsRun += 1;
  grprof::event("slow round", round); // Part 126: Instruments marker
  if (gSlowHistory) {                 // pd38route: test hook (Part 122)
    gSlowHistory->push_back({overflow, accepted, rejected, routeHashOf(nets)});
  }
  gFrames.frame2D(g, usage, "slow tier", // pd38route: video trace
                  "round " + std::to_string(round) + ": " + std::to_string(accepted) + " reroutes kept");
  if (trace) {
    std::cerr << "slow round " << round << " overflow " << overflow << " (accepted "
              << accepted << ", rejected " << rejected;
    if (accept == AcceptMode::kKeep) {
      std::cerr << ", kept-worse " << keptWorse;
    }
    std::cerr << ")";
    if (marginCount > 0) {
      std::cerr << " box margin mean " << (marginSum / marginCount) << ", at cap "
                << atCap << " of " << marginCount;
    }
    std::cerr << ", pops " << gSearchPops - popsRound0 // pd38route: committed searches' expansions
              << ", round " << std::chrono::duration<double>(std::chrono::steady_clock::now() - tRound0).count()
              << " s";
    if (gSlowBatch > 0) { // pd38route
      std::cerr << ", pops incl. carried " << sbr.popsAll;
    }
    if (gSlowBatch > 0) { // pd38route
      std::cerr << ", batches " << sbr.batches << ": committed " << sbr.committed << ", unchanged "
                << sbr.unchanged << ", carried " << sbr.carried << "; " << tDag << " s (search " << sbr.searchS
                << ", commit " << sbr.commitS << ", sync " << sbr.syncS << "; task sum " << sbr.taskS
                << ", batches' longest tasks " << sbr.longestS << ", longest " << sbr.topS << ")";
    } else if (gSlowDag) { // pd38route
      std::cerr << ", " << deferredCount << " deferred; graph " << tDag << " s, deferred " << tDeferred
                << " s, round "
                << std::chrono::duration<double>(std::chrono::steady_clock::now() - tRound0).count() << " s";
    }
    if (prices.model == CostModel::kPresentDemand) {
      std::cerr << " (pd next iter " << prices.pdIter << ", wl " << pdWl(prices) << ")";
    }
    if (slowCut.on() && gSlowCut.full) { // Part 173
      std::cerr << " (against the cut " << totalOverflow(g, usage) << ")";
    }
    std::cerr << "\n";
  }
}

// routePart11Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart4(T0 &rep, T1 &nets, T2 &deltaBest, T3 &slowBest, T4 &roundsSinceImprovement, T5 &overflow) {
  if (overflow < rep.bestOverflow) {
    rep.bestOverflow = overflow;
    if (deltaBest) {
      slowBest.mark();
    } else {
      rep.nets = nets;
    }
    roundsSinceImprovement = 0;
  } else {
    ++roundsSinceImprovement;
  }
}

// routePart11CaseStep: one statement of routePart11Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> std::optional<bool> routePart11CaseStep(T0 &d, T1 &g, T2 &rep, T3 &usage, T4 &trace, T5 &nets, T6 &deltaBest, T7 &slowBest, T8 &reclaimedAtStop, T9 &slowReclaims, T10 &slowCut, T11 &round, T12 &stopNow, T13 &reclaimNow) {
if (reclaimNow) {
  if (stopNow) {
    reclaimedAtStop = true;
  }
  if (deltaBest) {
    slowBest.saveAll(nets); // reclaim may change any net
  }
  ReclaimReport rr = reclaimDetours(d, nets, gSlowReclaim.settings);
  usage = usageFromCharges(g, nets);
  slowCut.reapply(usage); // Part 173
  rep.bestOverflow = std::numeric_limits<long long>::max(); // post-reclaim states are what counts
  ++slowReclaims;
  if (trace) {
    std::cerr << "slow-tier reclaim after round " << round << ": " << rr.kept << " of " << rr.candidates
              << " kept (" << rr.avoided << " skipped near overflow), 2D wire " << rr.wireBefore << " -> "
              << rr.wireAfter << ", 2D overflow " << rr.overflowBefore << " -> " << rr.overflowAfter << "\n";
  }
  return std::optional<bool>(false);
}
  return std::nullopt;
}

// routePart11Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void routePart11CasePart5(T0 &g, T1 &prices, T2 &usage, T3 &trace, T4 &slowCut, T5 &slowOverStep, T6 &quotaStep, T7 &round, T8 &overflow) {
  slowCut.step(g, usage, prices, round, overflow, trace); // Part 173
  slowOverStep(round + 1, overflow);                      // Part 186
  quotaStep(round + 1, overflow);                         // Part 195
}

// routePart11Case: the body of a loop of routePart11.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34> bool routePart11Case(T0 &d, T1 &maxSlowRounds, T2 &epsilon, T3 &histStep, T4 &histMode, T5 &histFactor, T6 &streakThreshold, T7 &scaleByOverflow, T8 &relaxEnabled, T9 &ratioExponent, T10 &exponentEscalation, T11 &useMSMV, T12 &box, T13 &accept, T14 &slowPieces, T15 &stopAt, T16 &g, T17 &rep, T18 &prices, T19 &usage, T20 &lp, T21 &region, T22 &trace, T23 &nets, T24 &deltaBest, T25 &slowBest, T26 &roundsSinceImprovement, T27 &reclaimedAtStop, T28 &slowReclaims, T29 &slowBestAfter, T30 &slowCut, T31 &slowOverStep, T32 &quotaOn, T33 &quotaStep, T34 &round) {
  int accepted = 0, rejected = 0, keptWorse = 0;
  const long long popsRound0 = gSearchPops; // pd38route: trace
  long long marginSum = 0;
  int marginCount = 0, atCap = 0;
  int deferredCount = 0;
  double tDag = 0, tDeferred = 0; // pd38route: trace only
  const auto tRound0 = std::chrono::steady_clock::now();
  SlowBatchReport sbr; // pd38route: PD38ROUTE_SLOW_BATCH
  routePart11CasePart1(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, quotaOn, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, sbr);
  routePart11CasePart2(histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, g, prices, usage);
  long long overflow = slowCut.realOverflow(g, usage); // Part 173: real capacity, cut or not
  routePart11CasePart3(accept, g, rep, prices, usage, trace, nets, slowCut, round, accepted, rejected, keptWorse, popsRound0, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, tRound0, sbr, overflow);
  routePart11CasePart4(rep, nets, deltaBest, slowBest, roundsSinceImprovement, overflow);
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    return true;
  }
  if (accept == AcceptMode::kRevert && (accepted == 0 || roundsSinceImprovement >= kSlowPatience)) {
    rep.stalled = true;
    return true;
  }
  bool stopNow = stopAt >= 0 && overflow <= stopAt;
  bool reclaimNow = round + 1 < maxSlowRounds &&
                    ((stopNow && gSlowReclaim.atStop && !reclaimedAtStop) ||
                     (gSlowReclaim.every > 0 && (round + 1) % gSlowReclaim.every == 0 && !stopNow));
  if (auto optPart = routePart11CaseStep(d, g, rep, usage, trace, nets, deltaBest, slowBest, reclaimedAtStop, slowReclaims, slowCut, round, stopNow, reclaimNow)) {
    return std::move(*optPart);
  }
  if (stopNow) {
    if (trace) {
      std::cerr << "slow tier stopped: 2D overflow " << overflow << " <= PD9ROUTE_STOP_AT " << stopAt << "\n";
    }
    return true;
  }
  if (gSlowPlateau.window > 0) { // Part 148
    slowBestAfter.push_back(rep.bestOverflow);
    if (plateauReached(slowBestAfter, gSlowPlateau.window, gSlowPlateau.gain, gSlowPlateau.floor)) {
      rep.slowPlateaued = true;
      if (trace) {
        std::cerr << "slow tier stopped: best " << rep.bestOverflow << " fell less than " << 100 * gSlowPlateau.gain
                  << "% over the last " << gSlowPlateau.window << " rounds (PD39ROUTE_SLOW_PLATEAU), after round "
                  << round << "\n";
      }
      return true;
    }
  }
  routePart11CasePart5(g, prices, usage, trace, slowCut, slowOverStep, quotaStep, round, overflow);
  return false;
}

// route, part 11: This file's own mechanism: search-box margin bookkeeping for trace.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33> void routePart11(T0 &d, T1 &maxSlowRounds, T2 &epsilon, T3 &histStep, T4 &histMode, T5 &histFactor, T6 &streakThreshold, T7 &scaleByOverflow, T8 &relaxEnabled, T9 &ratioExponent, T10 &exponentEscalation, T11 &useMSMV, T12 &box, T13 &accept, T14 &slowPieces, T15 &stopAt, T16 &g, T17 &rep, T18 &prices, T19 &usage, T20 &lp, T21 &region, T22 &trace, T23 &nets, T24 &deltaBest, T25 &slowBest, T26 &roundsSinceImprovement, T27 &reclaimedAtStop, T28 &slowReclaims, T29 &slowBestAfter, T30 &slowCut, T31 &slowOverStep, T32 &quotaOn, T33 &quotaStep) {
  for (int round = 0; round < maxSlowRounds; ++round) {
    if (routePart11Case(d, maxSlowRounds, epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, useMSMV, box, accept, slowPieces, stopAt, g, rep, prices, usage, lp, region, trace, nets, deltaBest, slowBest, roundsSinceImprovement, reclaimedAtStop, slowReclaims, slowBestAfter, slowCut, slowOverStep, quotaOn, quotaStep, round)) {
      break;
    }
  }
}

// route, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart12(T0 &rep, T1 &nets, T2 &deltaBest, T3 &slowBest, T4 &slowReclaims, T5 &slowCut) {
  rep.slowCutRound = slowCut.startRound();
  if (deltaBest) { // the best state, from the delta
    slowBest.restore(nets);
    rep.nets = std::move(nets);
  }
  rep.slowReclaims = slowReclaims;
  rep.escalatedCount = 0;
  for (const RoutedNet &rn : rep.nets) {
    if (rn.escalated) {
      ++rep.escalatedCount;
    }
  }
}

RunReport route(const Design &d, int maxFastRounds, int maxSlowRounds, double epsilon,
                 double histStep, HistMode histMode, double histFactor,
                 int streakThreshold = 1, bool scaleByOverflow = false,
                 bool relaxEnabled = true, double ratioExponent = 1.0,
                 double exponentEscalation = 0.0, bool useMSMV = true,
                 bool useSteinerize = true, bool useExactSteiner = true,
                 int maxExactPins = 8, BoxGrowth box = BoxGrowth{},
                 CostSettings cost = CostSettings{},
                 AcceptMode accept = AcceptMode::kRevert, bool slowPieces = false,
                 long long stopAt = -1, const PatternStageSettings *pattern = nullptr) {
  const RoutingGrid &g = d.grid;
  RunReport rep;
  Prices prices(g);
  Usage usage(g);
  routePart1(cost, prices, usage);
  LayerPlan lp(g);
  SearchRegion region;
  bool trace = settings::get("VROUTE_TRACE") != nullptr;
  std::vector<RoutedNet> nets;
  routePart2(d, nets);
  auto t0trees = std::chrono::steady_clock::now();
  routePart3(useSteinerize, useExactSteiner, maxExactPins, nets, t0trees);
  const bool rtrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr; // pd37route
  auto g0 = std::chrono::steady_clock::now();
  routePart4(g, usage, lp, nets, rtrace, g0);
  const char *giantFastTierV = settings::get("NV3ROUTE_GIANT_FAST_TIER"); // read once (Part 215, review F5)
  bool giantFastTier = giantFastTierV == nullptr || std::string(giantFastTierV) != "0";
  const bool patternOn = pattern && pattern->enabled;
  const bool deltaBest = patternOn;
  NetDelta slowBest;
  routePart5(maxFastRounds, pattern, g, rep, prices, usage, trace, nets, patternOn);
  int roundsSinceImprovement = 0;
  if (auto optPart = routeStep(maxFastRounds, epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, g, rep, prices, usage, lp, trace, nets, giantFastTier, roundsSinceImprovement)) {
    return std::move(*optPart);
  }
  routePart6(epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, g, rep, prices, usage, lp, nets, patternOn, deltaBest);
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    if (deltaBest) {
      rep.nets = std::move(nets);
    }
    return rep;
  }
  routePart7(g, usage, nets, deltaBest, slowBest);
  int initialEscalated = 0;
  routePart8(trace, nets, roundsSinceImprovement, initialEscalated);
  bool reclaimedAtStop = false; // pd18route
  int slowReclaims = 0;         // pd18route
  std::vector<long long> slowBestAfter; // Part 148: the best after each slow round
  SlowCut slowCut;                      // Part 173
  auto slowOverStep = [&](int next, long long overflow) { return routeLambdaSlowOverStep(rep, prices, trace, next, overflow); };
  routePart9(g, usage, slowCut, slowOverStep);
  bool quotaOn = false;
  auto quotaStep = [&](int next, long long overflow) { return routeLambdaQuotaStep(trace, quotaOn, next, overflow); };
  routePart10(g, usage, slowCut, quotaStep);
  routePart11(d, maxSlowRounds, epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, useMSMV, box, accept, slowPieces, stopAt, g, rep, prices, usage, lp, region, trace, nets, deltaBest, slowBest, roundsSinceImprovement, reclaimedAtStop, slowReclaims, slowBestAfter, slowCut, slowOverStep, quotaOn, quotaStep);
  routePart12(rep, nets, deltaBest, slowBest, slowReclaims, slowCut);
  return rep;
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: layer assignment. See the file header for
// the full derivation. Maps the already-converged 2D topology onto real
// layers (RealLayerPlan/RealUsage/assignSegmentLayer -- greedy, capacity-
// aware, via-cost-blind), then physically stitches any resulting layer
// mismatches together with real vias (a separate, unoptimized pass).
// ---------------------------------------------------------------------------

// The real per-layer analogue of this file's own (inherited) 2D-collapsed
// LayerPlan, which discards all real per-layer information. Built exactly
// the way the pre-collapse routers built theirs (vroute.cpp/mroute.cpp's
// own LayerPlan): a real layer is a horizontal candidate if hCapLayer[l]>0,
// a vertical candidate if vCapLayer[l]>0 -- CLAUDE.md's "preferred
// direction is expressed as zero capacity in the other direction" made
// concrete. The empty-fallback branches reproduce the same degenerate-case
// handling (route either direction on any layer) when a whole design
// declares zero capacity in one direction on every layer.
struct RealLayerPlan {
  std::vector<int> hLayers, vLayers;
  explicit RealLayerPlan(const RoutingGrid &g) {
    for (int l = 0; l < g.nLayers; ++l) {
      if (g.hCapLayer[l] > 0) {
        hLayers.push_back(l);
      }
      if (g.vCapLayer[l] > 0) {
        vLayers.push_back(l);
      }
    }
    if (hLayers.empty()) {
      for (int l = 0; l < g.nLayers; ++l) {
        hLayers.push_back(l);
      }
    }
    if (vLayers.empty()) {
      for (int l = 0; l < g.nLayers; ++l) {
        vLayers.push_back(l);
      }
    }
  }
};

// Fresh, independent per-real-layer usage tracking -- this file's own
// Usage/Prices are sized only for the synthetic 2D grid (h2dCount/
// v2dCount) and cannot represent real per-layer state at all.
// pd35route (memory): 4-byte counters (were 8): a layer edge's usage is a
// few thousand at most; checkIndexWidth guards the index range.
struct RealUsage {
  std::vector<int32_t> h, v;
  explicit RealUsage(const RoutingGrid &g) : h(g.hCount(), 0), v(g.vCount(), 0) {}
};

// ---------------------------------------------------------------------------
// This file's own new mechanism: a joint via-cost/capacity-aware tree DP,
// replacing fr5route's independent-per-segment-then-stitch approach. See
// the file header for the full derivation. Via capacity model adapted
// directly from mroute.cpp (mroute.cpp:173-202), the only existing
// via-capacity precedent in this project.
// ---------------------------------------------------------------------------

// Via sites, per adjacent real layer pair (l, l+1), indexed by the lower
// layer: nLayers-1 planes of nx*ny tiles each.
size_t viaIndex(const RoutingGrid &g, int x, int y, int lowerLayer) {
  return (static_cast<size_t>(lowerLayer) * g.ny + y) * g.nx + x;
}
size_t viaCount(const RoutingGrid &g) {
  return static_cast<size_t>(std::max(g.nLayers - 1, 0)) * g.ny * g.nx;
}

// The .gr format has no via capacity field -- derived from "via spacing"
// instead, the same 1D cross-section approximation the format already
// uses for wire capacity. Uniform across every (x,y) for a given layer
// pair (spacing and tile size are grid-wide constants), so one value per
// layer pair, not a dense per-tile array; only usage varies by tile.
std::vector<int> viaCapacityPerLayerPair(const RoutingGrid &g) {
  std::vector<int> cap;
  for (int l = 0; l + 1 < g.nLayers; ++l) {
    long long spacing = std::max(g.viaSpacing[l], g.viaSpacing[l + 1]);
    long long dim = std::min(g.tileW, g.tileH);
    cap.push_back(spacing > 0 ? static_cast<int>(std::max(1LL, dim / spacing))
                               : std::numeric_limits<int>::max() / 4);
  }
  return cap;
}

// Real per-via-site usage, count-based (a flat +1 per crossing, matching
// mroute.cpp's own convention -- via capacity is about physical site
// count, not net width, unlike wire capacity).
struct RealViaUsage {
  std::vector<int32_t> usage; // pd35route: 4-byte (was 8)
  explicit RealViaUsage(const RoutingGrid &g) : usage(viaCount(g), 0) {
    // Part 215 (review F5): charge logs keep via indices in 32 bits (rvuIdx); a grid with more via sites stops here
    if (usage.size() > std::numeric_limits<uint32_t>::max()) {
      fail("design too large: more than 2^32 via sites (charge logs keep via indices in 32 bits)");
    }
  }
};

// ---------------------------------------------------------------------------
// This file's own new mechanism: per-net charge logs, so a net's committed
// layer assignment (both the wire usage its chosen layers charged and the
// via usage its chosen stacks charged) can be undone and redone exactly,
// cheaply, without a geometry re-walk -- the missing piece every `fr`
// generation through fr7route lacked, since assignLayers wrote directly
// into ru.usage/rvu.usage with no record of which indices were touched.
// Mirrors kroute.cpp's own ChargeRecord/undoCharge (kroute.cpp:798-ish/
// 520-528), ported: kroute logs one record per charged wire-edge run,
// this logs one entry per charged array index (ru.h/ru.v index plus the
// exact amount added, since wire charges are width-dependent, not a flat
// +1; rvu.usage entries are always a flat +1 so a bare index suffices).
// ---------------------------------------------------------------------------
// pd35route (memory): 8-byte charge entries (were 16) and 4-byte via
// indices (were 8); every layer-edge and via-site index fits 32 bits on any
// grid checkIndexWidth accepts.
struct ChargeEntry {
  uint32_t idx;
  int32_t amount;
};
struct NetCharge {
  std::vector<ChargeEntry> ruH, ruV;
  std::vector<uint32_t> rvuIdx;
};

// Fails loudly on a grid whose layer-edge or via-site count does not fit
// the 32-bit indices above.
void checkIndexWidth(const RoutingGrid &g) {
  const size_t lim = std::numeric_limits<uint32_t>::max();
  if (g.hCount() >= lim || g.vCount() >= lim || viaCount(g) >= lim) {
    fail("grid too large for 32-bit layer-edge indices");
  }
}

// Part 264: layer assignment's and the 3D pattern pass's dynamic programs keep a via stack's covered layers as a
// 64-bit mask, so a design may have at most 64 layers (ISPD 2008 and 2024 designs have 6 to 10).
constexpr int kMaxLayers = 64;
void checkLayerCount(const RoutingGrid &g) {
  if (g.nLayers > kMaxLayers) {
    fail("the design has " + std::to_string(g.nLayers) + " layers; this router handles at most " +
         std::to_string(kMaxLayers));
  }
}

void undoCharge(RealUsage &ru, RealViaUsage &rvu, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    ru.h[e.idx] -= e.amount;
  }
  for (const ChargeEntry &e : c.ruV) {
    ru.v[e.idx] -= e.amount;
  }
  for (size_t idx : c.rvuIdx) {
    rvu.usage[idx] -= 1;
  }
}

// pd33route: ISPD 2024 via demand (PD33ROUTE_VIA_DEMAND=1, the 2024 path
// only; HISTORY_COST_SWEEP.md Part 103). The contest evaluator charges a
// via between layers z and z+1 at GCell (x, y), for z >= 1, half a track
// on each of the two layer-z GCells beside (x, y) along z's direction (a
// full track on the one inside at the grid edge) -- unless the net has a
// layer-z wire covering (x, y), endpoints included; each (x, y, z) at most
// once per net. In toDesign's units (half tracks; GCell (x, y) on a
// horizontal layer is edge (x,y)-(x+1,y)) that is 1 unit on each of the two
// layer-z edges at tile (x, y), 2 on the one at the grid edge. Charged into
// RealUsage with the net's wires, so layer assignment's overflow, its
// reroute choice and its best-round rule all see it.
struct ViaDemandModel {
  bool on = false;
  std::vector<int> dir; // per layer: 0 horizontal, 1 vertical, -1 none
};
ViaDemandModel gViaDemand;
