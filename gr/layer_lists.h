// layer_lists.h -- which layers have horizontal and which have vertical capacity, shared by the routers' layer plans (Part 299).
#pragma once

#include "gr_io.h"
#include <vector>

/// Every layer number, 0 to n - 1.
inline std::vector<int> allLayers(int n) {
  std::vector<int> layers;
  for (int l = 0; l < n; ++l) {
    layers.push_back(l);
  }
  return layers;
}

/// Lists the layers with horizontal capacity in h and those with vertical in v; every layer when a design declares none.
inline void listLayers(const gr_io::RoutingGrid &g, std::vector<int> &h, std::vector<int> &v) {
  for (int l = 0; l < g.nLayers; ++l) {
    if (g.hCapLayer[l] > 0) {
      h.push_back(l);
    }
    if (g.vCapLayer[l] > 0) {
      v.push_back(l);
    }
  }
  if (h.empty()) {
    h = allLayers(g.nLayers);
  }
  if (v.empty()) {
    v = allLayers(g.nLayers);
  }
}
