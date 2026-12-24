// pd39_core13.h -- part 13 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 11604-12446 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

#include "pd39_slow_reroute.h"
#include "pd39_route.h"

// ---------------------------------------------------------------------------
// This file's own new mechanism: layer assignment. See the file header for
// the full derivation. Maps the already-converged 2D topology onto real
// layers (RealLayerPlan/RealUsage/assignSegmentLayer -- greedy, capacity-
// aware, via-cost-blind), then physically stitches any resulting layer
// mismatches together with real vias (a separate, unoptimized pass).
// ---------------------------------------------------------------------------

/// The real per-layer analogue of this file's own (inherited) 2D-collapsed
/// LayerPlan, which discards all real per-layer information. Built exactly
/// the way the pre-collapse routers built theirs (vroute.cpp/mroute.cpp's
/// own LayerPlan): a real layer is a horizontal candidate if hCapLayer[l]>0,
/// a vertical candidate if vCapLayer[l]>0 -- CLAUDE.md's "preferred
/// direction is expressed as zero capacity in the other direction" made
/// concrete. The empty-fallback branches reproduce the same degenerate-case
/// handling (route either direction on any layer) when a whole design
/// declares zero capacity in one direction on every layer.
struct RealLayerPlan {
  std::vector<int> hLayers, vLayers; ///< the layers with horizontal, and with vertical, capacity
  /// Reads the real layer plan off the grid's capacities.
  explicit RealLayerPlan(const RoutingGrid &g) {
    for (int l = 0; l < g.nLayers; ++l) {
      if (g.hCapLayer[l] > 0) {
        hLayers.push_back(l);
      }
      if (g.vCapLayer[l] > 0) {
        vLayers.push_back(l);
      }
    }
    if (hLayers.empty()) {
      for (int l = 0; l < g.nLayers; ++l) {
        hLayers.push_back(l);
      }
    }
    if (vLayers.empty()) {
      for (int l = 0; l < g.nLayers; ++l) {
        vLayers.push_back(l);
      }
    }
  }
};

/// Fresh, independent per-real-layer usage tracking -- this file's own
/// Usage/Prices are sized only for the synthetic 2D grid (h2dCount/
/// v2dCount) and cannot represent real per-layer state at all.
/// pd35route (memory): 4-byte counters (were 8): a layer edge's usage is a
/// few thousand at most; checkIndexWidth guards the index range.
struct RealUsage {
  std::vector<int32_t> h, v; ///< h and v: use per horizontal and per vertical layer edge
  /// The real usage of an empty grid.
  explicit RealUsage(const RoutingGrid &g) : h(g.hCount(), 0), v(g.vCount(), 0) {}
};

// ---------------------------------------------------------------------------
// This file's own new mechanism: a joint via-cost/capacity-aware tree DP,
// replacing fr5route's independent-per-segment-then-stitch approach. See
// the file header for the full derivation. Via capacity model adapted
// directly from mroute.cpp (mroute.cpp:173-202), the only existing
// via-capacity precedent in this project.
// ---------------------------------------------------------------------------

// Via sites, per adjacent real layer pair (l, l+1), indexed by the lower
// layer: nLayers-1 planes of nx*ny tiles each.
inline size_t viaIndex(const RoutingGrid &g, int x, int y, int lowerLayer) {
  return (static_cast<size_t>(lowerLayer) * g.ny + y) * g.nx + x;
}
inline size_t viaCount(const RoutingGrid &g) {
  return static_cast<size_t>(std::max(g.nLayers - 1, 0)) * g.ny * g.nx;
}

// The .gr format has no via capacity field -- derived from "via spacing"
// instead, the same 1D cross-section approximation the format already
// uses for wire capacity. Uniform across every (x,y) for a given layer
// pair (spacing and tile size are grid-wide constants), so one value per
// layer pair, not a dense per-tile array; only usage varies by tile.
inline std::vector<int> viaCapacityPerLayerPair(const RoutingGrid &g) {
  std::vector<int> cap;
  for (int l = 0; l + 1 < g.nLayers; ++l) {
    long long spacing = std::max(g.viaSpacing[l], g.viaSpacing[l + 1]);
    long long dim = std::min(g.tileW, g.tileH);
    cap.push_back(spacing > 0 ? static_cast<int>(std::max(1LL, dim / spacing))
                               : std::numeric_limits<int>::max() / 4);
  }
  return cap;
}

/// Real per-via-site usage, count-based (a flat +1 per crossing, matching
/// mroute.cpp's own convention -- via capacity is about physical site
/// count, not net width, unlike wire capacity).
struct RealViaUsage {
  std::vector<int32_t> usage; ///< pd35route: usage in 4 bytes (was 8)
  /// The via usage of an empty grid.
  explicit RealViaUsage(const RoutingGrid &g) : usage(viaCount(g), 0) {
    // Part 215 (review F5): charge logs keep via indices in 32 bits (rvuIdx); a grid with more via sites stops here
    if (usage.size() > std::numeric_limits<uint32_t>::max()) {
      fail("design too large: more than 2^32 via sites (charge logs keep via indices in 32 bits)");
    }
  }
};

// ---------------------------------------------------------------------------
// This file's own new mechanism: per-net charge logs, so a net's committed
// layer assignment (both the wire usage its chosen layers charged and the
// via usage its chosen stacks charged) can be undone and redone exactly,
// cheaply, without a geometry re-walk -- the missing piece every `fr`
// generation through fr7route lacked, since assignLayers wrote directly
// into ru.usage/rvu.usage with no record of which indices were touched.
// Mirrors kroute.cpp's own ChargeRecord/undoCharge (kroute.cpp:798-ish/
// 520-528), ported: kroute logs one record per charged wire-edge run,
// this logs one entry per charged array index (ru.h/ru.v index plus the
// exact amount added, since wire charges are width-dependent, not a flat
// +1; rvu.usage entries are always a flat +1 so a bare index suffices).
// ---------------------------------------------------------------------------
/// pd35route (memory): 8-byte charge entries (were 16) and 4-byte via
/// indices (were 8); every layer-edge and via-site index fits 32 bits on any
/// grid checkIndexWidth accepts.
struct ChargeEntry {
  uint32_t idx; ///< the edge's index (idx)
  int32_t amount; ///< the amount charged
};
/// What a net charges: wires and vias.
struct NetCharge {
  std::vector<ChargeEntry> ruH, ruV; ///< wire charges on horizontal and vertical edges (ru)
  std::vector<uint32_t> rvuIdx; ///< the via sites charged (rvu idx)
};

// Checks the index width: fails loudly on a grid whose layer-edge or via-site count does not fit
// the 32-bit indices above.
inline void checkIndexWidth(const RoutingGrid &g) {
  const size_t lim = std::numeric_limits<uint32_t>::max();
  if (g.hCount() >= lim || g.vCount() >= lim || viaCount(g) >= lim) {
    fail("grid too large for 32-bit layer-edge indices");
  }
}

// Part 264: layer assignment's and the 3D pattern pass's dynamic programs keep a via stack's covered layers as a
// 64-bit mask, so a design may have at most 64 layers (ISPD 2008 and 2024 designs have 6 to 10).
constexpr int kMaxLayers = 64;
inline void checkLayerCount(const RoutingGrid &g) {
  if (g.nLayers > kMaxLayers) {
    fail("the design has " + std::to_string(g.nLayers) + " layers; this router handles at most " +
         std::to_string(kMaxLayers));
  }
}

inline void undoCharge(RealUsage &ru, RealViaUsage &rvu, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    ru.h[e.idx] -= e.amount;
  }
  for (const ChargeEntry &e : c.ruV) {
    ru.v[e.idx] -= e.amount;
  }
  for (size_t idx : c.rvuIdx) {
    rvu.usage[idx] -= 1;
  }
}

/// pd33route: ISPD 2024 via demand (PD33ROUTE_VIA_DEMAND=1, the 2024 path
/// only; HISTORY_COST_SWEEP.md Part 103). The contest evaluator charges a
/// via between layers z and z+1 at GCell (x, y), for z >= 1, half a track
/// on each of the two layer-z GCells beside (x, y) along z's direction (a
/// full track on the one inside at the grid edge) -- unless the net has a
/// layer-z wire covering (x, y), endpoints included; each (x, y, z) at most
/// once per net. In toDesign's units (half tracks; GCell (x, y) on a
/// horizontal layer is edge (x,y)-(x+1,y)) that is 1 unit on each of the two
/// layer-z edges at tile (x, y), 2 on the one at the grid edge. Charged into
/// RealUsage with the net's wires, so layer assignment's overflow, its
/// reroute choice and its best-round rule all see it.
struct ViaDemandModel {
  bool on = false; ///< whether via demand is on
  std::vector<int> dir; ///< dir: the direction per layer: 0 horizontal, 1 vertical, -1 none
};
ViaDemandModel gViaDemand;
