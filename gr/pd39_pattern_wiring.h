// pd39_pattern_wiring.h -- the 2D pattern stage's end: its best round's edges as each net's wires and charges, and the stage itself; split
// out of pd39_core12.h in Part 298 (2026-12-23). Included once, by pd39_pattern_stage.h; not a standalone header.

#pragma once

/// Gives a net the wires and charges of the tile edges `codes`, sorted and without repeats.
inline void wireFromEdges(const RoutingGrid &g, const std::vector<int> &codes, RoutedNet &rn) {
  rn.segs.clear();
  rn.charges.clear();
  rn.segs.reserve(codes.size());
  rn.charges.reserve(codes.size());
  const int netAmount = rn.net->minWidth + g.minSpacing[0];
  for (int code : codes) {
    const size_t idx = static_cast<size_t>(code >> 1);
    if (code & 1) {
      const int x = static_cast<int>(idx % g.nx), y = static_cast<int>(idx / g.nx);
      rn.charges.push_back({false, x, y, y + 1, 0, netAmount});
      rn.segs.push_back({x, y, 0, x, y + 1, 0});
    } else {
      const int x = static_cast<int>(idx % (g.nx - 1)), y = static_cast<int>(idx / (g.nx - 1));
      rn.charges.push_back({true, y, x, x + 1, 0, netAmount});
      rn.segs.push_back({x, y, 0, x + 1, y, 0});
    }
  }
}

/// Wires every net from the best round's edges; frees the stage's memory first, and each piece's edges as it goes.
inline void wirePatternNets(PatternStage &s) {
  auto t = std::chrono::steady_clock::now();
  std::vector<int> pieceNet(s.pieces.size());
  std::transform(s.pieces.begin(), s.pieces.end(), pieceNet.begin(), [](const PatternStage2DPiece &p) { return p.net; });
  std::vector<PatternStage2DPiece>().swap(s.pieces);
  std::vector<int64_t>().swap(s.pg.h);
  std::vector<int64_t>().swap(s.pg.v);
  releaseFreedMemory();
  std::vector<int> codes;
  size_t next = 0;
  for (size_t i = 0; i < s.nets.size(); ++i) {
    codes.clear();
    for (; next < pieceNet.size() && pieceNet[next] == static_cast<int>(i); ++next) {
      codes.insert(codes.end(), s.bestEdges[next].begin(), s.bestEdges[next].end());
      std::vector<int>().swap(s.bestEdges[next]);
    }
    std::sort(codes.begin(), codes.end());
    codes.erase(std::unique(codes.begin(), codes.end()), codes.end());
    if (!s.nets[i].giant) {
      wireFromEdges(s.g, codes, s.nets[i]);
    }
  }
  s.usage = usageFromCharges(s.g, s.nets);
  s.rep.overflow = totalOverflow(s.g, s.usage);
  if (s.timed) {
    std::cerr << "pattern stage trace: wiring per net " << PatternTimes::lap(t) << " s\n";
  }
}

inline PatternStageReport patternStage2D(const RoutingGrid &g, std::vector<RoutedNet> &nets, Usage &usage, Prices &prices,
                                         const PatternStageSettings &ps, bool trace) {
  const auto t0 = std::chrono::steady_clock::now(); // pd37route: PD37ROUTE_BATCH_TRACE
  static gpu::CpuLocalPatternBackend cpuBackend; // pd36route: per-piece box sums, same results
  gpu::IPatternBackend *backend = &cpuBackend;
#ifdef GR_PATTERN_SELECT
  std::string chosen, err;
  backend = gpu::selectPatternBackend(chosen, err);
  if (!backend) {
    fail("pd11route: " + err);
  }
#endif
  const bool timed = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  PatternStage s{g, nets, usage, prices, ps, trace, backend, backend == &cpuBackend, timed};
  s.prepare(t0);
  s.run();
  wirePatternNets(s);
  return s.rep;
}
