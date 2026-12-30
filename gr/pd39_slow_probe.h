// pd39_slow_probe.h -- Part 321: what the slow tier's probe (PD39ROUTE_SLOW_PROBE) does and counts. Included once, by
// pd39_slow_reroute.h; not a standalone header. It works on the net-by-net slow tier with whole-net reroutes only.
#pragma once

/// A round's counts of the reroutes put back.
struct SlowProbeCounts {
  long long undone = 0;   ///< reroutes undone (put back)
  long long repeated = 0; ///< repeated ones among them: those whose very route had been put back for the net before
  long long fresh = 0;    ///< fresh overflow they would have added: on edges that were not over capacity
  long long deeper = 0;   ///< deeper overflow they would have added: on edges already over it
};

/// The probe as it runs through the slow tier.
struct SlowProbe {
  const RoutingGrid &g;                    ///< the grid
  Prices &prices;                          ///< the prices
  std::unique_ptr<Usage> roundStart = {};  ///< the usage at the round's start (stale)
  std::vector<PriceWas> journal = {};      ///< the journal (forget): the prices the current reroute raised
  std::unordered_set<uint64_t> seen = {};  ///< the routes seen (put back) so far, as hashes of net and route
  std::vector<std::pair<EdgeRef, int>> over = {}; ///< the current reroute's edges over capacity, and by how much
  SlowProbeCounts counts = {};             ///< the round's counts

  /// The start of the tier (start): reads the history it is given and sets the price jump.
  void start() {
    prices.capJump = gSlowProbe.jump;
    if (!gSlowProbe.histIn.empty()) {
      readHistory(gSlowProbe.histIn);
    }
  }

  /// The finish of the tier: writes the history it is asked for and takes the price jump off again.
  void finish() {
    prices.capJump = 0;
    if (!gSlowProbe.histOut.empty()) {
      writeHistory(gSlowProbe.histOut);
    }
  }

  /// Starts a round on usage u.
  void startRound(const Usage &u) {
    counts = {};
    if (gSlowProbe.stale) {
      roundStart = std::make_unique<Usage>(u);
    }
  }

  /// Advances (advance) the history and the round count at a round's end; with `freeze` the history stays as it was.
  void advance(const Usage &u) {
    if (!gSlowProbe.freeze) {
      advancePresentDemand(prices, u);
      return;
    }
    const std::vector<int> h = prices.pdHistH, v = prices.pdHistV;
    advancePresentDemand(prices, u);
    prices.pdHistH = h;
    prices.pdHistV = v;
  }

  /// Before a net's search: its old route leaves the stale usage too, and the journal starts.
  void beforeSearch(const std::vector<ChargeRecord> &old) {
    if (gSlowProbe.stale) {
      for (const ChargeRecord &c : old) {
        undoCharge(g, *roundStart, c);
      }
      gLiveOverride = roundStart.get();
    }
    if (gSlowProbe.forget) {
      journal.clear();
      gPriceJournal = &journal;
    }
  }

  /// After the search: the stale usage is the round's start again.
  void afterSearch(const std::vector<ChargeRecord> &old) {
    gPriceJournal = nullptr;
    if (gSlowProbe.stale) {
      gLiveOverride = nullptr;
      for (const ChargeRecord &c : old) {
        addCharge2D(g, *roundStart, c);
      }
    }
  }

  /// A reroute is about to be put back; u still holds it.
  void beforePutBack(const Usage &u, const RoutedNet &rn) {
    ++counts.undone;
    counts.repeated += !seen.insert(routeHash(rn)).second;
    over.clear();
    for (const EdgeRef &e : chargedEdges(g, rn.charges, {})) {
      const int excess = excessOf(u, e);
      if (excess <= 0) {
        continue;
      }
      over.push_back({e, excess});
      if (gSlowProbe.mark) {
        int &hist = (e.first ? prices.pdHistH : prices.pdHistV)[e.second];
        hist = std::min(prices.pdIter, hist + 1); // keeps the price's rule that history never passes the round count
      }
    }
  }

  /// The reroute was put back; u holds the old route again.
  void afterPutBack(const Usage &u) {
    for (const auto &[e, excess] : over) {
      const int was = excessOf(u, e);
      if (excess > was) {
        (was <= 0 ? counts.fresh : counts.deeper) += excess - std::max(0, was);
      }
    }
    for (; !journal.empty(); journal.pop_back()) { // newest first, so an edge raised twice ends at its first price
      const PriceWas &p = journal.back();
      (p.horizontal ? prices.h : prices.v)[p.edge] = p.price;
    }
  }

  /// Prints (print) the round's trace line.
  void print(int round) const {
    std::cerr << "slow probe round " << round << ": put back " << counts.undone << ", the same route as before " << counts.repeated
              << ", overflow avoided on edges with room " << counts.fresh << ", on edges already over " << counts.deeper << "\n";
  }

  /// The excess of an edge: its use less its capacity.
  static int excessOf(const Usage &u, const EdgeRef &e) {
    return e.first ? u.h[e.second] - u.capH[e.second] : u.v[e.second] - u.capV[e.second];
  }

  /// A hash of a net and its route (FNV-1a over the charge records).
  static uint64_t routeHash(const RoutedNet &rn) {
    uint64_t x = 1469598103934665603ULL ^ reinterpret_cast<uintptr_t>(rn.net);
    for (const ChargeRecord &c : rn.charges) {
      for (const int v : {static_cast<int>(c.horizontal), static_cast<int>(c.cross), static_cast<int>(c.a), static_cast<int>(c.b)}) {
        x = (x ^ static_cast<uint64_t>(v)) * 1099511628211ULL;
      }
    }
    return x;
  }

  /// Writes the round count and every edge's history.
  void writeHistory(const std::string &path) const {
    std::ofstream out(path);
    out << prices.pdIter << " " << prices.pdHistH.size() << " " << prices.pdHistV.size() << "\n";
    for (const std::vector<int> *hist : {&prices.pdHistH, &prices.pdHistV}) {
      for (const int x : *hist) {
        out << x << "\n";
      }
    }
    if (!out.flush()) {
      fail("PD39ROUTE_SLOW_PROBE: cannot write " + path);
    }
  }

  /// Reads what writeHistory wrote; stops on a file for another grid or with a value out of range.
  void readHistory(const std::string &path) {
    std::ifstream in(path);
    int iter = 0;
    size_t nh = 0, nv = 0;
    if (!(in >> iter >> nh >> nv) || iter < 1 || nh != prices.pdHistH.size() || nv != prices.pdHistV.size()) {
      fail("PD39ROUTE_SLOW_PROBE: " + path + " does not hold this grid's history");
    }
    for (std::vector<int> *hist : {&prices.pdHistH, &prices.pdHistV}) {
      for (int &x : *hist) {
        if (!(in >> x) || x < 1 || x > iter) {
          fail("PD39ROUTE_SLOW_PROBE: bad history value in " + path);
        }
      }
    }
    prices.pdIter = iter;
    prices.pdFactor = pdFactorForIter(iter);
  }
};
