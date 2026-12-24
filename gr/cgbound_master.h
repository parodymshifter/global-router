// cgbound_master.h -- column generation: the fractional min-overflow routing and its certified lower bound
// Part of cgbound.cpp (Part 286: the file was split so no file or function exceeds Teamscale's size limits); included
// once, inside cgbound.cpp, after its standard-library includes.

#pragma once

namespace {

/// The column generation's settings.
struct Settings {
  int rounds = 200; ///< the most rounds
  double timeLimit = 36000; ///< time limit, seconds
  int exact = 7; ///< exact: the most terminals for which a tree is found exactly
  int threads = 8; ///< worker threads
  bool bigDual = false; ///< Part 304, --big dual: nets above exact by free groups and dual ascent, not a subset of their pins
  bool trace = true; ///< whether to write a trace line per round
  double gapTol = 0.5; ///< stop once the certificate is this close to the fractional routing
  bool ipm = true; ///< ipm: interior point without crossover: central duals, which stabilize column generation
  /// Part 224 (stabilized column generation, both off by default):
  /// smooth (Wentges): price at A * l_best + (1 - A) * l_master, l_best the lengths of the best bound so far; a
  /// smoothed round that finds no cheaper tree is priced again at the master's own lengths (a mispricing), so the
  /// stopping rule is unchanged. The bound is valid at any lengths, so this changes only how fast it rises.
  double smooth = 0;
  /// age N: a tree whose weight stayed below 1e-5 in N consecutive master solves leaves the master (a net's
  /// heaviest tree never does); pricing can bring it back. Keeps the master -- and each solve -- small. 0 = off;
  /// 1 and 2 are refused (they cycle).
  int age = 0;
};

/// The result of the bound.
struct Result {
  double lower = 0;    ///< best certified lower bound
  double master = kInf; ///< last master value (fractional routing overflow)
  int rounds = 0; ///< rounds run
  bool converged = false; ///< converged: no cheaper column for any net
  bool allExact = false;  ///< every net priced exactly (then lower == master at convergence)
  std::vector<std::vector<int>> heaviest; ///< per net, the edges of its heaviest column in the last solved master
  std::vector<std::vector<std::vector<int>>> trees; ///< Part 233: per net, its trees above 1e-6 in the last solved master
  std::vector<std::vector<double>> weight;          ///< Part 233: and their weights
  std::vector<std::vector<std::vector<int>>> pool;  ///< Part 233: the pool: per net, every tree in the last solved master (--mip)
  long long aged = 0;      ///< Part 224: trees removed by --age
  int mispriced = 0;       ///< Part 224: smoothed rounds re-priced at the master's lengths
};

// Runs work on n threads at once and waits for them all.
template <class F>
void runThreads(int n, F work) {
  std::vector<std::thread> th;
  for (int i = 0; i < n; ++i) {
    th.emplace_back(work);
  }
  for (auto &t : th) {
    t.join();
  }
}

/// Column generation for the fractional min-overflow Steiner packing: the master LP over generated trees (HiGHS, in
/// memory) and the pricing of new trees at its edge duals, one net at a time (exact Steiner for small nets).
class ColumnGen {
 public:
  /// A column generation (ColumnGen) over graph G and its nets.
  ColumnGen(const Graph &G, const std::vector<NetTerms> &nets, const Settings &st);
  /// Runs it, starting from the seed trees if given.
  Result run(const std::vector<std::vector<int>> *seed);

 private:
  void ensureRow(int e);
  void addColumn(size_t k, const std::vector<int> &tree);
  void addInitialColumns(const std::vector<std::vector<int>> *seed);
  bool solveMaster();
  size_t heaviest(const HighsSolution &sol, size_t k) const;
  void recordSolution(const HighsSolution &sol);
  size_t ageColumns(const HighsSolution &sol);
  void compactColumns(const std::vector<HighsInt> &mask);
  double cheapestColumn(size_t k, const std::vector<double> &L) const;
  void priceNet(size_t k, const std::vector<double> &L, Scratch &s, Graph &vb, std::vector<int> &tree,
                std::vector<double> &slack);
  double price(const std::vector<double> &L);
  void keepBest(double b, const std::vector<double> &L);
  bool improvesAtMaster() const;
  size_t priceRound(double &bound, bool &atMaster);
  /// The number of nets for which pricing found a better tree.
  size_t countBetter() const;
  /// Makes a column of every better tree; the number added.
  size_t addBetterColumns();
  /// Takes the edge duals of a master solution as the lengths.
  void takeLengths(const HighsSolution &sol);
  size_t treeColumns() const;
  void logRound(int r, const std::string &status, long long ipmIters, double bound, size_t added, size_t agedNow,
                bool atMaster, double secs) const;

  std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
  const Graph &G;
  const std::vector<NetTerms> &nets;
  const Settings &st;
  const size_t E, K;
  Result res;
  Highs h;
  std::vector<int> edgeRow;
  int nRows = 0, nCols = 0;
  std::vector<std::vector<std::vector<int>>> cols; // net -> its columns (cols), each as its edges
  std::vector<std::vector<int>> colIndex;          // net -> the HiGHS index of each of its columns
  std::vector<std::vector<int>> colAge;            // Part 224: net -> the age of each of its columns, in rounds at zero weight
  std::vector<double> len, lenEps, lenSm, lenBest; // len: the lengths; lenBest: Part 224, --smooth's stability centre
  std::vector<double> lb;
  std::vector<std::vector<int>> cand;
  std::vector<char> better;
  double bigSlack = 0; // Part 224: the slack of big nets: sum over nets above --exact of demand x (heuristic tree - subset bound) at L
};

// Sets up column generation's master LP: one convexity row per net, solver options.
ColumnGen::ColumnGen(const Graph &G, const std::vector<NetTerms> &nets, const Settings &st)
    : G(G), nets(nets), st(st), E(G.edges.size()), K(nets.size()), edgeRow(E, -1), cols(K), colIndex(K), colAge(K),
      len(E), lenEps(E), lenSm(E), lb(K), cand(K), better(K) {
  res.allExact = std::all_of(nets.begin(), nets.end(),
                             [&](const NetTerms &n) { return static_cast<int>(n.terms.size()) <= st.exact; });
  h.setOptionValue("output_flag", false);
  if (st.ipm) {
    h.setOptionValue("solver", "ipm");
    h.setOptionValue("run_crossover", "off");
  } else {
    h.setOptionValue("threads", 1);
  }
  for (size_t k = 0; k < K; ++k) { // convexity rows
    h.addRow(1.0, 1.0, 0, nullptr, nullptr);
    ++nRows;
  }
  res.heaviest.assign(K, {});
  res.trees.assign(K, {});
  res.weight.assign(K, {});
  res.pool.assign(K, {});
}

// The capacity row of edge e (with its overflow column o_e), made when the first tree uses the edge.
void ColumnGen::ensureRow(int e) {
  if (edgeRow[e] >= 0) {
    return;
  }
  h.addCol(1.0, 0.0, kHighsInf, 0, nullptr, nullptr); // o_e
  HighsInt oc = nCols++;
  double m1 = -1.0;
  h.addRow(-kHighsInf, G.edges[e].cap, 1, &oc, &m1);
  edgeRow[e] = nRows++;
}

// Adds net k's tree as a column of the master.
void ColumnGen::addColumn(size_t k, const std::vector<int> &tree) {
  for (int e : tree) {
    ensureRow(e);
  }
  std::vector<HighsInt> idx{static_cast<HighsInt>(k)};
  std::vector<double> val{1.0};
  for (int e : tree) {
    idx.push_back(edgeRow[e]);
    val.push_back(nets[k].demand);
  }
  h.addCol(0.0, 0.0, kHighsInf, static_cast<HighsInt>(idx.size()), idx.data(), val.data());
  colIndex[k].push_back(nCols);
  colAge[k].push_back(0);
  ++nCols;
  cols[k].push_back(tree);
}

// The first columns: shortest-path trees under unit lengths, then the seed's trees where they differ.
void ColumnGen::addInitialColumns(const std::vector<std::vector<int>> *seed) {
  std::vector<double> unit(E, 1.0);
  std::vector<std::vector<int>> init(K);
  std::atomic<size_t> next{0};
  runThreads(st.threads, [&]() {
    Scratch s;
    Graph vb;
    for (size_t k; (k = next++) < K;) {
      shortestPathTree(viewOf(G, nets[k], vb), unit, nets[k].terms, s, init[k]);
    }
  });
  for (size_t k = 0; k < K; ++k) {
    addColumn(k, init[k]);
  }
  if (seed) {
    for (size_t k = 0; k < K; ++k) {
      if (!(*seed)[k].empty() && (*seed)[k] != init[k]) {
        addColumn(k, (*seed)[k]);
      }
    }
  }
}

// Solves the master; false (after a message) when it is not solved to optimality.
bool ColumnGen::solveMaster() {
  h.run();
  if (st.ipm && h.getModelStatus() != HighsModelStatus::kOptimal) {
    // Interior point stopped short (newblue3 round 2: status Unknown, a wrong objective): re-solve this round
    // with simplex, then go back to interior point.
    h.setOptionValue("solver", "simplex");
    h.run();
    h.setOptionValue("solver", "ipm");
  }
  if (h.getModelStatus() != HighsModelStatus::kOptimal) {
    std::cerr << "master LP not solved (status " << static_cast<int>(h.getModelStatus()) << "); stopping\n";
    return false;
  }
  return true;
}

// The position of net k's heaviest column in the solution.
size_t ColumnGen::heaviest(const HighsSolution &sol, size_t k) const {
  size_t bj = 0;
  for (size_t j = 1; j < colIndex[k].size(); ++j) {
    if (sol.col_value[colIndex[k][j]] > sol.col_value[colIndex[k][bj]]) {
      bj = j;
    }
  }
  return bj;
}

// Records the solution: per net, its heaviest column (--export), its whole pool (--mip all) and its trees above 1e-6 with their weights
// (the mix, for --sample) from the last solved master.
void ColumnGen::recordSolution(const HighsSolution &sol) {
  for (size_t k = 0; k < K; ++k) {
    res.heaviest[k] = cols[k][heaviest(sol, k)];
    res.pool[k] = cols[k];
    res.trees[k].clear();
    res.weight[k].clear();
    for (size_t j = 0; j < colIndex[k].size(); ++j) {
      if (sol.col_value[colIndex[k][j]] > 1e-6) {
        res.trees[k].push_back(cols[k][j]);
        res.weight[k].push_back(sol.col_value[colIndex[k][j]]);
      }
    }
  }
}

// Drops the columns marked in mask (HiGHS has renumbered them: mask holds each one's new index, -1 if deleted) from
// the per-net bookkeeping.
void ColumnGen::compactColumns(const std::vector<HighsInt> &mask) {
  for (size_t k = 0; k < K; ++k) {
    size_t w = 0;
    for (size_t j = 0; j < colIndex[k].size(); ++j) {
      HighsInt ni = mask[colIndex[k][j]];
      if (ni < 0) {
        continue;
      }
      colIndex[k][w] = static_cast<int>(ni);
      colAge[k][w] = colAge[k][j];
      if (w != j) {
        cols[k][w] = std::move(cols[k][j]);
      }
      ++w;
    }
    colIndex[k].resize(w);
    colAge[k].resize(w);
    cols[k].resize(w);
  }
}

// Part 224, --age: counts each tree's rounds at (near) zero weight and drops the old ones (never a net's heaviest).
// Returns how many left the master.
size_t ColumnGen::ageColumns(const HighsSolution &sol) {
  size_t agedNow = 0;
  std::vector<HighsInt> mask(static_cast<size_t>(nCols), 0);
  for (size_t k = 0; k < K; ++k) {
    size_t bj = heaviest(sol, k);
    for (size_t j = 0; j < colIndex[k].size(); ++j) {
      colAge[k][j] = sol.col_value[colIndex[k][j]] < 1e-5 ? colAge[k][j] + 1 : 0;
      if (j != bj && colAge[k][j] >= st.age) {
        mask[colIndex[k][j]] = 1;
        ++agedNow;
      }
    }
  }
  if (agedNow > 0) {
    h.deleteCols(mask.data()); // on return mask holds each column's new index, -1 if deleted
    compactColumns(mask);
    nCols -= static_cast<int>(agedNow);
    res.aged += static_cast<long long>(agedNow);
  }
  return agedNow;
}

// The cost under L of net k's cheapest column.
double ColumnGen::cheapestColumn(size_t k, const std::vector<double> &L) const {
  double cheapest = kInf;
  for (const auto &c : cols[k]) {
    cheapest = std::min(cheapest, treeCost(c, L));
  }
  return cheapest;
}

// Prices net k at lengths L (lenEps): its lower bound lb[k] (exact Steiner, or of a subset of its pin nodes), its
// cheapest new tree (cand[k], better[k] when below its columns) and, above --exact, the heuristic's slack.
void ColumnGen::priceNet(size_t k, const std::vector<double> &L, Scratch &s, Graph &vb, std::vector<int> &tree,
                         std::vector<double> &slack) {
  const std::vector<int> &T = nets[k].terms;
  const Graph &V = viewOf(G, nets[k], vb);
  double cost;
  if (static_cast<int>(T.size()) <= st.exact) {
    double v = dreyfusWagner(V, lenEps, T, s, &tree);
    lb[k] = std::max(0.0, v - kEps * V.nNodes);
    cost = treeCost(tree, L);
  } else if (st.bigDual) {
    lb[k] = boundLargeNet(V, lenEps, T, st.exact, s, tree);
    cost = treeCost(tree, L);
    slack[k] = std::max(0.0, cost - lb[k]);
  } else {
    std::vector<int> sub = spreadSubset(V, T, st.exact);
    double v = dreyfusWagner(V, lenEps, sub, s, nullptr);
    lb[k] = std::max(0.0, v - kEps * V.nNodes);
    shortestPathTree(V, lenEps, T, s, tree);
    cost = treeCost(tree, L);
    slack[k] = std::max(0.0, cost - lb[k]);
  }
  better[k] = cost < cheapestColumn(k, L) - 1e-9;
  if (better[k]) {
    cand[k] = tree;
  }
}

// Pricing at lengths L: exact (or subset) Steiner bound per net, the cheapest new tree, the bound at L.
double ColumnGen::price(const std::vector<double> &L) {
  for (size_t e = 0; e < E; ++e) {
    lenEps[e] = L[e] + kEps;
  }
  std::vector<double> slack(K, 0.0);
  std::atomic<size_t> next{0};
  runThreads(st.threads, [&]() {
    Scratch s;
    Graph vb;
    std::vector<int> tree;
    for (size_t k; (k = next++) < K;) {
      priceNet(k, L, s, vb, tree, slack);
    }
  });
  double b = 0;
  bigSlack = 0;
  for (size_t k = 0; k < K; ++k) {
    b += nets[k].demand * lb[k];
    bigSlack += nets[k].demand * slack[k];
  }
  for (size_t e = 0; e < E; ++e) {
    b -= G.edges[e].cap * L[e];
  }
  return b;
}

// Records bound b (at lengths L) when it is the best so far; --smooth centres its stabilization there.
void ColumnGen::keepBest(double b, const std::vector<double> &L) {
  if (b > res.lower || lenBest.empty()) {
    if (b > res.lower) {
      res.lower = b;
    }
    if (st.smooth > 0) {
      lenBest = L;
    }
  }
}

// Wentges' mispricing test (the push reviewer, 2026-11-29): a smoothed round counts only if one of its trees is
// also cheaper than its net's columns at the master's own lengths -- such a tree is an improving column for the
// master. Trees cheaper only at the smoothed lengths cannot move the master, and adding them round after round
// would spend rounds without progress.
bool ColumnGen::improvesAtMaster() const {
  for (size_t k = 0; k < K; ++k) {
    if (better[k] && treeCost(cand[k], len) < cheapestColumn(k, len) - 1e-9) {
      return true;
    }
  }
  return false;
}

size_t ColumnGen::countBetter() const {
  size_t n = 0;
  for (size_t k = 0; k < K; ++k) {
    n += better[k] != 0;
  }
  return n;
}

size_t ColumnGen::addBetterColumns() {
  size_t added = 0;
  for (size_t k = 0; k < K; ++k) {
    if (better[k]) {
      addColumn(k, cand[k]);
      ++added;
    }
  }
  return added;
}

void ColumnGen::takeLengths(const HighsSolution &sol) {
  for (size_t e = 0; e < E; ++e) {
    len[e] = edgeRow[e] >= 0 ? std::min(1.0, std::max(0.0, -sol.row_dual[edgeRow[e]])) : 0.0;
  }
}

// One round of pricing: at the master's lengths (or smoothed ones, re-priced at the master's when the smoothed round
// found no improving tree), then the cheaper trees become columns. Returns the number added; bound is the bound at
// the lengths finally used, atMaster says they were the master's own.
size_t ColumnGen::priceRound(double &bound, bool &atMaster) {
  bigSlack = 0;
  const bool smoothed = st.smooth > 0 && !lenBest.empty();
  const std::vector<double> *at = &len;
  if (smoothed) {
    for (size_t e = 0; e < E; ++e) {
      lenSm[e] = st.smooth * lenBest[e] + (1 - st.smooth) * len[e];
    }
    at = &lenSm;
  }
  bound = price(*at);
  keepBest(bound, *at);
  const bool improving = smoothed && countBetter() > 0 && improvesAtMaster();
  if (smoothed && !improving) { // mispricing: no improving tree at the smoothed lengths -- price at the master's own
    ++res.mispriced;
    bound = price(len);
    keepBest(bound, len);
    at = &len;
  }
  atMaster = at == &len;
  return addBetterColumns();
}

// The number of trees in the master.
size_t ColumnGen::treeColumns() const {
  size_t n = 0;
  for (const auto &c : colIndex) {
    n += c.size();
  }
  return n;
}

// The trace line of round r.
void ColumnGen::logRound(int r, const std::string &status, long long ipmIters, double bound, size_t added,
                         size_t agedNow, bool atMaster, double secs) const {
  std::cerr << "round " << r << " [" << status << ", " << ipmIters << " ipm iterations]: master (fractional routing) "
            << res.master << ", bound at these lengths " << bound << " (best " << res.lower << "), " << added
            << " new trees, " << nRows - K << " edge rows, " << secs << " s"
            << (st.smooth > 0 ? (atMaster ? ", priced at the master's lengths" : ", priced at smoothed lengths") : "")
            << (st.age > 0 ? ", " + std::to_string(agedNow) + " trees aged out, " + std::to_string(treeColumns()) +
                                 " trees in the master"
                           : "")
            << ", large-net slack " << bigSlack << "\n";
}

// Runs the rounds: solve the master, take its edge duals as lengths, price, add the cheaper trees; stops when no net
// has a cheaper tree, the certificate is within half a unit of the fractional routing, or time is up.
Result ColumnGen::run(const std::vector<std::vector<int>> *seed) {
  addInitialColumns(seed);
  for (int r = 0; r < st.rounds; ++r) {
    if (!solveMaster()) {
      break;
    }
    const HighsSolution &sol = h.getSolution();
    res.master = h.getInfo().objective_function_value;
    recordSolution(sol);
    const std::string status = h.modelStatusToString(h.getModelStatus());
    const long long ipmIters = h.getInfo().ipm_iteration_count;
    takeLengths(sol);
    const size_t agedNow = st.age > 0 ? ageColumns(sol) : 0;
    double bound = 0;
    bool atMaster = false;
    const size_t added = priceRound(bound, atMaster);
    res.rounds = r + 1;
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (st.trace) {
      logRound(r, status, ipmIters, bound, added, agedNow, atMaster, secs);
    }
    // Converged: no cheaper column anywhere, or the certificate within half a unit of the fractional routing
    // (overflow comes in whole units, so the remaining gap cannot hide one).
    if (added == 0 || res.master - res.lower < st.gapTol) {
      res.converged = true;
      break;
    }
    if (secs > st.timeLimit) {
      break;
    }
  }
  return std::move(res);
}

// Solves for the fractional min-overflow routing of the nets on the region graph and the best certified lower bound.
Result solve(const Graph &G, const std::vector<NetTerms> &nets, const Settings &st,
             const std::vector<std::vector<int>> *seed = nullptr) {
  ColumnGen cg(G, nets, st);
  return cg.run(seed);
}

} // namespace
