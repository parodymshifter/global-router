// pd39_selftest10.h -- part 10 of 13 of the self-test of pd39route (./pd39route --selftest): the tests and helpers of namespace selftest,
// in their original order. Included once, inside namespace selftest, by pd39_selftest.h (Part 286); not a standalone header.
#pragma once


#include "pd39_selftest_lowmem.h"

/// The refresh fixture's .gr text: 300 pseudo-random 2-pin nets.
inline std::string twoPinNetsGr() {
  std::string gr = "grid 40 40 2\nvertical capacity 0 2\nhorizontal capacity 2 0\n"
                   "minimum width 1 1\nminimum spacing 1 1\nvia spacing 0 0\n0 0 10 10\nnum net 300\n";
  unsigned st = 12345;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  for (int i = 0; i < 300; ++i) {
    int x1 = rnd(40), y1 = rnd(40), x2 = rnd(40), y2 = rnd(40);
    gr += "n" + std::to_string(i) + " " + std::to_string(i) + " 2 1\n" + std::to_string(x1 * 10 + 5) + " " +
          std::to_string(y1 * 10 + 5) + " 1\n" + std::to_string(x2 * 10 + 5) + " " + std::to_string(y2 * 10 + 5) +
          " 1\n";
  }
  gr += "0\n";
  return gr;
}

/// The refresh fixture's routes in one refresh mode, with coarse cells, on the dependency graph and with threads if asked.
inline std::vector<std::vector<Seg>> refreshRoutes(const std::string &gr, int mode, long long &overflow, int cell = 0, bool dag = false, int threads = 1) {
  Design d = parse("pd36route_selftest_refresh.gr", gr.c_str());
  CostSettings cs;
  cs.model = CostModel::kPresentDemand;
  PatternStageSettings ps;
  ps.rounds = 5;
  if (cell > 0) {
    ps.cell = cell;
  }
  gPatternRefreshTest = mode;
  const bool savedDag = gPatternDag;
  const int savedT = gThreads;
  gPatternDag = dag;
  gThreads = threads;
  RunReport rep = route(d, {60, 0, 0.02, {0.05, HistMode::kAdditive, 1.1, 1, false, true, 1.0, 0.0}, true, true,
                        true, 8, BoxGrowth{}, cs, AcceptMode::kKeep, false, -1, &ps});
  gPatternDag = savedDag;
  gThreads = savedT;
  gPatternRefreshTest = 0;
  overflow = rep.bestOverflow;
  return segsOf(rep.nets);
}

// pd36route: the incremental pattern-stage refresh gives exactly the routes
// of a full refresh before every batch. 40 x 40 grid, one track per edge,
// 300 pseudo-random 2-pin nets: congested enough that later batches in a
// round see earlier ones' usage -- a stale refresh (no update after the
// round's first batch) must route differently, or the fixture proves
// nothing.
inline void testPatternIncrementalRefreshIsExact() {
  const std::string gr = twoPinNetsGr();
  const auto &same = sameSegLists;
  long long ovInc = 0, ovFull = 0, ovStale = 0;
  auto inc = refreshRoutes(gr, 0, ovInc), full = refreshRoutes(gr, 1, ovFull), stale = refreshRoutes(gr, 2, ovStale);
  check(ovFull > 0, "refresh fixture is congested (2D overflow " + std::to_string(ovFull) + " after 5 rounds)");
  check(same(inc, full) && ovInc == ovFull, "incremental refresh: the same routes as a full refresh per batch");
  check(!same(stale, full), "stale costs route differently: the fixture exercises the per-batch refresh");
  // pd38route: PD38ROUTE_PATTERN_DAG -- the batches on the dependency graph,
  // with 4-tile coarse cells so many pieces run at once: exactly the batch
  // loop's routes, at 1 and at 4 threads.
  long long ovB = 0, ovD1 = 0, ovD4 = 0;
  auto bl = refreshRoutes(gr, 0, ovB, 4), d1 = refreshRoutes(gr, 0, ovD1, 4, true, 1), d4 = refreshRoutes(gr, 0, ovD4, 4, true, 4);
  check(same(bl, d1) && ovB == ovD1, "pattern stage on the dependency graph, 1 thread: the batch loop's routes");
  check(same(bl, d4) && ovB == ovD4, "pattern stage on the dependency graph, 4 threads: the batch loop's routes");
}

/// A random pattern grid: costs up to 2^20, some at kCostMax.
template <class Rnd> gpu::PatternGrid randomPatternGrid(Rnd &rnd) {
  gpu::PatternGrid pg;
  pg.nx = 2 + rnd(60);
  pg.ny = 2 + rnd(60);
  pg.h.resize(static_cast<size_t>(pg.nx - 1) * pg.ny);
  pg.v.resize(static_cast<size_t>(pg.nx) * (pg.ny - 1));
  for (auto &c : pg.h) {
    c = rnd(50) == 0 ? gpu::kCostMax : rnd(1 << 20);
  }
  for (auto &c : pg.v) {
    c = rnd(50) == 0 ? gpu::kCostMax : rnd(1 << 20);
  }
  return pg;
}

/// A batch of 200 random pieces on a pattern grid.
template <class Rnd> gpu::PatternBatch randomPatternBatch(Rnd &rnd, const gpu::PatternGrid &pg) {
  gpu::PatternBatch pb;
  for (int i = 0; i < 200; ++i) {
    pb.x1.push_back(rnd(pg.nx));
    pb.y1.push_back(rnd(pg.ny));
    pb.x2.push_back(rnd(pg.nx));
    pb.y2.push_back(rnd(pg.ny));
  }
  return pb;
}

// pd36route: the local-sum CPU pattern backend returns exactly the
// reference backend's choices and costs, on random grids (costs up to 2^20
// and some at kCostMax) and random batches of straight, L and Z pieces.
inline void testLocalPatternBackendMatchesReference() {
  unsigned st = 777;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  bool same = true;
  size_t pieces = 0;
  for (int t = 0; t < 40 && same; ++t) {
    const gpu::PatternGrid pg = randomPatternGrid(rnd);
    const gpu::PatternBatch pb = randomPatternBatch(rnd, pg);
    gpu::CpuPatternBackend ref;
    gpu::CpuLocalPatternBackend loc;
    gpu::PatternResult a, b;
    ref.solve(pg, pb, a);
    loc.solve(pg, pb, b);
    same = a.best == b.best && a.cost == b.cost;
    pieces += pb.size();
  }
  check(same && pieces == 8000, "local pattern backend: the reference's choices and costs on 8000 random pieces");
}

// pd37route: the bitset batch coloring equals pd36route's first-fit scan,
// on 40000 random coarse boxes over 20 x 20 cells (enough to need more than
// 256 batches, so the bitsets grow), and on a few hand cases.
inline void testPatternColorBatchesMatchesFirstFit() {
  unsigned st = 31337;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  std::vector<PatternCellBox> bx;
  for (int i = 0; i < 40000; ++i) {
    int x = rnd(20), y = rnd(20);
    bx.push_back({x, y, std::min(19, x + rnd(6)), std::min(19, y + rnd(6))});
  }
  auto a = patternColorFirstFit(bx, 20, 20), b = patternColorBatches(bx, 20, 20);
  check(a.size() > 256, "pattern batch coloring fixture: more than 256 batches (" + std::to_string(a.size()) + ")");
  check(a == b, "pattern batch coloring: bitsets = first-fit scan");
  std::vector<PatternCellBox> hand = {{0, 0, 1, 1}, {1, 1, 2, 2}, {3, 3, 3, 3}, {0, 0, 0, 0}, {2, 2, 3, 3}};
  check(patternColorBatches(hand, 4, 4) == patternColorFirstFit(hand, 4, 4) &&
            patternColorBatches(hand, 4, 4) == std::vector<std::vector<int>>{{0, 2}, {1, 3}, {4}},
        "pattern batch coloring: hand case {0,2} {1,3} {4}");
}

/// A random net (number t): 1 to 6 pins of 1 to 3 access points.
template <class Rnd> g24::Net randomG24Net(Rnd &rnd, int t) {
  g24::Net n;
  n.name = "n" + std::to_string(t);
  int np = 1 + rnd(6);
  for (int k = 0; k < np; ++k) {
    std::vector<g24::Access> p;
    int na = 1 + rnd(3);
    for (int a = 0; a < na; ++a) {
      p.push_back({rnd(8), rnd(8), rnd(6)});
    }
    n.pins.push_back(p);
  }
  return n;
}

/// Random segments: straight wires and vias, some zero-length or bent; sometimes none.
template <class Rnd> std::vector<g24::Seg> randomG24Segs(Rnd &rnd) {
  std::vector<g24::Seg> segs;
  int ns = rnd(10) == 0 ? 0 : rnd(12);
  for (int k = 0; k < ns; ++k) {
    int x = rnd(8), y = rnd(8), z = rnd(6), kind = rnd(5);
    if (kind == 0) {
      segs.push_back({x, y, z, std::min(7, x + rnd(5)), y, z});
    } else if (kind == 1) {
      segs.push_back({x, y, z, x, std::min(7, y + rnd(5)), z});
    } else if (kind == 2) {
      segs.push_back({x, y, std::min(z, 4), x, y, std::min(5, z + 1 + rnd(3))});
    } else if (kind == 3) {
      segs.push_back({x, y, z, x, y, z}); // zero-length
    } else {
      segs.push_back({x, y, 1, std::min(7, x + 1), y, 2}); // not straight
    }
  }
  return segs;
}

// pd37route (Part 117): emitNetSolutionFast writes emitNetSolution's text
// and counts, on 3000 random nets: random pins (1-6, 1-3 access points),
// random straight wires and vias, some zero-length or bent pieces (dropped),
// some unrouted nets, pins left uncovered (fixed by a via).
inline void testEmitNetSolutionFastMatches() {
  g24::Resources r;
  r.nLayers = 6;
  unsigned st = 2024;
  auto rnd = [&](int n) {
    st = st * 1103515245u + 12345u;
    return static_cast<int>((st >> 8) % static_cast<unsigned>(n));
  };
  bool same = true;
  g24::SolutionReport ra, rb;
  for (int t = 0; t < 3000 && same; ++t) {
    const g24::Net n = randomG24Net(rnd, t);
    const std::vector<g24::Seg> segs = randomG24Segs(rnd);
    std::ostringstream oa;
    g24::emitNetSolution(r, n, segs, oa, ra);
    std::string ob;
    g24::emitNetSolutionFast(r, n, segs, ob, rb);
    same = oa.str() == ob;
  }
  same = same && ra.nets == rb.nets && ra.wires == rb.wires && ra.vias == rb.vias && ra.droppedZero == rb.droppedZero &&
         ra.pinFixes == rb.pinFixes && ra.unroutedNets == rb.unroutedNets;
  check(same && ra.pinFixes > 0 && ra.unroutedNets > 0 && ra.droppedZero > 0,
        "fast net emitter: emitNetSolution's text and counts on 3000 random nets");
}

/// Whether two resource files read the same, capacities bit for bit.
inline bool sameResources(const g24::Resources &ra, const g24::Resources &rb) {
  return ra.nLayers == rb.nLayers && ra.xSize == rb.xSize && ra.ySize == rb.ySize && ra.unitLength == rb.unitLength &&
         ra.unitVia == rb.unitVia && ra.overflowCost == rb.overflowCost && ra.xPitch == rb.xPitch && ra.yPitch == rb.yPitch &&
         ra.cap.size() == rb.cap.size() && std::memcmp(ra.cap.data(), rb.cap.data(), ra.cap.size() * sizeof(double)) == 0 &&
         std::equal(ra.layers.begin(), ra.layers.end(), rb.layers.begin(), rb.layers.end(), [](const auto &a, const auto &b) {
           return a.name == b.name && a.dir == b.dir && a.minLength == b.minLength;
         });
}

/// Whether two nets have the same name and the same access points, pin by pin.
inline bool sameG24Net(const g24::Net &a, const g24::Net &b) {
  auto samePin = [](const std::vector<g24::Access> &p, const std::vector<g24::Access> &q) {
    return std::equal(p.begin(), p.end(), q.begin(), q.end(),
                      [](const g24::Access &u, const g24::Access &v) { return u.x == v.x && u.y == v.y && u.z == v.z; });
  };
  return a.name == b.name && std::equal(a.pins.begin(), a.pins.end(), b.pins.begin(), b.pins.end(), samePin);
}

/// The fast .cap reader against the iostream reader, on a file with mixed whitespace and number spellings.
inline void checkFastCapReader() {
  const std::string cap = "pd37route_selftest_fast.cap";
  {
    std::ofstream c(cap);
    c << "3 4 3\r\n0.5\t4  5 1e1 +2.25\n1000 2000 1500\n3000 007\n"
         "Metal1 0 0\n1 2 3 4\n0 0 0 0\n9.5 .5 5. 2e-1\n"
         "Metal2   1\t100.0\r\n2 2 2 2\n1.25 1.5 1.75 2\n3 3 3 3\n"
         "Metal3 0 0.25\n6.15 9.78571 10 0\n1E2 0.001 12.5 -0\n7 7 7 7";
  }
  g24::Resources ra, rb;
  std::string ea, eb;
  std::ifstream ci(cap);
  bool okA = g24::readResources(ci, ra, ea);
  g24::FastText cf;
  bool okB = cf.open(cap) && g24::readResourcesFast(cf, rb, eb);
  check(okA && okB && sameResources(ra, rb), "fast .cap reader: the iostream reader's values, bit for bit (" + ea + eb + ")");
  std::remove(cap.c_str());
}

/// The fast .net reader against the iostream reader, net by net.
inline void checkFastNetReader() {
  const std::string net = "pd37route_selftest_fast.net";
  {
    std::ofstream n(net);
    n << "net_alpha\r\n(\n[(0, 1, 2), (1,2,2)]\n[( 0 ,3 ,1 ) ]  \n)\n"
         "b2\n(\n\t[(2, 0, 0), (+1, 1, 1), (0, 3, 2)]\r\n[(0,0,0)]\n)\n"
         "c3\n(\n[(1, 2, 1)]\n[(2, 3, 2), (1, 0, 0)]\n)";
  }
  std::ifstream ni(net);
  g24::NetStream sa(ni);
  g24::FastText nf;
  nf.open(net);
  g24::FastNetStream sb(nf);
  g24::Net na, nb;
  std::string ea, eb;
  bool sameNet = true;
  int count = 0;
  while (true) {
    bool a = sa.next(na, ea), b = sb.next(nb, eb);
    if (a != b) {
      sameNet = false;
      break;
    }
    if (!a) {
      break;
    }
    ++count;
    sameNet = sameNet && sameG24Net(na, nb);
  }
  check(sameNet && count == 3 && ea == eb, "fast .net reader: the same 3 nets, names and access points");
  std::remove(net.c_str());
}

// pd37route (Part 117): the fast readers give the iostream readers' values
// on a .cap and .net with mixed whitespace (tabs, CRLF, runs of blanks),
// decimals in several spellings, signed and padded integers, and a last
// line with no newline.
inline void testFastReadersMatchIostream() {
  checkFastCapReader();
  checkFastNetReader();
}

/// Spins for 2 ms of this thread's CPU time (Part 133: an elapsed-time spin can get less CPU than that on a loaded
/// machine, now that the net clock counts CPU time).
inline void spinTwoMs() {
  const double t = threadCpuSeconds();
  while (threadCpuSeconds() - t < 0.002) {
  }
}

/// Per-net time: a clock inside another on the same thread counts nothing; the outer one counts the whole span in its
/// own kind; a net outside the table and a null net are ignored; with the table off, clocks do nothing at all.
inline void testNetClockNesting(const std::vector<Net> &fake) {
  {
    NetClock off(&fake[0], kNtMaze);
    spinTwoMs();
  }
  const bool offOk = gNetTime.empty();
  gNetBase = fake.data();
  gNetTime.assign(fake.size(), std::array<float, 4>{0, 0, 0, 0});
  {
    NetClock outer(&fake[1], kNtLayer);
    spinTwoMs();
    {
      NetClock inner(&fake[2], kNtMaze);
      spinTwoMs();
    }
  }
  {
    NetClock none(nullptr, kNt3D);
    spinTwoMs();
  }
  addNetTime(&fake[0], kNtPattern, 0.5);
  const bool ok = gNetTime[1][kNtLayer] >= 0.004f && gNetTime[2][kNtMaze] == 0.0f &&
                  gNetTime[0][kNtPattern] == 0.5f && gNetTime[0][kNtMaze] == 0.0f && tNetClockDepth == 0;
  check(offOk, "per-net time: with the table off a clock records nothing");
  check(ok, "per-net time: the outer clock counts both spans in its kind, the nested one nothing; explicit shares add");
}

/// Per-net time is CPU time, not elapsed (Part 133): 50 ms asleep inside a clock records (nearly) nothing; the old
/// elapsed-time clock recorded 0.05 s.
inline void testNetClockAsleep(const std::vector<Net> &fake) {
  gNetTime.assign(fake.size(), std::array<float, 4>{0, 0, 0, 0});
  {
    NetClock nap(&fake[0], kNtMaze);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  check(gNetTime[0][kNtMaze] < 0.01f, "per-net time is thread CPU time: 50 ms asleep records under 10 ms");
}

/// Part 131: per-net time, on a table of its own; the run's table is put back afterwards.
inline void testNetClock() {
  const std::vector<Net> fake(3);
  const Net *savedBase = gNetBase;
  std::vector<std::array<float, 4>> saved;
  saved.swap(gNetTime);
  testNetClockNesting(fake);
  testNetClockAsleep(fake);
  gNetTime.swap(saved);
  gNetBase = savedBase;
}

// Part 127: concurrent work runs on the persistent pool. runOnThreads calls
// every index exactly once; a call made while the pool is busy (from one of
// its own tasks) runs inline rather than deadlocking; tryRun reports busy.
inline void testWorkerPoolReuse() {
  int saved = gThreads;
  gThreads = 4;
  std::vector<std::atomic<int>> hits(4);
  for (auto &h : hits) {
    h.store(0);
  }
  runOnThreads(4, [&](size_t t) { hits[t].fetch_add(1); });
  bool once = true;
  for (auto &h : hits) {
    once = once && h.load() == 1;
  }
  std::atomic<int> inner{0}, refused{0};
  workerPool().run(4, [&](size_t) {
    if (!workerPool().tryRun(2, [](size_t) {}, 1)) {
      refused.fetch_add(1);
    }
    workerPool().run(3, [&](size_t) { inner.fetch_add(1); }); // nested: inline
    runOnThreads(2, [&](size_t) { inner.fetch_add(1); });      // busy pool: fresh threads
  });
  std::atomic<int> after{0};
  runOnThreads(4, [&](size_t) { after.fetch_add(1); });
  gThreads = saved;
  check(once, "worker pool: runOnThreads(4) calls each of the 4 indices exactly once");
  check(refused.load() == 4 && inner.load() == 4 * (3 + 2) && after.load() == 4,
        "worker pool: busy pool refuses tryRun, nested calls run inline or on fresh threads, then it is free again");
}

// Part 125: the ISPD 2025 additions to the 2024 format (g24_io.h). The
// .cap's second line ends with the four PPA weights; a pin line starts
// with the pin's name and a timing value; a 2025 solution is in DEF units
// with layer names and one-layer vias. A 2024 file reads as before.
// testIspd25Format, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void testIspd25FormatPart1(T0 &body, T1 &c24, T2 &c25, T3 &cBad) {
  {
    std::ofstream(c24) << "3 4 3\n0.5 4 5 1e1 2.25\n" << body;
    std::ofstream(c25) << "3 4 3 \n0.5 4 5 1e1 2.25 -10 -100 300 0.0000003\n" << body;
    std::ofstream(cBad) << "3 4 3\n0.5 4 5 1e1 2.25 -10 -100\n" << body;
  }
}

/// A .cap file read by both readers.
struct CapReadTwice {
  g24::Resources a, b;             ///< the stream reader's resources (a) and the fast reader's (b)
  std::string ea, eb;              ///< their errors (ea, eb)
  bool okA = false, okB = false;   ///< whether each read it (ok)

  /// Reads the file.
  explicit CapReadTwice(const std::string &file) {
    std::ifstream in(file);
    okA = g24::readResources(in, a, ea);
    g24::FastText t;
    okB = t.open(file) && g24::readResourcesFast(t, b, eb);
  }
};

/// One net read by both readers, and the pins wanted.
struct NetReadTwice {
  g24::Net a, b;                       ///< the stream reader's net (a) and the fast reader's (b)
  std::vector<std::vector<int>> want;  ///< per pin: its access points wanted, layer, x and y of each
};

// testIspd25Format, part 2: the next statements of the test
inline void testIspd25FormatPart2(const CapReadTwice &r24, const CapReadTwice &r25, const CapReadTwice &rBad, bool sameCaps) {
  const g24::Resources &a24 = r24.a, &b24 = r24.b, &a25 = r25.a, &b25 = r25.b;
  check(sameCaps && !a24.ppa && !b24.ppa && a24.gcellDbu == 0,
        "2025 .cap: the same capacities as the 2024 file; the 2024 file has no weights");
  check(a25.ppa && b25.ppa && a25.ppaWeight[0] == -10 && a25.ppaWeight[1] == -100 && a25.ppaWeight[2] == 300 &&
            a25.ppaWeight[3] == 0.0000003 && b25.ppaWeight[3] == a25.ppaWeight[3] && a25.gcellDbu == 4200 &&
            b25.gcellDbu == 4200,
        "2025 .cap: the four PPA weights (both readers), GCells of 4200 units");
  check(!rBad.okA && !rBad.okB && rBad.ea.find("4 PPA weights") != std::string::npos && rBad.ea == rBad.eb,
        "2025 .cap: two extra values on the cost line rejected by both readers (" + rBad.ea + ")");
}

// testIspd25Format, part 3: the next statements of the test
template <class T0> void testIspd25FormatPart3(T0 &net) {
  std::ofstream(net) << "n_alpha\n( \nu1/Z, -2.91964e-10, [(0, 1, 2), (1,2,2)]\n"
                        "bus\\[3\\]/A, 7.26732e-10, [( 0 ,3 ,1 ) ]\n) \nb2\n(\n[(2, 0, 0), (1, 1, 1)]\n)\n";
}

// testIspd25Format, part 4: the next statements of the test
template <class T0, class T1> void testIspd25FormatPart4(T0 &net, T1 &nf) {
  nf.open(net);
}

// testIspd25Format, part 5: the next statements of the test
template <class T0> void testIspd25FormatPart5(const NetReadTwice &first, const NetReadTwice &second, bool okNets, T0 &pinsAre) {
  const g24::Net &na = first.a, &nb = first.b, &ma = second.a, &mb = second.b;
  const std::vector<std::vector<int>> &alpha = first.want, &beta = second.want;
  check(okNets && na.name == "n_alpha" && nb.name == "n_alpha" && pinsAre(na, alpha) && pinsAre(nb, alpha) &&
            ma.name == "b2" && pinsAre(ma, beta) && pinsAre(mb, beta),
        "2025 .net: pin names and timing values skipped, access points as in 2024 (both readers; escaped brackets)");
  check(na.timing.size() == 2 && nb.timing == na.timing && na.timing[0] == -2.91964e-10f &&
            na.timing[1] == 7.26732e-10f && ma.timing.empty() && mb.timing.empty(),
        "2025 .net: each pin's timing value kept; a 2024 pin line gives none");
}

// testIspd25Format, part 6: the next statements of the test
template <class T0> void testIspd25FormatPart6(T0 &w) {
  w.name = "w";
  w.pins = {{{0, 0, 1}}, {{1, 0, 0}}};
}

// testIspd25Format, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart7(T0 &a25, T1 &w, T2 &segs, T3 &fr, T4 &fast) {
  g24::emitNetSolutionFast(a25, w, segs, fast, fr);
}

// testIspd25Format, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart8(T0 &a25, T1 &w, T2 &segs, T3 &sr, T4 &slow) {
  g24::emitNetSolution(a25, w, segs, slow, sr);
}

// testIspd25Format, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart9(T0 &fr, T1 &sr, T2 &fast, T3 &slow, T4 &want) {
  check(fast == want && slow.str() == want && fr.wires == 1 && fr.vias == 2 && sr.vias == 2 && fr.layer0Wires == 0,
        "2025 solution: GCell centres in DEF units, layer names, the via split into one-layer steps (both writers)");
}

// testIspd25Format, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void testIspd25FormatPart10(T0 &a24, T1 &w, T2 &segs, T3 &f24, T4 &r24rep) {
  g24::emitNetSolutionFast(a24, w, segs, f24, r24rep);
  check(f24 == "w\n(\n0 0 1 2 0 1\n1 0 0 1 0 2\n)\n", "2024 solution text unchanged (GCell indices, one via line)");
}

// testIspd25Format, part 11: the next statements of the test
template <class T0, class T1> void testIspd25FormatPart11(const std::vector<std::string> &files, T0 &a25, T1 &w) {
  std::string l0;
  g24::SolutionReport l0rep;
  g24::emitNetSolutionFast(a25, w, {{0, 0, 0, 1, 0, 0}, {0, 0, 0, 0, 0, 1}, {1, 0, 0, 1, 0, 1}}, l0, l0rep);
  check(l0rep.layer0Wires == 1, "2025 solution: a wire on the bottom layer is counted (the evaluator rejects it)");
  for (const std::string &f : files) {
    std::remove(f.c_str());
  }
}

/// Whether a net's pins are the wanted access points, each written as layer, x, y.
inline bool pinsAre(const g24::Net &n, const std::vector<std::vector<int>> &want) {
  if (n.pins.size() != want.size()) {
    return false;
  }
  for (size_t p = 0; p < want.size(); ++p) {
    if (n.pins[p].size() * 3 != want[p].size()) {
      return false;
    }
    for (size_t q = 0; q < n.pins[p].size(); ++q) {
      if (n.pins[p][q].z != want[p][3 * q] || n.pins[p][q].x != want[p][3 * q + 1] ||
          n.pins[p][q].y != want[p][3 * q + 2]) {
        return false;
      }
    }
  }
  return true;
}

/// Both net readers on the 2025 file: names, access points and timing values.
inline void checkNetReaders25(const std::string &net) {
  std::ifstream ni(net);
  g24::NetStream sa(ni);
  g24::FastText nf;
  testIspd25FormatPart4(net, nf);
  g24::FastNetStream sb(nf);
  NetReadTwice first{{}, {}, {{0, 1, 2, 1, 2, 2}, {0, 3, 1}}}, second{{}, {}, {{2, 0, 0, 1, 1, 1}}};
  std::string ea, eb;
  bool okNets = sa.next(first.a, ea) && sb.next(first.b, eb) && sa.next(second.a, ea) && sb.next(second.b, eb);
  testIspd25FormatPart5(first, second, okNets, pinsAre);
}

inline void testIspd25Format() {
  const std::string body = "4200 4200 4200\n4200 4200\n"
                           "Metal1 0 0\n1 2 3 4\n0 0 0 0\n9.5 .5 5. 2e-1\n"
                           "Metal2 1 100\n2 2 2 2\n1.25 1.5 1.75 2\n3 3 3 3\n"
                           "Metal3 0 0.25\n6.15 9.78571 10 0\n1E2 0.001 12.5 -0\n7 7 7 7\n";
  const std::string c24 = "pd39route_selftest_24.cap", c25 = "pd39route_selftest_25.cap", cBad = "pd39route_selftest_bad.cap";
  testIspd25FormatPart1(body, c24, c25, cBad);
  CapReadTwice r24(c24), r25(c25), rBad(cBad);
  g24::Resources &a24 = r24.a, &b24 = r24.b, &a25 = r25.a, &b25 = r25.b;
  bool sameCaps = r24.okA && r24.okB && r25.okA && r25.okB && a24.cap == a25.cap && b24.cap == b25.cap &&
                  a25.cap == b25.cap && a24.overflowCost == a25.overflowCost && a25.xPitch == a24.xPitch;
  testIspd25FormatPart2(r24, r25, rBad, sameCaps);
  const std::string net = "pd39route_selftest_25.net";
  testIspd25FormatPart3(net);
  checkNetReaders25(net);
  g24::Net w;
  testIspd25FormatPart6(w);
  std::vector<g24::Seg> segs = {{0, 0, 1, 2, 0, 1}, {1, 0, 0, 1, 0, 2}};
  g24::SolutionReport fr, sr;
  std::string fast;
  testIspd25FormatPart7(a25, w, segs, fr, fast);
  std::ostringstream slow;
  testIspd25FormatPart8(a25, w, segs, sr, slow);
  const std::string want = "w\n(\n2100 2100 Metal2 10500 2100 Metal2\n6300 2100 Metal1 6300 2100 Metal2\n"
                           "6300 2100 Metal2 6300 2100 Metal3\n)\n";
  testIspd25FormatPart9(fr, sr, fast, slow, want);
  std::string f24;
  g24::SolutionReport r24rep;
  testIspd25FormatPart10(a24, w, segs, f24, r24rep);
  testIspd25FormatPart11({c24, c25, cBad, net}, a25, w);
}
