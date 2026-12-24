// pd39_piece_reroute.h -- rerouting a net piece by piece; split out of pd39_core17.h in Part 298 (2026-12-23), where it became a
// structure. Included once, by pd39_core17.h, at the place the code used to stand; not a standalone header.

#pragma once

/// Reroutes the wanted pieces of one net.
struct PieceReroute {
  const RouteContext &c;       ///< the routing state (the context)
  RoutedNet &rn;               ///< the net (rn)
  const int margin;            ///< the searches' margin
  const AcceptMode accept;     ///< whether a worse reroute is kept or put back (the accept rule)
  const TileBox *box;          ///< the box, or null
  const int amount = rn.net->minWidth + c.g.minSpacing[0]; ///< the net's amount of usage per edge
  PieceStats st = {};          ///< what was done (its stats)
  std::vector<UnitEdge> ue = {}; ///< the net's unit edges (ue)
  std::set<long long> pins = {}; ///< the tiles of the net's pins
  std::set<std::pair<long long, long long>> tried = {}; ///< the pairs of ends tried in this call

  /// Applies one edge's record ch to the usage, `sign` times.
  void apply(const ChargeRecord &ch, int sign) const {
    if (ch.horizontal) {
      c.usage.h[c.g.hIndex(ch.a, ch.cross, 0)] += sign * ch.amount;
    } else {
      c.usage.v[c.g.vIndex(ch.cross, ch.a, 0)] += sign * ch.amount;
    }
  }

  /// Applies every record of cs.
  void applyAll(const std::vector<ChargeRecord> &cs, int sign) const {
    for (const ChargeRecord &ch : cs) {
      apply(ch, sign);
    }
  }

  /// Runs the net's reroute.
  void run() {
    if (!netUnitEdges(rn, ue, pins)) {
      st.ok = false;
      return;
    }
    for (const ChargeRecord &ch : rn.charges) {
      undoCharge(c.g, c.usage, ch);
    }
    for (const UnitEdge &u : ue) {
      apply(unitCharge(u, amount), +1);
    }
    for (int guard = 0; guard < 100000 && !next(); ++guard) {
    }
    storeUnitEdges(rn, ue, amount);
  }

  /// Puts the fresh route in the piece's place, unless the accept rule puts the old one (its charges oldCh) back: whether it stays.
  /// before: the overflow on the old route's edges.
  bool keepFresh(const std::vector<UnitEdge> &fresh, const std::vector<ChargeRecord> &oldCh, long long before) {
    piecesTotal += gA1Dry ? 0 : 1;
    ++st.pieces;
    std::vector<ChargeRecord> newCh;
    for (const UnitEdge &u : fresh) {
      newCh.push_back(unitCharge(u, amount));
    }
    applyAll(newCh, +1);
    if (!revertReroute(accept, before, overflowOverUnion(c.g, c.usage, oldCh, newCh))) {
      return true;
    }
    applyAll(newCh, -1);
    applyAll(oldCh, +1);
    ++st.reverted;
    return false;
  }

  /// Takes the next wanted piece out and routes it again. True when no piece is left.
  bool next() {
    const Piece piece = PieceFinder(ue, pins).next(tried, PieceWanted{c.g, c.usage, ue, box});
    if (piece.edges.empty()) {
      return true;
    }
    tried.insert(std::minmax(piece.endA, piece.endB));
    PieceCut cut(ue, piece);
    if (cut.rootA == cut.rootB) {
      return false; // not a tree after all -- leave this piece alone
    }
    std::vector<ChargeRecord> oldCh;
    for (int e : piece.edges) {
      oldCh.push_back(unitCharge(ue[e], amount));
    }
    const long long before = overflowOverUnion(c.g, c.usage, oldCh, oldCh);
    applyAll(oldCh, -1);
    const std::vector<UnitEdge> fresh = findRoute(piece, cut);
    if (fresh.empty()) {
      applyAll(oldCh, +1);
      return false;
    }
    if (keepFresh(fresh, oldCh, before)) {
      ue = cut.joined(ue, fresh);
    }
    return false;
  }

  /// A new route between the two parts of the net: an L or a Z between the piece's ends where one fits, else the maze's; empty when
  /// there is none.
  std::vector<UnitEdge> findRoute(const Piece &piece, PieceCut &cut) {
    if (patternFirst) {
      const PiecePricer pricer{c.g, c.usage, c.prices, amount, piece.endA, piece.endB, cut.tiles};
      std::vector<UnitEdge> fresh = bestPatternPiece(pricer);
      if (!fresh.empty()) {
        ++st.patterned;
        patternedTotal += gA1Dry ? 0 : 1;
        return fresh;
      }
    }
    return mazeRoute(piece, cut);
  }

  /// The maze search's route from any tile of one part to any tile of the other.
  std::vector<UnitEdge> mazeRoute(const Piece &piece, PieceCut &cut) {
    std::vector<PathNode> sources;
    std::vector<Point> sinks;
    cut.eachTile([&](const Point &t, bool inA) {
      if (inA) {
        sources.push_back({t.x, t.y, 0});
      } else {
        sinks.push_back(t);
      }
    });
    const bool probe = detourProbeSample(std::min(piece.endA, piece.endB), std::max(piece.endA, piece.endB)); // Part 235, trace only
    const auto tm0 = std::chrono::steady_clock::now();
    const MSMVResult r = routeStepMSMV({c.g, c.prices, c.lp, c.region}, sources, sinks, rn.net->minWidth, margin, true);
    std::vector<UnitEdge> fresh;
    if (!r.found) {
      return fresh;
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
      DetourProbe{c.g, c.usage, c.prices, amount, tileOf(piece.endA), tileOf(piece.endB), margin, cut.tiles}.compare(me, ns);
    }
    return fresh;
  }
};

inline PieceStats rerouteNetPieces(const RouteContext &c, RoutedNet &rn, int margin, AcceptMode accept, const TileBox *box) {
  NetClock netClock(rn.net, kNtMaze); // Part 131
  PieceReroute r{c, rn, margin, accept, box};
  r.run();
  return r.st;
}
