// escape_diag.cpp -- the ray-casting escape diagnostic (HISTORY_COST_SWEEP.md Part 267). An analysis tool, not a
// router; nothing here changes a route.
//
//   escape_diag <benchmark.gr> <solution.route> [max_ray [wall_frac]]   (gunzip -c x.route.gz | escape_diag b.gr /dev/stdin)
//   escape_diag --selftest
//   escape_diag <benchmark.gr> <solution.route> <max_ray> <wall_frac> --seed-out <file> [price]
//     also writes the crowded pin tiles' boundary edges as a price-seed file for pd39route (PD39ROUTE_PRICE_SEED,
//     Part 210: `H x y price` = the edge (x,y)-(x+1,y), `V x y price` = (x,y)-(x,y+1)); price default 1. Part 268.
//
// Question: does the overflow a finished route leaves sit where pins have trouble getting out -- walled in by
// blocks (macros), or crowded with more nets than the edges around them carry? If it does, an escape stage
// (rays cast from pins, used for net order, reservation along escape corridors, or extra route candidates) has
// something to work on; if not, it is closed without building it.
//
// Everything is on the 2D grid (capacity and usage summed over layers, as the router's 2D stages and grmap see it).
// Usage is charged exactly as gr_verify / eval2008.pl do (minWidth + minSpacing per net per edge, per layer).
//
// Three measures, each from the design alone (before routing), then compared with the route's overflow:
//   1. Walls. An edge is a wall when its 2D capacity is below wall_frac (default 0.5) of the most common capacity of its direction
//      (macros cut metal 3/4; the generator, gen_routing_benchmark.pl, writes those cuts). From every pin tile a ray
//      is cast in each of the four directions until it meets a wall (at most max_ray tiles, default 20). A pin tile
//      is walled in when at least three of its four rays stop within 2 tiles.
//   2. Escape pressure. Each tile's escape demand is the number of nets with a pin in it that also have a pin
//      outside it (they must leave), times one track (1 + spacing of layer 1, as the router counts a track); its
//      pressure is that demand over the summed capacity of its four boundary edges. The top 1% of pin tiles by
//      pressure are "crowded".
//   3. Distance. Every 2D edge's distance (in tiles, breadth first) to the nearest wall, and to the nearest crowded
//      tile.
// Then, per measure, enrichment: the share of overflowed edges (and of overflow units) inside a zone, over the
// share of all edges inside it. 1.0 = no more than chance; the zones are the rays of walled-in pin tiles (with the
// wall edge they stop at), the boundary edges of crowded tiles, and distance bins 0, 1, 2, 3-5, 6-10, > 10.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "gr_io.h"
#include "route_charge.h"

using gr_io::Design;
using gr_io::fail;
using gr_io::RoutingGrid;

namespace esc {

using route_charge::chargeLayers;

/// The 2D picture: per 2D edge, capacity and use; edges numbered H first (y * (nx-1) + x), then V (nH + y * nx + x).
struct Grid2 {
  int nx = 0, ny = 0; ///< the grid's size in tiles, nx and ny
  size_t nH = 0, nV = 0; ///< the number of horizontal (n h) and vertical (n v) edges
  std::vector<long long> cap, use; ///< capacity (cap) and use of each edge
  /// The index of the horizontal edge (h) from (x, y) to (x + 1, y).
  size_t h(int x, int y) const { return static_cast<size_t>(y) * (nx - 1) + x; }
  /// The index of the vertical edge (v) from (x, y) to (x, y + 1).
  size_t v(int x, int y) const { return nH + static_cast<size_t>(y) * nx + x; }
  /// The number of edges.
  size_t edges() const { return nH + nV; }
};

Grid2 collapse(const RoutingGrid &g, const std::vector<long long> &hu, const std::vector<long long> &vu) {
  Grid2 m;
  m.nx = g.nx;
  m.ny = g.ny;
  m.nH = static_cast<size_t>(g.ny) * std::max(0, g.nx - 1);
  m.nV = static_cast<size_t>(std::max(0, g.ny - 1)) * g.nx;
  m.cap.assign(m.edges(), 0);
  m.use.assign(m.edges(), 0);
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      for (int l = 0; l < g.nLayers; ++l) {
        m.cap[m.h(x, y)] += g.hcap[g.hIndex(x, y, l)];
        m.use[m.h(x, y)] += hu.empty() ? 0 : hu[g.hIndex(x, y, l)];
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      for (int l = 0; l < g.nLayers; ++l) {
        m.cap[m.v(x, y)] += g.vcap[g.vIndex(x, y, l)];
        m.use[m.v(x, y)] += vu.empty() ? 0 : vu[g.vIndex(x, y, l)];
      }
    }
  }
  return m;
}

// The mode: the most common capacity (cap) among edges [b, e) (ties: the larger).
long long modeCap(const std::vector<long long> &cap, size_t b, size_t e) {
  std::map<long long, size_t> n;
  for (size_t i = b; i < e; ++i) {
    ++n[cap[i]];
  }
  long long best = 0;
  size_t cnt = 0;
  for (auto &kv : n) {
    if (kv.second >= cnt) {
      best = kv.first;
      cnt = kv.second;
    }
  }
  return best;
}

/// The result of the diagnosis.
struct Result {
  size_t pinTiles = 0, walledIn = 0, crowded = 0, walls = 0; ///< pin tiles, those walled in, those crowded, and the wall edges (walls)
  size_t overEdges = 0; ///< overflowed edges (over edges)
  // Escape pressure and the local cut bound: every net with a pin in tile t and a pin elsewhere crosses t's boundary at least once, charging
  // at least its width plus the smallest spacing; excess_t = max(0, that need - t's boundary capacity). An edge
  // borders two tiles, so total 2D overflow >= sum(excess) / 2; tiles of one checkerboard colour share no edge, so
  // it is also >= the sum over either colour. bound() is the largest of the three.
  double pressTop = 0, pressCut = 0; ///< escape pressure of the most crowded pin tile, and of the last one in the top 1%
  size_t forcedTiles = 0; ///< tiles whose nets must overflow their boundary (forced tiles)
  long long excessAll = 0, excessEven = 0, excessOdd = 0; ///< excess summed over all tiles, and over each checkerboard colour (even, odd)
  /// The lower bound on overflow these excesses prove.
  long long bound() const { return std::max({(excessAll + 1) / 2, excessEven, excessOdd}); }
  long long overUnits = 0; ///< units of overflow in all (over units)
  /// zones: name -> (edges in zone, overflowed edges in zone, overflow units in zone)
  std::vector<std::string> zone;
  std::vector<size_t> zEdges, zOver; ///< per zone (z): its edges, and its overflowed edges (over)
  std::vector<long long> zUnits; ///< per zone (z): its units of overflow
  std::vector<std::vector<long long>> rayLen; ///< per pin tile, its four ray lengths (tests)
  std::vector<size_t> crowdEdges;              ///< boundary edges of the crowded tiles (2D numbering), sorted
};

// Multi-source breadth-first distance over tiles; an edge's distance is the smaller of its two tiles'.
std::vector<int> tileDistance(const Grid2 &m, const std::vector<char> &src) {
  const size_t n = static_cast<size_t>(m.nx) * m.ny;
  std::vector<int> d(n, -1);
  std::vector<size_t> q;
  for (size_t t = 0; t < n; ++t) {
    if (src[t]) {
      d[t] = 0;
      q.push_back(t);
    }
  }
  for (size_t i = 0; i < q.size(); ++i) {
    const size_t t = q[i];
    const int x = static_cast<int>(t % m.nx), y = static_cast<int>(t / m.nx);
    auto reach = [&](bool inside, size_t u) {
      if (inside && d[u] < 0) {
        d[u] = d[t] + 1;
        q.push_back(u);
      }
    };
    reach(x > 0, t - 1);
    reach(x + 1 < m.nx, t + 1);
    reach(y > 0, t - m.nx);
    reach(y + 1 < m.ny, t + m.nx);
  }
  return d;
}

/** Index of the edge leaving tile (x, y) in direction dir (0 W, 1 E, 2 S, 3 N), or -1 off the grid. */
long long edgeOf(const Grid2 &m, int x, int y, int dir) {
  if (dir == 0) {
    return x > 0 ? static_cast<long long>(m.h(x - 1, y)) : -1;
  }
  if (dir == 1) {
    return x + 1 < m.nx ? static_cast<long long>(m.h(x, y)) : -1;
  }
  if (dir == 2) {
    return y > 0 ? static_cast<long long>(m.v(x, y - 1)) : -1;
  }
  return y + 1 < m.ny ? static_cast<long long>(m.v(x, y)) : -1;
}

/** Marks the walls (edges with capacity below wallFrac of their direction's base capacity) and counts them. */
std::vector<char> findWalls(const Grid2 &m, double wallFrac, Result &r) {
  const long long baseH = modeCap(m.cap, 0, m.nH), baseV = modeCap(m.cap, m.nH, m.edges());
  std::vector<char> wall(m.edges(), 0);
  for (size_t e = 0; e < m.edges(); ++e) {
    const long long base = e < m.nH ? baseH : baseV;
    wall[e] = static_cast<double>(m.cap[e]) < wallFrac * static_cast<double>(base);
    r.walls += wall[e];
  }
  return wall;
}

/** Escape demand per tile (nets with a pin in it and a pin elsewhere) and which tiles hold a pin. */
struct TileDemand {
  std::vector<long long> demand, need; ///< per tile: the nets that must leave it (demand), and the capacity they need
  std::vector<char> pinTile; ///< whether the tile holds a pin
};

/** Collects the escape demand of every net the contest routes, per tile. */
TileDemand collectDemand(const Design &d, const Grid2 &m) {
  const RoutingGrid &g = d.grid;
  const size_t nt = static_cast<size_t>(m.nx) * m.ny;
  TileDemand td{std::vector<long long>(nt, 0), std::vector<long long>(nt, 0), std::vector<char>(nt, 0)};
  // the least one crossing of a tile boundary can charge: the net's width plus the smallest spacing of any layer
  long long minSp = 0;
  for (size_t l = 0; l < g.minSpacing.size(); ++l) {
    minSp = l == 0 ? g.minSpacing[l] : std::min<long long>(minSp, g.minSpacing[l]);
  }
  std::vector<size_t> tiles;
  for (const gr_io::Net &n : d.nets) {
    if (n.pins.size() > 1000) { // the contest exempts them; our routes leave them out (Part 212)
      continue;
    }
    tiles.clear();
    for (const gr_io::Pin &p : n.pins) {
      tiles.push_back(static_cast<size_t>(p.y) * m.nx + p.x);
    }
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    for (size_t t : tiles) {
      td.pinTile[t] = 1;
    }
    if (tiles.size() > 1) {
      for (size_t t : tiles) {
        ++td.demand[t];
        td.need[t] += n.minWidth + minSp;
      }
    }
  }
  return td;
}

/** What casting the four rays of one pin tile finds. */
struct RayScan {
  long long bcap = 0;            ///< bcap: capacity of the tile's boundary edges
  int shortRays = 0;             ///< rays that hit a wall within two tiles
  std::vector<long long> lens = std::vector<long long>(4); ///< lens: the ray length per direction
  std::vector<size_t> rayEdges;  ///< edges of the short rays
};

/** Casts one ray from a tile in direction dir: its length to the wall it hits, or -1 if none stands within maxRay tiles;
 *  the edges it meets go into path. */
int castRay(const Grid2 &m, const std::vector<char> &wall, std::pair<int, int> from, int dir, int maxRay,
            std::vector<size_t> &path) {
  static const int dx[4] = {-1, 1, 0, 0}, dy[4] = {0, 0, -1, 1};
  int x = from.first, y = from.second;
  for (int len = 0; len < maxRay; ++len) {
    const long long e = edgeOf(m, x, y, dir);
    if (e < 0) { // the grid's edge counts as a wall
      return len;
    }
    path.push_back(static_cast<size_t>(e));
    if (wall[e]) {
      return len;
    }
    x += dx[dir];
    y += dy[dir];
  }
  return -1;
}

/** Casts the four rays from tile (x0, y0) until a wall or maxRay tiles; marks the tile's boundary edges. */
RayScan castRays(const Grid2 &m, const std::vector<char> &wall, int x0, int y0, int maxRay,
                 std::vector<char> &zPinAdj) {
  RayScan rs;
  for (int dir = 0; dir < 4; ++dir) {
    const long long e0 = edgeOf(m, x0, y0, dir);
    if (e0 >= 0) {
      rs.bcap += m.cap[e0];
      zPinAdj[e0] = 1;
    }
    std::vector<size_t> path;
    const int len = castRay(m, wall, {x0, y0}, dir, maxRay, path);
    rs.lens[dir] = len < 0 ? maxRay : len;
    if (len >= 0 && len <= 2) {
      ++rs.shortRays;
      rs.rayEdges.insert(rs.rayEdges.end(), path.begin(), path.end());
    }
  }
  return rs;
}

/** The edge sets some zones are made of, filled while the pin tiles are scanned. */
struct ZoneSets {
  std::vector<char> ray, crowd, pinAdj; ///< edge sets: those the rays of walled-in pin tiles cross, the boundaries of crowded pin tiles (crowd), the boundaries of all pin tiles (pin adj)
};

/** Scans every pin tile: casts its rays, notes walled-in tiles, forced excess and the escape pressure. */
void scanPinTiles(const Grid2 &m, const std::vector<char> &wall, const TileDemand &td, int maxRay, bool keepRays,
                  Result &r, ZoneSets &z, std::vector<std::pair<double, size_t>> &press, long long track) {
  const size_t nt = static_cast<size_t>(m.nx) * m.ny;
  for (size_t t = 0; t < nt; ++t) {
    if (!td.pinTile[t]) {
      continue;
    }
    ++r.pinTiles;
    const int x0 = static_cast<int>(t % m.nx), y0 = static_cast<int>(t / m.nx);
    RayScan rs = castRays(m, wall, x0, y0, maxRay, z.pinAdj);
    if (keepRays) {
      r.rayLen.push_back(rs.lens);
    }
    if (rs.shortRays >= 3) {
      ++r.walledIn;
      for (size_t e : rs.rayEdges) {
        z.ray[e] = 1;
      }
    }
    const long long ex = std::max(0LL, td.need[t] - rs.bcap);
    if (ex > 0) {
      ++r.forcedTiles;
      r.excessAll += ex;
      ((x0 + y0) % 2 ? r.excessOdd : r.excessEven) += ex;
    }
    press.push_back({rs.bcap > 0 ? static_cast<double>(td.demand[t] * track) / static_cast<double>(rs.bcap) : 1e30, t});
  }
}

/** Marks the top 1% of pin tiles by escape pressure (at least one) as crowded; returns the crowded tiles. */
std::vector<char> markCrowded(const Grid2 &m, std::vector<std::pair<double, size_t>> &press, Result &r,
                              std::vector<char> &zCrowd) {
  std::sort(press.begin(), press.end(), [](auto &a, auto &b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
  const size_t nCrowd = press.empty() ? 0 : std::max<size_t>(1, press.size() / 100);
  if (nCrowd > 0) {
    r.pressTop = press[0].first;
    r.pressCut = press[nCrowd - 1].first;
  }
  std::vector<char> crowdTile(static_cast<size_t>(m.nx) * m.ny, 0);
  for (size_t i = 0; i < nCrowd; ++i) {
    const size_t t = press[i].second;
    crowdTile[t] = 1;
    ++r.crowded;
    const int x = static_cast<int>(t % m.nx), y = static_cast<int>(t / m.nx);
    for (int dir = 0; dir < 4; ++dir) {
      const long long e = edgeOf(m, x, y, dir);
      if (e >= 0) {
        zCrowd[e] = 1;
      }
    }
  }
  for (size_t e = 0; e < m.edges(); ++e) {
    if (zCrowd[e]) {
      r.crowdEdges.push_back(e);
    }
  }
  return crowdTile;
}

/** The tiles next to a wall edge. */
std::vector<char> wallTiles(const Grid2 &m, const std::vector<char> &wall) {
  std::vector<char> wallTile(static_cast<size_t>(m.nx) * m.ny, 0);
  for (size_t e = 0; e < m.edges(); ++e) {
    if (wall[e]) {
      if (e < m.nH) {
        const size_t y = e / (m.nx - 1), x = e % (m.nx - 1);
        wallTile[y * m.nx + x] = wallTile[y * m.nx + x + 1] = 1;
      } else {
        const size_t i = e - m.nH, y = i / m.nx, x = i % m.nx;
        wallTile[y * m.nx + x] = wallTile[(y + 1) * m.nx + x] = 1;
      }
    }
  }
  return wallTile;
}

/** Distance (tiles) from edge e to the nearest marked tile, taking the nearer of its two tiles. */
int edgeDist(const Grid2 &m, const std::vector<int> &dt, size_t e) {
  size_t a, b;
  if (e < m.nH) {
    const size_t y = e / (m.nx - 1), x = e % (m.nx - 1);
    a = y * m.nx + x;
    b = a + 1;
  } else {
    const size_t i = e - m.nH, y = i / m.nx, x = i % m.nx;
    a = y * m.nx + x;
    b = a + m.nx;
  }
  const int da = dt[a], db = dt[b];
  if (da < 0) {
    return db;
  }
  if (db < 0) {
    return da;
  }
  return std::min(da, db);
}

/** The bin (distance band (0..5, or 6 for none)) a tile distance falls into. */
int binOf(int dist) {
  static const int bins[] = {0, 1, 2, 5, 10};
  if (dist < 0) {
    return 6;
  }
  for (int k = 0; k < 5; ++k) {
    if (dist <= bins[k]) {
      return k;
    }
  }
  return 5;
}

/** Names the zones and returns their edge sets: the four fixed ones, then wall and crowd distance bands. */
std::vector<std::vector<char>> buildZones(const Grid2 &m, Result &r, const ZoneSets &z, const std::vector<char> &wall,
                                          const std::vector<int> &dWall, const std::vector<int> &dCrowd) {
  static const char *binName[] = {"0", "1", "2", "3-5", "6-10", ">10", "none"};
  std::vector<std::vector<char>> zs;
  r.zone.push_back("rays of walled-in pin tiles");
  zs.push_back(z.ray);
  r.zone.push_back("boundary edges of crowded pin tiles (top 1%)");
  zs.push_back(z.crowd);
  r.zone.push_back("boundary edges of any pin tile");
  zs.push_back(z.pinAdj);
  r.zone.push_back("wall edges themselves");
  zs.push_back(wall);
  for (int k = 0; k < 7; ++k) {
    std::vector<char> zw(m.edges(), 0), zc(m.edges(), 0);
    for (size_t e = 0; e < m.edges(); ++e) {
      zw[e] = binOf(edgeDist(m, dWall, e)) == k;
      zc[e] = binOf(edgeDist(m, dCrowd, e)) == k;
    }
    r.zone.push_back(std::string("distance to a wall ") + binName[k]);
    zs.push_back(zw);
    r.zone.push_back(std::string("distance to a crowded tile ") + binName[k]);
    zs.push_back(zc);
  }
  return zs;
}

/** Counts the overflowed edges overall and inside each zone. */
void tallyZones(const Grid2 &m, const std::vector<std::vector<char>> &zs, Result &r) {
  for (size_t e = 0; e < m.edges(); ++e) {
    if (m.use[e] > m.cap[e]) {
      ++r.overEdges;
      r.overUnits += m.use[e] - m.cap[e];
    }
  }
  for (auto &z : zs) {
    size_t ze = 0, zo = 0;
    long long zu = 0;
    for (size_t e = 0; e < m.edges(); ++e) {
      const bool over = z[e] && m.use[e] > m.cap[e];
      ze += z[e] != 0;
      zo += over;
      zu += over ? m.use[e] - m.cap[e] : 0;
    }
    r.zEdges.push_back(ze);
    r.zOver.push_back(zo);
    r.zUnits.push_back(zu);
  }
}

Result analyse(const Design &d, const Grid2 &m, int maxRay, double wallFrac = 0.5, bool keepRays = false) {
  Result r;
  const RoutingGrid &g = d.grid;
  const std::vector<char> wall = findWalls(m, wallFrac, r);
  const TileDemand td = collectDemand(d, m);
  const long long track = 1 + (g.minSpacing.empty() ? 0 : g.minSpacing[0]);
  ZoneSets z{std::vector<char>(m.edges(), 0), std::vector<char>(m.edges(), 0), std::vector<char>(m.edges(), 0)};
  std::vector<std::pair<double, size_t>> press;
  scanPinTiles(m, wall, td, maxRay, keepRays, r, z, press, track);
  const std::vector<char> crowdTile = markCrowded(m, press, r, z.crowd);
  // distances (tiles) to the nearest wall and the nearest crowded tile
  const std::vector<int> dWall = tileDistance(m, wallTiles(m, wall)), dCrowd = tileDistance(m, crowdTile);
  tallyZones(m, buildZones(m, r, z, wall, dWall, dCrowd), r);
  return r;
}

void print(const Result &r, size_t edges) {
  std::printf("pin tiles %zu, walled in %zu (%.2f%%), crowded %zu; wall edges %zu (%.2f%% of %zu); "
              "overflowed edges %zu, overflow %lld (2D)\n",
              r.pinTiles, r.walledIn, 100.0 * r.walledIn / std::max<size_t>(1, r.pinTiles), r.crowded, r.walls,
              100.0 * r.walls / std::max<size_t>(1, edges), edges, r.overEdges, r.overUnits);
  std::printf("local cut bound: %zu pin tiles need more boundary capacity than they have; overflow >= %lld "
              "(sum of excess %lld, even tiles %lld, odd tiles %lld)\n",
              r.forcedTiles, r.bound(), r.excessAll, r.excessEven, r.excessOdd);
  std::printf("escape pressure (nets leaving x one track / boundary capacity): most crowded %.3f, top 1%% from %.3f\n",
              r.pressTop, r.pressCut);
  std::printf("%-48s %10s %8s %10s %8s %10s %8s\n", "zone", "edges", "share", "over edges", "enrich", "over units",
              "enrich");
  for (size_t i = 0; i < r.zone.size(); ++i) {
    const double es = static_cast<double>(r.zEdges[i]) / std::max<size_t>(1, edges);
    const double os = static_cast<double>(r.zOver[i]) / std::max<size_t>(1, r.overEdges);
    const double us = static_cast<double>(r.zUnits[i]) / std::max<long long>(1, r.overUnits);
    std::printf("%-48s %10zu %7.3f%% %10zu %8.2f %10lld %8.2f\n", r.zone[i].c_str(), r.zEdges[i], 100 * es,
                r.zOver[i], es > 0 ? os / es : 0.0, r.zUnits[i], es > 0 ? us / es : 0.0);
  }
}

} // namespace esc

/// The selftest namespace: the checks --selftest runs.
namespace selftest {
/// The number of failures so far.
int failures = 0;
void check(bool c, const std::string &what) {
  std::printf("  %s %s\n", c ? "ok  " : "FAIL", what.c_str());
  failures += !c;
}

// The self-test's .gr text (kGr): a 6 x 6 grid, 2 layers (H on layer 1, V on layer 2), capacity 20 per layer (10 tracks), spacing 1. A block cuts
// the four edges around tile (2,2) to 2. Net a has pins in (2,2) and (5,5); net b in (0,0) and (5,0). The route
// overflows the cut edge east of (2,2) by 4.
const char *kGr = "grid 6 6 2\nvertical capacity 0 20\nhorizontal capacity 20 0\nminimum width 1 1\n"
                  "minimum spacing 1 1\nvia spacing 1 1\n0 0 10 10\n\nnum net 2\n"
                  "a 0 2 1\n25 25 1\n55 55 1\nb 1 2 1\n5 5 1\n55 5 1\n"
                  "4\n2 2 1 3 2 1 2\n1 2 1 2 2 1 2\n2 2 2 2 3 2 2\n2 1 2 2 2 2 2\n";

/// The self-test's design, read from its text.
Design testDesign() {
  const std::string tmp = "escape_diag_selftest.gr";
  {
    std::ofstream f(tmp);
    f << kGr;
  }
  Design d = gr_io::readGr(tmp);
  std::remove(tmp.c_str());
  return d;
}

/// The design's 2D grid with the test route charged, one edge over capacity; checks both.
esc::Grid2 chargedGrid(const Design &d) {
  std::vector<long long> hu, vu;
  std::istringstream sol("a 0 1\n(25,25,1)-(35,25,1)\n!\nb 1 1\n(5,5,1)-(55,5,1)\n!\n");
  esc::chargeLayers(sol, d, hu, vu);
  // a's segment uses the cut edge (2,2)-(3,2) once (2 units on cap 2: full, not over); add three more nets' worth
  hu[d.grid.hIndex(2, 2, 0)] += 4;
  esc::Grid2 m = esc::collapse(d.grid, hu, vu);
  check(m.cap[m.h(2, 2)] == 2 && m.cap[m.h(1, 2)] == 2 && m.cap[m.v(2, 2)] == 2 && m.cap[m.v(2, 1)] == 2 &&
            m.cap[m.h(0, 0)] == 20,
        "the block's adjustments cut the four edges around (2,2) to 2 units in 2D");
  check(m.use[m.h(2, 2)] == 6 && m.use[m.h(0, 0)] == 2 && m.use[m.h(4, 0)] == 2,
        "usage charged as gr_verify does (width + spacing per net per edge)");
  return m;
}

/// Checks the pin tiles, the walls and the rays (r).
void checkRays(const esc::Result &r) {
  check(r.pinTiles == 4, "four pin tiles");
  check(r.walls == 4, "the four cut edges are walls (below half the common capacity)");
  // pin tiles in order: (0,0), (5,0), (2,2), (5,5) -- (2,2)'s four rays stop at once
  check(r.rayLen.size() == 4 && r.rayLen[2] == std::vector<long long>({0, 0, 0, 0}),
        "rays from the walled tile stop at its own boundary");
  check(r.rayLen[0][0] == 0 && r.rayLen[0][2] == 0 && r.rayLen[0][1] == 5 && r.rayLen[0][3] == 5,
        "rays from a corner tile: the grid's edge stops two at once, the others run to it");
  check(r.walledIn == 1, "only (2,2) is walled in; a corner tile has two short rays, not three");
  check(r.overEdges == 1 && r.overUnits == 4, "one edge over capacity by 4 units");
}

/// Ten more nets from the walled tile force overflow: checks the local cut bound.
void checkForced(const Design &d, const esc::Grid2 &m) {
  // ten more nets from (2,2) to (5,5): need 22 > 8, excess 14 on an even tile -> bound 14
  Design d2 = d;
  for (int k = 0; k < 10; ++k) {
    gr_io::Net n = d2.nets[0];
    n.name = "x" + std::to_string(k);
    d2.nets.push_back(n);
  }
  esc::Result r2 = esc::analyse(d2, m, 20, 0.5);
  check(r2.forcedTiles == 1 && r2.excessAll == 14 && r2.excessEven == 14 && r2.bound() == 14,
        "local cut bound: eleven nets leaving (2,2) need 22 units across 8, 14 forced");
}

int run() {
  const Design d = testDesign();
  const esc::Grid2 m = chargedGrid(d);
  esc::Result r = esc::analyse(d, m, 20, 0.5, true);
  checkRays(r);
  // top 1% of 4 pin tiles = 1 tile: the most pressured is (2,2) (need 2 over boundary 8, the others over 40-ish)
  check(r.crowdEdges == std::vector<size_t>({m.h(1, 2), m.h(2, 2), m.v(2, 1), m.v(2, 2)}),
        "the seed edges are the crowded tile's four boundary edges");
  check(r.forcedTiles == 0 && r.bound() == 0, "local cut bound: (2,2) needs 2 units across a boundary of 8, none forced");
  checkForced(d, m);
  // zone 0 (rays of walled-in tiles) contains the overflowed edge; zone 3 (walls) too
  check(r.zOver[0] == 1 && r.zOver[3] == 1 && r.zUnits[3] == 4, "the overflowed edge lies in the ray and wall zones");
  check(r.zEdges[4] == 16 && r.zOver[4] == 1, "distance 0 to a wall: the 16 edges touching the five tiles beside the block");
  std::printf("%s\n", failures ? "SELF TEST FAIL" : "SELF TEST PASS");
  return failures ? 1 : 0;
}
} // namespace selftest

/// The command line's options.
struct Options {
  std::string seedOut;   ///< --seed-out: the file the price seed goes to (none: empty)
  double seedPrice = 1;  ///< the seed's price
  int maxRay = 20;       ///< the longest ray, in tiles
  double wallFrac = 0.5; ///< an edge below this fraction (frac) of the common capacity is a wall
};

/// Reads the options; false when the usage must be shown, a stop with a message on a bad value.
bool readOptions(int argc, char **argv, Options &o) {
  if (argc >= 7 && std::string(argv[5]) == "--seed-out") {
    o.seedOut = argv[6];
    if (argc == 8) {
      o.seedPrice = std::atof(argv[7]);
    }
    if (argc > 8 || !(o.seedPrice > 0 && o.seedPrice <= 1e6)) {
      fail("--seed-out <file> [price in (0, 1e6]]");
    }
    argc = 5;
  }
  if (argc < 3 || argc > 5) {
    return false;
  }
  o.maxRay = argc >= 4 ? std::atoi(argv[3]) : o.maxRay;
  o.wallFrac = argc == 5 ? std::atof(argv[4]) : o.wallFrac;
  if (!(o.wallFrac > 0 && o.wallFrac <= 1)) {
    fail("wall_frac must be in (0, 1]");
  }
  if (o.maxRay < 1 || o.maxRay > 100000) {
    fail("max_ray must be 1-100000");
  }
  return true;
}

/// Writes the price seed: the crowded tiles' boundary edges, each at the seed price.
void writeSeed(const Options &o, const char *design, const esc::Grid2 &m, const esc::Result &r) {
  std::ofstream f(o.seedOut);
  f << "# escape_diag: boundary edges of the top 1% of pin tiles by escape pressure (" << design << ")\n";
  for (size_t e : r.crowdEdges) {
    if (e < m.nH) {
      f << "H " << e % (m.nx - 1) << " " << e / (m.nx - 1) << " " << o.seedPrice << "\n";
    } else {
      f << "V " << (e - m.nH) % m.nx << " " << (e - m.nH) / m.nx << " " << o.seedPrice << "\n";
    }
  }
  if (!f) {
    fail("cannot write " + o.seedOut);
  }
  std::printf("price seed: %zu edges written to %s at price %g\n", r.crowdEdges.size(), o.seedOut.c_str(), o.seedPrice);
}

/// The main program: diagnoses one route, or runs the self-test.
int main(int argc, char **argv) {
  if (argc >= 2 && std::string(argv[1]) == "--selftest") {
    return selftest::run();
  }
  Options o;
  if (!readOptions(argc, argv, o)) {
    std::fprintf(stderr, "usage: escape_diag <benchmark.gr> <solution.route> [max_ray [wall_frac]] | --selftest\n");
    return 2;
  }
  Design d = gr_io::readGr(argv[1]);
  std::ifstream in(argv[2]);
  if (!in) {
    fail(std::string("cannot open ") + argv[2]);
  }
  std::vector<long long> hu, vu;
  esc::chargeLayers(in, d, hu, vu);
  esc::Grid2 m = esc::collapse(d.grid, hu, vu);
  esc::Result r = esc::analyse(d, m, o.maxRay, o.wallFrac);
  std::printf("design %s, grid %d x %d, max ray %d, wall below %.2f of the common capacity\n", argv[1], m.nx, m.ny, o.maxRay, o.wallFrac);
  esc::print(r, m.edges());
  if (!o.seedOut.empty()) {
    writeSeed(o, argv[1], m, r);
  }
  return 0;
}
