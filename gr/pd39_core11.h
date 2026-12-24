// pd39_core11.h -- part 11 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 9985-10759 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// A list schedule of a dependency graph, simulated on measured task times.
struct DagSimulation {
  using Ev = std::pair<double, uint32_t>; ///< Ev: an event, a task's finish time and its position
  const CommutingDagPlan &plan;           ///< the graph's plan
  std::priority_queue<uint32_t, std::vector<uint32_t>, DagReadyOrder> ready; ///< the positions ready to run
  std::vector<uint32_t> waiting = {plan.indeg.begin(), plan.indeg.end()};    ///< per position: the predecessors it is waiting for
  std::priority_queue<Ev, std::vector<Ev>, std::greater<Ev>> running = {};   ///< the running tasks, the first to finish on top

  /// Makes ready every position that waits for nothing at the start.
  void readyFirst() {
    for (size_t k = 0; k < plan.n; ++k) {
      if (waiting[k] == 0) {
        ready.push(static_cast<uint32_t>(k));
      }
    }
  }
  /// Releases the successors of a finished position.
  void release(uint32_t k) {
    for (uint32_t e = plan.succStart[k]; e < plan.succStart[k + 1]; ++e) {
      if (--waiting[plan.succ[e]] == 0) {
        ready.push(plan.succ[e]);
      }
    }
  }
};

// pd39route (Part 132), PD37ROUTE_BATCH_TRACE only: list scheduling replayed
// on measured task times -- `threads` workers, each idle one taking the best
// ready position under `order` -- so schedules can be compared free of the
// machine's other load. Returns the simulated finish time.
inline double simulateDagSchedule(const CommutingDagPlan &plan, const std::vector<float> &taskTime, int threads,
                           const DagReadyOrder &order, std::vector<double> *busyTime = nullptr) {
  DagSimulation sim{plan, std::priority_queue<uint32_t, std::vector<uint32_t>, DagReadyOrder>(order)};
  sim.readyFirst();
  double now = 0;
  int idle = std::max(1, threads);
  for (size_t done = 0; done < plan.n; ++done) {
    while (idle > 0 && !sim.ready.empty()) {
      const uint32_t k = sim.ready.top();
      sim.ready.pop();
      sim.running.push({now + taskTime[k], k});
      --idle;
    }
    if (sim.running.empty()) {
      break; // unreachable for a valid graph
    }
    const DagSimulation::Ev ev = sim.running.top();
    sim.running.pop();
    if (busyTime) { // time spent with each number of busy workers
      busyTime->resize(static_cast<size_t>(std::max(1, threads)) + 1, 0.0);
      (*busyTime)[sim.running.size() + 1] += ev.first - now;
    }
    now = ev.first;
    ++idle;
    sim.release(ev.second);
  }
  return now;
}

/// A dependency graph's predecessors in compressed form: position k's are pred[start[k]] to pred[start[k + 1]].
struct DagPredecessors {
  std::vector<uint32_t> start; ///< per position: the start of its predecessors
  std::vector<uint32_t> pred;  ///< the predecessors (pred), each position's sorted

  /// Finds the DAG predecessors: for every cell a position uses, the last position before it that used the cell.
  DagPredecessors(size_t n, size_t nCells, const CellsOfFn &cellsOf) : start(n + 1, 0) {
    std::vector<int64_t> last(nCells, -1);
    std::vector<uint32_t> mine, cellsK;
    for (size_t k = 0; k < n; ++k) {
      mine.clear();
      cellsK.clear();
      cellsOf(k, cellsK);
      for (uint32_t c : cellsK) {
        int64_t &l = last[c];
        if (l >= 0 && static_cast<size_t>(l) != k) {
          mine.push_back(static_cast<uint32_t>(l));
        }
        l = static_cast<int64_t>(k);
      }
      std::sort(mine.begin(), mine.end());
      mine.erase(std::unique(mine.begin(), mine.end()), mine.end());
      pred.insert(pred.end(), mine.begin(), mine.end());
      start[k + 1] = static_cast<uint32_t>(pred.size());
    }
  }
  /// PD37ROUTE_BATCH_TRACE=1: reports the longest dependency chain (positions) --
  /// the speedup's ceiling is n / chain at equal work. Diagnostics only.
  void reportChain() const {
    const size_t n = start.size() - 1;
    std::vector<uint32_t> depth(n, 1);
    uint32_t longest = n ? 1 : 0;
    for (size_t k = 0; k < n; ++k) {
      for (uint32_t e = start[k]; e < start[k + 1]; ++e) {
        depth[k] = std::max(depth[k], depth[pred[e]] + 1);
      }
      longest = std::max(longest, depth[k]);
    }
    std::cerr << "dependency graph: " << n << " positions, " << pred.size() << " edges, longest chain " << longest
              << " (n / chain " << (longest ? static_cast<double>(n) / longest : 0.0) << ")\n";
  }
};

/// Turns the predecessors round: fills the plan's successors (compressed) from them.
inline void fillDagSuccessors(const DagPredecessors &p, CommutingDagPlan &plan) {
  plan.succStart.assign(plan.n + 1, 0);
  plan.succ.resize(p.pred.size());
  for (uint32_t q : p.pred) {
    ++plan.succStart[q + 1];
  }
  for (size_t k = 0; k < plan.n; ++k) {
    plan.succStart[k + 1] += plan.succStart[k];
  }
  std::vector<uint32_t> fill(plan.succStart.begin(), plan.succStart.end() - 1);
  for (size_t k = 0; k < plan.n; ++k) {
    for (uint32_t e = p.start[k]; e < p.start[k + 1]; ++e) {
      plan.succ[fill[p.pred[e]]++] = static_cast<uint32_t>(k);
    }
  }
}

inline CommutingDagPlan buildCommutingDag(size_t n, size_t nCells, const CellsOfFn &cellsOf) {
  const auto tBuild0 = std::chrono::steady_clock::now(); // pd38route: PD37ROUTE_BATCH_TRACE timing
  const DagPredecessors p(n, nCells, cellsOf);
  const bool trace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  if (trace) {
    p.reportChain();
  }
  CommutingDagPlan plan;
  plan.n = n;
  plan.edges = p.pred.size();
  plan.indeg.resize(n); // the remaining-dependency counts
  for (size_t k = 0; k < n; ++k) {
    plan.indeg[k] = p.start[k + 1] - p.start[k];
  }
  fillDagSuccessors(p, plan);
  if (trace) {
    std::cerr << "dependency graph: build "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - tBuild0).count() << " s\n";
  }
  return plan;
}

#include "pd39_dag_run.h"

/// pd37route: the pattern stage's batch coloring. Pieces (by coarse-cell
/// box, in order) go to the first batch none of whose pieces shares a cell
/// with them. patternColorFirstFit is pd36route's scan (every batch's
/// occupancy grid, first free); patternColorBatches gets the same answer
/// from a bitset of occupied batches per cell -- the first zero bit of the
/// OR over the piece's cells -- without a grid per batch.
struct PatternCellBox {
  int cx0, cy0, cx1, cy1; ///< its corners in cells, both included: (cx0, cy0) and (cx1, cy1)
};
/// Whether box b is free in the occupied cells occ of a batch, cw cells to a row.
inline bool boxFree(const std::vector<char> &occ, const PatternCellBox &b, int cw) {
  for (int cy = b.cy0; cy <= b.cy1; ++cy) {
    for (int cx = b.cx0; cx <= b.cx1; ++cx) {
      if (occ[static_cast<size_t>(cy) * cw + cx]) {
        return false;
      }
    }
  }
  return true;
}

inline std::vector<std::vector<int>> patternColorFirstFit(const std::vector<PatternCellBox> &bx, int cw, int ch) {
  std::vector<std::vector<int>> batches;
  std::vector<std::vector<char>> occ;
  for (size_t j = 0; j < bx.size(); ++j) {
    const PatternCellBox &b = bx[j];
    size_t chosen = batches.size();
    for (size_t bi = 0; bi < batches.size() && chosen == batches.size(); ++bi) {
      if (boxFree(occ[bi], b, cw)) {
        chosen = bi;
      }
    }
    if (chosen == batches.size()) {
      batches.emplace_back();
      occ.emplace_back(static_cast<size_t>(cw) * ch, 0);
    }
    batches[chosen].push_back(static_cast<int>(j));
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        occ[chosen][static_cast<size_t>(cy) * cw + cx] = 1;
      }
    }
  }
  return batches;
}
/// Per cell of the pattern stage's grid, the batches that already use it, as bits.
struct PatternCellBits {
  int cw;                     ///< cw: the grid's width in cells
  size_t cells;               ///< its cells
  size_t W = 4;               ///< words per cell (capacity 64 W batches); doubled as needed
  std::vector<uint64_t> bits; ///< bits: W words per cell

  /// An empty grid of cell bits, one bit per pattern batch.
  PatternCellBits(int width, int height) : cw(width), cells(static_cast<size_t>(width) * height), bits(cells * W, 0) {}

  /// Where (at) the words start of a cell.
  size_t at(int cx, int cy) const { return (static_cast<size_t>(cy) * cw + cx) * W; }

  /// The batches that use any cell of the box, `words` words of them, into `u`.
  void gather(const PatternCellBox &b, size_t words, std::vector<uint64_t> &u) const {
    u.assign(words, 0);
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        const uint64_t *row = &bits[at(cx, cy)];
        for (size_t w = 0; w < words && w < W; ++w) {
          u[w] |= row[w];
        }
      }
    }
  }

  /// Marks every cell of the box with a batch.
  void mark(const PatternCellBox &b, size_t batch) {
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        bits[at(cx, cy) + batch / 64] |= uint64_t(1) << (batch % 64);
      }
    }
  }

  /// Grows: doubles every cell's words, keeping its bits.
  void grow() {
    std::vector<uint64_t> wider(cells * W * 2, 0);
    for (size_t c = 0; c < cells; ++c) {
      std::copy(bits.begin() + c * W, bits.begin() + (c + 1) * W, wider.begin() + c * W * 2);
    }
    bits.swap(wider);
    W *= 2;
  }
};

/// The first of `n` batches whose bit in `used` is clear, or n.
inline size_t firstFreeBatch(const std::vector<uint64_t> &used, size_t n) {
  for (size_t w = 0; w < used.size(); ++w) {
    if (~used[w]) {
      return std::min(n, w * 64 + static_cast<size_t>(__builtin_ctzll(~used[w])));
    }
  }
  return n;
}

/// Puts each box in the first batch none of whose boxes shares a cell with it.
inline std::vector<std::vector<int>> patternColorBatches(const std::vector<PatternCellBox> &bx, int cw, int ch) {
  PatternCellBits cellBits(cw, ch);
  std::vector<std::vector<int>> batches;
  std::vector<uint64_t> used;
  for (size_t j = 0; j < bx.size(); ++j) {
    const size_t nb = batches.size();
    cellBits.gather(bx[j], nb / 64 + 1, used);
    const size_t chosen = firstFreeBatch(used, nb);
    if (chosen == nb) {
      batches.emplace_back();
      if (nb + 1 > cellBits.W * 64) {
        cellBits.grow();
      }
    }
    batches[chosen].push_back(static_cast<int>(j));
    cellBits.mark(bx[j], chosen);
  }
  return batches;
}

/// pd38route: PD38ROUTE_FRAMES=<dir> -- frames for a video trace of the run
/// (read only: routes are unchanged). Each frame is the 2D congestion map,
/// the router's own 2D view: per GCell, the worst of its four 2D edges by
/// usage / capacity (layers summed), mean-pooled into blocks so the longer
/// side has at most PD38ROUTE_FRAME_SIDE (640) tiles, and the share of each
/// block's GCells whose usage changed since the previous frame. File:
/// "GRMAP2\0\0", int32 nx, ny, nx*ny float ratio, nx*ny uint8 class (grmap's
/// classes), nx*ny float activity in [0, 1]. frames.tsv lists each frame:
/// index, file, stage, label, seconds since the start, 2D overflow, changed
/// GCells. PD38ROUTE_FRAME_SPLIT (12): pieces of the pattern stage's first
/// round per frame (its dependency graph runs in that many consecutive
/// slices: a prefix of the order holds every dependency of its positions,
/// so the routes are the same).
struct FrameDumper {
  bool on = false; ///< whether frames are written (on)
  std::string dir; ///< the folder (dir) they go to
  int side = 640, split = 12, idx = 0; ///< most tiles on the longer side, pattern pieces' slices per round (split), and the next frame's number (idx)
  int bs = 1, pnx = 0, pny = 0; ///< the block size in GCells (bs) and the frame's size in blocks (pnx, pny)
  std::chrono::steady_clock::time_point t0; ///< the run's start time (t0)
  std::vector<int64_t> prevSum; ///< the previous frame's usage per GCell, layers summed (prev sum)
  std::ofstream index; ///< the index of frames, frames.tsv
  /// tier 2 channels, per pooled tile (fNNNN.ch beside each frame): vias per GCell, the
  /// usage-weighted mean metal layer (1-based), how far that mean moved since the last
  /// 3D frame, maze searches covering the tile this round, nets carried (conflicts) here.
  std::vector<float> chVia, chLayer, chShift, chSearch, chConflict;
  std::vector<float> prevLayer; ///< previous layer's value per GCell
  /// Ensures the channels (ch) are allocated.
  void ensureCh() {
    if (chVia.empty()) {
      const size_t pn = static_cast<size_t>(pnx) * pny;
      chVia.assign(pn, 0);
      chLayer.assign(pn, 0);
      chShift.assign(pn, 0);
      chSearch.assign(pn, 0);
      chConflict.assign(pn, 0);
    }
  }
  /// Paints a box on a channel: adds one to every block it touches.
  void paint(std::vector<float> &ch, const RoutingGrid &g, int x0, int y0, int x1, int y1) {
    if (!on) {
      return;
    }
    init(g);
    ensureCh();
    x0 = std::max(0, x0) / bs;
    y0 = std::max(0, y0) / bs;
    x1 = std::min(g.nx - 1, x1) / bs;
    y1 = std::min(g.ny - 1, y1) / bs;
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        ch[static_cast<size_t>(y) * pnx + x] += 1.0f;
      }
    }
  }
  /// per GCell: vias through it, and the mean layer of its wire (< 0: none)
  void setLayerInfo(const RoutingGrid &g, const std::vector<float> &via, const std::vector<float> &layer) {
    init(g);
    ensureCh();
    const size_t pn = static_cast<size_t>(pnx) * pny;
    std::vector<double> vs(pn, 0), ls(pn, 0), sh(pn, 0);
    std::vector<int> cells(pn, 0), lc(pn, 0), sc(pn, 0);
    const bool first = prevLayer.empty();
    if (first) {
      prevLayer.assign(layer.size(), -1.0f);
    }
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        const size_t gi = static_cast<size_t>(y) * g.nx + x, o = static_cast<size_t>(y / bs) * pnx + x / bs;
        vs[o] += via[gi];
        ++cells[o];
        if (layer[gi] >= 0) {
          ls[o] += layer[gi];
          ++lc[o];
        }
        if (layer[gi] >= 0 && !first && prevLayer[gi] >= 0) {
          sh[o] += std::fabs(layer[gi] - prevLayer[gi]);
          ++sc[o];
        }
        prevLayer[gi] = layer[gi];
      }
    }
    for (size_t o = 0; o < pn; ++o) {
      chVia[o] = cells[o] ? static_cast<float>(vs[o] / cells[o]) : 0;
      chLayer[o] = lc[o] ? static_cast<float>(ls[o] / lc[o]) : 0;
      chShift[o] = sc[o] ? static_cast<float>(sh[o] / sc[o]) : 0;
    }
  }
  /// Writes the channels to a file.
  void writeChannels(const std::string &name) {
    ensureCh();
    std::ofstream f(dir + "/" + name, std::ios::binary);
    if (!f) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/" + name);
    }
    const char magic[8] = {'G', 'R', 'C', 'H', '1', 0, 0, 0};
    f.write(magic, 8);
    int32_t dims[3] = {pnx, pny, 5};
    f.write(reinterpret_cast<const char *>(dims), sizeof dims);
    const char *names[5] = {"via", "layer", "shift", "search", "conflict"};
    for (const char *nm : names) {
      char buf[16] = {0};
      std::strncpy(buf, nm, 15);
      f.write(buf, 16);
    }
    for (const std::vector<float> *c : {&chVia, &chLayer, &chShift, &chSearch, &chConflict}) {
      f.write(reinterpret_cast<const char *>(c->data()), static_cast<std::streamsize>(c->size() * sizeof(float)));
    }
    std::fill(chShift.begin(), chShift.end(), 0.0f); // per-step channels start fresh
    std::fill(chSearch.begin(), chSearch.end(), 0.0f);
    std::fill(chConflict.begin(), chConflict.end(), 0.0f);
  }
  /// Sets the frame size and opens the index, once (init).
  void init(const RoutingGrid &g) {
    if (!on || pnx) {
      return;
    }
    bs = std::max(1, (std::max(g.nx, g.ny) + side - 1) / side);
    pnx = (g.nx + bs - 1) / bs;
    pny = (g.ny + bs - 1) / bs;
    index.open(dir + "/frames.tsv");
    if (!index) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/frames.tsv");
    }
    index << "index\tfile\tstage\tlabel\tseconds\toverflow2d\tchanged\n";
  }
  /// One GCell's load over its up to four edges.
  struct CellLoad {
    double worst = 0;    ///< the worst: the highest usage ratio (3 for usage without capacity)
    int64_t used = 0;    ///< used: the usage summed
    bool blocked = true; ///< blocked: whether no edge has capacity or usage

    /// Adds one edge of usage u and capacity c.
    void add(long long u, long long c) {
      used += u;
      if (c > 0) {
        blocked = false;
        worst = std::max(worst, static_cast<double>(u) / static_cast<double>(c));
      } else if (u > 0) {
        blocked = false;
        worst = 3.0;
      }
    }
  };

  /// The load of GCell (x, y); the edge functions are those of frame().
  template <class UH, class CH, class UV, class CV>
  static CellLoad cellLoad(const RoutingGrid &g, int x, int y, const UH &uh, const CH &ch, const UV &uv, const CV &cv) {
    CellLoad load;
    const size_t h = static_cast<size_t>(y) * (g.nx - 1) + x, v = static_cast<size_t>(y) * g.nx + x;
    if (x + 1 < g.nx) {
      load.add(uh(h), ch(h));
    }
    if (x > 0) {
      load.add(uh(h - 1), ch(h - 1));
    }
    if (y + 1 < g.ny) {
      load.add(uv(v), cv(v));
    }
    if (y > 0) {
      load.add(uv(v - g.nx), cv(v - g.nx));
    }
    return load;
  }

  /// The usage over capacity of one direction's n edges.
  template <class U, class C> static long long overflowOf(size_t n, const U &use, const C &cap) {
    long long over = 0;
    for (size_t i = 0; i < n; ++i) {
      over += std::max(0LL, static_cast<long long>(use(i)) - static_cast<long long>(cap(i)));
    }
    return over;
  }

  /// One frame's figures, pooled over blocks of GCells.
  struct FramePool {
    std::vector<double> sum;  ///< per block, its GCells' worst usage ratios summed
    std::vector<int> cnt;     ///< per block, the count of GCells that are not blocked (cnt)
    std::vector<int> changed; ///< per block, the GCells whose usage changed since the last frame
    long long overflow = 0;   ///< the design's 2D overflow
    long long nChanged = 0;   ///< all the GCells that changed
  };

  /// Writes one frame. uh(i), ch(i): usage and capacity of 2D horizontal edge i (= hIndex(x, y, 0)); uv, cv likewise.
  template <class UH, class CH, class UV, class CV>
  void frame(const RoutingGrid &g, const std::string &stage, const std::string &label, UH uh, CH ch, UV uv, CV cv) {
    if (!on) {
      return;
    }
    init(g);
    const size_t n = static_cast<size_t>(g.nx) * g.ny, pn = static_cast<size_t>(pnx) * pny;
    FramePool p{std::vector<double>(pn, 0.0), std::vector<int>(pn, 0), std::vector<int>(pn, 0)};
    const bool first = prevSum.empty();
    prevSum.resize(n, 0);
    for (size_t gi = 0; gi < n; ++gi) {
      const int x = static_cast<int>(gi % g.nx), y = static_cast<int>(gi / g.nx);
      const size_t o = static_cast<size_t>(y / bs) * pnx + x / bs;
      const CellLoad load = cellLoad(g, x, y, uh, ch, uv, cv);
      p.sum[o] += load.blocked ? 0.0 : std::min(3.0, load.worst);
      p.cnt[o] += !load.blocked;
      const bool moved = !first && load.used != prevSum[gi];
      p.changed[o] += moved;
      p.nChanged += moved;
      prevSum[gi] = load.used;
    }
    p.overflow = overflowOf(h2dCount(g), uh, ch) + overflowOf(v2dCount(g), uv, cv);
    emitFrame(g, stage, label, p);
  }
  /// A usage ratio's class, 0 (up to half full) to 5 (over capacity).
  static uint8_t ratioClass(double q) { return q > 1 + 1e-9 ? 5 : q > 1 - 1e-9 ? 4 : q >= 0.9 ? 3 : q > 0.75 ? 2 : q > 0.5 ? 1 : 0; }

  /// Writes the grid file `name`: each block's mean worst ratio, its class (6: blocked) and its activity.
  void writeGrid(const RoutingGrid &g, const std::string &name, const FramePool &p) {
    const size_t pn = static_cast<size_t>(pnx) * pny;
    std::vector<float> ratio(pn, 0.0f), act(pn, 0.0f);
    std::vector<uint8_t> cls(pn, 6);
    for (size_t o = 0; o < pn; ++o) {
      int bx = static_cast<int>(o % pnx), by = static_cast<int>(o / pnx);
      int gw = std::min(bs, g.nx - bx * bs), gh = std::min(bs, g.ny - by * bs);
      act[o] = static_cast<float>(p.changed[o]) / static_cast<float>(std::max(1, gw * gh));
      if (p.cnt[o]) {
        const double q = p.sum[o] / p.cnt[o];
        ratio[o] = static_cast<float>(q);
        cls[o] = ratioClass(q);
      }
    }
    std::ofstream f(dir + "/" + name, std::ios::binary);
    if (!f) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/" + name);
    }
    const char magic[8] = {'G', 'R', 'M', 'A', 'P', '2', 0, 0};
    f.write(magic, 8);
    int32_t dims[2] = {pnx, pny};
    f.write(reinterpret_cast<const char *>(dims), sizeof dims);
    f.write(reinterpret_cast<const char *>(ratio.data()), static_cast<std::streamsize>(pn * sizeof(float)));
    f.write(reinterpret_cast<const char *>(cls.data()), static_cast<std::streamsize>(pn));
    f.write(reinterpret_cast<const char *>(act.data()), static_cast<std::streamsize>(pn * sizeof(float)));
  }

  /// Emits one frame: its grid and channel files and its line of the index.
  void emitFrame(const RoutingGrid &g, const std::string &stage, const std::string &label, const FramePool &p) {
    char name[32], cname[32];
    std::snprintf(name, sizeof name, "f%04d.grid", idx);
    std::snprintf(cname, sizeof cname, "f%04d.ch", idx);
    writeGrid(g, name, p);
    writeChannels(cname);
    index << idx << "\t" << name << "\t" << stage << "\t" << label << "\t"
          << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << "\t" << p.overflow << "\t"
          << p.nChanged << "\n";
    index.flush();
    ++idx;
  }
  /// Writes a frame of the 2D usage.
  void frame2D(const RoutingGrid &g, const Usage &u, const std::string &stage, const std::string &label) {
    frame(g, stage, label, [&](size_t i) { return static_cast<long long>(u.h[i]); },
          [&](size_t i) { return static_cast<long long>(u.capH[i]); },
          [&](size_t i) { return static_cast<long long>(u.v[i]); },
          [&](size_t i) { return static_cast<long long>(u.capV[i]); });
  }
};
FrameDumper gFrames;

// pd36route, self-tests only: 0 = the incremental refresh, 1 = a full
// refresh before every batch (pd35route), 2 = no refresh after the round's
// first batch (stale costs: proves the fixture depends on the refresh).
int gPatternRefreshTest = 0;
// pd38route: PD38ROUTE_PATTERN_DAG=1 runs each round's batches (in their
// order) on the commuting dependency graph instead of batch by batch.
bool gPatternDag = false;
