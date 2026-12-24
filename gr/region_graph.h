// region_graph.h -- the region model the bound programs share (Part 290, clone pass: one copy for lpbound and
// cgbound): a window of tiles is a graph whose nodes are its tiles plus one node O for everything outside, and whose
// edges are the 2D tile edges with at least one end inside. Each program keeps its own Graph and NetTerms types.
#pragma once

#include "gr_io.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace {

/// A window of tiles, both corners included.
struct Region {
  int x0, y0, x1, y1; ///< its corner tiles, (x0, y0) and (x1, y1)
};

/// The node of a tile: its number inside the region, or `outside`.
int nodeOf(const Region &r, int x, int y, int outside) {
  if (x < r.x0 || x > r.x1 || y < r.y0 || y > r.y1) {
    return outside;
  }
  return (y - r.y0) * (r.x1 - r.x0 + 1) + (x - r.x0);
}

/// Sizes a graph for the region: its tiles, then O (the last node).
template <class GraphT> void startRegionGraph(GraphT &G, const Region &r) {
  G.nNodes = (r.x1 - r.x0 + 1) * (r.y1 - r.y0 + 1) + 1;
  G.adj.assign(G.nNodes, {});
}

/// Appends the edge a-b to a graph.
template <class GraphT> void addRegionEdge(GraphT &G, int a, int b, double cap) {
  const int e = static_cast<int>(G.edges.size());
  G.edges.push_back({a, b, cap});
  G.adj[a].push_back({b, e});
  G.adj[b].push_back({a, e});
}

/// The capacity of a tile edge summed over the layers: dir 0 is (x,y)-(x+1,y), dir 1 is (x,y)-(x,y+1).
double edgeCap2D(const gr_io::RoutingGrid &g, int x, int y, int dir) {
  double c = 0;
  for (int l = 0; l < g.nLayers; ++l) {
    c += std::max(0, dir == 0 ? g.hcap[g.hIndex(x, y, l)] : g.vcap[g.vIndex(x, y, l)]);
  }
  return c;
}

/// Calls visit(x, y, dir, a, b) for every tile edge of one direction (dir 0 horizontal, 1 vertical) with an end in the
/// region; an outside end is node O.
template <class Visit> void forEachEdgeOfDir(const gr_io::RoutingGrid &g, const Region &r, int O, int dir, Visit &visit) {
  const int dx = dir == 0 ? 1 : 0, dy = 1 - dx;
  const int yEnd = std::min(g.ny - 1 - dy, r.y1 + dx), xEnd = std::min(g.nx - 1 - dx, r.x1 + dy);
  for (int y = std::max(0, r.y0 - 1); y <= yEnd; ++y) {
    for (int x = std::max(0, r.x0 - 1); x <= xEnd; ++x) {
      const int a = nodeOf(r, x, y, O), b = nodeOf(r, x + dx, y + dy, O);
      if (a != O || b != O) {
        visit(x, y, dir, a, b);
      }
    }
  }
}

/// Calls visit(x, y, dir, a, b) for every tile edge with an end in the region, dir 0 first; an outside end is node O.
template <class Visit> void forEachRegionEdge(const gr_io::RoutingGrid &g, const Region &r, int O, Visit visit) {
  forEachEdgeOfDir(g, r, O, 0, visit);
  forEachEdgeOfDir(g, r, O, 1, visit);
}

/// A net's terminals in the region: the distinct nodes of its pins, sorted; empty for a net that costs nothing here (all its pins on one node) and
/// for one above 1000 pins, which ISPD 2008 exempts.
std::vector<int> regionTerminals(const gr_io::Net &n, const Region &r, int O) {
  std::vector<int> t;
  if (n.pins.size() > 1000) {
    return t;
  }
  for (const gr_io::Pin &p : n.pins) {
    t.push_back(nodeOf(r, p.x, p.y, O));
  }
  std::sort(t.begin(), t.end());
  t.erase(std::unique(t.begin(), t.end()), t.end());
  if (t.size() < 2) {
    t.clear();
  }
  return t;
}

} // namespace
