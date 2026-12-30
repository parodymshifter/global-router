// pd39_slow_probe_state.h -- Part 321: the settings of the slow tier's probe, and the journal of the prices a path raises. The probe
// changes one supposed cause at a time, to test why the best keep-or-put-back rule depends on the price. Included once, by
// pd39_core03.h, before the searches; not a standalone header. pd39_slow_probe.h holds what the probe does.
#pragma once

/// What PD39ROUTE_SLOW_PROBE switches on: words separated by commas.
struct SlowProbeSettings {
  bool on = false;       ///< whether the probe is on at all (its counts are then traced)
  bool stale = false;    ///< stale: the present-demand price reads the usage as it was at the round's start
  bool freeze = false;   ///< freeze: the history stops growing when the slow tier starts
  bool forget = false;   ///< forget: a reroute that is put back also gives back the rise of the rising price
  bool mark = false;     ///< mark: a reroute that is put back adds history to the edges it would have overfilled
  double jump = 0;       ///< jump:X: the present-demand price rises by X on an edge the net would overfill
  std::string histIn;    ///< histin:FILE: the slow tier starts with this file's history and round count
  std::string histOut;   ///< histout:FILE: the slow tier writes its last history and round count here
};
SlowProbeSettings gSlowProbe;

/// Sets the flag a word without a value names; false when it names none ("count" alone changes nothing).
inline bool setSlowProbeFlag(const std::string &name, SlowProbeSettings &p) {
  const std::pair<const char *, bool *> flags[] = {{"stale", &p.stale}, {"freeze", &p.freeze}, {"forget", &p.forget}, {"mark", &p.mark}};
  for (const auto &[known, flag] : flags) {
    if (name == known) {
      *flag = true;
      return true;
    }
  }
  return name == "count";
}

/// Reads one word of the probe's setting; false when it is not one.
inline bool parseSlowProbeWord(const std::string &word, SlowProbeSettings &p) {
  const size_t colon = word.find(':');
  if (colon == std::string::npos) {
    return setSlowProbeFlag(word, p);
  }
  const std::string name = word.substr(0, colon), value = word.substr(colon + 1);
  if (name == "jump") {
    char *end = nullptr;
    p.jump = std::strtod(value.c_str(), &end);
    return !value.empty() && !*end && std::isfinite(p.jump) && p.jump > 0 && p.jump <= 1e6;
  }
  if (value.empty()) {
    return false;
  }
  if (name == "histin") {
    p.histIn = value;
    return true;
  }
  if (name == "histout") {
    p.histOut = value;
    return true;
  }
  return false;
}

/// Reads the probe's setting; false, with `out` unchanged, on an unknown word or a bad value.
inline bool parseSlowProbe(const std::string &text, SlowProbeSettings &out) {
  SlowProbeSettings p;
  p.on = true;
  std::stringstream words(text + ",");
  for (std::string word; std::getline(words, word, ',');) {
    if (!parseSlowProbeWord(word, p)) {
      return false;
    }
  }
  out = p;
  return true;
}

/// One edge's price before a path raised it.
struct PriceWas {
  bool horizontal; ///< whether the edge is horizontal
  size_t edge;     ///< the edge's index
  double price;    ///< its price before
};

/// Where commitPath notes the prices it is about to raise; null (always, without the probe's `forget`): nowhere.
std::vector<PriceWas> *gPriceJournal = nullptr;

/// Notes the prices of the edges of charge c.
inline void journalPrices(const RoutingGrid &g, const Prices &pr, const ChargeRecord &c) {
  for (int i = c.a; i < c.b; ++i) {
    const size_t e = c.horizontal ? g.hIndex(i, c.cross, c.layer) : g.vIndex(c.cross, i, c.layer);
    gPriceJournal->push_back({c.horizontal, e, c.horizontal ? pr.h[e] : pr.v[e]});
  }
}
