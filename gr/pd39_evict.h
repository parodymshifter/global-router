// pd39_evict.h -- blocker eviction chains (Part 191): moving the legal nets in an overflowed net's way; split out of pd39_core05.h and
// pd39_core06.h in Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core06.h, at the place the code used to
// stand; not a standalone header.

#pragma once

/// How much an eviction pass may do.
struct EvictLimits {
  int nets = 0;     ///< the most nets tried
  int margin = 10;  ///< the searches' margin
  int blockers = 8; ///< the most blockers rerouted per chain
};

/// One pass of eviction chains.
struct EvictPass {
  const RouteContext &c;      ///< the routing state
  std::vector<RoutedNet> &nets; ///< every net
  const EvictLimits lim;      ///< the limits (lim)
  EvictOutcome out = {};      ///< the outcome (out)
  EvictIndex index{c.g, nets, std::vector<std::vector<int>>(c.usage.h.size()), std::vector<std::vector<int>>(c.usage.v.size())}; ///< which nets lie on each edge (the index)

  /// One chain: what it has done so far.
  struct Chain {
    int id;                        ///< the id of the overflowed net
    std::vector<int> blockers = {}; ///< the blockers, longest box first
    std::vector<EvictChainsSaved> undo = {}; ///< the routes to put back (undo)
    long long wire = 0;            ///< the wire the blockers' reroutes added
    int moved = 0, tried = 0;      ///< blockers moved, and tried
  };

  /// Runs the pass: one chain per candidate.
  void run() {
    out.before = out.after = totalOverflow(c.g, c.usage);
    if (out.before <= 0 || lim.nets <= 0) {
      return;
    }
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!nets[i].giant) {
        index.add(static_cast<int>(i));
      }
    }
    for (int id : candidates()) {
      if (netOverflowed(c.g, c.usage, nets[static_cast<size_t>(id)])) { // else an earlier chain already cleared it
        runChain(id);
      }
    }
    out.after = totalOverflow(c.g, c.usage);
  }

  /// The candidates, overflowed nets to try: most overflow first, then the smallest box.
  std::vector<int> candidates() const {
    std::vector<std::tuple<long long, int, int>> cand; // (-overflow, box, id)
    for (size_t i = 0; i < nets.size(); ++i) {
      const RoutedNet &rn = nets[i];
      if (rn.giant || rn.pts.size() < 2) {
        continue;
      }
      const long long ov = netOverflowAmount(c.g, c.usage, rn);
      if (ov > 0) {
        cand.emplace_back(-ov, pinBoxHalfPerimeter(rn), static_cast<int>(i));
      }
    }
    std::sort(cand.begin(), cand.end());
    std::vector<int> ids;
    for (size_t i = 0; i < std::min(cand.size(), static_cast<size_t>(lim.nets)); ++i) {
      ids.push_back(std::get<2>(cand[i]));
    }
    return ids;
  }

  /// One chain for overflowed net id.
  void runChain(int id) {
    ++out.tried;
    const long long tot0 = totalOverflow(c.g, c.usage);
    RoutedNet &rn = nets[static_cast<size_t>(id)];
    const long long wire0 = chargedWire(rn.charges);
    const RoutedNet want = wantedRoute(rn);
    Chain chain{id};
    listBlockers(want, chain);
    if (chain.blockers.empty()) {
      ++out.noBlockers;
      return; // the wanted route needs no one to move: plain refinement's job
    }
    chain.undo.push_back({id, rn.charges, rn.segs});
    index.putBack(c.usage, {id, want.charges, want.segs}); // 2. commit the wanted route
    moveBlockers(chain);
    out.blockersTried += chain.tried;
    if (totalOverflow(c.g, c.usage) < tot0) { // 4. keep the chain only if the total fell
      ++out.kept;
      out.blockersMoved += chain.moved;
      out.wireAdded += chargedWire(rn.charges) - wire0 + chain.wire;
    } else {
      undoChain(chain);
    }
  }

  /// 1. The route net rn would take if every legal edge had room for it.
  RoutedNet wantedRoute(const RoutedNet &rn) const {
    const int amount = rn.net->minWidth + c.g.minSpacing[0];
    Usage rel = c.usage;
    for (const ChargeRecord &ch : rn.charges) {
      undoCharge(c.g, rel, ch);
    }
    relax(rel.h, c.usage.h, rel.capH, amount);
    relax(rel.v, c.usage.v, rel.capV, amount);
    RoutedNet want = rn;
    want.charges.clear(); // already off `rel`
    want.segs.clear();
    want.boxMargin = lim.margin;
    const Usage *const liveBefore = gLiveOverride;
    gLiveOverride = &rel;
    routeNetSlowMSMV(c.g, c.prices, rel, c.lp, c.region, 0.0, want);
    gLiveOverride = liveBefore;
    return want;
  }

  /// Relaxes the copy: gives every edge at or under capacity (cap) in the real usage room for `amount`.
  template <class Edges> static void relax(Edges &copy, const Edges &real, const Edges &cap, int amount) {
    for (size_t e = 0; e < copy.size(); ++e) {
      if (real[e] <= cap[e] && cap[e] - amount >= 0) {
        copy[e] = std::min(copy[e], cap[e] - amount);
      }
    }
  }

  /// Lists the blockers: the nets on the legal edges the wanted route would push over capacity.
  void listBlockers(const RoutedNet &want, Chain &chain) const {
    const int amount = want.net->minWidth + c.g.minSpacing[0];
    const Usage &u = c.usage;
    std::vector<int> &blockers = chain.blockers;
    forChargedEdges(c.g, want.charges, [&](bool h, size_t e) {
      const int cap = h ? u.capH[e] : u.capV[e], now = h ? u.h[e] : u.v[e];
      if (now > cap || now + amount <= cap) {
        return; // already over (its nets are overflowed, not blockers), or room for the net even with everyone staying
      }
      for (int b : (h ? index.onH : index.onV)[e]) {
        if (b != chain.id && std::find(blockers.begin(), blockers.end(), b) == blockers.end()) {
          blockers.push_back(b);
        }
      }
    });
    std::stable_sort(blockers.begin(), blockers.end(), [&](int a, int b) {
      return pinBoxHalfPerimeter(nets[static_cast<size_t>(a)]) > pinBoxHalfPerimeter(nets[static_cast<size_t>(b)]);
    });
  }

  /// 3. Reroutes the blockers one by one, each while it still has an edge over capacity.
  void moveBlockers(Chain &chain) {
    for (int b : chain.blockers) {
      if (chain.tried >= lim.blockers) {
        return;
      }
      if (netOverflowed(c.g, c.usage, nets[static_cast<size_t>(b)])) { // else the edges it shared have room again
        ++chain.tried;
        moveBlocker(b, chain);
      }
    }
  }

  /// Reroutes blocker b, and puts it back if the overflow over its old and new edges rose.
  void moveBlocker(int b, Chain &chain) {
    RoutedNet &bn = nets[static_cast<size_t>(b)];
    EvictChainsSaved s{b, bn.charges, bn.segs};
    const long long localBefore = overflowOverUnion(c.g, c.usage, s.charges, s.charges);
    index.remove(b);
    const int savedMargin = bn.boxMargin;
    bn.boxMargin = lim.margin;
    routeNetSlowMSMV(c.g, c.prices, c.usage, c.lp, c.region, 0.0, bn);
    bn.boxMargin = savedMargin;
    index.add(b);
    if (overflowOverUnion(c.g, c.usage, s.charges, bn.charges) > localBefore) {
      index.putBack(c.usage, s);
      return;
    }
    chain.wire += chargedWire(bn.charges) - chargedWire(s.charges);
    chain.undo.push_back(std::move(s));
    ++chain.moved;
  }

  /// Undoes a chain: puts the net and every moved blocker back exactly.
  void undoChain(const Chain &chain) {
    out.movedInFailed += chain.moved;
    bool cleared = true;
    const Usage &u = c.usage;
    forChargedEdges(c.g, nets[static_cast<size_t>(chain.id)].charges, [&](bool h, size_t e) {
      cleared = cleared && (h ? u.h[e] <= u.capH[e] : u.v[e] <= u.capV[e]);
    });
    out.clearedButFailed += cleared;
    for (auto it = chain.undo.rbegin(); it != chain.undo.rend(); ++it) {
      index.putBack(c.usage, *it);
    }
  }
};

inline EvictOutcome evictChains(const RouteContext &c, std::vector<RoutedNet> &nets, const EvictLimits &lim) {
  EvictPass pass{c, nets, lim};
  pass.run();
  return pass.out;
}
