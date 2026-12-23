// pd39_run_readers.h -- the readers pd39route's settings steps share (Part 290, clone pass): each reads one setting by
// its name and leaves the target alone when the setting is unset; a bad value goes through fail(), which the calling
// step() reports. Not a standalone header: pd39_run.h includes it before RouterRun.
#pragma once

/// A whole number from lo to hi, written in full; `what` completes the message "<name> must be ...".
inline long long wholeNumber(const char *name, const char *v, long long lo, long long hi, const std::string &what) {
  char *end = nullptr;
  const long long n = std::strtoll(v, &end, 10);
  if (!*v || *end || n < lo || n > hi) {
    fail(std::string(name) + " must be " + what + " (got '" + v + "')");
  }
  return n;
}

/// Reads a whole number from lo to hi; an empty value is an error.
inline void readWhole(const char *name, long long lo, long long hi, const std::string &what, int &out) {
  if (const char *v = settings::get(name); v) {
    out = static_cast<int>(wholeNumber(name, v, lo, hi, what));
  }
}

/// Reads a whole number from lo to hi; an empty value counts as unset.
template <class T> void readWholeOrEmpty(const char *name, long long lo, long long hi, const std::string &what, T &out) {
  if (const char *v = settings::get(name); v && *v) {
    out = static_cast<T>(wholeNumber(name, v, lo, hi, what));
  }
}

/// Reads a switch: exactly 0 or 1.
inline void readFlag(const char *name, bool &out) {
  if (const char *v = settings::get(name); v) {
    const std::string sv(v);
    if (sv != "0" && sv != "1") {
      fail(std::string(name) + " must be 0 or 1 (got '" + sv + "')");
    }
    out = sv == "1";
  }
}

/// Reads a real number.
inline void readReal(const char *name, double &out) {
  if (const char *v = settings::get(name); v) {
    out = settings::realValue(name, v);
  }
}

/// Reads a whole number of any size an int holds.
inline void readInt(const char *name, int &out) {
  if (const char *v = settings::get(name); v) {
    out = settings::intValue(name, v);
  }
}

/// Reads an old-style switch: anything but 0 turns it on.
inline void readNotZero(const char *name, bool &out) {
  if (const char *v = settings::get(name); v) {
    out = std::string(v) != "0";
  }
}

/// Reads a history rule: mult or ratio; any other word leaves the default.
inline void readHistMode(const char *name, HistMode &out) {
  const char *v = settings::get(name);
  const std::string word = v ? v : "";
  if (word == "mult") {
    out = HistMode::kMultiplicative;
  } else if (word == "ratio") {
    out = HistMode::kRatio;
  }
}

/// Reads a trace dump's "prefix,every" and checks that its first file, prefix.0.bin, can be written.
template <class Dump, class CanWrite> void readDump(const char *name, Dump &dump, CanWrite canWrite) {
  const char *v = settings::get(name);
  if (!v || !*v) {
    return;
  }
  const std::string sv(v), label(name);
  const size_t c = sv.rfind(',');
  if (c == std::string::npos || c == 0) {
    fail(label + " must be prefix,every (got '" + sv + "')");
  }
  dump.prefix = sv.substr(0, c);
  canWrite(dump.prefix + ".0.bin", name);
  dump.every = settings::longValue((label + " (every)").c_str(), sv.substr(c + 1).c_str());
  if (dump.every <= 0) {
    fail(label + ": every must be >= 1 (got '" + sv + "')");
  }
}
