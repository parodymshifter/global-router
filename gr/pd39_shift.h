// pd39_shift.h -- the lateral shift of legal nets' pieces, away from the edges near overflow (Part 152); split out of pd39_core05.h in
// Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core05.h, at the place the code used to stand; not a
// standalone header.

#pragma once

/// A straight piece of a net: its direction, the row or column it lies in, and its two ends along it.
struct ShiftRun {
  bool horiz; ///< horiz: whether it runs along a row
  int cross;  ///< the line it crosses at: its row (column)
  int lo, hi; ///< its two ends, lo and hi

  /// The edge from `a` to `a + 1` along the run's direction, in row (column) c.
  ShiftLegalPiecesUE along(int a, int c) const { return horiz ? ShiftLegalPiecesUE{true, a, c} : ShiftLegalPiecesUE{false, c, a}; }
  /// The edge across: from row (column) c to c + 1, at position a along the run.
  ShiftLegalPiecesUE across(int a, int c) const { return horiz ? ShiftLegalPiecesUE{false, a, c} : ShiftLegalPiecesUE{true, c, a}; }
};

/// The detour, a U that takes the run to row (column) c2: a jog at each end and the run between them.
inline std::vector<ShiftLegalPiecesUE> shiftDetour(const ShiftRun &run, int c2) {
  std::vector<ShiftLegalPiecesUE> fresh;
  auto jog = [&](int a) { // the edges from (a, cross) to (a, c2)
    for (int c = std::min(run.cross, c2); c < std::max(run.cross, c2); ++c) {
      fresh.push_back(run.across(a, c));
    }
  };
  jog(run.lo);
  for (int a = run.lo; a < run.hi; ++a) {
    fresh.push_back(run.along(a, c2));
  }
  jog(run.hi);
  return fresh;
}

/// The lateral shift pass over every net.
struct ShiftPass {
  using Edge = ShiftLegalPiecesUE;           ///< a unit edge
  const RoutingGrid &g;                      ///< the grid
  Usage &usage;                              ///< the usage
  const int k;                               ///< how many rows (columns) a piece may move, k
  ShiftOutcome out = {};                     ///< the outcome (out)
  std::vector<char> nearH = std::vector<char>(usage.h.size(), 0); ///< per horizontal edge: whether it is near overflow
  std::vector<char> nearV = std::vector<char>(usage.v.size(), 0); ///< per vertical edge: whether it is near overflow
  int amount = 0;                            ///< the current net's amount of usage per edge
  std::vector<Edge> ue = {};                 ///< the current net's unit edges (ue)
  std::map<long long, std::vector<int>> adj = {}; ///< per tile of the net: its edges, the adjacency (adj)
  std::set<long long> pins = {};             ///< the tiles of the net's pins
  std::vector<char> done = {};               ///< per edge of the net: whether its piece is done

  /// The tile's key.
  static long long key(int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); }
  /// The key of the lower end of edge u.
  static long long lowEnd(const Edge &u) { return key(u.x, u.y); }
  /// The key of the higher end of edge u.
  static long long highEnd(const Edge &u) { return u.h ? key(u.x + 1, u.y) : key(u.x, u.y + 1); }
  /// The grid's index of edge u.
  size_t edgeOf(const Edge &u) const { return u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0); }

  /// Whether edge u has room for the net once more.
  bool room(const Edge &u) const {
    const size_t e = edgeOf(u);
    return u.h ? usage.h[e] + amount <= usage.capH[e] : usage.v[e] + amount <= usage.capV[e];
  }

  /// Whether edge u is a target: full, and near overflow.
  bool target(const Edge &u) const { return !room(u) && (u.h ? nearH : nearV)[edgeOf(u)]; }

  /// Whether tile t is a key tile: a pin, or one where other than two of the net's edges meet.
  bool isKey(long long t) const { return pins.count(t) || adj.at(t).size() != 2; }

  /// Tries one net: at most one of its pieces moves.
  void tryNet(RoutedNet &rn) {
    if (rn.giant || rn.pts.size() < 2 || netOverflowed(g, usage, rn)) {
      return;
    }
    amount = rn.net->minWidth + g.minSpacing[0];
    ue.clear();
    for (const ChargeRecord &c : rn.charges) {
      for (int t = c.a; t < c.b; ++t) {
        ue.push_back(c.horizontal ? Edge{true, t, c.cross} : Edge{false, c.cross, t});
      }
    }
    if (std::none_of(ue.begin(), ue.end(), [&](const Edge &u) { return target(u); })) {
      return;
    }
    ++out.candidates;
    if (buildTree(rn) && shiftOnePiece()) {
      store(rn);
    }
  }

  /// Builds the net's tree; false when it is not one (a repeated edge or a cycle): the net is left alone.
  bool buildTree(const RoutedNet &rn) {
    adj.clear();
    pins.clear();
    std::set<std::pair<long long, long long>> seenE;
    for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
      seenE.insert({lowEnd(ue[i]), highEnd(ue[i])});
      adj[lowEnd(ue[i])].push_back(i);
      adj[highEnd(ue[i])].push_back(i);
    }
    for (const Point &p : rn.pts) {
      pins.insert(key(p.x, p.y));
    }
    return seenE.size() == ue.size() && adj.size() == ue.size() + 1;
  }

  /// Moves the first piece that can be moved; true when one was.
  bool shiftOnePiece() {
    done.assign(ue.size(), 0);
    for (const auto &[t, edges] : adj) {
      if (!isKey(t)) {
        continue;
      }
      for (int start : edges) {
        if (!done[start] && shiftPiece(pieceFrom(t, start))) {
          return true;
        }
      }
    }
    return false;
  }

  /// The piece that leaves key tile t by edge e, up to the next key tile.
  std::vector<int> pieceFrom(long long t, int e) {
    std::vector<int> piece;
    while (true) {
      piece.push_back(e);
      done[e] = 1;
      t = lowEnd(ue[e]) == t ? highEnd(ue[e]) : lowEnd(ue[e]);
      if (isKey(t)) {
        return piece;
      }
      const std::vector<int> &at = adj.at(t);
      e = at[0] == e ? at[1] : at[0];
    }
  }

  /// Moves a piece if it is straight and holds a target edge; true when it moved.
  bool shiftPiece(const std::vector<int> &piece) {
    const Edge &first = ue[piece[0]];
    const int none = std::numeric_limits<int>::max();
    ShiftRun run{first.h, first.h ? first.y : first.x, none, -none};
    bool hasTarget = false;
    for (int i : piece) {
      if (ue[i].h != run.horiz || (run.horiz ? ue[i].y : ue[i].x) != run.cross) {
        return false;
      }
      hasTarget = hasTarget || target(ue[i]);
      const int at = run.horiz ? ue[i].x : ue[i].y;
      run.lo = std::min(run.lo, at);
      run.hi = std::max(run.hi, at + 1);
    }
    return hasTarget && shiftRunAside(piece, run);
  }

  /// Shifts a straight run aside: to the nearest row (column) within k that takes it; true when it moved.
  bool shiftRunAside(const std::vector<int> &piece, const ShiftRun &run) {
    for (int m = 1; m <= k; ++m) {
      for (int c2 : {run.cross + m, run.cross - m}) {
        if (c2 < 0 || c2 >= (run.horiz ? g.ny : g.nx)) {
          continue;
        }
        const std::vector<Edge> fresh = shiftDetour(run, c2);
        if (fits(run, fresh)) {
          commit(piece, fresh);
          return true;
        }
      }
    }
    return false;
  }

  /// Whether the detour fits: every edge has room, and its tiles other than its two ends are not on the net already.
  bool fits(const ShiftRun &run, const std::vector<Edge> &fresh) const {
    const long long endA = run.horiz ? key(run.lo, run.cross) : key(run.cross, run.lo);
    const long long endB = run.horiz ? key(run.hi, run.cross) : key(run.cross, run.hi);
    auto isFree = [&](long long t) { return t == endA || t == endB || !adj.count(t); };
    return std::all_of(fresh.begin(), fresh.end(),
                       [&](const Edge &u) { return room(u) && isFree(lowEnd(u)) && isFree(highEnd(u)); });
  }

  /// Commits a move: the net's usage goes from the piece to the detour, and the net's edges with it.
  void commit(const std::vector<int> &piece, const std::vector<Edge> &fresh) {
    std::vector<char> inPiece(ue.size(), 0);
    for (int i : piece) {
      (ue[i].h ? usage.h : usage.v)[edgeOf(ue[i])] -= amount;
      inPiece[i] = 1;
    }
    for (const Edge &u : fresh) {
      (u.h ? usage.h : usage.v)[edgeOf(u)] += amount;
    }
    std::vector<Edge> next;
    for (size_t i = 0; i < ue.size(); ++i) {
      if (!inPiece[i]) {
        next.push_back(ue[i]);
      }
    }
    next.insert(next.end(), fresh.begin(), fresh.end());
    ue = std::move(next);
    out.wireAdded += static_cast<long long>(fresh.size()) - static_cast<long long>(piece.size());
    ++out.shifted;
  }

  /// Stores the unit edges as the net's route.
  void store(RoutedNet &rn) const {
    rn.segs.clear();
    rn.charges.clear();
    for (const Edge &u : ue) {
      rn.charges.push_back(u.h ? ChargeRecord{true, u.y, u.x, u.x + 1, 0, amount} : ChargeRecord{false, u.x, u.y, u.y + 1, 0, amount});
      rn.segs.push_back(u.h ? Seg{u.x, u.y, 0, u.x + 1, u.y, 0} : Seg{u.x, u.y, 0, u.x, u.y + 1, 0});
    }
  }
};

inline ShiftOutcome shiftLegalPieces(const RoutingGrid &g, Usage &usage, std::vector<RoutedNet> &nets, int k, int radius) {
  ShiftPass pass{g, usage, k};
  markNearOverflow(g, usage, std::max(0, radius), pass.nearH, pass.nearV);
  for (RoutedNet &rn : nets) {
    pass.tryNet(rn);
  }
  return pass.out;
}
