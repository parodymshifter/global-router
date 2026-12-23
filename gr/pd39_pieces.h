// pd39_pieces.h -- a net's 2D route as unit edges, and taking one piece out of it (Part 290, clone pass: one copy for the
// piece reroute and the wirelength recovery). A piece is a maximal path between key tiles: pins, and tiles where
// other than two of the net's edges meet. Included once, by pd39_core17.h; not a standalone header: it uses the types the
// code before it declares.
#pragma once

/// A tile edge: h: (x, y)-(x+1, y); v: (x, y)-(x, y+1).
struct UnitEdge {
  bool h; ///< h: whether it is horizontal
  int x, y; ///< its left (lower) tile, x and y
  /// Orders unit edges by direction, then tile.
  bool operator<(const UnitEdge &o) const { return std::tie(h, x, y) < std::tie(o.h, o.x, o.y); }
};

/// A tile as one number.
inline long long tileKey(int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); }

/// The tile of a key.
inline Point tileOf(long long t) {
  return {static_cast<int>(t >> 32), static_cast<int>(static_cast<unsigned>(t & 0xffffffffLL))};
}

/// The two tiles of an edge, lower coordinate first.
inline std::pair<Point, Point> endsOf(const UnitEdge &u) {
  return {Point{u.x, u.y}, u.h ? Point{u.x + 1, u.y} : Point{u.x, u.y + 1}};
}

/// The keys of an edge's two tiles.
inline std::pair<long long, long long> endKeys(const UnitEdge &u) {
  const auto [a, b] = endsOf(u);
  return {tileKey(a.x, a.y), tileKey(b.x, b.y)};
}

/// The charge record of one edge.
inline ChargeRecord unitCharge(const UnitEdge &u, int amount) {
  const int along = u.h ? u.x : u.y;
  return ChargeRecord{u.h, u.h ? u.y : u.x, along, along + 1, 0, amount};
}

/// The net's route as unit edges, and its pins' tiles; false when the route is not a tree or has no wire.
inline bool netUnitEdges(const RoutedNet &rn, std::vector<UnitEdge> &ue, std::set<long long> &pins) {
  std::vector<Point> pinTiles;
  for (const Pin &p : rn.net->pins) {
    pinTiles.push_back({p.x, p.y});
    pins.insert(tileKey(p.x, p.y));
  }
  NetTree legs, tree;
  if (!buildNetTree(rn.segs, legs, true, &pinTiles) || legs.edges.empty()) {
    return false;
  }
  splitToUnitEdges(legs, tree);
  for (const NetTree::Edge &e : tree.edges) {
    ue.push_back(e.horizontal ? UnitEdge{true, e.lo, e.cross} : UnitEdge{false, e.cross, e.lo});
  }
  return true;
}

/// Makes the unit edges the net's route: one segment and one charge record each.
inline void storeUnitEdges(RoutedNet &rn, const std::vector<UnitEdge> &ue, int amount) {
  rn.segs.clear();
  rn.charges.clear();
  for (const UnitEdge &u : ue) {
    const Point b = endsOf(u).second;
    rn.charges.push_back(unitCharge(u, amount));
    rn.segs.push_back(Seg{u.x, u.y, 0, b.x, b.y, 0});
  }
}

/// One piece: its edges (indices into the net's unit edges) and the key tiles it joins; no edges: none was found.
struct Piece {
  std::vector<int> edges; ///< its edges
  long long endA = 0, endB = 0; ///< the key tiles at its ends
};

/// Walks a net's unit edges piece by piece.
class PieceFinder {
public:
  /// A piece finder over a net's unit edges and pin tiles.
  PieceFinder(const std::vector<UnitEdge> &ue, const std::set<long long> &pins) : ue_(ue), pins_(pins), used_(ue.size(), 0) {
    for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
      const auto [a, b] = endKeys(ue[i]);
      adj_[a].push_back(i);
      adj_[b].push_back(i);
    }
  }
  /// The first piece whose ends are not in `tried` and whose edges want(edges) accepts.
  template <class Want> Piece next(const std::set<std::pair<long long, long long>> &tried, Want want) {
    for (int start = 0; start < static_cast<int>(ue_.size()); ++start) {
      if (used_[start]) {
        continue;
      }
      Piece p;
      p.edges.push_back(start);
      used_[start] = 1;
      const auto [a, b] = endKeys(ue_[start]);
      p.endA = grow(start, a, p.edges);
      p.endB = grow(start, b, p.edges);
      if (!tried.count(std::minmax(p.endA, p.endB)) && want(p.edges)) {
        return p;
      }
    }
    return {};
  }

private:
  const std::vector<UnitEdge> &ue_;
  const std::set<long long> &pins_;
  std::map<long long, std::vector<int>> adj_; // adj, the adjacency: tile -> its edges
  std::vector<char> used_;

  bool isKey(long long t) { return pins_.count(t) || adj_[t].size() != 2; }
  /// Grows the path from edge `prev` through tile t up to a key tile (or an edge already used); returns the last tile.
  long long grow(int prev, long long t, std::vector<int> &path) {
    while (!isKey(t)) {
      const int nextEdge = adj_[t][0] == prev ? adj_[t][1] : adj_[t][0];
      if (used_[nextEdge]) {
        break;
      }
      used_[nextEdge] = 1;
      path.push_back(nextEdge);
      const auto [a, b] = endKeys(ue_[nextEdge]);
      t = a == t ? b : a;
      prev = nextEdge;
    }
    return t;
  }
};

/// The net's tree with one piece taken out: the parts it falls into, as sets of tiles.
class PieceCut {
public:
  std::vector<char> inPiece; ///< whether in the piece, per unit edge
  TileList tiles;            ///< the tiles left and the piece's ends; a tile's number is its place here
  int rootA, rootB;          ///< roots A and B of the parts that hold the piece's two ends; equal: the net was not a tree there

  /// Cuts piece p out of the net's unit edges.
  PieceCut(const std::vector<UnitEdge> &ue, const Piece &p) : inPiece(ue.size(), 0) {
    for (int e : p.edges) {
      inPiece[e] = 1;
    }
    numberTiles(ue, p);
    up_.resize(tiles.keys.size());
    for (size_t i = 0; i < up_.size(); ++i) {
      up_[i] = static_cast<int>(i);
    }
    for (const auto &[a, b] : left_) {
      up_[find(a)] = find(b);
    }
    rootA = find(endA_);
    rootB = find(endB_);
  }
  /// Calls onTile(tile, inA) once for every tile left in either part, the piece's ends first.
  template <class OnTile> void eachTile(OnTile onTile) {
    std::vector<char> done(tiles.keys.size(), 0);
    const auto visit = [&](int t) {
      if (done[t]) {
        return;
      }
      done[t] = 1;
      const int r = find(t);
      if (r == rootA || r == rootB) {
        onTile(tileOf(tiles.keys[t]), r == rootA);
      }
    };
    visit(endA_);
    visit(endB_);
    for (const auto &[a, b] : left_) {
      visit(a);
      visit(b);
    }
  }
  /// The edges joined: those left, followed by the ones that replace the piece.
  std::vector<UnitEdge> joined(const std::vector<UnitEdge> &ue, const std::vector<UnitEdge> &fresh) const {
    std::vector<UnitEdge> next;
    for (size_t i = 0; i < ue.size(); ++i) {
      if (!inPiece[i]) {
        next.push_back(ue[i]);
      }
    }
    next.insert(next.end(), fresh.begin(), fresh.end());
    return next;
  }

private:
  std::vector<std::pair<int, int>> left_;  // the edges left, as tile numbers
  std::vector<int> up_;                    // up links of the union-find over tile numbers
  int endA_, endB_;                        // the piece's ends

  /// Fills tiles, left_ and the ends.
  void numberTiles(const std::vector<UnitEdge> &ue, const Piece &p) {
    tiles.keys = {p.endA, p.endB};
    for (size_t i = 0; i < ue.size(); ++i) {
      if (!inPiece[i]) {
        const auto [a, b] = endKeys(ue[i]);
        tiles.keys.push_back(a);
        tiles.keys.push_back(b);
      }
    }
    std::sort(tiles.keys.begin(), tiles.keys.end());
    tiles.keys.erase(std::unique(tiles.keys.begin(), tiles.keys.end()), tiles.keys.end());
    const auto number = [&](long long t) {
      return static_cast<int>(std::lower_bound(tiles.keys.begin(), tiles.keys.end(), t) - tiles.keys.begin());
    };
    for (size_t i = 0; i < ue.size(); ++i) {
      if (!inPiece[i]) {
        const auto [a, b] = endKeys(ue[i]);
        left_.push_back({number(a), number(b)});
      }
    }
    endA_ = number(p.endA);
    endB_ = number(p.endB);
  }
  /// Finds the part tile number a is in, named by one of its tiles.
  int find(int a) {
    while (up_[a] != a) {
      up_[a] = up_[up_[a]];
      a = up_[a];
    }
    return a;
  }
};
