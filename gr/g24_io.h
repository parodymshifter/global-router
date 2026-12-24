// g24_io.h
//
// The ISPD 2024 global routing format (.cap resources, .net netlist,
// GCell-coordinate solution): the readers, the mapping into the router's
// gr_io::Design, and the solution writer (roadmap step 3; ISPD24_FORMAT.md,
// HISTORY_COST_SWEEP.md Parts 102-103). Shared by g24_verify (the scorer,
// cross-checked against the contest evaluator), g24_bridge (the .gr
// bridge) and the native routers (pd33route on), so the format has one
// definition.
//
// The porting seam (CLAUDE.md): RoutingGrid stays format-agnostic. What the
// 2008 Design cannot hold -- non-uniform pitches, fractional capacities,
// per-layer overflow weights, layer directions, pins as sets of access
// points -- stays in the Resources / Net types here, for the router
// mechanisms that need it to read alongside the Design.
//
// The mapping (toDesign), identical to the Part 102 bridge's:
//   one tile per GCell; tile 10 x 10 at origin 0 (only so the router's
//   real-coordinate output maps back: GCell x -> 10x);
//   capacity in half tracks, floor(2 x tracks), so a net (minimum width 1 +
//   spacing 1 = 2) uses one track, the evaluator's demand unit; GCell
//   (x, y)'s capacity on a horizontal layer is edge (x,y)-(x+1,y)'s, on a
//   vertical layer edge (x,y)-(x,y+1)'s (the evaluator charges a wire's
//   run [lo, hi) to the GCells it leaves); 0 across the layer's direction
//   and on layer 0 (not routable); each layer's most common nonzero value
//   is its nominal capacity (Part 104: the router reads a layer's direction
//   from its nominal capacity, so a layer blocked in most GCells -- macros
//   on ariane's M2-M4 -- whose most common value is 0 must still get its
//   open value, or it is never a routing layer);
//   each pin at its first access point;
//   ISPD 2025 (HISTORY_COST_SWEEP.md Part 125): the same files with two
//   additions -- the .cap's second line ends with the score's four PPA
//   weights (WNS, TNS, power, overflow), and a pin line starts with the
//   pin's name and a timing value before its access points -- and a
//   solution in DEF units: GCell centres, layer names, vias one layer at a
//   time. A .cap with the weights is read as 2025 and written as 2025;
//   without them everything is as before;
//   optional reservation (Part 102, retired -- every setting was worse):
//   lower a layer-z edge by `reserve` half tracks per pin below z in each of
//   its two GCells, for z in 1..reserveLayers.

#pragma once

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <istream>
#include <limits>
#include <map>
#include <ostream>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "gr_io.h"

namespace g24 {

/// A routing layer.
struct Layer {
  std::string name; ///< its name
  int dir = 0; ///< 0 horizontal, 1 vertical
  double minLength = 0; ///< its shortest allowed wire (min length)
};

/// The routing resources of an ISPD 2024 / 2025 design.
struct Resources {
  int nLayers = 0, xSize = 0, ySize = 0; ///< the number of layers (n layers), and the grid's size in GCells (x size, y size)
  double unitLength = 0, unitVia = 0; ///< the cost of a unit of wire length and of a via (unit length, unit via)
  std::vector<double> overflowCost; ///< overflow cost per layer
  std::vector<long long> xPitch, yPitch; ///< the pitches (xPitch, yPitch) of the xSize-1 columns and ySize-1 rows of edges
  std::vector<Layer> layers; ///< the layers
  std::vector<double> cap; ///< (z * ySize + y) * xSize + x
  /// ISPD 2025 (Part 125): the .cap's PPA weights w1..w4 (WNS, TNS, power,
  /// overflow) when its second line has them; then solutions are written in
  /// DEF units, GCell (x, y) at (x * gcellDbu + gcellDbu / 2, ...).
  bool ppa = false;
  double ppaWeight[4] = {0, 0, 0, 0}; ///< the PPA weights w1..w4
  long long gcellDbu = 0; ///< the GCell's size in DEF units (gcell dbu)
  /// The capacity of GCell (x, y) on layer z.
  double capacity(int z, int x, int y) const {
    return cap[(static_cast<size_t>(z) * ySize + y) * xSize + x];
  }
};

/// An access point: a GCell where a pin can be reached.
struct Access {
  int x, y, z; ///< its GCell (x, y) and layer z
};
/// A net.
struct Net {
  std::string name; ///< its name
  std::vector<std::vector<Access>> pins; ///< its pins, each a list of access points
  /// ISPD 2025 (Part 125): timing[i] is the value a 2025 .net gives after
  /// pin i's name (NaN for a pin without one); empty for ISPD 2024 nets.
  std::vector<float> timing;
};

inline std::string trimEnd(std::string s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t')) {
    s.pop_back();
  }
  return s;
}

// ISPD 2025 (Part 125): the rest of the .cap's second line after the
// overflow costs -- nothing (2024) or the four PPA weights (2025).
inline bool parsePpaWeights(const std::string &rest, Resources &r, std::string &err) {
  std::istringstream ss(rest);
  std::vector<double> w;
  double v;
  while (ss >> v) {
    w.push_back(v);
  }
  ss.clear();
  std::string junk;
  if (ss >> junk) {
    err = "bad .cap cost line (unexpected '" + junk + "' after the overflow costs)";
    return false;
  }
  if (w.empty()) {
    return true;
  }
  if (w.size() != 4) {
    err = "bad .cap cost line: " + std::to_string(w.size()) +
          " values after the overflow costs (an ISPD 2025 .cap has the 4 PPA weights)";
    return false;
  }
  r.ppa = true;
  for (int k = 0; k < 4; ++k) {
    r.ppaWeight[k] = w[static_cast<size_t>(k)];
  }
  return true;
}

// ISPD 2025: solutions are in DEF units, so the GCells must be uniform
// squares; their size is the pitch.
inline bool setGcellDbu(Resources &r, std::string &err) {
  if (!r.ppa) {
    return true;
  }
  long long p = r.xPitch.empty() ? (r.yPitch.empty() ? 0 : r.yPitch[0]) : r.xPitch[0];
  for (long long q : r.xPitch) {
    if (q != p) {
      p = -1;
    }
  }
  for (long long q : r.yPitch) {
    if (q != p) {
      p = -1;
    }
  }
  if (p <= 0) {
    err = "ISPD 2025 .cap: GCell pitches are not one uniform size (needed for DEF-unit output)";
    return false;
  }
  r.gcellDbu = p;
  return true;
}

// ISPD 2025: a pin line may start "pin_name, value, " before its access
// list "[(z, x, y), ...]"; a 2024 line starts at "[(". Returns where the
// access list starts (0 without a prefix) and, if the prefix holds a value
// after its last comma, that value. (Pin names escape brackets as "\[",
// so "[(" first appears where the list starts.)
inline size_t pinLinePrefix(const std::string &line, bool &hasValue, double &value) {
  hasValue = false;
  size_t p = line.find("[(");
  if (p == std::string::npos || p == 0) {
    return 0;
  }
  std::string pre = line.substr(0, p);
  while (!pre.empty() && (pre.back() == ' ' || pre.back() == '\t' || pre.back() == ',')) {
    pre.pop_back();
  }
  size_t c = pre.rfind(',');
  if (c != std::string::npos) {
    const char *b = pre.c_str() + c + 1;
    char *e = nullptr;
    double v = std::strtod(b, &e);
    if (e != b) {
      while (*e == ' ' || *e == '\t') {
        ++e;
      }
      if (*e == '\0') {
        value = v;
        hasValue = true;
      }
    }
  }
  return p;
}

// ISPD 2025: keep net.timing aligned with net.pins once any pin has a value.
inline void notePinTiming(Net &n, bool hasValue, double value) {
  if (!hasValue && n.timing.empty()) {
    return;
  }
  n.timing.resize(n.pins.size() - 1, std::numeric_limits<float>::quiet_NaN());
  n.timing.push_back(hasValue ? static_cast<float>(value) : std::numeric_limits<float>::quiet_NaN());
}

// Part 155 (HISTORY_COST_SWEEP.md): blankText and the other strict checks both readers share, so the iostream readers (g24_verify)
// and the FastText ones (the routers) accept exactly the same files.
inline bool blankText(const std::string &t) {
  for (char c : t) {
    if (c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != '\v' && c != '\f') {
      return false;
    }
  }
  return true;
}
inline bool costOk(double v) { return std::isfinite(v) && v >= 0; }

// Checks the resource header: the .cap values after they are read: costs and weights finite and >= 0, pitches >= 1 (a zero-width GCell has
// no length), every layer's direction 0 or 1 (layer 0 included) and minimum length finite and >= 0.
inline bool checkResourceHeader(const Resources &r, std::string &err) {
  if (!costOk(r.unitLength) || !costOk(r.unitVia)) {
    err = "bad .cap cost line (the wire and via unit costs must be finite and >= 0)";
    return false;
  }
  for (int z = 0; z < r.nLayers; ++z) {
    if (!costOk(r.overflowCost[static_cast<size_t>(z)])) {
      err = "bad .cap overflow costs (layer " + std::to_string(z) + "'s must be finite and >= 0)";
      return false;
    }
  }
  for (int k = 0; k < 4; ++k) {
    if (!std::isfinite(r.ppaWeight[k])) {
      err = "bad .cap cost line (a PPA weight is not finite)";
      return false;
    }
  }
  return true;
}
inline bool checkPitch(long long p, const char *which, size_t i, std::string &err) {
  if (p >= 1) {
    return true;
  }
  err = std::string("bad .cap ") + which + " pitch (" + std::to_string(p) + " at GCell " + std::to_string(i) +
        "; pitches must be >= 1)";
  return false;
}
inline bool checkLayerLine(const Layer &L, int z, std::string &err) {
  if (L.dir != 0 && L.dir != 1) {
    err = "bad .cap layer line for layer " + std::to_string(z) + " (direction " + std::to_string(L.dir) +
          "; 0 horizontal or 1 vertical)";
    return false;
  }
  if (!costOk(L.minLength)) {
    err = "bad .cap layer line for layer " + std::to_string(z) + " (minimum length must be finite and >= 0)";
    return false;
  }
  return true;
}
inline bool checkCapacity(double c, int z, int x, int y, std::string &err) {
  if (costOk(c)) {
    return true;
  }
  err = "bad .cap capacity on layer " + std::to_string(z) + " at GCell (" + std::to_string(x) + ", " +
        std::to_string(y) + "): capacities must be finite and >= 0";
  return false;
}

/// Reads the pieces of an access list from a line, blanks allowed before each.
struct AccessListReader {
  const std::string &l; ///< the line (l)
  size_t i;             ///< the place in it, an index (i)

  /// Skips blanks: white space (ws).
  void ws() {
    while (i < l.size() && (l[i] == ' ' || l[i] == '\t')) {
      ++i;
    }
  }
  /// Reads an integer number (num) into v; false when there is none or it is too large.
  bool num(int &v) {
    ws();
    bool neg = false;
    if (i < l.size() && (l[i] == '+' || l[i] == '-')) {
      neg = l[i] == '-';
      ++i;
    }
    if (i >= l.size() || l[i] < '0' || l[i] > '9') {
      return false;
    }
    long long r = 0;
    while (i < l.size() && l[i] >= '0' && l[i] <= '9') {
      r = r * 10 + (l[i++] - '0');
      if (r > INT_MAX) {
        return false;
      }
    }
    v = static_cast<int>(neg ? -r : r);
    return true;
  }
  /// Reads the literal (lit) character c; false when it is not next.
  bool lit(char c) {
    ws();
    if (i < l.size() && l[i] == c) {
      ++i;
      return true;
    }
    return false;
  }
  /// Reads a comma, then a number (num).
  bool commaNum(int &v) { return lit(',') && num(v); }
  /// Reads an access point, "(z, x, y)".
  bool point(Access &a) { return lit('(') && num(a.z) && commaNum(a.x) && commaNum(a.y) && lit(')'); }
};

// Part 155: the .net grammar, strict, shared by NetStream and FastNetStream (so the verifier and the routers
// accept the same files). A net is its name on a line of its own (the evaluator's rule: no '(' or ')' and more
// than one character), then a line "(", then one line per pin -- "[(z, x, y), ...]", after "pin_name, value, "
// in ISPD 2025 -- then a line ")". Blank lines are allowed between records. Rejected, with the line: any other
// line; a pin outside a net's "( )"; a net with no pins; an access list that is not exactly integer (z, x, y)
// tuples separated by commas inside "[ ]" (the old readers stopped at the first value that did not fit and kept
// what came before); a file ending inside a net; a net name used twice (found at the end of the file:
// names are compared by a 128-bit hash, so a large netlist's names need not be kept).
inline bool parseAccessList(const std::string &l, size_t i, std::vector<Access> &pin, std::string &why) {
  AccessListReader in{l, i};
  if (!in.lit('[')) {
    why = "an access list must start with '['";
    return false;
  }
  if (in.lit(']')) {
    why = "pin with no access points";
    return false;
  }
  do {
    Access a;
    if (!in.point(a)) {
      why = "malformed access point (expected '(z, x, y)' with integers) at column " + std::to_string(in.i + 1);
      return false;
    }
    pin.push_back(a);
  } while (in.lit(','));
  if (!in.lit(']')) {
    why = "expected ',' or ']' after an access point at column " + std::to_string(in.i + 1);
    return false;
  }
  in.ws();
  if (in.i != l.size()) {
    why = "unexpected text after the access list at column " + std::to_string(in.i + 1);
    return false;
  }
  return true;
}

/// The grammar of a .net file, line by line.
class NetGrammar {
public:
  /// One line (trailing whitespace already trimmed): 1 when `out` is complete (its ")"), 0 to go on, -1 on an
  /// error (err set).
  int line(const std::string &l, Net &out, std::string &err) {
    ++lineNo_;
    size_t b = 0;
    while (b < l.size() && (l[b] == ' ' || l[b] == '\t')) {
      ++b;
    }
    if (b == l.size()) {
      return 0; // blank
    }
    if (state_ == kName) {
      return nameLine(l, out, err);
    }
    if (state_ == kOpen) {
      if (l.compare(b, std::string::npos, "(") != 0) {
        return fault(err, "net " + out.name + ": expected '(' after the net name, found '" + l + "'");
      }
      state_ = kPins;
      return 0;
    }
    return l.compare(b, std::string::npos, ")") == 0 ? closeLine(out, err) : pinLine(l, out, err);
  }
  /// At the end of the file: false (err set) if it ends inside a net or a name was used twice.
  bool end(const Net &out, std::string &err) {
    if (state_ != kName) {
      err = "line " + std::to_string(lineNo_) + ": the file ends inside net " + out.name;
      return false;
    }
    std::sort(names_.begin(), names_.end());
    for (size_t k = 1; k < names_.size(); ++k) {
      if (names_[k].first == names_[k - 1].first) {
        err = "the net names on lines " + std::to_string(names_[k - 1].second) + " and " +
              std::to_string(names_[k].second) + " are the same";
        return false;
      }
    }
    return true;
  }

private:
  using Hash = std::pair<uint64_t, uint64_t>;
  static Hash hashName(const std::string &s) {
    uint64_t a = 1469598103934665603ULL, b = 0x9e3779b97f4a7c15ULL;
    for (unsigned char c : s) {
      a = (a ^ c) * 1099511628211ULL;
      b = (b + c) * 0xff51afd7ed558ccdULL;
      b ^= b >> 29;
    }
    return {a, b ^ (s.size() * 0xc4ceb9fe1a85ec53ULL)};
  }
  /// A line where a net's name belongs: starts the net.
  int nameLine(const std::string &l, Net &out, std::string &err) {
    if (l.find('(') != std::string::npos || l.find(')') != std::string::npos || l.length() <= 1) {
      return fault(err, l.find('[') != std::string::npos ? "pin line before any net name"
                                                          : "expected a net name, found '" + l + "'");
    }
    out.name = l;
    out.pins.clear();
    out.timing.clear();
    nameLine_ = lineNo_;
    state_ = kOpen;
    return 0;
  }
  /// The line that closes a net, ")": the net is complete.
  int closeLine(const Net &out, std::string &err) {
    if (out.pins.empty()) {
      return fault(err, "net " + out.name + " has no pins");
    }
    names_.push_back({hashName(out.name), nameLine_});
    state_ = kName;
    return 1;
  }
  /// A pin's line: adds the pin to the net.
  int pinLine(const std::string &l, Net &out, std::string &err) {
    if (l.find('[') == std::string::npos) {
      return fault(err, "net " + out.name + ": expected a pin line or ')', found '" + l + "'");
    }
    bool hasValue = false;
    double value = 0;
    const size_t from = pinLinePrefix(l, hasValue, value); // ISPD 2025: skip "name, value, "
    std::vector<Access> pin;
    std::string why;
    if (!parseAccessList(l, from, pin, why)) {
      return fault(err, "net " + out.name + ": " + why);
    }
    out.pins.push_back(std::move(pin));
    notePinTiming(out, hasValue, value);
    return 0;
  }
  int fault(std::string &err, const std::string &what) {
    err = "line " + std::to_string(lineNo_) + ": " + what;
    return -1;
  }
  /// The state: what the next line must be
  enum State { kName, kOpen, kPins } state_ = kName;
  long long lineNo_ = 0, nameLine_ = 0;
  std::vector<std::pair<Hash, long long>> names_;
};

/// The evaluator's rule: a line with neither '(' nor ')' and more than one
/// character starts a net; a line with '[' is one pin, "(z, x, y)" access
/// tuples. NetStream reads one net at a time (Part 111: the cluster designs'
/// netlists are 2 GB, with 120-character names); readNets is a loop over it.
class NetStream {
public:
  /// A net stream over the open file in.
  explicit NetStream(std::istream &in) : in_(in) {}
  /// The next net into `out`; false at the end (err set on a format error; Part 155: NetGrammar's rules).
  bool next(Net &out, std::string &err) {
    std::string line;
    while (std::getline(in_, line)) {
      const int r = grammar_.line(trimEnd(line), out, err);
      if (r != 0) {
        return r > 0;
      }
    }
    grammar_.end(out, err);
    return false;
  }

private:
  std::istream &in_;
  NetGrammar grammar_;
};

/// pd37route (HISTORY_COST_SWEEP.md Part 117): readers for the same files
/// without iostream's per-value locale machinery (most of the input time on
/// the 2 GB cluster netlists). They accept the same text and produce the
/// same values as readResources / NetStream above, which stay as they are
/// (g24_verify keeps its own path):
///   - an integer is what `>> int` reads: whitespace, an optional sign,
///     digits; the first other character ends it, and none is a failure;
///   - a decimal is the run of [0-9+-.eE] after the whitespace, converted by
///     strtod -- the conversion iostream uses -- and must convert fully;
///   - a line is what std::getline gives (up to '\n', which is dropped).
class FastText {
public:
  /// A fast text reader with no file open.
  FastText() = default;
  FastText(const FastText &) = delete;
  FastText &operator=(const FastText &) = delete;
  /// Closes the file (fast text's destructor).
  ~FastText() {
    if (f_) {
      std::fclose(f_);
    }
  }
  /// Opens the file at `path`; false if it cannot be read.
  bool open(const std::string &path) {
    if (f_) { // a second open starts afresh (2026-11-24, code review F5: the old handle leaked)
      std::fclose(f_);
    }
    pos_ = len_ = 0;
    f_ = std::fopen(path.c_str(), "rb");
    return f_ != nullptr;
  }
  /// Reads an integer (read int); false if there is none.
  bool readInt(long long &v) {
    skipSpace();
    int c = peek();
    bool neg = false;
    if (c == '+' || c == '-') {
      neg = c == '-';
      get();
      c = peek();
    }
    if (c < '0' || c > '9') {
      return false;
    }
    long long r = 0;
    while (c >= '0' && c <= '9') {
      r = r * 10 + (c - '0');
      get();
      c = peek();
    }
    v = neg ? -r : r;
    return true;
  }
  /// Reads an integer that must fit an int.
  bool readInt(int &v) {
    long long w;
    if (!readInt(w) || w < INT_MIN || w > INT_MAX) {
      return false;
    }
    v = static_cast<int>(w);
    return true;
  }
  /// Reads a decimal number (read double); false if there is none.
  bool readDouble(double &v) {
    skipSpace();
    char tok[64];
    size_t n = 0;
    int c = peek();
    while (n + 1 < sizeof tok &&
           ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.' || c == 'e' || c == 'E')) {
      tok[n++] = static_cast<char>(c);
      get();
      c = peek();
    }
    if (n == 0) {
      return false;
    }
    tok[n] = 0;
    char *end = nullptr;
    v = std::strtod(tok, &end);
    return end == tok + n;
  }
  /// Reads one token, up to the next space; false at the end.
  bool readToken(std::string &t) {
    skipSpace();
    t.clear();
    int c = peek();
    while (c != EOF && !isSpace(c)) {
      t.push_back(static_cast<char>(c));
      get();
      c = peek();
    }
    return !t.empty();
  }
  /// Gets one line (getline) without its end; false at the end of the file.
  bool getline(std::string &line) {
    line.clear();
    bool any = false;
    while (true) {
      if (pos_ == len_ && !fill()) {
        return any;
      }
      any = true;
      const char *b = buf_.data() + pos_, *e = buf_.data() + len_;
      const char *nl = static_cast<const char *>(std::memchr(b, '\n', static_cast<size_t>(e - b)));
      if (nl) {
        line.append(b, nl);
        pos_ += static_cast<size_t>(nl - b) + 1;
        return true;
      }
      line.append(b, e);
      pos_ = len_;
    }
  }

private:
  static bool isSpace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
  bool fill() {
    if (!f_) {
      return false;
    }
    if (buf_.empty()) {
      buf_.resize(1 << 22);
    }
    len_ = std::fread(buf_.data(), 1, buf_.size(), f_);
    pos_ = 0;
    return len_ > 0;
  }
  int peek() {
    if (pos_ == len_ && !fill()) {
      return EOF;
    }
    return static_cast<unsigned char>(buf_[pos_]);
  }
  void get() { ++pos_; }
  void skipSpace() {
    while (true) {
      int c = peek();
      if (c == EOF || !isSpace(c)) {
        return;
      }
      get();
    }
  }
  FILE *f_ = nullptr;
  std::vector<char> buf_;
  size_t pos_ = 0, len_ = 0;
};

/** Gives a standard stream the reading calls FastText has, so one .cap reader serves both input paths. */
struct StdCapIn {
  std::istream &in; ///< in, the stream read from
  /** Reads an integer with the stream's own parsing. */
  template <class T>
  bool readInt(T &v) {
    return static_cast<bool>(in >> v);
  }
  /** Reads a floating-point number with the stream's own parsing. */
  bool readDouble(double &v) {
    return static_cast<bool>(in >> v);
  }
  /** Reads one whitespace-delimited token. */
  bool readToken(std::string &s) {
    return static_cast<bool>(in >> s);
  }
  /** Reads (gets) the rest of the current line. */
  bool getline(std::string &line) {
    return static_cast<bool>(std::getline(in, line));
  }
};

/** Reads the .cap header: the sizes, the cost line, the per-layer overflow costs and the optional weights line. */
template <class In>
bool readCapHeader(In &in, Resources &r, std::string &err) {
  if (!in.readInt(r.nLayers) || !in.readInt(r.xSize) || !in.readInt(r.ySize) || r.nLayers < 2 || r.xSize < 1 ||
      r.ySize < 1) {
    err = "bad .cap header (need nLayers >= 2, xSize >= 1, ySize >= 1)";
    return false;
  }
  {
    std::string rest;
    in.getline(rest);
    if (!blankText(rest)) {
      err = "bad .cap header (unexpected '" + trimEnd(rest.substr(rest.find_first_not_of(" \t"))) +
            "' after nLayers xSize ySize)";
      return false;
    }
  }
  if (!in.readDouble(r.unitLength) || !in.readDouble(r.unitVia)) {
    err = "bad .cap cost line";
    return false;
  }
  r.overflowCost.resize(r.nLayers);
  for (double &c : r.overflowCost) {
    if (!in.readDouble(c)) {
      err = "bad .cap overflow costs";
      return false;
    }
  }
  std::string rest;
  in.getline(rest);
  return parsePpaWeights(rest, r, err) && checkResourceHeader(r, err);
}

/** Reads the horizontal and vertical GCell pitches and derives the GCell sizes in database units. */
template <class In>
bool readCapPitches(In &in, Resources &r, std::string &err) {
  r.xPitch.resize(r.xSize - 1);
  r.yPitch.resize(r.ySize - 1);
  for (long long &p : r.xPitch) {
    if (!in.readInt(p)) {
      err = "bad .cap horizontal pitch";
      return false;
    } else if (!checkPitch(p, "horizontal", static_cast<size_t>(&p - r.xPitch.data()), err)) {
      return false;
    }
  }
  for (long long &p : r.yPitch) {
    if (!in.readInt(p)) {
      err = "bad .cap vertical pitch";
      return false;
    } else if (!checkPitch(p, "vertical", static_cast<size_t>(&p - r.yPitch.data()), err)) {
      return false;
    }
  }
  return setGcellDbu(r, err);
}

/** Reads layer `z`'s line (name, direction, minimum length) and its capacity table. */
template <class In>
bool readCapLayer(In &in, Resources &r, int z, std::string &err) {
  Layer &L = r.layers[z];
  if (!in.readToken(L.name) || !in.readInt(L.dir) || !in.readDouble(L.minLength)) {
    err = "bad .cap layer line for layer " + std::to_string(z);
    return false;
  }
  if (!checkLayerLine(L, z, err)) {
    return false;
  }
  for (int y = 0; y < r.ySize; ++y) {
    for (int x = 0; x < r.xSize; ++x) {
      double c;
      if (!in.readDouble(c)) {
        err = "short capacity table on layer " + std::to_string(z);
        return false;
      }
      if (!checkCapacity(c, z, x, y, err)) {
        return false;
      }
      r.cap[(static_cast<size_t>(z) * r.ySize + y) * r.xSize + x] = c;
    }
  }
  return true;
}

/** Reads a whole .cap text from `in` (a StdCapIn or a FastText); on failure returns false and sets `err`. */
template <class In>
bool readResourcesFrom(In &in, Resources &r, std::string &err) {
  if (!readCapHeader(in, r, err) || !readCapPitches(in, r, err)) {
    return false;
  }
  r.layers.resize(r.nLayers);
  r.cap.assign(static_cast<size_t>(r.nLayers) * r.ySize * r.xSize, 0.0);
  for (int z = 0; z < r.nLayers; ++z) {
    if (!readCapLayer(in, r, z, err)) {
      return false;
    }
  }
  std::string extra;
  if (in.readToken(extra)) {
    err = "bad .cap: unexpected '" + extra + "' after the last layer's capacity table";
    return false;
  }
  return true;
}

/** Reads a whole .cap stream into `r` with the standard stream's parsing. */
inline bool readResources(std::istream &in, Resources &r, std::string &err) {
  StdCapIn adapter{in};
  return readResourcesFrom(adapter, r, err);
}

// readResources over FastText (the same checks and messages).
inline bool readResourcesFast(FastText &in, Resources &r, std::string &err) {
  return readResourcesFrom(in, r, err);
}

/// NetStream over FastText: the same lines, through the same NetGrammar (Part 155).
class FastNetStream {
public:
  /// A fast net stream over the text in.
  explicit FastNetStream(FastText &in) : in_(in) {}
  /// Reads the next net into `out`; false at the end or on a format error (err).
  bool next(Net &out, std::string &err) {
    while (in_.getline(line_)) {
      line_ = trimEnd(std::move(line_));
      const int r = grammar_.line(line_, out, err);
      if (r != 0) {
        return r > 0;
      }
    }
    grammar_.end(out, err);
    return false;
  }

private:
  FastText &in_;
  std::string line_;
  NetGrammar grammar_;
};

inline bool readNets(std::istream &in, std::vector<Net> &nets, std::string &err) {
  NetStream ns(in);
  Net n;
  while (ns.next(n, err)) {
    nets.push_back(std::move(n));
  }
  return err.empty();
}

} // namespace g24

// The rest of the format code (toDesign, the writers, the converter) lives in g24_convert.h.
#include "g24_convert.h"
