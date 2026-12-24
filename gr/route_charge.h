// route_charge.h -- reads an ISPD 2008 route file and hands every wire edge's charge to the caller (Part 290, clone
// pass: one copy for grmap, escape_diag and cutdetour). A net charges minWidth + the layer's minSpacing per edge
// occurrence, as gr_verify and eval2008.pl do; a name the design lacks counts as width 1.
#pragma once

#include "gr_io.h"

#include <algorithm>
#include <cstdio>
#include <istream>
#include <sstream>
#include <string>
#include <unordered_map>

namespace route_charge {

/// One route line's ends in tiles, layers zero based.
struct Wire {
  int x1, y1, l1, x2, y2, l2; ///< its two ends, (x1, y1, l1) and (x2, y2, l2)
};

/// The next line that is not blank, without the spaces around it; false at the end of the file.
inline bool nextLine(std::istream &in, std::string &text) {
  std::string line;
  while (std::getline(in, line)) {
    const size_t b = line.find_first_not_of(" \t\r\n");
    if (b != std::string::npos) {
      text = line.substr(b, line.find_last_not_of(" \t\r\n") - b + 1);
      return true;
    }
  }
  return false;
}

/// A segment line as a wire; stops the run when it is malformed, leaves the grid, or stands outside a net (open is false).
inline Wire parseWire(const std::string &s, bool open, const gr_io::RoutingGrid &g) {
  long long x1, y1, l1, x2, y2, l2;
  if (!open || std::sscanf(s.c_str(), "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6) {
    gr_io::fail("malformed route line: " + s);
  }
  const Wire w{g.colOf(x1), g.rowOf(y1), static_cast<int>(l1) - 1, g.colOf(x2), g.rowOf(y2), static_cast<int>(l2) - 1};
  if (!g.inBounds(w.x1, w.y1, w.l1) || !g.inBounds(w.x2, w.y2, w.l2)) {
    gr_io::fail("route line outside the grid: " + s);
  }
  return w;
}

/// Calls addH(x, y, layer) or addV(x, y, layer) for every tile edge of a wire on one layer; a via has none.
template <class AddH, class AddV> void forEachEdge(const Wire &w, AddH addH, AddV addV) {
  if (w.y1 == w.y2 && w.x1 != w.x2) {
    for (int x = std::min(w.x1, w.x2); x < std::max(w.x1, w.x2); ++x) {
      addH(x, w.y1, w.l1);
    }
  } else if (w.x1 == w.x2 && w.y1 != w.y2) {
    for (int y = std::min(w.y1, w.y2); y < std::max(w.y1, w.y2); ++y) {
      addV(w.x1, y, w.l1);
    }
  }
}

/// Reads a solution and calls addH / addV(x, y, layer, amount) for every wire edge of every net.
template <class AddH, class AddV> void chargeRoute(std::istream &in, const gr_io::Design &d, AddH addH, AddV addV) {
  std::unordered_map<std::string, int> width;
  for (const gr_io::Net &n : d.nets) {
    width[n.name] = n.minWidth;
  }
  std::string s, cur;
  bool open = false;
  while (nextLine(in, s)) {
    if (s == "!") {
      open = false;
    } else if (s[0] != '(') {
      std::istringstream(s) >> cur;
      open = true;
    } else if (const Wire w = parseWire(s, open, d.grid); w.l1 == w.l2) {
      const auto it = width.find(cur);
      const int amt = (it == width.end() ? 1 : it->second) + d.grid.minSpacing[w.l1];
      forEachEdge(w, [&](int x, int y, int l) { addH(x, y, l, amt); }, [&](int x, int y, int l) { addV(x, y, l, amt); });
    }
  }
}

/// chargeRoute into per-layer usage arrays indexed as the grid's capacities are.
inline void chargeLayers(std::istream &in, const gr_io::Design &d, std::vector<long long> &hu,
                         std::vector<long long> &vu) {
  const gr_io::RoutingGrid &g = d.grid;
  hu.assign(g.hCount(), 0);
  vu.assign(g.vCount(), 0);
  chargeRoute(in, d, [&](int x, int y, int l, int amt) { hu[g.hIndex(x, y, l)] += amt; },
              [&](int x, int y, int l, int amt) { vu[g.vIndex(x, y, l)] += amt; });
}

} // namespace route_charge
