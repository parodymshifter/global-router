// dgr.cpp -- differentiable 2D pattern routing for ISPD 2008 designs (HISTORY_COST_SWEEP.md Part 246).
//
// Idea #15 of recaps/unexplored-2026-11-26.md, tried at the user's word (2026-12-10: "try differentiable routing on
// one 2008 design"). Source: "DGR: Differentiable Global Router" (DAC 2024; recaps' source link
// wadmes.github.io/cv/raw/DAC24.pdf, read 2026-12-10). What it does, and what this file does:
//
//   - Every net is cut into 2-pin sub-nets along a tree (the paper: FLUTE's rectilinear Steiner tree and CUGR2's
//     congestion-tuned copy; here: a rectilinear minimum spanning tree over the pins' tiles, with the Steiner
//     points a spanning tree leaves implicit -- the paper's tree choice is not reproduced, see "Not here").
//   - Every sub-net has path candidates (the paper: both L-shapes; here: both L-shapes, plus Z-shapes with
//     DGR_Z bend positions per orientation, DGR_Z=0 giving the paper's set).
//   - Each candidate has a trainable logit; probabilities are a Gumbel-softmax over a sub-net's candidates with a
//     temperature that starts at 1 and is multiplied by 0.9 every 100 iterations (the paper's schedule).
//   - Expected demand on a 2D edge = sum over candidates crossing it of probability x the net's track use. The loss
//     is w_of x sum_e f((demand_e - capacity_e) / track) + w_bend x expected bends + w_wl x expected wire (the paper:
//     500 x overflow + 4 x vias + 0.5 x wirelength, f = sigmoid by default, its Figure 6 finding). Wire is the same
//     for every monotone candidate of a sub-net, so it only matters if detours are added later.
//   - Adam (lr 0.3, the paper's), 1000 iterations by default; then each sub-net keeps its most probable candidate
//     (the paper samples top-p; argmax here).
//   - The union of a net's chosen paths, merged into maximal straight segments, is written as a route file (wires on
//     layer 1 for H and 2 for V at tile centres; pd39route's PD3ROUTE_LA_FROM reads it back as 2D, then runs the late
//     stages -- refinement, the region stage, recovery, layer assignment -- exactly as after its own 2D stage).
//
// Not here (a prototype): multiple tree candidates per net, via demand on edges next to a turn, GPU. Nets with more
// than 1000 pins are left out (ISPD 2008 exempts them; fast08.env's PD39ROUTE_SKIP_GIANT=1 does the same).
//
// Build: g++ -std=c++17 -O2 -Wall -Wextra -pthread -o dgr dgr.cpp
// Usage: ./dgr design.gr out.route   |   ./dgr --selftest
// Settings (environment): DGR_ITERS (1000), DGR_LR (0.3), DGR_Z (0), DGR_W_OF (500), DGR_W_BEND (4), DGR_W_WL (0.5),
//   DGR_F (sigmoid | relu | softplus | exp), DGR_SCALE (1: f's argument is tracks over capacity / scale), DGR_SEED (1),
//   DGR_THREADS (8), DGR_TAU_DECAY (0.9), DGR_TAU_EVERY (100), DGR_REPORT (100: print the loss and the argmax
//   solution's overflow every so many iterations).

#include "gr_io.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

using gr_io::Design;
using gr_io::Net;
using gr_io::Pin;
using gr_io::RoutingGrid;
using gr_io::readGr;
using gr_io::readGrText;

namespace {

double envD(const char *k, double d) {
  const char *v = std::getenv(k);
  return v && *v ? std::atof(v) : d;
}
int envI(const char *k, int d) {
  const char *v = std::getenv(k);
  return v && *v ? std::atoi(v) : d;
}
std::string envS(const char *k, const char *d) {
  const char *v = std::getenv(k);
  return v && *v ? v : d;
}

/// A 2D grid: capacity per H edge (x,y)-(x+1,y) and V edge (x,y)-(x,y+1), in capacity units (summed over layers).
struct Grid2 {
  int nx = 0, ny = 0; ///< the grid's size in tiles, nx and ny
  std::vector<double> capH, capV; ///< capacity (cap) of each horizontal (H) and vertical (V) edge
  /// The index of the horizontal edge (h) from (x, y) to (x + 1, y).
  size_t h(int x, int y) const { return static_cast<size_t>(y) * (nx - 1) + x; }
  /// The index of the vertical edge (v) from (x, y) to (x, y + 1).
  size_t v(int x, int y) const { return static_cast<size_t>(y) * nx + x; }
};

/// A path candidate of a sub-net from (x1,y1) to (x2,y2): kind 0 = H then V (bend at (x2,y1)), 1 = V then H (bend at
/// (x1,y2)), 2 = Z with H-V-H (bends at (m,y1), (m,y2)), 3 = Z with V-H-V (bends at (x1,m), (x2,m)).
struct Cand {
  int kind, m; ///< kind, and the middle column or row m of a Z
};
/// A sub-net (sub): two pin tiles of a net to join.
struct Sub {
  int net; ///< its net
  int x1, y1, x2, y2; ///< its ends, (x1, y1) and (x2, y2)
  int first, count; ///< candidates [first, first + count)
};

/// Calls fn(true, x, y) for each horizontal unit edge between columns a and b of row y.
template <class F> void walkH(int y, int a, int b, F &fn) {
  for (int x = std::min(a, b); x < std::max(a, b); ++x) {
    fn(true, x, y);
  }
}

/// Calls fn(false, x, y) for each vertical unit edge between rows a and b of column x.
template <class F> void walkV(int x, int a, int b, F &fn) {
  for (int y = std::min(a, b); y < std::max(a, b); ++y) {
    fn(false, x, y);
  }
}

// Calls fn(isH, x, y) for every unit edge of a candidate; a degenerate leg contributes nothing.
template <class F> void walk(const Sub &s, const Cand &c, F &&fn) {
  switch (c.kind) {
  case 0:
    walkH(s.y1, s.x1, s.x2, fn);
    walkV(s.x2, s.y1, s.y2, fn);
    break;
  case 1:
    walkV(s.x1, s.y1, s.y2, fn);
    walkH(s.y2, s.x1, s.x2, fn);
    break;
  case 2:
    walkH(s.y1, s.x1, c.m, fn);
    walkV(c.m, s.y1, s.y2, fn);
    walkH(s.y2, c.m, s.x2, fn);
    break;
  default:
    walkV(s.x1, s.y1, c.m, fn);
    walkH(c.m, s.x1, s.x2, fn);
    walkV(s.x2, c.m, s.y2, fn);
    break;
  }
}
int bends(const Sub &s, const Cand &c) {
  bool dx = s.x1 != s.x2, dy = s.y1 != s.y2;
  if (!dx || !dy) {
    return 0;
  }
  if (c.kind <= 1) {
    return 1;
  }
  return 2;
}

/// The problem: the grid, the sub-nets and their candidates.
struct Problem {
  Grid2 g; ///< the 2D grid (g)
  std::vector<double> amount; ///< amount per net: track use in capacity units
  std::vector<Sub> subs; ///< the sub-nets (subs)
  std::vector<Cand> cands; ///< the path candidates (cands) of all sub-nets
  std::vector<std::vector<std::pair<int, int>>> netTiles; ///< per net: its distinct pin tiles (for the writer)
  std::vector<long long> netId; ///< each net's id in the design
  std::vector<std::string> netName; ///< each net's name
  int zPerOrient = 0; ///< Z candidates per orientation (z per orient)
};

/// The Manhattan distance between two tiles.
int tileDistance(const std::pair<int, int> &a, const std::pair<int, int> &b) {
  return std::abs(a.first - b.first) + std::abs(a.second - b.second);
}

/// The point not yet in the tree with the least distance to it (the first such; 0 if none is left).
size_t nearestOutside(const std::vector<char> &in, const std::vector<int> &best) {
  size_t u = 0;
  int bu = std::numeric_limits<int>::max();
  for (size_t i = 0; i < in.size(); ++i) {
    if (!in[i] && best[i] < bu) {
      bu = best[i];
      u = i;
    }
  }
  return u;
}

// The rectilinear minimum spanning tree, RMST (Prim, Manhattan) over a net's distinct pin tiles; returns its edges.
std::vector<std::pair<int, int>> rmst(const std::vector<std::pair<int, int>> &p) {
  size_t n = p.size();
  std::vector<std::pair<int, int>> e;
  if (n < 2) {
    return e;
  }
  std::vector<int> best(n, std::numeric_limits<int>::max()), from(n, 0);
  std::vector<char> in(n, 0);
  in[0] = 1;
  for (size_t i = 1; i < n; ++i) {
    best[i] = tileDistance(p[i], p[0]);
  }
  for (size_t k = 1; k < n; ++k) {
    const size_t u = nearestOutside(in, best);
    in[u] = 1;
    e.push_back({from[u], static_cast<int>(u)});
    for (size_t i = 0; i < n; ++i) {
      if (!in[i] && tileDistance(p[i], p[u]) < best[i]) {
        best[i] = tileDistance(p[i], p[u]);
        from[i] = static_cast<int>(u);
      }
    }
  }
  return e;
}

void addCands(Problem &P, Sub &s) {
  s.first = static_cast<int>(P.cands.size());
  bool dx = s.x1 != s.x2, dy = s.y1 != s.y2;
  if (!dx || !dy) { // straight: one candidate
    P.cands.push_back({0, 0});
  } else {
    P.cands.push_back({0, 0});
    P.cands.push_back({1, 0});
    int z = P.zPerOrient;
    int lx = std::min(s.x1, s.x2), hx = std::max(s.x1, s.x2), ly = std::min(s.y1, s.y2), hy = std::max(s.y1, s.y2);
    std::set<int> mx, my;
    for (int k = 1; k <= z; ++k) {
      if (hx - lx >= 2) {
        mx.insert(lx + static_cast<int>(std::lround(static_cast<double>(k) * (hx - lx) / (z + 1))));
      }
      if (hy - ly >= 2) {
        my.insert(ly + static_cast<int>(std::lround(static_cast<double>(k) * (hy - ly) / (z + 1))));
      }
    }
    for (int m : mx) {
      if (m > lx && m < hx) {
        P.cands.push_back({2, m});
      }
    }
    for (int m : my) {
      if (m > ly && m < hy) {
        P.cands.push_back({3, m});
      }
    }
  }
  s.count = static_cast<int>(P.cands.size()) - s.first;
}

/// Sums the grid's capacities over its layers, per 2D edge.
void loadCapacities(const RoutingGrid &G, Problem &P) {
  P.g.nx = G.nx;
  P.g.ny = G.ny;
  P.g.capH.assign(static_cast<size_t>(G.ny) * std::max(G.nx - 1, 0), 0.0);
  P.g.capV.assign(static_cast<size_t>(std::max(G.ny - 1, 0)) * G.nx, 0.0);
  for (int l = 0; l < G.nLayers; ++l) {
    for (int y = 0; y < G.ny; ++y) {
      for (int x = 0; x + 1 < G.nx; ++x) {
        P.g.capH[P.g.h(x, y)] += std::max(0, G.hcap[G.hIndex(x, y, l)]);
      }
    }
    for (int y = 0; y + 1 < G.ny; ++y) {
      for (int x = 0; x < G.nx; ++x) {
        P.g.capV[P.g.v(x, y)] += std::max(0, G.vcap[G.vIndex(x, y, l)]);
      }
    }
  }
}

/// Adds a net: its demand (width and spacing), its tiles, and its two-pin sub-nets unless it is exempt or local.
void addNet(Problem &P, const Net &n, int spacing) {
  int ni = static_cast<int>(P.amount.size());
  P.amount.push_back(n.minWidth + spacing);
  P.netId.push_back(n.id);
  P.netName.push_back(n.name);
  std::set<std::pair<int, int>> t;
  for (const Pin &p : n.pins) {
    t.insert({p.x, p.y});
  }
  std::vector<std::pair<int, int>> tiles(t.begin(), t.end());
  P.netTiles.push_back(tiles);
  if (n.pins.size() > 1000 || tiles.size() < 2) {
    return; // exempt (ISPD 2008) or local
  }
  for (auto [a, b] : rmst(tiles)) {
    Sub s{ni, tiles[a].first, tiles[a].second, tiles[b].first, tiles[b].second, 0, 0};
    addCands(P, s);
    P.subs.push_back(s);
  }
}

Problem build(const Design &d, int zPerOrient) {
  Problem P;
  P.zPerOrient = zPerOrient;
  const RoutingGrid &G = d.grid;
  loadCapacities(G, P);
  int spH = std::numeric_limits<int>::max(), spV = spH;
  for (int l = 0; l < G.nLayers; ++l) {
    if (G.hCapLayer[l] > 0) {
      spH = std::min(spH, G.minSpacing[l]);
    }
    if (G.vCapLayer[l] > 0) {
      spV = std::min(spV, G.minSpacing[l]);
    }
  }
  if (spH == std::numeric_limits<int>::max()) {
    spH = 0;
  }
  if (spV == std::numeric_limits<int>::max()) {
    spV = 0;
  }
  // Track use: width + spacing (the format's rule); one value per net (H and V spacings are equal on every ISPD 2008
  // design; the larger is used if not, which overstates demand on the other direction a little).
  for (const Net &n : d.nets) {
    addNet(P, n, std::max(spH, spV));
  }
  return P;
}

/// The optimizer's settings.
struct Settings {
  int iters = 1000, threads = 8, tauEvery = 100, report = 100; ///< iterations (iters), threads, iterations between temperature steps (tau every), and between report lines
  double lr = 0.3, wOf = 500, wBend = 4, wWl = 0.5, scale = 1, tauDecay = 0.9; ///< learning rate (lr), the weights of overflow (w of), bends (w bend) and wirelength (w wl), the overflow term's scale, and the temperature's decay (tau decay)
  std::string f = "sigmoid"; ///< f, the overflow term's function
  unsigned seed = 1; ///< the random seed
};

// fval: the value (v) and derivative (dv), f and f', of the overflow term, at x = (demand - capacity) / (track x scale).
inline void fval(const std::string &f, double x, double &v, double &dv) {
  if (f == "relu") {
    v = x > 0 ? x : 0;
    dv = x > 0 ? 1 : 0;
  } else if (f == "softplus") {
    v = x > 30 ? x : std::log1p(std::exp(x));
    dv = 1.0 / (1.0 + std::exp(-x));
  } else if (f == "exp") {
    double e = std::exp(std::min(x, 30.0));
    v = e;
    dv = e;
  } else { // sigmoid
    double s = 1.0 / (1.0 + std::exp(-x));
    v = s;
    dv = s * (1 - s);
  }
}

/// Overflow of a discrete choice (choice[i] = candidate index within sub-net i), in tracks: sum over edges of
/// max(0, usage - capacity) / track, with track = the smallest net amount (2 on ISPD 2008: width 1 + spacing 1).
struct Discrete {
  double overflow = 0, maxOver = 0; ///< total overflow, and the most over capacity on one edge (max over)
  long long wire = 0, bendCount = 0; ///< wire edges used, and the bend count
};
Discrete evaluate(const Problem &P, const std::vector<int> &choice) {
  std::vector<double> uh(P.g.capH.size(), 0), uv(P.g.capV.size(), 0);
  Discrete r;
  for (size_t i = 0; i < P.subs.size(); ++i) {
    const Sub &s = P.subs[i];
    const Cand &c = P.cands[s.first + choice[i]];
    double a = P.amount[s.net];
    walk(s, c, [&](bool h, int x, int y) {
      (h ? uh[P.g.h(x, y)] : uv[P.g.v(x, y)]) += a;
      ++r.wire;
    });
    r.bendCount += bends(s, c);
  }
  double track = *std::min_element(P.amount.begin(), P.amount.end());
  for (size_t e = 0; e < uh.size(); ++e) {
    double o = std::max(0.0, uh[e] - P.g.capH[e]) / track;
    r.overflow += o;
    r.maxOver = std::max(r.maxOver, o);
  }
  for (size_t e = 0; e < uv.size(); ++e) {
    double o = std::max(0.0, uv[e] - P.g.capV[e]) / track;
    r.overflow += o;
    r.maxOver = std::max(r.maxOver, o);
  }
  return r;
}

/// The expected loss and its gradient with respect to the logits, for given Gumbel noise and temperature. Kept apart
/// from the optimizer so the self-test can check the gradient against finite differences.
struct Engine {
  const Problem &P; ///< the problem (P)
  const Settings &S; ///< the settings (S)
  int T; ///< the thread count (T)
  double track; ///< track: the smallest net amount, one track's use
  std::vector<double> candLen, candBend, prob, grad; ///< per candidate (cand): its length (len), bends (bend), probability (prob) and gradient (grad)
  std::vector<std::vector<double>> dh, dv; ///< each thread's own demand on horizontal (dh) and vertical (dv) edges
  std::vector<double> GH, GV; ///< the overflow term's gradient on horizontal (GH) and vertical (GV) edges
  /// An engine for problem p with settings s.
  Engine(const Problem &p, const Settings &s) : P(p), S(s), T(std::max(1, s.threads)) {
    track = *std::min_element(P.amount.begin(), P.amount.end());
    size_t nc = P.cands.size();
    candLen.assign(nc, 0);
    candBend.assign(nc, 0);
    prob.assign(nc, 0);
    grad.assign(nc, 0);
    for (const Sub &sb : P.subs) {
      for (int k = 0; k < sb.count; ++k) {
        long long len = 0;
        walk(sb, P.cands[sb.first + k], [&](bool, int, int) { ++len; });
        candLen[sb.first + k] = static_cast<double>(len);
        candBend[sb.first + k] = bends(sb, P.cands[sb.first + k]);
      }
    }
    dh.assign(T, std::vector<double>(P.g.capH.size()));
    dv.assign(T, std::vector<double>(P.g.capV.size()));
    GH.assign(P.g.capH.size(), 0);
    GV.assign(P.g.capV.size(), 0);
  }
  /// Runs fn on the T threads in parallel (par), each with its own share of 0..n.
  template <class F> void par(size_t n, F &&fn) {
    std::vector<std::thread> th;
    for (int t = 0; t < T; ++t) {
      th.emplace_back([&, t] { fn(t, n * t / T, n * (t + 1) / T); });
    }
    for (auto &x : th) {
      x.join();
    }
  }
  /// The Gumbel-softmax of one sub-net's candidates, into prob.
  void softmax(const Sub &s, const std::vector<double> &theta, const std::vector<double> &gum, double tau) {
    double mx = -1e300;
    for (int k = 0; k < s.count; ++k) {
      mx = std::max(mx, (theta[s.first + k] + gum[s.first + k]) / tau);
    }
    double z = 0;
    for (int k = 0; k < s.count; ++k) {
      double e = std::exp((theta[s.first + k] + gum[s.first + k]) / tau - mx);
      prob[s.first + k] = e;
      z += e;
    }
    for (int k = 0; k < s.count; ++k) {
      prob[s.first + k] /= z;
    }
  }
  /// The expected demand of sub-nets a to b, into thread t's own arrays.
  void expectedDemand(int t, size_t a, size_t b) {
    std::fill(dh[t].begin(), dh[t].end(), 0.0);
    std::fill(dv[t].begin(), dv[t].end(), 0.0);
    for (size_t i = a; i < b; ++i) {
      const Sub &s = P.subs[i];
      double am = P.amount[s.net];
      for (int k = 0; k < s.count; ++k) {
        double w = prob[s.first + k] * am;
        walk(s, P.cands[s.first + k], [&](bool h, int x, int y) { (h ? dh[t][P.g.h(x, y)] : dv[t][P.g.v(x, y)]) += w; });
      }
    }
  }
  /// Adds one direction's overflow term to the loss, its gradient per edge into G.
  void overflowTerm(const std::vector<double> &cap, const std::vector<std::vector<double>> &dd, std::vector<double> &G, double &loss) {
    for (size_t e = 0; e < cap.size(); ++e) {
      double d = 0;
      for (int t = 0; t < T; ++t) {
        d += dd[t][e];
      }
      double fv, fd;
      fval(S.f, (d - cap[e]) / (track * S.scale), fv, fd);
      loss += S.wOf * fv;
      G[e] = S.wOf * fd / (track * S.scale);
    }
  }
  /// One sub-net's gradient: dLoss/dprob, then through the softmax into gtheta; adds its wire and bend terms to `part`.
  void subGradient(const Sub &s, double tau, double &part, std::vector<double> &gtheta) {
    double am = P.amount[s.net], avg = 0;
    for (int k = 0; k < s.count; ++k) {
      size_t c = s.first + k;
      double g = 0;
      walk(s, P.cands[c], [&](bool h, int x, int y) { g += (h ? GH[P.g.h(x, y)] : GV[P.g.v(x, y)]); });
      double lin = S.wBend * candBend[c] + S.wWl * candLen[c];
      part += prob[c] * lin;
      grad[c] = g * am + lin;
      avg += prob[c] * grad[c];
    }
    for (int k = 0; k < s.count; ++k) {
      size_t c = s.first + k;
      gtheta[c] = prob[c] * (grad[c] - avg) / tau;
    }
  }
  /// Returns the loss; fills gtheta (dLoss/dtheta) and prob.
  double lossGrad(const std::vector<double> &theta, const std::vector<double> &gum, double tau,
                  std::vector<double> &gtheta) {
    const size_t ns = P.subs.size();
    par(ns, [&](int, size_t a, size_t b) {
      for (size_t i = a; i < b; ++i) {
        softmax(P.subs[i], theta, gum, tau);
      }
    });
    par(ns, [&](int t, size_t a, size_t b) { expectedDemand(t, a, b); });
    double loss = 0;
    overflowTerm(P.g.capH, dh, GH, loss);
    overflowTerm(P.g.capV, dv, GV, loss);
    std::vector<double> part(T, 0.0);
    par(ns, [&](int t, size_t a, size_t b) {
      for (size_t i = a; i < b; ++i) {
        subGradient(P.subs[i], tau, part[t], gtheta);
      }
    });
    for (double x : part) {
      loss += x;
    }
    return loss;
  }
};

std::vector<int> argmaxChoice(const Problem &P, const std::vector<double> &theta) {
  std::vector<int> ch(P.subs.size());
  for (size_t i = 0; i < P.subs.size(); ++i) {
    const Sub &s = P.subs[i];
    int bk = 0;
    for (int k = 1; k < s.count; ++k) {
      if (theta[s.first + k] > theta[s.first + bk]) {
        bk = k;
      }
    }
    ch[i] = bk;
  }
  return ch;
}

/// One Adam step (iteration it) of the logits theta along the gradient gt; m and v are its running moments.
void adamStep(int it, double lr, const std::vector<double> &gt, std::vector<double> &m, std::vector<double> &v,
              std::vector<double> &theta) {
  const double b1 = 0.9, b2 = 0.999, eps = 1e-8;
  const double c1 = 1 - std::pow(b1, it), c2 = 1 - std::pow(b2, it);
  for (size_t c = 0; c < theta.size(); ++c) {
    m[c] = b1 * m[c] + (1 - b1) * gt[c];
    v[c] = b2 * v[c] + (1 - b2) * gt[c] * gt[c];
    theta[c] -= lr * (m[c] / c1) / (std::sqrt(v[c] / c2) + eps);
  }
}

// The optimizer (Adam on the logits, Gumbel noise redrawn each iteration). Returns the argmax choice per sub-net.
std::vector<int> optimize(const Problem &P, const Settings &S, bool quiet = false) {
  const size_t nc = P.cands.size();
  std::vector<double> theta(nc), m(nc, 0), v(nc, 0), gt(nc), gum(nc);
  std::mt19937_64 rng(S.seed);
  std::uniform_real_distribution<double> uni(1e-12, 1.0 - 1e-12);
  for (double &t : theta) {
    t = 0.01 * (uni(rng) - 0.5); // the paper: random initialisation
  }
  Engine E(P, S);
  double tau = 1.0;
  for (int it = 1; it <= S.iters; ++it) {
    if (it > 1 && (it - 1) % S.tauEvery == 0) {
      tau *= S.tauDecay;
    }
    for (size_t k = 0; k < nc; ++k) {
      gum[k] = -std::log(-std::log(uni(rng)));
    }
    double loss = E.lossGrad(theta, gum, tau, gt);
    adamStep(it, S.lr, gt, m, v, theta);
    if (!quiet && S.report > 0 && (it % S.report == 0 || it == 1 || it == S.iters)) {
      Discrete r = evaluate(P, argmaxChoice(P, theta));
      std::fprintf(stderr, "dgr: iter %d tau %.3f loss %.1f | argmax: overflow %.0f max %.0f wire %lld bends %lld\n", it,
                   tau, loss, r.overflow, r.maxOver, r.wire, r.bendCount);
    }
  }
  return argmaxChoice(P, theta);
}

/// A straight run of wire along one row or column.
struct Run {
  int line, from, to; ///< its row or column (line), and where it starts (from) and ends (to)
};

/// The maximal straight runs of a set of unit edges keyed (line, position), in order.
std::vector<Run> straightRuns(const std::set<std::pair<int, int>> &edges) {
  std::vector<Run> runs;
  for (const auto &[line, at] : edges) {
    if (!runs.empty() && runs.back().line == line && runs.back().to == at) {
      ++runs.back().to;
    } else {
      runs.push_back({line, at, at + 1});
    }
  }
  return runs;
}

/// A segment's line in the route file: its two tiles' centers on one layer.
std::string segmentText(const RoutingGrid &G, std::pair<int, int> a, std::pair<int, int> b, int layer) {
  auto point = [&](const std::pair<int, int> &t) {
    return "(" + std::to_string(G.llx + static_cast<long long>(t.first) * G.tileW + G.tileW / 2) + "," +
           std::to_string(G.lly + static_cast<long long>(t.second) * G.tileH + G.tileH / 2) + "," + std::to_string(layer) + ")";
  };
  return point(a) + "-" + point(b);
}

/// The segment lines of one net: the chosen candidates of its sub-nets (subs) as maximal straight wires.
std::vector<std::string> netSegments(const RoutingGrid &G, const Problem &P, const std::vector<size_t> &subs,
                                     const std::vector<int> &choice) {
  std::set<std::pair<int, int>> hs, vs; // unit edges, keyed (y, x) for H and (x, y) for V
  for (size_t i : subs) {
    walk(P.subs[i], P.cands[P.subs[i].first + choice[i]],
         [&](bool h, int x, int y) { (h ? hs : vs).insert(h ? std::pair<int, int>{y, x} : std::pair<int, int>{x, y}); });
  }
  std::vector<std::string> segs;
  for (const Run &r : straightRuns(hs)) {
    segs.push_back(segmentText(G, {r.from, r.line}, {r.to, r.line}, 1));
  }
  for (const Run &r : straightRuns(vs)) {
    segs.push_back(segmentText(G, {r.line, r.from}, {r.line, r.to}, 2));
  }
  return segs;
}

// Writes the chosen paths: per net the union of its unit edges, merged into maximal straight runs.
void writeRoute(const Design &d, const Problem &P, const std::vector<int> &choice, const std::string &path) {
  const RoutingGrid &G = d.grid;
  std::vector<std::vector<size_t>> byNet(P.amount.size());
  for (size_t i = 0; i < P.subs.size(); ++i) {
    byNet[P.subs[i].net].push_back(i);
  }
  std::ofstream out(path);
  if (!out) {
    throw std::runtime_error("cannot write " + path);
  }
  for (size_t n = 0; n < P.amount.size(); ++n) {
    if (d.nets[n].pins.size() > 1000 || P.netTiles[n].size() < 2) {
      continue; // exempt, or all pins in one tile: left out of the file, as pd39route's own output does (gr_verify
    }
                // counts a listed net with no segments as unrouted; Part 246 D2's first two runs, 43078 such nets)
    const std::vector<std::string> segs = netSegments(G, P, byNet[n], choice);
    out << P.netName[n] << " " << P.netId[n] << " " << segs.size() << "\n";
    for (const std::string &s : segs) {
      out << s << "\n";
    }
    out << "!\n";
  }
}

Settings readSettings() {
  Settings S;
  S.iters = envI("DGR_ITERS", S.iters);
  S.lr = envD("DGR_LR", S.lr);
  S.wOf = envD("DGR_W_OF", S.wOf);
  S.wBend = envD("DGR_W_BEND", S.wBend);
  S.wWl = envD("DGR_W_WL", S.wWl);
  S.f = envS("DGR_F", "sigmoid");
  S.scale = envD("DGR_SCALE", S.scale);
  S.seed = static_cast<unsigned>(envI("DGR_SEED", 1));
  S.threads = envI("DGR_THREADS", S.threads);
  S.tauDecay = envD("DGR_TAU_DECAY", S.tauDecay);
  S.tauEvery = envI("DGR_TAU_EVERY", S.tauEvery);
  S.report = envI("DGR_REPORT", S.report);
  if (S.f != "sigmoid" && S.f != "relu" && S.f != "softplus" && S.f != "exp") {
    throw std::runtime_error("DGR_F must be sigmoid, relu, softplus or exp (got " + S.f + ")");
  }
  if (S.iters < 1 || S.lr <= 0 || S.scale <= 0 || S.tauEvery < 1 || S.tauDecay <= 0 || S.threads < 1) {
    throw std::runtime_error("DGR_ITERS, DGR_LR, DGR_SCALE, DGR_TAU_EVERY, DGR_TAU_DECAY, DGR_THREADS must be positive");
  }
  return S;
}

// --- self-test ---------------------------------------------------------------------------------------------------

Design tinyDesign(const std::string &text) { return readGrText(text, "selftest"); }

/// Collects the self-test results; prints each as "pass" or "FAIL".
struct SelfCheck {
  bool ok = true; ///< whether every check has passed so far (ok)
  /// Notes one check: c is whether it passed, `what` names it.
  void operator()(bool c, const char *what) {
    std::cerr << "dgr selftest: " << what << ": " << (c ? "pass" : "FAIL") << "\n";
    ok &= c;
  }
};

// 3. Z candidates: a 2-bend path over a wide box exists and has the right length.
void testZCandidates(SelfCheck &check) {
  const std::string g3 = "grid 6 6 2\nvertical capacity 0 4\nhorizontal capacity 4 0\nminimum width 1 1\n"
                         "minimum spacing 1 1\nvia spacing 1 1\n0 0 10 10\nnum net 1\nA 0 2 1\n5 5 1\n55 45 1\n0\n";
  Design d3 = tinyDesign(g3);
  Problem P3 = build(d3, 2);
  bool lenOk = true;
  for (int k = 0; k < P3.subs[0].count; ++k) {
    long long len = 0;
    walk(P3.subs[0], P3.cands[P3.subs[0].first + k], [&](bool, int, int) { ++len; });
    lenOk &= len == 9;
  }
  check(P3.subs[0].count == 6 && lenOk, "Z candidates: 2 L + 2 + 2 Z, every one monotone (length 9)");
}

// 4. the derivative f' agrees with a finite difference, for every f.
void testDerivative(SelfCheck &check) {
  bool fd = true;
  for (const char *f : {"sigmoid", "relu", "softplus", "exp"}) {
    for (double x : {-2.0, -0.3, 0.4, 1.7}) {
      double v1, d1v, v2, d2v, v0, d0;
      fval(f, x - 1e-6, v1, d1v);
      fval(f, x + 1e-6, v2, d2v);
      fval(f, x, v0, d0);
      fd &= std::fabs((v2 - v1) / 2e-6 - d0) < 1e-4 * std::max(1.0, std::fabs(d0));
    }
  }
  check(fd, "f' agrees with a finite difference for every f");
}

/// Whether the gradient agrees with a central finite difference on every logit, for one overflow function f.
bool gradientMatches(const Problem &P4, const char *f) {
  bool gok = true;
  Settings S4;
  S4.f = f;
  S4.threads = 2;
  S4.wBend = 3;
  S4.wWl = 0.7;
  Engine E(P4, S4);
  size_t nc = P4.cands.size();
  std::mt19937_64 r(7);
  std::uniform_real_distribution<double> u(-1, 1);
  std::vector<double> th(nc), gm(nc), g(nc), g2(nc);
  for (size_t k = 0; k < nc; ++k) {
    th[k] = u(r);
    gm[k] = 0.3 * u(r);
  }
  E.lossGrad(th, gm, 0.7, g);
  for (size_t k = 0; k < nc; ++k) {
    std::vector<double> tp = th, tm = th;
    tp[k] += 1e-6;
    tm[k] -= 1e-6;
    double lp = E.lossGrad(tp, gm, 0.7, g2), lm = E.lossGrad(tm, gm, 0.7, g2);
    double num = (lp - lm) / 2e-6;
    gok &= std::fabs(num - g[k]) < 1e-4 * std::max(1.0, std::fabs(g[k]));
  }
  return gok;
}

// 4b. The whole gradient (overflow through the edges, bends, wire, the Gumbel-softmax at tau 0.7) agrees with a
// central finite difference of the loss, on a problem with Z candidates and contention, for sigmoid and softplus.
void testFullGradient(SelfCheck &check) {
  const std::string g4 = "grid 5 5 2\nvertical capacity 0 2\nhorizontal capacity 2 0\nminimum width 1 1\n"
                         "minimum spacing 1 1\nvia spacing 1 1\n0 0 10 10\nnum net 3\n"
                         "A 0 2 1\n5 5 1\n45 35 1\nB 1 3 1\n5 15 1\n45 45 1\n25 5 1\nC 2 2 1\n15 5 1\n35 45 1\n0\n";
  Design d4 = tinyDesign(g4);
  Problem P4 = build(d4, 1);
  bool gok = true;
  for (const char *f : {"sigmoid", "softplus"}) {
    gok &= gradientMatches(P4, f);
  }
  check(gok && P4.cands.size() > 6, "the full gradient agrees with a finite difference (sigmoid, softplus)");
}

// 5. The writer: a straight net and an L net produce merged segments that the format accepts.
void testWriter(SelfCheck &check, const Design &d1, const Problem &P1, const std::vector<int> &ch) {
  std::string tmp = "/tmp/dgr_selftest.route";
  writeRoute(d1, P1, ch, tmp);
  std::ifstream in(tmp);
  std::string all((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  check(all.find("A 0 2\n") != std::string::npos && all.find("B 1 2\n") != std::string::npos, "route file: both nets, two merged segments each");
  // A net with all pins in one tile is left out of the file.
  const std::string g6 = "grid 3 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\nminimum width 1 1\n"
                         "minimum spacing 1 1\nvia spacing 1 1\n0 0 10 10\nnum net 2\n"
                         "A 0 2 1\n5 5 1\n25 25 1\nL 1 2 1\n12 12 1\n18 17 1\n0\n";
  Design d6 = tinyDesign(g6);
  Problem P6 = build(d6, 0);
  writeRoute(d6, P6, std::vector<int>(P6.subs.size(), 0), tmp);
  std::ifstream in6(tmp);
  std::string all6((std::istreambuf_iterator<char>(in6)), std::istreambuf_iterator<char>());
  check(all6.find("A 0 ") != std::string::npos && all6.find("L 1") == std::string::npos, "route file: a one-tile net is left out");
  std::remove(tmp.c_str());
}

int selftest() {
  SelfCheck check;
  // 1. Two nets on a 3x3 grid, each needing one bend, capacity 1 track per edge: only disjoint L-shapes give zero
  // overflow. Net A from (0,0) to (2,2); net B from (0,2)... arranged so the two "H first" choices collide.
  const std::string g1 = "grid 3 3 2\nvertical capacity 0 2\nhorizontal capacity 2 0\nminimum width 1 1\n"
                         "minimum spacing 1 1\nvia spacing 1 1\n0 0 10 10\nnum net 2\n"
                         "A 0 2 1\n5 5 1\n25 25 1\nB 1 2 1\n5 15 1\n25 25 1\n0\n";
  Design d1 = tinyDesign(g1);
  Problem P1 = build(d1, 0);
  check(P1.subs.size() == 2 && P1.cands.size() == 4, "two sub-nets, two L candidates each");
  Settings S;
  S.iters = 300;
  S.threads = 2;
  S.report = 0;
  std::vector<int> ch = optimize(P1, S, true);
  check(evaluate(P1, ch).overflow == 0, "tiny contention resolved to zero overflow");
  // 2. All four forced choices on the same tiny problem: evaluate() agrees with a hand count.
  {
    int best = 1 << 30, worst = 0;
    for (int a = 0; a < 2; ++a) {
      for (int b = 0; b < 2; ++b) {
        int o = static_cast<int>(evaluate(P1, {a, b}).overflow);
        best = std::min(best, o);
        worst = std::max(worst, o);
      }
    }
    check(best == 0 && worst > 0, "the choice matters (some pair overflows, some does not)");
  }
  testZCandidates(check);
  testDerivative(check);
  testFullGradient(check);
  testWriter(check, d1, P1, ch);
  std::cerr << "dgr selftest: " << (check.ok ? "pass" : "FAIL") << "\n";
  return check.ok ? 0 : 1;
}

} // namespace

/// The main program: solves one design, or runs the self-test.
int main(int argc, char **argv) {
  try {
    if (argc == 2 && std::string(argv[1]) == "--selftest") {
      return selftest();
    }
    if (argc != 3) {
      std::cerr << "usage: dgr design.gr out.route | dgr --selftest\n";
      return 2;
    }
    Settings S = readSettings();
    int z = envI("DGR_Z", 0);
    if (z < 0) {
      throw std::runtime_error("DGR_Z must be >= 0");
    }
    Design d = readGr(argv[1]);
    Problem P = build(d, z);
    std::fprintf(stderr, "dgr: %zu nets, %zu sub-nets, %zu candidates (Z per orientation %d); f %s, lr %g, %d iterations, "
                         "w_of %g w_bend %g w_wl %g, seed %u, %d threads\n",
                 d.nets.size(), P.subs.size(), P.cands.size(), z, S.f.c_str(), S.lr, S.iters, S.wOf, S.wBend, S.wWl, S.seed,
                 S.threads);
    std::vector<int> ch = optimize(P, S);
    Discrete r = evaluate(P, ch);
    std::fprintf(stderr, "dgr: final argmax: 2D overflow %.0f tracks, max %.0f, wire %lld (before merging a net's overlaps), bends %lld\n",
                 r.overflow, r.maxOver, r.wire, r.bendCount);
    writeRoute(d, P, ch, argv[2]);
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "dgr: " << e.what() << "\n";
    return 1;
  }
}
