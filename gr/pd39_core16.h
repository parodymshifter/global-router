// pd39_core16.h -- part 16 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 14149-15084 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

#include "pd39_layer_dp.h" // Part 293: the dynamic program layerAssignDP runs

/// What a net's layer assignment reads.
struct LayerAssignInput {
  const RoutingGrid &g;                ///< the grid
  RealUsage &ru;                       ///< the real wire usage (ru)
  RealViaUsage &rvu;                   ///< the real via usage (rvu)
  const std::vector<int> &viaCap;      ///< per via site: its capacity (via cap)
  const RealLayerPlan &lp;             ///< the layers of each direction (the layer plan, lp)
  int width;                           ///< the net's wire width
  const NetTree &t;                    ///< the net's tree (t)
  double viaWeight = 1.0;              ///< the weight of a via
  const std::vector<double> *historyVia = nullptr;   ///< the via history, or null
  const std::vector<double> *historyWireH = nullptr; ///< the wire history of horizontal edges, or null
  const std::vector<double> *historyWireV = nullptr; ///< the wire history of vertical edges, or null
  bool nthuCost = false;               ///< whether the cost is NTHU's
  const std::vector<std::pair<int, int>> *nodePinRange = nullptr; ///< per node: its pins' layer range, or null
};

/// Where a net's layer assignment puts its result.
struct LayerAssignResult {
  std::vector<int> &edgeLayer;         ///< per edge: its layer
  int &rootLayer;                      ///< the root's layer
  std::vector<std::pair<int, int>> &nodeStackRange; ///< per node: its via stack's layer range
};

/// The grid and the real usage a commit charges.
struct RealCharges {
  const RoutingGrid &g;                ///< the grid
  RealUsage &ru;                       ///< the real wire usage (ru)
  RealViaUsage &rvu;                   ///< the real via usage (rvu)
};

/// The layers chosen for a tree.
struct TreeLayers {
  const std::vector<int> &edgeLayer;   ///< per edge: its layer
  const std::vector<std::pair<int, int>> &nodeStackRange; ///< per node: its via stack's layer range
};

/// Chooses a layer for every edge of `t` and a via stack for every node, at the least cost; false when there is none (or the tree is
/// in pieces, which buildNetTree should already guarantee never happens).
inline bool layerAssignDP(const LayerAssignInput &in, const LayerAssignResult &out) {
  const RoutingGrid &g = in.g;
  const NetTree &t = in.t;
  std::vector<int> &edgeLayer = out.edgeLayer;
  std::vector<std::pair<int, int>> &nodeStackRange = out.nodeStackRange;
  edgeLayer.assign(t.edges.size(), 0);
  nodeStackRange.assign(t.nodes.size(), {0, 0});
  out.rootLayer = 0;
  if (t.edges.empty()) {
    return true; // single-tile net -- nothing to assign
  }
  const bool dump = gLaDump.every > 0 && gLaDump.seen.fetch_add(1, std::memory_order_relaxed) % gLaDump.every == 0;
  const auto start = dump ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
  static thread_local LayerAssignDPLaScratch sc;
  LayerDp dp{g, in.ru, in.rvu, in.viaCap, in.lp, in.width, t, in.viaWeight, in.historyVia, in.historyWireH, in.historyWireV,
             in.nthuCost, in.nodePinRange, sc, g.nLayers, in.nthuCost && gViaDemand.on};
  LayerRootPick root;
  if (!dp.rootTree() || !dp.solve(root)) {
    return false;
  }
  out.rootLayer = root.layer;
  nodeStackRange[0] = root.range;
  dp.traceBack(edgeLayer, nodeStackRange);
  if (dump) { // Part 263 (trace only)
    dp.dump(edgeLayer, root, nodeStackRange, start);
  }
  return true;
}

// Commits the DP's own chosen layers: rebuilds rn.segs entirely from the
// reconstructed tree (replacing whatever it held going in), charges real
// wire usage for every edge, and emits + charges exactly one via chain
// per node, spanning that node's own resolved stack range
// (`nodeStackRange`, from `layerAssignDP` above) -- skipped entirely
// when a node's range is empty (every edge there already agrees).
// `charge`, this file's own new parameter (nullptr default preserves every
// pre-existing self-test call site's own behavior), logs every increment
// made here so the negotiation loop can undo/redo this exact commit later
// without a geometry re-walk -- see NetCharge's own comment above.
inline void commitNetTree(const RealCharges &to, int width, const NetTree &t, const TreeLayers &chosen, RoutedNet &rn,
                          NetCharge *charge = nullptr) {
  const RoutingGrid &g = to.g;
  RealUsage &ru = to.ru;
  RealViaUsage &rvu = to.rvu;
  const std::vector<int> &edgeLayer = chosen.edgeLayer;
  const std::vector<std::pair<int, int>> &nodeStackRange = chosen.nodeStackRange;
  std::vector<Seg> segs;
  for (size_t ei = 0; ei < t.edges.size(); ++ei) {
    const NetTree::Edge &e = t.edges[ei];
    int l = edgeLayer[ei];
    int amount = width + g.minSpacing[l];
    for (int c = e.lo; c < e.hi; ++c) {
      size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
      if (e.horizontal) {
        ru.h[idx] += amount;
        if (charge) {
          charge->ruH.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
        }
      } else {
        ru.v[idx] += amount;
        if (charge) {
          charge->ruV.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
        }
      }
    }
    if (e.horizontal) {
      segs.push_back({e.lo, e.cross, l, e.hi, e.cross, l});
    } else {
      segs.push_back({e.cross, e.lo, l, e.cross, e.hi, l});
    }
  }

  for (size_t u = 0; u < t.nodes.size(); ++u) {
    int lo = nodeStackRange[u].first, hi = nodeStackRange[u].second;
    if (lo >= hi) {
      continue; // every edge at this node already agrees -- no stack needed
    }
    int x = t.nodes[u].x, y = t.nodes[u].y;
    for (int l = lo; l < hi; ++l) {
      size_t idx = viaIndex(g, x, y, l);
      rvu.usage[idx] += 1;
      if (charge) {
        charge->rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
      segs.push_back({x, y, l, x, y, l + 1});
    }
  }

  rn.segs = std::move(segs);
}

// Assigns one real layer to an already-merged straight-leg Seg (every wire
// Seg in this file's whole lineage already spans a full leg, not a unit
// tile-edge -- confirmed via commitPath's and commitCandidate's own merge-
// adjacent-same-direction-steps logic -- so this assigns one real layer
// per leg, matching the granularity every prior real-layer router in this
// project already uses). Picks, among the direction-matching real-layer
// candidates, the one with the lowest usage-over-capacity ratio summed
// over every unit tile-edge the leg covers -- then charges every one of
// those covered edges into `ru`, not just the first. Deliberately simpler
// than this file's own (permanently degenerate, single-candidate in this
// lineage) bestHLayer/bestVLayer: a plain usage/capacity ratio, no
// negotiated pricing, is the right amount of mechanism for a single-pass
// greedy fill -- see the file header for why a full parallel real-layer
// negotiation loop is out of scope for this generation.
inline void assignSegmentLayer(const RoutingGrid &g, RealUsage &ru, const RealLayerPlan &lp,
                         int width, Seg &s) {
  bool horizontal = s.y1 == s.y2;
  const std::vector<int> &candidates = horizontal ? lp.hLayers : lp.vLayers;
  int a = horizontal ? std::min(s.x1, s.x2) : std::min(s.y1, s.y2);
  int b = horizontal ? std::max(s.x1, s.x2) : std::max(s.y1, s.y2);
  int cross = horizontal ? s.y1 : s.x1;

  int best = candidates.front();
  double bestCost = std::numeric_limits<double>::max();
  for (int l : candidates) {
    int amount = width + g.minSpacing[l];
    long long usage = 0, cap = 0;
    for (int t = a; t < b; ++t) {
      size_t idx = horizontal ? g.hIndex(t, cross, l) : g.vIndex(cross, t, l);
      usage += (horizontal ? ru.h[idx] : ru.v[idx]) + amount;
      cap += std::max(1, horizontal ? g.hcap[idx] : g.vcap[idx]);
    }
    double cost = static_cast<double>(usage) / static_cast<double>(cap);
    if (cost < bestCost) {
      bestCost = cost;
      best = l;
    }
  }

  int amount = width + g.minSpacing[best];
  for (int t = a; t < b; ++t) {
    size_t idx = horizontal ? g.hIndex(t, cross, best) : g.vIndex(cross, t, best);
    if (horizontal) {
      ru.h[idx] += amount;
    } else {
      ru.v[idx] += amount;
    }
  }
  s.l1 = s.l2 = best;
}

// Bug found and fixed during this generation's own real-benchmark
// verification: the first version of stitchViasForNet only grouped by
// *segment endpoints*, but MSMV's whole defining mechanism (see
// fr1route.cpp's/vroute.cpp's header) is attaching a net's growing wire
// to any point on its own already-committed wire, mid-span, not just at
// the two ends of some other tree edge. Once a majority of nets escalate
// to the slow/MSMV tier (75993 of 176716 on adaptec1), a huge number of
// real layer mismatches happen exactly at these mid-span attachment
// points, which the endpoint-only version silently never saw -- gr_verify
// caught this as "route is in more than one piece" on thousands of real
// nets (5974 on adaptec1) even after the pin-access fix resolved the
// separate incomplete-nets bug. `coverageAt` below fixes this by
// recording every real layer present at *every unit tile* a Seg's full
// span covers, not just its two endpoints -- exactly matching how
// gr_verify's own connectivity check (and the real physical wire) treats
// two same-layer segments sharing any tile as already connected there,
// and two different-layer segments sharing a tile as needing a real via.
inline std::map<std::pair<int, int>, std::set<int>> coverageAt(const std::vector<Seg> &segs) {
  std::map<std::pair<int, int>, std::set<int>> cov;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      // A via: a single point, present at both layers it bridges.
      cov[{s.x1, s.y1}].insert(s.l1);
      cov[{s.x1, s.y1}].insert(s.l2);
      continue;
    }
    if (s.x1 == s.x2) {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        cov[{s.x1, y}].insert(s.l1);
      }
    } else {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        cov[{x, s.y1}].insert(s.l1);
      }
    }
  }
  return cov;
}

// After every Seg in a net has a real layer, physically stitch together
// any tile where two legs (or a leg and a mid-span MSMV attachment)
// occupy the same (x,y) on different real layers -- a separate,
// unoptimized connectivity pass (via cost/capacity is not charged or
// optimized in this generation, see the file header). For every tile
// with more than one distinct layer present, picks the minimum as the
// reference layer and appends a chain of unit via Segs stepping from the
// reference to every other distinct layer present, one real layer at a
// time -- transitively connecting everything at that tile through the
// reference layer.
inline void stitchViasForNet(RoutedNet &rn) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (auto &entry : cov) {
    if (entry.second.size() < 2) {
      continue; // every leg at this tile already agrees -- nothing to stitch
    }
    std::vector<int> layers(entry.second.begin(), entry.second.end()); // std::set: already sorted
    int ref = layers.front();
    int x = entry.first.first, y = entry.first.second;
    for (size_t i = 1; i < layers.size(); ++i) {
      for (int l = ref; l < layers[i]; ++l) {
        vias.push_back({x, y, l, x, y, l + 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// Bug found and fixed during this generation's own real-benchmark
// verification, not caught by any hand-built self-test until one was
// added specifically to catch it (see testPinAccessLayerIsAlwaysReached):
// gr_verify (matching eval2008.pl's own real scoring -- gr_verify.cpp's
// own comment: "The route must reach the pin's exact declared layer, not
// merely its tile on some other layer") requires a net's route to touch
// each pin's exact (x, y, layer) triple, not just its tile on any layer.
// fr1route through fr4route's uniform single-layer output happened to
// satisfy this by coincidence -- these benchmarks apparently declare
// most/all pins on layer index 0 -- masking the gap entirely; this file's
// own greedy layer choice, once wires genuinely spread across multiple
// real layers, broke it at massive scale (98% of adaptec1's routed nets
// came back "incomplete" before this fix). assignSegmentLayer/
// stitchViasForNet only ever reason about the *tree's own* internal
// layer choices -- neither one knows where a net's real pins declared
// they must be reached, because RoutedNet::pts never retained pin layers
// in the first place (route()'s own net-construction loop only ever kept
// {x, y}). This pass re-derives that requirement directly from
// `rn.net->pins` (untouched by anything upstream, including
// Steinerization, which only ever appends new points and never touches
// an original pin's own (x, y)) rather than threading pin layers through
// the whole Steinerization pipeline. Must run after stitchViasForNet (and
// re-derive coverage fresh, including its new vias), so a pin's own tile
// is checked against the single, fully-connected layer set
// stitchViasForNet already established there -- not a stale or partial
// view of it.
inline void stitchPinAccessForNet(RoutedNet &rn) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (const Pin &p : rn.net->pins) {
    auto it = cov.find({p.x, p.y});
    if (it == cov.end() || it->second.empty()) {
      continue; // the tree already spans every pin's (x,y) by construction
    }
    if (it->second.count(p.layer)) {
      continue; // already reached
    }
    int have = *it->second.begin(); // any layer already connected at this tile
    if (p.layer > have) {
      for (int l = have; l < p.layer; ++l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l + 1});
      }
    } else {
      for (int l = have; l > p.layer; --l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l - 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// Bug found (a third one) during this generation's own real-benchmark
// verification: eval2008.pl's own scorer treats any segment whose two
// endpoints match exactly, on the same layer -- (x,y,l)-(x,y,l) -- as a
// hard error ("null route"). route()'s own inherited candidate-commit
// code (commitCandidate, this file's own priceCandidate/commitCandidate,
// unchanged since vroute.cpp) emits exactly this whenever an L/Z-shape
// candidate's own leg happens to be zero-length (its two endpoints
// already share that axis coordinate) -- `segs.push_back({leg.a,
// leg.cross, l, leg.b, leg.cross, l})` with leg.a==leg.b. This has been
// present, silently, in every router in this whole lineage since it was
// first written -- confirmed byte-for-byte identical in fr4route's own
// earlier real adaptec1 output (net n7807 alone had over 200 of them).
// It was never caught because gr_verify doesn't flag it and eval2008.pl
// was never run against any 2D-collapsed generation's raw single-layer
// output before this one. A zero-length segment contributes nothing to
// real wirelength or overflow either way, so dropping it changes no
// measured behavior -- it only removes dead output eval2008.pl is
// stricter about than gr_verify. Rather than patch multiple frozen,
// inherited emission sites (commitCandidate, commitPath, routeGiantNet),
// this generation -- already doing substantial segment post-processing
// -- filters every one out before layer assignment even runs.
inline void dropDegenerateSegs(RoutedNet &rn) {
  rn.segs.erase(std::remove_if(rn.segs.begin(), rn.segs.end(),
                                [](const Seg &s) {
                                  return s.x1 == s.x2 && s.y1 == s.y2 && s.l1 == s.l2;
                                }),
                rn.segs.end());
}

// This file's own new mechanism: identical to the inherited
// stitchPinAccessForNet above (a pin's own required layer is a fixed
// constraint, not a DP variable -- see the file header), except it also
// charges the new RealViaUsage for every via step it inserts, previously
// entirely uncharged even though via capacity is now modeled everywhere
// else. Kept as a separate function, rather than a flag on the original,
// so NV2ROUTE_VIA_AWARE=0's fallback path stays a byte-for-byte
// reproduction of fr5route's own uncharged behavior. `charge` (nullptr
// default) logs every rvu increment here too -- easy to forget, since it's
// charged outside commitNetTree proper; testChargeLogRoundTripIsExact
// exists specifically to catch a miss here.
inline void stitchPinAccessForNetChargingVias(const RoutingGrid &g, RealViaUsage &rvu, RoutedNet &rn,
                                        NetCharge *charge = nullptr) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (const Pin &p : rn.net->pins) {
    auto it = cov.find({p.x, p.y});
    if (it == cov.end() || it->second.empty()) {
      continue;
    }
    if (it->second.count(p.layer)) {
      continue;
    }
    int have = *it->second.begin();
    int lo = std::min(have, p.layer), hi = std::max(have, p.layer);
    for (int l = lo; l < hi; ++l) {
      size_t idx = viaIndex(g, p.x, p.y, l);
      rvu.usage[idx] += 1;
      if (charge) {
        charge->rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
    }
    if (p.layer > have) {
      for (int l = have; l < p.layer; ++l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l + 1});
      }
    } else {
      for (int l = have; l > p.layer; --l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l - 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: the negotiation loop itself. Three small
// helpers first, each a direct port of a kroute.cpp counterpart (named in
// each one's own comment), generalized from kroute's separate H/V wire-edge
// arrays to this file's own combined "wire index + via index" charge log.
// ---------------------------------------------------------------------------

// Overflow summed over the union of two charge logs' own touched indices --
// kroute.cpp's own overflowOverUnion, ported. Deduplicates first (a
// resource touched by both `a` and `b` is counted once), so the caller is
// free to pass the same charge for both arguments (as the negotiation loop
// does for its own "before" measurement) without double-counting.
//
// `includeVia` (default true, preserving every pre-existing call site's own
// behavior): whether via-site usage-over-viaCap counts toward the total.
// Confirmed by reading gr_verify.cpp's own totalOverflow computation
// (gr_verify.cpp's own `scan` calls, husage/g.hcap and vusage/g.vcap only)
// -- the real ISPD scoring charges overflow against wire edges only; via
// sites are never a capacitied resource in the actual metric. `viaCap`
// here has always been this project's own internal heuristic (inherited
// from mroute, unchanged since fr6route) for steering the DP's cost
// function away from busy via sites, not a real constraint. The
// negotiation loop's own accept/revert decision passes false, so it judges
// outcomes by the metric that is actually scored; this function's own
// general-purpose default stays true so it remains reusable wherever via
// congestion genuinely is the thing being measured (as in this file's own
// testSupervisedRevertPrimitivesDetectAndUndoAWorseningMove).
inline long long localOverflow(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                         const std::vector<int> &viaCap, const NetCharge &a, const NetCharge &b,
                         bool includeVia = true) {
  std::set<size_t> hSeen, vSeen, rvuSeen;
  auto addRu = [&](const NetCharge &c) {
    for (const ChargeEntry &e : c.ruH) {
      hSeen.insert(e.idx);
    }
    for (const ChargeEntry &e : c.ruV) {
      vSeen.insert(e.idx);
    }
  };
  addRu(a);
  addRu(b);
  if (includeVia) {
    for (size_t idx : a.rvuIdx) {
      rvuSeen.insert(idx);
    }
    for (size_t idx : b.rvuIdx) {
      rvuSeen.insert(idx);
    }
  }
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  long long total = 0;
  // No std::max(1, ...) clamp here, deliberately -- unlike wireCostForEdge's
  // own use of that clamp (protecting a cost *denominator* from division by
  // zero), gr_verify.cpp's own totalOverflow computation (its `scan` calls:
  // `ov = use[i] - cap[i]`) never clamps capacity, so a real declared-zero
  // edge (a preferred-direction zeroing, or a .gr adjustment that reduces
  // capacity to 0) legitimately contributes its full usage as overflow, not
  // usage-1. Clamping here would silently undercount by exactly 1 per such
  // edge relative to the real scored metric -- found via the small (~0.4%)
  // gap between this file's own internal "best round" number and gr_verify's
  // independently-computed real overflow on the same output.
  for (size_t idx : hSeen) {
    total += std::max(0LL, static_cast<long long>(ru.h[idx]) - g.hcap[idx]);
  }
  for (size_t idx : vSeen) {
    total += std::max(0LL, static_cast<long long>(ru.v[idx]) - g.vcap[idx]);
  }
  for (size_t idx : rvuSeen) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    total += std::max(0LL, static_cast<long long>(rvu.usage[idx]) - std::max(1, cap));
  }
  return total;
}

// Whether a net's own currently-charged resources are, right now, over
// capacity anywhere -- kroute.cpp's own netOverflowed, ported: O(that net's
// own charged cells), never a grid scan, so candidate selection stays cheap
// regardless of grid size. Deliberately keeps checking via sites against
// `viaCap` even though it is only a heuristic, not a real scored capacity
// (see localOverflow's own comment): this function only decides who is
// *eligible* for reprocessing, not whether a reprocessing attempt is kept,
// and a net sitting at a heavily-used via site is exactly the net whose own
// choice might change once historyVia (also driven by this same heuristic)
// has grown -- casting that wider net costs nothing but a cheap reprocessing
// attempt, which the real-overflow-only accept/revert step below will
// reject if it doesn't actually help.
inline bool netOverflowedVia(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                       const std::vector<int> &viaCap, const NetCharge &c) {
  // No std::max(1, ...) clamp on wire capacity here either -- same reason
  // as localOverflow's own comment: gr_verify's real definition never
  // clamps, and a genuinely zero-capacity edge with nonzero usage is a
  // real overflow, worth flagging as a reprocessing candidate.
  for (const ChargeEntry &e : c.ruH) {
    if (ru.h[e.idx] > g.hcap[e.idx]) {
      return true;
    }
  }
  for (const ChargeEntry &e : c.ruV) {
    if (ru.v[e.idx] > g.vcap[e.idx]) {
      return true;
    }
  }
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  for (size_t idx : c.rvuIdx) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    if (rvu.usage[idx] > std::max(1, cap)) {
      return true;
    }
  }
  return false;
}

// pd3route: whether a net's wire is overflowed: netOverflowedVia without the via-site check (kNthu mode).
inline bool netOverflowedWire(const RoutingGrid &g, const RealUsage &ru, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    if (ru.h[e.idx] > g.hcap[e.idx]) {
      return true;
    }
  }
  for (const ChargeEntry &e : c.ruV) {
    if (ru.v[e.idx] > g.vcap[e.idx]) {
      return true;
    }
  }
  return false;
}

// Whole-grid total overflow -- kroute.cpp's own totalOverflow, generalized
// with the same `includeVia` escape hatch as localOverflow above (default
// true for general-purpose reuse; the negotiation loop's own round-boundary
// bookkeeping passes false so bestRound/convergence/patience all track the
// real, wire-only scored metric gr_verify reports, not a combined metric
// inflated by via sites that were never a real capacity to begin with).
inline long long totalRealOverflow(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                             const std::vector<int> &viaCap, bool includeVia = true) {
  long long total = 0;
  // No clamp -- see localOverflow's own comment.
  for (size_t i = 0; i < ru.h.size(); ++i) {
    total += std::max(0LL, static_cast<long long>(ru.h[i]) - g.hcap[i]);
  }
  for (size_t i = 0; i < ru.v.size(); ++i) {
    total += std::max(0LL, static_cast<long long>(ru.v[i]) - g.vcap[i]);
  }
  if (includeVia) {
    for (int l = 0; l < static_cast<int>(viaCap.size()); ++l) {
      int cap = std::max(1, viaCap[l]);
      for (int y = 0; y < g.ny; ++y) {
        for (int x = 0; x < g.nx; ++x) {
          total += std::max(0LL, static_cast<long long>(rvu.usage[viaIndex(g, x, y, l)]) - cap);
        }
      }
    }
  }
  return total;
}
