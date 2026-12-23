// pd39_bidir.h -- the main loop of the two-ended search (bidirMSMV, Parts 196-202), written as small steps shared by both
// directions in Part 291. Included once, by pd39_core03.h; not a standalone header: it uses the types the code before it declares.
#pragma once

/// One two-ended search: grows the sources' tree (forward) and the sinks' tree (backward) until no better meeting is possible.
template <class Pot> struct BidirLoop {
  const RoutingGrid &g;     ///< the grid
  const Prices &prices;     ///< the edge prices the search reads
  SearchRegion &region;     ///< the search region: both trees' distances and heaps
  const Pot &pot;           ///< pot: the potential of a tile
  const double pS;          ///< pS: the least potential of a source
  const double pT;          ///< pT: the largest potential of a sink
  const int x0, y0, x1, y1; ///< the search box, (x0, y0) to (x1, y1)
  const int amount;         ///< the amount the net takes of an edge: its width and the spacing
  const bool isH, isV;      ///< isH, isV: the directions the 2D plane has
  double mu = std::numeric_limits<double>::infinity();       ///< mu: the cost of the best route found so far
  double minEdgeG = std::numeric_limits<double>::infinity(); ///< minimum edge distance: least forward distance (g) on a border the box could grow past
  double topF = std::numeric_limits<double>::infinity();     ///< the forward heap's top at the last check
  int meetF = -1, meetB = -1; ///< the tiles where the best route's two halves meet
  long long nf = 0, nb = 0;   ///< tiles expanded, nf forward and nb backward

  /// Runs the search to its stop.
  void run() {
    while (!finished()) {
      const bool fwd = region.heapB.empty() || (!region.heap.empty() && nf <= nb);
      if (fwd) {
        expandNext<true>();
      } else {
        expandNext<false>();
      }
    }
  }

private:
  /// Whether the search is finished: neither heap can still give a route cheaper than mu.
  GR_INLINE bool finished() {
    const double inf = std::numeric_limits<double>::infinity();
    const bool ef = region.heap.empty(), eb = region.heapB.empty();
    topF = ef ? inf : region.heap.top().priority;
    const double tb = eb ? inf : region.heapB.top().priority;
    if (ef && eb) {
      return true;
    }
    const double stop = mu + (pT - pS); // reduced cost of a path = its cost + (pT - pS)
    return ef ? tb >= stop : eb ? topF >= stop : topF + tb >= stop;
  }

  /// Whether a tile lies on a side of the box that is not the grid's own edge.
  GR_INLINE bool onOpenBorder(int x, int y) const {
    return (x == x0 && x0 > 0) || (x == x1 && x1 < g.nx - 1) || (y == y0 && y0 > 0) || (y == y1 && y1 < g.ny - 1);
  }

  /// Takes the next tile of one direction and relaxes its neighbours.
  template <bool kFwd> GR_INLINE void expandNext() {
    SearchHeap &pq = kFwd ? region.heap : region.heapB;
    const int i = pq.top().index;
    pq.pop();
    ++gSearchPops;
    int x, y;
    region.coordsOf2D(i, x, y);
    if (gReadTiles) {
      gReadTiles->push_back(y * gReadNx + x); // Part 236
    }
    const double d = kFwd ? region.distAt(i) : region.distAtB(i);
    ++(kFwd ? nf : nb);
    if (kFwd && onOpenBorder(x, y)) {
      minEdgeG = std::min(minEdgeG, d);
    }
    relaxNeighbours<kFwd>(i, x, y, d);
  }

  /// Relaxes the up to four neighbours of tile i = (x, y), at distance d.
  template <bool kFwd> GR_INLINE void relaxNeighbours(int i, int x, int y, double d) {
    if (isH) {
      if (region.inRegion(x - 1, y)) {
        relax<kFwd>(i, i - 1, x - 1, y, d + wireCostH(prices, g.hIndex(x - 1, y, 0), amount));
      }
      if (region.inRegion(x + 1, y)) {
        relax<kFwd>(i, i + 1, x + 1, y, d + wireCostH(prices, g.hIndex(x, y, 0), amount));
      }
    }
    if (isV) {
      if (region.inRegion(x, y - 1)) {
        relax<kFwd>(i, i - region.w, x, y - 1, d + wireCostV(prices, g.vIndex(x, y - 1, 0), amount));
      }
      if (region.inRegion(x, y + 1)) {
        relax<kFwd>(i, i + region.w, x, y + 1, d + wireCostV(prices, g.vIndex(x, y, 0), amount));
      }
    }
  }

  /// Relaxes an edge: offers tile ni = (nx, ny) the distance nd by way of tile i, and the route through the edge between them.
  template <bool kFwd> GR_INLINE void relax(int i, int ni, int nx, int ny, double nd) {
    if (kFwd) {
      if (nd < region.distAt(ni)) {
        region.setDist(ni, nd, i);
        region.heap.push(nd + pot(nx, ny) - pS, ni);
      }
    } else if (nd < region.distAtB(ni)) {
      region.setDistB(ni, nd, i);
      region.heapB.push(nd - pot(nx, ny) + pT, ni);
    }
    const double od = kFwd ? region.peekB(ni) : region.peek(ni);
    if (nd + od < mu) {
      mu = nd + od;
      meetF = kFwd ? i : ni;
      meetB = kFwd ? ni : i;
    }
  }
};
