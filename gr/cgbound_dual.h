// cgbound_dual.h -- bounds and trees for nets with more than --exact pin nodes (Part 304, --big dual)
// Part of cgbound.cpp; included once, inside it, after cgbound_graph.h and its standard-library includes.
//
// Two lower bounds on a net's Steiner tree cost, both valid at any lengths:
//   * one pin node per group of pin nodes already joined by zero-length edges: when at most --exact groups are left,
//     their exact tree (Dreyfus-Wagner) costs what the whole net's does, up to the lengths counted as zero;
//   * otherwise Wong's dual ascent (1984) on the bidirected cut relaxation: each edge becomes two arcs; a set of nodes
//     that holds a pin node but not the root must be entered, so the smallest remaining length of its entering arcs is
//     added to the bound and taken off those arcs, until the root reaches every pin node along used-up arcs.
// The used-up arcs also guide a second tree, kept when it is cheaper than the shortest-path one.

#pragma once

namespace {

const double kZeroLen = 1e-6; ///< an edge at most this long counts as free in both bounds (it only lowers them)

/// One net's dual ascent on the bidirected graph.
class DualAscent {
 public:
  /// The ascent for `terms` (terms[0] is the root) over graph G at lengths len.
  DualAscent(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms);
  /// Runs it; the lower bound on the net's tree cost.
  double run();
  /// The length left (left) on edge e in its cheaper direction (0: used up).
  double left(int e) const { return std::min(rc[2 * e], rc[2 * e + 1]); }

 private:
  bool grow(int t);
  double raise();

  const Graph &G;
  const std::vector<int> &terms;
  std::vector<double> rc;   // arc 2e: a -> b of edge e, 2e + 1: b -> a; the length left on it
  std::vector<int> mark;    // mark: the last growth that reached each node
  std::vector<int> set;     // set: the nodes that reach the grown pin node along used-up arcs
  std::vector<int> cut;     // cut: the arcs entering them
  int stamp = 0;
};

DualAscent::DualAscent(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms)
    : G(G), terms(terms), rc(2 * G.edges.size()), mark(static_cast<size_t>(G.nNodes), 0) {
  for (size_t e = 0; e < G.edges.size(); ++e) {
    rc[2 * e] = rc[2 * e + 1] = len[e] <= kZeroLen ? 0.0 : len[e];
  }
}

// Grows the set (grow): collects the nodes that reach t along used-up arcs, and the arcs entering them; false when the root is among them.
bool DualAscent::grow(int t) {
  ++stamp;
  set.assign(1, t);
  cut.clear();
  mark[t] = stamp;
  for (size_t i = 0; i < set.size(); ++i) {
    const int v = set[i];
    if (v == terms[0]) {
      return false;
    }
    for (auto [u, e] : G.adj[v]) {
      const int arc = G.edges[e].a == u ? 2 * e : 2 * e + 1;
      if (mark[u] == stamp) {
        continue;
      }
      if (rc[arc] > 0) {
        cut.push_back(arc);
      } else {
        mark[u] = stamp;
        set.push_back(u);
      }
    }
  }
  // arcs met before their tail joined the set lie inside it
  cut.erase(std::remove_if(cut.begin(), cut.end(), [&](int arc) {
              const Graph::Edge &e = G.edges[arc / 2];
              return mark[arc % 2 == 0 ? e.a : e.b] == stamp;
            }), cut.end());
  return true;
}

// Raises the bound (raise): takes the shortest remaining length of the cut off all its arcs; returns it.
double DualAscent::raise() {
  double d = kInf;
  for (int arc : cut) {
    d = std::min(d, rc[arc]);
  }
  for (int arc : cut) {
    rc[arc] = rc[arc] - d < 1e-12 ? 0.0 : rc[arc] - d; // a rounding remainder counts as used up (the bound only falls)
  }
  return d;
}

double DualAscent::run() {
  using QE = std::pair<size_t, int>; // the size of a pin node's cut when last grown, the pin node
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
  for (size_t i = 1; i < terms.size(); ++i) {
    pq.push({0, terms[i]});
  }
  double bound = 0;
  while (!pq.empty()) {
    const int t = pq.top().second;
    pq.pop();
    if (!grow(t) || cut.empty()) {
      continue; // the root reaches it
    }
    if (pq.empty() || cut.size() <= pq.top().first) { // the smallest cut first
      bound += raise();
    }
    pq.push({cut.size(), t});
  }
  return bound;
}

// Marks in `seen` every node that edges of at most kZeroLen join to `start`.
void markFreeGroup(const Graph &G, const std::vector<double> &len, int start, std::vector<char> &seen) {
  std::vector<int> todo(1, start);
  seen[start] = 1;
  while (!todo.empty()) {
    const int v = todo.back();
    todo.pop_back();
    for (auto [u, e] : G.adj[v]) {
      if (len[e] <= kZeroLen && !seen[u]) {
        seen[u] = 1;
        todo.push_back(u);
      }
    }
  }
}

// One of `terms` per group joined by edges of at most kZeroLen, the first of each group in the order given.
std::vector<int> freeGroups(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms) {
  std::vector<char> seen(static_cast<size_t>(G.nNodes), 0);
  std::vector<int> pick;
  for (int t : terms) {
    if (!seen[t]) {
      pick.push_back(t);
      markFreeGroup(G, len, t, seen);
    }
  }
  return pick;
}

const double kDetour = 10; ///< detour factor: how much dearer an edge the ascent did not use up is made for the second tree
const size_t kStarts = 8; ///< starting pin nodes tried for a large net's tree

// Replaces `tree` by the cheapest, at lengths len, of the shortest-path trees at lengths `guide` grown from up to
// kStarts of the pin nodes, when that one is cheaper.
void keepCheaper(const Graph &G, const std::vector<double> &len, const std::vector<double> &guide,
                 std::vector<int> terms, Scratch &s, std::vector<int> &tree) {
  double best = treeCost(tree, len);
  std::vector<int> other;
  const size_t step = std::max<size_t>(1, terms.size() / kStarts);
  for (size_t i = 0; i < terms.size(); i += step) {
    std::swap(terms[0], terms[i]);
    shortestPathTree(G, guide, terms, s, other);
    std::swap(terms[0], terms[i]);
    const double cost = treeCost(other, len);
    if (cost < best) {
      best = cost;
      tree = other;
    }
  }
}

// A large net's lower bound at lengths len (every one above 0), and its cheapest tree found (`tree`).
double boundLargeNet(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms, int exact,
                     Scratch &s, std::vector<int> &tree) {
  shortestPathTree(G, len, terms, s, tree);
  std::vector<double> guide = len;
  const std::vector<int> groups = freeGroups(G, len, terms);
  if (static_cast<int>(groups.size()) <= exact) {
    std::vector<int> core;
    const double v = dreyfusWagner(G, len, groups, s, &core);
    for (int e : core) {
      guide[e] = 0;
    }
    keepCheaper(G, len, guide, terms, s, tree);
    return std::max(0.0, v - kEps * G.nNodes);
  }
  DualAscent da(G, len, terms);
  const double v = da.run();
  for (size_t e = 0; e < guide.size(); ++e) {
    guide[e] += kDetour * da.left(static_cast<int>(e)); // keep to used-up arcs, at their real lengths
  }
  keepCheaper(G, len, guide, terms, s, tree);
  return std::max(0.0, v - kEps * G.nNodes);
}

} // namespace
