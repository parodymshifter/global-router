// pd39_core10.h -- part 10 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 9161-9984 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// runSlowBatchedPart4Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart2(T0 &order, T1 &B, T2 &needs, T3 &needK, T4 &br, T5 &stamp, T6 &nextFresh, T7 &pending, T8 &searches) {
  if (needK > 0) {
    for (size_t pos : pending) {
      searches += (*needs)(order[pos]) ? 1 : 0;
    }
  }
  while (nextFresh < order.size() && (pending.size() < B || (needK > 0 && searches < needK))) {
    if (needK > 0) {
      searches += (*needs)(order[nextFresh]) ? 1 : 0;
    }
    pending.push_back(nextFresh++);
  }
  ++br.batches;
  ++stamp;
}

// runSlowBatchedPart4Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void runSlowBatchedPart4CasePart3(T0 &weight, T1 &pending, T2 &n, T3 &take) {
  for (size_t k = 0; k < n; ++k) {
    take[k] = k;
  }
  if (weight) {
    std::stable_sort(take.begin(), take.end(),
                     [&](size_t a, size_t b) { return (*weight)[pending[a]] > (*weight)[pending[b]]; });
  }
}

// runSlowBatchedPart4CaseLambdaWork: the body of the helper work of runSlowBatchedPart4Case.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> auto runSlowBatchedPart4CaseLambdaWork(T0 &g, T1 &nets, T2 &order, T3 &task, T4 &rep, T5 &regs, T6 &pendingSync, T7 &applySync, T8 &pending, T9 &n, T10 &res, T11 &o, T12 &pops, T13 &dur, T14 &take, T15 &next, int t) {
  Usage &u = *rep[t];
  applySync(t, pendingSync); // Part 164
  for (;;) {
    size_t kk = next.fetch_add(1);
    if (kk >= n) {
      break;
    }
    size_t k = take[kk];
    size_t i = order[pending[k]];
    const auto tT0 = std::chrono::steady_clock::now();
    RoutedNet tmp = nets[i];
    long long p0 = gSearchPops;
    gLiveOverride = &u;
    task(u, regs[t], tmp, o[k]);
    gLiveOverride = nullptr;
    pops[k] = gSearchPops - p0;
    gSearchPops = p0;
    for (const ChargeRecord &c : tmp.charges) {
      undoCharge(g, u, c);
    }
    for (const ChargeRecord &c : nets[i].charges) {
      addCharge2D(g, u, c);
    }
    res[k] = std::move(tmp);
    dur[k] = std::chrono::duration<double>(std::chrono::steady_clock::now() - tT0).count();
  }
}

// runSlowBatchedPart4Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void runSlowBatchedPart4CasePart4(T0 &T, T1 &pendingSync, T2 &work) {
  runOnThreads(T, [&](size_t t) { work(static_cast<int>(t)); }); // pd39route: the pool, not new threads
  pendingSync.clear();
}

// runSlowBatchedPart4Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runSlowBatchedPart4CasePart5(T0 &br, T1 &pops, T2 &dur, T3 &tS0, T4 &tC0) {
  br.searchS += std::chrono::duration<double>(tC0 - tS0).count();
  {
    double mx = 0;
    for (long long pp : pops) {
      br.popsAll += pp;
    }
    for (double d : dur) {
      br.taskS += d;
      mx = std::max(mx, d);
    }
    br.longestS += mx;
    br.topS = std::max(br.topS, mx);
  }
}

// runSlowBatchedPart4CasePart6CaseStep: one statement of runSlowBatchedPart4CasePart6Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> bool runSlowBatchedPart4CasePart6CaseStep(T0 &g, T1 &readBox, T2 &br, T3 &dirtyTile, T4 &stamp, T5 &carried, T6 &outcome, T7 &k, T8 &pos, T9 &i) {
if (readBox) { // Part 160: the box rule, before anything is kept (an unchanged result is stale too)
  const NetBox &b = (*readBox)[pos];
  bool touched = false;
  for (int y = b.y0; y <= b.y1 && !touched; ++y) {
    for (int x = b.x0; x <= b.x1 && !touched; ++x) {
      touched = dirtyTile[static_cast<size_t>(y) * g.nx + x] == stamp;
    }
  }
  if (touched) {
    outcome[k] = 'x';
    carried.push_back(pos);
    ++br.carried;
    if (gRecordCarried) {
      br.carriedNets.push_back(i);
    }
    return true;
  }
}
  return false;
}

// runSlowBatchedPart4CasePart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2> void runSlowBatchedPart4CasePart6CasePart1(T0 &g, T1 &live, T2 &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, live, c);
  }
}

// runSlowBatchedPart4CasePart6Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart6CasePart2(T0 &g, T1 &live, T2 &dirtyH, T3 &dirtyV, T4 &stamp, T5 &res, T6 &passD, T7 &k, T8 &conflict) {
  for (const ChargeRecord &c : res[k].charges) {
    if (!gSlowConflict) {
      break;
    }
    if (c.horizontal) {
      for (int x = c.a; x < c.b && !conflict; ++x) {
        size_t e = g.hIndex(x, c.cross, c.layer);
        conflict = dirtyH[e] == stamp && live.h[e] + c.amount > live.capH[e] &&
                   live.h[e] - passD(true, e) + c.amount <= live.capH[e];
      }
    } else {
      for (int y = c.a; y < c.b && !conflict; ++y) {
        size_t e = g.vIndex(c.cross, y, c.layer);
        conflict = dirtyV[e] == stamp && live.v[e] + c.amount > live.capV[e] &&
                   live.v[e] - passD(false, e) + c.amount <= live.capV[e];
      }
    }
    if (conflict) {
      break;
    }
  }
}

// runSlowBatchedPart4CasePart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void runSlowBatchedPart4CasePart6CasePart3(T0 &g, T1 &live, T2 &outs, T3 &save, T4 &br, T5 &res, T6 &o, T7 &pops, T8 &k, T9 &pos, T10 &i, T11 &rn, T12 &dl) {
  dl.oldC = rn.charges;
  for (const ChargeRecord &c : res[k].charges) {
    addCharge2D(g, live, c);
  }
  save(i);
  rn = std::move(res[k]);
  outs[pos] = o[k];
  gSearchPops += pops[k];
  ++br.committed;
  dl.newC = rn.charges;
}

// runSlowBatchedPart4CasePart6CaseLambdaBump: the body of the helper bump of runSlowBatchedPart4CasePart6Case.
template <class T0, class T1, class T2, class T3, class T4, class T5> auto runSlowBatchedPart4CasePart6CaseLambdaBump(T0 &g, T1 &dStampH, T2 &dStampV, T3 &passDH, T4 &passDV, T5 &stamp, const ChargeRecord &c, int sign) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      size_t e = g.hIndex(x, c.cross, c.layer);
      if (dStampH[e] != stamp) {
        dStampH[e] = stamp;
        passDH[e] = 0;
      }
      passDH[e] += sign * c.amount;
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      size_t e = g.vIndex(c.cross, y, c.layer);
      if (dStampV[e] != stamp) {
        dStampV[e] = stamp;
        passDV[e] = 0;
      }
      passDV[e] += sign * c.amount;
    }
  }
}

// runSlowBatchedPart4CasePart6Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart6CasePart4(T0 &g, T1 &readBox, T2 &dirtyTile, T3 &dirtyH, T4 &dirtyV, T5 &stamp, T6 &deltas, T7 &dl, T8 &bump) {
  if (readBox) { // Part 160: every tile of the old and the new route
    for (const std::vector<ChargeRecord> *cs : {&dl.oldC, &dl.newC}) {
      for (const ChargeRecord &c : *cs) {
        for (int t = c.a; t <= c.b; ++t) {
          dirtyTile[static_cast<size_t>(c.horizontal ? c.cross : t) * g.nx + (c.horizontal ? t : c.cross)] = stamp;
        }
      }
    }
  }
  for (const ChargeRecord &c : dl.oldC) {
    bump(c, -1);
  }
  for (const ChargeRecord &c : dl.newC) {
    bump(c, +1);
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        dirtyH[g.hIndex(x, c.cross, c.layer)] = stamp;
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        dirtyV[g.vIndex(c.cross, y, c.layer)] = stamp;
      }
    }
  }
  deltas.push_back(std::move(dl));
}

// runSlowBatchedPart4CasePart6Case: the body of a loop of runSlowBatchedPart4CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void runSlowBatchedPart4CasePart6Case(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &outs, T5 &save, T6 &readBox, T7 &br, T8 &dirtyTile, T9 &dirtyH, T10 &dirtyV, T11 &dStampH, T12 &dStampV, T13 &passDH, T14 &passDV, T15 &stamp, T16 &carried, T17 &pending, T18 &res, T19 &o, T20 &pops, T21 &deltas, T22 &outcome, T23 &passD, T24 &k) {
  size_t pos = pending[k], i = order[pos];
  RoutedNet &rn = nets[i];
  if (runSlowBatchedPart4CasePart6CaseStep(g, readBox, br, dirtyTile, stamp, carried, outcome, k, pos, i)) {
    return;
  }
  if (sameCharges2D(rn.charges, res[k].charges)) {
    save(i);
    rn = std::move(res[k]);
    outs[pos] = o[k];
    gSearchPops += pops[k];
    ++br.unchanged;
    outcome[k] = 'u';
    return;
  }
  runSlowBatchedPart4CasePart6CasePart1(g, live, rn);
  bool conflict = false;
  runSlowBatchedPart4CasePart6CasePart2(g, live, dirtyH, dirtyV, stamp, res, passD, k, conflict);
  if (conflict) {
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, live, c);
    }
    outcome[k] = 'x';
    carried.push_back(pos);
    ++br.carried;
    if (gRecordCarried) {
      br.carriedNets.push_back(i);
    }
    return;
  }
  RunSlowBatchedDelta dl;
  runSlowBatchedPart4CasePart6CasePart3(g, live, outs, save, br, res, o, pops, k, pos, i, rn, dl);
  auto bump = [&](const ChargeRecord &c, int sign) { return runSlowBatchedPart4CasePart6CaseLambdaBump(g, dStampH, dStampV, passDH, passDV, stamp, c, sign); };
  runSlowBatchedPart4CasePart6CasePart4(g, readBox, dirtyTile, dirtyH, dirtyV, stamp, deltas, dl, bump);
}

// runSlowBatchedPart4Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void runSlowBatchedPart4CasePart6(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &outs, T5 &save, T6 &readBox, T7 &br, T8 &dirtyTile, T9 &dirtyH, T10 &dirtyV, T11 &dStampH, T12 &dStampV, T13 &passDH, T14 &passDV, T15 &stamp, T16 &carried, T17 &pending, T18 &n, T19 &res, T20 &o, T21 &pops, T22 &deltas, T23 &outcome, T24 &passD) {
  for (size_t k = 0; k < n; ++k) {
    runSlowBatchedPart4CasePart6Case(g, nets, order, live, outs, save, readBox, br, dirtyTile, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, carried, pending, res, o, pops, deltas, outcome, passD, k);
  }
}

// runSlowBatchedPart4Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart7(T0 &br, T1 &carried, T2 &n, T3 &pops, T4 &dur, T5 &take, T6 &tS0, T7 &tC0, T8 &outcome) {
  if (!carried.empty() && carried.size() == n) {
    fail("pd38route: a slow batch committed nothing (its first changed net cannot conflict)");
  }
  if (gSlowTaskDump && gSlowTaskRound >= 0 && gSlowTaskRound % gSlowTaskEvery == 0) { // Part 192 trace
    std::fprintf(gSlowTaskDump, "B %d %lld %zu %.6f", gSlowTaskRound, br.batches - 1, n,
                 std::chrono::duration<double>(tC0 - tS0).count());
    for (size_t kk = 0; kk < n; ++kk) {
      const size_t k = take[kk];
      std::fprintf(gSlowTaskDump, " %.0f:%lld:%c", dur[k] * 1e6, pops[k], outcome[k]);
    }
    std::fputc('\n', gSlowTaskDump);
  }
}

// runSlowBatchedPart4Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart8(T0 &live, T1 &br, T2 &T, T3 &rep, T4 &pendingSync, T5 &applySync, T6 &tC0, T7 &deltas, T8 &tY0) {
  br.commitS += std::chrono::duration<double>(tY0 - tC0).count();
  if (gSlowBatchCheck) { // self-test: sync now and check every replica against the live state
    for (int t = 0; t < T; ++t) {
      applySync(t, deltas);
    }
    for (int t = 0; t < T; ++t) {
      if (rep[t]->h != live.h || rep[t]->v != live.v) {
        fail("pd38route: a slow-tier usage replica diverged from the live state after a batch");
      }
    }
  } else {
    pendingSync = std::move(deltas); // Part 164: applied at the start of the next batch's searches
  }
  br.syncS += std::chrono::duration<double>(std::chrono::steady_clock::now() - tY0).count();
}

// runSlowBatchedPart4Case: the body of a loop of runSlowBatchedPart4.
template <class Out, class Task, class Save, class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27> void runSlowBatchedPart4Case(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &B, T5 &outs, T6 &task, T7 &save, T8 &weight, T9 &readBox, T10 &needs, T11 &needK, T12 &br, T13 &dirtyTile, T14 &T, T15 &rep, T16 &regs, T17 &dirtyH, T18 &dirtyV, T19 &dStampH, T20 &dStampV, T21 &passDH, T22 &passDV, T23 &stamp, T24 &nextFresh, T25 &carried, T26 &pendingSync, T27 &applySync) {
  std::vector<size_t> pending = std::move(carried);
  runSlowBatchedPart4CasePart1(carried);
  size_t searches = 0; // Part 193
  runSlowBatchedPart4CasePart2(order, B, needs, needK, br, stamp, nextFresh, pending, searches);
  const size_t n = pending.size();
  std::vector<RoutedNet> res(n);
  std::vector<Out> o(n);
  std::vector<long long> pops(n, 0);
  std::vector<double> dur(n, 0.0);
  std::vector<size_t> take(n);
  runSlowBatchedPart4CasePart3(weight, pending, n, take);
  std::atomic<size_t> next{0};
  const auto tS0 = std::chrono::steady_clock::now();
  auto work = [&](int t) { return runSlowBatchedPart4CaseLambdaWork(g, nets, order, task, rep, regs, pendingSync, applySync, pending, n, res, o, pops, dur, take, next, t); };
  runSlowBatchedPart4CasePart4(T, pendingSync, work);
  const auto tC0 = std::chrono::steady_clock::now();
  runSlowBatchedPart4CasePart5(br, pops, dur, tS0, tC0);
  std::vector<RunSlowBatchedDelta> deltas;
  std::vector<char> outcome(n, 'c'); // Part 192 trace
  auto passD = [&](bool hz, size_t e) {
    return hz ? (dStampH[e] == stamp ? passDH[e] : 0) : (dStampV[e] == stamp ? passDV[e] : 0);
  };
  runSlowBatchedPart4CasePart6(g, nets, order, live, outs, save, readBox, br, dirtyTile, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, carried, pending, n, res, o, pops, deltas, outcome, passD);
  runSlowBatchedPart4CasePart7(br, carried, n, pops, dur, take, tS0, tC0, outcome);
  const auto tY0 = std::chrono::steady_clock::now();
  runSlowBatchedPart4CasePart8(live, br, T, rep, pendingSync, applySync, tC0, deltas, tY0);
}

// runSlowBatched, part 4: commit in net order
template <class Out, class Task, class Save, class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27> void runSlowBatchedPart4(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &B, T5 &outs, T6 &task, T7 &save, T8 &weight, T9 &readBox, T10 &needs, T11 &needK, T12 &br, T13 &dirtyTile, T14 &T, T15 &rep, T16 &regs, T17 &dirtyH, T18 &dirtyV, T19 &dStampH, T20 &dStampV, T21 &passDH, T22 &passDV, T23 &stamp, T24 &nextFresh, T25 &carried, T26 &pendingSync, T27 &applySync) {
  while (nextFresh < order.size() || !carried.empty()) {
    runSlowBatchedPart4Case<Out, Task, Save>(g, nets, order, live, B, outs, task, save, weight, readBox, needs, needK, br, dirtyTile, T, rep, regs, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, nextFresh, carried, pendingSync, applySync);
  }
}

// runSlowBatched, part 5: the next statements of the test
template <class T0> void runSlowBatchedPart5(T0 &br) {
  gSlowBatchCarried += br.carried;
  gSlowBatchesRun += br.batches;
}

template <class Out, class Task, class Save>
SlowBatchReport runSlowBatched(const RoutingGrid &g, std::vector<RoutedNet> &nets, const std::vector<size_t> &order,
                               Usage &live, int threads, size_t B, std::vector<Out> &outs, Task task, Save save,
                               const std::vector<double> *weight = nullptr,
                               const std::vector<NetBox> *readBox = nullptr,
                               const std::function<bool(size_t)> *needs = nullptr) { // Part 193: net i needs a search
  const size_t needK = needs ? static_cast<size_t>(std::max(0, gSlowBatchSearches)) : 0;
  SlowBatchReport br;
  std::vector<int> dirtyTile(readBox ? static_cast<size_t>(g.nx) * g.ny : 0, -1); // Part 160
  runSlowBatchedPart1<Out, Task, Save>(order, outs);
  if (order.empty()) {
    return br;
  }
  const int T = std::max(1, threads);
  runSlowBatchedPart2(B);
  std::vector<std::unique_ptr<Usage>> rep;
  runSlowBatchedPart3(live, T, rep);
  std::vector<SearchRegion> regs(T);
  std::vector<int> dirtyH(live.h.size(), -1), dirtyV(live.v.size(), -1);
  std::vector<int> dStampH(live.h.size(), -1), dStampV(live.v.size(), -1);
  std::vector<int> passDH(live.h.size(), 0), passDV(live.v.size(), 0);
  int stamp = 0;
  size_t nextFresh = 0;
  std::vector<size_t> carried; // positions in `order`
  std::vector<RunSlowBatchedDelta> pendingSync;
  auto applySync = [&](int t, const std::vector<RunSlowBatchedDelta> &ds) {
    for (const RunSlowBatchedDelta &dl : ds) {
      for (const ChargeRecord &c : dl.oldC) {
        undoCharge(g, *rep[t], c);
      }
      for (const ChargeRecord &c : dl.newC) {
        addCharge2D(g, *rep[t], c);
      }
    }
  };
  runSlowBatchedPart4<Out, Task, Save>(g, nets, order, live, B, outs, task, save, weight, readBox, needs, needK, br, dirtyTile, T, rep, regs, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, nextFresh, carried, pendingSync, applySync);
  runSlowBatchedPart5(br);
  return br;
}

// pd37route: the thread count (PD37ROUTE_THREADS) and a fixed pool of
// workers. run(n, f) calls f(i) for every i in [0, n), on the pool and the
// calling thread, and returns when all calls have returned; f must not
// depend on which thread runs it or in what order.
int gThreads = 1;

/// A pool of worker threads, kept from one call to the next.
class WorkerPool {
public:
  /// Starts a worker pool of n threads, the caller's included.
  explicit WorkerPool(int n) : n_(std::max(1, n)) {
    for (int t = 1; t < n_; ++t) {
      workers_.emplace_back([this] { loop(); });
    }
  }
  /// Stops the worker pool's threads and joins them.
  ~WorkerPool() {
    {
      std::lock_guard<std::mutex> lk(m_);
      stop_ = true;
      ++gen_;
    }
    cv_.notify_all();
    for (std::thread &w : workers_) {
      w.join();
    }
  }
  /// The size of the pool in threads.
  int size() const { return n_; }
  /// pd39route (Part 127): one caller at a time. A second caller (another
  /// thread, or a task already running on the pool) runs its calls inline
  /// instead -- results never depend on which thread runs what.
  void run(size_t n, const std::function<void(size_t)> &f) {
    if (!tryRun(n, f, kChunk)) {
      for (size_t i = 0; i < n; ++i) {
        f(i);
      }
    }
  }
  /// Calls f(i) for every i in [0, n), handing out `chunk` indices at a
  /// time; false (nothing run) if the pool is already in use.
  bool tryRun(size_t n, const std::function<void(size_t)> &f, size_t chunk) {
    bool idle = false;
    if (!busy_.compare_exchange_strong(idle, true)) {
      return false;
    }
    if (n_ <= 1 || n < 2) {
      for (size_t i = 0; i < n; ++i) {
        f(i);
      }
      busy_.store(false);
      return true;
    }
    {
      std::lock_guard<std::mutex> lk(m_);
      f_ = &f;
      total_ = n;
      chunk_ = std::max<size_t>(1, chunk);
      next_.store(0);
      active_ = n_ - 1;
      ++gen_;
    }
    cv_.notify_all();
    work();
    {
      std::unique_lock<std::mutex> lk(m_);
      done_.wait(lk, [&] { return active_ == 0; });
      f_ = nullptr;
    }
    busy_.store(false);
    return true;
  }

private:
  static constexpr size_t kChunk = 8;
  void work() {
    const size_t chunk = chunk_;
    while (true) {
      size_t b = next_.fetch_add(chunk);
      if (b >= total_) {
        return;
      }
      size_t e = std::min(total_, b + chunk);
      for (size_t i = b; i < e; ++i) {
        (*f_)(i);
      }
    }
  }
  void loop() {
    unsigned long seen = 0;
    while (true) {
      {
        std::unique_lock<std::mutex> lk(m_);
        cv_.wait(lk, [&] { return gen_ != seen; });
        seen = gen_;
        if (stop_) {
          return;
        }
      }
      work();
      {
        std::lock_guard<std::mutex> lk(m_);
        if (--active_ == 0) {
          done_.notify_one();
        }
      }
    }
  }
  int n_;
  std::vector<std::thread> workers_;
  std::mutex m_;
  std::condition_variable cv_, done_;
  const std::function<void(size_t)> *f_ = nullptr;
  size_t total_ = 0;
  size_t chunk_ = kChunk;
  std::atomic<bool> busy_{false};
  std::atomic<size_t> next_{0};
  int active_ = 0;
  unsigned long gen_ = 0;
  bool stop_ = false;
};

inline WorkerPool &workerPool() {
  static std::unique_ptr<WorkerPool> pool;
  if (!pool || pool->size() != std::max(1, gThreads)) {
    pool = std::make_unique<WorkerPool>(gThreads);
  }
  return *pool;
}

// pd39route (Part 127): f(t) for t in [0, T), all T at once -- on the
// persistent pool when it has T workers and is free (every production call:
// T = PD37ROUTE_THREADS), else on T fresh threads as before (self-tests that
// choose their own count; a pool already busy on another thread). Instruments
// (Part 126) counted 1147 thread creations in 20 s of a fast08 run when every
// batch started its own.
inline void runOnThreads(int T, const std::function<void(size_t)> &f) {
  if (T <= 1) {
    if (T == 1) {
      f(0);
    }
    return;
  }
  if (gThreads == T && workerPool().tryRun(static_cast<size_t>(T), f, 1)) {
    return;
  }
  std::vector<std::thread> th;
  for (int t = 1; t < T; ++t) {
    th.emplace_back(f, static_cast<size_t>(t));
  }
  f(0);
  for (std::thread &x : th) {
    x.join();
  }
}

// pd37route, self-tests only: every net in one batch, run sequentially in
// reverse -- an order that ignores overlap, to prove a fixture depends on it.
bool gCommuteTestIgnoreOverlap = false;

// pd37route: a net's box, in tiles (inclusive), and the commuting batches.
// gCommuteCell: the coarse cell, in tiles, overlap is tested on.
int gCommuteCell = 4; // PD37ROUTE_CELL
// pd39route (Part 132): PD39ROUTE_LA_CRIT (below) -- critical path first.
// pd39route (Part 129): PD39ROUTE_LA_CELL, the cell (tiles) of layer
// assignment's round-0 dependency graph only; 0 = PD37ROUTE_CELL. A pure
// schedule setting -- a coarser cell only adds dependencies, and the routes
// are the same under any graph that orders every overlapping pair.
int gLaCell = 0;
// pd39route (Part 132): PD39ROUTE_LA_CRIT=1 runs layer assignment's round-0
// graph critical path first, each net's work estimated as 1 + its pins +
// its 2D route's tile edges. 0 (default) = lowest position first. A pure
// schedule setting, like PD39ROUTE_LA_CELL.
int gLaCrit = 0;

// pd38route: PD38ROUTE_SLOW_SPREAD. The escalated nets, reordered so that
// consecutive positions come from different tiles of `tile` x `tile`
// GCells (by route-box center): round-robin over the non-empty tiles, in
// order of each tile's first net, each tile's nets in their own order.
// Consecutive nets tend to sit together; a batch of them lands on one
// hotspot, every member sees the same overflow at the batch start and
// reroutes, and most collide. Spread out, a batch's members rarely
// overlap, and a hotspot's nets fall in successive batches, each seeing
// the clearing the earlier ones did.
inline std::vector<size_t> spreadByTile(const RoutingGrid &g, const std::vector<RoutedNet> &nets,
                                 const std::vector<size_t> &cand, int tile) {
  if (tile <= 0 || cand.size() < 2) {
    return cand;
  }
  const int tx = (g.nx + tile - 1) / tile;
  std::vector<int> slotOf(static_cast<size_t>(tx) * ((g.ny + tile - 1) / tile), -1);
  std::vector<std::vector<size_t>> lists;
  for (size_t i : cand) {
    NetBox b = netBoxOf(g, nets[i]);
    size_t key = static_cast<size_t>((b.y0 + b.y1) / 2 / tile) * tx + (b.x0 + b.x1) / 2 / tile;
    if (slotOf[key] < 0) {
      slotOf[key] = static_cast<int>(lists.size());
      lists.emplace_back();
    }
    lists[slotOf[key]].push_back(i);
  }
  std::vector<size_t> out;
  out.reserve(cand.size());
  for (size_t r = 0; out.size() < cand.size(); ++r) {
    for (const auto &l : lists) {
      if (r < l.size()) {
        out.push_back(l[r]);
      }
    }
  }
  return out;
}

// Part 157 (trace only): one region round replayed through runSlowBatched on copies of the round's start (the
// round's nets and the usage), for batches of 64 and 256 in net order and spread over 64 x 64 tiles (the
// slow tier's fast08 settings). Reports the share carried as conflicts, the search work thrown away on them, the
// replay's wall time on gThreads threads, and the overflow the batched round would end at -- against which the
// sequential round's own line (printed after it) compares. The calling thread's search counters and trace are
// restored, so the stage's work-gated stops see exactly the sequential work.
inline void regionA1Replay(const RoutingGrid &g, const std::vector<RoutedNet> &nets, const std::vector<size_t> &list,
                    const Usage &usage, Prices &prices, const LayerPlan &lp, int margin, const TileBox *box,
                    bool pieces, int round) {
  if (list.empty()) {
    return;
  }
  std::vector<RoutedNet> sub;
  sub.reserve(list.size());
  for (size_t i : list) {
    sub.push_back(nets[i]);
  }
  std::vector<size_t> netOrder(sub.size());
  for (size_t k = 0; k < sub.size(); ++k) {
    netOrder[k] = k;
  }
  const std::vector<size_t> spread = spreadByTile(g, sub, netOrder, 64);
  const long long popsSaved = gSearchPops;
  const SearchTraceStats traceSaved = gSearchTrace;
  const long long before = totalOverflow(g, usage);
  /// One replayed reroute's result (A1 out).
  struct A1Out {
    int ok = 0; ///< 1 if the net's reroute was made (ok), else 0
  };
  for (size_t B : {size_t(64), size_t(256)}) {
    for (int sp = 0; sp < 2; ++sp) {
      std::vector<RoutedNet> work = sub;
      Usage live = usage;
      std::vector<A1Out> outs;
      const auto t0 = std::chrono::steady_clock::now();
      SlowBatchReport br = runSlowBatched(
          g, work, sp ? spread : netOrder, live, gThreads, B, outs,
          [&](Usage &u, SearchRegion &reg, RoutedNet &rn, A1Out &o) {
            gA1Dry = true;
            bool done = false;
            if (pieces) {
              done = rerouteNetPieces(g, u, prices, lp, reg, rn, margin, AcceptMode::kKeep, box).ok;
            }
            if (!done) {
              rn.boxMargin = margin;
              routeNetSlowMSMV(g, prices, u, lp, reg, 0.0, rn);
            }
            gA1Dry = false;
            o.ok = 1;
          },
          [](size_t) {});
      const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      const long long wasted = br.popsAll - (gSearchPops - popsSaved);
      gSearchPops = popsSaved;
      std::cerr << "region A1 round " << round << " batched B " << B << (sp ? " spread 64" : " net order") << ": "
                << sub.size() << " nets, " << br.batches << " batches, committed " << br.committed << ", unchanged "
                << br.unchanged << ", carried " << br.carried << " ("
                << 100.0 * double(br.carried) / double(sub.size()) << "% of nets), search pops " << br.popsAll
                << " (thrown away on carried searches " << 100.0 * double(wasted) / double(std::max(1LL, br.popsAll))
                << "%), " << secs << " s on " << gThreads << " threads, overflow " << before << " -> "
                << totalOverflow(g, live) << "\n";
    }
  }
  gSearchPops = popsSaved;
  gSearchTrace = traceSaved;
}

inline RegionBatchStats regionBatchedRound(const RoutingGrid &g, std::vector<RoutedNet> &nets, const std::vector<size_t> &list,
                                    Usage &usage, Prices &prices, const LayerPlan &lp, int margin, const TileBox *box,
                                    bool pieces, int round, int B, int spread, bool boxRule) {
  RegionBatchStats st;
  if (list.empty()) {
    return st;
  }
  const std::vector<size_t> order = spread > 0 ? spreadByTile(g, nets, list, spread) : list;
  std::vector<NetBox> readBox; // Part 160: what each net's reroute can read -- its box plus the search margin
  std::vector<double> weight;  // Part 164: its area, the work estimate that starts the biggest searches first
  for (size_t i : order) {
    NetBox b = netBoxOf(g, nets[i]);
    b.x0 = std::max(0, b.x0 - margin);
    b.y0 = std::max(0, b.y0 - margin);
    b.x1 = std::min(g.nx - 1, b.x1 + margin);
    b.y1 = std::min(g.ny - 1, b.y1 + margin);
    weight.push_back(static_cast<double>(b.x1 - b.x0 + 1) * (b.y1 - b.y0 + 1));
    if (boxRule) {
      readBox.push_back(b);
    }
  }
  /// One reroute's result, written by its task (out).
  struct Out {
    int rerouted = 0; ///< pieces rerouted, or 1 for a whole net
  };
  std::vector<Out> outs;
  st.threads = batchThreads();
  SlowBatchReport br = runSlowBatched(
      g, nets, order, usage, st.threads, static_cast<size_t>(B), outs,
      [&](Usage &u, SearchRegion &reg, RoutedNet &rn, Out &o) {
        if (round > 0 && !netOverflowed(g, u, rn)) { // as the sequential loop: no longer overflowed, left alone
          return;
        }
        bool done = false;
        /// Part 197 (trace)
        struct Mark {
          /// Marks this thread as inside a region task.
          Mark() { gRegionTaskHere = true; }
          /// Clears the mark.
          ~Mark() { gRegionTaskHere = false; }
        } mark;
        if (pieces) {
          const PieceStats ps = rerouteNetPieces(g, u, prices, lp, reg, rn, margin, AcceptMode::kKeep, box);
          if (ps.ok) {
            o.rerouted = ps.pieces;
            done = true;
          }
        }
        if (!done) {
          rn.boxMargin = margin;
          routeNetSlowMSMV(g, prices, u, lp, reg, 0.0, rn);
          o.rerouted = 1;
        }
      },
      [](size_t) {}, gSlowBatchLpt ? &weight : nullptr, boxRule ? &readBox : nullptr);
  for (const Out &o : outs) {
    st.rerouted += o.rerouted;
  }
  st.batches = br.batches;
  st.committed = br.committed;
  st.unchanged = br.unchanged;
  st.carried = br.carried;
  st.searchS = br.searchS;
  st.commitS = br.commitS;
  st.syncS = br.syncS;
  st.taskS = br.taskS;
  st.longestS = br.longestS;
  return st;
}

// Batches of positions 0..boxes.size()-1, taken in order: each position goes
// in the first batch after the last batch holding an earlier position whose
// box shares a coarse cell (cell x cell tiles) with its own. Positions in
// one batch have disjoint boxes; overlapping positions keep their order.
inline std::vector<std::vector<size_t>> commutingBatches(const std::vector<NetBox> &boxes, int nx, int ny, int cell) {
  const int cw = (nx + cell - 1) / cell, ch = (ny + cell - 1) / cell;
  std::vector<int> last(static_cast<size_t>(cw) * ch, -1);
  std::vector<std::vector<size_t>> batches;
  for (size_t k = 0; k < boxes.size(); ++k) {
    const NetBox &bx = boxes[k];
    int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(nx - 1, bx.x1) / cell;
    int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(ny - 1, bx.y1) / cell;
    int b = 0;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        b = std::max(b, last[static_cast<size_t>(cy) * cw + cx] + 1);
      }
    }
    if (static_cast<size_t>(b) == batches.size()) {
      batches.emplace_back();
    }
    batches[b].push_back(k);
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        last[static_cast<size_t>(cy) * cw + cx] = b;
      }
    }
  }
  return batches;
}

// pd37route: the commuting order as a dependency graph instead of batch
// barriers. Position k depends on the last earlier position to cover each
// coarse cell of its box (so, transitively, on every earlier overlapping
// position); f(k) runs once all of those have finished, on any of the
// pool's threads, so a long net holds back only the nets that overlap it.
// Every position sees exactly what it would have in sequential order.
// Returns the number of dependency edges.
// pd37route: position k's coarse cells come from cellsOf(k, out) -- called
// once per position, in order, while the graph is built, so no position's
// list is kept (a die-spanning box covers tens of thousands of cells).
using CellsOfFn = std::function<void(size_t, std::vector<uint32_t> &)>;
size_t runCommutingDagFn(size_t n, size_t nCells, const CellsOfFn &cellsOf, int threads,
                         const std::function<void(size_t)> &f,
                         const std::function<double(size_t)> *weight = nullptr);
/// pd38route: the graph built once and run any number of times (the 3D
/// passes run the same positions; a box only shrinks when its net is
/// rerouted, so the first pass's graph orders every pair that can overlap
/// later -- more edges than needed, never fewer).
struct CommutingDagPlan {
  size_t n = 0, edges = 0; ///< positions (n) and edges
  std::vector<uint32_t> succStart, succ, indeg; ///< each position's successors (succ) in CSR form, and its predecessors' number (indeg)
  /// pd39route (Part 132): priorities (prio); when set, each position's bottom level -- its own
  /// estimated work plus the longest estimated chain of work after it -- and
  /// the scheduler runs the ready position with the largest first (critical
  /// path first), not the lowest. Order only: the routes are the same.
  std::vector<float> prio;
};
CommutingDagPlan buildCommutingDag(size_t n, size_t nCells, const CellsOfFn &cellsOf);
void setCriticalPathPriority(CommutingDagPlan &plan, const std::function<double(size_t)> &weight);
void runCommutingDagPlan(const CommutingDagPlan &plan, int threads, const std::function<void(size_t)> &f);

inline size_t runCommutingDag(const std::vector<NetBox> &boxes, int nx, int ny, int cell, int threads,
                       const std::function<void(size_t)> &f) {
  const int cw = (nx + cell - 1) / cell, ch = (ny + cell - 1) / cell;
  return runCommutingDagFn(
      boxes.size(), static_cast<size_t>(cw) * ch,
      [&](size_t k, std::vector<uint32_t> &out) {
        const NetBox &bx = boxes[k];
        int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(nx - 1, bx.x1) / cell;
        int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(ny - 1, bx.y1) / cell;
        for (int cy = cy0; cy <= cy1; ++cy) {
          for (int cx = cx0; cx <= cx1; ++cx) {
            out.push_back(static_cast<uint32_t>(cy * cw + cx));
          }
        }
      },
      threads, f);
}

// Runs the commuting DAG. The graph: position k depends on the last earlier position listing each
// of its cells (duplicates in a list are harmless).
inline size_t runCommutingDagFn(size_t n, size_t nCells, const CellsOfFn &cellsOf, int threads,
                         const std::function<void(size_t)> &f, const std::function<double(size_t)> *weight) {
  CommutingDagPlan plan = buildCommutingDag(n, nCells, cellsOf);
  if (weight) {
    setCriticalPathPriority(plan, *weight);
  }
  runCommutingDagPlan(plan, threads, f);
  return plan.edges;
}

// pd39route (Part 132): the critical path priority: bottom levels, latest position first (every edge
// runs from a lower position to a higher one).
inline void setCriticalPathPriority(CommutingDagPlan &plan, const std::function<double(size_t)> &weight) {
  const size_t n = plan.n;
  std::vector<double> bl(n, 0.0);
  for (size_t k = n; k-- > 0;) {
    double after = 0;
    for (uint32_t e = plan.succStart[k]; e < plan.succStart[k + 1]; ++e) {
      after = std::max(after, bl[plan.succ[e]]);
    }
    bl[k] = std::max(0.0, weight(k)) + after;
  }
  plan.prio.assign(bl.begin(), bl.end());
}

/// pd39route (Part 132): the scheduler's ready order. With priorities, the
/// largest bottom level first, ties to the lower position; without, the
/// lowest position first (pd37route's order).
struct DagReadyOrder {
  const float *prio = nullptr; ///< the priorities (prio), or null
  /// true: a runs after b
  bool operator()(uint32_t a, uint32_t b) const {
    if (prio && prio[a] != prio[b]) {
      return prio[a] < prio[b];
    }
    return a > b;
  }
};
