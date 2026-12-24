// pd39_p3d_pass.h -- one pass of 3D pattern reroutes over the nets; split out of pd39_core20.h in Part 298 (2026-12-23), where it became
// a structure. Included once, by pd39_core20.h, at the place the code used to stand; not a standalone header.

#pragma once

/// The nets a pass works on.
struct Pattern3DNets {
  std::vector<RoutedNet> &nets;        ///< the nets
  std::vector<NetCharge> &charges;     ///< per net: its charge
  const std::vector<char> &eligible;   ///< per net: whether it may be rerouted (is eligible)
  const std::vector<size_t> &order;    ///< the order the nets are taken in
};

/// One pass over the nets in `order`.
struct Pattern3DPassRun {
  const Pattern3DState s;              ///< the 3D state
  const Pattern3DNets &in;             ///< the nets (the input)
  Pattern3DMemo *memo;                 ///< what the earlier passes left (the memo), or null
  Pattern3DMemo *sk = gP3dSkip ? memo : nullptr; ///< the memo when nets with nothing new near them are skipped (sk), else null
  Pattern3DStats st = {};              ///< the pass's statistics
  const int cell = gCommuteCell;       ///< the coarse cell's side in tiles
  const int cw = (s.g.nx + cell - 1) / cell, ch = (s.g.ny + cell - 1) / cell; ///< the grid's size in cells, cw by ch
  const int64_t base = memo ? static_cast<int64_t>(memo->pass) * static_cast<int64_t>(in.nets.size() + 1) : 0; ///< the pass's first sequence number (base)
  std::vector<size_t> run = {};        ///< the nets to run, in order
  std::vector<double> gain = {};       ///< per net run: its gain
  std::vector<char> kept = {};         ///< per net run: 1 when its new route was kept, 2 when it was skipped

  /// Calls fn(cell index) for every cell that box bx covers.
  template <class Fn> void forCells(const NetBox &bx, Fn fn) const {
    const int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(s.g.nx - 1, bx.x1) / cell;
    const int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(s.g.ny - 1, bx.y1) / cell;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        fn(static_cast<size_t>(cy) * cw + cx);
      }
    }
  }

  /// Whether net i, at position k, is to be examined: something changed in its box bx since it last was.
  bool examine(size_t i, size_t k, const NetBox &bx) const {
    if (!sk) {
      return true;
    }
    if (sk->pass > 0) {
      int64_t mx = -1;
      forCells(bx, [&](size_t c) { mx = std::max(mx, sk->cellStamp[c]); });
      if (gP3dSkipTestAll || mx <= sk->lastExam[i]) {
        return false;
      }
    }
    sk->lastExam[i] = 2 * (base + static_cast<int64_t>(k));
    return true;
  }

  /// Stamps the cells within one tile of tile (x, y).
  void stampTile(int x, int y, int64_t stamp) const {
    forCells({x - 1, y - 1, x + 1, y + 1}, [&](size_t c) { sk->cellStamp[c] = stamp; });
  }

  /// Stamps the cells of an accepted change at position k: around every tile of the segments ss.
  void stampSegs(size_t k, const std::vector<Seg> &ss) const {
    const int64_t stamp = 2 * (base + static_cast<int64_t>(k)) + 1;
    for (const Seg &sg : ss) {
      const int dx = sg.x2 > sg.x1 ? 1 : sg.x2 < sg.x1 ? -1 : 0, dy = sg.y2 > sg.y1 ? 1 : sg.y2 < sg.y1 ? -1 : 0;
      int x = sg.x1, y = sg.y1;
      stampTile(x, y, stamp);
      while (x != sg.x2 || y != sg.y2) {
        x += dx;
        y += dy;
        stampTile(x, y, stamp);
      }
    }
  }

  /// The task at position k of the run: reroutes its net.
  void task(size_t k, const NetBox &bx) {
    const size_t i = run[k];
    if (!examine(i, k, bx)) {
      kept[k] = 2; // skipped
      return;
    }
    std::vector<Seg> oldSegs;
    if (sk) {
      oldSegs = in.nets[i].segs;
    }
    kept[k] = pattern3DNet(s, in.nets[i], in.charges[i], gain[k]) ? 1 : 0;
    if (kept[k] && sk) {
      stampSegs(k, oldSegs);
      stampSegs(k, in.nets[i].segs);
    }
  }

  /// Runs the pass: in order on one thread, else on a dependency graph over the nets' boxes.
  void runAll() {
    if (sk && sk->cellStamp.empty()) {
      sk->cellStamp.assign(static_cast<size_t>(cw) * ch, -1);
      sk->lastExam.assign(in.nets.size(), -1);
    }
    std::copy_if(in.order.begin(), in.order.end(), std::back_inserter(run),
                 [&](size_t i) { return in.eligible[i] && in.nets[i].net->pins.size() >= 2; });
    gain.assign(run.size(), 0.0);
    kept.assign(run.size(), 0);
    if (gThreads <= 1) {
      for (size_t k = 0; k < run.size(); ++k) {
        task(k, sk ? netBoxOf(s.g, in.nets[run[k]]) : NetBox{});
      }
    } else {
      runThreaded();
    }
    for (size_t k = 0; k < run.size(); ++k) {
      ++st.nets;
      st.accepted += kept[k] == 1;
      st.gain += kept[k] == 1 ? gain[k] : 0.0;
      st.skipped += kept[k] == 2;
    }
    if (memo) {
      ++memo->pass;
    }
    gP3dSkippedTotal += st.skipped;
  }

  /// The run on several threads (threaded).
  void runThreaded() {
    std::vector<NetBox> boxes;
    for (size_t i : run) {
      boxes.push_back(netBoxOf(s.g, in.nets[i]));
    }
    const std::function<void(size_t)> one = [&](size_t k) { task(k, boxes[k]); };
    if (!memo || !gP3dReuse) {
      runCommutingDag(boxes, s.g.nx, s.g.ny, cell, gThreads, one);
      return;
    }
    // pd38route: PD38ROUTE_P3D_REUSE -- the first pass's graph for every pass
    if (memo->plan.n != run.size() || memo->pass == 0) {
      memo->plan = buildCommutingDag(run.size(), static_cast<size_t>(cw) * ch, [&](size_t k, std::vector<uint32_t> &out) {
        forCells(boxes[k], [&](size_t c) { out.push_back(static_cast<uint32_t>(c)); });
      });
    }
    runCommutingDagPlan(memo->plan, gThreads, one);
  }
};

/// One pass over the nets in their order (each net's charge applied on entry and on exit; pattern3DNet rips it up for its program and
/// puts back whichever version wins).
inline Pattern3DStats pattern3DPass(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, const Pattern3DNets &in,
                                    Pattern3DMemo *memo = nullptr) {
  const RealLayerPlan lp(g);
  Pattern3DPassRun p{{g, ru, rvu, lp}, in, memo};
  p.runAll();
  return p.st;
}
