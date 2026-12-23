// Difficulty predictors (Part 130) and per-net time statistics (Part 131).
// Part of routability.cpp: included once into its translation unit (Teamscale file-size split, Part 286).
#pragma once

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <string>
#include <vector>

#include "gr_io.h"

using gr_io::Design;
using gr_io::RoutingGrid;

namespace rt {

// ---- Part 130: difficulty predictors ----
/// The extra predictors of difficulty (Part 130; see routability.cpp's header).
struct Extra {
  long long pins = 0, nets = 0, bigNets = 0, regions = 0, pvMax = 0, ppnMax = 0; ///< counts: pins, nets, big nets, regions; the most pins in one GCell (pv max) and on one net (ppn max)
  double pinDensity = 0, pinPerHTrack = 0, pinPerVTrack = 0, rowCv = 0, colCv = 0; ///< pin density per GCell and per track, and how unevenly pins spread over rows and columns (row cv, col cv)
  double ppnMean = 0, ppnMedian = 0, ppnP90 = 0, ppnP99 = 0, ppnSkew = 0, ppnShare2 = 0, ppnShare10 = 0; ///< pins per net (ppn): mean, median, percentiles, skewness, and the shares of nets with 2 and with 10 or more pins
  double bigShare = 0, regionTop = 0; ///< the big nets' share, and the largest region's share of pins (region top)
  double regCv[3] = {0, 0, 0}, regMaxMean[3] = {0, 0, 0}, regGini[3] = {0, 0, 0}, regSpan2[3] = {0, 0, 0}; ///< with the die cut into 4, 8 and 16 regions a side (reg): the pin densities' spread (cv), largest over mean, Gini index, and the share of nets in more than 2 regions (span2)
  double rsmtPerNet = 0, rsmtPerGcell = 0, rsmtPerTrack = 0, rsmtPerNetAll = 0; ///< Steiner tree length (rsmt) per net, per GCell and per track, and per net with big nets included
  double pvMean = 0, pvP99 = 0; ///< pins per GCell that holds any (pv): mean and 99th percentile
  int layers = 0, layersH = 0, layersV = 0; ///< layers with capacity: all, horizontal (h) and vertical (v)
  double tracksH = 0, tracksV = 0; ///< tracks per GCell, horizontal (h) and vertical (v)
};

double cv(const std::vector<double> &v) {
  if (v.empty()) {
    return 0;
  }
  double m = std::accumulate(v.begin(), v.end(), 0.0) / static_cast<double>(v.size()), s2 = 0;
  for (double x : v) {
    s2 += (x - m) * (x - m);
  }
  return m > 0 ? std::sqrt(s2 / static_cast<double>(v.size())) / m : 0;
}

// Gini coefficient of non-negative values (0: all equal; near 1: all in one).
double gini(std::vector<double> v) {
  if (v.empty()) {
    return 0;
  }
  std::sort(v.begin(), v.end());
  double sum = 0, weighted = 0, n = static_cast<double>(v.size());
  for (size_t i = 0; i < v.size(); ++i) {
    sum += v[i];
    weighted += (2.0 * static_cast<double>(i + 1) - n - 1) * v[i];
  }
  return sum > 0 ? weighted / (n * sum) : 0;
}

// Rectilinear Steiner tree length over distinct points (GCells): exact for
// 2 and 3 points; otherwise Prim's rectilinear minimum spanning tree, then
// Steiner points -- for a node u with tree neighbours a and b, the median
// point s of (u, a, b) replaces edges u-a and u-b with u-s, s-a, s-b, never
// longer -- taken greedily (each node's best pair) until nothing improves.
using Pt = std::pair<int, int>;
using Adjacency = std::vector<std::vector<int>>;

/** Manhattan distance between two GCells. */
long long manhattan(const Pt &a, const Pt &b) {
  return static_cast<long long>(std::abs(a.first - b.first)) + std::abs(a.second - b.second);
}

/** Prim's rectilinear minimum spanning tree over the points, as an adjacency list. */
Adjacency primTree(const std::vector<Pt> &pts) {
  size_t k = pts.size();
  Adjacency adj(k);
  std::vector<long long> best(k, LLONG_MAX);
  std::vector<int> from(k, -1);
  std::vector<char> in(k, 0);
  best[0] = 0;
  for (size_t it = 0; it < k; ++it) {
    int u = -1;
    for (size_t v = 0; v < k; ++v) {
      if (!in[v] && (u < 0 || best[v] < best[static_cast<size_t>(u)])) {
        u = static_cast<int>(v);
      }
    }
    in[static_cast<size_t>(u)] = 1;
    if (from[static_cast<size_t>(u)] >= 0) {
      adj[static_cast<size_t>(u)].push_back(from[static_cast<size_t>(u)]);
      adj[static_cast<size_t>(from[static_cast<size_t>(u)])].push_back(u);
    }
    for (size_t v = 0; v < k; ++v) {
      if (!in[v]) {
        long long w = manhattan(pts[static_cast<size_t>(u)], pts[v]);
        if (w < best[v]) {
          best[v] = w;
          from[v] = u;
        }
      }
    }
  }
  return adj;
}

/** The best Steiner move at node u: the pair of tree neighbours whose median point shortens the tree the most. */
struct SteinerMove {
  long long gain = 0; ///< the gain: how much shorter the tree gets
  int a = -1, b = -1; ///< the two neighbours, a and b
  Pt point; ///< the Steiner point to add
};

/** The best Steiner move: looks over every pair of u's tree neighbours for the largest gain from joining them through their median point. */
SteinerMove bestSteinerMove(const std::vector<Pt> &pts, const Adjacency &adj, size_t u) {
  SteinerMove mv;
  const std::vector<int> &nb = adj[u];
  for (size_t i = 0; i < nb.size(); ++i) {
    for (size_t j = i + 1; j < nb.size(); ++j) {
      const Pt P = pts[u], A = pts[static_cast<size_t>(nb[i])], B = pts[static_cast<size_t>(nb[j])];
      Pt sp{std::max(std::min(P.first, A.first), std::min(std::max(P.first, A.first), B.first)),
            std::max(std::min(P.second, A.second), std::min(std::max(P.second, A.second), B.second))};
      long long gain = manhattan(P, A) + manhattan(P, B) - (manhattan(P, sp) + manhattan(sp, A) + manhattan(sp, B));
      if (gain > mv.gain) {
        mv = {gain, nb[i], nb[j], sp};
      }
    }
  }
  return mv;
}

/** Unlinks nodes a and b: removes their tree edge. */
void unlinkNodes(Adjacency &adj, int a, int b) {
  auto &A = adj[static_cast<size_t>(a)], &B = adj[static_cast<size_t>(b)];
  A.erase(std::find(A.begin(), A.end(), b));
  B.erase(std::find(B.begin(), B.end(), a));
}

/** Links nodes a and b: adds their tree edge. */
void linkNodes(Adjacency &adj, int a, int b) {
  adj[static_cast<size_t>(a)].push_back(b);
  adj[static_cast<size_t>(b)].push_back(a);
}

/** One greedy pass over the nodes (including Steiner points added during the pass); true if any move was made. */
bool steinerPass(std::vector<Pt> &pts, Adjacency &adj) {
  bool changed = false;
  for (size_t u = 0; u < pts.size(); ++u) {
    const SteinerMove mv = bestSteinerMove(pts, adj, u);
    if (mv.a < 0) {
      continue;
    }
    int s = static_cast<int>(pts.size());
    pts.push_back(mv.point);
    adj.emplace_back();
    unlinkNodes(adj, static_cast<int>(u), mv.a);
    unlinkNodes(adj, static_cast<int>(u), mv.b);
    linkNodes(adj, static_cast<int>(u), s);
    linkNodes(adj, s, mv.a);
    linkNodes(adj, s, mv.b);
    changed = true;
  }
  return changed;
}

long long rsmtLength(std::vector<std::pair<int, int>> pts) {
  size_t k = pts.size();
  if (k < 2) {
    return 0;
  }
  if (k == 2) {
    return manhattan(pts[0], pts[1]);
  }
  if (k == 3) {
    int x0 = std::min({pts[0].first, pts[1].first, pts[2].first});
    int x1 = std::max({pts[0].first, pts[1].first, pts[2].first});
    int y0 = std::min({pts[0].second, pts[1].second, pts[2].second});
    int y1 = std::max({pts[0].second, pts[1].second, pts[2].second});
    return static_cast<long long>(x1 - x0) + (y1 - y0);
  }
  Adjacency adj = primTree(pts);
  for (int pass = 0; pass < 8; ++pass) {
    if (!steinerPass(pts, adj)) {
      break;
    }
  }
  long long len = 0;
  for (size_t u = 0; u < pts.size(); ++u) {
    for (int v : adj[u]) {
      if (static_cast<int>(u) < v) {
        len += manhattan(pts[u], pts[static_cast<size_t>(v)]);
      }
    }
  }
  return len;
}

/** A routed net that is not "big": its distinct pin tiles, bounding box and pin count. */
struct Kept {
  std::vector<std::pair<int, int>> tiles; ///< its pin tiles
  int x0, y0, x1, y1; ///< its pin box, (x0, y0) to (x1, y1)
  long long pins; ///< its pin count
};

/** Tracks per direction (capacity over unit width, summed over layers) and the layers that carry capacity. */
void countTracks(const RoutingGrid &g, Extra &e, double &hTracks, double &vTracks) {
  const double unit = 1 + g.minSpacing[0];
  hTracks = vTracks = 0;
  for (int l = 0; l < g.nLayers; ++l) {
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x + 1 < g.nx; ++x) {
        hTracks += g.hcap[g.hIndex(x, y, l)] / unit;
      }
    }
    for (int y = 0; y + 1 < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        vTracks += g.vcap[g.vIndex(x, y, l)] / unit;
      }
    }
  }
  for (int l = 0; l < g.nLayers; ++l) {
    bool h = false, v = false;
    for (int y = 0; y < g.ny && !h; ++y) {
      for (int x = 0; x + 1 < g.nx && !h; ++x) {
        h = g.hcap[g.hIndex(x, y, l)] > 0;
      }
    }
    for (int y = 0; y + 1 < g.ny && !v; ++y) {
      for (int x = 0; x < g.nx && !v; ++x) {
        v = g.vcap[g.vIndex(x, y, l)] > 0;
      }
    }
    e.layersH += h;
    e.layersV += v;
    e.layers += h || v;
  }
  const double nT = static_cast<double>(static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny));
  e.tracksH = hTracks / nT;
  e.tracksV = vTracks / nT;
}

/** What one pass over the nets collects: pins per tile, per row and column, pins per net, and the kept nets. */
struct NetScan {
  std::vector<long long> perTile; ///< pins per tile
  std::vector<double> rows, cols, ppn; ///< pins per row, per column (cols) and per net (ppn)
  std::vector<Kept> kept; ///< the nets kept
  long long rsmtAll = 0, nAll = 0; ///< Steiner tree length of all nets (rsmt all), and their number (n all)
  double keptRsmt = 0; ///< Steiner tree length of the kept nets (kept rsmt)
};

/** Builds a net's Kept record (pin tiles sorted and made distinct, bounding box) and counts its pins per tile. */
Kept keepNet(const RoutingGrid &g, const gr_io::Net &n, NetScan &sc) {
  Kept k{{}, INT_MAX, INT_MAX, INT_MIN, INT_MIN, static_cast<long long>(n.pins.size())};
  for (const gr_io::Pin &p : n.pins) {
    ++sc.perTile[static_cast<size_t>(p.y) * static_cast<size_t>(g.nx) + static_cast<size_t>(p.x)];
    sc.rows[static_cast<size_t>(p.y)] += 1;
    sc.cols[static_cast<size_t>(p.x)] += 1;
    k.tiles.push_back({p.x, p.y});
    k.x0 = std::min(k.x0, p.x);
    k.y0 = std::min(k.y0, p.y);
    k.x1 = std::max(k.x1, p.x);
    k.y1 = std::max(k.y1, p.y);
  }
  std::sort(k.tiles.begin(), k.tiles.end());
  k.tiles.erase(std::unique(k.tiles.begin(), k.tiles.end()), k.tiles.end());
  return k;
}

/** Scans the nets with two or more pins: pin counts, Steiner lengths and the kept (not big) nets. */
NetScan scanNets(const Design &d, Extra &e, std::vector<std::pair<size_t, long long>> *perNet) {
  const RoutingGrid &g = d.grid;
  const size_t nT = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  NetScan sc;
  sc.perTile.assign(nT, 0);
  sc.rows.assign(static_cast<size_t>(g.ny), 0);
  sc.cols.assign(static_cast<size_t>(g.nx), 0);
  for (size_t ni = 0; ni < d.nets.size(); ++ni) {
    const gr_io::Net &n = d.nets[ni];
    if (n.pins.size() < 2) {
      continue;
    }
    sc.ppn.push_back(static_cast<double>(n.pins.size()));
    e.pins += static_cast<long long>(n.pins.size());
    Kept k = keepNet(g, n, sc);
    if (k.tiles.size() < 2) {
      continue;
    }
    ++e.nets;
    long long len = rsmtLength(k.tiles);
    if (perNet) {
      perNet->push_back({ni, len});
    }
    sc.rsmtAll += len;
    ++sc.nAll;
    double boxArea = static_cast<double>(k.x1 - k.x0 + 1) * static_cast<double>(k.y1 - k.y0 + 1);
    if (boxArea > 0.25 * static_cast<double>(nT)) {
      ++e.bigNets;
      continue;
    }
    sc.keptRsmt += static_cast<double>(len);
    sc.kept.push_back(std::move(k));
  }
  return sc;
}

/** Pins-per-net statistics: mean, skew, quantiles, maximum and the shares of two-pin and ten-or-more-pin nets. */
void pinsPerNetStats(const std::vector<double> &ppn, Extra &e) {
  if (ppn.empty()) {
    return;
  }
  double n = static_cast<double>(ppn.size());
  double m = std::accumulate(ppn.begin(), ppn.end(), 0.0) / n, m2 = 0, m3 = 0;
  for (double x : ppn) {
    m2 += (x - m) * (x - m);
    m3 += (x - m) * (x - m) * (x - m);
  }
  m2 /= n;
  m3 /= n;
  e.ppnMean = m;
  e.ppnSkew = m2 > 0 ? m3 / std::pow(m2, 1.5) : 0;
  e.ppnMedian = pct(ppn, 0.5);
  e.ppnP90 = pct(ppn, 0.9);
  e.ppnP99 = pct(ppn, 0.99);
  e.ppnMax = static_cast<long long>(*std::max_element(ppn.begin(), ppn.end()));
  e.ppnShare2 = static_cast<double>(std::count(ppn.begin(), ppn.end(), 2.0)) / n;
  e.ppnShare10 = static_cast<double>(std::count_if(ppn.begin(), ppn.end(), [](double x) { return x >= 10; })) / n;
}

/** Marks the GCells covered by at least one kept net's box (a 2D difference array of cover counts). */
std::vector<int> coverCounts(const RoutingGrid &g, const std::vector<Kept> &kept) {
  const size_t W = static_cast<size_t>(g.nx) + 1;
  std::vector<int> cover(W * (static_cast<size_t>(g.ny) + 1), 0);
  auto at = [&](int x, int y) -> int & { return cover[static_cast<size_t>(y) * W + static_cast<size_t>(x)]; };
  for (const Kept &k : kept) {
    at(k.x0, k.y0) += 1;
    at(k.x1 + 1, k.y0) -= 1;
    at(k.x0, k.y1 + 1) -= 1;
    at(k.x1 + 1, k.y1 + 1) += 1;
  }
  for (int y = 0; y <= g.ny; ++y) {
    for (int x = 0; x <= g.nx; ++x) {
      int v = at(x, y);
      if (x > 0) {
        v += at(x - 1, y);
      }
      if (y > 0) {
        v += at(x, y - 1);
      }
      if (x > 0 && y > 0) {
        v -= at(x - 1, y - 1);
      }
      at(x, y) = v;
    }
  }
  return cover;
}

/** Labels the connected covered GCells (edge to edge); returns the label of each GCell (-1 uncovered) and the region count. */
std::vector<int> labelRegions(const RoutingGrid &g, const std::vector<int> &cover, size_t &count) {
  const size_t nT = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny), W = static_cast<size_t>(g.nx) + 1;
  auto covered = [&](int x, int y) { return cover[static_cast<size_t>(y) * W + static_cast<size_t>(x)] > 0; };
  std::vector<int> label(nT, -1);
  std::vector<size_t> stack;
  count = 0;
  for (size_t t = 0; t < nT; ++t) {
    int tx = static_cast<int>(t % static_cast<size_t>(g.nx)), ty = static_cast<int>(t / static_cast<size_t>(g.nx));
    if (label[t] >= 0 || !covered(tx, ty)) {
      continue;
    }
    int id = static_cast<int>(count++);
    label[t] = id;
    stack.assign(1, t);
    while (!stack.empty()) {
      size_t c = stack.back();
      stack.pop_back();
      int cx = static_cast<int>(c % static_cast<size_t>(g.nx)), cy = static_cast<int>(c / static_cast<size_t>(g.nx));
      const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
      for (int q = 0; q < 4; ++q) {
        int x2 = cx + dx[q], y2 = cy + dy[q];
        if (x2 < 0 || y2 < 0 || x2 >= g.nx || y2 >= g.ny) {
          continue;
        }
        size_t nt = static_cast<size_t>(y2) * static_cast<size_t>(g.nx) + static_cast<size_t>(x2);
        if (label[nt] < 0 && covered(x2, y2)) {
          label[nt] = id;
          stack.push_back(nt);
        }
      }
    }
  }
  return label;
}

/** Regions: the union of the kept nets' boxes, GCells joined edge to edge; the share of kept pins in the top region. */
void regionStats(const RoutingGrid &g, const std::vector<Kept> &kept, Extra &e) {
  size_t count = 0;
  const std::vector<int> label = labelRegions(g, coverCounts(g, kept), count);
  std::vector<long long> regionPins(count, 0);
  long long keptPins = 0;
  for (const Kept &k : kept) {
    keptPins += k.pins;
    size_t t0 = static_cast<size_t>(k.tiles[0].second) * static_cast<size_t>(g.nx) + static_cast<size_t>(k.tiles[0].first);
    regionPins[static_cast<size_t>(label[t0])] += k.pins;
  }
  e.regions = static_cast<long long>(regionPins.size());
  e.regionTop = keptPins && !regionPins.empty()
                    ? static_cast<double>(*std::max_element(regionPins.begin(), regionPins.end())) / static_cast<double>(keptPins)
                    : 0;
}

/** The span share: fraction of kept nets whose pins fall in more than two of the k x k regions. */
double spanShare(const std::vector<Kept> &kept, long long k, const RoutingGrid &g) {
  auto reg = [&](int x, int y) {
    return static_cast<size_t>((static_cast<long long>(y) * k / g.ny) * k + static_cast<long long>(x) * k / g.nx);
  };
  long long span = 0;
  std::vector<size_t> seen;
  for (const Kept &kp : kept) {
    seen.clear();
    for (const auto &t : kp.tiles) {
      size_t r = reg(t.first, t.second);
      if (std::find(seen.begin(), seen.end(), r) == seen.end()) {
        seen.push_back(r);
        if (seen.size() > 2) {
          break;
        }
      }
    }
    span += seen.size() > 2;
  }
  return kept.empty() ? 0 : static_cast<double>(span) / static_cast<double>(kept.size());
}

/** Pin density per cell of each of the k x k equal regions. */
std::vector<double> regionDensities(const RoutingGrid &g, const std::vector<long long> &perTile, long long k) {
  auto reg = [&](int x, int y) {
    return static_cast<size_t>((static_cast<long long>(y) * k / g.ny) * k + static_cast<long long>(x) * k / g.nx);
  };
  std::vector<double> pinsR(static_cast<size_t>(k * k), 0), tilesR(pinsR.size(), 0);
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      tilesR[reg(x, y)] += 1;
      pinsR[reg(x, y)] += static_cast<double>(perTile[static_cast<size_t>(y) * static_cast<size_t>(g.nx) + static_cast<size_t>(x)]);
    }
  }
  std::vector<double> dens;
  for (size_t r = 0; r < pinsR.size(); ++r) {
    if (tilesR[r] > 0) {
      dens.push_back(pinsR[r] / tilesR[r]);
    }
  }
  return dens;
}

/** The k x k equal-region features for k = 4, 8, 16: density variation, peak, Gini and the share of far-reaching nets. */
void gridRegionStats(const RoutingGrid &g, const NetScan &sc, Extra &e) {
  const int K[3] = {4, 8, 16};
  for (int i = 0; i < 3; ++i) {
    const std::vector<double> dens = regionDensities(g, sc.perTile, K[i]);
    double mean = dens.empty() ? 0 : std::accumulate(dens.begin(), dens.end(), 0.0) / static_cast<double>(dens.size());
    e.regCv[i] = cv(dens);
    e.regMaxMean[i] = mean > 0 ? *std::max_element(dens.begin(), dens.end()) / mean : 0;
    e.regGini[i] = gini(dens);
    e.regSpan2[i] = spanShare(sc.kept, K[i], g);
  }
}

Extra analyzeExtra(const Design &d, std::vector<std::pair<size_t, long long>> *perNet = nullptr) {
  const RoutingGrid &g = d.grid;
  Extra e;
  const size_t nT = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  double hTracks = 0, vTracks = 0;
  countTracks(g, e, hTracks, vTracks);
  const NetScan sc = scanNets(d, e, perNet);
  e.pinDensity = static_cast<double>(e.pins) / static_cast<double>(nT);
  e.pinPerHTrack = hTracks > 0 ? static_cast<double>(e.pins) / hTracks : 0;
  e.pinPerVTrack = vTracks > 0 ? static_cast<double>(e.pins) / vTracks : 0;
  e.rowCv = cv(sc.rows);
  e.colCv = cv(sc.cols);
  pinsPerNetStats(sc.ppn, e);
  e.bigShare = e.nets ? static_cast<double>(e.bigNets) / static_cast<double>(e.nets) : 0;
  e.rsmtPerNet = sc.kept.empty() ? 0 : sc.keptRsmt / static_cast<double>(sc.kept.size());
  e.rsmtPerGcell = sc.keptRsmt / static_cast<double>(nT);
  e.rsmtPerTrack = (hTracks + vTracks) > 0 ? sc.keptRsmt / (hTracks + vTracks) : 0;
  e.rsmtPerNetAll = sc.nAll ? static_cast<double>(sc.rsmtAll) / static_cast<double>(sc.nAll) : 0;
  std::vector<double> pv;
  for (long long c : sc.perTile) {
    if (c > 0) {
      pv.push_back(static_cast<double>(c));
      e.pvMax = std::max(e.pvMax, c);
    }
  }
  e.pvMean = pv.empty() ? 0 : std::accumulate(pv.begin(), pv.end(), 0.0) / static_cast<double>(pv.size());
  e.pvP99 = pct(pv, 0.99);
  regionStats(g, sc.kept, e);
  gridRegionStats(g, sc, e);
  return e;
}

// Part 131: per-net routing time against each net's Steiner length.
bool netTimeStats(const char *path, size_t nNets, const std::vector<std::pair<size_t, long long>> &perNet, std::string &out) {
  std::FILE *f = std::fopen(path, "rb");
  if (!f) {
    return false;
  }
  char magic[6];
  uint64_t n = 0;
  bool ok = std::fread(magic, 1, 6, f) == 6 && std::memcmp(magic, "GRNT1\n", 6) == 0 && std::fread(&n, sizeof n, 1, f) == 1 && n == nNets;
  std::vector<float> t;
  if (ok) {
    t.resize(static_cast<size_t>(n) * 4);
    ok = std::fread(t.data(), sizeof(float), t.size(), f) == t.size();
  }
  std::fclose(f);
  if (!ok) {
    return false;
  }
  std::vector<double> tt, step;
  double kind[4] = {0, 0, 0, 0}, sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
  long long m = 0;
  for (const auto &pl : perNet) {
    const float *r = &t[pl.first * 4];
    double v = static_cast<double>(r[0]) + r[1] + r[2] + r[3];
    for (int k = 0; k < 4; ++k) {
      kind[k] += r[k];
    }
    tt.push_back(v);
    step.push_back(pl.second > 0 ? v / static_cast<double>(pl.second) : 0);
    if (v > 0 && pl.second > 0) {
      double x = std::log(static_cast<double>(pl.second)), y = std::log(v);
      sx += x;
      sy += y;
      sxx += x * x;
      syy += y * y;
      sxy += x * y;
      ++m;
    }
  }
  if (tt.empty()) {
    return false;
  }
  double total = std::accumulate(tt.begin(), tt.end(), 0.0), mean = total / static_cast<double>(tt.size());
  double stepMean = std::accumulate(step.begin(), step.end(), 0.0) / static_cast<double>(step.size());
  std::vector<double> sorted = tt;
  std::sort(sorted.begin(), sorted.end());
  size_t top = std::max<size_t>(1, sorted.size() / 100);
  double topSum = std::accumulate(sorted.end() - static_cast<long>(top), sorted.end(), 0.0);
  double corr = 0;
  if (m > 2) {
    double mm = static_cast<double>(m), vx = sxx - sx * sx / mm, vy = syy - sy * sy / mm;
    corr = vx > 0 && vy > 0 ? (sxy - sx * sy / mm) / std::sqrt(vx * vy) : 0;
  }
  char buf[640];
  std::snprintf(buf, sizeof buf,
                " nt_nets=%zu nt_total_s=%.3f nt_mean_us=%.3f nt_cv=%.4f nt_p50_us=%.3f nt_p90_us=%.3f nt_p99_us=%.3f "
                "nt_max_ms=%.3f nt_top1_share=%.4f nt_step_mean_us=%.4f nt_step_cv=%.4f nt_loglen_corr=%.4f "
                "nt_share_pattern=%.4f nt_share_maze=%.4f nt_share_layer=%.4f nt_share_3d=%.4f",
                tt.size(), total, mean * 1e6, cv(tt), pct(tt, 0.5) * 1e6, pct(tt, 0.9) * 1e6, pct(tt, 0.99) * 1e6,
                sorted.back() * 1e3, total > 0 ? topSum / total : 0, stepMean * 1e6, cv(step), corr,
                total > 0 ? kind[0] / total : 0, total > 0 ? kind[1] / total : 0, total > 0 ? kind[2] / total : 0,
                total > 0 ? kind[3] / total : 0);
  out = buf;
  return true;
}

} // namespace rt
