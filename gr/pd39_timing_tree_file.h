// pd39_timing_tree_file.h -- reads PD39ROUTE_TIMING_TREE's file (Part 227), split out of pd39_core14.h in Part 299. Included once, by
// pd39_core14.h, at the place the code used to stand; not a standalone header.
#pragma once

/// Reads a timing-tree file line by line; the first problem stops it and goes into err.
struct TimingTreeReader {
  const std::string &path;             ///< the file's path
  const size_t nNets;                  ///< the design's number of nets
  TimingTree &tt;                      ///< what is filled in (the timing tree)
  std::string &err;                    ///< the problem (error)
  const std::vector<size_t> *pinCount; ///< per net: its number (count) of pins, or null
  std::string line = {};               ///< the line being read
  size_t lineNo = 0;                   ///< its number (no)

  /// Notes a bad line; always false.
  bool bad(const std::string &what) {
    err = path + ":" + std::to_string(lineNo) + ": " + what + ", got '" + line + "'";
    return false;
  }
  /// Reads the header line.
  bool readHeader(std::istringstream &ls) {
    std::string w, extra;
    if (!(ls >> w) || w != "tree" || !timingTreeNumber(ls, tt.um) || !timingTreeNumber(ls, tt.kp) || (ls >> extra) ||
        !(tt.um > 0) || tt.kp < 0) {
      return bad("expected the header 'tree <GCell width in um, > 0> <kp >= 0>'");
    }
    return true;
  }
  /// Reads one net's line.
  bool readNet(std::istringstream &ls) {
    long long idx = -1;
    TimingTree::Entry e;
    double m = -1;
    if (!(ls >> idx) || idx < 0 || static_cast<size_t>(idx) >= nNets || !timingTreeNumber(ls, e.knet) || !(e.knet > 0) ||
        !timingTreeNumber(ls, e.rdrv) || e.rdrv < 0 || !timingTreeNumber(ls, m) || m < 1 || m != std::floor(m) || m > 1e6) {
      return bad("expected '<net index 0.." + std::to_string(nNets - 1) +
                 "> <knet > 0> <R_drv >= 0> <sinks >= 1>' and the sinks");
    }
    if (tt.of[static_cast<size_t>(idx)] >= 0) {
      return bad("net " + std::to_string(idx) + " listed twice");
    }
    e.s0 = static_cast<uint32_t>(tt.sinks.size());
    if (!readSinks(ls, static_cast<size_t>(idx), static_cast<long long>(m))) {
      return false;
    }
    e.s1 = static_cast<uint32_t>(tt.sinks.size());
    tt.of[static_cast<size_t>(idx)] = static_cast<int32_t>(tt.entries.size());
    tt.entries.push_back(e);
    return true;
  }
  /// Reads net idx's n sinks, whose criticalities must sum to 1.
  bool readSinks(std::istringstream &ls, size_t idx, long long n) {
    double critSum = 0;
    for (long long k = 0; k < n; ++k) {
      TimingTree::Sink sk{};
      if (!timingTreeIndex(ls, sk.pin) || sk.pin < 1 || !timingTreeNumber(ls, sk.cap) || !timingTreeNumber(ls, sk.crit) ||
          sk.cap < 0 || sk.crit < 0) {
        return bad("sink " + std::to_string(k + 1) + " of " + std::to_string(n) +
                   ": expected '<pin >= 1> <cap >= 0> <crit >= 0>'");
      }
      if (pinCount && static_cast<size_t>(sk.pin) >= (*pinCount)[idx]) {
        return bad("sink pin " + std::to_string(sk.pin) + " of net " + std::to_string(idx) + ", which has " +
                   std::to_string((*pinCount)[idx]) + " pins");
      }
      critSum += sk.crit;
      tt.sinks.push_back(sk);
    }
    if (std::string extra; ls >> extra) {
      return bad("text after the last sink");
    }
    if (std::fabs(critSum - 1.0) > 1e-3) {
      return bad("the sinks' crit sums to " + std::to_string(critSum) + ", not 1");
    }
    return true;
  }
};

inline bool loadTimingTree(const std::string &path, size_t nNets, TimingTree &tt, std::string &err,
                    const std::vector<size_t> *pinCount = nullptr) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  loadTimingTreePart1(nNets, tt);
  TimingTreeReader r{path, nNets, tt, err, pinCount};
  bool header = false;
  while (std::getline(in, r.line)) {
    ++r.lineNo;
    if (r.line.empty() || r.line[0] == '#') {
      continue;
    }
    std::istringstream ls(r.line);
    if (!(header ? r.readNet(ls) : r.readHeader(ls))) {
      return false;
    }
    header = true;
  }
  if (!header) {
    r.lineNo = 0;
    r.line = "";
    return r.bad("no 'tree <um> <kp>' header");
  }
  return true;
}
