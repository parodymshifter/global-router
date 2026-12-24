// pd39_settings_checks.h -- the checks built on pd39_settings.h's table: name lookup, strict number parsing, the environment
// checks (unknown names, the launcher's seal), the ignored-setting report and `pd39route --settings`. Split out of
// pd39_settings.h (Part 286, Teamscale: the file was over 750 source lines); included at the end of that file, so no
// include elsewhere changes.
#pragma once

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <limits>
#include <ostream>
#include <string>
#include <vector>
#include "gr_io.h"

// The settings' checks. environ: declared in pd39_settings.h, which includes this file.

namespace settings {

/// The name of a setting's kind, as the messages give it.
inline const char *kindName(Kind k) {
  switch (k) {
  case Kind::Flag: return "flag";
  case Kind::OnIfSet: return "on-if-set";
  case Kind::Int: return "int";
  case Kind::Real: return "real";
  case Kind::Number: return "number";
  case Kind::List: return "list";
  case Kind::Text: return "text";
  case Kind::File: return "file";
  }
  return "?";
}

// Finds the table entry for a name (the part of "NAME=value" before '=' when len is given), or nullptr.
inline const Info *find(const char *name, size_t len = std::string::npos) {
  if (len == std::string::npos) {
    len = std::strlen(name);
  }
  size_t lo = 0, hi = kCount;
  while (lo < hi) {
    const size_t mid = (lo + hi) / 2;
    int c = std::strncmp(kTable[mid].name, name, len);
    if (c == 0 && kTable[mid].name[len] != '\0') {
      c = 1; // the table's name is longer: it sorts after
    }
    if (c == 0) {
      return &kTable[mid];
    }
    if (c < 0) {
      lo = mid + 1;
    } else {
      hi = mid;
    }
  }
  return nullptr;
}

// A setting's value as the environment gives it (nullptr when unset). Reading a name the table does not have is a
// router bug, not an input problem: it stops the run at once (so a new setting cannot skip the table).
inline const char *get(const char *name) {
  if (!find(name)) {
    gr_io::fail(std::string("internal: setting ") + name + " is read but not listed in pd39_settings.h");
  }
  return std::getenv(name);
}

// The prefix a name is grouped under: up to and including the first "ROUTE_", or "GR_"; empty if neither.
inline std::string prefixOf(const char *name, size_t len) {
  const std::string s(name, len);
  if (s.compare(0, 3, "GR_") == 0) {
    return "GR_";
  }
  const size_t p = s.find("ROUTE_");
  return p == std::string::npos ? std::string() : s.substr(0, p + 6);
}

inline bool knownPrefix(const std::string &prefix) {
  if (prefix.empty()) {
    return false;
  }
  for (const Info &i : kTable) {
    if (std::strncmp(i.name, prefix.c_str(), prefix.size()) == 0) {
      return true;
    }
  }
  return false;
}

// Edit distance (insert, delete, replace, swap of neighbours), for the nearest-name suggestion.
inline size_t distance(const std::string &a, const std::string &b) {
  const size_t n = a.size(), m = b.size();
  std::vector<std::vector<size_t>> d(n + 1, std::vector<size_t>(m + 1));
  for (size_t i = 0; i <= n; ++i) {
    d[i][0] = i;
  }
  for (size_t j = 0; j <= m; ++j) {
    d[0][j] = j;
  }
  for (size_t i = 1; i <= n; ++i) {
    for (size_t j = 1; j <= m; ++j) {
      d[i][j] = std::min({d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1)});
      if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
        d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
      }
    }
  }
  return d[n][m];
}

// The known setting nearest to an unknown name, if it is near enough to be a likely misspelling; else "".
inline std::string nearest(const std::string &name) {
  std::string best;
  size_t bd = std::numeric_limits<size_t>::max();
  for (const Info &i : kTable) {
    const size_t dd = distance(name, i.name);
    if (dd < bd) {
      bd = dd;
      best = i.name;
    }
  }
  return bd <= std::max<size_t>(2, name.size() / 6) ? best : std::string();
}

// Strict parsing: the whole text a number (surrounding spaces and tabs allowed), in range, finite.
inline bool parseInt(const char *s, long long &out) {
  if (!s) {
    return false;
  }
  while (*s == ' ' || *s == '\t') {
    ++s;
  }
  if (!*s) {
    return false;
  }
  char *end = nullptr;
  errno = 0;
  const long long v = std::strtoll(s, &end, 10);
  if (end == s || errno == ERANGE) {
    return false;
  }
  while (*end == ' ' || *end == '\t') {
    ++end;
  }
  if (*end) {
    return false;
  }
  out = v;
  return true;
}

inline bool parseReal(const char *s, double &out) {
  if (!s) {
    return false;
  }
  while (*s == ' ' || *s == '\t') {
    ++s;
  }
  if (!*s) {
    return false;
  }
  char *end = nullptr;
  errno = 0;
  const double v = std::strtod(s, &end);
  if (end == s || errno == ERANGE || !std::isfinite(v)) {
    return false;
  }
  while (*end == ' ' || *end == '\t') {
    ++end;
  }
  if (*end) {
    return false;
  }
  out = v;
  return true;
}

// A setting's value parsed strictly; a bad value stops the run naming the setting.
inline long long longValue(const char *name, const char *v) {
  long long x = 0;
  if (!parseInt(v, x)) {
    gr_io::fail(std::string(name) + " must be a whole number (got '" + (v ? v : "") + "')");
  }
  return x;
}

inline int intValue(const char *name, const char *v) {
  const long long x = longValue(name, v);
  if (x < std::numeric_limits<int>::min() || x > std::numeric_limits<int>::max()) {
    gr_io::fail(std::string(name) + " is out of range (got '" + v + "')");
  }
  return static_cast<int>(x);
}

/// A setting's whole number, or `fallback` when it is unset.
inline int intOr(const char *name, int fallback) {
  const char *v = get(name);
  return v ? intValue(name, v) : fallback;
}

inline double realValue(const char *name, const char *v) {
  double x = 0;
  if (!parseReal(v, x)) {
    gr_io::fail(std::string(name) + " must be a number (got '" + (v ? v : "") + "')");
  }
  return x;
}

inline const char *envValue(char *const *envp, const char *name);

/// The parts of text between separators sep, empty ones included (split at each).
inline std::vector<std::string> splitAt(const std::string &text, char sep) {
  std::vector<std::string> parts;
  for (size_t a = 0, b; a <= text.size(); a = b + 1) {
    b = std::min(text.find(sep, a), text.size());
    parts.push_back(text.substr(a, b - a));
  }
  return parts;
}

// Part 258 (the user, 2026-12-12: no leaked settings): a launcher that builds the router's environment from nothing
// (gr/settings_env.py) lists the settings it gave in GR_SETTINGS_SEAL. Every setting the run sees must be listed, and
// every listed name must be a setting that is set -- anything else came from somewhere the launcher did not mean.
inline std::vector<std::string> sealProblems(char *const *envp) {
  std::vector<std::string> out;
  const char *seal = envValue(envp, "GR_SETTINGS_SEAL");
  if (!seal) {
    return out;
  }
  std::vector<std::string> sealed = splitAt(seal, ',');
  sealed.erase(std::remove(sealed.begin(), sealed.end(), std::string()), sealed.end());
  const auto isSealed = [&](const char *n) { return std::find(sealed.begin(), sealed.end(), n) != sealed.end(); };
  for (const Info &i : kTable) {
    if (std::strcmp(i.name, "GR_SETTINGS_SEAL") != 0 && envValue(envp, i.name) && !isSealed(i.name)) {
      out.push_back(std::string(i.name) + " is set but not in GR_SETTINGS_SEAL: the launcher did not give it (a "
                    "variable left in the environment?)");
    }
  }
  for (const std::string &x : sealed) {
    if (!find(x.c_str())) {
      out.push_back("GR_SETTINGS_SEAL lists " + x + ", which is not a setting");
    } else if (!envValue(envp, x.c_str())) {
      out.push_back("GR_SETTINGS_SEAL lists " + x + ", which is not set");
    }
  }
  return out;
}

/// Whether text is a whole number that an int holds.
inline bool isInt(const char *text) {
  long long x = 0;
  return parseInt(text, x) && x >= std::numeric_limits<int>::min() && x <= std::numeric_limits<int>::max();
}

/// Adds to out what is wrong with value v of setting i: its kind, or not one of its allowed words.
inline void valueProblems(const Info &i, const char *v, std::vector<std::string> &out) {
  const std::string val(v), name(i.name);
  if (i.kind == Kind::Flag && val != "0" && val != "1") {
    out.push_back(name + " must be 0 or 1 (got '" + val + "')");
  }
  if (i.kind == Kind::OnIfSet && val != "1") {
    out.push_back(name + " is on when set: set it to 1, or leave it unset for off (got '" + val + "')");
  }
  if (i.allowed) {
    const std::vector<std::string> words = splitAt(i.allowed, '|');
    if (std::find(words.begin(), words.end(), val) == words.end()) {
      std::string list = i.allowed;
      std::replace(list.begin(), list.end(), '|', '/');
      out.push_back(name + " must be one of " + list + " (got '" + val + "')");
    }
  }
  double r = 0;
  if (i.kind == Kind::Int && !isInt(v)) {
    out.push_back(name + " must be a whole number (got '" + val + "')");
  } else if (i.kind == Kind::Real && !parseReal(v, r)) {
    out.push_back(name + " must be a number (got '" + val + "')");
  }
}

// Every problem with an environment (an envp-style array): unknown names under a known prefix, Int / Real settings
// whose value does not parse, and (Part 258) settings that differ from the launcher's seal. Empty when all is well.
inline std::vector<std::string> problems(char *const *envp) {
  std::vector<std::string> out = sealProblems(envp);
  for (char *const *e = envp; e && *e; ++e) {
    const char *eq = std::strchr(*e, '=');
    if (!eq) {
      continue;
    }
    const size_t len = static_cast<size_t>(eq - *e);
    const Info *i = find(*e, len);
    if (!i) {
      if (knownPrefix(prefixOf(*e, len))) {
        const std::string name(*e, len), near = nearest(name);
        out.push_back("unknown setting " + name + (near.empty() ? std::string() : " (did you mean " + near + "?)"));
      }
      continue;
    }
    valueProblems(*i, eq + 1, out);
  }
  return out;
}

// Checks the environment at the start of a routing run: stop on any problem, listing them all.
inline void checkEnvironment(char *const *envp = environ) {
  const std::vector<std::string> p = problems(envp);
  if (p.empty()) {
    return;
  }
  std::string msg = p.size() == 1 ? p[0] : std::to_string(p.size()) + " settings problems:";
  if (p.size() > 1) {
    for (const std::string &s : p) {
      msg += "\n  " + s;
    }
  }
  gr_io::fail(msg + "\n(pd39route --settings lists every setting)");
}

// The value an envp-style array gives name, or nullptr.
inline const char *envValue(char *const *envp, const char *name) {
  const size_t n = std::strlen(name);
  for (char *const *e = envp; e && *e; ++e) {
    if (std::strncmp(*e, name, n) == 0 && (*e)[n] == '=') {
      return *e + n + 1;
    }
  }
  return nullptr;
}

/// Why setting n cannot act, from its parent settings: all switched off, or none set; empty when it can.
inline std::string parentsProblem(char *const *envp, const Need &n) {
  if (!n.parents) {
    return "";
  }
  bool allOff = true, any = false;
  std::string list;
  for (const std::string &p : splitAt(n.parents, '|')) {
    const char *pv = envValue(envp, p.c_str());
    allOff &= pv && n.off && std::strcmp(pv, n.off) == 0;
    any |= pv && *pv;
    list += (list.empty() ? "" : n.off ? " and " : " or ") + p + (n.off ? std::string("=") + n.off : "");
  }
  if (n.off) { // a stage switched off: every parent set to `off`
    return allOff ? "has no effect with " + list + " (" + n.why + ")" : "";
  }
  return any ? "" : "acts only when " + list + " is set, and it is not (" + n.why + ")";
}

// Every set setting the run will ignore, as "NAME=value: reason". format: 0 an ISPD 2008 design, 1 an ISPD 2024 /
// 2025 one, -1 unknown (`--settings`: the format rule is then left out).
inline std::vector<std::string> ignored(char *const *envp, int format) {
  std::vector<std::string> out;
  for (const Need &n : kNeeds) {
    const char *v = envValue(envp, n.child);
    if (!v || !*v) {
      continue;
    }
    const std::string head = std::string(n.child) + "=" + v + ": ";
    if (n.g24Only && format == 0) {
      out.push_back(head + "read only for an ISPD 2024 / 2025 design (.cap .net), and this is an ISPD 2008 one (" +
                    n.why + ")");
      continue;
    }
    if (const std::string why = parentsProblem(envp, n); !why.empty()) {
      out.push_back(head + why);
    }
  }
  return out;
}

// Prints for `pd39route --settings`: the table, with the value of every setting the environment sets.
inline void print(std::ostream &os, char *const *envp = environ) {
  size_t w = 0;
  for (const Info &i : kTable) {
    w = std::max(w, std::strlen(i.name));
  }
  size_t set = 0;
  for (const Info &i : kTable) {
    const char *v = std::getenv(i.name);
    set += v != nullptr;
    os << std::left << std::setw(static_cast<int>(w) + 2) << i.name << std::setw(11) << kindName(i.kind) << i.meaning
       << "  [default: " << kDefaults[&i - kTable].value << "]";
    if (v) {
      os << "  [set: " << v << "]";
    }
    os << "\n";
  }
  os << kCount << " settings, " << set << " set in this environment\n";
  for (const std::string &s : problems(envp)) {
    os << "problem: " << s << "\n";
  }
  for (const std::string &s : ignored(envp, -1)) { // Part 257 (the input format is not known here)
    os << "ignored: " << s << "\n";
  }
}


} // namespace settings
