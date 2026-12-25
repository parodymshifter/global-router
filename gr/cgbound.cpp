// cgbound.cpp -- a certified lower bound on total overflow around a hotspot, from the exact fractional relaxation.
//
// Not a router: an analysis tool (HISTORY_COST_SWEEP.md Part 213) that answers "how much of this overflow is
// forced?" more tightly than gr/cutbound.cpp (the cut condition) and gr/lpbound.cpp (the same duality bound as
// here, but at Frank-Wolfe lengths and with MST/2 Steiner bounds -- too weak to certify anything on newblue1,
// Part 65).
//
// The bound (weak LP duality for fractional min-overflow Steiner packing, as in lpbound.cpp): for ANY edge lengths
// 0 <= l_e <= 1,
//
//     total overflow >= sum_k d_k * T_k(l) - sum_e c_e * l_e,
//
// with d_k net k's demand per edge (minimum width + spacing), c_e the 2D capacity (summed over layers) and T_k(l) a
// lower bound on the cost under l of any Steiner tree joining net k's pins. Region tiles are kept, every tile
// outside merges into one node O reachable at zero cost (so the bound holds for the whole chip: a real routing
// projects onto a connected subgraph of this graph, with no more usage on any kept edge). Real (3D) overflow >= 2D
// overflow >= this. Nets above 1000 pins are left out (ISPD 2008 exempts them; dropping nets only lowers the bound).
//
// What is new here:
//   * the lengths are the optimal duals of the fractional problem itself, solved exactly by column generation: a
//     master LP (HiGHS, in memory) over generated trees per net -- min sum_e o_e, sum_j lambda_kj = 1 per net,
//     sum_kj d_k [e in S_kj] lambda_kj - o_e <= c_e per edge -- whose capacity-row duals give l, and whose value is
//     the overflow of a genuine fractional routing (an upper bound on the relaxed optimum);
//   * T_k is an exact Steiner tree (Dreyfus-Wagner, on the region graph) for nets with up to --exact pin nodes, the
//     same tree is the priced column, so pricing is exact for those nets; for larger nets T_k is the exact Steiner
//     tree of a subset of --exact of their pin nodes (still a valid lower bound: a tree joining all pins joins the
//     subset) and the column is the shortest-path heuristic tree.
// When no net has a cheaper tree than its columns and every net is priced exactly, the bound equals the master
// value: the fractional optimum, certified.
//
// Dependency: the HiGHS C++ library (MIT licence; Homebrew `highs`, /opt/homebrew), allowed by CLAUDE.md's
// conventions for tools that need it -- this file only; no router links it. Build (one command):
//   g++ -std=c++17 -O2 -Wall -Wextra -pthread -isystem /opt/homebrew/include/highs -o cgbound cgbound.cpp
//       -L/opt/homebrew/lib -lhighs -Wl,-rpath,/opt/homebrew/lib
//
// Usage: cgbound <benchmark.gr> <x0> <y0> <x1> <y1> [--rounds N] [--time S] [--exact K] [--threads T]
//                [--big subset|dual] [--solver ipm|simplex] [--seed ROUTE] [--export FILE] [--smooth A] [--age N]
//                [--sample N --sample-out PREFIX] [--repair-passes P] [--fix-outside 0|1]
//                [--mip SECONDS [--mip-pool mix|all]] [--lns SECONDS [--lns-nets N] [--lns-piece-time S]]
//                (Part 233, the piecewise exact choice: --lns frees N nets at a time around an over-capacity edge and
//                 chooses their trees exactly, every other net fixed, keeping only pieces that gain; after --mip if
//                 both are given; the answer also goes to PREFIX.mip);
//                (Part 233, idea #7's exact choice: --mip chooses one tree per net exactly among the mix's trees (or
//                 with --mip-pool all, every tree in the last master) and every start's repaired tree, by HiGHS
//                 branch and bound from the best start, then repairs once more; PREFIX.mip, log PREFIX.mip.log);
//                (Part 233, idea #7: after the last master, N trees-per-net samples drawn by weight plus each net's
//                 heaviest tree, each repaired by best-response descent, against the seed's own trees repaired the
//                 same way; PREFIX.sample = the best rounded start, PREFIX.base = the repaired seed);
//                (Part 224, stabilized column generation, both off by default: --smooth A prices at
//                 A x the best-bound lengths + (1 - A) x the master's, Wentges smoothing, re-pricing at the master's
//                 lengths when that finds nothing; --age N drops trees unused in N consecutive master solves);
//                (--export: each net's heaviest tree in the last master, for gr/cg_merge.py;
//                 --seed: start the master from a route file's trees;
//                ipm, the default: interior point without crossover -- each master solve
//                from scratch, but central duals; simplex warm-starts but its vertex duals swing, and on newblue7
//                its fourth solve took 38 minutes)
//        cgbound --selftest

#include "gr_io.h"
#include "region_graph.h"

#include "Highs.h"

#include <algorithm>
#include <cerrno>
#include <array>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <mutex>
#include <queue>
#include <random>
#include <string>
#include <cstdio>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <vector>

using gr_io::Design;
using gr_io::Net;
using gr_io::Pin;
using gr_io::RoutingGrid;
using gr_io::readGr;

#include "cgbound_graph.h"
#include "cgbound_dual.h"
#include "cgbound_master.h"
#include "cgbound_choose.h"
#include "cgbound_selftest.h"

// Part 225 (the push reviewer): options are numbers in full -- '0,7' or 'abc' is an error, not a silent 0.
bool parseInt(const char *s, int &out) {
  char *end = nullptr;
  errno = 0;
  long v = std::strtol(s, &end, 10);
  if (errno || end == s || *end || v < INT_MIN || v > INT_MAX) {
    return false;
  }
  out = static_cast<int>(v);
  return true;
}
bool parseReal(const char *s, double &out) {
  char *end = nullptr;
  errno = 0;
  double v = std::strtod(s, &end);
  if (errno || end == s || *end || !std::isfinite(v)) {
    return false;
  }
  out = v;
  return true;
}
/// The command line of an analysis run (everything after the window).
struct Options {
  Settings st; ///< st, the bound's settings
  std::string seedPath, exportPath, sampleOut; ///< paths: the seed route, the exported trees, the sampled choice's output
  int samples = -1, repairPasses = 100; ///< Part 233: samples drawn (-1: off) and repair passes on each start
  double mipTime = -1;                  ///< Part 233: --mip SECONDS (exact choice among the trees; needs --sample)
  bool mipAll = false;                  ///< --mip-pool all: every tree in the last master, not only the mix
  double lnsTime = -1, lnsPieceTime = 30; ///< Part 233: --lns SECONDS (piecewise exact choice; needs --sample)
  int lnsNets = 300;                      ///< --lns-nets N per piece, --lns-piece-time S per piece
  bool fixOutside = false; ///< whether --fix-outside is set
};

/// Where a whole-number option's value goes; null if `a` is not one.
int *intOption(const std::string &a, Options &o) {
  const std::pair<const char *, int *> table[] = {
      {"--rounds", &o.st.rounds}, {"--exact", &o.st.exact},   {"--threads", &o.st.threads},           {"--age", &o.st.age},
      {"--sample", &o.samples},   {"--lns-nets", &o.lnsNets}, {"--repair-passes", &o.repairPasses}};
  for (const auto &[name, to] : table) {
    if (a == name) {
      return to;
    }
  }
  return nullptr;
}

/// Where a decimal (real) option's value goes; null if `a` is not one.
double *realOption(const std::string &a, Options &o) {
  const std::pair<const char *, double *> table[] = {{"--time", &o.st.timeLimit},
                                                     {"--smooth", &o.st.smooth},
                                                     {"--mip", &o.mipTime},
                                                     {"--lns", &o.lnsTime},
                                                     {"--lns-piece-time", &o.lnsPieceTime}};
  for (const auto &[name, to] : table) {
    if (a == name) {
      return to;
    }
  }
  return nullptr;
}

// Applies option a with value v. Returns 0 when applied, 1 when a number option's value is not a number, 2 when the
// option is unknown (or its choice value is not one of the allowed words).
int applyOption(const std::string &a, const char *v, Options &o) {
  if (int *n = intOption(a, o)) {
    return parseInt(v, *n) ? 0 : 1;
  }
  if (double *x = realOption(a, o)) {
    return parseReal(v, *x) ? 0 : 1;
  }
  const std::string sv = v;
  if (a == "--seed") {
    o.seedPath = v;
  } else if (a == "--export") {
    o.exportPath = v;
  } else if (a == "--sample-out") {
    o.sampleOut = v;
  } else if (a == "--mip-pool" && (sv == "mix" || sv == "all")) {
    o.mipAll = sv == "all";
  } else if (a == "--fix-outside" && (sv == "0" || sv == "1")) {
    o.fixOutside = sv == "1";
  } else if (a == "--big" && (sv == "subset" || sv == "dual")) {
    o.st.bigDual = sv == "dual";
  } else if (a == "--solver" && (sv == "ipm" || sv == "simplex")) {
    o.st.ipm = sv == "ipm";
  } else {
    return 2;
  }
  return 0;
}

// Reads the options after the window; 0 when all are well-formed, else the exit status (2) after a message.
int parseOptions(int argc, char **argv, Options &o) {
  if ((argc - 6) % 2 != 0) {
    std::cerr << "option " << argv[argc - 1] << " has no value\n";
    return 2;
  }
  for (int i = 6; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    int status = applyOption(a, argv[i + 1], o);
    if (status == 2) {
      std::cerr << "unknown option " << a << "\n";
      return 2;
    }
    if (status == 1) {
      std::cerr << a << ": '" << argv[i + 1] << "' is not a number\n";
      return 2;
    }
  }
  return 0;
}

// Checks the options against each other and their ranges; 0 when fine, else the exit status (2) after a message.
int checkOptions(const Options &o) {
  const Settings &st = o.st;
  if (st.exact < 2 || st.exact > 12 || st.threads < 1 || st.rounds < 1 || !(st.smooth >= 0 && st.smooth < 1) ||
      st.age < 0 || st.age == 1 || st.age == 2) {
    // --age 1 and 2 cycle: a tree dropped after one or two idle solves is often the next round's cheapest again
    // (self-test, Part 224: --age 1 never converged on the random instances; 3 and 5 match plain generation)
    std::cerr << "--exact must be 2-12, --threads and --rounds at least 1, --smooth in [0, 1), --age 0 or at least 3\n";
    return 2;
  }
  if ((o.samples >= 0) != !o.sampleOut.empty() || o.repairPasses < 0 || (o.mipTime >= 0 && o.samples < 0) ||
      (o.mipTime < 0 && o.mipTime != -1) || (o.lnsTime >= 0 && o.samples < 0) || (o.lnsTime < 0 && o.lnsTime != -1) ||
      o.lnsNets < 1 || !(o.lnsPieceTime > 0)) {
    std::cerr << "--sample N and --sample-out PREFIX go together (N >= 0); --repair-passes at least 0 (0: no repair); "
                 "--mip SECONDS and --lns SECONDS (>= 0) need --sample; --lns-nets at least 1, --lns-piece-time above 0\n";
    return 2;
  }
  return 0;
}

/// The design, the window, the graph, the nets and the starting trees of a run.
struct Window {
  Design d; ///< the design (d)
  Region r{}; ///< the region (r): the window's tiles
  Graph G; ///< the region's graph (G)
  std::vector<NetTerms> nets; ///< the nets with wire or pins in the region
  std::vector<std::vector<int>> seed; ///< seed: per net, the edges of its starting tree
};

// The number of nets with more pin nodes than --exact.
size_t bigNets(const std::vector<NetTerms> &nets, int exact) {
  size_t big = 0;
  for (const NetTerms &n : nets) {
    big += static_cast<int>(n.terms.size()) > exact;
  }
  return big;
}

// Reads the design and builds the graph of the window named by argv[2..5]; 0 when fine, else the exit status (2).
int loadWindow(char **argv, const Options &o, Window &w) {
  w.d = readGr(argv[1]);
  if (!parseInt(argv[2], w.r.x0) || !parseInt(argv[3], w.r.y0) || !parseInt(argv[4], w.r.x1) ||
      !parseInt(argv[5], w.r.y1)) {
    std::cerr << "the region x0 y0 x1 y1 must be four integers\n";
    return 2;
  }
  const Region &r = w.r;
  if (r.x0 < 0 || r.y0 < 0 || r.x1 >= w.d.grid.nx || r.y1 >= w.d.grid.ny || r.x0 > r.x1 || r.y0 > r.y1) {
    std::cerr << "region out of bounds\n";
    return 2;
  }
  w.G = buildGraph(w.d.grid, r);
  w.nets = buildNets(w.d, r, w.G.nNodes - 1);
  std::cerr << "region x " << r.x0 << "-" << r.x1 << " y " << r.y0 << "-" << r.y1 << ": " << w.G.nNodes << " nodes, "
            << w.G.edges.size() << " edges, " << w.nets.size() << " nets with two or more nodes ("
            << bigNets(w.nets, o.st.exact) << " above --exact " << o.st.exact
            << (o.st.bigDual ? ": dual ascent bound, heuristic trees)\n" : ": subset bound, heuristic trees)\n");
  return 0;
}

// Part 233: the window re-solved with the seed's outside wire held fixed (no free O); every net's terminals, outside
// pieces and starting tree come from the seed; wire that only passes through is background load.
int fixOutsideSeed(const Options &o, Window &w) {
  if (o.seedPath.empty()) {
    std::cerr << "--fix-outside 1 needs --seed\n";
    return 2;
  }
  Fixed fx = readFixed(o.seedPath, w.d, w.r, w.G);
  Graph &G = w.G;
  double bgSum = 0;
  for (size_t e = 0; e < G.edges.size(); ++e) {
    G.edges[e].cap -= fx.bg[e];
    bgSum += fx.bg[e];
  }
  const int O = G.nNodes - 1;
  G.adjIn = G.adj;
  G.adjIn[O].clear();
  for (auto &a : G.adjIn) {
    a.erase(std::remove_if(a.begin(), a.end(), [&](const std::pair<int, int> &x) { return x.first == O; }), a.end());
  }
  w.nets = std::move(fx.nets);
  w.seed = std::move(fx.seed);
  std::cerr << "fixed outside (seed " << o.seedPath << "): " << fx.touched << " nets with region wire, " << w.nets.size()
            << " routed in the region (" << fx.pieces << " outside pieces, " << bigNets(w.nets, o.st.exact)
            << " above --exact), " << fx.background << " held as background load (" << bgSum << " units)\n";
  return 0;
}

// The starting trees: from the seed route file (with --fix-outside, the outside wire held fixed); 0 when fine.
int loadSeed(const Options &o, Window &w) {
  if (o.fixOutside) {
    return fixOutsideSeed(o, w);
  }
  if (!o.seedPath.empty()) {
    size_t found = 0;
    w.seed = readSeed(o.seedPath, w.d.grid, w.G, w.nets, found);
    std::cerr << "seed " << o.seedPath << ": " << found << " of " << w.nets.size() << " nets found\n";
  }
  return 0;
}

// --export FILE: per net, its heaviest column in the last solved master as chip edges -- 'net <name> <edges>'
// then '<x> <y> <H|V>' lines (an H edge joins tiles (x, y) and (x + 1, y), a V edge (x, y) and (x, y + 1)); an
// edge to the outside node is the chip edge that leaves the region. gr/cg_merge.py joins these with the seed.
void exportHeaviest(const Options &o, const Window &w, const Result &res) {
  std::ofstream f(o.exportPath);
  f << "# cgbound export: region x " << w.r.x0 << "-" << w.r.x1 << " y " << w.r.y0 << "-" << w.r.y1 << ", master "
    << res.master << ", rounds " << res.rounds << "\n";
  size_t written = 0;
  for (size_t k = 0; k < w.nets.size(); ++k) {
    if (res.heaviest[k].empty()) {
      continue;
    }
    f << "net " << w.nets[k].name << " " << res.heaviest[k].size() << "\n";
    for (int e : res.heaviest[k]) {
      f << w.G.edgeXY[e][0] << " " << w.G.edgeXY[e][1] << " " << (w.G.edgeXY[e][2] == 0 ? 'H' : 'V') << "\n";
    }
    ++written;
  }
  std::cerr << "export " << o.exportPath << ": " << written << " nets\n";
}

/// One start of the rounding experiment: a pick, repaired.
struct Job {
  std::string name; ///< the job's name
  Pick p; ///< the pick (p): one tree per net
  RepairStats rs; ///< repair statistics (rs)
};

// Part 233: the starts -- the seed's own trees (the control; nets it lacks take their heaviest tree), each net's
// heaviest tree, then samples 1..N.
std::vector<Job> makeJobs(const Window &w, const Result &res, int samples) {
  std::vector<Job> jobs;
  if (!w.seed.empty()) {
    Job j{"seed", sampleMix(res, w.nets.size(), 0), {}};
    for (size_t k = 0; k < w.nets.size(); ++k) {
      if (!w.seed[k].empty()) {
        j.p.tree[k] = w.seed[k];
      }
    }
    jobs.push_back(std::move(j));
  }
  for (int s = 0; s <= samples; ++s) {
    jobs.push_back({s == 0 ? "heaviest" : "sample " + std::to_string(s), sampleMix(res, w.nets.size(), s), {}});
  }
  return jobs;
}

// Repairs every start, on --threads threads.
void repairJobs(const Options &o, const Window &w, const Result &res, std::vector<Job> &jobs) {
  std::atomic<size_t> next{0};
  auto t0 = std::chrono::steady_clock::now();
  std::mutex printing; // one progress line at a time
  runThreads(o.st.threads, [&]() {
    for (size_t i; (i = next++) < jobs.size();) {
      jobs[i].rs = repair(w.G, w.nets, res.trees, o.st.exact, o.repairPasses, jobs[i].p);
      double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      const std::lock_guard<std::mutex> lock(printing);
      std::cerr << jobs[i].name << ": " << jobs[i].rs.before << " -> " << jobs[i].rs.after << " (" << jobs[i].rs.passes
                << " passes, " << jobs[i].rs.moves << " moves, wire " << jobs[i].rs.wire << ") at " << secs << " s\n";
    }
  });
}

// Prints the table of starts; reports the index of the best non-seed start by (overflow, wire).
size_t reportJobs(const std::vector<Job> &jobs) {
  size_t best = jobs.size();
  std::cout << "start\tbefore\tafter\tpasses\tmoves\twire\n";
  for (size_t i = 0; i < jobs.size(); ++i) {
    const RepairStats &q = jobs[i].rs;
    std::cout << jobs[i].name << "\t" << q.before << "\t" << q.after << "\t" << q.passes << "\t" << q.moves << "\t"
              << q.wire << "\n";
    if (jobs[i].name != "seed" && (best == jobs.size() || q.after < jobs[best].rs.after - 1e-9 ||
                                   (q.after < jobs[best].rs.after + 1e-9 && q.wire < jobs[best].rs.wire))) {
      best = i;
    }
  }
  return best;
}

/// The trees to choose among: the mix or the whole pool, plus every start's repaired trees (the choice's candidates).
TreeSets choiceCandidates(const Options &o, const Result &res, const std::vector<Job> &jobs) {
  TreeSets cand = o.mipAll ? res.pool : res.trees;
  for (const Job &j : jobs) {
    for (size_t k = 0; k < cand.size(); ++k) {
      if (!j.p.tree[k].empty()) {
        cand[k].push_back(j.p.tree[k]);
      }
    }
  }
  return cand;
}

/// Runs the exact choice (--mip) on pick p and prints it; what it did, for the output file's header.
std::string runMip(const Options &o, const Window &w, const TreeSets &cand, const std::string &from, Pick &p) {
  MipStats ms = mipChoose(w.G, w.nets, cand, o.mipTime, o.sampleOut + ".mip.log", p);
  std::cout << "mip (" << (o.mipAll ? "all" : "mix") << " pool, from " << from << "): " << ms.freeNets
            << " nets with a choice, " << ms.cols << " trees, " << ms.rows << " rows; start " << ms.start
            << ", chosen " << ms.overflow << ", dual bound over the pool " << ms.bound << ", " << ms.status << ", "
            << ms.secs << " s\n";
  return ", exact choice " + std::to_string(ms.start) + " -> " + std::to_string(ms.overflow);
}

/// Runs the piecewise choice (--lns) on pick p and prints it; what it did, for the output file's header.
std::string runLns(const Options &o, const Window &w, const TreeSets &cand, Pick &p) {
  LnsStats ls =
      lnsChoose(w.G, w.nets, cand, o.st.exact, o.lnsTime, static_cast<size_t>(o.lnsNets), o.lnsPieceTime, p, true);
  std::cout << "lns (" << (o.mipAll ? "all" : "mix") << " pool, " << o.lnsNets << " nets per piece, "
            << o.lnsPieceTime << " s each): " << ls.start << " -> " << ls.end << ", " << ls.pieces << " pieces ("
            << ls.improved << " improved), " << ls.passes << " passes, " << ls.secs << " s\n";
  return ", piecewise " + std::to_string(ls.start) + " -> " + std::to_string(ls.end);
}

// Part 233: the exact choice among the trees -- the mix (or with --mip-pool all, the whole last master) plus every
// start's repaired tree -- from the best start as the incumbent, then repaired once more (a fresh tree can still beat
// the pool); PREFIX.mip.
void exactChoice(const Options &o, const Window &w, const Result &res, const std::vector<Job> &jobs, size_t best) {
  const std::vector<NetTerms> &nets = w.nets;
  const TreeSets cand = choiceCandidates(o, res, jobs);
  size_t from = best;
  if (!w.seed.empty() && jobs[0].rs.after < jobs[best].rs.after - 1e-9) {
    from = 0;
  }
  Pick p = jobs[from].p;
  std::string what = "Part 233 from " + jobs[from].name;
  if (o.mipTime >= 0) {
    what += runMip(o, w, cand, jobs[from].name, p);
  }
  if (o.lnsTime >= 0) {
    what += runLns(o, w, cand, p);
  }
  RepairStats rs = repair(w.G, nets, res.trees, o.st.exact, o.repairPasses, p);
  std::cout << "repaired " << rs.after << " (" << rs.moves << " moves, wire " << rs.wire << ")\n";
  writePick(o.sampleOut + ".mip", w.r, w.G, nets, p, what + ", repaired " + std::to_string(rs.after));
}

// Part 233: the rounding experiment -- every start repaired; PREFIX.sample gets the best non-seed start by (overflow,
// wire), PREFIX.base the repaired seed, both in --export's format for gr/cg_merge.py; then, with --mip or --lns, the
// exact choice.
void runSamples(const Options &o, const Window &w, const Result &res) {
  std::vector<Job> jobs = makeJobs(w, res, o.samples);
  repairJobs(o, w, res, jobs);
  size_t best = reportJobs(jobs);
  writePick(o.sampleOut + ".sample", w.r, w.G, w.nets, jobs[best].p,
            "Part 233 best rounded start: " + jobs[best].name + ", " + std::to_string(jobs[best].rs.before) + " -> " +
                std::to_string(jobs[best].rs.after));
  std::cout << "best rounded: " << jobs[best].name << " " << jobs[best].rs.after << "\n";
  if (!w.seed.empty()) {
    writePick(o.sampleOut + ".base", w.r, w.G, w.nets, jobs[0].p,
              "Part 233 repaired seed: " + std::to_string(jobs[0].rs.before) + " -> " + std::to_string(jobs[0].rs.after));
    std::cout << "repaired seed: " << jobs[0].rs.after << "\n";
  }
  if (o.mipTime >= 0 || o.lnsTime >= 0) {
    exactChoice(o, w, res, jobs, best);
  }
}

// Runs the self-test: every test, then the verdict; the exit status.
int runSelfTest() {
  std::cout << "self test\n";
  testSteinerExact();
  testForcedCorridor();
  testDetourZero();
  testOutsideMergeOnlyLowers();
  testSeed();
  testLargeNetBound();
  testRandomTight();
  testStabilized();
  testRounding();
  testMip();
  testLns();
  std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
  return failures == 0 ? 0 : 1;
}

/// Loads the inputs: the window's nets and graph, then the seed; 0, or the exit code of the first failure.
int loadInputs(char **argv, const Options &o, Window &w) {
  int rc = loadWindow(argv, o, w);
  if (rc == 0) {
    rc = loadSeed(o, w);
  }
  for (NetTerms &n : w.nets) {
    n.dualTree = o.st.bigDual;
  }
  return rc;
}

/// Prints the bound's result.
void printResult(const Result &res) {
  std::cout << "certified lower bound on total overflow: " << res.lower << "\nfractional routing overflow (master): "
            << res.master << "\nrounds " << res.rounds << (res.converged ? ", converged" : ", not converged")
            << (res.allExact ? ", every net exact" : "") << "\n";
}

int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    return runSelfTest();
  }
  if (argc < 6) {
    std::cerr << "usage: " << argv[0] << " <benchmark.gr> <x0> <y0> <x1> <y1> [--rounds N] [--time S] [--exact K] [--threads T] [--big subset|dual] [--solver ipm|simplex] [--seed ROUTE] [--export FILE] [--smooth A] [--age N] [--sample N --sample-out PREFIX] [--repair-passes P] [--fix-outside 0|1] [--mip S [--mip-pool mix|all]] [--lns S [--lns-nets N] [--lns-piece-time S]]\n"
              << "       " << argv[0] << " --selftest\n";
    return 2;
  }
  Options o;
  if (int rc = parseOptions(argc, argv, o)) {
    return rc;
  }
  if (int rc = checkOptions(o)) {
    return rc;
  }
  Window w;
  if (int rc = loadInputs(argv, o, w)) {
    return rc;
  }
  Result res = solve(w.G, w.nets, o.st, o.seedPath.empty() ? nullptr : &w.seed);
  printResult(res);
  if (!o.exportPath.empty()) {
    exportHeaviest(o, w, res);
  }
  if (o.samples >= 0) {
    runSamples(o, w, res);
  }
  return 0;
}
