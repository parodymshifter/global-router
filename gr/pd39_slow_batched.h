// pd39_slow_batched.h -- the batched executor: a batch's nets searched on several threads against one state, then committed in net
// order; split out of pd39_core09.h and pd39_core10.h in Part 298 (2026-12-23), where it became structures instead of functions passing
// its variables along. Included once, by pd39_core10.h, at the place the code used to stand; not a standalone header.

#pragma once

/// The edges and tiles changed since the batch began, by stamp: an entry counts when it equals the batch's stamp.
struct BatchDirt {
  const RoutingGrid &g;                    ///< the grid
  std::vector<int> tile = {};              ///< Part 160: per tile: the last batch that changed it
  std::vector<int> h = {}, v = {};         ///< per edge (h, v): the last batch whose new routes cross it
  std::vector<int> stampH = {}, stampV = {}; ///< per edge: the stamp its change is of
  std::vector<int> passH = {}, passV = {}; ///< per edge: its usage's change in this pass over the batch
  int stamp = 0;                           ///< the current batch's stamp

  /// Resizes the arrays: one entry per edge of `live`, and per tile when the box rule is on.
  void resize(const Usage &live, bool boxRule) {
    tile.assign(boxRule ? static_cast<size_t>(g.nx) * g.ny : 0, -1);
    h.assign(live.h.size(), -1);
    v.assign(live.v.size(), -1);
    stampH.assign(live.h.size(), -1);
    stampV.assign(live.v.size(), -1);
    passH.assign(live.h.size(), 0);
    passV.assign(live.v.size(), 0);
  }

  /// The usage change of edge e in this batch so far (its pass).
  int passOf(bool horizontal, size_t e) const {
    return horizontal ? (stampH[e] == stamp ? passH[e] : 0) : (stampV[e] == stamp ? passV[e] : 0);
  }

  /// Whether this batch touched a tile of box b.
  bool touches(const NetBox &b) const {
    for (int y = b.y0; y <= b.y1; ++y) {
      for (int x = b.x0; x <= b.x1; ++x) {
        if (tile[static_cast<size_t>(y) * g.nx + x] == stamp) {
          return true;
        }
      }
    }
    return false;
  }

  /// Adds sign times charge c to the edges' changes (bump).
  void bump(const ChargeRecord &c, int sign) {
    std::vector<int> &st = c.horizontal ? stampH : stampV, &pass = c.horizontal ? passH : passV;
    for (int t = c.a; t < c.b; ++t) {
      const size_t e = c.horizontal ? g.hIndex(t, c.cross, c.layer) : g.vIndex(c.cross, t, c.layer);
      if (st[e] != stamp) {
        st[e] = stamp;
        pass[e] = 0;
      }
      pass[e] += sign * c.amount;
    }
  }

  /// Marks every tile of the charges cs as touched.
  void markTiles(const std::vector<ChargeRecord> &cs) {
    for (const ChargeRecord &c : cs) {
      for (int t = c.a; t <= c.b; ++t) {
        tile[static_cast<size_t>(c.horizontal ? c.cross : t) * g.nx + (c.horizontal ? t : c.cross)] = stamp;
      }
    }
  }

  /// Marks the edges of a new route's charge c.
  void markEdges(const ChargeRecord &c) {
    for (int t = c.a; t < c.b; ++t) {
      if (c.horizontal) {
        h[g.hIndex(t, c.cross, c.layer)] = stamp;
      } else {
        v[g.vIndex(c.cross, t, c.layer)] = stamp;
      }
    }
  }

  /// Adds a net's change to the record.
  void add(const RunSlowBatchedDelta &dl) {
    if (!tile.empty()) { // Part 160: every tile of the old and the new route
      markTiles(dl.oldC);
      markTiles(dl.newC);
    }
    for (const ChargeRecord &c : dl.oldC) {
      bump(c, -1);
    }
    for (const ChargeRecord &c : dl.newC) {
      bump(c, +1);
      markEdges(c);
    }
  }

  /// Whether charge c would overflow an edge that had room for it before this batch's commits (a conflict).
  bool conflicts(const Usage &live, const ChargeRecord &c) const {
    for (int t = c.a; t < c.b; ++t) {
      const size_t e = c.horizontal ? g.hIndex(t, c.cross, c.layer) : g.vIndex(c.cross, t, c.layer);
      const int use = c.horizontal ? live.h[e] : live.v[e], cap = c.horizontal ? live.capH[e] : live.capV[e];
      if ((c.horizontal ? h[e] : v[e]) == stamp && use + c.amount > cap && use - passOf(c.horizontal, e) + c.amount <= cap) {
        return true;
      }
    }
    return false;
  }
};

/// One batch: its nets, and each one's result.
template <class Out> struct SlowBatch {
  std::vector<size_t> pending;                  ///< the batch's (pending) positions in the order
  const size_t n = pending.size();              ///< their number (n)
  std::vector<RoutedNet> res = std::vector<RoutedNet>(n);         ///< per net: its result (res): the net as rerouted
  std::vector<Out> o = std::vector<Out>(n);                       ///< per net: what its task wrote (its out record, o)
  std::vector<long long> pops = std::vector<long long>(n, 0);     ///< per net: its search pops
  std::vector<double> dur = std::vector<double>(n, 0.0);          ///< per net: its task's duration (dur) in seconds
  std::vector<size_t> take = std::vector<size_t>(n);              ///< the order the workers take the nets in
  std::vector<char> outcome = std::vector<char>(n, 'c');          ///< Part 192 trace: per net: its outcome
  std::vector<RunSlowBatchedDelta> deltas = {}; ///< the committed changes (deltas)
  std::atomic<size_t> next{0};                  ///< the next entry of `take` to hand out

  /// Sorts the nets in the order they are taken (take): the largest weight first, when there are weights.
  void sortTake(const std::vector<double> *weight) {
    std::iota(take.begin(), take.end(), size_t{0});
    if (weight) {
      std::stable_sort(take.begin(), take.end(),
                       [&](size_t a, size_t b) { return (*weight)[pending[a]] > (*weight)[pending[b]]; });
    }
  }
};

/// What the batched executor works on.
struct SlowBatchJob {
  const RoutingGrid &g;             ///< the grid
  std::vector<RoutedNet> &nets;     ///< the nets
  const std::vector<size_t> &order; ///< the nets to reroute, in order
  Usage &live;                      ///< the live usage
};

/// How the batched executor runs.
struct SlowBatchOptions {
  int threads = 1;                                    ///< the number of threads
  size_t size = 1;                                    ///< a batch's size
  const std::vector<double> *weight = nullptr;        ///< per position: the work estimate (weight), or null
  const std::vector<NetBox> *readBox = nullptr;       ///< per position: the box its reroute may read, or null
  const std::function<bool(size_t)> *needs = nullptr; ///< Part 193: whether net i needs a search, or null
};

#include "pd39_slow_batched_run.h"

/// Reroutes the job's nets in batches: task(usage, region, net, out) reroutes one, save(i) runs before net i changes.
template <class Out, class Task, class Save>
SlowBatchReport runSlowBatched(const SlowBatchJob &job, const SlowBatchOptions &opt, std::vector<Out> &outs, Task task, Save save) {
  outs.assign(job.order.size(), Out{});
  if (job.order.empty()) {
    return SlowBatchReport{};
  }
  SlowBatchedRun<Out, Task, Save> run{job, opt, outs, task, save};
  run.runAll();
  return std::move(run.br);
}
