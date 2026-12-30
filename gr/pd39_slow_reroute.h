// pd39_slow_reroute.h -- one slow-tier reroute of one net (Part 290, clone pass: one copy for the batched and the parallel
// slow tier). Included once, by pd39_core13.h; not a standalone header: it uses the types the code before it declares.
#pragma once

#include "pd39_slow_probe.h" // Part 321

/// What a slow-tier reroute reads besides the net and the usage it works on.
struct SlowReroute {
  const RoutingGrid &g; ///< the grid (g)
  Prices &prices; ///< the prices
  const LayerPlan &lp; ///< lp: the layer plan
  const BoxGrowth &box; ///< how the search box grows
  AcceptMode accept; ///< whether every reroute is accepted (kept) or the worse ones reverted
  double epsilon; ///< the price step epsilon
  int round; ///< the round
  bool useMSMV, slowPieces; ///< whether to grow mazes (use MSMV), and whether to reroute pieces only
  SlowProbe *probe;         ///< Part 321: the probe, or null
};

/// Searches a new route for the whole net rn (slow search, whole net); the probe, when on, sees the old charges before and after.
inline void slowSearchWhole(const SlowReroute &s, Usage &u, SearchRegion &reg, RoutedNet &rn, const std::vector<ChargeRecord> &oldCharges) {
  if (s.probe) {
    s.probe->beforeSearch(oldCharges);
  }
  if (s.useMSMV) {
    routeNetSlowMSMV(s.g, s.prices, u, s.lp, reg, s.epsilon, rn);
  } else {
    routeNetSlow(s.g, s.prices, u, s.lp, reg, s.epsilon, rn);
  }
  if (s.probe) {
    s.probe->afterSearch(oldCharges);
  }
}

/// Puts back a net's old route (charges and segments) in place of its new one; the probe, when on, sees both.
inline void slowPutBack(const SlowReroute &s, Usage &u, RoutedNet &rn, const std::vector<ChargeRecord> &oldCharges,
                        const std::vector<Seg> &oldSegs) {
  if (s.probe) {
    s.probe->beforePutBack(u, rn);
  }
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(s.g, u, c);
  }
  rn.charges = oldCharges;
  rn.segs = oldSegs;
  for (const ChargeRecord &c : rn.charges) {
    addCharge2D(s.g, u, c);
  }
  if (s.probe) {
    s.probe->afterPutBack(u);
  }
}

/// Reroutes a net whole and counts the outcome in `o`, putting the old route back when the accept rule says so. With
/// mayGiveUp, a search that wanted out of its region stops here (false): the caller puts the net back.
template <class Out>
bool slowRerouteWhole(const SlowReroute &s, Usage &u, SearchRegion &reg, RoutedNet &rn, Out &o, bool mayGiveUp) {
  const std::vector<ChargeRecord> oldCharges = rn.charges;
  const std::vector<Seg> oldSegs = rn.segs;
  const long long localBefore = overflowOverUnion(s.g, u, oldCharges, oldCharges);
  slowSearchWhole(s, u, reg, rn, oldCharges);
  if (mayGiveUp && gSearchWantedOut) {
    return false;
  }
  const long long localAfter = overflowOverUnion(s.g, u, oldCharges, rn.charges);
  if (!revertReroute(s.accept, localBefore, localAfter)) {
    ++o.accepted;
    o.keptWorse += localAfter > localBefore;
    return true;
  }
  slowPutBack(s, u, rn, oldCharges, oldSegs);
  ++o.rejected;
  return true;
}

/// One slow-tier reroute of a net: piece by piece where that is on and the route is a tree, else whole; then its search
/// box grows if it is still overflowed.
template <class Out>
void slowRerouteNet(const SlowReroute &s, Usage &u, SearchRegion &reg, RoutedNet &rn, Out &o, bool mayGiveUp) {
  assignBoxMarginForSearch(s.box, s.round, rn);
  o.ran = true;
  o.margin = rn.boxMargin;
  PieceStats ps;
  ps.ok = false;
  if (s.slowPieces && s.useMSMV) {
    ps = rerouteNetPieces({s.g, u, s.prices, s.lp, reg}, rn, rn.boxMargin >= 1 ? rn.boxMargin : 6, s.accept, nullptr);
  }
  if (ps.ok) {
    o.accepted += ps.pieces - ps.reverted;
    o.rejected += ps.reverted;
  } else if (!slowRerouteWhole(s, u, reg, rn, o, mayGiveUp)) {
    return;
  }
  if (s.box.mode == BoxMode::PerNet) {
    growBoxMarginIfStillOverflowed(s.box, netOverflowed(s.g, u, rn), rn);
  }
}
