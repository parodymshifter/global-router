// pd39_core22.h -- part 22 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 19069-19168 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// pd3route: PD3ROUTE_LA_FROM=<route file> reruns layer assignment alone on
/// an existing solution. Each net's segments are projected back to the 2D
/// stage's form -- wire segments onto the one synthetic layer 0, vias
/// dropped, real coordinates converted to tiles with the same
/// floor((coord - ll) / tile) rule as the .gr reader -- which is exactly what
/// the 2D stage handed layer assignment: layer assignment only ever adds a
/// layer to each wire and via stacks between them. Nets are matched by id;
/// an unknown id, a malformed line, or a diagonal wire fails loudly.
struct RouteReader2D {
  const Design &d;                          ///< the design whose nets the file routes
  std::map<long long, size_t> byId = {};    ///< each net's index by its id
  std::vector<RoutedNet> nets = {};         ///< the nets read
  RoutedNet *cur = nullptr;                 ///< the current net (cur), being read, or null
  bool skipping = false;                    ///< whether the net being read is one that is skipped
  std::set<std::tuple<int, int, int, int>> seen = {}; ///< the 2D stretches of the current net seen so far

  /// Reads the file's nets.
  void read(std::istream &in) {
    for (size_t i = 0; i < d.nets.size(); ++i) {
      byId[d.nets[i].id] = i;
    }
    std::string line;
    while (std::getline(in, line)) {
      if (line.empty()) {
        continue;
      }
      if (line[0] == '!') {
        cur = nullptr;
        skipping = false;
      } else if (line[0] != '(') {
        startNet(line);
      } else if (!skipping) {
        addSegment(line);
      }
    }
  }

  /// Starts the net a header line names.
  void startNet(const std::string &line) {
    std::istringstream hs(line);
    std::string name;
    long long id;
    if (!(hs >> name >> id)) {
      fail("route file: malformed net header: " + line);
    }
    auto it = byId.find(id);
    if (it == byId.end() && gSkippedIds.count(id)) {
      skipping = true; // Part 212: a net PD39ROUTE_SKIP_GIANT dropped
      return;
    }
    if (it == byId.end()) {
      fail("route file: unknown net id " + std::to_string(id));
    }
    skipping = false;
    nets.emplace_back();
    cur = &nets.back();
    cur->net = &d.nets[it->second];
    seen.clear();
  }

  /// Adds a line's segment to the current net, once per 2D stretch.
  void addSegment(const std::string &line) {
    if (!cur) {
      fail("route file: segment outside a net: " + line);
      return; // (fail does not return; this tells a static analyser that cur is set below)
    }
    long long x1, y1, l1, x2, y2, l2;
    if (std::sscanf(line.c_str(), "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6) {
      fail("route file: malformed segment: " + line);
    }
    if (l1 != l2) {
      return; // a via: layer assignment rebuilds these
    }
    const RoutingGrid &g = d.grid;
    auto tileX = [&](long long x) { return static_cast<int>((x - g.llx) / g.tileW); };
    auto tileY = [&](long long y) { return static_cast<int>((y - g.lly) / g.tileH); };
    int a = tileX(x1), b = tileY(y1), c = tileX(x2), e = tileY(y2);
    if (a != c && b != e) {
      fail("route file: diagonal segment: " + line);
    }
    if (a == c && b == e) {
      return;
    }
    auto key = std::make_tuple(std::min(a, c), std::min(b, e), std::max(a, c), std::max(b, e));
    if (seen.insert(key).second) { // the same 2D stretch on two layers -- once in 2D
      cur->segs.push_back({std::get<0>(key), std::get<1>(key), 0, std::get<2>(key), std::get<3>(key), 0});
    }
  }

  /// Part 213: splits the wires that cross inside both, and says how many.
  void splitCrossings() {
    size_t crossings = 0, netsSplit = 0;
    for (RoutedNet &rn : nets) {
      size_t c = splitInteriorCrossings(rn.segs);
      crossings += c;
      netsSplit += c > 0;
    }
    if (crossings) {
      std::cerr << "route file: " << crossings << " interior wire crossings split in " << netsSplit << " nets\n";
    }
  }
};

/// Reads a route file of the design as 2D routes.
inline std::vector<RoutedNet> readRouteAs2D(const Design &d, const std::string &path) {
  std::ifstream in(path);
  if (!in) {
    fail("cannot read " + path);
  }
  RouteReader2D r{d};
  r.read(in);
  r.splitCrossings();
  return std::move(r.nets);
}
