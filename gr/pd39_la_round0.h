// pd39_la_round0.h -- layer assignment's state (LayerNegotiation) and its round 0, the first assignment of every net, one struct since
// Part 293. Included once, by pd39_core20.h; not a standalone header: it uses the types the code before it declares.
#pragma once

/// The 2D segments of net i: as stored, or unpacked from the 16-bit form into a per-thread buffer (valid until the thread's next call).
static inline const std::vector<Seg> &negotiateViaAssignmentSegs2DOf(bool pack16, const std::vector<std::vector<Seg>> &segs2D,
                                                              const std::vector<std::vector<NegotiateViaAssignmentSeg16>> &segs2D16,
                                                              size_t i) {
  if (!pack16) {
    return segs2D[i];
  }
  static thread_local std::vector<Seg> unpacked; // pd37route: one per thread
  unpacked.clear();
  for (const NegotiateViaAssignmentSeg16 &q : segs2D16[i]) {
    unpacked.push_back({q.x1, q.y1, q.l1, q.x2, q.y2, q.l2});
  }
  return unpacked;
}

/// Part 132 (trace only): one net's times -- tree, dynamic program, commit -- written to `out` when it goes; off without one.
struct LaPhaseClock {
  using Clock = std::chrono::steady_clock; ///< the clock read (Clock)
  std::array<float, 3> *out;               ///< out: where the three times go, or null
  Clock::time_point start;                 ///< the start: when the net began
  Clock::time_point built;                 ///< when its tree was built
  Clock::time_point solved;                ///< solved: when the dynamic program ended

  /// Starts the clock.
  explicit LaPhaseClock(std::array<float, 3> *o) : out(o), start(out ? Clock::now() : Clock::time_point()), built(start), solved(start) {}
  LaPhaseClock(const LaPhaseClock &) = delete;
  LaPhaseClock &operator=(const LaPhaseClock &) = delete;
  /// Ends the phase clock: writes the times.
  ~LaPhaseClock() {
    if (out) {
      guardedFlush([this]() { record(); }, "a layer-assignment phase time");
    }
  }
  /// Marks the end of a phase.
  void mark(Clock::time_point &at) const {
    if (out) {
      at = Clock::now();
    }
  }
  /// Records the three times; a net without a tree DP counts all of it as commit.
  void record() {
    const Clock::time_point end = Clock::now();
    if (built == start) {
      built = solved = end;
    } else if (solved == start) {
      solved = end;
    }
    auto seconds = [](Clock::duration d) { return static_cast<float>(std::chrono::duration<double>(d).count()); };
    *out = {seconds(built - start), seconds(solved - built), seconds(end - solved)};
  }
};

/// What negotiateViaAssignment keeps: its settings, the usage and prices, and every net's tree, charge and 2D route.
struct LayerNegotiation {
  using PinRange = std::vector<std::pair<int, int>>; ///< per tree node: its pins' lowest and highest layer

  const RoutingGrid &g;           ///< the grid
  std::vector<RoutedNet> &nets;   ///< the nets
  const int maxRounds;            ///< rounds after round 0
  const double viaWeight;         ///< the via cost's factor
  const bool nthu;                ///< LaMode::kNthu
  const bool laPins;              ///< whether a node's stack must reach its pins' layers
  const bool laTrace;             ///< PD37ROUTE_BATCH_TRACE
  std::vector<PinRange> pinRange; ///< pin range per net, empty (not under kNthu)
  RealLayerPlan lp;               ///< lp: the layers of each direction
  RealUsage ru;                   ///< ru: wire usage per layer
  RealViaUsage rvu;               ///< rvu: via usage
  std::vector<int> viaCap;        ///< via capacity per layer pair
  ViaPrices vp;                   ///< vp: the via prices, the via history
  bool viaAware = true;           ///< NV2ROUTE_VIA_AWARE
  bool wireAware = true;          ///< NV2ROUTE_WIRE_AWARE
  const bool keepWireHist;        ///< whether wire history is kept
  WirePrices wireHist;            ///< wire history
  const std::vector<double> *wireHistH;   ///< the wire history's horizontal half, or null
  const std::vector<double> *wireHistV;   ///< the wire history's vertical half, or null
  std::vector<NetCharge> charges; ///< per net: what it charges
  std::vector<NetTree> trees;     ///< per net: its tree (not under kNthu, which rebuilds it)
  const bool pack16;              ///< pack routes: whether 2D routes fit the 16-bit form
  std::vector<std::vector<NegotiateViaAssignmentSeg16>> segs2D16; ///< segs per net: its 2D route, packed
  std::vector<std::vector<Seg>> segs2D;   ///< segs per net: its 2D route, when it does not fit
  std::vector<char> usesTreeDP;   ///< per net: whether the tree DP placed it
  std::atomic<long long> laFailTree{0};   ///< Part 213: trees that could not be built
  std::atomic<long long> laFailDp{0};     ///< Part 213: DP failures: built trees with no assignment
  std::mutex laFailMu;            ///< guards the names of the failed nets (la, fail): a mutex (mu)
  std::vector<std::string> laFailNames;   ///< names of the first few nets that failed
  std::vector<size_t> order;      ///< the nets in assignment order
  std::vector<std::array<float, 3>> laPhase; ///< per net: its phase times (trace only)

  /// Whether a 0 / 1 setting is on (`v` its text, null when unset: on).
  static bool isOn(const char *v) { return !v || std::string(v) != "0"; }

  /// Sets the layer negotiation up; no net is placed yet.
  LayerNegotiation(const RoutingGrid &grid, std::vector<RoutedNet> &allNets, int rounds, double viaFactor, bool nthuMode, bool pins,
                   bool trace)
      : g(grid), nets(allNets), maxRounds(rounds), viaWeight(viaFactor), nthu(nthuMode), laPins(pins), laTrace(trace),
        pinRange(nthu ? 0 : nets.size()), lp(g), ru(g), rvu(g), viaCap(viaCapacityPerLayerPair(g)), vp(g, !nthu),
        viaAware(isOn(settings::get("NV2ROUTE_VIA_AWARE"))), wireAware(isOn(settings::get("NV2ROUTE_WIRE_AWARE"))),
        keepWireHist(wireAware && maxRounds > 0), wireHist(g, keepWireHist), wireHistH(keepWireHist ? &wireHist.histH : nullptr),
        wireHistV(keepWireHist ? &wireHist.histV : nullptr), charges(nets.size()), trees(nthu ? 0 : nets.size()),
        pack16(g.nx <= 32767 && g.ny <= 32767 && g.nLayers <= 127), segs2D16(nthu && pack16 ? nets.size() : 0),
        segs2D(nthu && !pack16 ? nets.size() : 0), usesTreeDP(nets.size(), 0), order(nets.size()),
        laPhase(laTrace ? nets.size() : 0) {}

  /// The 2D segments of net i's route: as stored, or unpacked into a per-thread buffer (valid until the thread's next call).
  const std::vector<Seg> &segs2DOf(size_t i) const { return negotiateViaAssignmentSegs2DOf(pack16, segs2D, segs2D16, i); }

  /// Builds net i's tree from its 2D route, and its nodes' pin layers.
  bool buildTree(size_t i, NetTree &t, PinRange &pr) {
    auto route = [&](size_t k) -> const std::vector<Seg> & { return segs2DOf(k); };
    return negotiateViaAssignmentLambdaBuildLaTree(nets, laPins, route, i, t, pr);
  }

  /// Lists the nets in assignment order, keeping each one's 2D route.
  void orderNets() {
    auto keep = [&](size_t i) { negotiateViaAssignmentLambdaKeepSegs2D(nets, pack16, segs2D16, segs2D, i); };
    negotiateViaAssignmentPart4(nets, nthu, viaAware, keep, order);
  }

  /// Frees net i's 2D route (its own entry, so safe on any thread).
  void freeSegs2D(size_t i) {
    if (pack16) {
      std::vector<NegotiateViaAssignmentSeg16>().swap(segs2D16[i]);
    } else {
      std::vector<Seg>().swap(segs2D[i]);
    }
  }

  /// Part 213: notes a failure: counts a failed assignment (the tree build, or the DP on a built tree) and keeps the first few net names.
  void noteFailure(bool built, const RoutedNet &rn) {
    (built ? laFailDp : laFailTree).fetch_add(1, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lk(laFailMu);
    if (laFailNames.size() < 8) {
      laFailNames.push_back(rn.net->name + (built ? " (dp)" : " (tree)"));
    }
  }

  /// Places net i by the tree DP and charges it; false when its tree or the DP failed.
  bool assignByTree(size_t i, LaPhaseClock &phases) {
    static thread_local std::vector<int> edgeLayer; // pd37route: per-thread scratch, reused across nets
    static thread_local PinRange nodeStackRange, laPr;
    static thread_local NetTree laTree;
    RoutedNet &rn = nets[i];
    int rootLayer = 0;
    const bool built = nthu ? buildTree(i, laTree, laPr) : buildNetTree(rn.segs, trees[i]);
    if (nthu && maxRounds <= 0) {
      freeSegs2D(i); // pd37route (memory): without later rounds only the build just above reads it
    }
    NetTree &tree = nthu ? laTree : trees[i];
    const PinRange &pr = nthu ? laPr : pinRange[i];
    phases.mark(phases.built);
    TreeRowsScope treeRows(rn.net, tree, g.nLayers); // Part 227 (does nothing without PD39ROUTE_TIMING_TREE)
    const bool ok = built && layerAssignDP({g, ru, rvu, viaCap, lp, rn.net->minWidth, tree,
                                           viaWeight, &vp.hist, wireHistH, wireHistV, nthu, pr.empty() ? nullptr : &pr}, {edgeLayer, rootLayer, nodeStackRange});
    phases.mark(phases.solved);
    if (!ok) {
      noteFailure(built, rn);
      return false;
    }
    commitNetTree({g, ru, rvu}, rn.net->minWidth, tree, {edgeLayer, nodeStackRange}, rn, &charges[i]);
    stitchPinAccessForNetChargingVias(g, rvu, rn, &charges[i]);
    chargeViaDemand(g, ru, rn.segs, &charges[i]);
    return true;
  }

  /// Assigns a net greedily, segment by segment, each on its emptiest layer.
  void assignGreedily(RoutedNet &rn) {
    for (Seg &s : rn.segs) {
      assignSegmentLayer(g, ru, lp, rn.net->minWidth, s);
    }
    stitchViasForNet(rn);
  }

  /// Round 0 for net i: the tree DP, or the greedy path where it is off or fails. Greedy nets are never rerouted, so their charge
  /// (logged only for the via demand) is never undone.
  void assignRound0(size_t i) {
    NetClock netClock(nets[i].net, kNtLayer); // Part 131
    LayerBiasScope layerBias(nets[i].net);    // Part 133
    LaPhaseClock phases(laTrace ? &laPhase[i] : nullptr);
    RoutedNet &rn = nets[i];
    dropDegenerateSegs(rn);
    if (!viaAware) {
      assignGreedily(rn);
      stitchPinAccessForNet(rn);
      return;
    }
    if (assignByTree(i, phases)) {
      usesTreeDP[i] = 1;
      return;
    }
    assignGreedily(rn);
    stitchPinAccessForNetChargingVias(g, rvu, rn, &charges[i]);
    chargeViaDemand(g, ru, rn.segs, &charges[i]);
  }
};
