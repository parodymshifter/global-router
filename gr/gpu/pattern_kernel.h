// pattern_kernel.h -- the batched pattern-routing kernel's contract, shared
// by every backend (CPU reference, Metal, later CUDA). See
// GPU_BACKEND_PLAN.md at the repo root.
//
// Problem: for each 2-pin piece (x1,y1) -> (x2,y2) on a 2D grid whose tile
// edges carry fixed-point integer costs, find the cheapest pattern route
// among a canonical candidate list, and its cost.
//
// Candidates, in this exact order (the order IS the tie-break -- lowest
// index wins -- so every backend must enumerate identically):
//   dx == 0 && dy == 0 : none (best = -1, cost = 0)
//   dx == 0 || dy == 0 : 0 = the straight run
//   otherwise           : 0 = L, horizontal first (row y1 from x1 to x2, then
//                             column x2 from y1 to y2)
//                         1 = L, vertical first (column x1 from y1 to y2,
//                             then row y2 from x1 to x2)
//                         2 .. 2+(|dx|-2) : Z with its vertical jog at column
//                             m, for m strictly between x1 and x2, stepping
//                             from x1 toward x2: row y1 x1->m, column m
//                             y1->y2, row y2 m->x2
//                         then          : Z with its horizontal jog at row m,
//                             m strictly between y1 and y2, stepping from y1
//                             toward y2: column x1 y1->m, row m x1->x2,
//                             column x2 m->y2
//
// Costs are int64 fixed point (kCostOne per unit). Every edge cost must lie
// in [0, kCostMax]; a forbidden edge uses kCostMax. With kCostMax = 2^40 and
// no route longer than 2^20 tile edges, a candidate's sum stays below 2^60
// -- no overflow anywhere, on any backend. Integer addition and comparison
// are exact and order independent, which is what makes CPU and GPU results
// bit-identical (Apple GPUs have no FP64; floats would not be).

#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace gpu {

constexpr int64_t kCostOne = int64_t(1) << 16;
constexpr int64_t kCostMax = int64_t(1) << 40;

// Quantizes a nonnegative double cost to fixed point: monotone (a larger
// double never maps lower), NaN/negative -> 0, huge/inf -> kCostMax.
inline int64_t quantizeCost(double c) {
  if (!(c > 0.0)) {
    return 0;
  }
  double scaled = c * static_cast<double>(kCostOne);
  if (!(scaled < static_cast<double>(kCostMax))) {
    return kCostMax;
  }
  return static_cast<int64_t>(scaled); // truncation is monotone
}

/// The pattern grid: the cost of every tile edge.
struct PatternGrid {
  int nx = 0, ny = 0; ///< its size in tiles, nx and ny
  std::vector<int64_t> h; ///< h: (nx-1) * ny: edge (x,y)-(x+1,y) at y*(nx-1)+x
  std::vector<int64_t> v; ///< nx * (ny-1): edge (x,y)-(x,y+1) at y*nx+x
};

/// A pattern batch: the pieces solved together.
struct PatternBatch {
  std::vector<int32_t> x1, y1, x2, y2; ///< each piece's ends, (x1, y1) and (x2, y2)
  /// The number of pieces (the batch's size).
  size_t size() const { return x1.size(); }
};

/// The pattern result, per piece.
struct PatternResult {
  std::vector<int32_t> best; ///< the best candidate's index, -1 if none
  std::vector<int64_t> cost; ///< the best candidate's cost
};

inline int64_t candidateCount(int dx, int dy) {
  dx = dx < 0 ? -dx : dx;
  dy = dy < 0 ? -dy : dy;
  if (dx == 0 && dy == 0) {
    return 0;
  }
  if (dx == 0 || dy == 0) {
    return 1;
  }
  return 2 + (dx - 1) + (dy - 1);
}

/// Calls f(true, x, y) for each horizontal edge of row y between columns a and c.
template <class F> inline void rowRun(int y, int a, int c, F &f) {
  for (int x = a < c ? a : c; x < (a < c ? c : a); ++x) {
    f(true, x, y);
  }
}

/// Calls f(false, x, y) for each vertical edge of column x (col) between rows a and c.
template <class F> inline void colRun(int x, int a, int c, F &f) {
  for (int y = a < c ? a : c; y < (a < c ? c : a); ++y) {
    f(false, x, y);
  }
}

// Calls f(horizontal, x, y) for every tile edge of candidate k of the piece
// (x1,y1)->(x2,y2), in the canonical order above (horizontal edge (x,y) is
// (x,y)-(x+1,y); vertical is (x,y)-(x,y+1)). Out-of-range k emits nothing.
// This is how a chosen index is committed; its edges' costs sum to exactly
// the cost the backend reported (pattern_selftest checks it).
template <class F> inline void forEachCandidateEdge(int x1, int y1, int x2, int y2, int64_t k, F f) {
  if (k < 0 || (x1 == x2 && y1 == y2) || ((x1 == x2 || y1 == y2) && k > 0)) {
    return;
  }
  const int adx = x1 < x2 ? x2 - x1 : x1 - x2, ady = y1 < y2 ? y2 - y1 : y1 - y2;
  const int sx = x2 > x1 ? 1 : -1, sy = y2 > y1 ? 1 : -1;
  if (k == 0) { // L, horizontal first; on a straight piece one of the two runs is empty
    rowRun(y1, x1, x2, f);
    colRun(x2, y1, y2, f);
  } else if (k == 1) {
    colRun(x1, y1, y2, f);
    rowRun(y2, x1, x2, f);
  } else if (k < 2 + (adx - 1)) {
    int m = x1 + sx * static_cast<int>(k - 1);
    rowRun(y1, x1, m, f);
    colRun(m, y1, y2, f);
    rowRun(y2, m, x2, f);
  } else if (k < 2 + (adx - 1) + (ady - 1)) {
    int m = y1 + sy * static_cast<int>(k - 1 - (adx - 1));
    colRun(x1, y1, m, f);
    rowRun(m, x1, x2, f);
    colRun(x2, m, y2, f);
  }
}

/// The interface of a pattern backend: something that solves a batch.
class IPatternBackend {
public:
  /// Destroys the pattern backend.
  virtual ~IPatternBackend() = default;
  /// The backend's name.
  virtual std::string name() const = 0;
  /// Solves every piece of batch b on grid g into r.
  virtual void solve(const PatternGrid &g, const PatternBatch &b, PatternResult &r) = 0;
};

/// Prefix sums of the edge costs along every row and column: any straight run's cost in one subtraction.
class RunCosts {
public:
  /// Sums the costs (run costs) of grid g.
  explicit RunCosts(const PatternGrid &g)
      : nx(g.nx), ny(g.ny), rowP(static_cast<size_t>(g.nx) * g.ny, 0), colP(static_cast<size_t>(g.nx) * g.ny, 0) {
    for (int y = 0; y < ny; ++y) {
      for (int x = 1; x < nx; ++x) {
        rowP[y * nx + x] = rowP[y * nx + x - 1] + g.h[static_cast<size_t>(y) * (nx - 1) + (x - 1)];
      }
    }
    for (int x = 0; x < nx; ++x) {
      for (int y = 1; y < ny; ++y) {
        colP[static_cast<size_t>(x) * ny + y] = colP[static_cast<size_t>(x) * ny + y - 1] + g.v[static_cast<size_t>(y - 1) * nx + x];
      }
    }
  }
  /// The cost of the run along row y between columns a and c.
  int64_t row(int y, int a, int c) const {
    int lo = a < c ? a : c, hi = a < c ? c : a;
    return rowP[static_cast<size_t>(y) * nx + hi] - rowP[static_cast<size_t>(y) * nx + lo];
  }
  /// The cost of the run along column x (col) between rows a and c.
  int64_t col(int x, int a, int c) const {
    int lo = a < c ? a : c, hi = a < c ? c : a;
    return colP[static_cast<size_t>(x) * ny + hi] - colP[static_cast<size_t>(x) * ny + lo];
  }

private:
  int nx, ny;                      ///< the grid's size, nx and ny
  std::vector<int64_t> rowP, colP; ///< rowP[y*nx + x] = sum of h edges (0..x-1, y); colP[x*ny + y] = sum of v edges (x, 0..y-1)
};

/// The CPU reference: exactly the algorithm every GPU backend implements --
/// per-row and per-column prefix sums, then per piece an ascending scan of
/// its candidates keeping the first strict minimum.
class CpuPatternBackend : public IPatternBackend {
public:
  /// The backend's name.
  std::string name() const override { return "cpu"; }
  /// Solves every piece of batch b on grid g into r.
  void solve(const PatternGrid &g, const PatternBatch &b, PatternResult &r) override {
    const RunCosts costs(g);
    size_t n = b.size();
    r.best.assign(n, -1);
    r.cost.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
      int x1 = b.x1[i], y1 = b.y1[i], x2 = b.x2[i], y2 = b.y2[i];
      if (x1 == x2 && y1 == y2) {
        continue;
      }
      if (x1 == x2 || y1 == y2) {
        r.best[i] = 0;
        r.cost[i] = y1 == y2 ? costs.row(y1, x1, x2) : costs.col(x1, y1, y2);
        continue;
      }
      const Choice c = solveBent(costs, x1, y1, x2, y2);
      r.best[i] = c.index;
      r.cost[i] = c.cost;
    }
  }

private:
  /// A piece's best candidate so far (choice).
  struct Choice {
    int64_t cost;  ///< its cost
    int32_t index; ///< its index
    /// Takes candidate k instead if it costs strictly less.
    void offer(int64_t c, int32_t k) {
      if (c < cost) {
        cost = c;
        index = k;
      }
    }
  };

  /// One piece with a bend: its candidates in the canonical order, the first strict minimum kept.
  static Choice solveBent(const RunCosts &costs, int x1, int y1, int x2, int y2) {
    Choice best{costs.row(y1, x1, x2) + costs.col(x2, y1, y2), 0};
    best.offer(costs.col(x1, y1, y2) + costs.row(y2, x1, x2), 1);
    int32_t k = 2;
    int sx = x2 > x1 ? 1 : -1, sy = y2 > y1 ? 1 : -1;
    for (int m = x1 + sx; m != x2; m += sx, ++k) {
      best.offer(costs.row(y1, x1, m) + costs.col(m, y1, y2) + costs.row(y2, m, x2), k);
    }
    for (int m = y1 + sy; m != y2; m += sy, ++k) {
      best.offer(costs.col(x1, y1, m) + costs.row(m, x1, x2) + costs.col(x2, m, y2), k);
    }
    return best;
  }
};

/// pd36route (HISTORY_COST_SWEEP.md Part 115): the same results as
/// CpuPatternBackend without its whole-grid prefix sums per batch -- each
/// piece sums its own bounding box (every row and column of it, which is all
/// its candidates read). Costs are integers, so a run's sum is the same
/// whether taken from global or local prefix sums; the scan order and the
/// strict-minimum rule are the reference's. A batch's pieces have disjoint
/// boxes, so a batch costs at most one pass over the grid, and a late round
/// with a few small pieces costs almost nothing.
class CpuLocalPatternBackend : public IPatternBackend {
public:
  /// The backend's name.
  std::string name() const override { return "cpu"; }
  /** Solves every piece of the batch: a straight piece by its one run, any other by the best of its candidates. */
  void solve(const PatternGrid &g, const PatternBatch &b, PatternResult &r) override {
    size_t n = b.size();
    r.best.assign(n, -1);
    r.cost.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
      const int x1 = b.x1[i], y1 = b.y1[i], x2 = b.x2[i], y2 = b.y2[i];
      if (x1 == x2 && y1 == y2) {
        continue;
      }
      if (x1 == x2 || y1 == y2) {
        r.best[i] = 0;
        r.cost[i] = straightCost(g, x1, y1, x2, y2);
        continue;
      }
      solveBent(g, x1, y1, x2, y2, r.best[i], r.cost[i]);
    }
  }

private:
  /** Prefix sums over a piece's bounding box: rp[(y - ylo) * W + (x - xlo)] = h edges (xlo..x-1, y); cp likewise by column. */
  struct Prefix {
    int xlo, ylo, W, H; ///< the box's low corner (xlo, ylo), its width W and height H
    const int64_t *rp, *cp; ///< the prefix sums by row (rp) and by column (cp)
    /** Cost of the horizontal run on row y between columns a and c. */
    int64_t row(int y, int a, int c) const {
      int lo = a < c ? a : c, hi = a < c ? c : a;
      const int64_t *p = &rp[static_cast<size_t>(y - ylo) * W];
      return p[hi - xlo] - p[lo - xlo];
    }
    /** Cost of the vertical run on column (col) x between rows a and c. */
    int64_t col(int x, int a, int c) const {
      int lo = a < c ? a : c, hi = a < c ? c : a;
      const int64_t *p = &cp[static_cast<size_t>(x - xlo) * H];
      return p[hi - ylo] - p[lo - ylo];
    }
  };

  /** Cost of a piece whose two ends share a row or a column: the sum of the edges between them. */
  static int64_t straightCost(const PatternGrid &g, int x1, int y1, int x2, int y2) {
    const int nx = g.nx;
    int64_t s = 0;
    if (y1 == y2) {
      for (int x = x1 < x2 ? x1 : x2; x < (x1 < x2 ? x2 : x1); ++x) {
        s += g.h[static_cast<size_t>(y1) * (nx - 1) + x];
      }
    } else {
      for (int y = y1 < y2 ? y1 : y2; y < (y1 < y2 ? y2 : y1); ++y) {
        s += g.v[static_cast<size_t>(y) * nx + x1];
      }
    }
    return s;
  }

  /** Fills rp_ and cp_ with the prefix sums of the grid over the box. */
  void fillPrefix(const PatternGrid &g, int xlo, int xhi, int ylo, int yhi) {
    const int nx = g.nx, W = xhi - xlo + 1, H = yhi - ylo + 1;
    rp_.assign(static_cast<size_t>(W) * H, 0);
    cp_.assign(static_cast<size_t>(W) * H, 0);
    for (int y = ylo; y <= yhi; ++y) {
      int64_t *row = &rp_[static_cast<size_t>(y - ylo) * W];
      const int64_t *src = &g.h[static_cast<size_t>(y) * (nx - 1)];
      for (int x = xlo + 1; x <= xhi; ++x) {
        row[x - xlo] = row[x - xlo - 1] + src[x - 1];
      }
    }
    for (int x = xlo; x <= xhi; ++x) {
      int64_t *col = &cp_[static_cast<size_t>(x - xlo) * H];
      for (int y = ylo + 1; y <= yhi; ++y) {
        col[y - ylo] = col[y - ylo - 1] + g.v[static_cast<size_t>(y - 1) * nx + x];
      }
    }
  }

  /** The best of the two L shapes and every Z shape of a piece with distinct rows and columns (strict minimum, first wins). */
  static void bestPattern(const Prefix &p, int x1, int y1, int x2, int y2, int32_t &bi, int64_t &best) {
    best = p.row(y1, x1, x2) + p.col(x2, y1, y2);
    bi = 0;
    int64_t c = p.col(x1, y1, y2) + p.row(y2, x1, x2);
    if (c < best) {
      best = c;
      bi = 1;
    }
    int32_t k = 2;
    int sx = x2 > x1 ? 1 : -1, sy = y2 > y1 ? 1 : -1;
    for (int m = x1 + sx; m != x2; m += sx, ++k) {
      c = p.row(y1, x1, m) + p.col(m, y1, y2) + p.row(y2, m, x2);
      if (c < best) {
        best = c;
        bi = k;
      }
    }
    for (int m = y1 + sy; m != y2; m += sy, ++k) {
      c = p.col(x1, y1, m) + p.row(m, x1, x2) + p.col(x2, m, y2);
      if (c < best) {
        best = c;
        bi = k;
      }
    }
  }

  /** Solves one piece whose ends differ in both coordinates: builds the box's prefix sums, then picks the best pattern. */
  void solveBent(const PatternGrid &g, int x1, int y1, int x2, int y2, int32_t &bi, int64_t &best) {
    const int xlo = x1 < x2 ? x1 : x2, xhi = x1 < x2 ? x2 : x1;
    const int ylo = y1 < y2 ? y1 : y2, yhi = y1 < y2 ? y2 : y1;
    fillPrefix(g, xlo, xhi, ylo, yhi);
    const Prefix p{xlo, ylo, xhi - xlo + 1, yhi - ylo + 1, rp_.data(), cp_.data()};
    bestPattern(p, x1, y1, x2, y2, bi, best);
  }

  std::vector<int64_t> rp_, cp_;
};

// Backend selection (backend_select.cpp): GR_GPU=auto|metal|cuda|cpu.
// auto picks the first available of cuda, metal, cpu; an explicitly
// requested backend that is not available is an error (returns nullptr and
// sets err), never a silent fallback.
IPatternBackend *selectPatternBackend(std::string &chosen, std::string &err);

} // namespace gpu
