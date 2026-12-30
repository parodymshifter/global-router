// layer_swap_io.h -- the files of layer_swap.cpp: the coefficient table, the .net's pins, the route read and written
// (HISTORY_COST_SWEEP.md Part 308). Anything unexpected stops the run, naming the file.

#pragma once

#include <cctype>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "layer_swap_wires.h"

/// Stops the run with a message.
[[noreturn]] inline void stop(const std::string &why) {
  std::cerr << "layer_swap: " << why << "\n";
  std::exit(1);
}

/// One net's block of a .net or route file: its name and the lines between "(" and ")".
struct Block {
  std::string name;               ///< the net's name
  std::vector<std::string> lines; ///< the lines between the brackets
};

/// Reads the next block; false at the end of the file. Lines are stripped of surrounding blanks.
inline bool readBlock(std::istream &in, Block &b) {
  std::string s;
  bool inside = false;
  b.lines.clear();
  while (std::getline(in, s)) {
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) {
      continue;
    }
    s = s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
    if (s == "(") {
      inside = true;
    } else if (s == ")") {
      return true;
    } else if (inside) {
      b.lines.push_back(s);
    } else {
      b.name = s;
    }
  }
  if (inside) {
    stop("a net is not closed: " + b.name);
  }
  return false;
}

/// One segment line of a route, in GCells and layers from 0.
struct Segment {
  int x1, y1, z1, x2, y2, z2; ///< x1, y1, z1: its start; x2, y2, z2: its end
};

/// Reads "x1 y1 metalA x2 y2 metalB".
inline Segment readSegment(const std::string &line, int g) {
  Segment s{};
  if (std::sscanf(line.c_str(), "%d %d metal%d %d %d metal%d", &s.x1, &s.y1, &s.z1, &s.x2, &s.y2, &s.z2) != 6) {
    stop("not a route segment: " + line);
  }
  return {s.x1 / g, s.y1 / g, s.z1 - 1, s.x2 / g, s.y2 / g, s.z2 - 1};
}

using Points = std::map<std::pair<int, int>, unsigned>; ///< GCell -> layers, one bit each

/// Adds one track's steps (key: layer, direction, track) as maximal runs.
inline void addMerged(Wires &w, int net, const std::vector<int> &key, const std::set<int> &steps) {
  for (auto it = steps.begin(); it != steps.end();) {
    const int lo = *it;
    int hi = lo;
    for (; it != steps.end() && *it == hi; ++it) {
      ++hi;
    }
    w.add(net, key[0], key[1], key[2], lo, hi);
  }
}

/// Adds a net's wires as maximal runs, tracks in the order first met; returns the layers its vias touch.
inline Points addRuns(Wires &w, int net, const std::vector<std::string> &lines, int g) {
  Points vias;
  std::map<std::vector<int>, size_t> known;
  std::vector<std::pair<std::vector<int>, std::set<int>>> tracks;
  for (const std::string &line : lines) {
    const Segment s = readSegment(line, g);
    if (s.z1 != s.z2) {
      vias[{s.x1, s.y1}] |= 1U << s.z1 | 1U << s.z2;
      continue;
    }
    const int v = static_cast<int>(s.y1 != s.y2);
    int track = s.y1, a = s.x1, b = s.x2;
    if (v == 1) {
      track = s.x1;
      a = s.y1;
      b = s.y2;
    }
    const std::vector<int> key{s.z1, v, track};
    const auto [it, fresh] = known.emplace(key, tracks.size());
    if (fresh) {
      tracks.push_back({key, {}});
    }
    for (int t = std::min(a, b); t < std::max(a, b); ++t) {
      tracks[it->second].second.insert(t);
    }
  }
  for (const auto &[key, steps] : tracks) {
    addMerged(w, net, key, steps);
  }
  return vias;
}

/// The layers of the net's wires at a GCell.
inline unsigned wireLayers(const Wires &w, int net, int x, int y) {
  unsigned out = 0;
  for (int k : w.byNet[net]) {
    const Run &r = w.runs[k];
    int along = x, track = y;
    if (r.v) {
      std::swap(along, track);
    }
    if (track == r.c && r.lo <= along && along <= r.hi) {
      out |= 1U << r.z;
    }
  }
  return out;
}

/// The ends of a via stack that lie outside the layers used there: a stub, kept so a rewritten net loses nothing.
inline unsigned stubEnds(unsigned via, unsigned used) {
  const unsigned low = via & (~via + 1U), high = 1U << (31 - __builtin_clz(via));
  if (used == 0) {
    return low | high;
  }
  unsigned ends = 0;
  if (low < (used & (~used + 1U))) {
    ends |= low;
  }
  if (high > used) {
    ends |= high;
  }
  return ends;
}

/// Adds the pin layers of a net: per pin line, its first access point (layer, x, y) the route touches; and via stubs.
inline void addPins(Wires &w, int net, const std::vector<std::string> &lines, const Points &vias) {
  Points at;
  for (const std::string &line : lines) {
    size_t p = line.find(',');
    while (p != std::string::npos && (p = line.find('(', p)) != std::string::npos) {
      int z = 0, x = 0, y = 0;
      const bool read = std::sscanf(line.c_str() + p, "( %d , %d , %d )", &z, &x, &y) == 3;
      const auto via = vias.find({x, y});
      if (read && ((wireLayers(w, net, x, y) | (via == vias.end() ? 0U : via->second)) >> z & 1U)) {
        at[{x, y}] |= 1U << z;
        break;
      }
      ++p;
    }
  }
  for (const auto &[xy, layers] : vias) {
    const auto pin = at.find(xy);
    const unsigned ends = stubEnds(layers, wireLayers(w, net, xy.first, xy.second) | (pin == at.end() ? 0U : pin->second));
    if (ends != 0) {
      at[xy] |= ends;
    }
  }
  for (const auto &[xy, layers] : at) {
    w.pins[net].push_back({xy.first, xy.second, layers});
  }
}

/// Reads the coefficient table of layer_swap_count.py --coef; returns the GCell size in DEF units.
inline int readTable(const std::string &path, Wires &w) {
  std::ifstream in(path);
  int g = 0, side = 0;
  size_t layers = 0, nets = 0;
  in >> g >> side >> w.um >> w.viaPrice >> layers >> nets;
  if (!in || g <= 0 || side <= 0 || layers < 2 || layers > 31) {
    stop("not a coefficient table: " + path);
  }
  w.R.resize(layers);
  w.C.resize(layers);
  w.coef.resize(nets);
  for (size_t z = 0; z < layers; ++z) {
    in >> w.R[z] >> w.C[z];
  }
  for (auto &[a, b] : w.coef) {
    in >> a >> b;
  }
  if (!in) {
    stop("the coefficient table ends early: " + path);
  }
  w.resize(nets, side);
  return g;
}

/// Reads the pins of the .net and the wires of the route, which must list the same nets in the same order.
inline void readDesign(const std::string &netFile, const std::string &route, Wires &w, int g) {
  std::ifstream nets(netFile), wires(route);
  Block n, r;
  size_t i = 0;
  while (readBlock(nets, n)) {
    if (!readBlock(wires, r) || r.name != n.name || i >= w.coef.size()) {
      stop("the route, the .net and the table do not list the same nets in the same order, from " + n.name);
    }
    addPins(w, static_cast<int>(i), n.lines, addRuns(w, static_cast<int>(i), r.lines, g));
    ++i;
  }
  if (i != w.coef.size() || readBlock(wires, r)) {
    stop("the route, the .net and the table differ in their number of nets");
  }
}

/// The layers a net touches at every GCell of its runs and pins.
inline Points netPoints(const Wires &w, int net) {
  Points at;
  for (int k : w.byNet[net]) {
    const Run &r = w.runs[k];
    for (int s = r.lo; s <= r.hi; ++s) {
      at[r.v ? std::make_pair(r.c, s) : std::make_pair(s, r.c)] |= 1U << r.z;
    }
  }
  for (const PinAt &p : w.pins[net]) {
    at[{p.x, p.y}] |= p.layers;
  }
  return at;
}

/// Writes one run in pieces that end wherever the net has a via or a pin: OpenROAD joins segments only at their ends.
inline void writeRun(std::ostream &out, const Wires &w, const Run &r, const Points &at, int g) {
  const std::string m = " metal" + std::to_string(r.z + 1);
  auto place = [&r](int s) { return r.v ? std::make_pair(r.c, s) : std::make_pair(s, r.c); };
  auto text = [&](int s) {
    const auto [x, y] = place(s);
    return std::to_string(x * g + g / 2) + " " + std::to_string(y * g + g / 2) + m;
  };
  int from = r.lo;
  for (int s = r.lo + 1; s <= r.hi; ++s) {
    const std::pair<int, int> here = place(s);
    const bool pin = std::any_of(w.pins[r.net].begin(), w.pins[r.net].end(),
                                 [&](const PinAt &p) { return p.x == here.first && p.y == here.second; });
    if (s == r.hi || pin || span(at.at(here)) > 0) {
      out << text(from) << ' ' << text(s) << '\n';
      from = s;
    }
  }
}

/// Writes a moved net afresh: its runs, then one via stack wherever it touches more than one layer.
inline void writeNet(std::ostream &out, const Wires &w, int net, int g) {
  std::vector<int> order = w.byNet[net];
  const Points at = netPoints(w, net);
  auto key = [&w](int k) {
    const Run &r = w.runs[k];
    return std::vector<int>{r.z, r.v, r.c, r.lo, r.hi};
  };
  std::sort(order.begin(), order.end(), [&](int a, int b) { return key(a) < key(b); });
  for (int k : order) {
    writeRun(out, w, w.runs[k], at, g);
  }
  for (const auto &[p, layers] : at) {
    const std::string s = std::to_string(p.first * g + g / 2) + " " + std::to_string(p.second * g + g / 2);
    for (int z = __builtin_ctz(layers); z < 31 - __builtin_clz(layers); ++z) {
      out << s << " metal" << z + 1 << ' ' << s << " metal" << z + 2 << '\n';
    }
  }
}

/// Copies the route with the moved nets written afresh; returns how many.
inline long writeRoute(const std::string &route, const std::string &path, const Wires &w, int g) {
  std::ifstream in(route);
  std::ofstream out(path);
  std::string line;
  int net = -1;
  long moved = 0;
  bool inside = false;
  while (std::getline(in, line)) {
    const bool open = !line.empty() && line[0] == '(', close = !line.empty() && line[0] == ')';
    net += open ? 1 : 0;
    inside = (inside || open) && !close;
    if (open || !inside || !w.changed[net]) {
      out << line << '\n';
    }
    if (open && w.changed[net]) {
      writeNet(out, w, net, g);
      ++moved;
    }
  }
  if (!out.flush()) {
    stop("could not write " + path);
  }
  return moved;
}
