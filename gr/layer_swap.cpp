// layer_swap.cpp -- swaps wires between layers on a finished ISPD 2025 route: layer_swap_count.py's swaps, compiled, for
// designs too large for it (HISTORY_COST_SWEEP.md Part 308).
//
//   python3 layer_swap_count.py DESIGN_DIR ROUTE GRAD.arcs ACTIVITY.mult --coef TABLE
//   ./layer_swap DESIGN.net ROUTE TABLE OUT [--rewrite]       |       ./layer_swap --selftest
//
// --rewrite: no swaps; every net is written afresh. The contest's tools must score that route exactly as the original:
// the check that the way nets are written changes nothing.
//
// Build: g++ -std=c++17 -O2 -ffp-contract=off -Wall -Wextra -o layer_swap layer_swap.cpp
// (-ffp-contract=off: the same arithmetic as Python's, so the same swaps and a byte-identical route)

#include "layer_swap_io.h"

#include <cmath>

/// The two hand-made wires of layer_swap_count.py's self-test: swapped, unless the vias cost more than the gain.
bool selftestSwap(double via, bool want) {
  Wires w;
  w.R.assign(5, 0.0);
  w.C = {9.0, 1.0, 5.0, 3.0, 5.0};
  w.um = 1.0;
  w.viaPrice = via;
  w.coef = {{2.0, 0.0}, {1.0, 0.0}};
  w.resize(2, 20);
  w.pins[1].push_back({4, 7, 1U});
  w.add(0, 3, 0, 7, 2, 6);
  w.add(1, 1, 0, 7, 0, 9);
  const double before = w.total();
  const auto [swaps, gain] = w.swapPass(0.0);
  int swapsWanted = 0;
  double gainWanted = 0, wireWanted = 0;
  if (want) {
    swapsWanted = 1;
    gainWanted = 8.0 - 6 * via;
    wireWanted = 8.0;
  }
  return swaps == swapsWanted && std::abs(gain - gainWanted) < 1e-9 && std::abs(before - w.total() - wireWanted) < 1e-9;
}

/// Reading one net's lines: collinear pieces merge, a pin midway on a wire is found, and the net is written back whole.
bool selftestNet() {
  Wires w;
  w.R.assign(5, 0.0);
  w.C.assign(5, 1.0);
  w.coef.resize(1);
  w.resize(1, 20);
  const std::vector<std::string> lines{"0 0 metal2 0 0 metal3", "0 0 metal3 10 0 metal3", "10 0 metal3 30 0 metal3",
                                       "0 0 metal1 0 0 metal2"};
  addPins(w, 0, {"a, -1e-10, [(0, 9, 9), (0, 0, 0)]", "b, 1e-10, [(2, 1, 0)]"}, addRuns(w, 0, lines, 10));
  std::ostringstream out;
  writeNet(out, w, 0, 10);
  return w.runs.size() == 1 && w.runs[0].hi == 3 && w.pins[0].size() == 2 && w.pins[0][1].layers == 4U &&
         out.str() == "5 5 metal3 15 5 metal3\n15 5 metal3 35 5 metal3\n5 5 metal1 5 5 metal2\n5 5 metal2 5 5 metal3\n";
}

/// The main program: reads the files, makes two passes of swaps and writes the route.
int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    const bool ok = selftestSwap(0.0, true) && selftestSwap(1.0, true) && selftestSwap(9.0, false) && selftestNet();
    std::cout << "SELF TEST " << (ok ? "PASS" : "FAIL") << "\n";
    return ok ? 0 : 1;
  }
  const bool rewrite = argc == 6 && std::string(argv[5]) == "--rewrite";
  if (argc != 5 && !rewrite) {
    stop("usage: layer_swap DESIGN.net ROUTE TABLE OUT [--rewrite] | --selftest");
  }
  Wires w;
  const int g = readTable(argv[3], w);
  readDesign(argv[1], argv[2], w, g);
  std::printf("%zu wires; modelled score of the wire %.5f\n", w.runs.size(), w.total());
  w.changed.assign(w.changed.size(), rewrite ? 1 : 0);
  for (int pass = 1; pass <= (rewrite ? 0 : 2); ++pass) {
    const auto [swaps, gain] = w.swapPass(w.viaPrice);
    std::printf("pass %d: %ld swaps, gain %.5f after vias\n", pass, swaps, gain);
  }
  std::printf("wire now %.5f; %ld nets rewritten\n", w.total(), writeRoute(argv[2], argv[4], w, g));
  return 0;
}
