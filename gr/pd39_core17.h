// pd39_core17.h -- part 17 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 15085-15952 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// What the via negotiation did (its report).
struct ViaNegotiationReport {
  long long bestOverflow = std::numeric_limits<long long>::max(); ///< the best round's overflow
  int bestRound = -1; ///< the best round, or -1
  int roundsRun = 0; ///< rounds run
  bool convergedToZero = false; ///< whether it converged to zero overflow
  bool stalled = false; ///< whether it stalled: stopped without gain
};

/// This file's own new mechanism: bundles one history mechanism's own 8
/// knobs into a single by-value struct, so negotiateViaAssignment's own
/// signature (now configuring two independent history mechanisms, via and
/// wire) doesn't grow past 20 raw parameters. Every field's default matches
/// nv1route's own previous raw-parameter defaults exactly.
struct HistKnobs {
  double step = 0.05; ///< the additive step
  HistMode mode = HistMode::kAdditive; ///< the growth mode: add, mult or ratio
  double factor = 1.1; ///< the factor in mult mode
  int streakThreshold = 1; ///< the streak of over-capacity rounds before it grows
  bool scaleByOverflow = false; ///< whether each step is scaled by the overflow
  bool relaxEnabled = true; ///< whether growth is undone (relaxed) once an edge is no longer overflowed
  double ratioExponent = 1.0; ///< the exponent in ratio mode
  double exponentEscalation = 0.0; ///< the exponent's escalation per round
};

/// The whole new stage, replacing fr7route's own one-shot assignLayers: drop
/// any inherited degenerate zero-length segments, then either (default)
/// reconstruct each net's real tree once and run round 0 of the joint
/// via-cost/capacity-aware DP (see buildNetTree/layerAssignDP/commitNetTree
/// above) exactly like fr7route's own single pass, then keep negotiating --
/// or, if NV2ROUTE_VIA_AWARE=0 opts out globally, fall back to fr5route's
/// own already-proven-correct independent-greedy-plus-stitching path (no
/// negotiation loop makes sense without via-awareness). A net whose tree
/// reconstruction or DP fails in round 0 (should be rare -- see
/// buildNetTree's own comment) falls back to the same greedy path for that
/// one net, still charged for consistency, and is never revisited again
/// (there is no DP result to renegotiate). Mutates `nets` in place -- called
/// once, after route() has fully converged, and before writeSolution.
/// pd3route: which layer assignment runs. kInherited is nv2route's, byte
/// for byte. kNthu is NTHU-Route 2.0's approach (Layerassignment.cpp): unit
/// tile edges, hard wire capacity, via count as the objective, and NTHU's
/// net order -- see the file header.
enum class LaMode { kInherited, kNthu };

inline bool parseLaMode(const char *v, LaMode &out, std::string &err) {
  out = v ? out : LaMode::kNthu;
  return parseWord<LaMode>(v, "PD3ROUTE_LA", {"nthu", LaMode::kNthu}, {"inherited", LaMode::kInherited}, out, err);
}

// Splits every multi-tile tree edge into unit (one-tile) edges, so the DP
// can change layer at any tile instead of holding a whole straight leg on
// one layer. Interior tiles get new nodes; they are never existing nodes
// (buildNetTree already splits a leg at every node lying on it), so the
// result is still a tree with the same tile coverage.
inline void splitToUnitEdges(const NetTree &in, NetTree &out) {
  // pd37route: cleared, not reassigned, so a reused `out` keeps its
  // capacity (the same contents).
  out.nodes.assign(in.nodes.begin(), in.nodes.end());
  out.edges.clear();
  for (const NetTree::Edge &e : in.edges) {
    int prev = e.a;
    Point pa = in.nodes[e.a];
    int startCoord = e.horizontal ? pa.x : pa.y;
    int endCoord = e.horizontal ? in.nodes[e.b].x : in.nodes[e.b].y;
    if (startCoord == endCoord) { // defensive: buildNetTree never emits one
      out.edges.push_back(e);
      continue;
    }
    int step = endCoord > startCoord ? 1 : -1;
    for (int c = startCoord + step; c != endCoord; c += step) {
      int nn = static_cast<int>(out.nodes.size());
      out.nodes.push_back(e.horizontal ? Point{c, e.cross} : Point{e.cross, c});
      int lo = std::min(c - step, c);
      out.edges.push_back({prev, nn, e.horizontal, e.cross, lo, lo + 1});
      prev = nn;
    }
    int lo = std::min(endCoord - step, endCoord);
    out.edges.push_back({prev, e.b, e.horizontal, e.cross, lo, lo + 1});
  }
  if (out.adj.size() > out.nodes.size()) {
    out.adj.resize(out.nodes.size());
  }
  for (std::vector<int> &a : out.adj) {
    a.clear();
  }
  out.adj.resize(out.nodes.size());
  for (int ei = 0; ei < static_cast<int>(out.edges.size()); ++ei) {
    out.adj[out.edges[ei].a].push_back(ei);
    out.adj[out.edges[ei].b].push_back(ei);
  }
}

// ---------------------------------------------------------------------------
// pd6route's own mechanism: 2-pin-piece reroutes (NTHU-Route's granularity).
//
// A net's 2D wiring is taken as a tree of unit tile edges (buildNetTree with
// dropCycles and pin nodes, split to unit edges). Its key tiles are its pin
// tiles and every tile whose degree is not 2; a piece is a maximal path
// between two key tiles. Rerouting a piece: take it out (the tree falls into
// two parts, A holding one end and B the other), then reconnect A to B with
// one MSMV search from every tile of A to any tile of B -- NTHU reconnects
// only the piece's two endpoints; attaching anywhere on either part is
// strictly more freedom. The rest of the net never moves. The result is
// still a tree: the path's interior tiles are neither A's (the search would
// have started there) nor B's (it stops at the first B tile).
//
// Which pieces: those with an overflowed tile edge, or (box != nullptr)
// those with a tile inside the box. Each is attempted once per call, in the
// net's current state; `accept` decides whether a locally worse piece
// reroute is kept (kKeep) or undone (kRevert). On return the net's segs and
// charges are its unit tile edges on layer 0, usage matches them, and a
// dropped redundant cycle stretch is no longer charged.
// ---------------------------------------------------------------------------

struct TileBox; // a box of tiles, defined with the region stage; only its fields are read here
bool tileInBox(const TileBox *box, int x, int y);

#include "pd39_pieces.h"

/// Part 236: notes the tiles the L / Z candidates can read: the ends' bounding box.
inline void noteReadBox(const Point &pa, const Point &pb) {
  for (int y = std::min(pa.y, pb.y); y <= std::max(pa.y, pb.y); ++y) {
    for (int x = std::min(pa.x, pb.x); x <= std::max(pa.x, pb.x); ++x) {
      gReadTiles->push_back(y * gReadNx + x);
    }
  }
}

/// A candidate route's legs as unit edges.
inline std::vector<UnitEdge> candidateEdges(const Candidate &cand) {
  std::vector<UnitEdge> edges;
  for (const Leg &leg : cand) {
    for (int c = leg.a; c < leg.b; ++c) {
      edges.push_back(leg.horizontal ? UnitEdge{true, c, leg.cross} : UnitEdge{false, leg.cross, c});
    }
  }
  return edges;
}

/// The cost of a piece's new edges; infinity when one has no room or meets the rest of the net (`tiles`) between the ends.
template <class Tiles>
double patternPieceCost(const RoutingGrid &g, const Usage &usage, const Prices &prices, int amount, long long endA, long long endB,
                        const Tiles &tiles, const std::vector<UnitEdge> &edges) {
  auto onNet = [&](long long k) { return k != endA && k != endB && tiles.count(k); };
  double cost = 0;
  for (const UnitEdge &u : edges) {
    const size_t i = u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0);
    const long long room = u.h ? usage.capH[i] - usage.h[i] : usage.capV[i] - usage.v[i];
    const auto [ka, kb] = endKeys(u);
    if (room < amount || onNet(ka) || onNet(kb)) {
      return std::numeric_limits<double>::infinity();
    }
    cost += u.h ? wireCostH(prices, i, amount) : wireCostV(prices, i, amount);
  }
  return cost;
}

/// The cheapest L or Z route between a piece's ends that fits; empty when none does.
template <class Tiles>
std::vector<UnitEdge> bestPatternPiece(const RoutingGrid &g, const Usage &usage, const Prices &prices, int amount, long long endA,
                                       long long endB, const Tiles &tiles) {
  const Point pa = tileOf(endA), pb = tileOf(endB);
  if (gReadTiles) {
    noteReadBox(pa, pb);
  }
  double bestCost = std::numeric_limits<double>::infinity();
  std::vector<UnitEdge> best;
  for (const Candidate &cand : generateCandidates(pa, pb)) {
    std::vector<UnitEdge> edges = candidateEdges(cand);
    const double cost = patternPieceCost(g, usage, prices, amount, endA, endB, tiles, edges);
    if (cost < bestCost) {
      bestCost = cost;
      best = std::move(edges);
    }
  }
  return best;
}

// rerouteNetPiecesPart6CaseStep: one statement of rerouteNetPiecesPart6Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> std::optional<bool> rerouteNetPiecesPart6CaseStep(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &rn, T6 &margin, T7 &amount, T8 &apply, T9 &endA, T10 &endB, T11 &sources, T12 &sinks, T13 &seenT, T14 &oldCh, T15 &fresh, T16 &patterned) {
if (!patterned) {
  const bool probe = detourProbeSample(std::min(endA, endB), std::max(endA, endB)); // Part 235, trace only
  const auto tm0 = std::chrono::steady_clock::now();
  MSMVResult r = routeStepMSMV(g, prices, lp, region, sources, sinks, rn.net->minWidth, margin, true);
  if (!r.found) {
    for (const ChargeRecord &c : oldCh) {
      apply(c, +1);
    }
    return std::optional<bool>(false);
  }
  for (size_t k = 1; k < r.path.size(); ++k) {
    const PathNode &p = r.path[k - 1], &q = r.path[k];
    fresh.push_back(p.y == q.y ? UnitEdge{true, std::min(p.x, q.x), p.y} : UnitEdge{false, p.x, std::min(p.y, q.y)});
  }
  if (probe) {
    const long long ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - tm0).count();
    std::vector<std::array<int, 3>> me;
    for (const UnitEdge &u : fresh) {
      me.push_back({u.h ? 1 : 0, u.x, u.y});
    }
    Point pa = tileOf(endA);
    Point pb = tileOf(endB);
    detourProbe(g, usage, prices, amount, pa, pb, margin, seenT, me, ns);
  }
}
  return std::nullopt;
}

// rerouteNetPiecesPart6Case, part 10: the next statements of the test
inline void rerouteNetPiecesPart6CasePart10() {
  if (!gA1Dry) {
    ++piecesTotal;
  }
}

// rerouteNetPiecesPart6Case, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void rerouteNetPiecesPart6CasePart11(T0 &st, T1 &charge, T2 &apply, T3 &fresh, T4 &newCh) {
  for (const UnitEdge &u : fresh) {
    newCh.push_back(charge(u));
    apply(newCh.back(), +1);
  }
  ++st.pieces;
}

/// Which pieces a net's reroute takes: those that touch the box, or with no box those with an overflowed edge.
struct PieceWanted {
  const RoutingGrid &g; ///< the grid (g)
  const Usage &usage; ///< the usage read
  const std::vector<UnitEdge> &ue; ///< ue: the net's unit edges
  const TileBox *box; ///< the box, or null

  /// Whether one edge calls for its piece's reroute.
  bool edge(const UnitEdge &u) const {
    if (box) {
      const auto [a, b] = endsOf(u);
      return tileInBox(box, a.x, a.y) || tileInBox(box, b.x, b.y);
    }
    const size_t i = u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0);
    return u.h ? usage.h[i] > usage.capH[i] : usage.v[i] > usage.capV[i];
  }
  /// Whether any edge of the piece does.
  bool operator()(const std::vector<int> &piece) const {
    return std::any_of(piece.begin(), piece.end(), [&](int e) { return edge(ue[e]); });
  }
};

/// rerouteNetPieces, one piece: takes the next wanted piece out and routes it again. True when no piece is left.
template <class Apply>
bool rerouteNextPiece(const RoutingGrid &g, Usage &usage, const Prices &prices, const LayerPlan &lp, SearchRegion &region,
                      RoutedNet &rn, int margin, AcceptMode accept, const TileBox *box, PieceStats &st,
                      std::vector<UnitEdge> &ue, int amount, Apply &apply, const std::set<long long> &pins,
                      std::set<std::pair<long long, long long>> &tried) {
  const Piece piece = PieceFinder(ue, pins).next(tried, PieceWanted{g, usage, ue, box});
  if (piece.edges.empty()) {
    return true;
  }
  tried.insert(std::minmax(piece.endA, piece.endB));
  PieceCut cut(ue, piece);
  if (cut.rootA == cut.rootB) {
    return false; // not a tree after all -- leave this piece alone
  }
  std::vector<PathNode> sources;
  std::vector<Point> sinks;
  cut.eachTile([&](const Point &t, bool inA) {
    if (inA) {
      sources.push_back({t.x, t.y, 0});
    } else {
      sinks.push_back(t);
    }
  });
  auto charge = [&](const UnitEdge &u) { return unitCharge(u, amount); };
  std::vector<ChargeRecord> oldCh, newCh;
  for (int e : piece.edges) {
    oldCh.push_back(charge(ue[e]));
  }
  const long long before = overflowOverUnion(g, usage, oldCh, oldCh);
  for (const ChargeRecord &c : oldCh) {
    apply(c, -1);
  }
  std::vector<UnitEdge> fresh;
  if (patternFirst) {
    fresh = bestPatternPiece(g, usage, prices, amount, piece.endA, piece.endB, cut.tiles);
  }
  bool patterned = !fresh.empty();
  if (patterned) {
    ++st.patterned;
    patternedTotal += gA1Dry ? 0 : 1;
  }
  if (auto optPart = rerouteNetPiecesPart6CaseStep(g, usage, prices, lp, region, rn, margin, amount, apply, piece.endA, piece.endB, sources, sinks, cut.tiles, oldCh, fresh, patterned)) {
    return *optPart;
  }
  rerouteNetPiecesPart6CasePart10();
  rerouteNetPiecesPart6CasePart11(st, charge, apply, fresh, newCh);
  const long long after = overflowOverUnion(g, usage, oldCh, newCh);
  if (revertReroute(accept, before, after)) {
    for (const ChargeRecord &c : newCh) {
      apply(c, -1);
    }
    for (const ChargeRecord &c : oldCh) {
      apply(c, +1);
    }
    ++st.reverted;
    return false;
  }
  ue = cut.joined(ue, fresh);
  return false;
}

inline PieceStats rerouteNetPieces(const RoutingGrid &g, Usage &usage, const Prices &prices, const LayerPlan &lp,
                            SearchRegion &region, RoutedNet &rn, int margin, AcceptMode accept,
                            const TileBox *box) {
  NetClock netClock(rn.net, kNtMaze); // Part 131
  PieceStats st;
  std::vector<UnitEdge> ue;
  std::set<long long> pins;
  if (!netUnitEdges(rn, ue, pins)) {
    st.ok = false;
    return st;
  }
  const int amount = rn.net->minWidth + g.minSpacing[0];
  auto apply = [&](const ChargeRecord &c, int sign) {
    if (c.horizontal) {
      usage.h[g.hIndex(c.a, c.cross, 0)] += sign * c.amount;
    } else {
      usage.v[g.vIndex(c.cross, c.a, 0)] += sign * c.amount;
    }
  };
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  for (const UnitEdge &u : ue) {
    apply(unitCharge(u, amount), +1);
  }
  std::set<std::pair<long long, long long>> tried; // piece endpoint pairs attempted this call
  for (int guard = 0; guard < 100000; ++guard) {
    if (rerouteNextPiece(g, usage, prices, lp, region, rn, margin, accept, box, st, ue, amount, apply, pins, tried)) {
      break;
    }
  }
  storeUnitEdges(rn, ue, amount);
  return st;
}

// ---------------------------------------------------------------------------
// pd7route's own mechanism: overflow-safe wirelength and bend recovery.
//
// After the 2D stages, every piece of every net (pieces as in
// rerouteNetPieces) is taken out and the two parts of the net's tree are
// reconnected by a bend-aware search: 1 per tile edge plus `bend` per change
// of direction, and a tile edge is usable only if this piece fits in it
// (usage + amount <= capacity). The new piece is kept only if its cost is
// strictly lower than the old piece's (its length plus `bend` per interior
// corner). Since every tile edge the new piece uses has room for it, the
// local overflow never rises -- a zero-overflow solution stays zero.
//
// Why bends: every 2D corner forces at least one via (horizontal and
// vertical wires live on different layers), and on adaptec1 this project's
// vias outnumber NTHU-Route's by 2.2x (3.93M vs 1.77M) against 1.3x for wire
// (4.75M vs 3.59M). The negotiation stages price congestion only (the WL
// weight decays to ~1e-4) and never price a turn.
// ---------------------------------------------------------------------------

/// The wirelength (Wl) recovery's settings.
struct WlSettings {
  bool enabled = true; ///< enabled by PD7ROUTE_WL
  // Defaults from the adaptec1 sweep (HISTORY_COST_SWEEP.md Part 69): the
  // box margin mattered more than the corner cost (bend 3 / 4 passes:
  // margin 3 -> 6050170 scored WL, margin 8 -> 5991707).
  int passes = 4;      ///< PD7ROUTE_WL_PASSES
  double bend = 3.0;   ///< PD7ROUTE_WL_BEND: cost of a corner, in tile edges
  int margin = 8;      ///< PD7ROUTE_WL_MARGIN: box around the two parts
};

inline bool parseWlSettings(const char *enabled, const char *passes, const char *bend, const char *margin,
                     WlSettings &out, std::string &err) {
  WlSettings w;
  if (!parseFlag01(enabled, "PD7ROUTE_WL", w.enabled, err) ||
      !parseAtLeast(passes, "PD7ROUTE_WL_PASSES", 0, w.passes, err) ||
      !parseAtLeast(margin, "PD7ROUTE_WL_MARGIN", 0, w.margin, err)) {
    return false;
  }
  if (bend) {
    char *end = nullptr;
    double b = std::strtod(bend, &end);
    if (end == bend || *end != '\0' || !std::isfinite(b) || b < 0.0) {
      err = std::string("PD7ROUTE_WL_BEND must be a finite number >= 0 (got '") + bend + "')";
      return false;
    }
    w.bend = b;
  }
  out = w;
  return true;
}

/// The bend-aware search over (tile, arrival direction) states of one box: its tables and queue.
struct BendSearch {
  using Entry = std::pair<double, int>; ///< queue entry: a state's estimated total cost, and the state

  int x0;                   ///< x0, the box's left column
  int y0;                   ///< y0, its bottom row
  int x1;                   ///< x1, its right column
  int y1;                   ///< y1, its top row
  int w;                    ///< its width
  std::vector<double> dist; ///< dist: the distance per state: the cheapest cost so far
  std::vector<int> par;     ///< per state: the state before it, -1 at a source
  std::vector<char> isSink; ///< per tile: whether it is a sink
  int sx0;                  ///< the sinks' bounding box: left (sx0)
  int sx1;                  ///< the sinks' right (sx1)
  int sy0;                  ///< the sinks' bottom (sy0)
  int sy1;                  ///< the sinks' top (sy1)
  std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> q; ///< q: the open states

  /// An empty search of the box, aimed at `sinks`.
  BendSearch(int bx0, int by0, int bx1, int by1, const std::vector<Point> &sinks)
      : x0(bx0), y0(by0), x1(bx1), y1(by1), w(x1 - x0 + 1),
        dist(static_cast<size_t>(w) * (y1 - y0 + 1) * 2, std::numeric_limits<double>::infinity()), par(dist.size(), -1),
        isSink(static_cast<size_t>(w) * (y1 - y0 + 1), 0), sx0(sinks[0].x), sx1(sinks[0].x), sy0(sinks[0].y), sy1(sinks[0].y) {
    for (const Point &s : sinks) {
      if (!inside(s.x, s.y)) {
        continue;
      }
      isSink[(s.y - y0) * w + (s.x - x0)] = 1;
      sx0 = std::min(sx0, s.x);
      sx1 = std::max(sx1, s.x);
      sy0 = std::min(sy0, s.y);
      sy1 = std::max(sy1, s.y);
    }
  }

  /// Whether the tile is inside the box.
  bool inside(int x, int y) const { return x >= x0 && x <= x1 && y >= y0 && y <= y1; }
  /// The id of the state of tile (x, y) reached in direction d (0 horizontal, 1 vertical).
  int id(int x, int y, int d) const { return ((y - y0) * w + (x - x0)) * 2 + d; }
  /// A lower bound on the cost from (x, y) to a sink: the distance to the sinks' bounding box.
  double toSinks(int x, int y) const {
    return static_cast<double>(std::max({0, sx0 - x, x - sx1}) + std::max({0, sy0 - y, y - sy1}));
  }

  /// Opens the sources, in both directions at cost 0.
  void open(const std::vector<Point> &sources) {
    for (const Point &s : sources) {
      if (!inside(s.x, s.y)) {
        continue;
      }
      for (int d = 0; d < 2; ++d) {
        dist[id(s.x, s.y, d)] = 0;
        q.push({toSinks(s.x, s.y), id(s.x, s.y, d)});
      }
    }
  }

  /// Expands state st: offers the four its neighbours, at tile (x, y).
  void expand(int st, int x, int y, double bend, const std::function<bool(bool, int, int)> &usable) {
    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; ++k) {
      const int nx = x + dx[k], ny = y + dy[k];
      const bool hz = k < 2;
      if (!inside(nx, ny) || !usable(hz, std::min(x, nx), std::min(y, ny))) {
        continue;
      }
      const int nd = hz ? 0 : 1, ns = id(nx, ny, nd);
      const double nc = dist[st] + 1.0 + (nd != st % 2 ? bend : 0.0);
      if (nc < dist[ns] - 1e-12) {
        dist[ns] = nc;
        par[ns] = st;
        q.push({nc + toSinks(nx, ny), ns});
      }
    }
  }

  /// Runs the search; the first sink state reached, or -1.
  int run(double bend, const std::function<bool(bool, int, int)> &usable) {
    while (!q.empty()) {
      const auto [f, st] = q.top();
      q.pop();
      const int tile = st / 2, x = x0 + tile % w, y = y0 + tile / w;
      if (f > dist[st] + toSinks(x, y) + 1e-9) {
        continue;
      }
      if (isSink[tile]) {
        return st;
      }
      expand(st, x, y, bend, usable);
    }
    return -1;
  }

  /// Traces the tiles of the state chain that ends at `found`, source first. Consecutive states on the same tile cannot occur (every move
  /// changes tile), so the path is a tile sequence.
  std::vector<Point> trace(int found) const {
    std::vector<Point> path;
    for (int st = found; st != -1; st = par[st]) {
      path.push_back({x0 + (st / 2) % w, y0 + (st / 2) / w});
    }
    std::reverse(path.begin(), path.end());
    return path;
  }
};

/// Bend-aware multi-source multi-sink search over (tile, arrival direction)
/// states. Sources start in both directions at cost 0 (the attachment is
/// free to leave either way); reaching any sink tile ends the search.
/// `usable(h, x, y)` says whether the tile edge (h: (x,y)-(x+1,y); else
/// (x,y)-(x,y+1)) may be used. A* with Manhattan distance to the sinks'
/// bounding box (every step costs >= 1): admissible and consistent.
/// Returns the path's tiles, source first, and its cost; empty if none.
inline std::vector<Point> bendAwareSearch(int x0, int y0, int x1, int y1, const std::vector<Point> &sources,
                                   const std::vector<Point> &sinks, double bend,
                                   const std::function<bool(bool, int, int)> &usable, double &cost) {
  BendSearch search(x0, y0, x1, y1, sinks);
  search.open(sources);
  const int found = search.run(bend, usable);
  if (found < 0) {
    return std::vector<Point>();
  }
  cost = search.dist[found];
  return search.trace(found);
}

/// What the wirelength (Wl) recovery did (its report).
struct WlReport {
  long long wireBefore = 0, wireAfter = 0; ///< wire before and after
  int piecesImproved = 0; ///< pieces improved
};

inline long long total2DWire(const std::vector<RoutedNet> &nets) {
  long long t = 0;
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      t += c.b - c.a;
    }
  }
  return t;
}
