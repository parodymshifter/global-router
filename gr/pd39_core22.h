// pd39_core22.h -- part 22 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 19069-19168 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// readRouteAs2D, part 2: the next statements of the test
template <class T0, class T1> void readRouteAs2DPart2(T0 &d, T1 &byId) {
  for (size_t i = 0; i < d.nets.size(); ++i) {
    byId[d.nets[i].id] = i;
  }
}

// readRouteAs2D, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void readRouteAs2DPart3(T0 &d, T1 &in, T2 &byId, T3 &tileX, T4 &tileY, T5 &nets, T6 &line, T7 &cur, T8 &skipping, T9 &seen) {
  while (std::getline(in, line)) {
    if (line.empty()) {
      continue;
    }
    if (line[0] == '!') {
      cur = nullptr;
      skipping = false;
      continue;
    }
    if (line[0] == '(') {
      if (skipping) {
        continue;
      }
      if (!cur) {
        fail("route file: segment outside a net: " + line);
        continue; // (fail does not return; this tells a static analyser that cur is set below)
      }
      long long x1, y1, l1, x2, y2, l2;
      if (std::sscanf(line.c_str(), "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6) {
        fail("route file: malformed segment: " + line);
      }
      if (l1 != l2) {
        continue; // a via: layer assignment rebuilds these
      }
      int a = tileX(x1), b = tileY(y1), c = tileX(x2), e = tileY(y2);
      if (a != c && b != e) {
        fail("route file: diagonal segment: " + line);
      }
      if (a == c && b == e) {
        continue;
      }
      auto key = std::make_tuple(std::min(a, c), std::min(b, e), std::max(a, c), std::max(b, e));
      if (!seen.insert(key).second) {
        continue; // the same 2D stretch on two layers -- once in 2D
      }
      cur->segs.push_back({std::get<0>(key), std::get<1>(key), 0, std::get<2>(key), std::get<3>(key), 0});
      continue;
    }
    std::istringstream hs(line);
    std::string name;
    long long id;
    if (!(hs >> name >> id)) {
      fail("route file: malformed net header: " + line);
    }
    auto it = byId.find(id);
    if (it == byId.end() && gSkippedIds.count(id)) {
      skipping = true; // Part 212: a net PD39ROUTE_SKIP_GIANT dropped
      continue;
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
}

// readRouteAs2D, part 4: the next statements of the test
template <class T0, class T1, class T2> void readRouteAs2DPart4(T0 &nets, T1 &crossings, T2 &netsSplit) {
  for (RoutedNet &rn : nets) {
    size_t c = splitInteriorCrossings(rn.segs);
    crossings += c;
    netsSplit += c > 0;
  }
  if (crossings) {
    std::cerr << "route file: " << crossings << " interior wire crossings split in " << netsSplit << " nets\n";
  }
}

inline std::vector<RoutedNet> readRouteAs2D(const Design &d, const std::string &path) {
  std::ifstream in(path);
  readRouteAs2DPart1(path, in);
  const RoutingGrid &g = d.grid;
  std::map<long long, size_t> byId;
  readRouteAs2DPart2(d, byId);
  auto tileX = [&](long long x) { return static_cast<int>((x - g.llx) / g.tileW); };
  auto tileY = [&](long long y) { return static_cast<int>((y - g.lly) / g.tileH); };
  std::vector<RoutedNet> nets;
  std::string line;
  RoutedNet *cur = nullptr;
  bool skipping = false;
  std::set<std::tuple<int, int, int, int>> seen;
  readRouteAs2DPart3(d, in, byId, tileX, tileY, nets, line, cur, skipping, seen);
  size_t crossings = 0, netsSplit = 0; // Part 213
  readRouteAs2DPart4(nets, crossings, netsSplit);
  return nets;
}
