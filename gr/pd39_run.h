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

struct RouterRun {
  // ---- the command line ----
  std::string prog = "pd39route";
  bool g24Mode = false;
  std::string inGr, inCap, inNet, outPath;
  bool commandLineOk = true;
  // ---- every problem found before the work, in the order found ----
  std::vector<std::string> problems;
  bool timingFilesSkipped = false;
  template <class F> void step(F &&f) {
    try {
      f();
    } catch (const std::runtime_error &e) { // gr_io::Failure, gr_io::InputError
      problems.push_back(e.what());
    }
  }
  static void outputOk(const std::string &path, const char *what) {
    if (const std::string why = outputProblem(path); !why.empty()) {
      fail(std::string(what) + ": cannot write " + path + " (" + why + ")");
    }
  }
  static void folderOk(const std::string &path, const char *what) {
    if (const std::string why = folderProblem(path); !why.empty()) {
      fail(std::string(what) + ": cannot write into the folder " + path + " (" + why + ")");
    }
  }
  // ---- the settings (readSettings): main()'s locals before Part 216, with the same defaults ----
  int maxFastRounds = 60, maxSlowRounds = 150;
  double epsilon = 0.02;
  double histStep = 0.05;
  double histFactor = 1.1;
  HistMode histMode = HistMode::kAdditive;
  int streakThreshold = 1;
  bool scaleByOverflow = false;
  bool relaxEnabled = true;
  double ratioExponent = 1.0;
  double exponentEscalation = 0.0;
  bool useMSMV = true;
  bool useSteinerize = true;
  bool useExactSteiner = true;
  int maxExactPins = 8;
  BoxGrowth box;
  CostSettings cost;
  LaMode laMode{};
  const char *laFrom = nullptr;
  RegionSettings region;
  RefineSettings refine;
  AcceptMode accept{};
  bool twoDOnly = false;
  double viaWeight = 1.0;
  HistKnobs viaKnobs;
  int viaRounds = 60;
  int viaPatience = 20;
  HistKnobs wireKnobs;
  bool align = false;                     ///< ISPD 2024: PD33ROUTE_AP
  std::vector<double> timingK, layerR, layerC;  ///< ISPD 2025: PD39ROUTE_TIMING_LAYERS, _LAYER_R, _LAYER_C
  double powerK = 0;                      ///< ISPD 2025: PD39ROUTE_POWER_LAYERS
  bool skipGiant = false;                 ///< ISPD 2008: PD39ROUTE_SKIP_GIANT
  PatternStageSettings pattern;
  bool slowPieces = false;
  long long stopAt = -1;
  std::string lowMem = "auto";
  std::string priceSeedPath;
  bool laPins = true;
  RebuildSettings rebuild;
  WlSettings wl;
  bool vcapB = true;
  bool fallbackParallel = false;
  bool reclaimFallback = false;
  double costRel = 0.0;
  ReclaimSettings reclaimFb; ///< the fallback's path B reclaim (PD16ROUTE_RECLAIM not read there)
  bool bFirst = false;
  long long aMax = -1;
  ReclaimSettings reclaim; ///< the stand-alone reclaim pass
  const char *forcedReport = nullptr;
  int forcedSide = 16, forcedSpots = 8;
  const char *netTimes = nullptr;
  std::string slowTaskPath;
  // ---- the inputs (readInputs) and the work ----
  std::chrono::steady_clock::time_point t0;
  G24Input g24In;
  Design d;
  RunReport rep;

  int run(int argc, char **argv);
  void commandLine(int argc, char **argv);
  void readSettings(); ///< runs the groups below in order (R4)
  void readSettingsGroup1();
  void readSettingsGroup1a();
  void readSettingsGroup1b();
  void readSettingsGroup1c();
  void readSettingsGroup1d();
  void readSettingsGroup1e();
  void readSettingsGroup2();
  void readSettingsGroup2a();
  void readSettingsGroup2b();
  void readSettingsGroup2c();
  void readSettingsGroup2d();
  void readSettingsGroup3();
  void readSettingsGroup3a();
  void readSettingsGroup3b();
  void readSettingsGroup3c();
  void readSettingsGroup3d();
  void readSettingsGroup3e();
  void readSettingsGroup4();
  void readSettingsGroup4a();
  void readSettingsGroup4b();
  void readSettingsGroup4c();
  void readSettingsGroup4d();
  void readSettingsGroup4e();
  void readSettingsGroup5();
  void readSettingsGroup5a();
  void readSettingsGroup5b();
  void readSettingsGroup5c();
  void readSettingsGroup5d();
  void readSettingsGroup5e();
  void readSettingsGroup6();
  void readSettingsGroup6a();
  void readSettingsGroup6b();
  void readSettingsGroup6c();
  void readSettingsGroup7();
  void readSettingsGroup7a();
  void readSettingsGroup7b();
  void readSettingsGroup7c();
  void readSettingsGroup7d();
  void readSettingsGroup7e();
  void readSettingsExpMult();
  void readRegionBatchChildren();
  void printRegionBatch(int B, int sp);
  void readSettingsGroup8();
  void readSettingsGroup8a();
  void readSettingsGroup8b();
  void readSettingsGroup8c();
  void readSettingsGroup8d();
  void readSettingsGroup8e();
  void readSettingsGroup9();
  void readInputs();
  bool readG24Input(bool settingsOk);
  bool readGrInput();
  void readTimingFiles();
  void readTimingSlackFile();
  void classifyTiming();
  void scaleTimingStrength(double &worst);
  void readTimingBenefit();
  void readTimingMult();
  void readTimingRows();
  void readTimingTree();
  void readLaFirst();
  void readPowerMult();
  void buildG24ScoreModel();
  void readExtraInputs();
  void openSlowTaskDump();
  void routeTwoD();
  void printFallbackReport(const FallbackReport &fr);
  void runReclaimFallback(RegionReport &regRep, RefineReport &refRep);
  void reclaimAndRegion(RegionReport &regRep);
  void refineRebuildWl(RefineReport &refRep);
  void assignLayers(ViaNegotiationReport &viaRep);
  void writeSolutionFile();
  void writeNetTimes();
  void reportTraces();
  void reportRounds(const RefineReport &refRep);
  void reportVia(const ViaNegotiationReport &viaRep);
  int report() const;
  int work();
};

inline void RouterRun::commandLine(int argc, char **argv) {
  if (argc > 0 && argv[0]) {
    prog = argv[0];
  }
  std::vector<std::string> a(argv + 1, argv + argc);
  auto bad = [&](const std::string &m) {
    problems.push_back(m);
    commandLineOk = false;
  };
  for (const std::string &s : a) {
    if (s.size() > 1 && s[0] == '-') {
      bad("unknown option " + s + " (--selftest and --settings are given alone; a routing run takes file names only)");
    }
  }
  if (!commandLineOk) {
    return;
  }
  if (a.size() == 2) {
    inGr = a[0];
    outPath = a[1];
  } else if (a.size() == 3) {
    g24Mode = true;
    inCap = a[0];
    inNet = a[1];
    outPath = a[2];
  } else {
    bad(std::to_string(a.size()) + (a.size() == 1 ? " argument" : " arguments") + " given; a run takes 2 (ISPD 2008: "
        "design.gr solution.route) or 3 (ISPD 2024 / 2025: design.cap design.net solution)");
    return;
  }
  const std::vector<std::pair<const char *, const std::string *>> ins =
      g24Mode ? std::vector<std::pair<const char *, const std::string *>>{{"the .cap file", &inCap},
                                                                         {"the .net file", &inNet}}
              : std::vector<std::pair<const char *, const std::string *>>{{"the .gr file", &inGr}};
  for (const auto &[what, path] : ins) {
    if (const std::string why = inputProblem(*path); !why.empty()) {
      bad(std::string("cannot read ") + what + " " + *path + ": " + why);
    }
  }
  if (const std::string why = outputProblem(outPath); !why.empty()) {
    problems.push_back("cannot write the solution " + outPath + ": " + why); // the inputs can still be checked
  }
  for (const auto &[what, path] : ins) {
    if (sameFile(*path, outPath)) {
      bad("the solution " + outPath + " is " + what + " (it would be overwritten)");
    }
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
