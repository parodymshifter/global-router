// search_region_shared.h -- the maze search's box of tiles, a found path and the walk that turns a path into wires: one
// copy that pd39route and sroute both include (Part 290, clone pass). Included once per translation unit, at the place
// its code stood; not a standalone header: it uses the types the code before it declares.
#pragma once

/// The box of tiles and layers one search may use, and the numbering of its nodes.
struct RegionBox {
  int x0 = 0, y0 = 0, w = 0, h = 0, nLayers = 0; ///< its low corner (x0, y0), width (w), height (h) and number of layers (n layers)

  /// Places (moves) the box; returns its number of nodes.
  size_t place(int x0_, int y0_, int w_, int h_, int nLayers_) {
    x0 = x0_;
    y0 = y0_;
    w = w_;
    h = h_;
    nLayers = nLayers_;
    return static_cast<size_t>(w) * h * nLayers;
  }
  /// Whether tile (x, y) is in the box.
  bool inRegion(int x, int y) const { return x >= x0 && x < x0 + w && y >= y0 && y < y0 + h; }
  /// The index (idx) of the node of tile (x, y) on layer l.
  int idx(int x, int y, int l) const { return (l * h + (y - y0)) * w + (x - x0); }
  /// The tile and layer of node i.
  void coordsOf(int i, int &x, int &y, int &l) const {
    l = i / (w * h);
    int rem = i % (w * h);
    y = y0 + rem / w;
    x = x0 + rem % w;
  }
};

/// One tile and layer of a found path.
struct PathNode {
  int x, y, l; ///< its tile (x, y) and layer (l)
};

/// What a two-terminal search returns: whether it reached the target, and the path to it.
struct DijkstraResult {
  bool found = false; ///< whether a path was found
  std::vector<PathNode> path; ///< the path, node by node
};

/// The last index of the straight one-layer run of `path` that starts at index i and goes on through i + 1.
inline size_t straightRunEnd(const std::vector<PathNode> &path, size_t i) {
  const PathNode &a = path[i];
  const bool horizontal = a.y == path[i + 1].y;
  size_t j = i + 1;
  while (j + 1 < path.size() && path[j + 1].l == a.l &&
         (horizontal ? (path[j + 1].y == a.y) : (path[j + 1].x == a.x))) {
    ++j;
  }
  return j;
}

/// Writes a path as segments: a via for each layer change and one wire per straight run. Each run is given to
/// onRun(horizontal, cross, lo, hi, layer), which charges it, before its segment is written.
template <class OnRun> void layPath(const std::vector<PathNode> &path, std::vector<Seg> &segs, OnRun onRun) {
  size_t i = 0;
  while (i + 1 < path.size()) {
    const PathNode &a = path[i];
    const PathNode &b = path[i + 1];
    if (a.l != b.l) {
      segs.push_back({a.x, a.y, a.l, b.x, b.y, b.l});
      ++i;
      continue;
    }
    const size_t j = straightRunEnd(path, i);
    if (a.y == b.y) {
      const int lo = std::min(a.x, path[j].x), hi = std::max(a.x, path[j].x);
      onRun(true, a.y, lo, hi, a.l);
      segs.push_back({lo, a.y, a.l, hi, a.y, a.l});
    } else {
      const int lo = std::min(a.y, path[j].y), hi = std::max(a.y, path[j].y);
      onRun(false, a.x, lo, hi, a.l);
      segs.push_back({a.x, lo, a.l, a.x, hi, a.l});
    }
    i = j;
  }
}
