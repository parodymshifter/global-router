// pd39_core12.h -- part 12 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 10760-11603 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

struct PatternStage2DPiece {
  int net;
  Point a, b;
  std::vector<int> edges; // encoded tile edges: (h ? 0 : 1) + 2 * index
};

// patternStage2D, part 1: the next statements of the test
template <class T0, class T1> void patternStage2DPart1(T0 &rep, T1 &backend) {
  rep.backend = backend->name();
}

// patternStage2D, part 2: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart2(T0 &nets, T1 &rep, T2 &pieces) {
  for (int i = 0; i < static_cast<int>(nets.size()); ++i) {
    const RoutedNet &rn = nets[i];
    if (rn.giant) {
      continue;
    }
    for (auto &e : rn.mst) {
      if (!(rn.pts[e.first].x == rn.pts[e.second].x && rn.pts[e.first].y == rn.pts[e.second].y)) {
        pieces.push_back({i, rn.pts[e.first], rn.pts[e.second], {}});
      }
    }
  }
  rep.pieces = pieces.size();
}

// patternStage2D, part 3: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart3(T0 &g, T1 &usage, T2 &pieces) {
  gFrames.frame2D(g, usage, "start", "nets read, trees built: " + std::to_string(pieces.size()) + " pieces to route");
}

// patternStage2D, part 4: the next statements of the test
template <class T0, class T1> void patternStage2DPart4(T0 &g, T1 &pg) {
  pg.nx = g.nx;
  pg.ny = g.ny;
  pg.h.assign(static_cast<size_t>(g.nx - 1) * g.ny, 0);
  pg.v.assign(static_cast<size_t>(g.nx) * (g.ny - 1), 0);
}

// patternStage2D, part 5: the next statements of the test
template <class T0, class T1> void patternStage2DPart5(T0 &tPre0, T1 &ptrace) {
  if (ptrace) {
    std::cerr << "pattern stage trace: setup "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - tPre0).count() << " s\n";
  }
}

// patternStage2DPart6Case, part 1: pd37route: the overflow test reads usage only; flags on the pool,
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart1(T0 &pieces, T1 &overflowed, T2 &round, T3 &todo) {
  if (round == 0 || gThreads <= 1) {
    for (int k = 0; k < static_cast<int>(pieces.size()); ++k) {
      if (round == 0 || overflowed(pieces[k])) {
        todo.push_back(k);
      }
    }
  } else {
    // pd37route: the overflow test reads usage only; flags on the pool,
    // then collected in piece order.
    std::vector<char> over(pieces.size(), 0);
    workerPool().run(pieces.size(), [&](size_t k) { over[k] = overflowed(pieces[k]) ? 1 : 0; });
    for (int k = 0; k < static_cast<int>(pieces.size()); ++k) {
      if (over[k]) {
        todo.push_back(k);
      }
    }
  }
}

// patternStage2DPart6Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart2(T0 &tScan, T1 &secs, T2 &c0, T3 &c1) {
  tScan += secs(c0, c1);
}

// patternStage2DPart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart3(T0 &ps, T1 &pieces, T2 &todo, T3 &cellBoxes) {
  cellBoxes.reserve(todo.size());
  for (int k : todo) {
    const PatternStage2DPiece &p = pieces[k];
    cellBoxes.push_back({std::min(p.a.x, p.b.x) / ps.cell, std::min(p.a.y, p.b.y) / ps.cell,
                         std::max(p.a.x, p.b.x) / ps.cell, std::max(p.a.y, p.b.y) / ps.cell});
  }
}

// patternStage2DPart6Case, part 4: pd36route: a full refresh once per round (the round boundary moves
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void patternStage2DPart6CasePart4(T0 &tColor, T1 &now, T2 &secs, T3 &todo, T4 &c1, T5 &batches, T6 &pos) {
  {
    batches.resize(pos.size());
    for (size_t bi = 0; bi < pos.size(); ++bi) {
      batches[bi].reserve(pos[bi].size());
      for (int j : pos[bi]) {
        batches[bi].push_back(todo[static_cast<size_t>(j)]);
      }
    }
  }
  // pd36route: a full refresh once per round (the round boundary moves
  // every price), then only the edges whose usage changed -- the
  // previous batch's new routes and this batch's ripped-up ones. The
  // costs read nothing else that changes within a round, and on layer
  // 0 an edge's tile index is its index in pg, so pg holds exactly what
  // a full refresh would. Only when the prices read another usage than
  // this one (never, in route()) does every batch refresh in full.
  tColor += secs(c1, now());
}

// patternStage2DPart6CasePart5Case, part 1: the next statements of the test
template <class T0> void patternStage2DPart6CasePart5CasePart1(T0 &dagDone) {
  dagDone = true;
}

// patternStage2DPart6CasePart5Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void patternStage2DPart6CasePart5CasePart2(T0 &g, T1 &prices, T2 &amount, T3 &dirty, T4 &pg) {
  workerPool().run(static_cast<size_t>(g.ny), [&](size_t yy) {
    int y = static_cast<int>(yy);
    for (int x = 0; x + 1 < g.nx; ++x) {
      size_t i = static_cast<size_t>(y) * (g.nx - 1) + x;
      pg.h[i] = gpu::quantizeCost(wireCostH(prices, g.hIndex(x, y, 0), amount));
    }
    if (y + 1 < g.ny) {
      for (int x = 0; x < g.nx; ++x) {
        size_t i = static_cast<size_t>(y) * g.nx + x;
        pg.v[i] = gpu::quantizeCost(wireCostV(prices, g.vIndex(x, y, 0), amount));
      }
    }
  });
  dirty.clear();
}

// patternStage2DPart6CasePart5Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart5CasePart3(T0 &tRefresh, T1 &secs, T2 &d0, T3 &d1) {
  tRefresh += secs(d0, d1);
}

// patternStage2DPart6CasePart5Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart6CasePart5CasePart4(T0 &todo, T1 &pos, T2 &seq) {
  seq.reserve(todo.size());
  for (const std::vector<int> &bt : pos) {
    for (int j : bt) {
      seq.push_back(static_cast<uint32_t>(j));
    }
  }
}

// patternStage2DPart6CasePart5Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void patternStage2DPart6CasePart5CasePart5(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &pieces, T5 &amount, T6 &cw, T7 &ch, T8 &pg, T9 &changedSinceBest, T10 &todo, T11 &cellBoxes, T12 &seq, T13 &slices) {
  for (size_t sl = 0; sl < slices; ++sl) {
  const size_t lo = seq.size() * sl / slices, hi = seq.size() * (sl + 1) / slices;
  runCommutingDagFn(
      hi - lo, static_cast<size_t>(cw) * ch,
      [&](size_t kk, std::vector<uint32_t> &out) {
        const size_t k = lo + kk;
        const PatternCellBox &b = cellBoxes[seq[k]];
        for (int cy = b.cy0; cy <= b.cy1; ++cy) {
          for (int cx = b.cx0; cx <= b.cx1; ++cx) {
            out.push_back(static_cast<uint32_t>(cy * cw + cx));
          }
        }
      },
      gThreads, [&](size_t kk) {
        const size_t k = lo + kk;
        const int pk = todo[seq[k]];
        PatternStage2DPiece &p = pieces[pk];
        NetClock netClock(nets[static_cast<size_t>(p.net)].net, kNtPattern); // Part 131
        auto change = [&](int code, int sign) {
          size_t idx = static_cast<size_t>(code >> 1);
          if (code & 1) {
            usage.v[idx] += sign * amount;
            pg.v[idx] = gpu::quantizeCost(wireCostV(prices, idx, amount));
          } else {
            usage.h[idx] += sign * amount;
            pg.h[idx] = gpu::quantizeCost(wireCostH(prices, idx, amount));
          }
        };
        for (int code : p.edges) {
          change(code, -1);
        }
        p.edges.clear();
        static thread_local gpu::CpuLocalPatternBackend local;
        gpu::PatternBatch one;
        one.x1.push_back(p.a.x);
        one.y1.push_back(p.a.y);
        one.x2.push_back(p.b.x);
        one.y2.push_back(p.b.y);
        gpu::PatternResult r;
        local.solve(pg, one, r);
        gpu::forEachCandidateEdge(p.a.x, p.a.y, p.b.x, p.b.y, r.best[0], [&](bool h, int x, int y) {
          size_t idx = h ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
          p.edges.push_back(static_cast<int>(idx * 2 + (h ? 0 : 1)));
        });
        for (int code : p.edges) {
          change(code, +1);
        }
        changedSinceBest[pk] = 1;
      });
  if (slices > 1) {
    gFrames.frame2D(g, usage, "pattern stage",
                    "round 0: " + std::to_string(hi) + " of " + std::to_string(seq.size()) + " pieces");
  }
  }
}

// patternStage2DPart6CasePart5Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart5CasePart6(T0 &tSolve, T1 &now, T2 &secs, T3 &d1) {
  tSolve += secs(d1, now());
}

// patternStage2DPart6CasePart5Case: the body of a branch of patternStage2DPart6CasePart5.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void patternStage2DPart6CasePart5Case(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &pieces, T5 &amount, T6 &dirty, T7 &cw, T8 &ch, T9 &pg, T10 &changedSinceBest, T11 &tRefresh, T12 &tSolve, T13 &now, T14 &secs, T15 &round, T16 &todo, T17 &cellBoxes, T18 &pos, T19 &dagDone) {
  patternStage2DPart6CasePart5CasePart1(dagDone);
  auto d0 = now();
  patternStage2DPart6CasePart5CasePart2(g, prices, amount, dirty, pg);
  auto d1 = now();
  patternStage2DPart6CasePart5CasePart3(tRefresh, secs, d0, d1);
  std::vector<uint32_t> seq; // positions in todo, batch by batch
  patternStage2DPart6CasePart5CasePart4(todo, pos, seq);
  const size_t slices = (gFrames.on && round == 0) ? static_cast<size_t>(std::max(1, gFrames.split)) : 1;
  patternStage2DPart6CasePart5CasePart5(g, nets, usage, prices, pieces, amount, cw, ch, pg, changedSinceBest, todo, cellBoxes, seq, slices);
  patternStage2DPart6CasePart5CasePart6(tSolve, now, secs, d1);
}

// patternStage2DPart6Case, part 5: pd38route: with frames on, the first round runs in consecutive
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22> void patternStage2DPart6CasePart5(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &cpuBackend, T5 &backend, T6 &pieces, T7 &amount, T8 &dirty, T9 &cw, T10 &ch, T11 &pg, T12 &changedSinceBest, T13 &tRefresh, T14 &tSolve, T15 &now, T16 &secs, T17 &round, T18 &todo, T19 &cellBoxes, T20 &pos, T21 &incremental, T22 &dagDone) {
  if (gPatternDag && backend == &cpuBackend && incremental && gPatternRefreshTest == 0) {
    patternStage2DPart6CasePart5Case(g, nets, usage, prices, pieces, amount, dirty, cw, ch, pg, changedSinceBest, tRefresh, tSolve, now, secs, round, todo, cellBoxes, pos, dagDone);
  }
}

// patternStage2DPart6CasePart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart6CasePart6CasePart1(T0 &pieces, T1 &addEdges, T2 &batch) {
  for (int k : batch) {
    addEdges(pieces[k], -1);
    pieces[k].edges.clear();
  }
}

// patternStage2DPart6CasePart6Case, part 2: pd37route: every entry on its own, so in row blocks on the pool.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void patternStage2DPart6CasePart6CasePart2(T0 &g, T1 &prices, T2 &amount, T3 &dirty, T4 &pg, T5 &tRip, T6 &secs, T7 &fullRefresh, T8 &incremental, T9 &b0, T10 &b1) {
  tRip += secs(b0, b1);
  if (fullRefresh || !incremental || gPatternRefreshTest == 1) {
    // pd37route: every entry on its own, so in row blocks on the pool.
    workerPool().run(static_cast<size_t>(g.ny), [&](size_t yy) {
      int y = static_cast<int>(yy);
      for (int x = 0; x + 1 < g.nx; ++x) {
        size_t i = static_cast<size_t>(y) * (g.nx - 1) + x;
        pg.h[i] = gpu::quantizeCost(wireCostH(prices, g.hIndex(x, y, 0), amount));
      }
      if (y + 1 < g.ny) {
        for (int x = 0; x < g.nx; ++x) {
          size_t i = static_cast<size_t>(y) * g.nx + x;
          pg.v[i] = gpu::quantizeCost(wireCostV(prices, g.vIndex(x, y, 0), amount));
        }
      }
    });
    fullRefresh = false;
  } else if (gPatternRefreshTest != 2) {
    for (int code : dirty) {
      size_t idx = static_cast<size_t>(code >> 1);
      if (code & 1) {
        pg.v[idx] = gpu::quantizeCost(wireCostV(prices, idx, amount));
      } else {
        pg.h[idx] = gpu::quantizeCost(wireCostH(prices, idx, amount));
      }
    }
  }
  dirty.clear();
}

// patternStage2DPart6CasePart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart6CasePart3(T0 &tRefresh, T1 &secs, T2 &b1, T3 &b2) {
  tRefresh += secs(b1, b2);
}

// patternStage2DPart6CasePart6Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart6CasePart6CasePart4(T0 &pieces, T1 &batch, T2 &pb) {
  for (int k : batch) {
    pb.x1.push_back(pieces[k].a.x);
    pb.y1.push_back(pieces[k].a.y);
    pb.x2.push_back(pieces[k].b.x);
    pb.y2.push_back(pieces[k].b.y);
  }
}

// patternStage2DPart6CasePart6Case, part 5: pd37route: each piece's choice reads only pg, so contiguous
template <class T0, class T1, class T2, class T5, class T6, class T7> void patternStage2DPart6CasePart6CasePart5(T0 &cpuBackend, T1 &backend, T2 &pg, T5 &pb, T6 &pr, T7 &nb) {
  if (gThreads > 1 && backend == &cpuBackend && nb >= 64) {
    // pd37route: each piece's choice reads only pg, so contiguous
    // chunks of the batch solve on the pool, each with its own
    // backend scratch; results land in their own slots.
    pr.best.assign(nb, -1);
    pr.cost.assign(nb, 0);
    size_t chunks = std::min<size_t>(static_cast<size_t>(gThreads) * 4, nb / 16);
    workerPool().run(chunks, [&](size_t c) {
      size_t b0 = c * nb / chunks, b1 = (c + 1) * nb / chunks;
      gpu::PatternBatch sub;
      sub.x1.assign(pb.x1.begin() + b0, pb.x1.begin() + b1);
      sub.y1.assign(pb.y1.begin() + b0, pb.y1.begin() + b1);
      sub.x2.assign(pb.x2.begin() + b0, pb.x2.begin() + b1);
      sub.y2.assign(pb.y2.begin() + b0, pb.y2.begin() + b1);
      static thread_local gpu::CpuLocalPatternBackend local;
      gpu::PatternResult r;
      local.solve(pg, sub, r);
      std::copy(r.best.begin(), r.best.end(), pr.best.begin() + b0);
      std::copy(r.cost.begin(), r.cost.end(), pr.cost.begin() + b0);
    });
  } else {
    backend->solve(pg, pb, pr);
  }
}

// patternStage2DPart6CasePart6Case, part 6: pd37route: each piece's new edge list on its own (the pool when
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void patternStage2DPart6CasePart6CasePart6(T0 &g, T1 &nets, T2 &pieces, T3 &addEdges, T4 &changedSinceBest, T5 &tSolve, T6 &tCommit, T7 &now, T8 &secs, T9 &batch, T10 &b2, T11 &pr, T12 &nb, T13 &b3) {
  tSolve += secs(b2, b3);
  if (!gNetTime.empty() && nb > 0) { // Part 131: the batch's solve, split evenly over its pieces
    const double share = secs(b2, b3) / static_cast<double>(nb);
    for (size_t j = 0; j < static_cast<size_t>(nb); ++j) {
      addNetTime(nets[static_cast<size_t>(pieces[batch[j]].net)].net, kNtPattern, share);
    }
  }
  // pd37route: each piece's new edge list on its own (the pool when
  // threaded), then its usage added in batch order as before.
  workerPool().run(nb, [&](size_t j) {
    PatternStage2DPiece &p = pieces[batch[j]];
    gpu::forEachCandidateEdge(p.a.x, p.a.y, p.b.x, p.b.y, pr.best[j], [&](bool h, int x, int y) {
      size_t idx = h ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
      p.edges.push_back(static_cast<int>(idx * 2 + (h ? 0 : 1)));
    });
  });
  for (size_t j = 0; j < nb; ++j) {
    addEdges(pieces[batch[j]], +1);
    changedSinceBest[batch[j]] = 1;
  }
  tCommit += secs(b3, now());
}

// patternStage2DPart6CasePart6Case: the body of a loop of patternStage2DPart6CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void patternStage2DPart6CasePart6Case(T0 &g, T1 &nets, T2 &prices, T3 &cpuBackend, T4 &backend, T5 &pieces, T6 &amount, T7 &dirty, T8 &addEdges, T9 &pg, T10 &changedSinceBest, T11 &tRip, T12 &tRefresh, T13 &tSolve, T14 &tCommit, T15 &now, T16 &secs, T17 &fullRefresh, T18 &incremental, T19 &batch) {
  auto b0 = now();
  patternStage2DPart6CasePart6CasePart1(pieces, addEdges, batch);
  auto b1 = now();
  patternStage2DPart6CasePart6CasePart2(g, prices, amount, dirty, pg, tRip, secs, fullRefresh, incremental, b0, b1);
  auto b2 = now();
  patternStage2DPart6CasePart6CasePart3(tRefresh, secs, b1, b2);
  gpu::PatternBatch pb;
  patternStage2DPart6CasePart6CasePart4(pieces, batch, pb);
  gpu::PatternResult pr;
  const size_t nb = batch.size();
  patternStage2DPart6CasePart6CasePart5(cpuBackend, backend, pg, pb, pr, nb);
  auto b3 = now();
  patternStage2DPart6CasePart6CasePart6(g, nets, pieces, addEdges, changedSinceBest, tSolve, tCommit, now, secs, batch, b2, pr, nb, b3);
}

// patternStage2DPart6Case, part 6: pd37route: every entry on its own, so in row blocks on the pool.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void patternStage2DPart6CasePart6(T0 &g, T1 &nets, T2 &prices, T3 &cpuBackend, T4 &backend, T5 &pieces, T6 &amount, T7 &dirty, T8 &addEdges, T9 &pg, T10 &changedSinceBest, T11 &tRip, T12 &tRefresh, T13 &tSolve, T14 &tCommit, T15 &now, T16 &secs, T17 &batches, T18 &fullRefresh, T19 &incremental, T20 &dagDone, T21 &kNoBatches) {
  for (const std::vector<int> &batch : dagDone ? kNoBatches : batches) {
    patternStage2DPart6CasePart6Case(g, nets, prices, cpuBackend, backend, pieces, amount, dirty, addEdges, pg, changedSinceBest, tRip, tRefresh, tSolve, tCommit, now, secs, fullRefresh, incremental, batch);
  }
}

// patternStage2DPart6Case, part 7: the next statements of the test
template <class T0, class T1> void patternStage2DPart6CasePart7(T0 &usage, T1 &prices) {
  advancePresentDemand(prices, usage);
}

// patternStage2DPart6Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void patternStage2DPart6CasePart8(T0 &g, T1 &usage, T2 &trace, T3 &rep, T4 &round, T5 &todo, T6 &batches, T7 &dagDone, T8 &ov) {
  rep.rounds = round + 1;
  if (trace) {
    std::cerr << "pattern round " << round << ": " << todo.size() << " pieces in " << batches.size()
              << " batches, 2D overflow " << ov << " (per-piece count)\n";
  }
  if (round > 0 || !gFrames.on || !dagDone) {
    gFrames.frame2D(g, usage, "pattern stage",
                    "round " + std::to_string(round) + ": " + std::to_string(todo.size()) + " pieces rerouted");
  }
}

// patternStage2DPart6Case, part 9: pd37route: only the pieces rerouted since the last best are copied
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void patternStage2DPart6CasePart9(T0 &pieces, T1 &best, T2 &bestEdges, T3 &changedSinceBest, T4 &tRound, T5 &tBest, T6 &now, T7 &secs, T8 &r0, T9 &ov, T10 &r1) {
  tRound += secs(r0, r1);
  if (ov < best) {
    best = ov;
    // pd37route: only the pieces rerouted since the last best are copied
    // (the rest already hold it) -- the same snapshot.
    bestEdges.resize(pieces.size());
    for (size_t k = 0; k < pieces.size(); ++k) {
      if (changedSinceBest[k]) {
        bestEdges[k] = pieces[k].edges;
        changedSinceBest[k] = 0;
      }
    }
  }
  tBest += secs(r1, now());
}

// patternStage2DPart6Case: the body of a loop of patternStage2DPart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30> bool patternStage2DPart6Case(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &ps, T5 &trace, T6 &rep, T7 &cpuBackend, T8 &backend, T9 &pieces, T10 &amount, T11 &dirty, T12 &addEdges, T13 &overflowed, T14 &cw, T15 &ch, T16 &pg, T17 &best, T18 &bestEdges, T19 &changedSinceBest, T20 &tScan, T21 &tColor, T22 &tRip, T23 &tRefresh, T24 &tSolve, T25 &tCommit, T26 &tRound, T27 &tBest, T28 &now, T29 &secs, T30 &round) {
  auto c0 = now();
  std::vector<int> todo;
  patternStage2DPart6CasePart1(pieces, overflowed, round, todo);
  if (todo.empty()) {
    return true;
  }
  auto c1 = now();
  patternStage2DPart6CasePart2(tScan, secs, c0, c1);
  std::vector<PatternCellBox> cellBoxes;
  patternStage2DPart6CasePart3(ps, pieces, todo, cellBoxes);
  std::vector<std::vector<int>> batches;
  std::vector<std::vector<int>> pos = patternColorBatches(cellBoxes, cw, ch);
  patternStage2DPart6CasePart4(tColor, now, secs, todo, c1, batches, pos);
  bool fullRefresh = true;
  const bool incremental = prices.live == &usage || prices.model == CostModel::kLambda;
  bool dagDone = false;
  patternStage2DPart6CasePart5(g, nets, usage, prices, cpuBackend, backend, pieces, amount, dirty, cw, ch, pg, changedSinceBest, tRefresh, tSolve, now, secs, round, todo, cellBoxes, pos, incremental, dagDone);
  static const std::vector<std::vector<int>> kNoBatches;
  patternStage2DPart6CasePart6(g, nets, prices, cpuBackend, backend, pieces, amount, dirty, addEdges, pg, changedSinceBest, tRip, tRefresh, tSolve, tCommit, now, secs, batches, fullRefresh, incremental, dagDone, kNoBatches);
  auto r0 = now();
  patternStage2DPart6CasePart7(usage, prices);
  long long ov = totalOverflow(g, usage);
  patternStage2DPart6CasePart8(g, usage, trace, rep, round, todo, batches, dagDone, ov);
  auto r1 = now();
  patternStage2DPart6CasePart9(pieces, best, bestEdges, changedSinceBest, tRound, tBest, now, secs, r0, ov, r1);
  if (ov == 0) {
    return true;
  }
  return false;
}

// patternStage2D, part 6: pd37route: the overflow test reads usage only; flags on the pool,
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29> void patternStage2DPart6(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &ps, T5 &trace, T6 &rep, T7 &cpuBackend, T8 &backend, T9 &pieces, T10 &amount, T11 &dirty, T12 &addEdges, T13 &overflowed, T14 &cw, T15 &ch, T16 &pg, T17 &best, T18 &bestEdges, T19 &changedSinceBest, T20 &tScan, T21 &tColor, T22 &tRip, T23 &tRefresh, T24 &tSolve, T25 &tCommit, T26 &tRound, T27 &tBest, T28 &now, T29 &secs) {
  for (int round = 0; round < ps.rounds; ++round) {
    if (patternStage2DPart6Case(g, nets, usage, prices, ps, trace, rep, cpuBackend, backend, pieces, amount, dirty, addEdges, overflowed, cw, ch, pg, best, bestEdges, changedSinceBest, tScan, tColor, tRip, tRefresh, tSolve, tCommit, tRound, tBest, now, secs, round)) {
      break;
    }
  }
}

// patternStage2D, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void patternStage2DPart7(T0 &ptrace, T1 &tScan, T2 &tColor, T3 &tRip, T4 &tRefresh, T5 &tSolve, T6 &tCommit, T7 &tRound, T8 &tBest) {
  if (ptrace) {
    std::cerr << "pattern stage trace: scan " << tScan << " s, coloring " << tColor << " s, rip-up " << tRip
              << " s, refresh " << tRefresh << " s, solve " << tSolve << " s, commit " << tCommit << " s, round end "
              << tRound << " s, best copy " << tBest << " s\n";
  }
}

// patternStage2D, part 8: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart8(T0 &pieces, T1 &pg, T2 &pieceNet) {
  for (size_t k = 0; k < pieces.size(); ++k) {
    pieceNet[k] = pieces[k].net;
  }
  std::vector<PatternStage2DPiece>().swap(pieces);
  std::vector<int64_t>().swap(pg.h);
  std::vector<int64_t>().swap(pg.v);
  releaseFreedMemory();
}

// patternStage2D, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void patternStage2DPart9(T0 &g, T1 &nets, T2 &usage, T3 &rep, T4 &bestEdges, T5 &ptrace, T6 &now, T7 &secs, T8 &tPost0, T9 &pieceNet, T10 &netCodes, T11 &nextPiece) {
  for (size_t i = 0; i < nets.size(); ++i) {
    netCodes.clear();
    while (nextPiece < pieceNet.size() && pieceNet[nextPiece] == static_cast<int>(i)) {
      netCodes.insert(netCodes.end(), bestEdges[nextPiece].begin(), bestEdges[nextPiece].end());
      std::vector<int>().swap(bestEdges[nextPiece]);
      ++nextPiece;
    }
    std::sort(netCodes.begin(), netCodes.end());
    netCodes.erase(std::unique(netCodes.begin(), netCodes.end()), netCodes.end());
    RoutedNet &rn = nets[i];
    if (rn.giant) {
      continue;
    }
    rn.segs.clear();
    rn.charges.clear();
    rn.segs.reserve(netCodes.size());
    rn.charges.reserve(netCodes.size());
    int netAmount = rn.net->minWidth + g.minSpacing[0];
    for (int code : netCodes) {
      size_t idx = static_cast<size_t>(code >> 1);
      if (code & 1) {
        int x = static_cast<int>(idx % g.nx), y = static_cast<int>(idx / g.nx);
        rn.charges.push_back({false, x, y, y + 1, 0, netAmount});
        rn.segs.push_back({x, y, 0, x, y + 1, 0});
      } else {
        int x = static_cast<int>(idx % (g.nx - 1)), y = static_cast<int>(idx / (g.nx - 1));
        rn.charges.push_back({true, y, x, x + 1, 0, netAmount});
        rn.segs.push_back({x, y, 0, x + 1, y, 0});
      }
    }
  }
  usage = usageFromCharges(g, nets);
  rep.overflow = totalOverflow(g, usage);
  if (ptrace) {
    std::cerr << "pattern stage trace: wiring per net " << secs(tPost0, now()) << " s\n";
  }
}

PatternStageReport patternStage2D(const RoutingGrid &g, std::vector<RoutedNet> &nets, Usage &usage,
                                  Prices &prices, const PatternStageSettings &ps, bool trace) {
  PatternStageReport rep;
  auto tPre0 = std::chrono::steady_clock::now(); // pd37route: PD37ROUTE_BATCH_TRACE
  static gpu::CpuLocalPatternBackend cpuBackend; // pd36route: per-piece box sums, same results
  gpu::IPatternBackend *backend = &cpuBackend;
#ifdef GR_PATTERN_SELECT
  {
    std::string chosen, err;
    backend = gpu::selectPatternBackend(chosen, err);
    if (!backend)
      fail("pd11route: " + err);
  }
#endif
  patternStage2DPart1(rep, backend);
  std::vector<PatternStage2DPiece> pieces;
  patternStage2DPart2(nets, rep, pieces);
  const int amount = 1 + g.minSpacing[0];
  patternStage2DPart3(g, usage, pieces);
  std::vector<int> dirty;
  auto addEdges = [&](const PatternStage2DPiece &p, int sign) {
    for (int code : p.edges) {
      size_t idx = static_cast<size_t>(code >> 1);
      if (code & 1) {
        usage.v[idx] += sign * amount;
      } else {
        usage.h[idx] += sign * amount;
      }
      dirty.push_back(code);
    }
  };
  auto overflowed = [&](const PatternStage2DPiece &p) {
    for (int code : p.edges) {
      size_t idx = static_cast<size_t>(code >> 1);
      if ((code & 1) ? usage.v[idx] > usage.capV[idx] : usage.h[idx] > usage.capH[idx]) {
        return true;
      }
    }
    return false;
  };
  int cw = (g.nx + ps.cell - 1) / ps.cell, ch = (g.ny + ps.cell - 1) / ps.cell;
  gpu::PatternGrid pg;
  patternStage2DPart4(g, pg);
  long long best = std::numeric_limits<long long>::max();
  std::vector<std::vector<int>> bestEdges;
  std::vector<char> changedSinceBest(pieces.size(), 1); // pd37route
  const bool ptrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  patternStage2DPart5(tPre0, ptrace);
  double tScan = 0, tColor = 0, tRip = 0, tRefresh = 0, tSolve = 0, tCommit = 0, tRound = 0, tBest = 0;
  auto now = [] { return std::chrono::steady_clock::now(); };
  auto secs = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double>(b - a).count();
  };
  patternStage2DPart6(g, nets, usage, prices, ps, trace, rep, cpuBackend, backend, pieces, amount, dirty, addEdges, overflowed, cw, ch, pg, best, bestEdges, changedSinceBest, tScan, tColor, tRip, tRefresh, tSolve, tCommit, tRound, tBest, now, secs);
  auto tPost0 = now();
  patternStage2DPart7(ptrace, tScan, tColor, tRip, tRefresh, tSolve, tCommit, tRound, tBest);
  std::vector<int> pieceNet(pieces.size());
  patternStage2DPart8(pieces, pg, pieceNet);
  std::vector<int> netCodes;
  size_t nextPiece = 0;
  patternStage2DPart9(g, nets, usage, rep, bestEdges, ptrace, now, secs, tPost0, pieceNet, netCodes, nextPiece);
  return rep;
}

// route, part 1: the next statements of the test
template <class T0, class T1, class T2> void routePart1(T0 &cost, T1 &prices, T2 &usage) {
  configureCostModel(prices, usage, cost);
}

// route, part 2: the next statements of the test
template <class T0, class T1> void routePart2(T0 &d, T1 &nets) {
  for (const Net &n : d.nets) {
    if (n.pins.size() < 2) {
      continue;
    }
    RoutedNet rn;
    rn.net = &n;
    for (const Pin &p : n.pins) {
      bool dup = false;
      for (const Point &q : rn.pts) {
        if (q.x == p.x && q.y == p.y) {
          dup = true;
          break;
        }
      }
      if (!dup) {
        rn.pts.push_back({p.x, p.y});
      }
    }
    if (rn.pts.size() < 2) {
      continue;
    }
    nets.push_back(std::move(rn));
  }
}

// route, part 3: This file's own new mechanism: exact-solve small nets via the
template <class T0, class T1, class T2, class T3, class T4> void routePart3(T0 &useSteinerize, T1 &useExactSteiner, T2 &maxExactPins, T3 &nets, T4 &t0trees) {
  workerPool().run(nets.size(), [&](size_t ni) {
    RoutedNet &rn = nets[ni];
    const Net &n = *rn.net;
    std::vector<std::pair<int, int>> plainMst = mstEdges(rn.pts);
    // This file's own new mechanism: exact-solve small nets via the
    // Dreyfus-Wagner Steiner-tree DP (FR4ROUTE_EXACT_STEINER=0 disables
    // it); nets above the degree cap, or with the exact solve disabled,
    // fall through to fr3route's own inherited cheap Steinerization
    // (FR3ROUTE_STEINERIZE=0 disables that too, reproducing fr1route's
    // exact plain-MST topology) -- the same layered "each switch
    // reproduces its parent" pattern every prior mechanism uses.
    if (useExactSteiner && rn.pts.size() >= 3 &&
        rn.pts.size() <= static_cast<size_t>(maxExactPins)) {
      SteinerResult sr = exactSteinerTree(rn.pts);
      rn.pts = std::move(sr.pts);
      rn.mst = std::move(sr.edges);
    } else if (useSteinerize) {
      SteinerResult sr = steinerizeTree(rn.pts, plainMst);
      rn.pts = std::move(sr.pts);
      rn.mst = std::move(sr.edges);
    } else {
      rn.mst = std::move(plainMst);
    }
    rn.giant = n.pins.size() > kGiantNetPins;
  });
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::cerr << "route trace: net setup + trees "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0trees).count() << " s\n";
  }
}

// route, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart4(T0 &g, T1 &usage, T2 &lp, T3 &nets, T4 &rtrace, T5 &g0) {
  for (RoutedNet &rn : nets) {
    if (rn.giant) {
      routeGiantNet(g, usage, lp, rn);
    }
  }
  if (rtrace) {
    std::cerr << "route trace: giant nets "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - g0).count() << " s\n";
  }
}

// route, part 5: pd35route (memory): the best state is kept as a delta from here on
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void routePart5(T0 &maxFastRounds, T1 &pattern, T2 &g, T3 &rep, T4 &prices, T5 &usage, T6 &trace, T7 &nets, T8 &patternOn) {
  if (patternOn) {
    PatternStageReport psr = patternStage2D(g, nets, usage, prices, *pattern, trace);
    std::cerr << "pattern stage (" << psr.backend << "): " << psr.pieces << " pieces, " << psr.rounds
              << " rounds, 2D overflow " << psr.overflow << "\n";
    // pd35route (memory): the best state is kept as a delta from here on
    // (deltaBest below), not as a full copy in rep.nets.
    rep.bestOverflow = psr.overflow;
    rep.roundsRun = psr.rounds;
    maxFastRounds = 0;
    detourTrace("pattern stage", nets);
    gStages.mark("pattern stage", &nets, psr.overflow, std::numeric_limits<double>::quiet_NaN(),
                 std::to_string(psr.pieces) + " pieces, " + std::to_string(psr.rounds) + " rounds");
  }
}

// routeStep: one statement of route that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> std::optional<RunReport> routeStep(T0 &maxFastRounds, T1 &epsilon, T2 &histStep, T3 &histMode, T4 &histFactor, T5 &streakThreshold, T6 &scaleByOverflow, T7 &relaxEnabled, T8 &ratioExponent, T9 &exponentEscalation, T10 &g, T11 &rep, T12 &prices, T13 &usage, T14 &lp, T15 &trace, T16 &nets, T17 &giantFastTier, T18 &roundsSinceImprovement) {
for (int round = 0; round < maxFastRounds; ++round) {
  for (RoutedNet &rn : nets) {
    if (rn.giant && !giantFastTier) {
      continue;
    }
    if (round > 0 && !netOverflowed(g, usage, rn)) {
      continue;
    }
    routeNetFast(g, prices, usage, lp, epsilon, defaultThreshold(), rn);
  }
  // Round boundary: the settled, whole-grid usage snapshot for this round
  // is final now (every net that was going to move this round already
  // has). This is the one place per fast-tier round where updateHistory
  // may run -- never mid-round, never per-net, so "over capacity" always
  // means "over capacity in the fully negotiated state of this round,"
  // not a transient partial-round reading.
  updateHistory(g, prices, usage, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
  advancePresentDemand(prices, usage);
  long long overflow = totalOverflow(g, usage);
  rep.roundsRun = round + 1;
  if (trace)
  {
    std::cerr << "fast round " << round << " overflow " << overflow;
    if (prices.model == CostModel::kPresentDemand) {
      std::cerr << " (pd next iter " << prices.pdIter << ", wl " << pdWl(prices) << ")";
    }
    std::cerr << "\n";
  }
  if (overflow < rep.bestOverflow) {
    rep.bestOverflow = overflow;
    rep.bestRound = round;
    rep.nets = nets;
    roundsSinceImprovement = 0;
  } else {
    ++roundsSinceImprovement;
  }
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    return std::optional<RunReport>(rep);
  }
  if (roundsSinceImprovement >= kFastPatience) {
    break;
  }
}
  return std::nullopt;
}

// route, part 6: Rebuild usage/nets to match the fast tier's best snapshot before the
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> void routePart6(T0 &epsilon, T1 &histStep, T2 &histMode, T3 &histFactor, T4 &streakThreshold, T5 &scaleByOverflow, T6 &relaxEnabled, T7 &ratioExponent, T8 &exponentEscalation, T9 &g, T10 &rep, T11 &prices, T12 &usage, T13 &lp, T14 &nets, T15 &patternOn, T16 &deltaBest) {
  if (!deltaBest && rep.nets.empty()) {
    rep.nets = nets; // never improved on the initial max; still need output
  }

  // Rebuild usage/nets to match the fast tier's best snapshot before the
  // cleanup pass and escalation touch anything -- the loop may have ended
  // on a later, worse round than its best (see mroute.cpp's identical note).
  if (!deltaBest) {
    nets = rep.nets;
  }
  usage = Usage(g);
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, usage, c);
    }
  }

  if (!patternOn) {
    relaxedCleanup(g, prices, usage, lp, epsilon, rep);
  }
  if (!deltaBest) {
    nets = rep.nets;
  }
  usage = Usage(g);
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, usage, c);
    }
  }
  // The cleanup pass is its own round boundary -- it can move many nets
  // across its (default 30) internal supervised passes, and the usage
  // array above is its final settled state, so history advances once here
  // too rather than either 30 times (noisy, mid-cleanup) or not at all
  // (would let a net that the fast tier never resolved but cleanup also
  // couldn't fix sit at history 1.0 right up to escalation).
  updateHistory(g, prices, usage, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
  advancePresentDemand(prices, usage);
}

// route, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void routePart7(T0 &g, T1 &usage, T2 &nets, T3 &deltaBest, T4 &slowBest) {
  for (RoutedNet &rn : nets) {
    if (!rn.giant && netOverflowed(g, usage, rn)) {
      if (deltaBest) {
        slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
      }
      rn.escalated = true;
    }
  }
}

// route, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3> void routePart8(T0 &trace, T1 &nets, T2 &roundsSinceImprovement, T3 &initialEscalated) {
  for (const RoutedNet &rn : nets) {
    if (rn.escalated) {
      ++initialEscalated;
    }
  }
  if (trace) {
    std::cerr << "escalating " << initialEscalated << " of " << nets.size() << " nets\n";
  }
  memTrace("escalation (rep.nets is the best snapshot)", &nets);

  roundsSinceImprovement = 0;
}

// routeLambdaSlowOverStep: the body of the helper slowOverStep of route.
template <class T0, class T1, class T2> auto routeLambdaSlowOverStep(T0 &rep, T1 &prices, T2 &trace, int next, long long overflow) {
  if (gSlowOver.slack < 0 || rep.slowOverRound >= 0 || overflow > gSlowOver.below) {
    return;
  }
  prices.overSlack = gSlowOver.slack;
  rep.slowOverRound = next;
  if (trace) {
    std::cerr << "slow tier over-capacity cost: from round " << next << " (2D overflow " << overflow
              << "), demand priced at most capacity + " << gSlowOver.slack << " x capacity\n";
  }
}

// route, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3> void routePart9(T0 &g, T1 &usage, T2 &slowCut, T3 &slowOverStep) {
  slowOverStep(0, slowCut.realOverflow(g, usage));
}

// routeLambdaQuotaStep: the body of the helper quotaStep of route.
template <class T0, class T1> auto routeLambdaQuotaStep(T0 &trace, T1 &quotaOn, int next, long long overflow) {
  if (gSlowBatchSearches <= 0 || quotaOn || overflow > gSlowBatchSearchesBelow) {
    return;
  }
  quotaOn = true;
  if (trace && gSlowBatchSearchesBelow != std::numeric_limits<long long>::max()) {
    std::cerr << "slow tier search quota: from round " << next << " (2D overflow " << overflow << " <= "
              << gSlowBatchSearchesBelow << "), batches hold at least " << gSlowBatchSearches
              << " nets that need a search\n";
  }
}

// route, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3> void routePart10(T0 &g, T1 &usage, T2 &slowCut, T3 &quotaStep) {
  quotaStep(0, slowCut.realOverflow(g, usage));
}

// routePart11Case, part 1: the per-net body of pd37route's loop from its overflow check on,
struct RoutePart11CasePart1Part1CaseBatchOut {
  int accepted = 0, rejected = 0, keptWorse = 0, margin = -1;
  bool ran = false;
};

// routePart11CasePart1Part1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart1Part1CasePart1(T0 &g, T1 &prices, T2 &usage, T3 &nets, T4 &deltaBest, T5 &slowBest) {
  if (prices.model == CostModel::kLambda) {
    fail("PD38ROUTE_SLOW_BATCH needs a present-demand cost (lambda prices are not read through the live usage)");
  }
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

// routePart11CasePart1Part1Case, part 2: the next statements of the test
template <class T0, class T1, class T2> void routePart11CasePart1Part1CasePart2(T0 &g, T1 &nets, T2 &cand) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant && nets[i].escalated) {
      cand.push_back(i);
    }
  }
  if (gSlowSpread > 0) {
    cand = spreadByTile(g, nets, cand, gSlowSpread);
  }
}
