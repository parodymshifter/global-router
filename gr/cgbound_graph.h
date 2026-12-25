// cgbound_graph.h -- the region graph, its nets and route-file seeds, and the Steiner solvers
// Part of cgbound.cpp (Part 286: the file was split so no file or function exceeds Teamscale's size limits); included
// once, inside cgbound.cpp, after its standard-library includes.

#pragma once

namespace {

/// Infinity (kInf): the distance of a node not reached.
const double kInf = std::numeric_limits<double>::infinity();
const double kEps = 1e-11; // tie-break length on every edge: no zero-length cycles; corrected out of the bound

/// The region's graph: its tiles joined by edges, and one node O for everything outside.
struct Graph {
  int nNodes = 0; ///< region tiles, then O (index nNodes - 1)
  /// An edge between two nodes.
  struct Edge {
    int a, b; ///< its end nodes, a and b
    double cap; ///< its capacity (cap)
  };
  std::vector<Edge> edges; ///< the edges
  std::vector<std::vector<std::pair<int, int>>> adj; ///< adj, the adjacency: each node's neighbours, with the edge to each
  int w = 0;                                          ///< region width (for node coordinates)
  std::unordered_map<long long, int> gridEdge;        ///< (x, y, dir) of a chip edge -> its region edge (--seed)
  std::vector<std::array<int, 3>> edgeXY;             ///< region edge -> (x, y, dir) of its chip edge (--export)
  std::vector<std::vector<std::pair<int, int>>> adjIn; ///< Part 233: adj without O's edges (--fix-outside views)
  /// The key of the edge leaving tile (x, y) in direction dir (0 right, 1 up).
  static long long key(int x, int y, int dir) { return (static_cast<long long>(y) << 32) | (x << 1) | dir; }
};

/// A net's terminals in the region (net terms).
struct NetTerms {
  std::vector<int> terms; ///< terms, the terminals: distinct nodes, sorted
  double demand; ///< demand: what the net takes of each edge it uses
  std::string name; ///< the net's name
  /// Part 233, --fix-outside: the net's outside wire is held fixed. Each connected piece of it that reaches the
  /// region is node G.nNodes + c of the net's own view of the graph (viewOf), joined to the region only through the
  /// chip edges the seed crosses there: cross = (region edge, piece c). Empty in the default (one free O) model.
  std::vector<std::pair<int, int>> cross;
  int nComp = 0; ///< the number of outside pieces (n comp)
  bool dualTree = false; ///< Part 305, --big dual: above --exact, repair and search build its tree by boundLargeNet
  bool fixedOutside = false; ///< true for every net under --fix-outside, even one with no outside piece
};

Graph buildGraph(const RoutingGrid &g, const Region &r) {
  Graph G;
  G.w = r.x1 - r.x0 + 1;
  startRegionGraph(G, r);
  forEachRegionEdge(g, r, G.nNodes - 1, [&](int x, int y, int dir, int a, int b) {
    G.gridEdge[Graph::key(x, y, dir)] = static_cast<int>(G.edges.size());
    G.edgeXY.push_back({x, y, dir});
    addRegionEdge(G, a, b, edgeCap2D(g, x, y, dir));
  });
  return G;
}

// The smallest minimum spacing over all layers: the spacing every net is charged once per edge (with its minimum width).
int minSpacingOf(const RoutingGrid &g) {
  int sp = g.minSpacing[0];
  for (int l = 1; l < g.nLayers; ++l) {
    sp = std::min(sp, g.minSpacing[l]);
  }
  return sp;
}

// The nets of the design as terminals on the region graph: distinct nodes (pins outside the region are node O), at
// least two of them; nets above 1000 pins are left out (ISPD 2008 exempts them).
std::vector<NetTerms> buildNets(const Design &d, const Region &r, int O) {
  int sp = minSpacingOf(d.grid);
  std::vector<NetTerms> out;
  for (const Net &n : d.nets) {
    std::vector<int> t = regionTerminals(n, r, O);
    if (t.empty()) {
      continue;
    }
    NetTerms nt;
    nt.terms = t;
    nt.demand = static_cast<double>(n.minWidth + sp);
    nt.name = n.name;
    out.push_back(std::move(nt));
  }
  return out;
}

// The total cost under L of the edges of one tree.
double treeCost(const std::vector<int> &tree, const std::vector<double> &L) {
  double c = 0;
  for (int e : tree) {
    c += L[e];
  }
  return c;
}

// A route file opened for reading (a .gz file through gzip -dc); the run stops when it cannot be read.
FILE *openRouteFile(const std::string &path, bool &gz) {
  gz = path.size() > 3 && path.compare(path.size() - 3, 3, ".gz") == 0;
  FILE *f = gz ? popen(("gzip -dc '" + path + "'").c_str(), "r") : std::fopen(path.c_str(), "r");
  if (!f) {
    std::cerr << "cannot read " << path << "\n";
    std::exit(2);
  }
  return f;
}

// Closes what openRouteFile opened.
void closeRouteFile(FILE *f, bool gz) {
  if (gz) {
    pclose(f);
  } else {
    std::fclose(f);
  }
}

// The 2D tile edges of one route-file wire line "(x1,y1,l1)-(x2,y2,l2)" (a via or an unreadable line has none): calls
// edge(dir, x, y) for each, dir 0 for the edge joining (x, y) and (x + 1, y), dir 1 for (x, y) and (x, y + 1).
template <class F>
void wireLineEdges(const char *buf, const RoutingGrid &g, F edge) {
  long long x1, y1, l1, x2, y2, l2;
  if (std::sscanf(buf, "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6 || l1 != l2) {
    return;
  }
  int a = g.colOf(x1), b = g.rowOf(y1), c = g.colOf(x2), e = g.rowOf(y2);
  if (b == e) {
    for (int x = std::min(a, c); x < std::max(a, c); ++x) {
      edge(0, x, b);
    }
  } else if (a == c) {
    for (int y = std::min(b, e); y < std::max(b, e); ++y) {
      edge(1, a, y);
    }
  }
}

// The index of the net a route file's header line names, or -1 when the design has no such net.
long netOfHeader(const char *buf, const std::unordered_map<std::string, size_t> &byName) {
  std::istringstream hs(buf);
  std::string name;
  hs >> name;
  auto it = byName.find(name);
  return it == byName.end() ? -1 : static_cast<long>(it->second);
}

/// Adds a wire line's edges that lie in the region graph.
void addLineEdges(const char *line, const RoutingGrid &g, const Graph &G, std::vector<int> &edges) {
  wireLineEdges(line, g, [&](int dir, int x, int y) {
    auto it = G.gridEdge.find(Graph::key(x, y, dir));
    if (it != G.gridEdge.end()) {
      edges.push_back(it->second);
    }
  });
}

/// Each net's index, by its name.
std::unordered_map<std::string, size_t> indexByName(const std::vector<NetTerms> &nets) {
  std::unordered_map<std::string, size_t> byName;
  for (size_t k = 0; k < nets.size(); ++k) {
    byName[nets[k].name] = k;
  }
  return byName;
}

// --seed: a route file's nets projected onto the region graph (their wire edges with at least one end in the
// region; vias and outside wire dropped), one starting column per net -- a real routing projects to a connected
// subgraph holding the net's nodes, so each is a valid column and the master starts at that routing's overflow
// instead of at shortest trees piled into the hotspot (newblue3: 150922 after round 0, still 95960 after 22).
// Returns per net (index into nets) its edges; nets the file lacks get none. A .gz file is read through gzip -dc.
std::vector<std::vector<int>> readSeed(const std::string &path, const RoutingGrid &g, const Graph &G,
                                       const std::vector<NetTerms> &nets, size_t &found) {
  const std::unordered_map<std::string, size_t> byName = indexByName(nets);
  std::vector<std::vector<int>> out(nets.size());
  bool gz;
  FILE *f = openRouteFile(path, gz);
  found = 0;
  long cur = -1;
  char buf[512];
  while (std::fgets(buf, sizeof buf, f)) {
    if (buf[0] == '!') {
      cur = -1;
      continue;
    }
    if (buf[0] == '(') {
      if (cur >= 0) {
        addLineEdges(buf, g, G, out[cur]);
      }
      continue;
    }
    cur = netOfHeader(buf, byName);
    if (cur >= 0) {
      ++found;
    }
  }
  closeRouteFile(f, gz);
  for (auto &v : out) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
  }
  return out;
}

// Per-thread scratch for the Steiner solvers.

// Part 233: net k's graph. In the default model, G itself. Under --fix-outside, the region tiles without O, plus
// one node per piece of the net's fixed outside wire, each joined by the chip edges the seed crosses there (same
// edge indices as G, so lengths and loads stay per chip edge). buf is the caller's scratch graph.
const Graph &viewOf(const Graph &G, const NetTerms &n, Graph &buf) {
  if (!n.fixedOutside) {
    return G;
  }
  const int O = G.nNodes - 1;
  buf.w = G.w;
  buf.nNodes = G.nNodes + n.nComp;
  buf.edges = G.edges;
  buf.adj.resize(static_cast<size_t>(buf.nNodes));
  for (int v = 0; v < G.nNodes; ++v) {
    buf.adj[v] = G.adjIn[v];
  }
  for (int v = G.nNodes; v < buf.nNodes; ++v) {
    buf.adj[v].clear();
  }
  for (auto [e, c] : n.cross) {
    int in = G.edges[e].a == O ? G.edges[e].b : G.edges[e].a, node = G.nNodes + c;
    buf.edges[e].a = in;
    buf.edges[e].b = node;
    buf.adj[in].push_back({node, e});
    buf.adj[node].push_back({in, e});
  }
  return buf;
}

/// Part 233, --fix-outside: nets and starting trees from a route file with its outside wire held fixed. Per net that
/// has wire in the region: its region edges (one end or both inside) are its seed tree; its wire with both ends
/// outside is split into connected pieces; the pieces that reach a region edge become its outside nodes, and those
/// holding a pin are terminals beside its inside pin tiles. A net left with fewer than two terminals (wire that only
/// passes through, or a detour out and back) keeps its region wire as fixed background load (bg, per region edge).
struct Fixed {
  std::vector<NetTerms> nets; ///< the nets
  std::vector<std::vector<int>> seed; ///< seed: per net, its region edges in the route file
  std::vector<double> bg; ///< background load (bg) per region edge
  size_t touched = 0, background = 0, pieces = 0; ///< nets with wire in the region (touched), nets turned into background, and outside pieces
};
/// The connected pieces of one net's wire outside the region (--fix-outside): a union-find over the outside tiles the
/// wire passes through.
struct OutsidePieces {
  std::unordered_map<long long, int> uf; ///< uf: outside tile -> union-find index
  std::vector<int> par; ///< par: the union-find's parent of each piece
  /// The key of tile (x, y) (tkey).
  static long long tkey(int x, int y) { return (static_cast<long long>(y) << 32) | static_cast<unsigned>(x); }
  /// The id (union-find index) of tile (x, y), made on first use.
  int id(int x, int y) {
    auto [it, fresh] = uf.emplace(tkey(x, y), static_cast<int>(par.size()));
    if (fresh) {
      par.push_back(it->second);
    }
    return it->second;
  }
  /// The root (representative) of a's piece (with path compression).
  int root(int a) { return par[a] == a ? a : par[a] = root(par[a]); }
  /// Joins the pieces holding tiles (x1, y1) and (x2, y2).
  void join(int x1, int y1, int x2, int y2) {
    int a = root(id(x1, y1)), b = root(id(x2, y2));
    par[a] = b;
  }
};

/// Reads a route file for --fix-outside: one net's wire at a time, from its header line to the next.
class FixedReader {
 public:
  /// A fixed reader for the region r of design d.
  FixedReader(const Design &d, const Region &r, const Graph &G)
      : d_(d), r_(r), G_(G), O_(G.nNodes - 1), sp_(minSpacingOf(d.grid)) {}
  /// Reads the route file at `path`.
  Fixed read(const std::string &path);

 private:
  bool inside(int x, int y) const { return x >= r_.x0 && x <= r_.x1 && y >= r_.y0 && y <= r_.y1; }
  void finish();
  void splitWire(OutsidePieces &op, std::vector<int> &reg) const;
  /// Finds the net's crossings of the region's border.
  void findCrossings(const std::vector<int> &reg, OutsidePieces &op, std::unordered_map<int, int> &comp, NetTerms &nt);
  void addNet(const Net &net, const std::vector<int> &reg, OutsidePieces &op);
  std::vector<int> terminalsOf(const Net &net, OutsidePieces &op, const std::unordered_map<int, int> &comp) const;

  const Design &d_;
  const Region &r_;
  const Graph &G_;
  const int O_;
  const int sp_;
  Fixed out_;
  long cur_ = -1;                        // the net being read, -1 when the file's net is not ours
  std::vector<std::array<int, 3>> wire_; // (dir, x, y) of each 2D wire edge of the current net
};

// Finishes the current net: its region edges, and the pieces of its wire outside the region.
void FixedReader::finish() {
  if (cur_ < 0) {
    return;
  }
  const Net &net = d_.nets[static_cast<size_t>(cur_)];
  cur_ = -1;
  if (net.pins.size() > 1000) {
    return;
  }
  std::sort(wire_.begin(), wire_.end());
  wire_.erase(std::unique(wire_.begin(), wire_.end()), wire_.end());
  std::vector<int> reg;
  OutsidePieces op;
  splitWire(op, reg);
  wire_.clear();
  if (reg.empty()) {
    return;
  }
  ++out_.touched;
  std::sort(reg.begin(), reg.end());
  addNet(net, reg, op);
}

// Sorts the current net's wire into region edges (reg) and the connected pieces of wire with both ends outside (op).
void FixedReader::splitWire(OutsidePieces &op, std::vector<int> &reg) const {
  for (const auto &w : wire_) {
    int x2 = w[1] + (w[0] == 0), y2 = w[2] + (w[0] == 1);
    auto it = G_.gridEdge.find(Graph::key(w[1], w[2], w[0]));
    if (it != G_.gridEdge.end()) {
      reg.push_back(it->second);
      continue;
    }
    if (!inside(w[1], w[2]) && !inside(x2, y2)) {
      op.join(w[1], w[2], x2, y2);
    }
  }
}

// The net's terminals in its own view of the graph: its inside pin tiles and the outside pieces that hold a pin.
std::vector<int> FixedReader::terminalsOf(const Net &net, OutsidePieces &op,
                                          const std::unordered_map<int, int> &comp) const {
  std::vector<int> t;
  for (const Pin &p : net.pins) {
    if (inside(p.x, p.y)) {
      t.push_back(nodeOf(r_, p.x, p.y, O_));
      continue;
    }
    auto u = op.uf.find(OutsidePieces::tkey(p.x, p.y));
    if (u == op.uf.end()) {
      continue;
    }
    auto c = comp.find(op.root(u->second));
    if (c != comp.end()) {
      t.push_back(G_.nNodes + c->second);
    }
  }
  std::sort(t.begin(), t.end());
  t.erase(std::unique(t.begin(), t.end()), t.end());
  return t;
}

/// Finds where the net crosses the region's border: each border edge with the outside piece it leads to (comp numbers them).
void FixedReader::findCrossings(const std::vector<int> &reg, OutsidePieces &op, std::unordered_map<int, int> &comp,
                                NetTerms &nt) {
  for (int e : reg) {
    if (G_.edges[e].a != O_ && G_.edges[e].b != O_) {
      continue;
    }
    const auto &xy = G_.edgeXY[e];
    int ox = xy[0], oy = xy[1];
    if (inside(ox, oy)) { // the tile across the region's border is the other end
      ox += xy[2] == 0;
      oy += xy[2] == 1;
    }
    int c = comp.emplace(op.root(op.id(ox, oy)), static_cast<int>(comp.size())).first->second;
    nt.cross.push_back({e, c});
  }
}

// Adds the net as a free net with its outside pieces, or -- with fewer than two terminals -- as background load.
void FixedReader::addNet(const Net &net, const std::vector<int> &reg, OutsidePieces &op) {
  NetTerms nt;
  nt.name = net.name;
  nt.demand = static_cast<double>(net.minWidth + sp_);
  std::unordered_map<int, int> comp; // union-find root -> outside node index
  findCrossings(reg, op, comp, nt);
  nt.nComp = static_cast<int>(comp.size());
  std::vector<int> t = terminalsOf(net, op, comp);
  if (t.size() < 2) {
    for (int e : reg) {
      out_.bg[e] += nt.demand;
    }
    ++out_.background;
    return;
  }
  nt.terms = t;
  nt.fixedOutside = true;
  out_.pieces += comp.size();
  out_.nets.push_back(std::move(nt));
  out_.seed.push_back(reg);
}

// Reads the route file at path (a .gz through gzip -dc).
Fixed FixedReader::read(const std::string &path) {
  std::unordered_map<std::string, size_t> byName;
  for (size_t i = 0; i < d_.nets.size(); ++i) {
    byName[d_.nets[i].name] = i;
  }
  out_ = Fixed();
  out_.bg.assign(G_.edges.size(), 0.0);
  bool gz;
  FILE *f = openRouteFile(path, gz);
  char buf[512];
  while (std::fgets(buf, sizeof buf, f)) {
    if (buf[0] == '!') {
      finish();
      continue;
    }
    if (buf[0] == '(') {
      if (cur_ >= 0) {
        wireLineEdges(buf, d_.grid, [&](int dir, int x, int y) { wire_.push_back({dir, x, y}); });
      }
      continue;
    }
    finish();
    cur_ = netOfHeader(buf, byName);
  }
  finish();
  closeRouteFile(f, gz);
  return std::move(out_);
}

Fixed readFixed(const std::string &path, const Design &d, const Region &r, const Graph &G) {
  return FixedReader(d, r, G).read(path);
}

/// Working storage (scratch) of the tree searches, kept between calls.
struct Scratch {
  std::vector<double> dp; ///< dp: least length per (terminal subset, node)
  std::vector<int> back; ///< back: how each entry was reached
  std::vector<double> dist; ///< distance (dist) of each node
  std::vector<int> par; ///< parent (par) of each node
  std::vector<char> inTree; ///< whether a node is in the tree
};

const int kBase = INT_MIN;

// Dijkstra over the region graph from every finite entry of one Dreyfus-Wagner layer dS; bS records the edge through
// which an entry last improved.
void relaxLayer(const Graph &G, const std::vector<double> &len, double *dS, int *bS) {
  using QE = std::pair<double, int>;
  const int n = G.nNodes;
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
  for (int v = 0; v < n; ++v) {
    if (dS[v] < kInf) {
      pq.push({dS[v], v});
    }
  }
  while (!pq.empty()) {
    auto [dv, v] = pq.top();
    pq.pop();
    if (dv > dS[v]) {
      continue;
    }
    for (auto [u, e] : G.adj[v]) {
      double nd = dv + len[e];
      if (nd < dS[u]) {
        dS[u] = nd;
        bS[u] = e;
        pq.push({nd, u});
      }
    }
  }
}

// Merges subsets into layer S of the Dreyfus-Wagner table (a set of two or more terminals): the best split into A and S without A at each
// node; bS records -A.
void mergeSubsets(const Scratch &s, int S, int n, double *dS, int *bS) {
  int low = S & -S;
  for (int A = (S - 1) & S; A > 0; A = (A - 1) & S) {
    if (!(A & low)) {
      continue;
    }
    const double *dA = &s.dp[static_cast<size_t>(A) * n];
    const double *dB = &s.dp[static_cast<size_t>(S ^ A) * n];
    for (int v = 0; v < n; ++v) {
      double val = dA[v] + dB[v];
      if (val < dS[v]) {
        dS[v] = val;
        bS[v] = -A;
      }
    }
  }
}

// The edges of the tree behind table entry (full, root), walked back through the recorded splits and edges.
void dreyfusWagnerTree(const Graph &G, const Scratch &s, int full, int root, std::vector<int> &tree) {
  const int n = G.nNodes;
  tree.clear();
  std::vector<std::pair<int, int>> stack{{full, root}};
  while (!stack.empty()) {
    auto [S, v] = stack.back();
    stack.pop_back();
    for (;;) {
      int b = s.back[static_cast<size_t>(S) * n + v];
      if (b == kBase) {
        break;
      }
      if (b >= 0) {
        tree.push_back(b);
        v = G.edges[b].a == v ? G.edges[b].b : G.edges[b].a;
        continue;
      }
      int A = -b;
      stack.push_back({A, v});
      stack.push_back({S ^ A, v});
      break;
    }
  }
  std::sort(tree.begin(), tree.end());
  tree.erase(std::unique(tree.begin(), tree.end()), tree.end());
}

// Dreyfus-Wagner: the exact minimum Steiner tree joining terms under len (every len > 0). Returns its cost; if
// tree is non-null, its edges.
double dreyfusWagner(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms, Scratch &s,
                     std::vector<int> *tree) {
  const int n = G.nNodes;
  const int q = static_cast<int>(terms.size()) - 1; // terms[0] is the root
  if (q <= 0) {
    return 0;
  }
  const int full = (1 << q) - 1;
  s.dp.assign(static_cast<size_t>(full + 1) * n, kInf);
  s.back.assign(static_cast<size_t>(full + 1) * n, kBase);
  for (int S = 1; S <= full; ++S) {
    double *dS = &s.dp[static_cast<size_t>(S) * n];
    int *bS = &s.back[static_cast<size_t>(S) * n];
    if ((S & (S - 1)) == 0) {
      int i = __builtin_ctz(S);
      dS[terms[i + 1]] = 0;
      bS[terms[i + 1]] = kBase;
    } else {
      mergeSubsets(s, S, n, dS, bS);
    }
    relaxLayer(G, len, dS, bS);
  }
  double best = s.dp[static_cast<size_t>(full) * n + terms[0]];
  if (tree) {
    dreyfusWagnerTree(G, s, full, terms[0], *tree);
  }
  return best;
}

/// The unjoined terminal nearest to the tree over the edge lengths, its path in s.par; -1 if none can be reached.
int nearestTerminal(const Graph &G, const std::vector<double> &len, const std::vector<char> &isTerm, Scratch &s) {
  using QE = std::pair<double, int>;
  std::fill(s.dist.begin(), s.dist.end(), kInf);
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
  for (int v = 0; v < G.nNodes; ++v) {
    if (s.inTree[v]) {
      s.dist[v] = 0;
      s.par[v] = -1;
      pq.push({0.0, v});
    }
  }
  while (!pq.empty()) {
    auto [dv, v] = pq.top();
    pq.pop();
    if (dv > s.dist[v]) {
      continue;
    }
    if (isTerm[v] && !s.inTree[v]) {
      return v;
    }
    for (auto [u, e] : G.adj[v]) {
      double nd = dv + len[e];
      if (nd < s.dist[u]) {
        s.dist[u] = nd;
        s.par[u] = e;
        pq.push({nd, u});
      }
    }
  }
  return -1;
}

/// Adds the path that ends at node `hit` to the tree; the number of terminals it joins.
size_t joinPath(const Graph &G, const std::vector<char> &isTerm, int hit, Scratch &s, std::vector<int> &tree) {
  size_t joined = 0;
  for (int v = hit; !s.inTree[v];) {
    int e = s.par[v];
    tree.push_back(e);
    s.inTree[v] = 1;
    if (isTerm[v]) {
      ++joined;
    }
    v = G.edges[e].a == v ? G.edges[e].b : G.edges[e].a;
  }
  return joined;
}

// The shortest-path heuristic: grow a tree from terms[0], each time joining the nearest unjoined terminal by a
// shortest path from the whole tree. Returns its edges.
void shortestPathTree(const Graph &G, const std::vector<double> &len, const std::vector<int> &terms, Scratch &s,
                      std::vector<int> &tree) {
  const int n = G.nNodes;
  tree.clear();
  s.inTree.assign(n, 0);
  s.dist.assign(n, kInf);
  s.par.assign(n, -1);
  std::vector<char> isTerm(n, 0);
  for (int t : terms) {
    isTerm[t] = 1;
  }
  s.inTree[terms[0]] = 1;
  size_t joined = 1;
  while (joined < terms.size()) {
    const int hit = nearestTerminal(G, len, isTerm, s);
    if (hit < 0) {
      break; // disconnected region graph (cannot happen: every node reaches O or a neighbour)
    }
    joined += joinPath(G, isTerm, hit, s, tree);
  }
  std::sort(tree.begin(), tree.end());
  tree.erase(std::unique(tree.begin(), tree.end()), tree.end());
}

/// The place in `rest` of the terminal farthest, by tile distance, from its nearest picked one (O aside; the first of equals).
size_t farthestFrom(const Graph &G, const std::vector<int> &pick, const std::vector<int> &rest) {
  auto dist = [&](int a, int b) { return std::abs(a % G.w - b % G.w) + std::abs(a / G.w - b / G.w); };
  size_t bi = 0;
  int bd = -1;
  for (size_t i = 0; i < rest.size(); ++i) {
    int dmin = INT_MAX;
    for (int p : pick) {
      if (p != G.nNodes - 1) {
        dmin = std::min(dmin, dist(p, rest[i]));
      }
    }
    if (dmin == INT_MAX) {
      dmin = 0;
    }
    if (dmin > bd) {
      bd = dmin;
      bi = i;
    }
  }
  return bi;
}

// A subset of `k` terminals for a net's lower bound: O first if present, then farthest-point by tile distance.
std::vector<int> spreadSubset(const Graph &G, const std::vector<int> &terms, int k) {
  const int O = G.nNodes - 1;
  std::vector<int> pick;
  std::vector<int> rest;
  for (int t : terms) {
    (t == O ? pick : rest).push_back(t);
  }
  if (pick.empty() && !rest.empty()) {
    pick.push_back(rest[0]);
    rest.erase(rest.begin());
  }
  while (static_cast<int>(pick.size()) < k && !rest.empty()) {
    const size_t bi = farthestFrom(G, pick, rest);
    pick.push_back(rest[bi]);
    rest.erase(rest.begin() + static_cast<long>(bi));
  }
  return pick;
}

} // namespace
