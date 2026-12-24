// pd39_bidir_search.h -- the two-ended search around its main loop (pd39_bidir.h): its potentials, its start and its route; split out
// of pd39_core03.h and pd39_core04.h in Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core03.h; not a
// standalone header.

#pragma once

#include "pd39_bidir.h" // Part 291: the search's main loop

/// What a multi-source search connects.
struct SearchEnds {
  const std::vector<PathNode> &sources; ///< the source tiles: the growing tree
  const std::vector<Point> &sinks;      ///< the pins still to connect
};

/// The potential of a tile (Part 199): half the difference of its bounds to the sinks and to the sources; 0 without a heuristic.
struct BidirPotential {
  double hHalf = 0.0;               ///< half the heuristic's scale (h)
  SearchBox t = {0, 0, 0, 0};       ///< the sinks' box (t)
  SearchBox s = {0, 0, 0, 0};       ///< the sources' box (s)
  bool haveT = false;               ///< whether a sink is in the region (have t)
  bool haveS = false;               ///< whether a source is in the region (have s)

  /// The potential of tile (x, y).
  GR_INLINE double operator()(int x, int y) const {
    if (hHalf == 0.0 || !haveT || !haveS) {
      return 0.0;
    }
    return hHalf * static_cast<double>(t.distance(x, y) - s.distance(x, y));
  }
  /// Takes tile (x, y) into box b, the first tile when `have` is still false.
  static void take(SearchBox &b, bool &have, int x, int y) {
    if (!have) {
      b = {x, y, x, y};
      have = true;
    }
    b.take(x, y);
  }
};

/// One two-ended search of a box.
struct BidirSearch {
  const SearchIn &in;               ///< what the search reads (its input)
  const SearchEnds &ends;           ///< the sources and sinks (ends)
  const SearchBox &box;             ///< the box
  const int amount;                 ///< the amount the net takes of an edge
  MSMVResult &result;               ///< the result
  double &foundCost;                ///< the cost found
  BidirPotential pot = {};          ///< the potential (pot)
  double pS = std::numeric_limits<double>::infinity();  ///< the least potential of a source (pS)
  double pT = -std::numeric_limits<double>::infinity(); ///< the largest potential of a sink (pT)
  int same = -1;                    ///< a source tile that is a sink (the same tile): the empty route, as the one-ended search finds at its first pop

  /// Runs the search; false when there is no route in the box.
  bool run() {
    in.region.heap.start(in.region.heapPos.data());
    in.region.heapB.start(in.region.heapPosB.data());
    setPotentials();
    openSources();
    if (same >= 0) {
      ++gSearchPops;
      result.found = true;
      result.sinkIndex = in.region.sinkAt(same);
      result.path.push_back(nodeOf(same));
      foundCost = 0.0;
      return true;
    }
    openSinks();
    BidirLoop<BidirPotential> loop{in.g, in.prices, in.region, pot, pS, pT, box.x0, box.y0, box.x1, box.y1, amount,
                                   in.lp.isH(0), in.lp.isV(0)};
    loop.run();
    gBidirSearches.fetch_add(1, std::memory_order_relaxed);
    gBidirFwd.fetch_add(loop.nf, std::memory_order_relaxed);
    gBidirBwd.fetch_add(loop.nb, std::memory_order_relaxed);
    if (loop.meetF < 0) {
      return false;
    }
    setRoute(loop.meetF, loop.meetB);
    setCost(loop);
    return true;
  }

  /// The path node of node i.
  PathNode nodeOf(int i) const {
    int x, y;
    in.region.coordsOf2D(i, x, y);
    return {x, y, 0};
  }

  /// Sets the potentials: the two boxes, then the least at a source and the largest at a sink.
  void setPotentials() {
    pot.hHalf = gSearchBidirPotentials ? 0.5 * heuristicScale(in.prices) : 0.0;
    for (const Point &q : ends.sinks) {
      if (in.region.inRegion(q.x, q.y)) {
        BidirPotential::take(pot.t, pot.haveT, q.x, q.y);
      }
    }
    for (const PathNode &q : ends.sources) {
      if (in.region.inRegion(q.x, q.y)) {
        BidirPotential::take(pot.s, pot.haveS, q.x, q.y);
      }
    }
    if (!pot.haveS || !pot.haveT) {
      pS = pT = 0.0;
      return;
    }
    for (const PathNode &q : ends.sources) {
      pS = in.region.inRegion(q.x, q.y) ? std::min(pS, pot(q.x, q.y)) : pS;
    }
    for (const Point &q : ends.sinks) {
      pT = in.region.inRegion(q.x, q.y) ? std::max(pT, pot(q.x, q.y)) : pT;
    }
  }

  /// Opens the sources in the forward queue; notes one that is a sink.
  void openSources() {
    for (const PathNode &s : ends.sources) {
      if (!in.region.inRegion(s.x, s.y)) {
        continue;
      }
      const int i = in.region.idx(s.x, s.y, 0);
      if (in.region.sinkAt(i) >= 0 && (same < 0 || i < same)) {
        same = i;
      }
      if (in.region.distAt(i) != 0.0) { // a source listed twice enters once
        in.region.setDist(i, 0.0, -1);
        in.region.heap.push(pot(s.x, s.y) - pS, i);
      }
    }
  }

  /// Opens the sinks in the backward queue.
  void openSinks() {
    for (size_t k = 0; k < ends.sinks.size(); ++k) {
      const Point &q = ends.sinks[k];
      if (!in.region.inRegion(q.x, q.y)) {
        continue;
      }
      const int i = in.region.idx(q.x, q.y, 0);
      if (in.region.sinkAt(i) != static_cast<int>(k)) {
        continue; // a tile listed twice: its last listing owns it (markSink)
      }
      in.region.distAtB(i);
      in.region.setDistB(i, 0.0, -1);
      in.region.heapB.push(pT - pot(q.x, q.y), i);
    }
  }

  /// The nodes from a source to a sink through the meeting (meetF, meetB).
  std::vector<int> meetingNodes(int meetF, int meetB) const {
    std::vector<int> nodes;
    for (int i = meetF; i != -1; i = in.region.parent[i]) {
      nodes.push_back(i);
    }
    std::reverse(nodes.begin(), nodes.end());
    for (int i = meetB; i != -1; i = in.region.parentB[i]) {
      nodes.push_back(i);
    }
    return nodes;
  }

  /// Sets the route: from the last source before the first sink on the meeting's nodes, to that sink, without loops.
  void setRoute(int meetF, int meetB) {
    const std::vector<int> nodes = meetingNodes(meetF, meetB);
    const auto sink = std::find_if(nodes.begin(), nodes.end() - 1, [&](int i) { return in.region.sinkAt(i) >= 0; });
    const size_t end = static_cast<size_t>(sink - nodes.begin());
    size_t begin = 0;
    for (size_t k = 0; k <= end; ++k) {
      if (in.region.peek(nodes[k]) == 0.0 && in.region.parent[nodes[k]] == -1) {
        begin = k;
      }
    }
    std::vector<int> simple;
    for (size_t k = begin; k <= end; ++k) {
      const auto it = std::find(simple.begin(), simple.end(), nodes[k]);
      if (it != simple.end()) {
        simple.erase(it + 1, simple.end());
      } else {
        simple.push_back(nodes[k]);
      }
    }
    result.found = true;
    result.sinkIndex = in.region.sinkAt(simple.back());
    for (int i : simple) {
      result.path.push_back(nodeOf(i));
    }
  }

  /// Sets the cost, and whether the box may have kept a cheaper route out. Part 199: with potentials an unsettled border node b has
  /// g(b) + p(b) - pS >= the forward top, and the rest of a route through it costs at least hScale x its distance to the sinks' box,
  /// which is >= max(0, 2 p(b)); so the route costs at least top + pS + |p(b)| >= top + pS.
  void setCost(const BidirLoop<BidirPotential> &loop) {
    foundCost = loop.mu;
    const bool growable = box.x0 > 0 || box.x1 < in.g.nx - 1 || box.y0 > 0 || box.y1 < in.g.ny - 1;
    result.boxLimited = growable && std::min(loop.minEdgeG, loop.topF + pS) < loop.mu - 1e-9 * std::max(1.0, loop.mu);
    gBoxLimited = gBoxLimited || result.boxLimited;
  }
};
