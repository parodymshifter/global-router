// pd39_core21.h -- part 21 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 18261-19068 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// The layer negotiation's settings.
struct LayerNegotiationSettings {
  int maxRounds = 60;                ///< the most (max) rounds after round 0
  int patience = 20;                 ///< its patience: the rounds without improvement before it stops
  double viaWeight = 1.0;            ///< the via cost's factor (weight)
  HistKnobs viaKnobs = {};           ///< the via history's knobs
  HistKnobs wireKnobs = {};          ///< the wire history's knobs
  LaMode laMode = LaMode::kInherited; ///< which layer assignment runs (the mode)
  bool laPins = false;               ///< whether a node's stack must reach its pins' layers
};

#include "pd39_la_rounds.h"

/// Negotiates the via assignment: places every net's 2D route on the layers: round 0, then up to maxRounds rounds and the 3D pattern passes.
inline ViaNegotiationReport negotiateViaAssignment(const RoutingGrid &g, std::vector<RoutedNet> &nets,
                                                   const LayerNegotiationSettings &set = {}) {
  const bool laTrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  auto laT = std::chrono::steady_clock::now();
  auto laLap = [&](const char *what) { negotiateViaAssignmentLambdaLaLap(laTrace, laT, what); };
  negotiateViaAssignmentPart1(laTrace, laT);
  ViaNegotiationReport rep;
  const bool trace = settings::get("NV2ROUTE_TRACE") != nullptr;
  LayerNegotiation n(g, nets, set.maxRounds, set.viaWeight, set.laMode == LaMode::kNthu, set.laPins, laTrace);
  n.orderNets();
  laLap("setup (trees, order, tables)");
  const std::string round0Work = runLayerRound0(g, nets, n.order, [&](size_t i) { n.assignRound0(i); });
  laLap("round 0 (graph build and run)");
  negotiateViaAssignmentPart6(nets, laTrace, n.usesTreeDP, n.laFailTree, n.laFailDp, n.laFailNames, n.laPhase);
  if (!n.viaAware) {
    rep.roundsRun = 1;
    return rep;
  }
  negotiateViaAssignmentPart7(g, nets, rep, n.ru, n.rvu, n.viaCap, trace);
  LayerRounds rounds{n, set, trace, rep};
  auto objective = [&]() { return rounds.objective(); };
  negotiateViaAssignmentPart8(nets, laTrace, laLap, round0Work, objective);
  rounds.run();
  return rep;
}

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

// pd33route: the .gr text written to any stream (the 2024 path converts it
// from memory); writeSolution(path, ...) is unchanged.
inline void writeSolutionTo(std::ostream &out, const RoutingGrid &g, const std::vector<RoutedNet> &nets) {
  auto realX = [&](int x) { return g.llx + static_cast<long long>(x) * g.tileW; };
  auto realY = [&](int y) { return g.lly + static_cast<long long>(y) * g.tileH; };
  for (const RoutedNet &rn : nets) {
    out << rn.net->name << " " << rn.net->id << "\n";
    for (const Seg &s : rn.segs) {
      out << "(" << realX(s.x1) << "," << realY(s.y1) << "," << (s.l1 + 1) << ")-("
          << realX(s.x2) << "," << realY(s.y2) << "," << (s.l2 + 1) << ")\n";
    }
    out << "!\n";
  }
}

inline void writeSolution(const std::string &path, const RoutingGrid &g,
                    const std::vector<RoutedNet> &nets) {
  std::ofstream out(path);
  if (!out) {
    fail("cannot write " + path);
  }
  writeSolutionTo(out, g, nets);
}

/// pd33route: the ISPD 2024 input, kept beside the Design for the mechanisms
/// that need what the Design cannot hold. Null on the 2008 path.
struct G24Input {
  g24::Resources res; ///< the design's resources (res), from the .cap file
  /// The nets, in memory (self tests), or -- pd35route, Part 111 -- empty, with the
  /// netlist streamed from netPath: once into the Design, once more when the
  /// solution is written. `align` re-applies the access-point choice then.
  std::vector<g24::Net> nets;
  std::string netPath; ///< the path of the .net file, for streaming
  bool align = false; ///< whether to re-apply the access-point choice (align)
  size_t nNets = 0; ///< the nets' number
};
const G24Input *g24Input = nullptr;

// pd35route (memory, Part 111): reads the resources, then streams the
// netlist into `d` (its grid already built) one net at a time -- no names
// and no spare access points are kept; each net's chosen access points
// (the first, or InstantGR's rule when `align`) become its Design pins.
inline void readG24Streaming(const std::string &capPath, const std::string &netPath, bool align, G24Input &in,
                      Design &d) {
  // pd37route (Part 117): FastText readers -- the same values as the
  // iostream ones (self-test testFastReadersMatchIostream).
  g24::FastText cf, nf;
  if (!cf.open(capPath)) {
    fail("cannot open " + capPath);
  }
  if (!nf.open(netPath)) {
    fail("cannot open " + netPath);
  }
  std::string err;
  if (!g24::readResourcesFast(cf, in.res, err)) {
    fail("ISPD 2024 input: " + err);
  }
  in.netPath = netPath;
  in.align = align;
  d = g24::designGrid(in.res);
  g24::FastNetStream ns(nf);
  g24::Net n;
  size_t i = 0;
  // Part 216 (2026-11-24): a net whose access points break the rules is noted and reading goes on, so every such net
  // is reported; a grammar error in the file stops reading there (reported after them)
  std::vector<std::string> noted;
  size_t nNoted = 0;
  auto all = [&](const std::string &last) {
    std::string msg;
    for (const std::string &m : noted) {
      msg += (msg.empty() ? "" : "\n") + m;
    }
    if (nNoted > noted.size()) {
      msg += "\n... and " + std::to_string(nNoted - noted.size()) + " more nets with access-point problems (not listed)";
    }
    return msg + (last.empty() ? "" : (msg.empty() ? "" : "\n") + last);
  };
  while (ns.next(n, err)) {
    if (!g24::checkAccessPointsNet(in.res, n, err)) {
      if (noted.size() < gr_io::kMaxNoted) {
        noted.push_back("ISPD 2024 input: " + err);
      }
      ++nNoted;
      err.clear();
      continue;
    }
    if (align) {
      g24::chooseAccessPointsNet(n);
    }
    if (gTiming.on) { // Part 133: the net's lowest pin slack
      float lo = std::numeric_limits<float>::quiet_NaN();
      for (float v : n.timing) {
        if (v == v && !(lo <= v)) {
          lo = v;
        }
      }
      gTiming.slack.push_back(lo);
    }
    g24::appendDesignNet(d, n, i++, /*keepName=*/false);
    if (gTiming.on) { // Part 205: what the benefit weight needs (8 bytes a net)
      const std::vector<Pin> &ps = d.nets.back().pins;
      int bx0 = 0, bx1 = 0, by0 = 0, by1 = 0;
      for (size_t q = 0; q < ps.size(); ++q) {
        bx0 = q ? std::min(bx0, ps[q].x) : ps[q].x;
        bx1 = q ? std::max(bx1, ps[q].x) : ps[q].x;
        by0 = q ? std::min(by0, ps[q].y) : ps[q].y;
        by1 = q ? std::max(by1, ps[q].y) : ps[q].y;
      }
      gTiming.hpwl.push_back(static_cast<float>((bx1 - bx0) + (by1 - by0)));
      gTiming.sinks.push_back(static_cast<float>(ps.empty() ? 0 : ps.size() - 1));
    }
  }
  if (!err.empty()) {
    fail(all("ISPD 2024 input: " + err + (nNoted ? " (reading stopped here: the rest of the file was not checked)" : "")));
  }
  if (nNoted) {
    fail(all(""));
  }
  d.nets.shrink_to_fit();
  in.nNets = i;
}

// pd34route: the score-aware 2D cost's per-edge data from the 2024 input.
inline void buildScore2D(const g24::Resources &res, const RoutingGrid &g) {
  Score2D &s = gScore2D;
  s.wlH.assign(h2dCount(g), 0.0);
  s.wlV.assign(v2dCount(g), 0.0);
  s.capH.assign(h2dCount(g), 0.0);
  s.capV.assign(v2dCount(g), 0.0);
  s.nH.assign(h2dCount(g), 0);
  s.nV.assign(v2dCount(g), 0);
  double wsum = 0;
  int wn = 0;
  for (int z = 1; z < res.nLayers; ++z) {
    wsum += res.overflowCost[z];
    ++wn;
  }
  s.w = wn > 0 ? wsum / wn : 5.0;
  s.minWl = std::numeric_limits<double>::max();
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      size_t e = g.hIndex(x, y, 0);
      s.wlH[e] = res.unitLength * static_cast<double>(res.xPitch[x]);
      s.minWl = std::min(s.minWl, s.wlH[e]);
      for (int z = 1; z < res.nLayers; ++z) {
        if (res.layers[z].dir == 0 && res.capacity(z, x, y) > 0.001) {
          s.capH[e] += res.capacity(z, x, y);
          ++s.nH[e];
        }
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      size_t e = g.vIndex(x, y, 0);
      s.wlV[e] = res.unitLength * static_cast<double>(res.yPitch[y]);
      s.minWl = std::min(s.minWl, s.wlV[e]);
      for (int z = 1; z < res.nLayers; ++z) {
        if (res.layers[z].dir == 1 && res.capacity(z, x, y) > 0.001) {
          s.capV[e] += res.capacity(z, x, y);
          ++s.nV[e];
        }
      }
    }
  }
  if (!(s.minWl > 0) || s.minWl == std::numeric_limits<double>::max()) {
    s.minWl = 1e-9; // a zero pitch: keep A* admissible (degrades to Dijkstra)
  }
}

#include "pd39_g24_writer.h"

// Part 213: split a net's 2D wire segments where an H and a V segment cross inside both (an "X"). buildNetTree joins
// legs only at their endpoints (and at nodes lying on a leg), so such a crossing reads as two pieces, the tree build
// fails, and the net takes layer assignment's greedy per-segment path, never revisited. Our router never writes an X;
// NTHU-Route 2.0 does (newblue3: 1679 nets, and 1324 units of real overflow on edges with room on another layer).
// A net without one is returned unchanged. Returns the number of crossings split.
inline size_t splitInteriorCrossings(std::vector<Seg> &segs) {
  std::vector<size_t> hs, vs;
  for (size_t i = 0; i < segs.size(); ++i) {
    const Seg &sg = segs[i];
    if (sg.l1 != sg.l2 || (sg.x1 == sg.x2 && sg.y1 == sg.y2)) {
      continue;
    }
    (sg.y1 == sg.y2 ? hs : vs).push_back(i);
  }
  if (hs.empty() || vs.empty()) {
    return 0;
  }
  std::vector<std::vector<int>> cut(segs.size()); // per segment, the interior coordinates to split at
  size_t crossings = 0;
  for (size_t a : hs) {
    const Seg &h = segs[a];
    const int hx0 = std::min(h.x1, h.x2), hx1 = std::max(h.x1, h.x2);
    for (size_t b : vs) {
      const Seg &v = segs[b];
      const int vy0 = std::min(v.y1, v.y2), vy1 = std::max(v.y1, v.y2);
      if (v.x1 > hx0 && v.x1 < hx1 && h.y1 > vy0 && h.y1 < vy1) {
        cut[a].push_back(v.x1);
        cut[b].push_back(h.y1);
        ++crossings;
      }
    }
  }
  if (!crossings) {
    return 0;
  }
  std::vector<Seg> out;
  out.reserve(segs.size() + 2 * crossings);
  for (size_t i = 0; i < segs.size(); ++i) {
    const Seg &sg = segs[i];
    if (cut[i].empty()) {
      out.push_back(sg);
      continue;
    }
    std::vector<int> &c = cut[i];
    std::sort(c.begin(), c.end());
    c.erase(std::unique(c.begin(), c.end()), c.end());
    const bool hz = sg.y1 == sg.y2;
    int lo = hz ? std::min(sg.x1, sg.x2) : std::min(sg.y1, sg.y2);
    const int hi = hz ? std::max(sg.x1, sg.x2) : std::max(sg.y1, sg.y2);
    for (int k : c) {
      out.push_back(hz ? Seg(lo, sg.y1, sg.l1, k, sg.y1, sg.l1) : Seg(sg.x1, lo, sg.l1, sg.x1, k, sg.l1));
      lo = k;
    }
    out.push_back(hz ? Seg(lo, sg.y1, sg.l1, hi, sg.y1, sg.l1) : Seg(sg.x1, lo, sg.l1, sg.x1, hi, sg.l1));
  }
  segs.swap(out);
  return crossings;
}
