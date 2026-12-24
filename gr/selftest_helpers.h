// selftest_helpers.h -- the self-test helpers pd39route and sroute share: selftest_check.h's check(), parse() and segsConnected().
// Included once, inside `namespace selftest`, by pd39_selftest.h's first part and by sroute_selftest.h (one copy instead of two;
// Part 286, clone pass of 2026-12-22). Not a standalone header: it uses what those two files include and readGr / Seg / Design from gr_io.
#pragma once

#include "selftest_check.h"

inline Design parse(const std::string &path, const char *text) {
  std::ofstream out(path);
  out << text;
  out.close();
  return readGr(path);
}

/// The tiles a set of segments covers, as sorted keys, and the links between neighbouring ones.
struct TileLinks {
  std::vector<long long> nodes;                       ///< the tiles' keys (nodes)
  std::vector<std::pair<long long, long long>> links; ///< the pairs of keys linked

  /// The key of tile (x, y) on layer l.
  static long long key(int x, int y, int l) { return (static_cast<long long>(l) * 100000 + y) * 100000 + x; }

  /// Adds a run of n + 1 tiles from a key, a step apart, and the links along it.
  void addRun(long long from, long long step, int n) {
    for (int i = 0; i <= n; ++i) {
      nodes.push_back(from + i * step);
      if (i < n) {
        links.emplace_back(from + i * step, from + (i + 1) * step);
      }
    }
  }

  /// Adds a segment: a wire along x or y, or else a via's two ends.
  void add(const Seg &s) {
    if (s.l1 == s.l2 && s.x1 == s.x2) {
      addRun(key(s.x1, std::min(s.y1, s.y2), s.l1), key(0, 1, 0), std::abs(s.y2 - s.y1));
    } else if (s.l1 == s.l2 && s.y1 == s.y2) {
      addRun(key(std::min(s.x1, s.x2), s.y1, s.l1), 1, std::abs(s.x2 - s.x1));
    } else {
      addRun(key(s.x1, s.y1, s.l1), key(0, 0, s.l2) - key(0, 0, s.l1), 1);
    }
  }
};

inline bool segsConnected(const std::vector<Seg> &segs) {
  TileLinks tiles;
  for (const Seg &s : segs) {
    tiles.add(s);
  }
  std::vector<long long> &nodes = tiles.nodes;
  std::sort(nodes.begin(), nodes.end());
  nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());
  if (nodes.empty()) {
    return true;
  }
  std::vector<int> parent(nodes.size());
  std::iota(parent.begin(), parent.end(), 0);
  std::function<int(int)> find = [&](int a) {
    while (parent[a] != a) {
      parent[a] = parent[parent[a]];
      a = parent[a];
    }
    return a;
  };
  auto idx = [&](long long k) {
    return static_cast<int>(std::lower_bound(nodes.begin(), nodes.end(), k) - nodes.begin());
  };
  for (auto &lk : tiles.links) {
    int a = find(idx(lk.first)), b = find(idx(lk.second));
    if (a != b) {
      parent[a] = b;
    }
  }
  const int root = find(0);
  return std::all_of(parent.begin(), parent.end(), [&](int p) { return find(p) == root; });
}
