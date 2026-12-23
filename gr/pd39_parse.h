// pd39_parse.h -- readers of one setting's text, used by pd39route's settings parsers (Part 290, clone pass). Each leaves
// `out` as it is when the setting is unset (null), and returns false with a message that names the setting when the
// text is not a value it takes. Included once, by pd39route.cpp, before the routing code.
#pragma once

/// Parses a flag: "0" or "1" (01).
inline bool parseFlag01(const char *v, const char *name, bool &out, std::string &err) {
  if (!v) {
    return true;
  }
  const std::string e(v);
  if (e != "0" && e != "1") {
    err = std::string(name) + " must be 0 or 1 (got '" + e + "')";
    return false;
  }
  out = e == "1";
  return true;
}

/// Parses a bounded integer in [lo, hi]; `range` is how the message states the values allowed.
inline bool parseBounded(const char *v, const char *name, long lo, long hi, const std::string &range, int &out,
                  std::string &err) {
  if (!v) {
    return true;
  }
  char *end = nullptr;
  const long x = std::strtol(v, &end, 10);
  if (end == v || *end != '\0' || x < lo || x > hi) {
    err = std::string(name) + " must be an integer " + range + " (got '" + v + "')";
    return false;
  }
  out = static_cast<int>(x);
  return true;
}

/// Reads an integer of at least lo (and at most 1000000).
inline bool parseAtLeast(const char *v, const char *name, int lo, int &out, std::string &err) {
  return parseBounded(v, name, lo, 1000000, ">= " + std::to_string(lo), out, err);
}

/// One word a setting takes and the value it stands for.
template <class E> struct Word {
  const char *text; ///< the word's text
  E value; ///< the value it stands for
};

/// Reads one of two words.
template <class E>
bool parseWord(const char *v, const char *name, const Word<E> &a, const Word<E> &b, E &out, std::string &err) {
  if (!v) {
    return true;
  }
  const std::string m(v);
  if (m != a.text && m != b.text) {
    err = std::string(name) + " must be " + a.text + " or " + b.text + " (got '" + m + "')";
    return false;
  }
  out = m == a.text ? a.value : b.value;
  return true;
}
