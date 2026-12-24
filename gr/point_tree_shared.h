// point_tree_shared.h -- Point and the small tree helper that follow it: one copy that pd39route and sroute both include.
// It was two identical copies, one in each router (clone pass of 2026-12-22, HISTORY_COST_SWEEP.md Part 286). Included once per translation unit, at the place its code stood;
// not a standalone header: it uses the types the code before it declares.
#pragma once

/// A point: a tile of the 2D grid.
struct Point {
  int x, y; ///< its column x and row y
};

/// The point outside the tree with the least distance to it (the first of equals); -1 if none is left.
inline int nearestOutside(const std::vector<bool> &inTree, const std::vector<int> &bestDist) {
  int pick = -1;
  for (size_t i = 0; i < inTree.size(); ++i) {
    if (!inTree[i] && (pick < 0 || bestDist[i] < bestDist[pick])) {
      pick = static_cast<int>(i);
    }
  }
  return pick;
}

inline std::vector<std::pair<int, int>> mstEdges(const std::vector<Point> &pts) {
  size_t n = pts.size();
  std::vector<std::pair<int, int>> edges;
  if (n < 2) {
    return edges;
  }
  std::vector<bool> inTree(n, false);
  std::vector<int> bestDist(n, std::numeric_limits<int>::max());
  std::vector<int> bestFrom(n, -1);
  inTree[0] = true;
  for (size_t i = 1; i < n; ++i) {
    bestDist[i] = std::abs(pts[i].x - pts[0].x) + std::abs(pts[i].y - pts[0].y);
    bestFrom[i] = 0;
  }
  for (size_t step = 1; step < n; ++step) {
    const int pick = nearestOutside(inTree, bestDist);
    inTree[pick] = true;
    edges.emplace_back(bestFrom[pick], pick);
    for (size_t i = 0; i < n; ++i) {
      if (inTree[i]) {
        continue;
      }
      int d = std::abs(pts[i].x - pts[pick].x) + std::abs(pts[i].y - pts[pick].y);
      if (d < bestDist[i]) {
        bestDist[i] = d;
        bestFrom[i] = pick;
      }
    }
  }
  return edges;
}

/// The net's pin tiles, each once, in the order the net lists them.
inline std::vector<Point> distinctPins(const Net &n) {
  std::vector<Point> pts;
  for (const Pin &p : n.pins) {
    if (std::none_of(pts.begin(), pts.end(), [&](const Point &q) { return q.x == p.x && q.y == p.y; })) {
      pts.push_back({p.x, p.y});
    }
  }
  return pts;
}
