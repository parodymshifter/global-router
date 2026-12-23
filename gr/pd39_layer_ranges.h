// pd39_layer_ranges.h -- the table of a node's layer ranges, shared since Part 292 by layer assignment and the 3D pattern stage: a
// node's via stack spans a range [lo, hi] of layers, and each child edge takes its cheapest layer inside it. Included once, by
// pd39_core15.h; not a standalone header: it uses the types the code before it declares.
#pragma once

/// Sorts the ranges in `order` by base[range], keeping the order of equals: an insertion sort. Part 264 timed three orderings on
/// 38377 dumped instances (gr/gpu/la_metal_bench.mm, LA_ORDER): insertion 0.753 s, std::stable_sort 0.770 s, a heap popped only
/// as far as each parent layer reads 0.828 s. At most L (L + 1) / 2 ranges.
template <class Order, class Base> inline void sortByBase(Order &order, const Base &base) {
  for (size_t i = 1; i < order.size(); ++i) {
    const int v = order[i];
    const double b = base[v];
    size_t j = i;
    for (; j > 0 && b < base[order[j - 1]]; --j) {
      order[j] = order[j - 1];
    }
    order[j] = v;
  }
}

/// The range chosen for one parent layer.
struct RangePick {
  double cost;      ///< its cost; the start value when none was chosen
  int range = -1;   ///< lo x L + hi, or -1
  bool any = false; ///< whether some range reached the layers asked for
};

/// A node's layer ranges, numbered lo x L + hi, with their costs before the via demand.
struct LayerRanges {
  size_t kids = 0;            ///< kids: the node's child edges
  std::vector<double> base;   ///< per range: base cost: the stack's own cost and each child's cheapest cost inside it
  std::vector<uint64_t> cov;  ///< per range: cov, the layers covered: those its children take, as bits
  std::vector<int> choice;    ///< choice per range and child: the layer taken
  std::vector<int> order;     ///< order of trial: the ranges every child has a layer in, cheapest first
  std::vector<double> best;   ///< best cost while filling: each child's cheapest cost since lo
  std::vector<int> bestLayer; ///< while filling: the layer of that cost

  /// Fills the table for a node with `nKids` children: childCost(child, layer) and stackCost(lo, hi) are the costs.
  template <class ChildCost, class StackCost>
  void fill(int L, double kInf, size_t nKids, const ChildCost &childCost, const StackCost &stackCost) {
    kids = nKids;
    const size_t ranges = static_cast<size_t>(L) * L;
    base.resize(ranges);
    cov.resize(ranges);
    choice.resize(ranges * kids);
    bestLayer.resize(kids);
    order.clear();
    for (int lo = 0; lo < L; ++lo) {
      best.assign(kids, kInf);
      for (int hi = lo; hi < L; ++hi) {
        offerLayer(hi, childCost);
        if (closeRange(static_cast<size_t>(lo) * L + hi, kInf, stackCost(lo, hi))) {
          order.push_back(lo * L + hi);
        }
      }
    }
    sortByBase(order, base);
  }

  /// The cheapest range that spans [hiMin, loMax]; price(range, lo, hi) adds the via demand to its base. With `stop`, demand is never
  /// negative, so the search ends at the first base above the best cost. Equal costs: the lower range number.
  template <class Price> GR_INLINE RangePick cheapest(int L, double kInf, int loMax, int hiMin, bool stop, const Price &price) const {
    RangePick pick{kInf};
    for (int rs : order) {
      const int lo = rs / L, hi = rs % L;
      if (lo > loMax || hi < hiMin) {
        continue;
      }
      pick.any = true;
      if (stop && base[rs] > pick.cost) {
        break;
      }
      const double c = price(rs, lo, hi);
      if (c < pick.cost || (pick.range >= 0 && c == pick.cost && rs < pick.range)) {
        pick.cost = c;
        pick.range = rs;
      }
    }
    return pick;
  }

private:
  /// Lets every child take layer hi if it is cheaper than its best since lo.
  template <class ChildCost> GR_INLINE void offerLayer(int hi, const ChildCost &childCost) {
    for (size_t k = 0; k < kids; ++k) {
      const double d = childCost(k, hi);
      if (d < best[k]) {
        best[k] = d;
        bestLayer[k] = hi;
      }
    }
  }

  /// Stores one range from the children's best layers and the stack's cost c; false when a child has no layer in it.
  GR_INLINE bool closeRange(size_t rs, double kInf, double c) {
    uint64_t covered = 0;
    for (size_t k = 0; k < kids; ++k) {
      if (best[k] >= kInf) {
        return false;
      }
      c += best[k];
      covered |= uint64_t(1) << bestLayer[k];
      choice[rs * kids + k] = bestLayer[k];
    }
    base[rs] = c;
    cov[rs] = covered;
    return true;
  }
};
