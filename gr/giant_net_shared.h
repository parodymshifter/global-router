// giant_net_shared.h -- the routing of a giant net (a fixed shape that charges its usage and never searches): one copy that pd39route and sroute both include.
// It was two identical copies, one in each router (clone pass of 2026-12-22, HISTORY_COST_SWEEP.md Part 286). Included once per translation unit, at the place its code stood;
// not a standalone header: it uses the types the code before it declares.
#pragma once

/// A straight wire on one layer, along a row or a column.
struct StraightWire {
  bool horizontal; ///< whether the wire is horizontal
  int cross;       ///< the row (column) it crosses at
  int a, b;        ///< its ends, a before b
  int layer;       ///< its layer
};

/// Charges a net's straight wire to the usage.
inline void chargeStraight(const RoutingGrid &g, Usage &usage, RoutedNet &rn, const StraightWire &wire) {
  const auto [horizontal, cross, a, b, l] = wire;
  if (a == b) {
    return;
  }
  int amount = rn.net->minWidth + g.minSpacing[l];
  for (int k = a; k < b; ++k) {
    (horizontal ? usage.h[g.hIndex(k, cross, l)] : usage.v[g.vIndex(cross, k, l)]) += amount;
  }
  rn.charges.push_back({horizontal, cross, a, b, l, amount});
}

// Giant nets: same fixed-shape, usage-charging exemption as mroute's, using
// whichever tier's charging convention (the two are identical) since giant
// nets never search either way.
inline void routeGiantNet(const RoutingGrid &g, Usage &usage, const LayerPlan &lp, RoutedNet &rn) {
  std::vector<int> nodeLayer(rn.pts.size(), -1);
  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    int hl = lp.hLayers.front(), vl = lp.vLayers.front();
    int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
    int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
    int layerAtP1 = hl, layerAtP2 = vl;
    if (xa != xb) {
      chargeStraight(g, usage, rn, {true, p1.y, xa, xb, hl});
      rn.segs.push_back({xa, p1.y, hl, xb, p1.y, hl});
    } else {
      layerAtP1 = layerAtP2 = (ya != yb) ? vl : hl;
    }
    if (ya != yb) {
      if (xa != xb) {
        rn.segs.push_back({p2.x, p1.y, hl, p2.x, p1.y, vl});
      }
      chargeStraight(g, usage, rn, {false, p2.x, ya, yb, vl});
      rn.segs.push_back({p2.x, ya, vl, p2.x, yb, vl});
    }
    reconcile(nodeLayer, e.first, layerAtP1, p1, rn.segs);
    reconcile(nodeLayer, e.second, layerAtP2, p2, rn.segs);
  }
  reconcilePins(nodeLayer, rn);
}
