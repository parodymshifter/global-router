// prim_length.h -- the length of a minimum spanning tree by Prim's algorithm, O(k^2) (Part 290, clone pass: one copy
// for grdiag's detour figures and pd39route's detour trace).
#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>
#include <vector>

/// The minimum spanning tree length of k points, dist(i, j) being the distance between two of them; 0 below 2 points.
template <class Dist> long long primLength(size_t k, Dist dist) {
  if (k < 2) {
    return 0;
  }
  std::vector<long long> best(k, std::numeric_limits<long long>::max());
  std::vector<char> in(k, 0);
  best[0] = 0;
  long long total = 0;
  for (size_t it = 0; it < k; ++it) {
    size_t u = k;
    for (size_t i = 0; i < k; ++i) {
      if (!in[i] && (u == k || best[i] < best[u])) {
        u = i;
      }
    }
    in[u] = 1;
    total += best[u];
    for (size_t i = 0; i < k; ++i) {
      if (!in[i]) {
        best[i] = std::min(best[i], static_cast<long long>(dist(i, u)));
      }
    }
  }
  return total;
}
