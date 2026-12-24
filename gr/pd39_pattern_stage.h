// pd39_pattern_stage.h -- the 2D pattern stage: every two-pin piece on its cheapest L or Z, in rounds; split out of pd39_core12.h in
// Part 298 (2026-12-23), where it became one structure instead of functions passing its variables along. Included once, by
// pd39_core12.h, at the place the code used to stand; not a standalone header.

#pragma once

/// The pattern stage's state, and its rounds.
struct PatternStage {
  using Clock = std::chrono::steady_clock; ///< the clock its times are read from (Clock)
  const RoutingGrid &g;                 ///< the grid
  std::vector<RoutedNet> &nets;         ///< the nets
  Usage &usage;                         ///< the live usage
  Prices &prices;                       ///< the prices
  const PatternStageSettings &ps;       ///< the stage's settings (ps)
  const bool trace;                     ///< whether to write the trace
  gpu::IPatternBackend *const backend;  ///< the backend that solves the batches
  const bool onCpu;                     ///< whether that is the CPU's own solver
  const bool timed;                     ///< PD37ROUTE_BATCH_TRACE: whether the times are printed
  const int amount = 1 + g.minSpacing[0]; ///< the amount of capacity one net takes
  const int cw = (g.nx + ps.cell - 1) / ps.cell; ///< the coarse grid's width in cells (cw)
  const int ch = (g.ny + ps.cell - 1) / ps.cell; ///< the coarse grid's height in cells (ch)
  PatternStageReport rep = {};          ///< the report (rep)
  std::vector<PatternStage2DPiece> pieces = {}; ///< all the pieces
  std::vector<int> dirty = {};          ///< the edges whose usage changed since the last refresh (dirty)
  gpu::PatternGrid pg = {};             ///< the pattern grid (pg): every edge's quantized cost
  long long best = std::numeric_limits<long long>::max(); ///< the best round's overflow
  std::vector<std::vector<int>> bestEdges = {}; ///< each piece's edges in the best round
  std::vector<char> changed = {};       ///< pd37route: per piece, whether it changed since the best round
  PatternTimes times = {};              ///< the times by phase
  bool fullRefresh = true;              ///< whether the next refresh must cover every edge (full)

  /// Prepares the stage: cuts the nets into pieces and sizes the pattern grid.
  void prepare(Clock::time_point t0) {
    rep.backend = backend->name();
    for (int i = 0; i < static_cast<int>(nets.size()); ++i) {
      const RoutedNet &rn = nets[i];
      for (size_t k = 0; !rn.giant && k < rn.mst.size(); ++k) {
        const Point &a = rn.pts[rn.mst[k].first], &b = rn.pts[rn.mst[k].second];
        if (!(a.x == b.x && a.y == b.y)) {
          pieces.push_back({i, a, b, {}});
        }
      }
    }
    rep.pieces = pieces.size();
    gFrames.frame2D(g, usage, "start", "nets read, trees built: " + std::to_string(pieces.size()) + " pieces to route");
    pg.nx = g.nx;
    pg.ny = g.ny;
    pg.h.assign(static_cast<size_t>(g.nx - 1) * g.ny, 0);
    pg.v.assign(static_cast<size_t>(g.nx) * (g.ny - 1), 0);
    changed.assign(pieces.size(), 1);
    if (timed) {
      std::cerr << "pattern stage trace: setup " << PatternTimes::lap(t0) << " s\n";
    }
  }

  /// Runs the rounds until nothing overflows.
  void run() {
    for (int round = 0; round < ps.rounds && runRound(round); ++round) {
    }
    if (timed) {
      times.print();
    }
  }

  /// Reroutes the pieces of round `round`; returns whether another round is needed.
  bool runRound(int round) {
    Clock::time_point t = Clock::now();
    const std::vector<int> todo = listPieces(round);
    if (todo.empty()) {
      return false;
    }
    times.scan += PatternTimes::lap(t);
    std::vector<PatternCellBox> cellBoxes;
    cellBoxes.reserve(todo.size());
    for (int k : todo) {
      const PatternStage2DPiece &p = pieces[k];
      cellBoxes.push_back({std::min(p.a.x, p.b.x) / ps.cell, std::min(p.a.y, p.b.y) / ps.cell, std::max(p.a.x, p.b.x) / ps.cell,
                           std::max(p.a.y, p.b.y) / ps.cell});
    }
    const std::vector<std::vector<int>> pos = patternColorBatches(cellBoxes, cw, ch); // positions in the list of pieces to do
    times.color += PatternTimes::lap(t);
    // pd36route: a full refresh once per round (the round boundary moves
    // every price), then only the edges whose usage changed -- the
    // previous batch's new routes and this batch's ripped-up ones. The
    // costs read nothing else that changes within a round, and on layer
    // 0 an edge's tile index is its index in pg, so pg holds exactly what
    // a full refresh would. Only when the prices read another usage than
    // this one (never, in route()) does every batch refresh in full.
    const bool incremental = prices.live == &usage || prices.model == CostModel::kLambda;
    const bool dag = gPatternDag && onCpu && incremental && gPatternRefreshTest == 0;
    if (dag) {
      solveAsGraph(todo, cellBoxes, pos, round);
    } else {
      fullRefresh = true;
      for (const std::vector<int> &batch : pos) {
        solveBatch(todo, batch, incremental);
      }
    }
    return endRound(round, todo.size(), pos.size(), dag);
  }

  /// Whether a piece crosses an edge over capacity (is overflowed).
  bool isOverflowed(const PatternStage2DPiece &p) const {
    return std::any_of(p.edges.begin(), p.edges.end(), [&](int code) {
      const size_t idx = static_cast<size_t>(code >> 1);
      return (code & 1) ? usage.v[idx] > usage.capV[idx] : usage.h[idx] > usage.capH[idx];
    });
  }

  /// The pieces a round reroutes: all in round 0, then the overflowed ones.
  std::vector<int> listPieces(int round) const {
    // pd37route: the overflow test reads usage only; flags on the pool,
    // then collected in piece order.
    std::vector<char> over(pieces.size(), 1);
    if (round > 0 && gThreads > 1) {
      workerPool().run(pieces.size(), [&](size_t k) { over[k] = isOverflowed(pieces[k]) ? 1 : 0; });
    } else if (round > 0) {
      std::transform(pieces.begin(), pieces.end(), over.begin(), [&](const PatternStage2DPiece &p) { return isOverflowed(p) ? 1 : 0; });
    }
    std::vector<int> todo;
    for (int k = 0; k < static_cast<int>(pieces.size()); ++k) {
      if (over[k]) {
        todo.push_back(k);
      }
    }
    return todo;
  }

  /// The quantized cost of the edge `code` names, set from the prices.
  void refreshEdge(int code) {
    const size_t idx = static_cast<size_t>(code >> 1);
    if (code & 1) {
      pg.v[idx] = gpu::quantizeCost(wireCostV(prices, idx, amount));
    } else {
      pg.h[idx] = gpu::quantizeCost(wireCostH(prices, idx, amount));
    }
  }

  /// Sets every quantized edge cost (refreshes all), in row blocks on the pool.
  void refreshAll() {
    workerPool().run(static_cast<size_t>(g.ny), [&](size_t yy) {
      const int y = static_cast<int>(yy);
      for (int x = 0; x + 1 < g.nx; ++x) {
        const size_t i = static_cast<size_t>(y) * (g.nx - 1) + x;
        pg.h[i] = gpu::quantizeCost(wireCostH(prices, g.hIndex(x, y, 0), amount));
      }
      for (int x = 0; y + 1 < g.ny && x < g.nx; ++x) {
        const size_t i = static_cast<size_t>(y) * g.nx + x;
        pg.v[i] = gpu::quantizeCost(wireCostV(prices, g.vIndex(x, y, 0), amount));
      }
    });
  }

  /// Adds (sign +1) or removes (-1) one net's use of an edge.
  void addEdge(int code, int sign) {
    const size_t idx = static_cast<size_t>(code >> 1);
    ((code & 1) ? usage.v[idx] : usage.h[idx]) += sign * amount;
  }

  /// Sets a piece's edges to those of its candidate route `cand`.
  void setEdges(PatternStage2DPiece &p, int cand) const {
    gpu::forEachCandidateEdge(p.a.x, p.a.y, p.b.x, p.b.y, cand, [&](bool h, int x, int y) {
      const size_t idx = h ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
      p.edges.push_back(static_cast<int>(idx * 2 + (h ? 0 : 1)));
    });
  }

  /// pd38route: the round's pieces as a dependency graph: each runs once the earlier pieces that share a cell with it are done.
  /// With frames on, the first round runs in consecutive slices, with a frame after each.
  void solveAsGraph(const std::vector<int> &todo, const std::vector<PatternCellBox> &cellBoxes, const std::vector<std::vector<int>> &pos,
                    int round) {
    Clock::time_point t = Clock::now();
    refreshAll();
    dirty.clear();
    times.refresh += PatternTimes::lap(t);
    std::vector<uint32_t> seq; // positions in the list of pieces to do, batch by batch
    seq.reserve(todo.size());
    for (const std::vector<int> &bt : pos) {
      seq.insert(seq.end(), bt.begin(), bt.end());
    }
    const size_t slices = (gFrames.on && round == 0) ? static_cast<size_t>(std::max(1, gFrames.split)) : 1;
    for (size_t sl = 0; sl < slices; ++sl) {
      const size_t lo = seq.size() * sl / slices, hi = seq.size() * (sl + 1) / slices;
      auto cellsOf = [&](size_t kk, std::vector<uint32_t> &out) { listCells(cellBoxes[seq[lo + kk]], out); };
      runCommutingDagFn(hi - lo, static_cast<size_t>(cw) * ch, cellsOf, gThreads, [&](size_t kk) { rerouteInPlace(todo[seq[lo + kk]]); });
      if (slices > 1) {
        gFrames.frame2D(g, usage, "pattern stage",
                        "round 0: " + std::to_string(hi) + " of " + std::to_string(seq.size()) + " pieces");
      }
    }
    times.solve += PatternTimes::lap(t);
  }

  /// Lists the coarse cells of a box.
  void listCells(const PatternCellBox &b, std::vector<uint32_t> &out) const {
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        out.push_back(static_cast<uint32_t>(cy * cw + cx));
      }
    }
  }

  /// Reroutes piece pk on the live costs, which it keeps current.
  void rerouteInPlace(int pk) {
    PatternStage2DPiece &p = pieces[pk];
    NetClock netClock(nets[static_cast<size_t>(p.net)].net, kNtPattern); // Part 131
    for (int code : p.edges) {
      addEdge(code, -1);
      refreshEdge(code);
    }
    p.edges.clear();
    static thread_local gpu::CpuLocalPatternBackend local;
    gpu::PatternBatch one;
    addToBatch(one, p);
    gpu::PatternResult r;
    local.solve(pg, one, r);
    setEdges(p, r.best[0]);
    for (int code : p.edges) {
      addEdge(code, +1);
      refreshEdge(code);
    }
    changed[pk] = 1;
  }

  /// Adds a piece's ends to a solver's batch.
  static void addToBatch(gpu::PatternBatch &pb, const PatternStage2DPiece &p) {
    pb.x1.push_back(p.a.x);
    pb.y1.push_back(p.a.y);
    pb.x2.push_back(p.b.x);
    pb.y2.push_back(p.b.y);
  }

  /// Reroutes one batch of pieces (positions in the list of pieces to do) together: rip-up, costs, solve, commit.
  void solveBatch(const std::vector<int> &todo, const std::vector<int> &batch, bool incremental) {
    Clock::time_point t = Clock::now();
    for (int j : batch) {
      changeUsage(pieces[todo[j]], -1);
      pieces[todo[j]].edges.clear();
    }
    times.rip += PatternTimes::lap(t);
    refreshBatch(incremental);
    times.refresh += PatternTimes::lap(t);
    gpu::PatternBatch pb;
    for (int j : batch) {
      addToBatch(pb, pieces[todo[j]]);
    }
    gpu::PatternResult pr;
    solve(pb, pr);
    const double solveTime = PatternTimes::lap(t);
    times.solve += solveTime;
    for (size_t j = 0; !gNetTime.empty() && j < batch.size(); ++j) { // Part 131: the batch's solve, split evenly over its pieces
      addNetTime(nets[static_cast<size_t>(pieces[todo[batch[j]]].net)].net, kNtPattern, solveTime / static_cast<double>(batch.size()));
    }
    // pd37route: each piece's new edge list on its own (the pool when
    // threaded), then its usage added in batch order as before.
    workerPool().run(batch.size(), [&](size_t j) { setEdges(pieces[todo[batch[j]]], pr.best[j]); });
    for (int j : batch) {
      changeUsage(pieces[todo[j]], +1);
      changed[todo[j]] = 1;
    }
    times.commit += PatternTimes::lap(t);
  }

  /// Adds or removes a piece's usage, noting the edges as dirty.
  void changeUsage(const PatternStage2DPiece &p, int sign) {
    for (int code : p.edges) {
      addEdge(code, sign);
      dirty.push_back(code);
    }
  }

  /// Brings the quantized costs up to date before a batch.
  void refreshBatch(bool incremental) {
    if (fullRefresh || !incremental || gPatternRefreshTest == 1) {
      refreshAll();
      fullRefresh = false;
    } else if (gPatternRefreshTest != 2) {
      for (int code : dirty) {
        refreshEdge(code);
      }
    }
    dirty.clear();
  }

  /// Solves a batch. pd37route: each piece's choice reads only pg, so contiguous chunks solve on the pool, each with its own
  /// backend scratch; results land in their own slots.
  void solve(const gpu::PatternBatch &pb, gpu::PatternResult &pr) const {
    const size_t nb = pb.x1.size();
    if (gThreads <= 1 || !onCpu || nb < 64) {
      backend->solve(pg, pb, pr);
      return;
    }
    pr.best.assign(nb, -1);
    pr.cost.assign(nb, 0);
    const size_t chunks = std::min<size_t>(static_cast<size_t>(gThreads) * 4, nb / 16);
    workerPool().run(chunks, [&](size_t c) {
      const size_t b0 = c * nb / chunks, b1 = (c + 1) * nb / chunks;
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
  }

  /// Ends a round: advances the prices, reports, keeps the best; returns whether overflow is left.
  bool endRound(int round, size_t nPieces, size_t nBatches, bool dag) {
    Clock::time_point t = Clock::now();
    advancePresentDemand(prices, usage);
    const long long ov = totalOverflow(g, usage);
    rep.rounds = round + 1;
    if (trace) {
      std::cerr << "pattern round " << round << ": " << nPieces << " pieces in " << nBatches << " batches, 2D overflow " << ov
                << " (per-piece count)\n";
    }
    if (round > 0 || !gFrames.on || !dag) {
      gFrames.frame2D(g, usage, "pattern stage",
                      "round " + std::to_string(round) + ": " + std::to_string(nPieces) + " pieces rerouted");
    }
    times.round += PatternTimes::lap(t);
    if (ov < best) {
      best = ov;
      keepBest();
    }
    times.best += PatternTimes::lap(t);
    return ov != 0;
  }

  /// Keeps this round as the best. pd37route: only the pieces rerouted since the last best are copied (the rest already hold it).
  void keepBest() {
    bestEdges.resize(pieces.size());
    for (size_t k = 0; k < pieces.size(); ++k) {
      if (changed[k]) {
        bestEdges[k] = pieces[k].edges;
        changed[k] = 0;
      }
    }
  }
};

#include "pd39_pattern_wiring.h"
