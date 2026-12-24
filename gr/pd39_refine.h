// pd39_refine.h -- refinement of the finished 2D solution: the overflowed nets rerouted, iteration by iteration; split out of
// pd39_core06.h in Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core06.h, at the place the code used to
// stand; not a standalone header.

#pragma once

/// One refinement run.
struct Refinement {
  const RoutingGrid &g;           ///< the grid
  std::vector<RoutedNet> &nets;   ///< the nets
  const RefineSettings &rs;       ///< the refinement settings (rs)
  const bool trace;               ///< whether to write the trace
  Usage usage = usageFromCharges(g, nets); ///< the usage
  Prices prices{g};               ///< the prices
  LayerPlan lp{g};                ///< the 2D layer plan (lp)
  SearchRegion region = {};       ///< the searches' scratch region
  RouteContext c{g, usage, prices, lp, region}; ///< the routing state, as the reroutes take it (the context)
  long long total = totalOverflow(g, usage); ///< the total 2D overflow now
  RefineReport rep = {};          ///< the report (rep)
  std::vector<long long> bestAfter = {}; ///< the best overflow after each iteration
  NetDelta best = {};             ///< pd35route: the best state as a delta (was a full copy)
  AcceptMode accept = AcceptMode::kRevert; ///< whether worse reroutes are kept or put back (the accept rule)
  bool anneal = false;            ///< Part 147: whether some worse reroutes are kept by chance (annealing)

  /// Runs the whole refinement.
  void run(const std::atomic<bool> *cancel) {
    const auto stageStart = std::chrono::steady_clock::now();
    prices.model = CostModel::kRefine;
    prices.live = &usage;
    rep.before = rep.after = total;
    bestAfter.assign(1, total);
    makeRoom();
    chooseAcceptance();
    for (int it = 0; it < rs.iters && total > 0; ++it) {
      if (cancel && cancel->load()) { // Part 168: a speculative variant no longer needed
        rep.cancelled = true;
        break;
      }
      iterate(it);
      if (total > 0 && stops()) {
        break;
      }
    }
    best.restore(nets);
    if (anneal) { // Part 147
      rep.annealWorse = gAnneal.worse;
      rep.annealKept = gAnneal.kept;
      gAnneal.on = false;
    }
    rep.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
  }

  /// Makes room before the first iteration: lateral shifts (Part 152), then eviction chains (Part 191).
  void makeRoom() {
    if (rs.shiftK > 0 && total > 0) {
      shift();
    }
    if (rs.evictNets > 0 && total > 0) {
      evict();
    }
  }

  /// The lateral shifts.
  void shift() {
    const ShiftOutcome so = shiftLegalPieces(g, usage, nets, rs.shiftK, rs.shiftRadius);
    rep.shiftCandidates = so.candidates;
    rep.shiftShifted = so.shifted;
    rep.shiftWire = so.wireAdded;
    if (trace) {
      std::cerr << "refine shift: k " << rs.shiftK << " radius " << rs.shiftRadius << ": " << so.candidates
                << " legal nets on full edges near overflow, " << so.shifted << " shifted, +" << so.wireAdded
                << " wire, 2D overflow " << totalOverflow(g, usage) << "\n";
    }
  }

  /// The passes of eviction chains, while a pass keeps one.
  void evict() {
    rep.evictBefore = total;
    for (int p = 0; p < rs.evictPasses && total > 0; ++p) {
      const EvictOutcome eo = evictChains(c, nets, {rs.evictNets, rs.evictMargin, rs.evictBlockers});
      rep.evictTried += eo.tried;
      rep.evictKept += eo.kept;
      rep.evictMoved += eo.blockersMoved;
      rep.evictWire += eo.wireAdded;
      total = eo.after;
      if (trace) {
        std::cerr << "refine evict: pass " << p << ": " << eo.tried << " overflowed nets tried, " << eo.kept
                  << " chains kept (" << eo.blockersMoved << " of " << eo.blockersTried << " blockers moved, +"
                  << eo.wireAdded << " wire), 2D overflow " << eo.before << " -> " << eo.after << "; "
                  << eo.noBlockers << " needed no move, " << eo.movedInFailed << " blocker moves undone with their "
                  << "chain, " << eo.clearedButFailed << " failed chains cleared their route\n";
      }
      if (eo.kept == 0) {
        break;
      }
    }
    rep.evictAfter = total;
    rep.after = total;
    bestAfter.assign(1, rep.after);
  }

  /// Chooses the acceptance rule for the overflow the iterations start at, and sets annealing up.
  void chooseAcceptance() {
    accept = refineAcceptFor(rs, total);
    if (trace && rs.keepAbove > 0) {
      std::cerr << "refinement: entering at " << total << " units of 2D overflow, "
                << (accept == AcceptMode::kKeep && rs.accept != AcceptMode::kKeep
                        ? "keeping every reroute (PD39ROUTE_REFINE_KEEP_ABOVE)"
                        : "acceptance unchanged")
                << "\n";
    }
    anneal = rs.annealT0 > 0 && accept == AcceptMode::kRevert;
    if (anneal) {
      gAnneal = AnnealState{};
      gAnneal.on = true;
      gAnneal.rng = 0x51ED2701ULL ^ (static_cast<uint64_t>(rs.seed) << 32);
    }
  }

  /// This iteration's order of reroutes.
  std::vector<size_t> orderFor(int it) const {
    std::vector<long long> ov(nets.size(), 0);
    std::vector<int> bbox(nets.size(), 0);
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!nets[i].giant && nets[i].pts.size() >= 2) {
        ov[i] = netOverflowAmount(g, usage, nets[i]);
        bbox[i] = pinBoxHalfPerimeter(nets[i]);
      }
    }
    return refineOrderFor(ov, bbox, rs, it);
  }

  /// One iteration: reroutes every net still overflowed when its turn comes.
  void iterate(int it) {
    const std::vector<size_t> order = orderFor(it);
    const int margin = stageMargin(rs.boxInit, rs.boxInc, it, rs.boxCap);
    rep.lastMargin = margin;
    if (anneal) { // Part 147
      gAnneal.T = rs.annealT0 * detmath::pow(rs.annealAlpha, static_cast<double>(it));
    }
    const long long worse0 = gAnneal.worse, kept0 = gAnneal.kept;
    PieceStats sum;
    for (size_t i : order) {
      if (netOverflowed(g, usage, nets[i])) { // else an earlier reroute this iteration already cleared it
        best.save(nets, i);
        reroute(nets[i], margin, sum);
      }
    }
    total = totalOverflow(g, usage);
    rep.itersRun = it + 1;
    if (trace) {
      std::cerr << "refine iter " << it << " margin " << margin << ": 2D overflow " << total << " (rerouted " << sum.pieces
                << ", reverted " << sum.reverted << ")";
      if (anneal) {
        std::cerr << " anneal T " << gAnneal.T << ": kept " << gAnneal.kept - kept0 << " of " << gAnneal.worse - worse0
                  << " worse";
      }
      std::cerr << "\n";
    }
    keepIfBest(it);
  }

  /// Reroutes one net: piece by piece where it can be, else whole; adds the reroutes made and reverted to `sum`.
  void reroute(RoutedNet &rn, int margin, PieceStats &sum) {
    if (rs.pieces) {
      const PieceStats ps = rerouteNetPieces(c, rn, margin, accept, nullptr);
      if (ps.ok) {
        sum.pieces += ps.pieces;
        sum.reverted += ps.reverted;
        return;
      }
    }
    const std::vector<ChargeRecord> oldCharges = rn.charges;
    const std::vector<Seg> oldSegs = rn.segs;
    const long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
    rn.boxMargin = margin;
    routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, rn);
    ++sum.pieces;
    if (!revertReroute(accept, localBefore, overflowOverUnion(g, usage, oldCharges, rn.charges))) {
      return;
    }
    for (const ChargeRecord &ch : rn.charges) {
      undoCharge(g, usage, ch);
    }
    rn.charges = oldCharges;
    rn.segs = oldSegs;
    for (const ChargeRecord &ch : rn.charges) {
      addCharge2D(g, usage, ch);
    }
    ++sum.reverted;
  }

  /// Keeps the iteration's state if it is the best so far.
  void keepIfBest(int it) {
    if (total < rep.after) {
      rep.after = total;
      best.mark();
      rep.longestWait = std::max(rep.longestWait, it - rep.lastGain - 1); // Part 168 (trace)
      rep.lastGain = it;
    }
    bestAfter.push_back(rep.after);
  }

  /// Whether refinement stops here, for want of gains.
  bool stops() {
    if (plateauReached(bestAfter, rs.plateau, rs.plateauGain, rs.plateauMin)) {
      rep.plateaued = true;
    } else if (rs.lowStop > 0 && rep.after < rs.plateauMin && plateauReached(bestAfter, rs.lowStop, 0.0, 0)) { // Part 168
      rep.lowStopped = true;
    }
    return rep.plateaued || rep.lowStopped;
  }
};

inline RefineReport refine2D(const Design &d, std::vector<RoutedNet> &nets, const RefineSettings &rs,
                      bool trace, const std::atomic<bool> *cancel = nullptr) {
  Refinement r{d.grid, nets, rs, trace};
  r.run(cancel);
  return r.rep;
}
