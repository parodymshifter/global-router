// fast_tier_shared.h -- the fast tier's L / Z pattern candidates (Leg, Candidate, jogPositions, generateCandidates and what follows them): one copy that pd39route and sroute both include.
// It was two identical copies, one in each router (clone pass of 2026-12-22, HISTORY_COST_SWEEP.md Part 286). Included once per translation unit, at the place its code stood;
// not a standalone header: it uses the types the code before it declares.
#pragma once

// ---------------------------------------------------------------------------
// Fast tier: nproute's L/Z pattern candidates, verbatim.
// ---------------------------------------------------------------------------

/// A leg of a candidate path: one straight run.
struct Leg {
  bool horizontal; ///< whether it is horizontal
  int cross; ///< the row or column it runs on (cross)
  int a, b; ///< its low end a and high end b
  int entry; ///< entry: the end the path comes in at
};
using Candidate = std::vector<Leg>;

inline std::vector<int> jogPositions(int lo, int hi) {
  std::vector<int> out;
  int span = hi - lo;
  if (span < 2) {
    return out;
  }
  for (int num : {1, 2, 3}) {
    int p = lo + (span * num) / 4;
    if (p > lo && p < hi) {
      out.push_back(p);
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

inline std::vector<Candidate> generateCandidates(Point p1, Point p2) {
  std::vector<Candidate> out;
  int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
  int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
  bool dx = xa != xb, dy = ya != yb;
  if (!dx || !dy) {
    if (dx) {
      out.push_back({{true, p1.y, xa, xb, p1.x}});
    } else if (dy) {
      out.push_back({{false, p1.x, ya, yb, p1.y}});
    }
    return out;
  }
  out.push_back({{true, p1.y, xa, xb, p1.x}, {false, p2.x, ya, yb, p1.y}});
  out.push_back({{false, p1.x, ya, yb, p1.y}, {true, p2.y, xa, xb, p1.x}});
  for (int mid : jogPositions(xa, xb)) {
    out.push_back({{true, p1.y, std::min(p1.x, mid), std::max(p1.x, mid), p1.x},
                   {false, mid, ya, yb, p1.y},
                   {true, p2.y, std::min(mid, p2.x), std::max(mid, p2.x), mid}});
  }
  for (int mid : jogPositions(ya, yb)) {
    out.push_back({{false, p1.x, std::min(p1.y, mid), std::max(p1.y, mid), p1.y},
                   {true, mid, xa, xb, p1.x},
                   {false, p2.x, std::min(mid, p2.y), std::max(mid, p2.y), mid}});
  }
  return out;
}

/// A layer choice for one leg.
struct LayerChoice {
  int layer; ///< the layer
  double cost; ///< its cost
};

/// The layer of `layers` on which tile edges [a, b) cost least in all, the first of equals: costAt(i, layer, amount) is
/// the cost of the edge at coordinate i for a net that charges `amount` there.
template <class CostAt>
LayerChoice cheapestLayer(const RoutingGrid &g, const std::vector<int> &layers, int a, int b, int width, CostAt costAt) {
  LayerChoice best{layers.front(), std::numeric_limits<double>::max()};
  for (int l : layers) {
    const int amount = width + g.minSpacing[l];
    double cost = 0;
    for (int i = a; i < b; ++i) {
      cost += costAt(i, l, amount);
    }
    if (cost < best.cost) {
      best = {l, cost};
    }
  }
  return best;
}

/// The layers a routed tree edge ends on.
struct EdgeResult {
  int layerAtP1, layerAtP2; ///< the layer at the edge's first point (p1) and at its second (p2)
};

/// Writes a candidate's legs and the vias between them as segments; charge(leg, layer, amount) books each leg's use.
template <class Charge>
EdgeResult layCandidate(const Candidate &cand, const std::vector<int> &legLayer, const RoutingGrid &g, int width,
                        std::vector<Seg> &segs, Charge charge) {
  int curLayer = -1;
  for (size_t i = 0; i < cand.size(); ++i) {
    const Leg &leg = cand[i];
    const int l = legLayer[i];
    const Point at = leg.horizontal ? Point{leg.entry, leg.cross} : Point{leg.cross, leg.entry};
    if (curLayer != -1 && curLayer != l) {
      segs.push_back({at.x, at.y, curLayer, at.x, at.y, l});
    }
    curLayer = l;
    charge(leg, l, width + g.minSpacing[l]);
    if (leg.horizontal) {
      segs.push_back({leg.a, leg.cross, l, leg.b, leg.cross, l});
    } else {
      segs.push_back({leg.cross, leg.a, l, leg.cross, leg.b, l});
    }
  }
  return {cand.empty() ? -1 : legLayer[0], curLayer};
}

/// Reconciles every pin's own layer with the layer its tile was reached on (the pins).
inline void reconcilePins(std::vector<int> &nodeLayer, RoutedNet &rn) {
  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}
