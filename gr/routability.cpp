// routability.cpp -- pre-route measurements of how hard a layout is to
// route, from the input files alone (HISTORY_COST_SWEEP.md Parts 101, 130).
// An analysis tool, not a router: nothing here routes anything.
//
//   routability <benchmark.gr>                (ISPD 2008)
//   routability <design.cap> <design.net>     (ISPD 2024 / 2025; each pin at
//                                              its first access point)
//   either, preceded by --net-times FILE      (Part 131: per-net routing time
//                                              from pd39route's PD39ROUTE_NET_TIMES)
//   routability --selftest
//
// Prints one line of key=value features:
//   nets, tiles: counts (non-giant nets with pins in >= 2 tiles).
//   util: total estimated demand / total 2D capacity, demand = sum over
//     nets of their pin bounding box half-perimeter x (minWidth + layer-1
//     spacing) -- the wire every net needs at least.
//   rudy_*: RUDY-style estimate per 2D edge. Each net spreads its
//     horizontal crossings uniformly over the rows of its pin bounding box
//     (each horizontal edge inside it gets amount / height) and its
//     vertical ones over the columns (amount / width); summed over nets and
//     divided by the edge's 2D capacity: rudy_p99 and rudy_p999 (99th and
//     99.9th percentile ratio over edges with capacity), rudy_over (share of
//     edges above 1.0), rudy_excess (sum over edges of max(0, estimate -
//     capacity) in units of the default net amount).
//   esc_*: pin escape -- for every tile, the demand of the nets that have
//     a pin in it and a pin outside it, over the 2D capacity of its four
//     edges (cutbound's cut ratio for a 1 x 1 rectangle); esc_max, esc_p999,
//     esc_over1 (tiles above 1.0: overflow forced there), esc_over09.
//   cut3_*: the same for every 3 x 3 block of tiles: cut3_max, cut3_over1.
//   long_share: share of nets whose half-perimeter exceeds 10% of the die's
//     half-perimeter.
// Part 139 (the congestion spectrum): a per-GCell field -- the larger of the
//   GCell's mean horizontal and mean vertical RUDY ratio over its edges
//   with capacity -- block-averaged by s so neither side exceeds 1024,
//   mean removed, Hann-windowed, zero-padded to N x N (N a power of two),
//   2D FFT, power radially averaged over integer wavenumbers k = 1..N/2
//   (wavelength N s / k GCells):
//   spec_len: power-weighted mean wavenumber, as a wavelength in GCells;
//   spec_rel: spec_len over the die's side (sqrt of GCells);
//   spec_large / spec_small: shares of the field's power at wavelengths
//     > 64 GCells / < 8 GCells (spec_small only when s < 4 resolves it);
//   spec_slope: least-squares slope of log power on log k over k = 2..N/4.
//   xs_*: the same for the excess field max(0, ratio - 1) (absent when
//   nothing exceeds capacity). spec_scale: s.
// Part 130 (difficulty predictors; areas in GCells, the routing grid's
// cells; "nets" below are nets with pins in >= 2 GCells unless noted):
//   pins, pin_density: pins of every net with >= 2 pins, and per GCell.
//   pin_per_htrack, pin_per_vtrack: pins per track of horizontal (vertical)
//     2D routing capacity, summed over the die.
//   row_cv, col_cv: coefficient of variation (std / mean) of pins per GCell
//     row and per column -- how unevenly pins spread vertically / across.
//   ppn_mean, ppn_median, ppn_p90, ppn_p99, ppn_max, ppn_skew, ppn_share2,
//     ppn_share10: pins per net (nets with >= 2 pins), its sample skewness,
//     and the shares of 2-pin nets and nets with >= 10 pins.
//   big_nets, big_share: nets whose pin bounding box covers > 25% of the
//     die's GCells; left out of everything below.
//   regions, region_top: connected regions of the union of the remaining
//     nets' bounding boxes (GCells joined edge to edge), and the largest
//     region's share of those nets' pins.
//   reg{4,8,16}_cv, _maxmean, _gini: the die cut into k x k equal regions;
//     the spread of their pin densities (pins / GCells).
//   reg{4,8,16}_span2: share of the remaining nets with pins in more than
//     2 of those regions.
//   rsmt_per_net, rsmt_per_gcell, rsmt_per_track: total rectilinear Steiner
//     tree length (GCell steps) of the remaining nets, per net, per GCell
//     of the die, and per track of 2D capacity; rsmt_per_net_all with every
//     net. The tree: exact for 2-3 pin GCells, otherwise a rectilinear
//     minimum spanning tree improved by Steiner points (each node's best
//     median point, repeated until nothing improves; within a few percent).
//   pv_mean, pv_p99, pv_max: pins per GCell that holds at least one pin.
// Part 131, with --net-times (nets with pins in >= 2 GCells; a net's time is
// its total over every stage that worked on it, on whichever thread):
//   nt_mean_us, nt_cv, nt_p50_us, nt_p90_us, nt_p99_us, nt_max_ms: per-net
//     time -- mean, coefficient of variation, percentiles, maximum;
//   nt_top1_share: the slowest 1% of nets' share of all net time;
//   nt_step_mean_us, nt_step_cv: each net's time per GCell step of its own
//     Steiner tree -- mean and coefficient of variation;
//   nt_loglen_corr: Pearson correlation of log time with log Steiner length;
//   nt_share_pattern, _maze, _layer, _3d: each kind's share of net time.
//   layers, layers_h, layers_v: routing layers with any capacity (in each
//     direction); tracks_h, tracks_v: 2D routing tracks per GCell, summed
//     over layers (the supply each GCell offers in each direction).

#include <algorithm>
#include <climits>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <cmath>
#include <cstring>
#include <numeric>

#include "g24_io.h"
#include "gr_io.h"

using gr_io::Design;
using gr_io::RoutingGrid;

/// The measurements (rt: routability).
namespace rt {

/// A net's pin box (net box).
struct NetBox {
  int x0, y0, x1, y1; ///< its corners, (x0, y0) and (x1, y1)
  long long amount; ///< the amount the net takes of an edge it crosses
  std::vector<std::pair<int, int>> tiles; ///< distinct pin tiles
};

std::vector<NetBox> boxes(const Design &d) {
  const RoutingGrid &g = d.grid;
  std::vector<NetBox> out;
  for (const gr_io::Net &n : d.nets) {
    if (n.pins.size() > 1000 || n.pins.size() < 2) {
      continue;
    }
    NetBox b{INT_MAX, INT_MAX, INT_MIN, INT_MIN, static_cast<long long>(n.minWidth) + g.minSpacing[0], {}};
    for (const gr_io::Pin &p : n.pins) {
      b.x0 = std::min(b.x0, p.x);
      b.y0 = std::min(b.y0, p.y);
      b.x1 = std::max(b.x1, p.x);
      b.y1 = std::max(b.y1, p.y);
      std::pair<int, int> t{p.x, p.y};
      if (std::find(b.tiles.begin(), b.tiles.end(), t) == b.tiles.end()) {
        b.tiles.push_back(t);
      }
    }
    if (b.tiles.size() < 2) {
      continue;
    }
    out.push_back(std::move(b));
  }
  return out;
}

} // namespace rt

#include "routability_spectrum.h"

namespace rt {

/// The features printed (see the file's header).
struct Features {
  long long nets = 0, tiles = 0; ///< counts of nets and of tiles
  double util = 0, rudyP99 = 0, rudyP999 = 0, rudyOver = 0, rudyExcess = 0; ///< demand over capacity (util), and the RUDY estimate's 99th and 99.9th percentiles, share of edges over, and excess
  double escMax = 0, escP999 = 0, cut3Max = 0, longShare = 0; ///< pin escape's largest and 99.9th percentile ratio (esc), the 3 x 3 cuts' largest (cut3), and the long nets' share
  long long escOver1 = 0, escOver09 = 0, cut3Over1 = 0; ///< tiles with an escape ratio over 1 and over 0.9 (esc over), and 3 x 3 cuts over 1 (cut3 over)
  Spectrum spec, specX; ///< Part 139: spec, the spectrum of the RUDY ratio field and its excess over capacity
};

double pct(std::vector<double> v, double q) {
  if (v.empty()) {
    return 0;
  }
  size_t k = std::min(v.size() - 1, static_cast<size_t>(q * v.size()));
  std::nth_element(v.begin(), v.begin() + static_cast<long>(k), v.end());
  return v[k];
}

/** Per-direction 2D capacities (summed over layers) of the horizontal and vertical edges, and their total. */
struct Caps2D {
  std::vector<double> h, v; ///< the capacity of each horizontal (h) and vertical (v) edge
  double total = 0; ///< their total
};

/** Collects the capacities: sums every edge's capacity over the layers. */
Caps2D collectCaps(const RoutingGrid &g) {
  Caps2D c;
  c.h.assign(static_cast<size_t>(g.nx - 1) * g.ny, 0);
  c.v.assign(static_cast<size_t>(g.nx) * (g.ny - 1), 0);
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      for (int l = 0; l < g.nLayers; ++l) {
        c.h[static_cast<size_t>(y) * (g.nx - 1) + x] += g.hcap[g.hIndex(x, y, l)];
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      for (int l = 0; l < g.nLayers; ++l) {
        c.v[static_cast<size_t>(y) * g.nx + x] += g.vcap[g.vIndex(x, y, l)];
      }
    }
  }
  for (double x : c.h) {
    c.total += x;
  }
  for (double x : c.v) {
    c.total += x;
  }
  return c;
}

/** Adds v over the inclusive rectangle of a (nx+1) x (ny+1) difference array. */
void addRect(const RoutingGrid &g, std::vector<double> &a, int x0, int y0, int x1, int y1, double v) {
  a[static_cast<size_t>(y0) * (g.nx + 1) + x0] += v;
  a[static_cast<size_t>(y0) * (g.nx + 1) + x1 + 1] -= v;
  a[static_cast<size_t>(y1 + 1) * (g.nx + 1) + x0] -= v;
  a[static_cast<size_t>(y1 + 1) * (g.nx + 1) + x1 + 1] += v;
}

/** Turns a difference array into the field it describes (2D prefix sums). */
void prefixSums(const RoutingGrid &g, std::vector<double> &a) {
  for (int y = 0; y <= g.ny; ++y) {
    for (int x = 0; x <= g.nx; ++x) {
      double v = a[static_cast<size_t>(y) * (g.nx + 1) + x];
      if (x > 0) {
        v += a[static_cast<size_t>(y) * (g.nx + 1) + x - 1];
      }
      if (y > 0) {
        v += a[static_cast<size_t>(y - 1) * (g.nx + 1) + x];
      }
      if (x > 0 && y > 0) {
        v -= a[static_cast<size_t>(y - 1) * (g.nx + 1) + x - 1];
      }
      a[static_cast<size_t>(y) * (g.nx + 1) + x] = v;
    }
  }
}

/** The RUDY demand fields of the nets (horizontal and vertical), and the totals the features need. */
struct RudyFields {
  std::vector<double> dH, dV; ///< estimated demand on each horizontal (d h) and vertical (d v) edge
  double demand = 0; ///< the demand of all nets
  long long longNets = 0; ///< long nets, by half-perimeter
};

/** Builds the RUDY fields: spreads every net's demand over its bounding box (difference arrays, then prefix sums). */
RudyFields buildRudy(const RoutingGrid &g, const std::vector<NetBox> &nb) {
  RudyFields rf;
  rf.dH.assign((g.nx + 1) * static_cast<size_t>(g.ny + 1), 0);
  rf.dV.assign(rf.dH.size(), 0);
  int dieHalf = g.nx + g.ny;
  for (const NetBox &b : nb) {
    int w = b.x1 - b.x0, h = b.y1 - b.y0;
    rf.demand += static_cast<double>(w + h) * b.amount;
    rf.longNets += (w + h) * 10 > dieHalf;
    if (w > 0) { // horizontal edges x0..x1-1 in rows y0..y1
      addRect(g, rf.dH, b.x0, b.y0, b.x1 - 1, b.y1, static_cast<double>(b.amount) / (h + 1));
    }
    if (h > 0) { // vertical edges y0..y1-1 in columns x0..x1
      addRect(g, rf.dV, b.x0, b.y0, b.x1, b.y1 - 1, static_cast<double>(b.amount) / (w + 1));
    }
  }
  prefixSums(g, rf.dH);
  prefixSums(g, rf.dV);
  return rf;
}

/** Demand-to-capacity ratio of every edge with capacity, how many exceed it, and the total excess in tracks. */
struct EdgeRatios {
  std::vector<double> ratios; ///< the ratios
  long long over = 0; ///< the number of edges over capacity
  double excess = 0; ///< their excess, in tracks
};

/** Compares every edge's RUDY demand with its capacity. */
EdgeRatios edgeRatios(const RoutingGrid &g, const Caps2D &caps, const RudyFields &rf) {
  EdgeRatios er;
  double unit = 1 + g.minSpacing[0];
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      double c = caps.h[static_cast<size_t>(y) * (g.nx - 1) + x], e = rf.dH[static_cast<size_t>(y) * (g.nx + 1) + x];
      if (c <= 0) {
        continue;
      }
      er.ratios.push_back(e / c);
      er.over += e > c;
      er.excess += std::max(0.0, e - c) / unit;
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      double c = caps.v[static_cast<size_t>(y) * g.nx + x], e = rf.dV[static_cast<size_t>(y) * (g.nx + 1) + x];
      if (c <= 0) {
        continue;
      }
      er.ratios.push_back(e / c);
      er.over += e > c;
      er.excess += std::max(0.0, e - c) / unit;
    }
  }
  return er;
}

/** Part 139: the per-GCell congestion ratio and its excess over capacity, the fields whose spectra are features. */
/** The mean use, demand over capacity, of the edges that meet a GCell in one direction; edges without capacity do not count. */
struct MeanUse {
  double sum = 0; ///< the sum of their uses
  int n = 0;      ///< their number (n)

  /** Adds an edge. */
  void add(double demand, double cap) {
    if (cap > 0) {
      sum += demand / cap;
      ++n;
    }
  }
  /** The mean, 0 without edges. */
  double mean() const { return n ? sum / n : 0.0; }
};

void congestionSpectra(const RoutingGrid &g, const Caps2D &caps, const RudyFields &rf, Features &f) {
  std::vector<double> ratio(static_cast<size_t>(g.nx) * g.ny, 0), excessF(ratio.size(), 0);
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      MeanUse h, v;
      for (int ex = std::max(0, x - 1); ex <= x && ex + 1 < g.nx; ++ex) {
        h.add(rf.dH[static_cast<size_t>(y) * (g.nx + 1) + ex], caps.h[static_cast<size_t>(y) * (g.nx - 1) + ex]);
      }
      for (int ey = std::max(0, y - 1); ey <= y && ey + 1 < g.ny; ++ey) {
        v.add(rf.dV[static_cast<size_t>(ey) * (g.nx + 1) + x], caps.v[static_cast<size_t>(ey) * g.nx + x]);
      }
      const double r = std::max(h.mean(), v.mean());
      ratio[static_cast<size_t>(y) * g.nx + x] = r;
      excessF[static_cast<size_t>(y) * g.nx + x] = std::max(0.0, r - 1.0);
    }
  }
  f.spec = spectrumOf(ratio, g.nx, g.ny);
  f.specX = spectrumOf(excessF, g.nx, g.ny);
}

/** Escape demand per side x side block: a net with pin tiles inside and outside the block must cross its boundary. */
/** The escape demand of the side x side blocks, each anchored at its lower-left tile. */
struct BlockDemand {
  const RoutingGrid &g;       ///< the grid (g)
  const int side;             ///< the blocks' side
  std::vector<double> dem;    ///< the demand per block (dem)
  std::vector<int> stamp;     ///< per block: the last net that met it, its stamp

  /** No demand yet. */
  BlockDemand(const RoutingGrid &grid, int s) : g(grid), side(s), dem(static_cast<size_t>(g.nx) * g.ny, 0), stamp(dem.size(), -1) {}

  /** Whether the block at (ax, ay) holds the whole box of net b. */
  bool holds(const NetBox &b, int ax, int ay) const {
    return b.x0 >= ax && b.x1 <= ax + side - 1 && b.y0 >= ay && b.y1 <= ay + side - 1;
  }
  /** Charges net k, once each, the blocks that contain its pin tile (tx, ty) but not its whole bounding box. */
  void addTile(int k, const NetBox &b, int tx, int ty) {
    for (int ay = std::max(0, ty - side + 1); ay <= std::min(g.ny - side, ty); ++ay) {
      for (int ax = std::max(0, tx - side + 1); ax <= std::min(g.nx - side, tx); ++ax) {
        const size_t a = static_cast<size_t>(ay) * g.nx + ax;
        if (stamp[a] != k && !holds(b, ax, ay)) {
          dem[a] += static_cast<double>(b.amount);
        }
        stamp[a] = k;
      }
    }
  }
};

std::vector<double> blockDemand(const RoutingGrid &g, const std::vector<NetBox> &nb, int side) {
  BlockDemand bd(g, side);
  for (size_t k = 0; k < nb.size(); ++k) {
    for (const auto &t : nb[k].tiles) {
      bd.addTile(static_cast<int>(k), nb[k], t.first, t.second);
    }
  }
  return std::move(bd.dem);
}

/** Capacity of the boundary edges of the side x side block anchored at (ax, ay). */
double blockBoundaryCap(const RoutingGrid &g, const Caps2D &caps, int ax, int ay, int side) {
  double cap = 0;
  for (int y = ay; y < ay + side; ++y) {
    if (ax > 0) {
      cap += caps.h[static_cast<size_t>(y) * (g.nx - 1) + ax - 1];
    }
    if (ax + side < g.nx) {
      cap += caps.h[static_cast<size_t>(y) * (g.nx - 1) + ax + side - 1];
    }
  }
  for (int x = ax; x < ax + side; ++x) {
    if (ay > 0) {
      cap += caps.v[static_cast<size_t>(ay - 1) * g.nx + x];
    }
    if (ay + side < g.ny) {
      cap += caps.v[static_cast<size_t>(ay + side - 1) * g.nx + x];
    }
  }
  return cap;
}

/** Escape-demand ratio of every block with demand, appended to `out`; counts the blocks over 1.0 and 0.9. */
void blockRatios(const RoutingGrid &g, const std::vector<NetBox> &nb, const Caps2D &caps, int side,
                 std::vector<double> &out, long long &over1, long long &over09) {
  const std::vector<double> dem = blockDemand(g, nb, side);
  for (int ay = 0; ay + side <= g.ny; ++ay) {
    for (int ax = 0; ax + side <= g.nx; ++ax) {
      double cap = blockBoundaryCap(g, caps, ax, ay, side);
      double dm = dem[static_cast<size_t>(ay) * g.nx + ax];
      if (dm <= 0) {
        continue;
      }
      double r = cap > 0 ? dm / cap : 99.0;
      out.push_back(r);
      over1 += r > 1.0;
      over09 += r > 0.9;
    }
  }
}

Features analyze(const Design &d) {
  const RoutingGrid &g = d.grid;
  Features f;
  std::vector<NetBox> nb = boxes(d);
  f.nets = static_cast<long long>(nb.size());
  f.tiles = static_cast<long long>(g.nx) * g.ny;
  const Caps2D caps = collectCaps(g);
  // Demand and RUDY via 2D difference arrays (each net adds a constant over a rectangle of edges).
  const RudyFields rf = buildRudy(g, nb);
  f.util = caps.total > 0 ? rf.demand / caps.total : 0;
  f.longShare = nb.empty() ? 0 : static_cast<double>(rf.longNets) / nb.size();
  const EdgeRatios er = edgeRatios(g, caps, rf);
  congestionSpectra(g, caps, rf, f);
  f.rudyP99 = pct(er.ratios, 0.99);
  f.rudyP999 = pct(er.ratios, 0.999);
  f.rudyOver = er.ratios.empty() ? 0 : static_cast<double>(er.over) / er.ratios.size();
  f.rudyExcess = er.excess;
  // Pin escape per tile and per 3 x 3 block.
  std::vector<double> esc, cut3;
  long long o1 = 0, o09 = 0, c1 = 0, c09 = 0;
  blockRatios(g, nb, caps, 1, esc, o1, o09);
  blockRatios(g, nb, caps, 3, cut3, c1, c09);
  f.escMax = esc.empty() ? 0 : *std::max_element(esc.begin(), esc.end());
  f.escP999 = pct(esc, 0.999);
  f.escOver1 = o1;
  f.escOver09 = o09;
  f.cut3Max = cut3.empty() ? 0 : *std::max_element(cut3.begin(), cut3.end());
  f.cut3Over1 = c1;
  return f;
}

} // namespace rt

#include "routability_extra.h"

/** Reads the ISPD 2024 / 2025 design (each pin at its first access point); returns false after printing why not. */
bool readContestDesign(const char *capPath, const char *netPath, Design &d) {
  g24::Resources r;
  std::string err;
  g24::FastText cf;
  if (!cf.open(capPath) || !g24::readResourcesFast(cf, r, err)) {
    std::cerr << "cannot read " << capPath << ": " << err << "\n";
    return false;
  }
  g24::FastText nf;
  if (!nf.open(netPath)) {
    std::cerr << "cannot open " << netPath << "\n";
    return false;
  }
  g24::FastNetStream ns(nf);
  std::vector<g24::Net> nets;
  g24::Net n;
  while (ns.next(n, err) && g24::checkAccessPointsNet(r, n, err)) { // Part 300: a pin outside the grid is refused, not read past the arrays
    g24::chooseAccessPointsNet(n);
    n.timing.clear();
    nets.push_back(std::move(n));
    n = g24::Net();
  }
  if (!err.empty()) {
    std::cerr << "cannot read " << netPath << ": " << err << "\n";
    return false;
  }
  d = g24::toDesign(r, nets);
  return true;
}

#include "routability_selftest.h"

/** Prints the congestion features and the spectra, two lines. */
void printFeatures(const rt::Features &f) {
  std::printf("nets=%lld tiles=%lld util=%.4f rudy_p99=%.3f rudy_p999=%.3f rudy_over=%.5f rudy_excess=%.0f "
              "esc_max=%.3f esc_p999=%.3f esc_over1=%lld esc_over09=%lld cut3_max=%.3f cut3_over1=%lld "
              "long_share=%.4f\n",
              f.nets, f.tiles, f.util, f.rudyP99, f.rudyP999, f.rudyOver, f.rudyExcess, f.escMax, f.escP999,
              f.escOver1, f.escOver09, f.cut3Max, f.cut3Over1, f.longShare);
  auto printSpec = [](const char *p, const rt::Spectrum &sp) { // Part 139
    if (!sp.ok) {
      return;
    }
    std::printf("%s_len=%.3f %s_rel=%.5f %s_large=%.5f %s_slope=%.4f ", p, sp.len, p, sp.rel, p, sp.large, p,
                sp.slope);
    if (sp.smallOk) {
      std::printf("%s_small=%.5f ", p, sp.small);
    }
  };
  printSpec("spec", f.spec);
  printSpec("xs", f.specX);
  std::printf("spec_scale=%d\n", f.spec.scale);
}

/** Prints the Part 130 difficulty predictors, one line. */
void printExtra(const rt::Extra &x) {
  std::printf("pins=%lld pin_density=%.5f pin_per_htrack=%.5f pin_per_vtrack=%.5f row_cv=%.4f col_cv=%.4f "
              "ppn_mean=%.4f ppn_median=%.1f ppn_p90=%.1f ppn_p99=%.1f ppn_max=%lld ppn_skew=%.3f ppn_share2=%.4f "
              "ppn_share10=%.4f big_nets=%lld big_share=%.6f regions=%lld region_top=%.4f",
              x.pins, x.pinDensity, x.pinPerHTrack, x.pinPerVTrack, x.rowCv, x.colCv, x.ppnMean, x.ppnMedian,
              x.ppnP90, x.ppnP99, x.ppnMax, x.ppnSkew, x.ppnShare2, x.ppnShare10, x.bigNets, x.bigShare, x.regions,
              x.regionTop);
  const int K[3] = {4, 8, 16};
  for (int i = 0; i < 3; ++i) {
    std::printf(" reg%d_cv=%.4f reg%d_maxmean=%.3f reg%d_gini=%.4f reg%d_span2=%.4f", K[i], x.regCv[i], K[i],
                x.regMaxMean[i], K[i], x.regGini[i], K[i], x.regSpan2[i]);
  }
  std::printf(" rsmt_per_net=%.3f rsmt_per_gcell=%.4f rsmt_per_track=%.5f rsmt_per_net_all=%.3f pv_mean=%.3f "
              "pv_p99=%.1f pv_max=%lld nets_all=%lld rsmt_total=%.0f layers=%d layers_h=%d layers_v=%d tracks_h=%.3f "
              "tracks_v=%.3f\n",
              x.rsmtPerNet, x.rsmtPerGcell, x.rsmtPerTrack, x.rsmtPerNetAll, x.pvMean, x.pvP99, x.pvMax, x.nets,
              x.rsmtPerNetAll * static_cast<double>(x.nets), x.layers, x.layersH, x.layersV, x.tracksH, x.tracksV);
}

/// Analyses a design and prints its lines; netTimes: a file of per-net routing times, or null. The exit status.
int analyzeAndPrint(const Design &d, const char *netTimes) {
  rt::Features f = rt::analyze(d);
  std::vector<std::pair<size_t, long long>> perNet;
  rt::Extra x = rt::analyzeExtra(d, netTimes ? &perNet : nullptr);
  std::string nt;
  if (netTimes && !rt::netTimeStats(netTimes, d.nets.size(), perNet, nt)) {
    std::cerr << "cannot use " << netTimes << " (missing, malformed, or not this design's net count)\n";
    return 1;
  }
  printFeatures(f);
  printExtra(x);
  if (!nt.empty()) {
    std::printf("%s\n", nt.c_str());
  }
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    return selftest::run();
  }
  const char *netTimes = nullptr;
  if (argc >= 3 && std::string(argv[1]) == "--net-times") { // Part 131
    netTimes = argv[2];
    argv += 2;
    argc -= 2;
  }
  if (argc != 2 && argc != 3) {
    std::cerr << "usage: " << argv[0] << " [--net-times FILE] <benchmark.gr> | <design.cap> <design.net>\n";
    return 2;
  }
  Design d;
  if (argc == 2) {
    d = gr_io::readGr(argv[1]);
  } else if (!readContestDesign(argv[1], argv[2], d)) { // ISPD 2024 / 2025
    return 1;
  }
  return analyzeAndPrint(d, netTimes);
}
