// pd39_core12.h -- part 12 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 10760-11603 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

/// A two-pin piece of the pattern stage.
struct PatternStage2DPiece {
  int net; ///< the net's index
  Point a, b; ///< its two ends, a and b
  std::vector<int> edges; ///< encoded tile edges: (h ? 0 : 1) + 2 * index
};

/// The pattern stage's times by phase, in seconds (PD37ROUTE_BATCH_TRACE).
struct PatternTimes {
  double scan = 0, color = 0, rip = 0, refresh = 0, solve = 0, commit = 0, round = 0, best = 0; ///< scan for overflow, color the batches, rip up, refresh the costs, solve, commit, end the round, copy the best

  /// The seconds since t, which moves to now (one lap).
  static double lap(std::chrono::steady_clock::time_point &t) {
    const auto t1 = std::chrono::steady_clock::now();
    const double s = std::chrono::duration<double>(t1 - t).count();
    t = t1;
    return s;
  }

  /// Prints the times.
  void print() const {
    std::cerr << "pattern stage trace: scan " << scan << " s, coloring " << color << " s, rip-up " << rip << " s, refresh " << refresh
              << " s, solve " << solve << " s, commit " << commit << " s, round end " << round << " s, best copy " << best << " s\n";
  }
};

#include "pd39_pattern_stage.h"
