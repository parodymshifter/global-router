// layer_swap_wires.h -- a route's wires as runs and the greedy layer swaps on them, for layer_swap.cpp: the compiled
// form of layer_swap_wires.py and layer_swap_count.py's swap_pass, with the same order and arithmetic, so the routes are
// identical (HISTORY_COST_SWEEP.md Part 308).

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

const int kBucket = 16; ///< GCell steps per bucket of the track index
const size_t kTop = 6;  ///< partners of one wire whose vias are counted, best first

/// One straight wire of a net: steps [lo, hi) of track c on layer z (from 0); vertical when v is 1.
struct Run {
  int net, z, v, c, lo, hi; ///< net, layer, direction, track and the steps
  bool alive;               ///< alive until a swap moves it
};

/// The layers (one bit each) a net's pins use at one GCell.
struct PinAt {
  int x, y;        ///< GCell (x, y)
  unsigned layers; ///< the layers used there, one bit each
};

/// A possible exchange: what it gains, the partner run and the steps [lo, hi) exchanged.
struct Swap {
  double gain;         ///< the gain in modelled score
  int partner, lo, hi; ///< the partner run and the steps
  /// Order: by gain, then by partner.
  bool operator<(const Swap &o) const { return gain != o.gain ? gain < o.gain : partner < o.partner; }
};

/// The span of a stack over these layers: the vias it needs (highest minus lowest).
inline int span(unsigned layers) {
  return layers == 0 ? 0 : (31 - __builtin_clz(layers)) - __builtin_ctz(layers);
}

/// Every wire of a route, findable by net and by track, with the cost model's numbers.
struct Wires {
  std::vector<double> R, C;                    ///< R and C per layer
  double um = 0, viaPrice = 0;                 ///< um: a GCell's width in microns; the price of one via
  std::vector<std::pair<double, double>> coef; ///< coef, per net: score per micron and unit of C, of R
  std::vector<Run> runs;                       ///< all runs ever made; a moved one stays, not alive
  std::vector<std::vector<int>> byNet;         ///< per net: its runs
  std::vector<std::vector<PinAt>> pins;        ///< per net: its pins' layers
  std::vector<char> changed;                   ///< per net: changed by a swap

  /// Resizes the tables (resize) for the nets and the grid.
  void resize(size_t nets, int gridSide) {
    side_ = gridSide;
    byNet.resize(nets);
    pins.resize(nets);
    changed.assign(nets, 0);
    index_.resize(C.size() * 2 * static_cast<size_t>(side_) * static_cast<size_t>(side_ / kBucket + 1));
  }

  /// Adds one run.
  void add(int net, int z, int v, int c, int lo, int hi) {
    const int k = static_cast<int>(runs.size());
    runs.push_back({net, z, v, c, lo, hi, true});
    byNet[net].push_back(k);
    for (int b = lo / kBucket; b <= (hi - 1) / kBucket; ++b) {
      bucket(z, v, c, b).push_back(k);
    }
  }

  /// The net's rate: modelled score per GCell step on layer z.
  double rate(int net, int z) const { return (coef[net].first * C[z] + coef[net].second * R[z]) * um; }

  /// The total modelled score of all wire.
  double total() const {
    double sum = 0;
    for (const Run &r : runs) {
      sum += r.alive ? rate(r.net, r.z) * (r.hi - r.lo) : 0.0;
    }
    return sum;
  }

  /// One greedy pass over the wires that cost at least `floor`, dearest first: (swaps made, their net gain).
  std::pair<long, double> swapPass(double floor) {
    std::vector<std::pair<double, int>> order;
    for (size_t k = 0; k < runs.size(); ++k) {
      const double cost = runs[k].alive ? rate(runs[k].net, runs[k].z) * (runs[k].hi - runs[k].lo) : -1.0;
      if (runs[k].alive && cost >= floor) {
        order.emplace_back(cost, static_cast<int>(k));
      }
    }
    std::sort(order.rbegin(), order.rend());
    std::pair<long, double> done(0, 0.0);
    for (const auto &[cost, k] : order) {
      Swap s{};
      if (runs[k].alive && bestSwap(k, s)) {
        exchange(k, s);
        ++done.first;
        done.second += s.gain;
      }
    }
    return done;
  }

  /// The vias added by moving run k's part [lo, hi) to layer q.
  int viasAdded(int k, int lo, int hi, int q) const {
    const Run &r = runs[k];
    int n = 0;
    for (int s = lo; s <= hi; ++s) {
      unsigned others = r.v ? layersAt(r.net, r.c, s, k) : layersAt(r.net, s, r.c, k);
      if ((s == lo && r.lo < lo) || (s == hi && hi < r.hi)) {
        others |= 1U << r.z;
      }
      n += span(others | 1U << q) - span(others | 1U << r.z);
    }
    return n;
  }

 private:
  int side_ = 0;                        ///< the grid's larger side
  std::vector<std::vector<int>> index_; ///< the index: per layer, direction, track and bucket, the runs there

  /// The index entry of one bucket of a track.
  std::vector<int> &bucket(int z, int v, int c, int b) {
    const size_t perTrack = static_cast<size_t>(side_ / kBucket + 1);
    return index_[((static_cast<size_t>(z) * 2 + v) * side_ + c) * perTrack + b];
  }

  /// Takes run k out (takeOut).
  void takeOut(int k) {
    Run &r = runs[k];
    r.alive = false;
    auto drop = [k](std::vector<int> &list) { list.erase(std::find(list.begin(), list.end(), k)); };
    drop(byNet[r.net]);
    for (int b = r.lo / kBucket; b <= (r.hi - 1) / kBucket; ++b) {
      drop(bucket(r.z, r.v, r.c, b));
    }
  }

  /// The layers a net touches at a GCell without run `skip`.
  unsigned layersAt(int net, int x, int y, int skip) const {
    unsigned out = 0;
    for (const PinAt &p : pins[net]) {
      out |= p.x == x && p.y == y ? p.layers : 0U;
    }
    for (int k : byNet[net]) {
      const Run &r = runs[k];
      const int along = r.v ? y : x;
      if (k != skip && (r.v ? x : y) == r.c && r.lo <= along && along <= r.hi) {
        out |= 1U << r.z;
      }
    }
    return out;
  }

  /// The runs of layer q beside run r, without repeats.
  std::vector<int> beside(const Run &r, int q) {
    std::vector<int> out;
    for (int b = r.lo / kBucket; b <= (r.hi - 1) / kBucket; ++b) {
      for (int j : bucket(q, r.v, r.c, b)) {
        if (runs[j].net != r.net && runs[j].lo < r.hi && r.lo < runs[j].hi) {
          out.push_back(j);
        }
      }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
  }

  /// Partners for run k: wires beside it on a layer better for it, the best kTop by gain before vias.
  std::vector<Swap> partners(int k) {
    const Run r = runs[k];
    std::vector<Swap> out;
    for (int q = 1; q < static_cast<int>(C.size()); ++q) {
      if (q % 2 != r.z % 2 || q == r.z || !(rate(r.net, q) < rate(r.net, r.z))) {
        continue;
      }
      for (int j : beside(r, q)) {
        const int lo = std::max(r.lo, runs[j].lo), hi = std::min(r.hi, runs[j].hi), other = runs[j].net;
        const double gain = (rate(r.net, r.z) - rate(r.net, q) + rate(other, q) - rate(other, r.z)) * (hi - lo);
        if (gain > 0) {
          out.push_back({gain, j, lo, hi});
        }
      }
    }
    std::sort(out.rbegin(), out.rend());
    out.resize(std::min(out.size(), kTop));
    return out;
  }

  /// Run k's best swap after vias, into `best` (gain: net of vias); false when none gains.
  bool bestSwap(int k, Swap &best) {
    bool found = false;
    for (const Swap &s : partners(k)) {
      if (found && s.gain <= best.gain) {
        break;
      }
      const int q = runs[s.partner].z, p = runs[k].z;
      const double net = s.gain - viaPrice * (viasAdded(k, s.lo, s.hi, q) + viasAdded(s.partner, s.lo, s.hi, p));
      if (net > 0 && (!found || net > best.gain)) {
        best = {net, s.partner, s.lo, s.hi};
        found = true;
      }
    }
    return found;
  }

  /// Exchanges the layers of run k and its partner over the swap's steps.
  void exchange(int k, const Swap &s) {
    const int p = runs[k].z, q = runs[s.partner].z;
    move(k, s.lo, s.hi, q);
    move(s.partner, s.lo, s.hi, p);
  }

  /// Moves run k's part [lo, hi) to layer q; the rest stays.
  void move(int k, int lo, int hi, int q) {
    const Run r = runs[k];
    takeOut(k);
    changed[r.net] = 1;
    add(r.net, q, r.v, r.c, lo, hi);
    if (r.lo < lo) {
      add(r.net, r.z, r.v, r.c, r.lo, lo);
    }
    if (hi < r.hi) {
      add(r.net, r.z, r.v, r.c, hi, r.hi);
    }
  }
};
