// steiner_min.cpp -- rectilinear Steiner minimum tree (RSMT) lengths for point sets, a diagnostic for
// HISTORY_COST_SWEEP.md Part 239 (how far the routed trees of critical nets sit above the Steiner minimum).
// Standard library only.
//
//   ./steiner_min [--exact-max K] [--heur-max K] [--batch-max K] < nets.txt > out.txt      |   ./steiner_min --selftest
//
// Input, one net per line: "ID x1 y1 x2 y2 ..." (integer GCell coordinates; duplicates are merged).
// Output, one line per net: "ID k hpwl mst rsmt method", k the number of distinct points, hpwl the bounding box
// half-perimeter, mst the rectilinear minimum spanning tree, rsmt the Steiner length, method:
//   E  exact: Dreyfus-Wagner over the Hanan grid (Hanan 1966: some RSMT uses only Hanan points), k <= exact-max (10)
//   H  iterated 1-Steiner (Kahng-Robins 1992), an upper bound on the RSMT, k <= heur-max (30)
//   B  batched iterated 1-Steiner (Kahng-Robins): each round scores every Hanan point against the current MST, then adds
//      them best first while each still gains, then drops Steiner points of MST degree <= 2; an upper bound on the
//      RSMT, k <= batch-max (400)
//   N  not computed (rsmt -1); hpwl and ceil(2 mst / 3) (Hwang 1976) still bound it from below
//   T  k <= 1 (length 0)
#include <algorithm>
#include <cstdio>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using std::binary_search;
using std::cin;
using std::find;
using std::getline;
using std::istringstream;
using std::make_pair;
using std::max;
using std::min;
using std::mt19937;
using std::pair;
using std::sort;
using std::string;
using std::unique;
using std::vector;
typedef pair<long, long> P;

static long md(const P &a, const P &b) { return labs(a.first - b.first) + labs(a.second - b.second); }

static long mst(const vector<P> &p) {
  size_t n = p.size();
  if (n < 2) {
    return 0;
  }
  vector<long> d(n, -1);
  vector<char> in(n, 0);
  in[0] = 1;
  for (size_t i = 1; i < n; i++) {
    d[i] = md(p[0], p[i]);
  }
  long tot = 0;
  for (size_t it = 1; it < n; it++) {
    size_t b = 0;
    long bd = -1;
    for (size_t i = 0; i < n; i++) {
      if (!in[i] && (bd < 0 || d[i] < bd)) {
        bd = d[i], b = i;
      }
    }
    in[b] = 1;
    tot += bd;
    for (size_t i = 0; i < n; i++) {
      if (!in[i]) {
        d[i] = min(d[i], md(p[b], p[i]));
      }
    }
  }
  return tot;
}

static long hpwl(const vector<P> &p) {
  if (p.empty()) {
    return 0;
  }
  long x0 = p[0].first, x1 = x0, y0 = p[0].second, y1 = y0;
  for (auto &q : p) {
    x0 = min(x0, q.first), x1 = max(x1, q.first), y0 = min(y0, q.second), y1 = max(y1, q.second);
  }
  return (x1 - x0) + (y1 - y0);
}

static vector<P> hanan(const vector<P> &p) {
  vector<long> xs, ys;
  for (auto &q : p) {
    xs.push_back(q.first), ys.push_back(q.second);
  }
  sort(xs.begin(), xs.end());
  xs.erase(unique(xs.begin(), xs.end()), xs.end());
  sort(ys.begin(), ys.end());
  ys.erase(unique(ys.begin(), ys.end()), ys.end());
  vector<P> h;
  for (long x : xs) {
    for (long y : ys) {
      h.push_back(P(x, y));
    }
  }
  return h;
}

const long kFar = 1L << 60; ///< a length no tree reaches (far)

/// The distances between every two of the points, row by row.
static vector<long> distances(const vector<P> &v) {
  int n = (int)v.size();
  vector<long> dist((size_t)n * n);
  for (int a = 0; a < n; a++) {
    for (int b = 0; b < n; b++) {
      dist[(size_t)a * n + b] = md(v[a], v[b]);
    }
  }
  return dist;
}

/// Fills subset S's row of dp: the best split of S in two at each point, then a walk from point to point.
static void solve_subset(size_t S, int n, const vector<long> &dist, vector<long> &dp, vector<long> &tmp) {
  long *row = &dp[S * n];
  size_t low = S & (~S + 1);
  for (size_t A = (S - 1) & S; A; A = (A - 1) & S) {
    if (!(A & low)) {
      continue; // each split once
    }
    const long *ra = &dp[A * n], *rb = &dp[(S ^ A) * n];
    for (int a = 0; a < n; a++) {
      row[a] = min(row[a], ra[a] + rb[a]);
    }
  }
  for (int b = 0; b < n; b++) {
    long best = row[b];
    for (int a = 0; a < n; a++) {
      best = min(best, row[a] + dist[(size_t)a * n + b]);
    }
    tmp[b] = best;
  }
  for (int b = 0; b < n; b++) {
    row[b] = tmp[b];
  }
}

// The exact length: Dreyfus-Wagner on the metric closure of the Hanan grid. Terminal k-1 is the root; dp over subsets of the others.
static long exact(const vector<P> &t) {
  int k = (int)t.size();
  if (k < 2) {
    return 0;
  }
  if (k == 2) {
    return md(t[0], t[1]);
  }
  vector<P> v = hanan(t);
  int n = (int)v.size(), m = k - 1;
  const vector<long> dist = distances(v);
  size_t full = ((size_t)1 << m) - 1;
  vector<long> dp((full + 1) * n, kFar), tmp(n);
  for (int i = 0; i < m; i++) {
    for (int a = 0; a < n; a++) {
      dp[((size_t)1 << i) * n + a] = md(t[i], v[a]);
    }
  }
  for (size_t S = 1; S <= full; S++) {
    if ((S & (S - 1)) != 0) {
      solve_subset(S, n, dist, dp, tmp);
    }
  }
  long ans = kFar;
  for (int a = 0; a < n; a++) {
    ans = min(ans, dp[full * n + a] + md(v[a], t[k - 1]));
  }
  return ans;
}

/// The candidate that shortens the MST of cur most (the first of equals), its length in best; -1 if none does.
static int best_candidate(vector<P> &cur, const vector<P> &cand, long &best) {
  int gi = -1;
  for (size_t c = 0; c < cand.size(); c++) {
    if (find(cur.begin(), cur.end(), cand[c]) != cur.end()) {
      continue;
    }
    cur.push_back(cand[c]);
    long L = mst(cur);
    cur.pop_back();
    if (L < best) {
      best = L, gi = (int)c;
    }
  }
  return gi;
}

/// Prunes the Steiner points (from index `first` on) whose removal does not lengthen the MST.
static void prune_points(vector<P> &cur, size_t first, long &best) {
  for (size_t s = first; s < cur.size();) {
    vector<P> w = cur;
    w.erase(w.begin() + s);
    long L = mst(w);
    if (L <= best) {
      cur = w, best = L;
    } else {
      s++;
    }
  }
}

// Iterated 1-Steiner: add the Hanan point that lowers the MST most, while one does; drop Steiner points whose MST
// degree falls to 2 or less (they no longer help: removing them never lengthens the L1 MST by more than it saves).
static long one_steiner(const vector<P> &t) {
  vector<P> cur = t;
  vector<P> cand = hanan(t);
  long best = mst(cur);
  for (;;) {
    int gi = best_candidate(cur, cand, best);
    if (gi < 0) {
      break;
    }
    cur.push_back(cand[gi]);
    prune_points(cur, t.size(), best);
  }
  return best;
}


/// An edge (E) between two points.
typedef struct {
  long w;   ///< w, its length
  int a, b; ///< its end points, a and b
} E;
/// MST edges (length, a, b) of p, sorted by length (Prim, O(n^2)).
static vector<E> mst_edges(const vector<P> &p) {
  size_t n = p.size();
  vector<E> e;
  if (n < 2) {
    return e;
  }
  vector<long> d(n);
  vector<int> par(n, 0);
  vector<char> in(n, 0);
  in[0] = 1;
  for (size_t i = 1; i < n; i++) {
    d[i] = md(p[0], p[i]);
  }
  for (size_t it = 1; it < n; it++) {
    int b = -1;
    for (size_t i = 0; i < n; i++) {
      if (!in[i] && (b < 0 || d[i] < d[b])) {
        b = (int)i;
      }
    }
    in[b] = 1;
    e.push_back(E{d[b], par[b], b});
    for (size_t i = 0; i < n; i++) {
      if (!in[i] && md(p[b], p[i]) < d[i]) {
        d[i] = md(p[b], p[i]), par[i] = b;
      }
    }
  }
  sort(e.begin(), e.end(), [](const E &x, const E &y) { return x.w < y.w; });
  return e;
}

static int uf_find(vector<int> &u, int x) {
  while (u[x] != x) {
    x = u[x] = u[u[x]];
  }
  return x;
}

// MST length of p + {c}: the MST of p plus c's edges to every point contains it (an MST of a point set with one point
// added uses only the old MST's edges and the new point's), so Kruskal over those 2n - 1 edges.
static long mst_with(const vector<P> &p, const vector<E> &e, const P &c) {
  int n = (int)p.size();
  vector<E> ce(n);
  for (int i = 0; i < n; i++) {
    ce[i] = E{md(c, p[i]), n, i};
  }
  sort(ce.begin(), ce.end(), [](const E &x, const E &y) { return x.w < y.w; });
  vector<int> u(n + 1);
  for (int i = 0; i <= n; i++) {
    u[i] = i;
  }
  long tot = 0;
  int used = 0;
  size_t i = 0, j = 0;
  while (used < n && (i < e.size() || j < ce.size())) {
    const E &x = (j >= ce.size() || (i < e.size() && e[i].w <= ce[j].w)) ? e[i++] : ce[j++];
    int a = uf_find(u, x.a), b = uf_find(u, x.b);
    if (a != b) {
      u[a] = b, tot += x.w, used++;
    }
  }
  return tot;
}

/// The total length of the edges.
static long total_length(const vector<E> &e) {
  long L = 0;
  for (auto &x : e) {
    L += x.w;
  }
  return L;
}

/// The candidates that shorten the MST on their own, as (-gain, index), the largest gain first.
static vector<pair<long, int>> gains(const vector<P> &cur, const vector<E> &e, const vector<P> &cand, long L) {
  vector<pair<long, int>> g;
  vector<P> sorted_cur = cur;
  sort(sorted_cur.begin(), sorted_cur.end());
  for (size_t c = 0; c < cand.size(); c++) {
    if (binary_search(sorted_cur.begin(), sorted_cur.end(), cand[c])) {
      continue;
    }
    long gain = L - mst_with(cur, e, cand[c]);
    if (gain > 0) {
      g.push_back(make_pair(-gain, (int)c));
    }
  }
  sort(g.begin(), g.end());
  return g;
}

/// Drops one Steiner point (index `first` or later, the last such) of degree 2 or less; whether there was one.
static bool drop_low_degree(vector<P> &cur, const vector<E> &e, size_t first) {
  vector<int> deg(cur.size(), 0);
  for (auto &x : e) {
    deg[x.a]++, deg[x.b]++;
  }
  for (size_t s = cur.size(); s-- > first;) {
    if (deg[s] <= 2) {
      cur.erase(cur.begin() + s);
      return true;
    }
  }
  return false;
}

static long batched(const vector<P> &t) {
  vector<P> cur = t;
  vector<P> cand = hanan(t);
  vector<E> e = mst_edges(cur);
  long L = total_length(e);
  for (;;) {
    long start = L;
    const vector<pair<long, int>> g = gains(cur, e, cand, L);
    if (g.empty()) {
      break;
    }
    for (auto &x : g) {
      long nl = mst_with(cur, e, cand[x.second]);
      if (nl < L) {
        cur.push_back(cand[x.second]);
        e = mst_edges(cur);
        L = nl;
      }
    }
    // drop Steiner points of degree <= 2: in L1, d(a, b) <= d(a, s) + d(s, b), so this never lengthens the tree
    while (drop_low_degree(cur, e, t.size())) {
      e = mst_edges(cur);
      L = total_length(e);
    }
    if (L >= start) {
      break;
    }
  }
  return L;
}

static long brute(const vector<P> &t) {  // min over Steiner sets of <= k-2 Hanan points of the L1 MST
  vector<P> h = hanan(t), c;
  for (auto &q : h) {
    if (find(t.begin(), t.end(), q) == t.end()) {
      c.push_back(q);
    }
  }
  long best = mst(t);
  int k = (int)t.size(), n = (int)c.size();
  /// subsets of size 1..k-2 by recursion
  struct R {
    /// Goes on adding up to `left` more points of c, from index `from`, keeping the best length.
    static void go(const vector<P> &t, const vector<P> &c, int from, int left, vector<P> &cur, long &best) {
      if (left == 0) {
        return;
      }
      for (int i = from; i < (int)c.size(); i++) {
        cur.push_back(c[i]);
        best = min(best, mst(cur));
        go(t, c, i + 1, left - 1, cur, best);
        cur.pop_back();
      }
    }
  };
  vector<P> cur = t;
  (void)n;
  R::go(t, c, 0, k - 2, cur, best);
  return best;
}

static vector<P> dedup(vector<P> p) {
  sort(p.begin(), p.end());
  p.erase(unique(p.begin(), p.end()), p.end());
  return p;
}

/// Reports one check of the self-test; returns 1 if it failed, else 0.
static int chk(bool ok, const char *what) {
  if (!ok) {
    printf("FAIL %s\n", what);
  }
  return ok ? 0 : 1;
}

/// Up to k distinct random points with coordinates below side.
static vector<P> randomPoints(mt19937 &rng, int k, int side) {
  vector<P> p;
  for (int i = 0; i < k; i++) {
    p.push_back(P(rng() % side, rng() % side));
  }
  return dedup(p);
}

/// Self-test: small sets whose answers are known; returns the number of failures.
static int testKnownSets() {
  const vector<P> star = {P(0, 0), P(4, 0), P(2, 2)};
  int bad = chk(exact(star) == 6 && mst(star) == 8 && one_steiner(star) == 6, "three-point star 6 / 8");
  const vector<P> plus = {P(0, 1), P(2, 1), P(1, 0), P(1, 2)};
  bad += chk(exact(plus) == 4 && mst(plus) == 6 && one_steiner(plus) == 4, "plus sign 4 / 6");
  vector<P> lat;
  for (int x = 0; x < 3; x++) {
    for (int y = 0; y < 3; y++) {
      lat.push_back(P(x, y));
    }
  }
  bad += chk(exact(lat) == 8, "3 x 3 lattice 8");
  bad += chk(exact({P(5, 5)}) == 0 && exact({P(1, 1), P(4, 3)}) == 5, "one and two points");
  return bad + chk(batched(star) == 6 && batched(plus) == 4, "batched on the star and the plus sign");
}

/// Self-test: the exact solver against brute force on random sets of 4 and 5 points; returns the number of failures.
static int testExactAgainstBrute(mt19937 &rng) {
  int bad = 0;
  for (int k : {4, 5}) {
    bool ok = true;
    for (int r = 0; r < 200 && ok; r++) {
      const vector<P> p = randomPoints(rng, k, 7);
      ok = exact(p) == brute(p);
    }
    bad += chk(ok, "exact == brute force");
  }
  return bad;
}

/// Self-test: the order of the bounds and the heuristics on random sets of 8 points; returns the number of failures.
static int testBoundOrder(mt19937 &rng) {
  bool order = true, batchOk = true;
  for (int r = 0; r < 100 && order && batchOk; r++) {
    const vector<P> p = randomPoints(rng, 8, 20);
    const long h = hpwl(p), e = exact(p), s = one_steiner(p), m = mst(p);
    const long b = batched(p);
    order = h <= e && e <= s && s <= m && 3 * e >= 2 * m;
    batchOk = e <= b && b <= m;
  }
  return chk(order, "hpwl <= exact <= 1-Steiner <= mst, 3 exact >= 2 mst") + chk(batchOk, "exact <= batched <= mst");
}

/// Self-test: mst_with against a full minimum spanning tree, on random sets; returns the number of failures.
static int testMstWith(mt19937 &rng) {
  bool ok = true;
  for (int r = 0; r < 200 && ok; r++) {
    const vector<P> p = randomPoints(rng, 12, 30);
    const P c(rng() % 30, rng() % 30);
    vector<P> q = p;
    q.push_back(c);
    ok = mst_with(p, mst_edges(p), c) == mst(q);
  }
  return chk(ok, "mst_with == mst of the set with the point added");
}

/// Self-test: on 20-40 random points, batched within the bounds and within 3% of iterated 1-Steiner on the sum;
/// returns the number of failures.
static int testBatchedQuality(mt19937 &rng) {
  long sb = 0, sh = 0;
  bool ok = true;
  for (int r = 0; r < 30; r++) {
    const vector<P> p = randomPoints(rng, 20 + r % 21, 60);
    const long b = batched(p), h1 = one_steiner(p), m = mst(p);
    ok &= b <= m && 3 * b >= 2 * m && b >= hpwl(p);
    sb += b, sh += h1;
  }
  const int bad = chk(ok && sb <= sh * 103 / 100, "batched within bounds and within 3% of 1-Steiner");
  printf("  batched / 1-Steiner on 30 random nets of 20-40 points: %ld / %ld\n", sb, sh);
  return bad;
}

/// Runs every self-test; returns the program's exit code.
static int selftest() {
  mt19937 rng(239);
  int bad = testKnownSets();
  bad += testExactAgainstBrute(rng);
  bad += testBoundOrder(rng);
  bad += testMstWith(rng);
  bad += testBatchedQuality(rng);
  printf("steiner_min selftest %s\n", bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}

// A count argument: a whole number from 0 to 1000000, or the run stops (exit 2) naming the option: atoi turned "abc" into 0 silently.
static int countArg(const char *option, const char *text) {
  char *end = nullptr;
  errno = 0;
  const long v = strtol(text, &end, 10);
  if (*text == 0 || *end != 0 || errno != 0 || v < 0 || v > 1000000) {
    fprintf(stderr, "%s needs a whole number from 0 to 1000000, got '%s'\n", option, text);
    exit(2);
  }
  return (int)v;
}

/// The largest nets each method is used for.
struct Limits {
  int exact_max = 10, heur_max = 30, batch_max = 400; ///< exact, iterated 1-Steiner (heur) and batched
};

/// Measures one net's line and prints its result; an empty line gives nothing.
static void measure_line(const string &line, const Limits &lim) {
  istringstream is(line);
  string id;
  if (!(is >> id)) {
    return;
  }
  vector<P> p;
  long x, y;
  while (is >> x >> y) {
    p.push_back(P(x, y));
  }
  p = dedup(p);
  int k = (int)p.size();
  long h = hpwl(p), m = mst(p), s;
  char how;
  if (k <= 1) {
    s = 0, how = 'T';
  } else if (k <= lim.exact_max) {
    s = exact(p), how = 'E';
  } else if (k <= lim.heur_max) {
    s = one_steiner(p), how = 'H';
  } else if (k <= lim.batch_max) {
    s = batched(p), how = 'B';
  } else {
    s = -1, how = 'N';
  }
  printf("%s %d %ld %ld %ld %c\n", id.c_str(), k, h, m, s, how);
}

int main(int argc, char **argv) {
  Limits lim;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--selftest")) {
      return selftest();
    }
    if (!strcmp(argv[i], "--exact-max") && i + 1 < argc) {
      lim.exact_max = countArg("--exact-max", argv[++i]);
    } else if (!strcmp(argv[i], "--heur-max") && i + 1 < argc) {
      lim.heur_max = countArg("--heur-max", argv[++i]);
    } else if (!strcmp(argv[i], "--batch-max") && i + 1 < argc) {
      lim.batch_max = countArg("--batch-max", argv[++i]);
    } else {
      fprintf(stderr, "usage: steiner_min [--exact-max K] [--heur-max K] [--batch-max K] < nets | --selftest\n");
      return 2;
    }
  }
  if (lim.exact_max > 16) {
    fprintf(stderr, "--exact-max above 16 needs too much memory\n");
    return 2;
  }
  string line;
  while (getline(cin, line)) {
    measure_line(line, lim);
  }
  return 0;
}
