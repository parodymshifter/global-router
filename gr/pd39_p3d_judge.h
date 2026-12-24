// pd39_p3d_judge.h -- the 3D pattern reroute's comparison of a net's new route with its old one; split out of pd39_core19.h and
// pd39_core20.h in Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core19.h; not a standalone header.

#pragma once

/// Per tile step of a route: the A and B of its timing row (stepAB).
struct StepRows {
  const RoutedNet *rn = nullptr;       ///< the net (rn)
  const TimingTree::Entry *e = nullptr; ///< the net's timing entry (e)
  std::unordered_map<long long, std::pair<double, double>> ab = {}; ///< per step: its A and B (ab)
  std::unordered_map<long long, int> id = {}; ///< per tile: its node's number (id)
  std::vector<Point> at = {};          ///< per node: the tile it is at
  std::vector<std::vector<int>> nb = {}; ///< per node: its neighbours (nb)
  std::unordered_set<long long> seen = {}; ///< the steps seen already

  /// Starts on another net, keeping the storage.
  void start(const RoutedNet &net, const TimingTree::Entry &entry) {
    rn = &net;
    e = &entry;
    ab.clear();
    id.clear();
    at.clear();
    nb.clear();
    seen.clear();
  }
  /// A step's key.
  static long long stepKey(int x, int y, bool h) { return (key2(x, y) << 1) | (h ? 1 : 0); }
  /// The key of the step between nodes a and b.
  long long stepBetween(size_t a, size_t b) const {
    return stepKey(std::min(at[a].x, at[b].x), std::min(at[a].y, at[b].y), at[a].y == at[b].y);
  }

  /// The number of the node at (x, y), new if there is none.
  int node(int x, int y) {
    const auto ins = id.emplace(key2(x, y), static_cast<int>(at.size()));
    if (ins.second) {
      at.push_back({x, y});
      nb.emplace_back();
    }
    return ins.first->second;
  }

  /// Links the two ends of the step from (x, y), once whatever the layers it is on.
  void link(int x, int y, bool h) {
    if (seen.insert(stepKey(x, y, h)).second) {
      const int a = node(x, y), b = h ? node(x + 1, y) : node(x, y + 1);
      nb[static_cast<size_t>(a)].push_back(b);
      nb[static_cast<size_t>(b)].push_back(a);
    }
  }

  /// Builds the rows for a route's segments ss; false when the route cannot be judged step by step.
  bool build(const std::vector<Seg> &ss) {
    for (const Seg &sg : ss) {
      if (sg.l1 != sg.l2) {
        continue;
      }
      for (int x = std::min(sg.x1, sg.x2); sg.y1 == sg.y2 && x < std::max(sg.x1, sg.x2); ++x) {
        link(x, sg.y1, true);
      }
      for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
        link(sg.x1, y, false);
      }
    }
    const std::vector<Pin> &pns = rn->net->pins;
    const auto root = id.find(key2(pns[0].x, pns[0].y));
    std::vector<double> cap(at.size(), 0.0), crit(at.size(), 0.0);
    if (root == id.end() || !placeSinks(cap, crit)) {
      return false;
    }
    std::vector<int> order{root->second}, parent = parentsFrom(order);
    if (order.size() < at.size()) {
      return false; // wire not connected to the driver: judge with the net's row
    }
    setRows(order, parent, cap, crit);
    return true;
  }

  /// Places the sinks' capacitance and criticality on their nodes; false when a sink is off the route.
  bool placeSinks(std::vector<double> &cap, std::vector<double> &crit) const {
    const std::vector<Pin> &pns = rn->net->pins;
    for (uint32_t q = e->s0; q < e->s1; ++q) {
      const TimingTree::Sink &sk = gTimingTree.sinks[q];
      if (static_cast<size_t>(sk.pin) >= pns.size()) {
        return false;
      }
      const auto jt = id.find(key2(pns[static_cast<size_t>(sk.pin)].x, pns[static_cast<size_t>(sk.pin)].y));
      if (jt == id.end()) {
        return false;
      }
      cap[static_cast<size_t>(jt->second)] += sk.cap;
      crit[static_cast<size_t>(jt->second)] += sk.crit;
    }
    return true;
  }

  /// Every node's parent, breadth first from the root in `order`, which gets every node reached.
  std::vector<int> parentsFrom(std::vector<int> &order) const {
    std::vector<int> parent(at.size(), -2);
    parent[static_cast<size_t>(order[0])] = -1;
    for (size_t q = 0; q < order.size(); ++q) {
      for (int v : nb[static_cast<size_t>(order[q])]) {
        if (parent[static_cast<size_t>(v)] == -2) {
          parent[static_cast<size_t>(v)] = order[q];
          order.push_back(v);
        }
      }
    }
    return parent;
  }

  /// Sets every step's row. A cycle's closing step is not a tree edge: it is weighed like the tree step into its far end.
  void setRows(const std::vector<int> &order, const std::vector<int> &parent, const std::vector<double> &cap,
               const std::vector<double> &crit) {
    const std::vector<int> len(at.size(), 1);
    std::vector<double> A, B;
    gTimingTree.nodeAB(*e, {order, parent, len, cap, crit}, A, B);
    for (size_t q = 1; q < order.size(); ++q) {
      const size_t v = static_cast<size_t>(order[q]);
      ab[stepBetween(static_cast<size_t>(parent[v]), v)] = {A[v], B[v]};
    }
    for (size_t a = 0; a < at.size(); ++a) {
      for (int v : nb[a]) {
        const size_t b = static_cast<size_t>(v);
        ab.emplace(stepBetween(a, b), std::make_pair(A[b], B[b]));
      }
    }
  }

  /// The weight of a step whose row is `row`, on layer l; with the demand gate on and passed, the row's largest weight.
  double weight(const std::pair<double, double> &row, int l, long long demand, double capT) const {
    const TimingTree &tt = gTimingTree;
    if (!gTiming.gate || !(static_cast<double>(demand) > 2.0 * capT)) {
      return tt.rowAt(*e, row.first, row.second, static_cast<size_t>(l));
    }
    double mx = 0;
    for (size_t z = 0; z < tt.R.size(); ++z) {
      mx = std::max(mx, tt.rowAt(*e, row.first, row.second, z));
    }
    return mx;
  }
};

/// Judges a net's new route against its old one.
struct Pattern3DJudge {
  const Pattern3DState &s;       ///< the 3D state
  RoutedNet &rn;                 ///< the net (rn)
  NetCharge &charge;             ///< the net's charge
  const TimingTree::Entry *tte;  ///< the net's timing entry (tte), or null

  /// Charges the segments ss to the usage, and records it in c.
  void chargeSegs(const std::vector<Seg> &ss, NetCharge &c) const {
    for (const Seg &sg : ss) {
      if (sg.l1 == sg.l2) {
        chargeWire(sg, c);
        continue;
      }
      for (int l = std::min(sg.l1, sg.l2); l < std::max(sg.l1, sg.l2); ++l) {
        const size_t idx = viaIndex(s.g, sg.x1, sg.y1, l);
        s.rvu.usage[idx] += 1;
        c.rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
    }
    chargeViaDemand(s.g, s.ru, ss, &c);
  }

  /// Charges a wire segment sg.
  void chargeWire(const Seg &sg, NetCharge &c) const {
    const int am = rn.net->minWidth + s.g.minSpacing[sg.l1];
    if (sg.y1 == sg.y2) {
      for (int x = std::min(sg.x1, sg.x2); x < std::max(sg.x1, sg.x2); ++x) {
        const size_t idx = s.g.hIndex(x, sg.y1, sg.l1);
        s.ru.h[idx] += am;
        c.ruH.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(am)});
      }
      return;
    }
    for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
      const size_t idx = s.g.vIndex(sg.x1, y, sg.l1);
      s.ru.v[idx] += am;
      c.ruV.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(am)});
    }
  }

  /// The cost of a wire step from (x, y) on layer l: its length, weighed for a critical net as the program weighed it (Part 133;
  /// the usage here already holds the net being judged). `rows` holds the steps' own rows, or is null.
  double stepCost(const StepRows *rows, int x, int y, bool h, int l) const {
    if (!tLayerBias || mode2008()) {
      return wlEdge(h, x, y);
    }
    const size_t idx = h ? s.g.hIndex(x, y, l) : s.g.vIndex(x, y, l);
    const long long demand = h ? s.ru.h[idx] : s.ru.v[idx];
    const double capT = gScore.capOf(h, idx);
    if (rows) {
      const auto it = rows->ab.find(StepRows::stepKey(x, y, h));
      if (it != rows->ab.end()) {
        return (1.0 + rows->weight(it->second, l, demand, capT)) * wlEdge(h, x, y);
      }
    }
    return (1.0 + layerBiasAt(l, demand, capT)) * wlEdge(h, x, y);
  }

  /// The cost of the segments ss: wirelength and vias.
  double wlAndVias(const std::vector<Seg> &ss) const {
    static thread_local StepRows built;
    const StepRows *rows = nullptr;
    if (tte && tLayerBias && !mode2008()) {
      built.start(rn, *tte);
      rows = built.build(ss) ? &built : nullptr;
    }
    double t = 0;
    for (const Seg &sg : ss) {
      if (sg.l1 != sg.l2) {
        t += viaUnit() * std::abs(sg.l2 - sg.l1);
        continue;
      }
      for (int x = std::min(sg.x1, sg.x2); sg.y1 == sg.y2 && x < std::max(sg.x1, sg.x2); ++x) {
        t += stepCost(rows, x, sg.y1, true, sg.l1);
      }
      for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
        t += stepCost(rows, sg.x1, y, false, sg.l1);
      }
    }
    return t;
  }

  /// Applies the new route `segs` if its cost is lower than the old one's; returns the gain, or 0 with the old route back in place.
  double commit(std::vector<Seg> segs) {
    NetCharge fresh;
    auto local = [&]() { return mode2008() ? localOverflow2008(s.g, s.ru, charge, fresh) : localScore(s.g, s.ru, charge, fresh); };
    chargeSegs(segs, fresh);
    const double sNew = local() + wlAndVias(segs);
    undoCharge(s.ru, s.rvu, fresh);
    applyCharge(s.ru, s.rvu, charge);
    const double sOld = local() + wlAndVias(rn.segs);
    if (!(sNew < sOld - 1e-9)) {
      return 0;
    }
    undoCharge(s.ru, s.rvu, charge);
    applyCharge(s.ru, s.rvu, fresh);
    charge = std::move(fresh);
    rn.segs = std::move(segs);
    return sOld - sNew;
  }
};
