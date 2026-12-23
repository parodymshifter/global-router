// Part 289: the region stage's exponential multipliers. Not a standalone header: pd39_selftest.h includes it.
#pragma once

/// A price grows by exp(rate x excess) over capacity, decays under it, and stays within its bounds.
inline void testExpMultiplierStep() {
  std::vector<double> lam{1.0, 1.0, 1.0, 1.0, 1.0};
  const std::vector<int> use{12, 8, 10, 1000000, 0};
  const std::vector<int> cap{10, 10, 10, 0, 1000000};
  advanceExpMultiplier(lam, use, cap, 0.5);
  check(std::abs(lam[0] - std::exp(1.0)) < 1e-12, "exponential multiplier grows over capacity");
  check(std::abs(lam[1] - std::exp(-1.0)) < 1e-12 && lam[2] == 1.0, "decays under capacity, holds at it");
  check(lam[3] == kExpMultCeil && lam[4] == kExpMultFloor, "stays within its bounds on a huge excess or slack");
}

/// The setting's text: rate, or rate and start price; everything else is refused and changes nothing.
inline void testExpMultiplierParse() {
  ExpMult m;
  check(parseExpMult("0.05", m) && m.rho == 0.05 && m.start == 0.1, "rate alone keeps the default start");
  check(parseExpMult("0.2,0.5", m) && m.rho == 0.2 && m.start == 0.5, "rate and start both read");
  for (const char *bad : {"", "x", "-1", "0.1,0", "0.1,", "0.1,0.2,3", "nan", "0.1x"}) {
    check(!parseExpMult(bad, m) && m.rho == 0.2, std::string("exponential multiplier refuses '") + bad + "'");
  }
}

/// Part 289's tests.
inline void testExpMultiplier() {
  testExpMultiplierStep();
  testExpMultiplierParse();
}
