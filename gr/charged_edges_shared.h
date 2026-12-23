// charged_edges_shared.h -- the grid edges that a net's charge records cover: one copy that pd39route and sroute both
// include (Part 290, clone pass). Included once per translation unit; not a standalone header: it uses the types the code
// before it declares.
#pragma once

/// A grid edge: whether it is horizontal, and its index in that direction's arrays.
using EdgeRef = std::pair<bool, size_t>;

/// Appends every edge the charge records cover.
inline void appendChargedEdges(const RoutingGrid &g, const std::vector<ChargeRecord> &charges, std::vector<EdgeRef> &edges) {
  for (const ChargeRecord &c : charges) {
    for (int i = c.a; i < c.b; ++i) {
      edges.push_back({c.horizontal, c.horizontal ? g.hIndex(i, c.cross, c.layer) : g.vIndex(c.cross, i, c.layer)});
    }
  }
}

/// Every edge either list of charge records covers, sorted, each once.
inline std::vector<EdgeRef> chargedEdges(const RoutingGrid &g, const std::vector<ChargeRecord> &a,
                                  const std::vector<ChargeRecord> &b) {
  std::vector<EdgeRef> edges;
  appendChargedEdges(g, a, edges);
  appendChargedEdges(g, b, edges);
  std::sort(edges.begin(), edges.end());
  edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
  return edges;
}
