// pd39_run.h -- a routing run, start to finish: the command line, the settings, the inputs, the work (RouterRun, Part 216).
// Part of pd39route.cpp, split out of it in R3 of the 2026-11-24 code review (HISTORY_COST_SWEEP.md Part 216): it is
// included once, at its old place near the end of pd39route.cpp, and is not a standalone header -- it uses the code
// above that point. pd39route still builds with its one-line g++ command; the routes are unchanged.
#pragma once

// ---------------------------------------------------------------------------
// A run, start to finish (HISTORY_COST_SWEEP.md Part 216, 2026-11-24; R4 of recaps/review-2026-11-24.html).
//
// The user's rule: every setting and every input is checked before any work starts, and any problem -- a bad command
// line, setting or input -- is reported, all of them in detail, and the run stops. main() used to be one 1,507-line
// function that read settings between stages, some only after hours of routing (a bad PD39ROUTE_PORTFOLIO stopped the
// run after the slow tier), and stopped at the first problem. Now a run is four steps:
//   commandLine()  the arguments: an unknown option, the wrong count, an input that cannot be read, an output that
//                  cannot be written, an output that is an input;
//   readSettings() every setting (the code main() had, now RouterRun's fields), each in its own step(): a problem is
//                  recorded and the next setting is still read; with settings::problems() (unknown names, numbers,
//                  flags, the allowed words of pd39_settings.h);
//   readInputs()   the design (the readers report every problem that leaves the file's structure intact, Part 216),
//                  the design-size checks, and the files settings name (price seed, PD3ROUTE_LA_FROM, and -- when every
//                  setting is valid -- the timing slack, multipliers and rows);
//   work()         the routing, only when the three found nothing.
// While the first three run, gr_io::fail() throws (gr_io::failThrows) and step() records the message; work() runs with
// fail() ending the program as before. The routes are unchanged (checked byte for byte, Part 216).
// ---------------------------------------------------------------------------

// Why an input path cannot be read ("" if it can).
inline std::string inputProblem(const std::string &path) {
  struct stat st;
  if (path.empty()) {
    return "the name is empty";
  }
  if (stat(path.c_str(), &st) != 0) {
    return std::string("it does not exist or cannot be reached (") + std::strerror(errno) + ")";
  }
  if (S_ISDIR(st.st_mode)) {
    return "it is a folder";
  }
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    return "it cannot be opened for reading";
  }
  return "";
}

// Why an output path cannot be written ("" if it can): its folder must exist and be writable, and the path must not be
// a folder or a file that cannot be written. Nothing is created.
inline std::string outputProblem(const std::string &path) {
  struct stat st;
  if (path.empty()) {
    return "the name is empty";
  }
  if (stat(path.c_str(), &st) == 0) {
    if (S_ISDIR(st.st_mode)) {
      return "it is a folder";
    }
    if (access(path.c_str(), W_OK) != 0) {
      return "it exists and cannot be written";
    }
    return "";
  }
  const size_t slash = path.rfind('/');
  std::string dir = slash == std::string::npos ? "." : slash == 0 ? "/" : path.substr(0, slash);
  if (stat(dir.c_str(), &st) != 0) {
    return "its folder " + dir + " does not exist";
  }
  if (!S_ISDIR(st.st_mode)) {
    return dir + " is not a folder";
  }
  if (access(dir.c_str(), W_OK | X_OK) != 0) {
    return "its folder " + dir + " cannot be written";
  }
  return "";
}

// Why a folder cannot be written into ("" if it can).
inline std::string folderProblem(const std::string &path) {
  struct stat st;
  if (path.empty()) {
    return "the name is empty";
  }
  if (stat(path.c_str(), &st) != 0) {
    return "it does not exist";
  }
  if (!S_ISDIR(st.st_mode)) {
    return "it is not a folder";
  }
  if (access(path.c_str(), W_OK | X_OK) != 0) {
    return "it cannot be written";
  }
  return "";
}

// The same file, by its resolved path (false when either cannot be resolved).
inline bool sameFile(const std::string &a, const std::string &b) {
  char *ra = realpath(a.c_str(), nullptr), *rb = realpath(b.c_str(), nullptr);
  const bool same = ra && rb && std::strcmp(ra, rb) == 0;
  std::free(ra);
  std::free(rb);
  return same;
}

#include "pd39_run_readers.h"
#include "pd39_read_slow.h"
#include "pd39_read_refine.h"
#include "pd39_read_region.h"
#include "pd39_read_g24.h"

/// One run of the router: the command line, the settings, the inputs, the work.
struct RouterRun {
  // ---- the command line (prog: the program's name) ----
  std::string prog = "pd39route"; ///< prog: the program's name, for the usage text
  bool g24Mode = false; ///< the mode: whether the design is in the ISPD 2024 / 2025 format
  std::string inGr, inCap, inNet, outPath; ///< the input files (.gr, or .cap and .net) and the output path
  bool commandLineOk = true; ///< whether the command line names a run
  // ---- every problem found before the work, in the order found ----
  std::vector<std::string> problems; ///< the problems' texts
  bool timingFilesSkipped = false; ///< whether the timing files were skipped because a setting is not valid
  /// Runs one step of the checks; a problem it throws is recorded and the run of checks goes on.
  template <class F> void step(F &&f) {
    try {
      f();
    } catch (const std::runtime_error &e) { // gr_io::Failure, gr_io::InputError
      problems.push_back(e.what());
    }
  }
  /// Reports a problem when the output file `path`, named by the setting `what`, cannot be written.
  static void outputOk(const std::string &path, const char *what) {
    if (const std::string why = outputProblem(path); !why.empty()) {
      fail(std::string(what) + ": cannot write " + path + " (" + why + ")");
    }
  }
  /// Reports a problem when the folder `path`, named by the setting `what`, cannot be written into.
  static void folderOk(const std::string &path, const char *what) {
    if (const std::string why = folderProblem(path); !why.empty()) {
      fail(std::string(what) + ": cannot write into the folder " + path + " (" + why + ")");
    }
  }
  // ---- the settings, from the rounds on (readSettings): main()'s locals before Part 216, with the same defaults ----
  int maxFastRounds = 60, maxSlowRounds = 150; ///< most rounds of the fast and the slow tier
  double epsilon = 0.02; ///< the price step epsilon
  double histStep = 0.05; ///< history: the additive step
  double histFactor = 1.1; ///< history: the factor in mult mode
  HistMode histMode = HistMode::kAdditive; ///< history: the mode, additive, mult or ratio
  int streakThreshold = 1; ///< history: the streak of over-capacity rounds before it grows
  bool scaleByOverflow = false; ///< history: whether each step is scaled by the overflow
  bool relaxEnabled = true; ///< history: whether growth is undone (relaxed) once an edge is no longer overflowed
  double ratioExponent = 1.0; ///< history: the exponent in ratio mode
  double exponentEscalation = 0.0; ///< history: the exponent's escalation per round in ratio mode
  bool useMSMV = true; ///< whether the slow tier grows mazes (MSMV) or keeps the tree's topology
  bool useSteinerize = true; ///< whether trees start Steinerized, not as plain spanning trees
  bool useExactSteiner = true; ///< whether small nets start from the exact Steiner tree
  int maxExactPins = 8; ///< most pins of a net given the exact Steiner tree
  BoxGrowth box; ///< how the search box grows
  CostSettings cost; ///< the 2D cost model's settings
  LaMode laMode{}; ///< the layer assignment's mode
  const char *laFrom = nullptr; ///< PD3ROUTE_LA_FROM: the route file layer assignment starts from, or null
  RegionSettings region; ///< the region stage's settings
  RefineSettings refine; ///< the refinement's settings
  AcceptMode accept{}; ///< whether the slow tier accepts every reroute or reverts the worse ones
  bool twoDOnly = false; ///< whether only the 2D stages run
  double viaWeight = 1.0; ///< the via cost's weight
  HistKnobs viaKnobs; ///< the via history's settings (knobs)
  int viaRounds = 60; ///< most rounds of the via negotiation
  int viaPatience = 20; ///< the via negotiation's patience: rounds without gain before it stops
  HistKnobs wireKnobs; ///< the wire history's settings (knobs) in the via negotiation
  bool align = false;                     ///< access-point alignment, ISPD 2024: PD33ROUTE_AP
  std::vector<double> timingK, layerR, layerC;  ///< ISPD 2025: PD39ROUTE_TIMING_LAYERS, _LAYER_R, _LAYER_C
  double powerK = 0;                      ///< ISPD 2025: PD39ROUTE_POWER_LAYERS
  bool skipGiant = false;                 ///< ISPD 2008: PD39ROUTE_SKIP_GIANT
  PatternStageSettings pattern; ///< the pattern stage's settings
  bool slowPieces = false; ///< whether the slow tier reroutes a net's pieces
  long long stopAt = -1; ///< PD9ROUTE_STOP_AT: the overflow the slow tier stops at (-1: off)
  std::string lowMem = "auto"; ///< the low-memory mode: auto, 0 or 1
  std::string priceSeedPath; ///< the path of the price seed's file ("": none)
  bool laPins = true; ///< whether layer assignment (LA) makes a node's stack reach its pins' layers
  RebuildSettings rebuild; ///< the tree rebuild's settings
  WlSettings wl; ///< the wirelength (WL) recovery's settings
  bool vcapB = true; ///< whether the fallback's path B uses the virtual capacity (vcap) too
  bool fallbackParallel = false; ///< whether the fallback's paths run in parallel
  bool reclaimFallback = false; ///< whether the detour reclaim runs with a fallback
  double costRel = 0.0; ///< the region stage's work (cost) gate relative to the design's size (0: off)
  ReclaimSettings reclaimFb; ///< the fallback's path B reclaim (PD16ROUTE_RECLAIM not read there)
  bool bFirst = false; ///< whether the fallback runs path B first
  long long aMax = -1; ///< path B runs only if path A ends at an overflow of at most this max (-1: always)
  ReclaimSettings reclaim; ///< the stand-alone reclaim pass
  const char *forcedReport = nullptr; ///< where the forced-overflow report goes, or null
  int forcedSide = 16, forcedSpots = 8; ///< the forced-overflow report's hotspot side in tiles, and its number of hotspots
  const char *netTimes = nullptr; ///< the file for the nets' times, or null
  std::string slowTaskPath; ///< the path of the slow tier's task trace ("": none)
  // ---- t0, the start time; the inputs (readInputs) and the work ----
  std::chrono::steady_clock::time_point t0; ///< when the run started
  G24Input g24In; ///< the ISPD 2024 / 2025 input (g24, in)
  Design d; ///< the design (d)
  RunReport rep; ///< rep: the routing's report, with the nets' routes

  /// Runs it all: the checks, then the work; returns the exit status.
  int run(int argc, char **argv);
  /// Records a problem that makes the command line bad.
  void badCommandLine(const std::string &m);
  /// Names the files from the arguments a; false when there are not 2 or 3.
  bool nameFiles(const std::vector<std::string> &a);
  /// Checks the paths of the inputs and of the solution.
  void checkPaths();
  /// Reads and checks the command line.
  void commandLine(int argc, char **argv);
  /// Reads the settings: runs the groups below in order (R4).
  void readSettings();
  /// Reads settings group 1: 20 steps, from PD37ROUTE_THREADS to VROUTE_HIST_STEP.
  void readSettingsGroup1();
  /// Reads settings group 1a: 4 steps, from PD37ROUTE_THREADS to PD38ROUTE_P3D_REUSE.
  void readSettingsGroup1a();
  /// Reads settings group 1b: 4 steps, from PD38ROUTE_P3D_SKIP to PD38ROUTE_SLOW_SPREAD.
  void readSettingsGroup1b();
  /// Reads settings group 1c: 3 steps, from PD38ROUTE_SLOW_CONFLICT to PD39ROUTE_SLOW_SEARCHES.
  void readSettingsGroup1c();
  /// Reads settings group 1d: 3 steps, from PD39ROUTE_SLOW_TASKS to PD37ROUTE_CELL.
  void readSettingsGroup1d();
  /// Reads settings group 1e: 6 steps, from PD39ROUTE_LA_CELL to VROUTE_HIST_STEP.
  void readSettingsGroup1e();
  /// Reads settings group 2: 17 steps, from VROUTE_HIST_FACTOR to PD4ROUTE_REFINE.
  void readSettingsGroup2();
  /// Reads settings group 2a: 8 steps, from VROUTE_HIST_FACTOR to VROUTE_MSMV.
  void readSettingsGroup2a();
  /// Reads settings group 2b: 7 steps, from FR3ROUTE_STEINERIZE to PD3ROUTE_LA_FROM.
  void readSettingsGroup2b();
  /// Reads settings group 2c: 1 step, PD5ROUTE_REGION.
  void readSettingsGroup2c();
  /// Reads settings group 2d: 1 step, PD4ROUTE_REFINE.
  void readSettingsGroup2d();
  /// Reads settings group 3: 26 steps, from PD12ROUTE_REGION_PLATEAU to PD39ROUTE_TIMING_REF.
  void readSettingsGroup3();
  /// Reads settings group 3a: 2 steps, from PD12ROUTE_REGION_PLATEAU on.
  void readSettingsGroup3a();
  /// Reads settings group 3b: 8 steps, from PD2ROUTE_ACCEPT to NV2ROUTE_HIST_SCALE.
  void readSettingsGroup3b();
  /// Reads settings group 3c: 8 steps, from NV2ROUTE_HIST_RELAX to NV2ROUTE_WIRE_HIST_MODE.
  void readSettingsGroup3c();
  /// Reads settings group 3d: 6 steps, from NV2ROUTE_WIRE_HIST_STREAK to PD33ROUTE_AP.
  void readSettingsGroup3d();
  /// Reads settings group 3e: 2 steps, from PD39ROUTE_POWER_LAYERS to PD39ROUTE_TIMING_REF.
  void readSettingsGroup3e();
  /// Reads settings group 4: 16 steps, from PD39ROUTE_TIMING_LAYERS to PD39ROUTE_SKIP_GIANT.
  void readSettingsGroup4();
  /// Reads settings group 4a: 3 steps, from PD39ROUTE_TIMING_LAYERS to PD39ROUTE_TIMING_KMIN.
  void readSettingsGroup4a();
  /// Reads settings group 4b: 4 steps, from PD39ROUTE_TIMING_SCALE to PD33ROUTE_LA_COST.
  void readSettingsGroup4b();
  /// Reads settings group 4c: 4 steps, from PD34ROUTE_2D_COST to PD33ROUTE_VIA_DEMAND.
  void readSettingsGroup4c();
  /// Reads settings group 4d: 4 steps, from PD33ROUTE_LA_COST to PD35ROUTE_PATTERN3D.
  void readSettingsGroup4d();
  /// Reads settings group 4e: 1 step, PD39ROUTE_SKIP_GIANT.
  void readSettingsGroup4e();
  /// Reads settings group 5: 13 steps, from PD11ROUTE_PATTERN to PD9ROUTE_STOP_AT.
  void readSettingsGroup5();
  /// Reads settings group 5a: 3 steps, from PD11ROUTE_PATTERN to PD10ROUTE_PATTERN_FIRST.
  void readSettingsGroup5a();
  /// Reads settings group 5b: 3 steps, from PD39ROUTE_REGION_SPEC to PD9ROUTE_SLOW_PIECES.
  void readSettingsGroup5b();
  /// Reads settings group 5c: 2 steps, from PD39ROUTE_SEARCH_DUMP to PD39ROUTE_P3D_DUMP.
  void readSettingsGroup5c();
  /// Reads settings group 5d: 2 steps, from PD39ROUTE_LA_DUMP to PD39ROUTE_SLOW_PLATEAU.
  void readSettingsGroup5d();
  /// Reads settings group 5e: 3 steps, from PD39ROUTE_SLOW_CUT to PD9ROUTE_STOP_AT.
  void readSettingsGroup5e();
  /// Reads settings group 6: 10 steps, from PD16ROUTE_RECLAIM_RATIO to PD6ROUTE_PIECES.
  void readSettingsGroup6();
  /// Reads settings group 6a: 4 steps, from PD16ROUTE_RECLAIM_RATIO to PD39ROUTE_SKIP_GIANT.
  void readSettingsGroup6a();
  /// Reads settings group 6b: 3 steps, from PD39ROUTE_PRICE_SEED to PD7ROUTE_LA_PINS.
  void readSettingsGroup6b();
  /// Reads settings group 6c: 3 steps, from PD8ROUTE_REBUILD to PD6ROUTE_PIECES.
  void readSettingsGroup6c();
  /// Reads settings group 7: 12 steps, from PD22ROUTE_VCAP to PD39ROUTE_REGION_LAGRANGE.
  void readSettingsGroup7();
  /// Reads settings group 7a: 3 steps, from PD22ROUTE_VCAP to PD39ROUTE_REGION_WALL_H.
  void readSettingsGroup7a();
  /// Reads settings group 7b: 2 steps, from PD39ROUTE_REGION_DAMP to PD39ROUTE_REGION_COOLDOWN.
  void readSettingsGroup7b();
  /// Reads settings group 7c: 1 step, PD39ROUTE_REGION_BATCH.
  void readSettingsGroup7c();
  /// Reads settings group 7d: 4 steps, from PD39ROUTE_REGION_A1 to PD39ROUTE_REGION_WL_FLOOR.
  void readSettingsGroup7d();
  /// Reads settings group 7e: 2 steps, from PD39ROUTE_REGION_BOX_EVIDENCE to PD39ROUTE_REGION_LAGRANGE.
  void readSettingsGroup7e();
  /// Reads the settings of the exponential multipliers (Part 289).
  void readSettingsExpMult();
  /// Reads the settings under PD39ROUTE_REGION_BATCH.
  void readRegionBatchChildren();
  /// Prints the batched region stage's start-up trace.
  void printRegionBatch(int B, int sp);
  /// Reads settings group 8: 22 steps, from PD39ROUTE_REGION_OVER on.
  void readSettingsGroup8();
  /// Reads settings group 8a: 2 steps, from PD39ROUTE_REGION_OVER to PD39ROUTE_PORTFOLIO.
  void readSettingsGroup8a();
  /// Reads settings group 8b: 5 steps.
  void readSettingsGroup8b();
  /// Reads settings group 8c: 5 steps, the last PD38ROUTE_REGION_COST_REL.
  void readSettingsGroup8c();
  /// Reads settings group 8d: 4 steps, from PD16ROUTE_RECLAIM_RATIO on.
  void readSettingsGroup8d();
  /// Reads settings group 8e: 6 steps, from PD16ROUTE_RECLAIM to PD39ROUTE_FORCED_REPORT.
  void readSettingsGroup8e();
  /// Reads settings group 9: 4 steps, from PD39ROUTE_NET_TIMES on.
  void readSettingsGroup9();
  /// Reads and checks the inputs.
  void readInputs();
  /// Reads the ISPD 2024 / 2025 input; false if it could not.
  bool readG24Input(bool settingsOk);
  /// Reads the ISPD 2008 input (.gr); false if it could not.
  bool readGrInput();
  /// Reads the files the timing settings name.
  void readTimingFiles();
  /// Reads PD39ROUTE_TIMING_SLACK's file.
  void readTimingSlackFile();
  /// Classes the nets by timing slack.
  void classifyTiming();
  /// Scales the timing term's strength; worst: the worst slack.
  void scaleTimingStrength(double &worst);
  /// Reads the timing term's benefit weighting.
  void readTimingBenefit();
  /// Reads the timing multiplier of each net.
  void readTimingMult();
  /// Reads the timing rows, a whole layer row per net.
  void readTimingRows();
  /// Reads what the path-aware timing rows need.
  void readTimingTree();
  /// Reads the nets layer assignment (LA) takes first.
  void readLaFirst();
  /// Reads the power multiplier of each net.
  void readPowerMult();
  /// Sets the ISPD 2024 / 2025 cost models up.
  void setUpG24Costs();
  /// Builds the ISPD 2024 score model.
  void buildG24ScoreModel();
  /// Reads the extra inputs: price seed, pin reserve, 2D routes.
  void readExtraInputs();
  /// Opens the slow tier's task dump.
  void openSlowTaskDump();
  /// Routes in 2D, or reads 2D routes.
  void routeTwoD();
  /// Prints the fallback's report.
  void printFallbackReport(const FallbackReport &fr);
  /// Runs the reclaim fallback: paths A and B, the better kept.
  void runReclaimFallback(RegionReport &regRep, RefineReport &refRep);
  /// Runs the detour reclaim and the region stage.
  void reclaimAndRegion(RegionReport &regRep);
  /// Runs refinement, the tree rebuild and the wirelength (WL) recovery.
  void refineRebuildWl(RefineReport &refRep);
  /// Assigns the layers.
  void assignLayers(ViaNegotiationReport &viaRep);
  /// Writes the solution file.
  void writeSolutionFile();
  /// Writes the nets' times.
  void writeNetTimes();
  /// Reports the traces that show a mechanism acted.
  void reportTraces();
  /// Reports the routing rounds and refinement.
  void reportRounds(const RefineReport &refRep);
  /// Reports the via negotiation's overflow.
  void reportVia(const ViaNegotiationReport &viaRep);
  /// Reports every problem found; returns the exit status.
  int report() const;
  /// Does the routing work; returns the exit status.
  int work();
};

// Records a problem that leaves the command line unusable.
inline void RouterRun::badCommandLine(const std::string &m) {
  problems.push_back(m);
  commandLineOk = false;
}

// Takes the file names from the arguments a; false when there are not 2 or 3.
inline bool RouterRun::nameFiles(const std::vector<std::string> &a) {
  if (a.size() == 2) {
    inGr = a[0];
    outPath = a[1];
  } else if (a.size() == 3) {
    g24Mode = true;
    inCap = a[0];
    inNet = a[1];
    outPath = a[2];
  } else {
    badCommandLine(std::to_string(a.size()) + (a.size() == 1 ? " argument" : " arguments") + " given; a run takes 2 (ISPD 2008: "
        "design.gr solution.route) or 3 (ISPD 2024 / 2025: design.cap design.net solution)");
    return false;
  }
  return true;
}

// Checks that the inputs can be read and the solution written, over none of them.
inline void RouterRun::checkPaths() {
  const std::vector<std::pair<const char *, const std::string *>> ins =
      g24Mode ? std::vector<std::pair<const char *, const std::string *>>{{"the .cap file", &inCap},
                                                                         {"the .net file", &inNet}}
              : std::vector<std::pair<const char *, const std::string *>>{{"the .gr file", &inGr}};
  for (const auto &[what, path] : ins) {
    if (const std::string why = inputProblem(*path); !why.empty()) {
      badCommandLine(std::string("cannot read ") + what + " " + *path + ": " + why);
    }
  }
  if (const std::string why = outputProblem(outPath); !why.empty()) {
    problems.push_back("cannot write the solution " + outPath + ": " + why); // the inputs can still be checked
  }
  for (const auto &[what, path] : ins) {
    if (sameFile(*path, outPath)) {
      badCommandLine("the solution " + outPath + " is " + what + " (it would be overwritten)");
    }
  }
}

inline void RouterRun::commandLine(int argc, char **argv) {
  if (argc > 0 && argv[0]) {
    prog = argv[0];
  }
  std::vector<std::string> a(argv + 1, argv + argc);
  for (const std::string &s : a) {
    if (s.size() > 1 && s[0] == '-') {
      badCommandLine("unknown option " + s + " (--selftest and --settings are given alone; a routing run takes file names only)");
    }
  }
  if (!commandLineOk) {
    return;
  }
  if (nameFiles(a)) {
    checkPaths();
  }
}

// readSettings() runs these groups in order. Each group is a run of consecutive step()s, cut at the topic comments, so the order of
// the checks (and so of the problems reported) is exactly what one long function gave (R4, 2026-12-17). A new setting goes into a
// step() of the group it belongs to, its name in gr/pd39_settings.h.
#include "pd39_run_settings1.h"
#include "pd39_run_settings2.h"
#include "pd39_run_settings3.h"

inline void RouterRun::readSettings() {
  readSettingsGroup1();
  readSettingsGroup2();
  readSettingsGroup3();
  readSettingsGroup4();
  readSettingsGroup5();
  readSettingsGroup6();
  readSettingsGroup7();
  readSettingsGroup8();
  readSettingsGroup9();
}

#include "pd39_run_inputs.h"

#include "pd39_run_work.h"


// Every problem found before the work, numbered, each in full (a reader's report keeps its own lines); exit status 2
// for a command line that names no run, 1 otherwise. Nothing was routed and no solution written.
inline int RouterRun::report() const {
  std::vector<std::string> seen; // a setting checked twice (before and with the design) is reported once
  for (const std::string &p : problems) {
    if (std::find(seen.begin(), seen.end(), p) == seen.end()) {
      seen.push_back(p);
    }
  }
  std::cerr << "error: " << seen.size() << (seen.size() == 1 ? " problem" : " problems")
            << " found before any work; nothing was routed and no solution was written:\n";
  for (size_t i = 0; i < seen.size(); ++i) {
    std::stringstream ss(seen[i]);
    std::string line;
    bool first = true;
    while (std::getline(ss, line)) {
      std::cerr << (first ? "  " + std::to_string(i + 1) + ". " : std::string(4 + std::to_string(i + 1).size(), ' '))
                << line << "\n";
      first = false;
    }
  }
  if (timingFilesSkipped) {
    std::cerr << "(the files the timing settings name -- PD39ROUTE_TIMING_SLACK, _MULT, _ROWS -- are checked against the "
                 "design once every setting is valid)\n";
  }
  if (!commandLineOk) {
    std::cerr << "usage: " << prog << " <benchmark.gr> <solution.route>\n"
              << "       " << prog << " <design.cap> <design.net> <solution>   (ISPD 2024 / 2025)\n"
              << "       " << prog << " --selftest | --settings\n";
  }
  return commandLineOk ? 1 : 2;
}

inline int RouterRun::run(int argc, char **argv) {
  gr_io::failThrows() = true; // until the work starts, a problem is recorded, not the end of the program
  // what the settings and the readers print about themselves is held back: shown as before if the run goes on, left
  // out of the problem report if it stops
  std::stringstream held;
  std::streambuf *const err = std::cerr.rdbuf(held.rdbuf());
  commandLine(argc, argv);
  for (const std::string &p : settings::problems(environ)) {
    problems.push_back(p);
  }
  readSettings();
  if (commandLineOk) {
    readInputs();
  }
  std::cerr.rdbuf(err);
  gr_io::failThrows() = false;
  if (!problems.empty()) {
    return report();
  }
  std::cerr << held.str() << std::flush;
  return work();
}
