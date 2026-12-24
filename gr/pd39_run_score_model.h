// pd39_run_score_model.h -- RouterRun::buildG24ScoreModel(): the ISPD 2024 score's tables, built from the design (split out of
// pd39_run_inputs.h in Part 299). Included once, by pd39_run_inputs.h; not a standalone header.
#pragma once

/// The boundary GCells' idle loss (Part 222; see ScoreModel), the score's floor.
inline double boundaryFloor(const g24::Resources &res, const RoutingGrid &g) {
  double floor = 0;
  for (int z = 1; z < res.nLayers; ++z) {
    if (res.layers[z].dir == 0) {
      for (int y = 0; y < g.ny; ++y) {
        floor += res.overflowCost[z] * g24Loss(0, res.capacity(z, g.nx - 1, y));
      }
    } else {
      for (int x = 0; x < g.nx; ++x) {
        floor += res.overflowCost[z] * g24Loss(0, res.capacity(z, x, g.ny - 1));
      }
    }
  }
  return floor;
}

/// Calls onH(edge, capacity) for every horizontal edge of layer z, and onV for every vertical one.
template <class OnH, class OnV> void forEachLayerCapacity(const g24::Resources &res, const RoutingGrid &g, int z, OnH onH, OnV onV) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      onH(g.hIndex(x, y, z), res.capacity(z, x, y));
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      onV(g.vIndex(x, y, z), res.capacity(z, x, y));
    }
  }
}

/// pd35route (memory): the capacities as a table of the distinct ones and a 1-byte index per edge.
inline void indexCapacities(const g24::Resources &res, const RoutingGrid &g, std::map<double, int> &distinct) {
  gScore.capTable.clear();
  for (auto &kv : distinct) {
    kv.second = static_cast<int>(gScore.capTable.size());
    gScore.capTable.push_back(kv.first);
  }
  gScore.capIdxH.assign(g.hCount(), static_cast<uint8_t>(distinct[0.0]));
  gScore.capIdxV.assign(g.vCount(), static_cast<uint8_t>(distinct[0.0]));
  for (int z = 1; z < res.nLayers; ++z) {
    forEachLayerCapacity(res, g, z, [&](size_t e, double c) { gScore.capIdxH[e] = static_cast<uint8_t>(distinct[c]); },
                         [&](size_t e, double c) { gScore.capIdxV[e] = static_cast<uint8_t>(distinct[c]); });
  }
}

/// The capacities stored per edge, for a design with too many distinct ones to index.
inline void storeCapacities(const g24::Resources &res, const RoutingGrid &g) {
  gScore.capH.assign(g.hCount(), 0.0);
  gScore.capV.assign(g.vCount(), 0.0);
  for (int z = 1; z < res.nLayers; ++z) {
    forEachLayerCapacity(res, g, z, [&](size_t e, double c) { gScore.capH[e] = c; }, [&](size_t e, double c) { gScore.capV[e] = c; });
  }
}

// The ISPD 2024 score model: the capacity tables and the boundary floor the router's own score reads.
inline void RouterRun::buildG24ScoreModel() {
  const g24::Resources &res = g24In.res;
  gScore.unitLength = res.unitLength;
  gScore.xPitch = res.xPitch;
  gScore.yPitch = res.yPitch;
  gScore.w = res.overflowCost;
  gScore.unitVia = res.unitVia;
  gScore.boundaryFloor = boundaryFloor(res, d.grid);
  std::map<double, int> distinct{{0.0, 0}}; // the distinct capacities, 0.0 for layer 0 included
  for (double c : res.cap) {
    distinct.emplace(c, 0);
  }
  if (distinct.size() <= 256) {
    indexCapacities(res, d.grid, distinct);
    buildLossTable(); // pd36route
  } else {
    storeCapacities(res, d.grid);
  }
}
