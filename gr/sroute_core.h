// sroute_core.h -- prices, usage, layer plan, net typing and the fast tier (L/Z pattern candidates)
// Part of sroute.cpp (Part 286: split so no file or function exceeds Teamscale's size limits); included once,
// from sroute.cpp, after its includes.

#pragma once


constexpr size_t kGiantNetPins = 1000;
constexpr double kForbiddenPrice = 1e9;

// ---------------------------------------------------------------------------
// Shared: prices, usage, layer plan, cost curve -- identical to nproute's
// and mroute's (which are identical to each other; mroute inherited this
// from nproute unchanged).
// ---------------------------------------------------------------------------

struct Prices {
  std::vector<double> h, v;
  // Second, nested-budget price (see this file's header): mu, driven by
  // long-range usage against each edge's own alpha*cap sub-budget. Only
  // long-range nets ever pay this.
  std::vector<double> muH, muV;
  explicit Prices(const RoutingGrid &g)
      : h(g.hCount(), 1.0), v(g.vCount(), 1.0), muH(g.hCount(), 1.0), muV(g.vCount(), 1.0) {}
};
struct Usage {
  std::vector<int> h, v;
  // Sub-usage: only long-range nets' commits add here, tracked separately
  // so mu can be negotiated against alpha*cap independent of total usage.
  std::vector<int> longRangeH, longRangeV;
  explicit Usage(const RoutingGrid &g)
      : h(g.hCount(), 0), v(g.vCount(), 0), longRangeH(g.hCount(), 0), longRangeV(g.vCount(), 0) {}
};

// `threshold` is a parameter, not a fixed static lookup, specifically so
// the cleanup pass can price nets against a more relaxed curve than normal
// routing uses -- matching nproute.cpp's actual current architecture
// (which grew this parameter to support round-scheduling experiments that
// didn't pan out, but the parameter itself is exactly what a relaxed
// cleanup pass needs).
double priceExponentTerm(double usage, double cap, double threshold) {
  static const double power = [] {
    const char *p = std::getenv("SROUTE_POWER");
    return p ? std::atof(p) : 2.5;
  }();
  if (threshold >= 1.0) {
    return std::max(0.0, usage / cap - 1.0);
  }
  double ratio = usage / cap;
  double r = std::max(0.0, (ratio - threshold) / (1.0 - threshold));
  return std::pow(r, power);
}

double defaultThreshold() {
  static const double threshold = [] {
    const char *t = std::getenv("SROUTE_THRESHOLD");
    return t ? std::atof(t) : 0.2;
  }();
  return threshold;
}

// CLAUDE.md: "cost = length + lambda_e * width_i / w_i ... priority divides
// the price, so a critical net ignores congestion." weight is the net's own
// priorityWeight (see computeNetTyping), 1.0 for every prior router here;
// only the price term is divided, never the base length term, so a
// critical net still prefers a shorter path over a longer one when both are
// equally uncongested -- it only stops caring about congestion specifically.
// A long-range net pays both the ordinary lambda price and the nested-budget
// mu price; a local net pays only lambda, exactly CLAUDE.md's "long nets
// pay both, short nets pay one." Both terms divide by the same priority
// weight -- a critical long-range net still ignores congestion on both
// budgets at once, not just one.
double edgeCost(double lambda, double mu, bool longRange, int amount, double weight) {
  double cost = 1.0 + lambda * amount / weight;
  if (longRange) {
    cost += mu * amount / weight;
  }
  return cost;
}

struct LayerPlan {
  std::vector<int> hLayers, vLayers;
  explicit LayerPlan(const RoutingGrid &g) {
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
  bool isH(int l) const { return std::find(hLayers.begin(), hLayers.end(), l) != hLayers.end(); }
  bool isV(int l) const { return std::find(vLayers.begin(), vLayers.end(), l) != vLayers.end(); }
};

struct Point {
  int x, y;
};

std::vector<std::pair<int, int>> mstEdges(const std::vector<Point> &pts) {
  size_t n = pts.size();
  std::vector<std::pair<int, int>> edges;
  if (n < 2) {
    return edges;
  }
  std::vector<bool> inTree(n, false);
  std::vector<int> bestDist(n, std::numeric_limits<int>::max());
  std::vector<int> bestFrom(n, -1);
  inTree[0] = true;
  for (size_t i = 1; i < n; ++i) {
    bestDist[i] = std::abs(pts[i].x - pts[0].x) + std::abs(pts[i].y - pts[0].y);
    bestFrom[i] = 0;
  }
  for (size_t step = 1; step < n; ++step) {
    int pick = -1;
    for (size_t i = 0; i < n; ++i) {
      if (!inTree[i] && (pick < 0 || bestDist[i] < bestDist[pick])) {
        pick = static_cast<int>(i);
      }
    }
    inTree[pick] = true;
    edges.emplace_back(bestFrom[pick], pick);
    for (size_t i = 0; i < n; ++i) {
      if (inTree[i]) {
        continue;
      }
      int d = std::abs(pts[i].x - pts[pick].x) + std::abs(pts[i].y - pts[pick].y);
      if (d < bestDist[i]) {
        bestDist[i] = d;
        bestFrom[i] = pick;
      }
    }
  }
  return edges;
}

// ---------------------------------------------------------------------------
// RUDY-style congestion estimate, used only to choose the order the slow
// tier tries already-escalated nets in (see this file's header). Identical
// to croute.cpp's version -- see there for the full derivation and its
// controlled-fixture proofs; not repeated here.
// ---------------------------------------------------------------------------

int hpwlOf(const std::vector<Point> &pts) {
  int minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
  for (const Point &p : pts) {
    minX = std::min(minX, p.x);
    maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y);
    maxY = std::max(maxY, p.y);
  }
  return (maxX - minX) + (maxY - minY);
}

std::vector<double> computeRudyDensity(const RoutingGrid &g,
                                        const std::vector<std::pair<std::vector<Point>, int>> &netPtsAndWidth) {
  std::vector<double> diff(static_cast<size_t>(g.nx + 1) * (g.ny + 1), 0.0);
  auto at = [&](int x, int y) -> double & { return diff[static_cast<size_t>(y) * (g.nx + 1) + x]; };
  for (const auto &[pts, width] : netPtsAndWidth) {
    int minX = pts[0].x, maxX = minX, minY = pts[0].y, maxY = minY;
    for (const Point &p : pts) {
      minX = std::min(minX, p.x);
      maxX = std::max(maxX, p.x);
      minY = std::min(minY, p.y);
      maxY = std::max(maxY, p.y);
    }
    int hpwl = (maxX - minX) + (maxY - minY);
    double area = static_cast<double>(maxX - minX + 1) * (maxY - minY + 1);
    double contribution = width * hpwl / area;
    at(minX, minY) += contribution;
    at(maxX + 1, minY) -= contribution;
    at(minX, maxY + 1) -= contribution;
    at(maxX + 1, maxY + 1) += contribution;
  }
  std::vector<double> density(static_cast<size_t>(g.nx) * g.ny, 0.0);
  for (int y = 0; y <= g.ny; ++y) {
    double running = 0.0;
    for (int x = 0; x <= g.nx; ++x) {
      running += at(x, y);
      if (x < g.nx && y < g.ny) {
        density[static_cast<size_t>(y) * g.nx + x] = running;
      }
    }
  }
  for (int x = 0; x < g.nx; ++x) {
    double running = 0.0;
    for (int y = 0; y < g.ny; ++y) {
      running += density[static_cast<size_t>(y) * g.nx + x];
      density[static_cast<size_t>(y) * g.nx + x] = running;
    }
  }
  return density;
}

std::vector<double> computeLocalCapacity(const RoutingGrid &g) {
  std::vector<double> cap(static_cast<size_t>(g.nx) * g.ny, 0.0);
  for (int l = 0; l < g.nLayers; ++l) {
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        double c = 0.0;
        if (x > 0) {
          c += std::max(0, g.hcap[g.hIndex(x - 1, y, l)]);
        }
        if (x + 1 < g.nx) {
          c += std::max(0, g.hcap[g.hIndex(x, y, l)]);
        }
        if (y > 0) {
          c += std::max(0, g.vcap[g.vIndex(x, y - 1, l)]);
        }
        if (y + 1 < g.ny) {
          c += std::max(0, g.vcap[g.vIndex(x, y, l)]);
        }
        cap[static_cast<size_t>(y) * g.nx + x] += c;
      }
    }
  }
  return cap;
}

double averageOverBbox(const RoutingGrid &g, const std::vector<double> &grid,
                        const std::vector<Point> &pts) {
  int minX = pts[0].x, maxX = pts[0].x, minY = pts[0].y, maxY = pts[0].y;
  for (const Point &p : pts) {
    minX = std::min(minX, p.x);
    maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y);
    maxY = std::max(maxY, p.y);
  }
  double sum = 0.0;
  long long count = 0;
  for (int y = minY; y <= maxY; ++y) {
    for (int x = minX; x <= maxX; ++x) {
      sum += grid[static_cast<size_t>(y) * g.nx + x];
      ++count;
    }
  }
  return count > 0 ? sum / static_cast<double>(count) : 0.0;
}

double netRichRisk(const RoutingGrid &g, const std::vector<double> &density,
                    const std::vector<double> &capacity, const std::vector<Point> &pts) {
  double avgDensity = averageOverBbox(g, density, pts);
  double avgCapacity = averageOverBbox(g, capacity, pts);
  return avgDensity / std::max(avgCapacity, 1e-6);
}

// ---------------------------------------------------------------------------
// Synthetic detour-slack net typing (see this file's header for the full
// derivation). Everything here is computed once per net at setup time and
// never touched again -- CLAUDE.md: "Do not change layer range or width
// class mid-flow: it invalidates every accumulated price." The same applies
// to priority: it is a per-net constant for the whole run, exactly like
// minWidth already is.
// ---------------------------------------------------------------------------

uint64_t splitmix64(uint64_t x) {
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  return x ^ (x >> 31);
}

// The one input with no real substitute: net.id hashed into a plausible
// picosecond slack range that includes both already-violating (negative)
// and comfortable (positive) values, deterministic and reproducible run to
// run (never std::rand -- see CLAUDE.md's own reproducibility target).
double syntheticSlackPs(long long netId) {
  uint64_t h = splitmix64(static_cast<uint64_t>(netId));
  return -500.0 + static_cast<double>(h % 250100) / 100.0; // [-500, 2001) ps
}

// F_i = L_slack_i * log(route_count_i), CLAUDE.md's formula exactly, with
// real per-net geometry (L0, fanout, bounding-box span) everywhere it's
// available and only slack_i synthesized. R_d/c/r/capPerPin are uniform
// synthetic placeholders -- no cell library or wire model exists here to
// vary them per net, and pretending otherwise would fabricate precision
// this project doesn't have. Units are not SI-audited (this is a proxy,
// not a timing signoff tool); only the relative ordering across nets that
// this produces is ever used, via percentile bucketing below.
double netDetourFreedomScore(const RoutingGrid &g, long long netId, size_t numPins,
                              const std::vector<Point> &pts) {
  int minX = pts[0].x, maxX = minX, minY = pts[0].y, maxY = minY;
  for (const Point &p : pts) {
    minX = std::min(minX, p.x);
    maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y);
    maxY = std::max(maxY, p.y);
  }
  int dx = maxX - minX, dy = maxY - minY;
  double trackPitch = (g.tileW + g.tileH) / 2.0;
  double L0_um = static_cast<double>(dx + dy) * trackPitch;

  constexpr double kRd = 200.0;        // driver resistance placeholder (ohm)
  constexpr double kWireC = 0.2;       // wire cap per unit length placeholder (fF/um)
  constexpr double kWireR = 0.05;      // wire resistance per unit length placeholder (ohm/um)
  constexpr double kCapPerPin = 2.0;   // load cap per fanout pin placeholder (fF)
  double loadCap = static_cast<double>(numPins) * kCapPerPin;
  double dddL = kRd * kWireC + kWireR * loadCap + kWireR * kWireC * L0_um;

  double slackPs = syntheticSlackPs(netId);
  double lSlackUm = slackPs / dddL;
  double lSlackGrid = lSlackUm / trackPitch;

  double freedomLog = std::lgamma(dx + dy + 1.0) - std::lgamma(dx + 1.0) - std::lgamma(dy + 1.0);
  return lSlackGrid * freedomLog;
}

// Bucket -> priority weight. 1.0 (least critical) is every prior router's
// implicit behavior; most-critical divides price by 16. A tunable table
// like every other threshold in this project -- expect to adjust once real
// numbers come in.
constexpr double kPriorityWeights[5] = {1.0, 2.0, 4.0, 8.0, 16.0};
constexpr int kMiddleBucket = 2;

struct Seg {
  int x1, y1, l1, x2, y2, l2;
};
struct ChargeRecord {
  bool horizontal;
  int cross, a, b, layer, amount;
  // Set at commit time from the committing net's own classification -- kept
  // on the record itself (not looked up from the net at undo time) so
  // undoCharge stays self-contained at every one of its call sites.
  bool longRange = false;
};

void undoCharge(const RoutingGrid &g, Usage &u, const ChargeRecord &c) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      u.h[g.hIndex(x, c.cross, c.layer)] -= c.amount;
      if (c.longRange) {
        u.longRangeH[g.hIndex(x, c.cross, c.layer)] -= c.amount;
      }
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      u.v[g.vIndex(c.cross, y, c.layer)] -= c.amount;
      if (c.longRange) {
        u.longRangeV[g.vIndex(c.cross, y, c.layer)] -= c.amount;
      }
    }
  }
}

void reconcile(std::vector<int> &nodeLayer, int idx, int layer, Point at,
               std::vector<Seg> &out) {
  if (nodeLayer[idx] == -1) {
    nodeLayer[idx] = layer;
  } else if (nodeLayer[idx] != layer) {
    out.push_back({at.x, at.y, nodeLayer[idx], at.x, at.y, layer});
    nodeLayer[idx] = layer;
  }
}

struct RoutedNet {
  const Net *net = nullptr;
  std::vector<Point> pts;
  std::vector<std::pair<int, int>> mst;
  std::vector<Seg> segs;
  std::vector<ChargeRecord> charges;
  bool giant = false;
  // Once true, this net is always routed by the Dijkstra tier from here on
  // -- see the file header for why there's no reason to downgrade back.
  bool escalated = false;
  // Synthetic detour-slack criticality's w_i (see computeNetTyping) -- 1.0
  // means no priority, matching every prior router's implicit behavior.
  double priorityWeight = 1.0;
  // Nested-capacity classification (see this file's header) -- top 25% of
  // the netlist by HPWL. Independent of priorityWeight: a net can be
  // long-range and low-priority, or short and critical.
  bool longRange = false;
};

// ---------------------------------------------------------------------------
// Fast tier: nproute's L/Z pattern candidates, verbatim.
// ---------------------------------------------------------------------------

struct Leg {
  bool horizontal;
  int cross;
  int a, b;
  int entry;
};
using Candidate = std::vector<Leg>;

std::vector<int> jogPositions(int lo, int hi) {
  std::vector<int> out;
  int span = hi - lo;
  if (span < 2) {
    return out;
  }
  for (int num : {1, 2, 3}) {
    int p = lo + (span * num) / 4;
    if (p > lo && p < hi) {
      out.push_back(p);
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::vector<Candidate> generateCandidates(Point p1, Point p2) {
  std::vector<Candidate> out;
  int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
  int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
  bool dx = xa != xb, dy = ya != yb;

  if (!dx && !dy) {
    return out;
  }
  if (!dy) {
    out.push_back({{true, p1.y, xa, xb, p1.x}});
    return out;
  }
  if (!dx) {
    out.push_back({{false, p1.x, ya, yb, p1.y}});
    return out;
  }

  out.push_back({{true, p1.y, xa, xb, p1.x}, {false, p2.x, ya, yb, p1.y}});
  out.push_back({{false, p1.x, ya, yb, p1.y}, {true, p2.y, xa, xb, p1.x}});

  for (int mid : jogPositions(xa, xb)) {
    Candidate c;
    c.push_back({true, p1.y, std::min(p1.x, mid), std::max(p1.x, mid), p1.x});
    c.push_back({false, mid, ya, yb, p1.y});
    c.push_back({true, p2.y, std::min(mid, p2.x), std::max(mid, p2.x), mid});
    out.push_back(std::move(c));
  }
  for (int mid : jogPositions(ya, yb)) {
    Candidate c;
    c.push_back({false, p1.x, std::min(p1.y, mid), std::max(p1.y, mid), p1.y});
    c.push_back({true, mid, xa, xb, p1.x});
    c.push_back({false, p2.x, std::min(mid, p2.y), std::max(mid, p2.y), mid});
    out.push_back(std::move(c));
  }
  return out;
}

struct LayerChoice {
  int layer;
  double cost;
};

LayerChoice bestHLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int y, int a, int b, int width, bool longRange, double weight) {
  LayerChoice best{layers.front(), std::numeric_limits<double>::max()};
  for (int l : layers) {
    int amount = width + g.minSpacing[l];
    double cost = 0;
    for (int x = a; x < b; ++x) {
      size_t e = g.hIndex(x, y, l);
      cost += edgeCost(pr.h[e], pr.muH[e], longRange, amount, weight);
    }
    if (cost < best.cost) {
      best = {l, cost};
    }
  }
  return best;
}
LayerChoice bestVLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int x, int a, int b, int width, bool longRange, double weight) {
  LayerChoice best{layers.front(), std::numeric_limits<double>::max()};
  for (int l : layers) {
    int amount = width + g.minSpacing[l];
    double cost = 0;
    for (int y = a; y < b; ++y) {
      size_t e = g.vIndex(x, y, l);
      cost += edgeCost(pr.v[e], pr.muV[e], longRange, amount, weight);
    }
    if (cost < best.cost) {
      best = {l, cost};
    }
  }
  return best;
}

struct Priced {
  double cost;
  std::vector<int> legLayer;
};

Priced priceCandidate(const RoutingGrid &g, const Prices &pr, const LayerPlan &lp,
                       const Candidate &cand, int width, bool longRange, double weight) {
  Priced p;
  p.cost = 0;
  int prevLayer = -1;
  for (const Leg &leg : cand) {
    LayerChoice lc = leg.horizontal ? bestHLayer(g, pr, lp.hLayers, leg.cross, leg.a, leg.b, width,
                                                  longRange, weight)
                                    : bestVLayer(g, pr, lp.vLayers, leg.cross, leg.a, leg.b, width,
                                                  longRange, weight);
    p.cost += lc.cost;
    if (prevLayer != -1 && prevLayer != lc.layer) {
      p.cost += 1.0;
    }
    prevLayer = lc.layer;
    p.legLayer.push_back(lc.layer);
  }
  return p;
}

struct EdgeResult {
  int layerAtP1, layerAtP2;
};

EdgeResult commitCandidate(const Candidate &cand, const std::vector<int> &legLayer,
                            const RoutingGrid &g, Usage &u, int width, bool longRange,
                            std::vector<Seg> &segs, std::vector<ChargeRecord> &charges) {
  int curLayer = -1;
  int layerAtP1 = -1;
  for (size_t i = 0; i < cand.size(); ++i) {
    const Leg &leg = cand[i];
    int l = legLayer[i];
    if (curLayer != -1 && curLayer != l) {
      if (leg.horizontal) {
        segs.push_back({leg.entry, leg.cross, curLayer, leg.entry, leg.cross, l});
      } else {
        segs.push_back({leg.cross, leg.entry, curLayer, leg.cross, leg.entry, l});
      }
    }
    curLayer = l;
    if (i == 0) {
      layerAtP1 = l;
    }

    int amount = width + g.minSpacing[l];
    if (leg.horizontal) {
      for (int x = leg.a; x < leg.b; ++x) {
        u.h[g.hIndex(x, leg.cross, l)] += amount;
        if (longRange) {
          u.longRangeH[g.hIndex(x, leg.cross, l)] += amount;
        }
      }
      segs.push_back({leg.a, leg.cross, l, leg.b, leg.cross, l});
    } else {
      for (int y = leg.a; y < leg.b; ++y) {
        u.v[g.vIndex(leg.cross, y, l)] += amount;
        if (longRange) {
          u.longRangeV[g.vIndex(leg.cross, y, l)] += amount;
        }
      }
      segs.push_back({leg.cross, leg.a, l, leg.cross, leg.b, l});
    }
    charges.push_back({leg.horizontal, leg.cross, leg.a, leg.b, l, amount, longRange});
  }
  return {layerAtP1, curLayer};
}

void negotiateWire(const RoutingGrid &g, Prices &pr, const Usage &u, const ChargeRecord &c,
                    double epsilon, double threshold, const std::vector<double> &alphaH,
                    const std::vector<double> &alphaV) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      size_t i = g.hIndex(x, c.cross, c.layer);
      if (g.hcap[i] <= 0) {
        pr.h[i] = kForbiddenPrice;
      } else {
        // Clamped at kForbiddenPrice, the same finite deterrent a
        // hard-blocked edge already gets: ported from mroute.cpp, where an
        // edge under sustained deep overflow for enough rounds was found to
        // compound std::exp(...) past DBL_MAX to literal infinity. inf is
        // never "<" a search's own infinity sentinel, so the slow tier's
        // Dijkstra can't relax that edge at all -- and if every alternative
        // is in the same state, the search reports no path on a grid that
        // is in fact still connected. See mroute.cpp's negotiateWire
        // comment and testPriceClampPreventsInfinity for the full story;
        // the bug is in the shared price-update pattern, not anything
        // mroute-specific, so it applies here too even though the fast
        // tier's own routeNetFast doesn't route by real search.
        pr.h[i] = std::min(kForbiddenPrice, pr.h[i] * std::exp(epsilon * priceExponentTerm(u.h[i], g.hcap[i], threshold)));
      }
      // mu, the nested sub-budget price: only long-range usage feeds this,
      // negotiated against alpha*cap regardless of which net triggered this
      // negotiation (any commit on this edge can move u.longRangeH, but
      // only a long-range net's own commit ever does).
      if (c.longRange && g.hcap[i] > 0) {
        double subCap = alphaH[i] * g.hcap[i];
        pr.muH[i] = std::min(
            kForbiddenPrice, pr.muH[i] * std::exp(epsilon * priceExponentTerm(u.longRangeH[i],
                                                                               subCap, threshold)));
      }
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      size_t i = g.vIndex(c.cross, y, c.layer);
      if (g.vcap[i] <= 0) {
        pr.v[i] = kForbiddenPrice;
      } else {
        pr.v[i] = std::min(kForbiddenPrice, pr.v[i] * std::exp(epsilon * priceExponentTerm(u.v[i], g.vcap[i], threshold)));
      }
      if (c.longRange && g.vcap[i] > 0) {
        double subCap = alphaV[i] * g.vcap[i];
        pr.muV[i] = std::min(
            kForbiddenPrice, pr.muV[i] * std::exp(epsilon * priceExponentTerm(u.longRangeV[i],
                                                                               subCap, threshold)));
      }
    }
  }
}

// Routes one net with the fast tier: same shape as nproute's routeNet.
void routeNetFast(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                   double epsilon, double threshold, const std::vector<double> &alphaH,
                   const std::vector<double> &alphaV, RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    auto candidates = generateCandidates(p1, p2);

    size_t bestIdx = 0;
    Priced bestPriced = priceCandidate(g, prices, lp, candidates[0], rn.net->minWidth,
                                        rn.longRange, rn.priorityWeight);
    for (size_t i = 1; i < candidates.size(); ++i) {
      Priced pr = priceCandidate(g, prices, lp, candidates[i], rn.net->minWidth, rn.longRange,
                                  rn.priorityWeight);
      if (pr.cost < bestPriced.cost) {
        bestPriced = std::move(pr);
        bestIdx = i;
      }
    }

    size_t chargesBefore = rn.charges.size();
    EdgeResult r = commitCandidate(candidates[bestIdx], bestPriced.legLayer, g, usage,
                                    rn.net->minWidth, rn.longRange, rn.segs, rn.charges);
    for (size_t i = chargesBefore; i < rn.charges.size(); ++i) {
      negotiateWire(g, prices, usage, rn.charges[i], epsilon, threshold, alphaH, alphaV);
    }

    reconcile(nodeLayer, e.first, r.layerAtP1, p1, rn.segs);
    reconcile(nodeLayer, e.second, r.layerAtP2, p2, rn.segs);
  }

  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

