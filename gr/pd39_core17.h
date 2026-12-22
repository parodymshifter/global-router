// pd39_core17.h -- part 17 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 15085-15952 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

struct ViaNegotiationReport {
  long long bestOverflow = std::numeric_limits<long long>::max();
  int bestRound = -1;
  int roundsRun = 0;
  bool convergedToZero = false;
  bool stalled = false;
};

// This file's own new mechanism: bundles one history mechanism's own 8
// knobs into a single by-value struct, so negotiateViaAssignment's own
// signature (now configuring two independent history mechanisms, via and
// wire) doesn't grow past 20 raw parameters. Every field's default matches
// nv1route's own previous raw-parameter defaults exactly.
struct HistKnobs {
  double step = 0.05;
  HistMode mode = HistMode::kAdditive;
  double factor = 1.1;
  int streakThreshold = 1;
  bool scaleByOverflow = false;
  bool relaxEnabled = true;
  double ratioExponent = 1.0;
  double exponentEscalation = 0.0;
};

// The whole new stage, replacing fr7route's own one-shot assignLayers: drop
// any inherited degenerate zero-length segments, then either (default)
// reconstruct each net's real tree once and run round 0 of the joint
// via-cost/capacity-aware DP (see buildNetTree/layerAssignDP/commitNetTree
// above) exactly like fr7route's own single pass, then keep negotiating --
// or, if NV2ROUTE_VIA_AWARE=0 opts out globally, fall back to fr5route's
// own already-proven-correct independent-greedy-plus-stitching path (no
// negotiation loop makes sense without via-awareness). A net whose tree
// reconstruction or DP fails in round 0 (should be rare -- see
// buildNetTree's own comment) falls back to the same greedy path for that
// one net, still charged for consistency, and is never revisited again
// (there is no DP result to renegotiate). Mutates `nets` in place -- called
// once, after route() has fully converged, and before writeSolution.
// pd3route: which layer assignment runs. kInherited is nv2route's, byte
// for byte. kNthu is NTHU-Route 2.0's approach (Layerassignment.cpp): unit
// tile edges, hard wire capacity, via count as the objective, and NTHU's
// net order -- see the file header.
enum class LaMode { kInherited, kNthu };

bool parseLaMode(const char *v, LaMode &out, std::string &err) {
  if (!v) {
    out = LaMode::kNthu;
    return true;
  }
  std::string m(v);
  if (m == "nthu") {
    out = LaMode::kNthu;
  } else if (m == "inherited") {
    out = LaMode::kInherited;
  } else {
    err = "PD3ROUTE_LA must be nthu or inherited (got '" + m + "')";
    return false;
  }
  return true;
}

// Splits every multi-tile tree edge into unit (one-tile) edges, so the DP
// can change layer at any tile instead of holding a whole straight leg on
// one layer. Interior tiles get new nodes; they are never existing nodes
// (buildNetTree already splits a leg at every node lying on it), so the
// result is still a tree with the same tile coverage.
void splitToUnitEdges(const NetTree &in, NetTree &out) {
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

struct TileBox; // defined with the region stage; only its fields are read here
bool tileInBox(const TileBox *box, int x, int y);

struct RerouteNetPiecesUE {
  bool h;
  int x, y; // h: (x,y)-(x+1,y); v: (x,y)-(x,y+1)
};

// rerouteNetPieces, part 1: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart1(T0 &rn, T1 &pinTiles) {
  for (const Pin &p : rn.net->pins) {
    pinTiles.push_back({p.x, p.y});
  }
}

// rerouteNetPieces, part 2: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart2(T0 &legs, T1 &tree) {
  splitToUnitEdges(legs, tree);
}

// rerouteNetPieces, part 3: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart3(T0 &tree, T1 &ue) {
  for (const NetTree::Edge &e : tree.edges) {
    ue.push_back(e.horizontal ? RerouteNetPiecesUE{true, e.lo, e.cross} : RerouteNetPiecesUE{false, e.cross, e.lo});
  }
}

// rerouteNetPieces, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void rerouteNetPiecesPart4(T0 &g, T1 &usage, T2 &rn, T3 &ue, T4 &charge, T5 &apply) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  for (const RerouteNetPiecesUE &u : ue) {
    apply(charge(u), +1);
  }
}

// rerouteNetPieces, part 5: the next statements of the test
template <class T0, class T1, class T2> void rerouteNetPiecesPart5(T0 &pinTiles, T1 &key, T2 &pins) {
  for (const Point &p : pinTiles) {
    pins.insert(key(p.x, p.y));
  }
}

// rerouteNetPiecesPart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void rerouteNetPiecesPart6CasePart1(T0 &ue, T1 &key, T2 &ends, T3 &adj) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    auto [a, b] = ends(ue[i]);
    adj[key(a.x, a.y)].push_back(i);
    adj[key(b.x, b.y)].push_back(i);
  }
}

// rerouteNetPiecesPart6Case, part 2: Grow the maximal path through `start` in both directions.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void rerouteNetPiecesPart6CasePart2(T0 &box, T1 &ue, T2 &key, T3 &overflowed, T4 &ends, T5 &tried, T6 &adj, T7 &isKey, T8 &used, T9 &piece, T10 &endA, T11 &endB) {
  for (int start = 0; start < static_cast<int>(ue.size()) && piece.empty(); ++start) {
    if (used[start]) {
      continue;
    }
    // Grow the maximal path through `start` in both directions.
    std::vector<int> path = {start};
    used[start] = 1;
    long long tips[2];
    auto [a0, b0] = ends(ue[start]);
    long long from[2] = {key(a0.x, a0.y), key(b0.x, b0.y)};
    for (int side = 0; side < 2; ++side) {
      long long t = from[side];
      int prevEdge = start;
      while (!isKey(t)) {
        int nextEdge = adj[t][0] == prevEdge ? adj[t][1] : adj[t][0];
        if (used[nextEdge]) {
          break;
        }
        used[nextEdge] = 1;
        path.push_back(nextEdge);
        auto [na, nb] = ends(ue[nextEdge]);
        t = key(na.x, na.y) == t ? key(nb.x, nb.y) : key(na.x, na.y);
        prevEdge = nextEdge;
      }
      tips[side] = t;
    }
    auto pr = std::minmax(tips[0], tips[1]);
    if (tried.count(pr)) {
      continue;
    }
    bool want = false;
    for (int e : path) {
      if (box) {
        auto [a, b] = ends(ue[e]);
        want = want || tileInBox(box, a.x, a.y) || tileInBox(box, b.x, b.y);
      } else {
        want = want || overflowed(ue[e]);
      }
    }
    if (want) {
      piece = path;
      endA = tips[0];
      endB = tips[1];
    }
  }
}

// rerouteNetPiecesPart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2> void rerouteNetPiecesPart6CasePart3(T0 &tried, T1 &endA, T2 &endB) {
  tried.insert(std::minmax(endA, endB));
}

// rerouteNetPiecesPart6Case, part 4: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart6CasePart4(T0 &piece, T1 &inPiece) {
  for (int e : piece) {
    inPiece[e] = 1;
  }
}

// rerouteNetPiecesPart6Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void rerouteNetPiecesPart6CasePart5(T0 &ue, T1 &key, T2 &ends, T3 &inPiece, T4 &uf, T5 &find) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      long long ra = find(key(a.x, a.y)), rb = find(key(b.x, b.y));
      if (ra != rb) {
        uf[ra] = rb;
      }
    }
  }
}

// rerouteNetPiecesPart6Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void rerouteNetPiecesPart6CasePart6(T0 &ue, T1 &key, T2 &ends, T3 &endA, T4 &endB, T5 &inPiece, T6 &addTile) {
  addTile(endA);
  addTile(endB);
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      addTile(key(a.x, a.y));
      addTile(key(b.x, b.y));
    }
  }
}

// rerouteNetPiecesPart6Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3> void rerouteNetPiecesPart6CasePart7(T0 &ue, T1 &charge, T2 &piece, T3 &oldCh) {
  for (int e : piece) {
    oldCh.push_back(charge(ue[e]));
  }
}

// rerouteNetPiecesPart6Case, part 8: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart6CasePart8(T0 &apply, T1 &oldCh) {
  for (const ChargeRecord &c : oldCh) {
    apply(c, -1);
  }
}

// rerouteNetPiecesPart6Case, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void rerouteNetPiecesPart6CasePart9(T0 &g, T1 &usage, T2 &prices, T3 &st, T4 &amount, T5 &key, T6 &ends, T7 &endA, T8 &endB, T9 &seenT, T10 &fresh, T11 &patterned) {
  if (patternFirst) {
    Point pa{static_cast<int>(endA >> 32), static_cast<int>(static_cast<unsigned>(endA & 0xffffffffLL))};
    Point pb{static_cast<int>(endB >> 32), static_cast<int>(static_cast<unsigned>(endB & 0xffffffffLL))};
    if (gReadTiles) { // Part 236: the L / Z candidates lie in the ends' bounding box
      for (int y = std::min(pa.y, pb.y); y <= std::max(pa.y, pb.y); ++y) {
        for (int x = std::min(pa.x, pb.x); x <= std::max(pa.x, pb.x); ++x) {
          gReadTiles->push_back(y * gReadNx + x);
        }
      }
    }
    double bestCost = std::numeric_limits<double>::infinity();
    std::vector<RerouteNetPiecesUE> best;
    for (const Candidate &cand : generateCandidates(pa, pb)) {
      std::vector<RerouteNetPiecesUE> edges;
      for (const Leg &leg : cand) {
        for (int c = leg.a; c < leg.b; ++c) {
          edges.push_back(leg.horizontal ? RerouteNetPiecesUE{true, c, leg.cross} : RerouteNetPiecesUE{false, leg.cross, c});
        }
      }
      bool fits = true;
      double cost = 0;
      for (const RerouteNetPiecesUE &u : edges) {
        size_t i = u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0);
        long long room = u.h ? usage.capH[i] - usage.h[i] : usage.capV[i] - usage.v[i];
        if (room < amount) {
          fits = false;
          break;
        }
        auto [ta, tb] = ends(u);
        for (const Point &t : {ta, tb}) {
          long long k = key(t.x, t.y);
          if (k != endA && k != endB && seenT.count(k)) {
            fits = false;
            break;
          }
        }
        if (!fits) {
          break;
        }
        cost += u.h ? wireCostH(prices, i, amount) : wireCostV(prices, i, amount);
      }
      if (fits && cost < bestCost) {
        bestCost = cost;
        best = std::move(edges);
      }
    }
    if (!best.empty()) {
      fresh = std::move(best);
      patterned = true;
      ++st.patterned;
      if (!gA1Dry) {
        ++patternedTotal;
      }
    }
  }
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
    fresh.push_back(p.y == q.y ? RerouteNetPiecesUE{true, std::min(p.x, q.x), p.y} : RerouteNetPiecesUE{false, p.x, std::min(p.y, q.y)});
  }
  if (probe) {
    const long long ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - tm0).count();
    std::vector<std::array<int, 3>> me;
    for (const RerouteNetPiecesUE &u : fresh) {
      me.push_back({u.h ? 1 : 0, u.x, u.y});
    }
    Point pa{static_cast<int>(endA >> 32), static_cast<int>(static_cast<unsigned>(endA & 0xffffffffLL))};
    Point pb{static_cast<int>(endB >> 32), static_cast<int>(static_cast<unsigned>(endB & 0xffffffffLL))};
    detourProbe(g, usage, prices, amount, pa, pb, margin, seenT, me, ns);
  }
}
  return std::nullopt;
}

// rerouteNetPiecesPart6Case, part 10: the next statements of the test
void rerouteNetPiecesPart6CasePart10() {
  if (!gA1Dry) {
    ++piecesTotal;
  }
}

// rerouteNetPiecesPart6Case, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void rerouteNetPiecesPart6CasePart11(T0 &st, T1 &charge, T2 &apply, T3 &fresh, T4 &newCh) {
  for (const RerouteNetPiecesUE &u : fresh) {
    newCh.push_back(charge(u));
    apply(newCh.back(), +1);
  }
  ++st.pieces;
}

// rerouteNetPiecesPart6Case, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3> void rerouteNetPiecesPart6CasePart12(T0 &ue, T1 &inPiece, T2 &fresh, T3 &next) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      next.push_back(ue[i]);
    }
  }
  next.insert(next.end(), fresh.begin(), fresh.end());
  ue = std::move(next);
}

// rerouteNetPiecesPart6Case: the body of a loop of rerouteNetPiecesPart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> bool rerouteNetPiecesPart6Case(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &rn, T6 &margin, T7 &accept, T8 &box, T9 &st, T10 &ue, T11 &amount, T12 &charge, T13 &apply, T14 &key, T15 &pins, T16 &overflowed, T17 &ends, T18 &tried) {
  std::map<long long, std::vector<int>> adj;
  rerouteNetPiecesPart6CasePart1(ue, key, ends, adj);
  auto isKey = [&](long long t) { return pins.count(t) || adj[t].size() != 2; };
  std::vector<char> used(ue.size(), 0);
  std::vector<int> piece;
  long long endA = 0, endB = 0;
  rerouteNetPiecesPart6CasePart2(box, ue, key, overflowed, ends, tried, adj, isKey, used, piece, endA, endB);
  if (piece.empty()) {
    return true;
  }
  rerouteNetPiecesPart6CasePart3(tried, endA, endB);
  std::vector<char> inPiece(ue.size(), 0);
  rerouteNetPiecesPart6CasePart4(piece, inPiece);
  std::map<long long, long long> uf;
  std::function<long long(long long)> find = [&](long long a) {
    auto it = uf.find(a);
    if (it == uf.end() || it->second == a) {
      return a;
    }
    return it->second = find(it->second);
  };
  rerouteNetPiecesPart6CasePart5(ue, key, ends, inPiece, uf, find);
  long long rootA = find(endA), rootB = find(endB);
  if (rootA == rootB) {
    return false; // not a tree after all -- leave this piece alone
  }
  std::vector<PathNode> sources;
  std::vector<Point> sinks;
  std::set<long long> seenT;
  auto addTile = [&](long long t) {
    if (!seenT.insert(t).second) {
      return;
    }
    int x = static_cast<int>(t >> 32), y = static_cast<int>(static_cast<unsigned>(t & 0xffffffffLL));
    long long r = find(t);
    if (r == rootA) {
      sources.push_back({x, y, 0});
    } else if (r == rootB) {
      sinks.push_back({x, y});
    }
  };
  rerouteNetPiecesPart6CasePart6(ue, key, ends, endA, endB, inPiece, addTile);
  std::vector<ChargeRecord> oldCh;
  rerouteNetPiecesPart6CasePart7(ue, charge, piece, oldCh);
  long long before = overflowOverUnion(g, usage, oldCh, oldCh);
  rerouteNetPiecesPart6CasePart8(apply, oldCh);
  std::vector<RerouteNetPiecesUE> fresh;
  bool patterned = false;
  rerouteNetPiecesPart6CasePart9(g, usage, prices, st, amount, key, ends, endA, endB, seenT, fresh, patterned);
  if (auto optPart = rerouteNetPiecesPart6CaseStep(g, usage, prices, lp, region, rn, margin, amount, apply, endA, endB, sources, sinks, seenT, oldCh, fresh, patterned)) {
    return std::move(*optPart);
  }
  rerouteNetPiecesPart6CasePart10();
  std::vector<ChargeRecord> newCh;
  rerouteNetPiecesPart6CasePart11(st, charge, apply, fresh, newCh);
  long long after = overflowOverUnion(g, usage, oldCh, newCh);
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
  std::vector<RerouteNetPiecesUE> next;
  rerouteNetPiecesPart6CasePart12(ue, inPiece, fresh, next);
  return false;
}

// rerouteNetPieces, part 6: Tile adjacency and degree in the net's current state.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> void rerouteNetPiecesPart6(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &rn, T6 &margin, T7 &accept, T8 &box, T9 &st, T10 &ue, T11 &amount, T12 &charge, T13 &apply, T14 &key, T15 &pins, T16 &overflowed, T17 &ends, T18 &tried) {
  for (int guard = 0; guard < 100000; ++guard) {
    if (rerouteNetPiecesPart6Case(g, usage, prices, lp, region, rn, margin, accept, box, st, ue, amount, charge, apply, key, pins, overflowed, ends, tried)) {
      break;
    }
  }
}

// rerouteNetPieces, part 7: the next statements of the test
template <class T0, class T1, class T2> void rerouteNetPiecesPart7(T0 &rn, T1 &ue, T2 &charge) {
  rn.segs.clear();
  rn.charges.clear();
  for (const RerouteNetPiecesUE &u : ue) {
    rn.charges.push_back(charge(u));
    rn.segs.push_back(u.h ? Seg{u.x, u.y, 0, u.x + 1, u.y, 0} : Seg{u.x, u.y, 0, u.x, u.y + 1, 0});
  }
}

PieceStats rerouteNetPieces(const RoutingGrid &g, Usage &usage, const Prices &prices, const LayerPlan &lp,
                            SearchRegion &region, RoutedNet &rn, int margin, AcceptMode accept,
                            const TileBox *box) {
  NetClock netClock(rn.net, kNtMaze); // Part 131
  PieceStats st;
  std::vector<Point> pinTiles;
  rerouteNetPiecesPart1(rn, pinTiles);
  NetTree legs, tree;
  if (!buildNetTree(rn.segs, legs, true, &pinTiles) || legs.edges.empty()) {
    st.ok = false;
    return st;
  }
  rerouteNetPiecesPart2(legs, tree);
  std::vector<RerouteNetPiecesUE> ue;
  rerouteNetPiecesPart3(tree, ue);
  const int amount = rn.net->minWidth + g.minSpacing[0];
  auto charge = [&](const RerouteNetPiecesUE &u) { return ChargeRecord{u.h, u.h ? u.y : u.x, u.h ? u.x : u.y, (u.h ? u.x : u.y) + 1, 0, amount}; };
  auto apply = [&](const ChargeRecord &c, int sign) {
    if (c.horizontal) {
      usage.h[g.hIndex(c.a, c.cross, 0)] += sign * c.amount;
    } else {
      usage.v[g.vIndex(c.cross, c.a, 0)] += sign * c.amount;
    }
  };
  rerouteNetPiecesPart4(g, usage, rn, ue, charge, apply);
  auto key = [](int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); };
  std::set<long long> pins;
  rerouteNetPiecesPart5(pinTiles, key, pins);
  auto overflowed = [&](const RerouteNetPiecesUE &u) {
    size_t i = u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0);
    return u.h ? usage.h[i] > usage.capH[i] : usage.v[i] > usage.capV[i];
  };
  auto ends = [](const RerouteNetPiecesUE &u) {
    return std::make_pair(Point{u.x, u.y}, u.h ? Point{u.x + 1, u.y} : Point{u.x, u.y + 1});
  };
  std::set<std::pair<long long, long long>> tried; // piece endpoint pairs attempted this call
  rerouteNetPiecesPart6(g, usage, prices, lp, region, rn, margin, accept, box, st, ue, amount, charge, apply, key, pins, overflowed, ends, tried);
  rerouteNetPiecesPart7(rn, ue, charge);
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

struct WlSettings {
  bool enabled = true; // PD7ROUTE_WL
  // Defaults from the adaptec1 sweep (HISTORY_COST_SWEEP.md Part 69): the
  // box margin mattered more than the corner cost (bend 3 / 4 passes:
  // margin 3 -> 6050170 scored WL, margin 8 -> 5991707).
  int passes = 4;      // PD7ROUTE_WL_PASSES
  double bend = 3.0;   // PD7ROUTE_WL_BEND: cost of a corner, in tile edges
  int margin = 8;      // PD7ROUTE_WL_MARGIN: box around the two parts
};

bool parseWlSettings(const char *enabled, const char *passes, const char *bend, const char *margin,
                     WlSettings &out, std::string &err) {
  WlSettings w;
  if (enabled) {
    std::string e(enabled);
    if (e != "0" && e != "1") {
      err = "PD7ROUTE_WL must be 0 or 1 (got '" + e + "')";
      return false;
    }
    w.enabled = e == "1";
  }
  auto parseInt = [&](const char *v, const char *name, int lo, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < lo || x > 1000000) {
      err = std::string(name) + " must be an integer >= " + std::to_string(lo) + " (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  if (!parseInt(passes, "PD7ROUTE_WL_PASSES", 0, w.passes) || !parseInt(margin, "PD7ROUTE_WL_MARGIN", 0, w.margin)) {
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

/// The tiles of the state chain that ends at `found`, source first (`par` links a state to its predecessor, -1 at a source).
/// Consecutive states on the same tile cannot occur (every move changes tile), so the path is a tile sequence.
static std::vector<Point> bendAwareTrace(int found, const std::vector<int> &par, int x0, int y0, int w) {
  std::vector<Point> path;
  for (int st = found; st != -1; st = par[st]) {
    path.push_back({x0 + (st / 2) % w, y0 + (st / 2) / w});
  }
  std::reverse(path.begin(), path.end());
  return path;
}

// Bend-aware multi-source multi-sink search over (tile, arrival direction)
// states. Sources start in both directions at cost 0 (the attachment is
// free to leave either way); reaching any sink tile ends the search.
// `usable(h, x, y)` says whether the tile edge (h: (x,y)-(x+1,y); else
// (x,y)-(x,y+1)) may be used. A* with Manhattan distance to the sinks'
// bounding box (every step costs >= 1): admissible and consistent.
// Returns the path's tiles, source first, and its cost; empty if none.
std::vector<Point> bendAwareSearch(int x0, int y0, int x1, int y1, const std::vector<Point> &sources,
                                   const std::vector<Point> &sinks, double bend,
                                   const std::function<bool(bool, int, int)> &usable, double &cost) {
  int w = x1 - x0 + 1, h = y1 - y0 + 1;
  auto id = [&](int x, int y, int d) { return ((y - y0) * w + (x - x0)) * 2 + d; };
  std::vector<double> dist(static_cast<size_t>(w) * h * 2, std::numeric_limits<double>::infinity());
  std::vector<int> par(dist.size(), -1);
  std::vector<char> isSink(static_cast<size_t>(w) * h, 0);
  int sx0 = sinks[0].x, sx1 = sinks[0].x, sy0 = sinks[0].y, sy1 = sinks[0].y;
  for (const Point &s : sinks) {
    if (s.x < x0 || s.x > x1 || s.y < y0 || s.y > y1) {
      continue;
    }
    isSink[(s.y - y0) * w + (s.x - x0)] = 1;
    sx0 = std::min(sx0, s.x);
    sx1 = std::max(sx1, s.x);
    sy0 = std::min(sy0, s.y);
    sy1 = std::max(sy1, s.y);
  }
  auto hval = [&](int x, int y) {
    return static_cast<double>(std::max({0, sx0 - x, x - sx1}) + std::max({0, sy0 - y, y - sy1}));
  };
  using QE = std::pair<double, int>;
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
  for (const Point &s : sources) {
    if (s.x < x0 || s.x > x1 || s.y < y0 || s.y > y1) {
      continue;
    }
    for (int d = 0; d < 2; ++d) {
      dist[id(s.x, s.y, d)] = 0;
      q.push({hval(s.x, s.y), id(s.x, s.y, d)});
    }
  }
  int found = -1;
  while (!q.empty()) {
    auto [f, st] = q.top();
    q.pop();
    int tile = st / 2, d = st % 2;
    int x = x0 + tile % w, y = y0 + tile / w;
    double dv = dist[st];
    if (f > dv + hval(x, y) + 1e-9) {
      continue;
    }
    if (isSink[tile]) {
      found = st;
      break;
    }
    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; ++k) {
      int nx = x + dx[k], ny = y + dy[k];
      if (nx < x0 || nx > x1 || ny < y0 || ny > y1) {
        continue;
      }
      bool hz = k < 2;
      if (!usable(hz, std::min(x, nx), std::min(y, ny))) {
        continue;
      }
      int nd = hz ? 0 : 1;
      double nc = dv + 1.0 + (nd != d ? bend : 0.0);
      int ns = id(nx, ny, nd);
      if (nc < dist[ns] - 1e-12) {
        dist[ns] = nc;
        par[ns] = st;
        q.push({nc + hval(nx, ny), ns});
      }
    }
  }
  if (found < 0) {
    return std::vector<Point>();
  }
  cost = dist[found];
  return bendAwareTrace(found, par, x0, y0, w);
}

struct WlReport {
  long long wireBefore = 0, wireAfter = 0;
  int piecesImproved = 0;
};

long long total2DWire(const std::vector<RoutedNet> &nets) {
  long long t = 0;
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      t += c.b - c.a;
    }
  }
  return t;
}

// One net: every piece once, in the net's current state.
struct WlRecoverNetUE {
  bool h;
  int x, y;
};

// wlRecoverNet, part 1: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart1(T0 &rn, T1 &pinTiles) {
  for (const Pin &p : rn.net->pins) {
    pinTiles.push_back({p.x, p.y});
  }
}

// wlRecoverNet, part 2: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart2(T0 &legs, T1 &tree) {
  splitToUnitEdges(legs, tree);
}

// wlRecoverNet, part 3: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart3(T0 &tree, T1 &ue) {
  for (const NetTree::Edge &e : tree.edges) {
    ue.push_back(e.horizontal ? WlRecoverNetUE{true, e.lo, e.cross} : WlRecoverNetUE{false, e.cross, e.lo});
  }
}

// wlRecoverNet, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void wlRecoverNetPart4(T0 &g, T1 &usage, T2 &rn, T3 &ue, T4 &add) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  for (const WlRecoverNetUE &u : ue) {
    add(u, +1);
  }
}

// wlRecoverNet, part 5: the next statements of the test
template <class T0, class T1, class T2> void wlRecoverNetPart5(T0 &pinTiles, T1 &key, T2 &pins) {
  for (const Point &p : pinTiles) {
    pins.insert(key(p.x, p.y));
  }
}

// wlRecoverNetPart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void wlRecoverNetPart6CasePart1(T0 &ue, T1 &key, T2 &ends, T3 &adj) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    auto [a, b] = ends(ue[i]);
    adj[key(a.x, a.y)].push_back(i);
    adj[key(b.x, b.y)].push_back(i);
  }
}

// wlRecoverNetPart6Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void wlRecoverNetPart6CasePart2(T0 &ue, T1 &key, T2 &ends, T3 &tried, T4 &adj, T5 &isKey, T6 &used, T7 &piece, T8 &endA, T9 &endB) {
  for (int start = 0; start < static_cast<int>(ue.size()) && piece.empty(); ++start) {
    if (used[start]) {
      continue;
    }
    std::vector<int> path = {start};
    used[start] = 1;
    long long tips[2];
    auto [a0, b0] = ends(ue[start]);
    long long from[2] = {key(a0.x, a0.y), key(b0.x, b0.y)};
    for (int side = 0; side < 2; ++side) {
      long long t = from[side];
      int prevEdge = start;
      while (!isKey(t)) {
        int nextEdge = adj[t][0] == prevEdge ? adj[t][1] : adj[t][0];
        if (used[nextEdge]) {
          break;
        }
        used[nextEdge] = 1;
        path.push_back(nextEdge);
        auto [na, nb] = ends(ue[nextEdge]);
        t = key(na.x, na.y) == t ? key(nb.x, nb.y) : key(na.x, na.y);
        prevEdge = nextEdge;
      }
      tips[side] = t;
    }
    if (tried.count(std::minmax(tips[0], tips[1]))) {
      continue;
    }
    piece = path;
    endA = tips[0];
    endB = tips[1];
  }
}

// wlRecoverNetPart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2> void wlRecoverNetPart6CasePart3(T0 &tried, T1 &endA, T2 &endB) {
  tried.insert(std::minmax(endA, endB));
}

// wlRecoverNetPart6Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void wlRecoverNetPart6CasePart4(T0 &ue, T1 &key, T2 &ends, T3 &piece, T4 &orient) {
  for (int e : piece) {
    auto [a, b] = ends(ue[e]);
    orient[key(a.x, a.y)] |= ue[e].h ? 1 : 2;
    orient[key(b.x, b.y)] |= ue[e].h ? 1 : 2;
  }
}

// wlRecoverNetPart6Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void wlRecoverNetPart6CasePart5(T0 &endA, T1 &endB, T2 &orient, T3 &corners) {
  for (auto &[t, o] : orient) {
    if (o == 3 && t != endA && t != endB) {
      ++corners;
    }
  }
}

// wlRecoverNetPart6Case, part 6: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart6CasePart6(T0 &piece, T1 &inPiece) {
  for (int e : piece) {
    inPiece[e] = 1;
  }
}

// wlRecoverNetPart6Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void wlRecoverNetPart6CasePart7(T0 &ue, T1 &key, T2 &ends, T3 &inPiece, T4 &uf, T5 &find) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      long long ra = find(key(a.x, a.y)), rb = find(key(b.x, b.y));
      if (ra != rb) {
        uf[ra] = rb;
      }
    }
  }
}

// wlRecoverNetPart6CaseLambdaAddTile: the body of the helper addTile of wlRecoverNetPart6Case.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto wlRecoverNetPart6CaseLambdaAddTile(T0 &find, T1 &rootA, T2 &rootB, T3 &src, T4 &snk, T5 &seenT, T6 &bx0, T7 &by0, T8 &bx1, T9 &by1, long long t) {
  if (!seenT.insert(t).second) {
    return;
  }
  int x = static_cast<int>(t >> 32), y = static_cast<int>(static_cast<unsigned>(t & 0xffffffffLL));
  long long r = find(t);
  if (r != rootA && r != rootB) {
    return;
  }
  (r == rootA ? src : snk).push_back({x, y});
  bx0 = std::min(bx0, x);
  bx1 = std::max(bx1, x);
  by0 = std::min(by0, y);
  by1 = std::max(by1, y);
}

// wlRecoverNetPart6Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void wlRecoverNetPart6CasePart8(T0 &ue, T1 &add, T2 &key, T3 &ends, T4 &piece, T5 &endA, T6 &endB, T7 &inPiece, T8 &addTile) {
  addTile(endA);
  addTile(endB);
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      addTile(key(a.x, a.y));
      addTile(key(b.x, b.y));
    }
  }
  for (int e : piece) {
    add(ue[e], -1);
  }
}
