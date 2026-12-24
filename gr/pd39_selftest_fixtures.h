// pd39_selftest_fixtures.h -- the fixtures and comparisons several of pd39route's self-tests use (Part 290, clone
// pass: one copy each). Included once, inside namespace selftest, by pd39_selftest1.h after selftest_helpers.h; not a
// standalone header.
#pragma once

/// The detour fixture's .gr text: a 16 x 5 chip, one track per edge: nets A and D on row 1, nets B and C sharing row 3 (pd17route's fixture).
const char *const kDetourGr = "grid 16 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                              "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                              "num net 4\n"
                              "nA 0 2 1\n5 15 1\n55 15 1\n"
                              "nD 1 2 1\n105 15 1\n155 15 1\n"
                              "nB 2 2 1\n105 35 1\n155 35 1\n"
                              "nC 3 2 1\n105 35 1\n155 35 1\n0\n";

/// kDetourGr's nets as routed: A and D detoured through row 0, B and C both straight on row 3, ready for the 2D stages.
inline std::vector<RoutedNet> detourNets(Design &d) {
  std::vector<RoutedNet> nets(4);
  for (int i = 0; i < 4; ++i) {
    nets[i].net = &d.nets[i];
  }
  nets[0].segs = {{0, 1, 0, 0, 0, 0}, {0, 0, 0, 5, 0, 0}, {5, 0, 0, 5, 1, 0}};
  nets[1].segs = {{10, 1, 0, 10, 0, 0}, {10, 0, 0, 15, 0, 0}, {15, 0, 0, 15, 1, 0}};
  nets[2].segs = {{10, 3, 0, 15, 3, 0}};
  nets[3].segs = {{10, 3, 0, 15, 3, 0}};
  prepareFor2DRefine(d, nets);
  return nets;
}

/// Three nets, all routed straight along the 8 tiles of one row, ready for the 2D stages.
inline std::vector<RoutedNet> rowNets(Design &d, int row) {
  std::vector<RoutedNet> nets(3);
  for (int i = 0; i < 3; ++i) {
    nets[i].net = &d.nets[i];
    nets[i].segs = {{0, row, 0, 7, row, 0}};
  }
  prepareFor2DRefine(d, nets);
  return nets;
}

/// Whether every net's wiring is one connected piece.
inline bool allConnected(const std::vector<RoutedNet> &nets) {
  bool connected = true;
  for (const RoutedNet &rn : nets) {
    connected = connected && segsConnected(rn.segs);
  }
  return connected;
}

/// The settings the reclaim fallback's tests share.
struct FallbackSettings {
  ReclaimSettings rs; ///< rs: the reclaim's settings
  RegionSettings region; ///< the region stage's settings
  RefineSettings refine; ///< the refinement's settings (refine)
  /// Fallback settings with the region box at expand 0: it stays on row 3, so path A's region stage leaves A's and D's detours alone.
  FallbackSettings() {
    rs.ratio = 1.2;
    rs.minExcess = 2;
    region.enabled = true;
    region.rounds = 20;
    region.expand = 0;
    refine.iters = 5;
  }
};

/// Whether two segments have the same ends on the same layers.
inline bool sameSeg(const Seg &a, const Seg &b) {
  return a.x1 == b.x1 && a.y1 == b.y1 && a.l1 == b.l1 && a.x2 == b.x2 && a.y2 == b.y2 && a.l2 == b.l2;
}

/// Whether two sets of routes are identical, net by net and segment by segment, in order.
inline bool sameSegLists(const std::vector<std::vector<Seg>> &a, const std::vector<std::vector<Seg>> &b) {
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const std::vector<Seg> &p, const std::vector<Seg> &q) {
    return std::equal(p.begin(), p.end(), q.begin(), q.end(), sameSeg);
  });
}

/// The design's first net as the only routed one, on these segments, ready for the 2D refinement.
inline std::vector<RoutedNet> oneRoutedNet(const Design &d, const std::vector<Seg> &segs) {
  std::vector<RoutedNet> nets(1);
  nets[0].net = &d.nets[0];
  nets[0].segs = segs;
  prepareFor2DRefine(d, nets);
  return nets;
}

/// The segments (segs) of each net.
inline std::vector<std::vector<Seg>> segsOf(const std::vector<RoutedNet> &nets) {
  std::vector<std::vector<Seg>> out;
  for (const RoutedNet &rn : nets) {
    out.push_back(rn.segs);
  }
  return out;
}

/// Whether one of the net's segments lies along row y.
inline bool usesRow(const RoutedNet &rn, int y) {
  return std::any_of(rn.segs.begin(), rn.segs.end(), [&](const Seg &sg) { return sg.y1 == y && sg.y2 == y; });
}

/// A function that writes a text over the file at path.
inline auto writerTo(const std::string &path) {
  return [path](const char *text) {
    std::ofstream f(path);
    f << text;
  };
}

/// A file's whole text.
inline std::string fileText(const std::string &path) {
  std::stringstream text;
  text << std::ifstream(path).rdbuf();
  return text.str();
}

/// What a union-find pass over a graph's edges says about it.
struct TreeCheck {
  bool cycle = false, connected = true; ///< whether a cycle was found, and whether all is connected
};

/// Checks nodes 0 .. n - 1 and the edges ends(e) = (a, b) by union-find, independently of the code that built them.
template <class Edges, class Ends> TreeCheck checkTree(size_t n, const Edges &edges, Ends ends) {
  std::vector<int> parent(n);
  for (size_t i = 0; i < n; ++i) {
    parent[i] = static_cast<int>(i);
  }
  auto find = [&](int a) {
    while (parent[a] != a) {
      parent[a] = parent[parent[a]];
      a = parent[a];
    }
    return a;
  };
  TreeCheck out;
  for (const auto &e : edges) {
    const std::pair<int, int> ab = ends(e);
    const int ra = find(ab.first), rb = find(ab.second);
    out.cycle = out.cycle || ra == rb;
    parent[ra] = rb;
  }
  for (size_t i = 0; i < n; ++i) {
    out.connected = out.connected && find(static_cast<int>(i)) == find(0);
  }
  return out;
}

/// The total span: the tile edges every net's segments cover, added up over the nets.
inline long long totalSpan(const RunReport &rep) {
  long long total = 0;
  for (const RoutedNet &rn : rep.nets) {
    for (const Seg &s : rn.segs) {
      total += std::abs(s.x2 - s.x1) + std::abs(s.y2 - s.y1);
    }
  }
  return total;
}

/// The Steiner end-to-end tests' route with both Steinerization switches off: the plain spanning tree.
inline RunReport routePlainTree(const Design &d) {
  return route(d, {30, 5, 0.02, {1.0, HistMode::kAdditive, 1.0,
               /*streakThreshold=*/1, /*scaleByOverflow=*/false,
               /*relaxEnabled=*/true, /*ratioExponent=*/1.0,
               /*exponentEscalation=*/0.0}, /*useMSMV=*/true,
               /*useSteinerize=*/false, /*useExactSteiner=*/false});
}

/// The wall fixture: a 40 x 40 chip, one net from tile (5,20) to tile (15,20); path is its temporary file.
inline Design wallDesign(const std::string &path) {
  return parse(path, "grid 40 40 2\nvertical capacity 0 20\nhorizontal capacity 20 0\n"
                     "minimum width 1 1\nminimum spacing 0 0\nvia spacing 0 0\n0 0 10 10\n"
                     "num net 1\nnetW 0 2 1\n55 205 1\n155 205 1\n0\n");
}

/// Prices every horizontal edge from x = 10 to 11 at 1e6, a wall across the net's row, except the gap at y = 5.
inline void raiseWall(const RoutingGrid &g, Prices &pr) {
  for (int y = 0; y < g.ny; ++y) {
    pr.h[g.hIndex(10, y, 0)] = (y == 5) ? 1.0 : 1e6;
  }
}
