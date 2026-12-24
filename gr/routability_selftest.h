// The routability self test: figures worked out by hand on a three-net design and on fields of known spectrum.
// Part of routability.cpp: included once into its translation unit (Teamscale file-size split, Part 286).
#pragma once

namespace selftest {
static int failures = 0;
static void check(bool c, const std::string &what) {
  std::cout << (c ? "  ok   " : "  FAIL ") << what << "\n";
  if (!c) {
    ++failures;
  }
}
/** The three-net design the checks below are worked out on. */
Design tinyDesign() {
  // 4 x 3 tiles, 2D capacity 4 per edge (one layer each way, width 1 +
  // spacing 1 -> 2 per net: two nets per edge). Net a: (0,0)-(3,0), span 3,
  // all in row 0: each horizontal edge of row 0 gets 2 / 1 = 2. Net b:
  // (0,0)-(3,2): w 3 h 2 -> each horizontal edge in rows 0-2 gets 2 / 3,
  // each vertical edge in columns 0-3 gets 2 / 4. Row 0's horizontal edges:
  // 2 + 0.667 = 2.667 of 4. Demand = (3 + 5) x 2 = 16; capacity: 9
  // horizontal + 8 vertical edges x 4 = 68 -> util 16 / 68.
  const char *gr = "grid 4 3 2\nvertical capacity 0 4\nhorizontal capacity 4 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\n"
                   "num net 3\na 0 2 1\n5 5 1\n35 5 1\nb 1 2 1\n5 5 1\n35 25 1\nc 2 2 1\n15 15 1\n15 15 1\n0\n";
  const char *tmp = "routability_selftest.gr";
  {
    std::ofstream o(tmp);
    o << gr;
  }
  Design d = gr_io::readGr(tmp);
  std::remove(tmp);
  return d;
}

/** Checks the congestion features on the tiny design. */
void checkFeatures(const Design &d) {
  rt::Features f = rt::analyze(d);
  check(f.nets == 2, "two routable nets (c's pins share one tile)");
  check(std::abs(f.util - 16.0 / 68.0) < 1e-12, "util = 16 / 68");
  check(f.rudyOver == 0 && std::abs(f.rudyP999 - 2.0 / 3.0) < 1e-9,
        "RUDY: the busiest edges (row 0) at (2 + 2/3) / 4 = 0.667, none over");
  // Tile (0,0) holds a pin of both nets; both leave it: demand 4 against its
  // two existing edges (right and up) 4 + 4 = 8 -> 0.5.
  check(std::abs(f.escMax - 0.5) < 1e-12 && f.escOver1 == 0, "pin escape: tile (0,0) 4 / 8 = 0.5, the maximum");
}

/** Checks the Part 130 difficulty predictors, the Steiner length and the Gini coefficient. */
void checkPredictors(const Design &d) {
  // Part 130. Pins: a 2, b 2, c 2 (c's two in one GCell). Nets in >= 2
  // GCells: a and b, both with boxes over 25% of the 12 GCells (a 4, b 12).
  rt::Extra x = rt::analyzeExtra(d);
  check(x.pins == 6 && std::abs(x.pinDensity - 0.5) < 1e-12 && x.nets == 2 && x.bigNets == 2 && x.regions == 0,
        "predictors: 6 pins over 12 GCells; both multi-GCell nets cover > 25% of the die and are left out");
  check(std::abs(x.ppnMean - 2.0) < 1e-12 && x.ppnShare2 == 1.0 && x.ppnSkew == 0.0, "predictors: every net has 2 pins");
  check(std::abs(x.rsmtPerNetAll - 4.0) < 1e-12, "predictors: Steiner length a 3, b 5 -> 4 per net");
  // A plus shape: the spanning tree is 6, the Steiner tree (through the
  // centre) 4. Three points: half the box perimeter.
  check(rt::rsmtLength({{0, 1}, {2, 1}, {1, 0}, {1, 2}}) == 4, "Steiner tree: plus shape 4 (spanning tree 6)");
  check(rt::rsmtLength({{0, 0}, {4, 1}, {2, 5}}) == 9 && rt::rsmtLength({{0, 0}, {3, 4}}) == 7,
        "Steiner tree: 3 points = half perimeter 9, 2 points = distance 7");
  check(x.layers == 2 && x.layersH == 1 && x.layersV == 1 && std::abs(x.tracksH - 2.0 * 9 / 12) < 1e-12,
        "layers: one horizontal, one vertical; horizontal tracks per GCell 9 edges x 2 / 12 GCells");
  check(std::abs(rt::gini({1, 1, 1, 1})) < 1e-12 && std::abs(rt::gini({0, 0, 0, 4}) - 0.75) < 1e-12,
        "Gini: equal values 0, all in one of four 0.75");
}

/** Checks the spectrum on the small fields whose answer is known: a wave, a constant and white noise. */
void checkSmallSpectra() {
  const int n = 256;
  std::vector<double> wave(n * n), flat(n * n, 2.0), noise(n * n);
  const double pi = std::acos(-1.0);
  for (int y = 0; y < n; ++y) {
    for (int x = 0; x < n; ++x) {
      wave[y * n + x] = 1 + 0.5 * std::sin(2 * pi * x / 32.0);
    }
  }
  unsigned st = 12345;
  for (double &v : noise) {
    st = st * 1103515245u + 12345u;
    v = (st >> 8) / double(1 << 24);
  }
  rt::Spectrum w = rt::spectrumOf(wave, n, n), f0 = rt::spectrumOf(flat, n, n), wn = rt::spectrumOf(noise, n, n);
  check(w.ok && std::abs(w.len - 32) < 3 && w.large < 0.01 && w.small < 0.01,
        "spectrum: a 32-GCell wave -> mean wavelength ~32 (" + std::to_string(w.len) + "), none above 64 or below 8");
  check(!f0.ok, "spectrum: a constant field has no spectrum");
  check(wn.ok && std::abs(wn.slope) < 0.3 && wn.len < 8, "spectrum: white noise -> flat (slope " +
                                                            std::to_string(wn.slope) + "), short wavelengths");
}

/** Checks the spectrum on large dies, which are averaged down before the transform. */
void checkLargeSpectra() {
  const double pi = std::acos(-1.0);
  std::vector<double> big(2400 * 1800);
  for (int y = 0; y < 1800; ++y) {
    for (int x = 0; x < 2400; ++x) {
      big[y * 2400 + x] = 1 + std::sin(2 * pi * x / 300.0);
    }
  }
  rt::Spectrum bg = rt::spectrumOf(big, 2400, 1800);
  check(bg.ok && bg.scale == 3 && bg.smallOk && bg.small < 0.01 && std::abs(bg.len - 300) < 30 && bg.large > 0.9,
        "spectrum: a 2400 x 1800 die is averaged by 3 (shortest wavelength 6 GCells); its 300-GCell wave is found (" +
            std::to_string(bg.len) + ")");
  std::vector<double> huge(4800 * 100, 1.0);
  for (int x = 0; x < 4800; ++x) {
    huge[50 * 4800 + x] = 3.0;
  }
  rt::Spectrum hg = rt::spectrumOf(huge, 4800, 100);
  check(hg.ok && hg.scale == 5 && !hg.smallOk, "spectrum: averaged by 5, wavelengths under 8 GCells are not reported");
}

/// Part 300: a 2024 design reads; the same design with an access point outside the grid is refused.
static void testPinOutsideGridIsRefused() {
  const std::string cap = "routability_selftest.cap", net = "routability_selftest.net";
  std::ofstream(cap) << "2 3 2\n1 4 10 20\n5 6\n8\nM1 0 0\n0 0 0\n0 0 0\nM2 0 1\n1 1 1\n1 1 1\n";
  auto reads = [&](const char *lastPin) {
    std::ofstream(net) << "netA\n(\n[(0, 0, 0)]\n[" << lastPin << "]\n)\n";
    Design d;
    return readContestDesign(cap.c_str(), net.c_str(), d) && d.nets.size() == 1;
  };
  check(reads("(0, 2, 1)"), "2024 reader: a design whose pins are on the grid reads");
  check(!reads("(0, 3, 1)") && !reads("(0, 2, 2)") && !reads("(0, -1, 0)"), "2024 reader: a pin outside the grid is refused");
  std::remove(cap.c_str());
  std::remove(net.c_str());
}

int run() {
  std::cout << "routability self test\n";
  const Design d = tinyDesign();
  checkFeatures(d);
  checkPredictors(d);
  checkSmallSpectra(); // Part 139: the spectrum on fields whose answer is known
  checkLargeSpectra();
  testPinOutsideGridIsRefused();
  std::cout << "\n" << (failures == 0 ? "SELF TEST PASS" : "SELF TEST FAIL") << "\n";
  return failures == 0 ? 0 : 1;
}
} // namespace selftest
