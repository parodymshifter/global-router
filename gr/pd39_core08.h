// pd39_core08.h -- part 8 of 22 of pd39route.cpp's routing code, split out of it in Part 286 (batch c8, 2026-12-21) so no file passes
// 750 source lines: included once, by pd39route.cpp, at the place its code used to stand, and not a standalone header -- it uses
// the code before it and is used by the code after it, all in one translation unit. Lines 7499-8332 of the file before the split
// (HISTORY_COST_SWEEP.md Part 286).

#pragma once

// forcedOverflowReport, part 4: the next statements of the test
template <class T0, class T1> void forcedOverflowReportPart4(T0 &path, T1 &f) {
  if (!path.empty()) {
    f = std::fopen(path.c_str(), "w");
    if (!f) {
      fail("PD39ROUTE_FORCED_REPORT: cannot write " + path);
    }
    std::fprintf(f, "# forced-overflow report (pd39route, Part 162): per hotspot, its tightest cut's crossing nets\n");
  }
}

/// The part of a row or column (n tiles) to search for cuts: a hotspot's lo..hi and two tiles around it, at most 48 around its worst tile.
inline std::pair<int, int> cutSearchSpan(int lo, int hi, int worst, int n) {
  int a = std::max(0, lo - 2), b = std::min(n - 1, hi + 2);
  if (b - a + 1 > 48) {
    a = std::clamp(worst - 24, 0, std::max(0, n - 48));
    b = std::min(n - 1, a + 47);
  }
  return {a, b};
}

/// Prints hotspot number k's line: its box, its forced overflow, its tightest cut (when there is one) and what the cut says.
inline void printHotspot(size_t k, const ForcedHotspot &h, long long forced, const cut::Rect *tight) {
  const double ratio = tight ? 100.0 * double(tight->demand) / double(std::max(1LL, tight->capacity)) : 0.0;
  const char *kind = forced > 0 ? "forced by pins inside -- placement must change"
                     : ratio >= 90 ? "pin-bound, nearly forced"
                                   : "through-traffic, not forced by any cut checked";
  std::cerr << "  hotspot " << k << ": x " << h.x0 << "-" << h.x1 << " y " << h.y0 << "-" << h.y1 << ", 2D overflow "
            << h.excess << "; certified forced >= " << forced;
  if (tight) {
    std::cerr << "; tightest cut x " << tight->x0 << "-" << tight->x1 << " y " << tight->y0 << "-" << tight->y1
              << ": " << tight->nets << " nets must cross, demand " << tight->demand << " / capacity "
              << tight->capacity << " = " << std::fixed << std::setprecision(1) << ratio << std::defaultfloat
              << std::setprecision(6) << "%";
  }
  std::cerr << " (" << kind << ")\n";
}

/// Whether a net crosses the cut: it has a pin inside the rectangle and a pin outside it.
inline bool crossesCut(const Net &n, const cut::Rect &r) {
  auto inside = [&](const Pin &p) { return p.x >= r.x0 && p.x <= r.x1 && p.y >= r.y0 && p.y <= r.y1; };
  return std::any_of(n.pins.begin(), n.pins.end(), inside) && !std::all_of(n.pins.begin(), n.pins.end(), inside);
}

/// Writes hotspot number k and the nets that must cross its tightest cut.
inline void writeCrossingNets(std::FILE *f, const Design &d, size_t k, const ForcedHotspot &h, long long forced, const cut::Rect &tight) {
  std::fprintf(f, "hotspot %zu x %d-%d y %d-%d overflow %lld forced %lld cut x %d-%d y %d-%d demand %lld capacity %lld\n",
               k, h.x0, h.x1, h.y0, h.y1, h.excess, forced, tight.x0, tight.x1, tight.y0, tight.y1, tight.demand, tight.capacity);
  for (const Net &n : d.nets) {
    if (n.pins.size() <= 1000 && crossesCut(n, tight)) {
      std::fprintf(f, "  %s\n", n.name.c_str());
    }
  }
}

/// forcedOverflowReport: checks the cuts around each of the largest hotspots and reports them; the cuts' packed rectangles go to packedAll.
inline void reportHotspots(const Design &d, int maxSide, int maxHotspots, const std::vector<ForcedHotspot> &hs,
                           std::vector<cut::Rect> &packedAll, std::FILE *f) {
  for (size_t k = 0; k < hs.size() && k < static_cast<size_t>(maxHotspots); ++k) {
    const ForcedHotspot &h = hs[k];
    const auto [bx0, bx1] = cutSearchSpan(h.x0, h.x1, h.wx, d.grid.nx);
    const auto [by0, by1] = cutSearchSpan(h.y0, h.y1, h.wy, d.grid.ny);
    const cut::Result r = cut::analyze(d, bx0, by0, bx1, by1, maxSide);
    packedAll.insert(packedAll.end(), r.packedSet.begin(), r.packedSet.end());
    const cut::Rect *tight = r.tightest.empty() ? nullptr : &r.tightest.front();
    printHotspot(k + 1, h, r.packed, tight);
    if (f && tight) {
      writeCrossingNets(f, d, k + 1, h, r.packed, *tight);
    }
  }
}

// forcedOverflowReport, part 6: the certified total: rectangles from every hotspot, greedily, boundaries disjoint
template <class T0, class T1, class T2> void forcedOverflowReportPart6(T0 &path, T1 &packedAll, T2 &f) {
  if (f && std::fclose(f) != 0) {
    fail("PD39ROUTE_FORCED_REPORT: write failed: " + path);
  }
  // the certified total: rectangles from every hotspot, greedily, boundaries disjoint
  std::sort(packedAll.begin(), packedAll.end(), [](const cut::Rect &a, const cut::Rect &b) { return a.bound > b.bound; });
}

/// The overflow the cuts' rectangles certify together: their bounds summed, taken in order, skipping one whose boundary shares an edge
/// with an earlier one's.
inline long long certifiedOverflow(const RoutingGrid &g, const std::vector<cut::Rect> &packedAll) {
  const size_t T = static_cast<size_t>(g.nx) * g.ny;
  std::vector<char> usedH(T, 0), usedV(T, 0);
  long long certified = 0;
  for (const cut::Rect &r : packedAll) {
    bool clash = false;
    cut::forBoundary(g, r, [&](bool hz, int x, int y) { clash = clash || (hz ? usedH : usedV)[static_cast<size_t>(y) * g.nx + x]; });
    if (clash) {
      continue;
    }
    cut::forBoundary(g, r, [&](bool hz, int x, int y) { (hz ? usedH : usedV)[static_cast<size_t>(y) * g.nx + x] = 1; });
    certified += r.bound;
  }
  return certified;
}

inline bool forcedOverflowReport(const Design &d, const std::vector<RoutedNet> &nets, int maxSide, int maxHotspots,
                          const std::string &path) {
  const RoutingGrid &g = d.grid;
  Usage u = usageFromCharges(g, nets);
  const size_t T = static_cast<size_t>(g.nx) * g.ny;
  std::vector<long long> tileExcess(T, 0);
  long long total = 0, nEdges = 0;
  forcedOverflowReportPart1(g, u, tileExcess, total, nEdges);
  if (total == 0) {
    return false;
  }
  std::vector<ForcedHotspot> hs = findHotspots(g, tileExcess);
  const auto t0 = std::chrono::steady_clock::now();
  forcedOverflowReportPart3(maxSide, maxHotspots, total, nEdges, hs);
  std::vector<cut::Rect> packedAll;
  std::FILE *f = nullptr;
  forcedOverflowReportPart4(path, f);
  reportHotspots(d, maxSide, maxHotspots, hs, packedAll, f);
  forcedOverflowReportPart6(path, packedAll, f);
  const long long certified = certifiedOverflow(g, packedAll);
  std::cerr << "forced-overflow report: at least " << certified << " of the 2D overflow " << total
            << " is forced for any router (cuts checked); "
            << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s"
            << (path.empty() ? "" : "; crossing nets written to " + path) << "\n";
  return true;
}

/// pd38route (test hook, Part 122): when non-null, the slow tier appends one
/// record per round -- its overflow, reroute counts and a hash of every net's
/// route at the round's end -- so a test can compare the slow tier's own
/// trajectory across thread counts and batch settings, whichever state the
/// run finally keeps. Null in every real run: no cost, no effect on routes.
struct SlowRoundRecord {
  long long overflow = 0; ///< overflow at the round's end
  int accepted = 0, rejected = 0; ///< reroutes accepted and rejected
  uint64_t routeHash = 0; ///< a hash of every net's route
  /// Whether two records are equal.
  bool operator==(const SlowRoundRecord &o) const {
    return overflow == o.overflow && accepted == o.accepted && rejected == o.rejected && routeHash == o.routeHash;
  }
  /// The != operator: whether two records differ.
  bool operator!=(const SlowRoundRecord &o) const { return !(*this == o); }
};
std::vector<SlowRoundRecord> *gSlowHistory = nullptr;

// FNV-1a over every net's segments, in net order.
template <class Nets> uint64_t routeHashOf(const Nets &nets) {
  uint64_t h = 1469598103934665603ULL;
  auto mix = [&](long long v) {
    for (int k = 0; k < 8; ++k) {
      h ^= static_cast<uint64_t>(v >> (8 * k)) & 0xffu;
      h *= 1099511628211ULL;
    }
  };
  for (const auto &rn : nets) {
    mix(static_cast<long long>(rn.segs.size()));
    for (const auto &sg : rn.segs) {
      mix(sg.x1);
      mix(sg.y1);
      mix(sg.l1);
      mix(sg.x2);
      mix(sg.y2);
      mix(sg.l2);
    }
  }
  return h;
}

/// What a routing run gives: the routed nets and how the rounds went.
struct RunReport {
  int slowReclaims = 0; ///< pd18route: reclaim passes run inside the slow tier
  std::vector<RoutedNet> nets; ///< the nets with their routes
  long long bestOverflow = std::numeric_limits<long long>::max(); ///< the best round's overflow
  int bestRound = -1; ///< the best round, or -1
  int roundsRun = 0; ///< rounds run
  int escalatedCount = 0; ///< count of nets escalated to the slow tier
  bool convergedToZero = false; ///< whether the run converged to zero overflow
  bool stalled = false; ///< whether it stalled: stopped without gain
  bool slowPlateaued = false; ///< Part 148: stopped by PD39ROUTE_SLOW_PLATEAU
  int slowCutRound = -1;      ///< Part 173: the round PD39ROUTE_SLOW_CUT started after (-1: it did not)
  int slowOverRound = -1;     ///< Part 186: the first slow round PD39ROUTE_SLOW_OVER priced (-1: none)
};

// nproute's post-convergence cleanup pass, unmodified: one supervised sweep
// per net under a far more relaxed threshold than normal routing uses,
// reverting on the spot (checked locally via overflowOverUnion, not by
// rescanning the whole grid) if a net's change made things worse. Runs
// before phase B's escalation decision -- a net only gets marked overflowed
// for escalation once the fast tier's best effort, cleanup included, still
// couldn't legalize it.
inline void relaxedCleanup(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                     double epsilon, RunReport &rep) {
  double relaxedThreshold = [] {
    const char *t = settings::get("VROUTE_CLEANUP_THRESHOLD");
    return t ? settings::realValue("VROUTE_CLEANUP_THRESHOLD", t) : 0.5;
  }();
  int passes = [] {
    const char *p = settings::get("VROUTE_CLEANUP_PASSES");
    return p ? settings::intValue("VROUTE_CLEANUP_PASSES", p) : 30;
  }();
  bool trace = settings::get("VROUTE_TRACE") != nullptr;
  long long before = rep.bestOverflow;

  for (int pass = 0; pass < passes; ++pass) {
    for (RoutedNet &rn : rep.nets) {
      if (rn.giant) {
        continue;
      }
      std::vector<ChargeRecord> oldCharges = rn.charges;
      std::vector<Seg> oldSegs = rn.segs;
      long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);

      routeNetFast(g, prices, usage, lp, epsilon, relaxedThreshold, rn);

      long long localAfter = overflowOverUnion(g, usage, oldCharges, rn.charges);
      if (localAfter > localBefore) {
        for (const ChargeRecord &c : rn.charges) {
          undoCharge(g, usage, c);
        }
        rn.charges = oldCharges;
        rn.segs = oldSegs;
        for (const ChargeRecord &c : rn.charges) {
          addCharge2D(g, usage, c);
        }
      }
    }
  }

  rep.bestOverflow = totalOverflow(g, usage);
  if (trace) {
    std::cerr << "cleanup pass: overflow " << before << " -> " << rep.bestOverflow << "\n";
  }
}

constexpr int kFastPatience = 20;
constexpr int kSlowPatience = 5;

// ---------------------------------------------------------------------------
// pd11route's own mechanism: the batched pattern-routing stage (roadmap step
// 1; GPU_BACKEND_PLAN.md phase A). Replaces phase A's 60 whole-net L/Z fast
// rounds and the cleanup pass when PD11ROUTE_PATTERN=1.
//
// Each non-giant net's topology edges (rn.mst over rn.pts) are its 2-pin
// pieces. A round routes a set of pieces in color batches: pieces whose
// bounding boxes are disjoint on a coarse grid (PD11ROUTE_PATTERN_CELL
// tiles per cell, default 8) share a batch and are solved together against
// one frozen, fixed-point cost snapshot -- so no two pieces of a batch can
// see each other's stale prices on a shared edge, and each batch is exactly
// one IPatternBackend::solve call (CPU reference here; Metal/CUDA when built
// with GR_PATTERN_SELECT). Per batch: take its pieces off the grid, snapshot
// the present-demand edge costs (quantizeCost of wireCost, at the typical
// per-net amount width 1 + spacing), solve, commit the chosen shapes. Round
// 0 routes every piece; later rounds reroute only pieces crossing an
// overflowed edge, with present-demand history advancing each round (as
// pd2route's rounds do). At the end each net's wiring is the union of its
// pieces' tile edges.
// ---------------------------------------------------------------------------

/// pd15route: wire vs pin-tile MST over the non-giant nets (the detour
/// trace). Wire counts the tile edges of a net's charge records.
struct DetourStats {
  long long wire = 0, mst = 0; ///< wire, and the minimum spanning trees' length (mst)
  long long excessHigh = 0; ///< excess carried by nets with wire > 1.5 * MST
  long long netsHigh = 0, nets = 0; ///< nets above that ratio (high), and nets in all
};

inline long long pinTileMst(const std::vector<Point> &pts) {
  std::vector<Point> p;
  for (const Point &q : pts) {
    if (std::none_of(p.begin(), p.end(), [&](const Point &r) { return r.x == q.x && r.y == q.y; })) {
      p.push_back(q);
    }
  }
  return primLength(p.size(), [&](size_t i, size_t j) { return std::abs(p[i].x - p[j].x) + std::abs(p[i].y - p[j].y); });
}

inline DetourStats detourStats(const std::vector<RoutedNet> &nets) {
  DetourStats st;
  for (const RoutedNet &rn : nets) {
    if (rn.giant || rn.pts.size() < 2) {
      continue;
    }
    long long w = 0;
    for (const ChargeRecord &c : rn.charges) {
      w += c.b - c.a;
    }
    long long m = pinTileMst(rn.pts);
    ++st.nets;
    st.wire += w;
    st.mst += m;
    if (2 * w > 3 * m) {
      ++st.netsHigh;
      st.excessHigh += w - m;
    }
  }
  return st;
}

inline bool detourTraceOn() {
  const char *v = settings::get("PD15ROUTE_DETOUR_TRACE");
  return v && std::string(v) == "1";
}

// pd35route (memory): PD35ROUTE_MEMTRACE=1 prints the process's memory
// footprint (the figure /usr/bin/time reports as "peak memory footprint",
// read live) and the heap bytes held by the routed nets at each stage
// boundary. Diagnostic only; no routing decision reads it.
inline bool memTraceOn() {
  static const bool on = [] {
    const char *v = settings::get("PD35ROUTE_MEMTRACE");
    return v && std::string(v) == "1";
  }();
  return on;
}
inline long long footprintBytes() {
#ifdef __APPLE__
  task_vm_info_data_t info;
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
    return static_cast<long long>(info.phys_footprint);
  }
#endif
  return -1;
}
// pd35route (memory, Part 113): hands memory just freed back to the OS.
// macOS's allocator otherwise keeps freed pages, still counted in the
// footprint -- after the fallback freed one 15 GB state and read another,
// mempool_cluster_ranking's footprint went 23.5 -> 30.7 GB. No routing
// decision depends on it.
inline void releaseFreedMemory() {
#ifdef __APPLE__
  malloc_zone_pressure_relief(nullptr, 0);
#endif
}

inline long long netsBytes(const std::vector<RoutedNet> &nets) {
  long long b = static_cast<long long>(nets.capacity() * sizeof(RoutedNet));
  for (const RoutedNet &rn : nets) {
    b += static_cast<long long>(rn.pts.capacity() * sizeof(Point) + rn.mst.capacity() * sizeof(std::pair<int, int>) +
                                rn.segs.capacity() * sizeof(Seg) + rn.charges.capacity() * sizeof(ChargeRecord));
  }
  return b;
}
inline void memTrace(const char *stage, const std::vector<RoutedNet> *nets = nullptr) {
  if (!memTraceOn()) {
    return;
  }
  std::cerr << "mem after " << stage << ": footprint " << footprintBytes() / (1 << 20) << " MB";
  if (nets) {
    std::cerr << ", routed nets " << netsBytes(*nets) / (1 << 20) << " MB (" << nets->size() << ")";
  }
  std::cerr << "\n";
}

/// pd36route: the stage report (HISTORY_COST_SWEEP.md Part 115). Every run
/// records, at each stage boundary, the stage's wall time, the footprint,
/// its objective -- 2D overflow for the 2D stages, the router's own score
/// (ISPD 2024) or real wire overflow (2008) for the 3D ones -- the wire and
/// via totals of the nets' segments, and a line of work counts; main prints
/// the table at the end. Measuring is excluded from the stage times.
/// Diagnostics only: nothing routes differently.
struct StageRow {
  std::string name; ///< the stage's name
  double secs = 0; ///< its wall time in seconds (secs)
  long long footprintMB = -1; ///< the memory footprint after it, in MB
  long long overflow2D = -1; ///< the 2D overflow after it, or -1
  long long wire = -1, vias = -1; ///< wire and vias after it, or -1
  double objective = std::numeric_limits<double>::quiet_NaN(); ///< the objective after it (NaN: not measured)
  std::string work; ///< a note on the work it did
};
/// The stage log: one row per stage, printed as a table at the end.
struct StageLog {
  bool on = false; ///< whether the log is on
  std::string objectiveName = "score"; ///< the objective's name, for the heading
  std::chrono::steady_clock::time_point last; ///< when the last stage ended
  std::vector<StageRow> rows; ///< the rows, one per stage
  /// Begins the log.
  void begin(const std::string &objName) {
    on = true;
    objectiveName = objName;
    rows.clear();
    last = std::chrono::steady_clock::now();
    grprof::stageBegin(); // Part 126: Instruments marker (GR_SIGNPOSTS=1)
  }
  /// Marks the end of a stage: adds its row.
  void mark(const std::string &name, const std::vector<RoutedNet> *nets, long long overflow2D = -1,
            double objective = std::numeric_limits<double>::quiet_NaN(), const std::string &work = "") {
    if (!on) {
      return;
    }
    grprof::stageEnd(name.c_str()); // Part 126
    auto now = std::chrono::steady_clock::now();
    StageRow r;
    r.name = name;
    r.secs = std::chrono::duration<double>(now - last).count();
    r.footprintMB = footprintBytes() / (1 << 20);
    r.overflow2D = overflow2D;
    r.objective = objective;
    r.work = work;
    if (nets) {
      r.wire = 0;
      r.vias = 0;
      for (const RoutedNet &rn : *nets) {
        for (const Seg &sg : rn.segs) {
          if (sg.l1 != sg.l2) {
            r.vias += std::abs(sg.l2 - sg.l1);
          } else {
            r.wire += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
          }
        }
      }
    }
    rows.push_back(r);
    last = std::chrono::steady_clock::now();
    grprof::stageBegin(); // Part 126: the next stage's interval
  }
  /// Prints the table.
  void print(std::ostream &out) const {
    if (!on || rows.empty()) {
      return;
    }
    double total = 0;
    for (const StageRow &r : rows) {
      total += r.secs;
    }
    out << "stage report: stage | wall s | share | footprint MB | 2D overflow | wire | vias | " << objectiveName
        << " | change | work\n";
    double prev = std::numeric_limits<double>::quiet_NaN();
    char buf[512];
    for (const StageRow &r : rows) {
      std::string ov = r.overflow2D >= 0 ? std::to_string(r.overflow2D) : "-";
      std::string wi = r.wire >= 0 ? std::to_string(r.wire) : "-";
      std::string vi = r.vias >= 0 ? std::to_string(r.vias) : "-";
      std::string ob = "-", ch = "-";
      if (!std::isnan(r.objective)) {
        std::snprintf(buf, sizeof buf, "%.0f", r.objective);
        ob = buf;
        if (!std::isnan(prev)) {
          std::snprintf(buf, sizeof buf, "%+.0f (%+.3f%%)", r.objective - prev,
                        prev != 0 ? 100.0 * (r.objective - prev) / prev : 0.0);
          ch = buf;
        }
        prev = r.objective;
      }
      std::snprintf(buf, sizeof buf, "stage report: %s | %.1f | %.1f%% | %lld | %s | %s | %s | %s | %s | %s\n",
                    r.name.c_str(), r.secs, total > 0 ? 100.0 * r.secs / total : 0.0, r.footprintMB, ov.c_str(),
                    wi.c_str(), vi.c_str(), ob.c_str(), ch.c_str(), r.work.c_str());
      out << buf;
    }
    std::snprintf(buf, sizeof buf, "stage report: total | %.1f s\n", total);
    out << buf;
  }
};
StageLog gStages;

inline void detourTrace(const char *stage, const std::vector<RoutedNet> &nets) {
  memTrace(stage, &nets);
  if (!detourTraceOn()) {
    return;
  }
  DetourStats st = detourStats(nets);
  std::cerr << "detour after " << stage << ": wire " << st.wire << ", pin MST " << st.mst << ", excess "
            << (st.wire - st.mst) << " (" << (st.mst ? 100.0 * (st.wire - st.mst) / st.mst : 0.0) << "%); nets > 1.5x MST "
            << st.netsHigh << " of " << st.nets << " carry " << st.excessHigh << "\n";
}

// ---------------------------------------------------------------------------
// pd16route's own mechanism: the detour reclaim pass (see the header).
// ---------------------------------------------------------------------------

/// The detour reclaim's settings.
struct ReclaimSettings {
  bool enabled = false;   ///< enabled by PD16ROUTE_RECLAIM
  double ratio = 1.5;     ///< PD16ROUTE_RECLAIM_RATIO: wire > ratio * pin MST
  int minExcess = 4;      ///< PD16ROUTE_RECLAIM_MIN_EXCESS: and wire - MST >= this
  double mu = 8.0;        ///< PD16ROUTE_RECLAIM_MU: keep iff saved wire > mu * added overflow
  int margin = 16;        ///< PD16ROUTE_RECLAIM_MARGIN: MSMV box margin
  int passes = 1;         ///< PD16ROUTE_RECLAIM_PASSES
  int avoid = -1;         ///< pd17route: PD17ROUTE_RECLAIM_AVOID (-1 = off)
};

/// pd18route: the slow tier's reclaim (set once in main()).
struct SlowReclaim {
  bool atStop = false; ///< PD18ROUTE_RECLAIM_AT_STOP
  int every = 0;       ///< PD18ROUTE_RECLAIM_EVERY
  ReclaimSettings settings; ///< the reclaim's settings
};
SlowReclaim gSlowReclaim;

/// Part 148: the slow tier's plateau stop (PD39ROUTE_SLOW_PLATEAU=window,gain%,floor; window 0 = off): stop
/// once the best overflow has fallen by less than gain% (at least 1 unit) over the last `window` slow rounds
/// while it is still >= floor (plateauReached, as the region and refinement stages use). The slow tier returns
/// its best round either way, so where the best would not have moved again the routes are the same; where it
/// would have (Part 148: newblue3, bigblue3 0.95), the stop trades some of that for time -- a speed setting.
struct SlowPlateau {
  int window = 0; ///< the window, in rounds (0: off)
  double gain = 0; ///< the least gain over it, in percent
  long long floor = 0; ///< the floor: below this overflow the stop never acts
};
SlowPlateau gSlowPlateau;

/// Part 173: the slow tier's capacity cut (PD39ROUTE_SLOW_CUT=tracks,radius,below,every,full; tracks 0 = off). The
/// region stage's virtual capacity, moved up to the slow tier, whose late rounds are flat (bigblue4: 440 from round
/// 80 to round 135 of 150). Once a round ends at real 2D overflow <= below, every 2D edge within `radius` tiles of
/// the real overflow loses `tracks` tracks (virtualCap's floor applies); every > 0 rebuilds that zone around the
/// overflow of that round every `every` rounds, 0 keeps the first zone.
///   full 0: the cost only, as in the region stage. Only nets already overflowed move, so only they see it.
///   full 1: Usage's own capacities, so a full-but-legal edge in the zone counts as overflowed everywhere the slow
///     tier asks: its nets are ripped up (netOverflowed), its pieces rerouted, and its history grows.
/// Overflow is always judged against real capacity: the best round, the stop checks and the routes returned.
struct SlowCutSettings {
  int tracks = 0; ///< tracks taken off (0: off)
  int radius = 5; ///< the radius of the zone, in tiles
  long long below = 0; ///< start once a round's overflow is at most this (not below: never)
  int every = 0; ///< rebuild the zone every so many rounds (0: never)
  bool full = false; ///< full: cut the usage's own capacities, not only the cost
};
SlowCutSettings gSlowCut;

/// Part 186 (BEST_RESULTS_PLAN.md B1): the over-capacity cost (Part 179, overClampDemand) in the slow tier
/// (PD39ROUTE_SLOW_OVER=slack[,below]). The region stage alone took newblue3 41778 -> 33702 with it, but the slow
/// tier before it still priced over-full edges with cong^5's full gradient, and that is where newblue3's overflow
/// takes its shape. With slack >= 0 the slow tier's searches read demand capped at capacity + floor(slack x
/// capacity), from the first slow round that starts at or below `below` units of real 2D overflow (omitted: from
/// round 0) to the end of the tier. Only the cost changes: escalation, the best round and every stop are judged on
/// real demand, and the later stages build their own prices (the region stage's own over= is separate).
struct SlowOverSettings {
  double slack = -1; ///< slack; < 0: off
  long long below = LLONG_MAX; ///< act from the first round that starts at or below this overflow
};
SlowOverSettings gSlowOver;

/// The slow tier's capacity cut as it runs (see SlowCutSettings).
class SlowCut {
public:
  /// Whether the cut is on.
  bool on() const { return on_; }
  /// The round the cut started after.
  int startRound() const { return start_; }
  /// The edges in the zone.
  long long edges() const { return edges_; }
  /// A step at the round boundary: start the cut, or rebuild its zone, as the settings say. `overflow` is the real 2D overflow.
  void step(const RoutingGrid &g, Usage &u, Prices &pr, int round, long long overflow, bool trace) {
    if (gSlowCut.tracks <= 0) {
      return;
    }
    if (on_ ? (gSlowCut.every <= 0 || (round - start_) % gSlowCut.every != 0) : overflow > gSlowCut.below) {
      return;
    }
    if (!on_) {
      on_ = true;
      start_ = round;
      realH_ = u.capH;
      realV_ = u.capV;
      if (!gSlowCut.full) {
        pr.vredH = &redH_;
        pr.vredV = &redV_;
      }
    }
    u.capH = realH_;
    u.capV = realV_;
    const int reduction = gSlowCut.tracks * (1 + g.minSpacing[0]);
    edges_ = virtualCapZone(g, u, reduction, gSlowCut.radius, redH_, redV_);
    reapply(u);
    if (trace) {
      std::cerr << "slow tier capacity cut: after round " << round << ", real 2D overflow " << overflow << ", "
                << edges_ << " edges within " << gSlowCut.radius << " tiles of it " << reduction
                << " capacity units lower (" << gSlowCut.tracks << " tracks, "
                << (gSlowCut.full ? "full" : "price only") << ")\n";
    }
  }
  /// Reapplies the cut to a Usage rebuilt from the charges (real capacities).
  void reapply(Usage &u) const {
    if (!on_ || !gSlowCut.full) {
      return;
    }
    for (size_t i = 0; i < u.capH.size(); ++i) {
      u.capH[i] = virtualCap(realH_[i], redH_[i]);
    }
    for (size_t i = 0; i < u.capV.size(); ++i) {
      u.capV[i] = virtualCap(realV_[i], redV_[i]);
    }
  }
  /// The overflow against real capacity.
  long long realOverflow(const RoutingGrid &g, const Usage &u) const {
    if (!on_ || !gSlowCut.full) {
      return totalOverflow(g, u);
    }
    long long total = 0;
    for (size_t i = 0; i < u.h.size(); ++i) {
      total += std::max(0, u.h[i] - realH_[i]);
    }
    for (size_t i = 0; i < u.v.size(); ++i) {
      total += std::max(0, u.v[i] - realV_[i]);
    }
    return total;
  }

private:
  bool on_ = false;
  int start_ = -1;
  long long edges_ = 0;
  std::vector<int> realH_, realV_, redH_, redV_;
};

/// What the detour reclaim did (its report).
struct ReclaimReport {
  long long candidates = 0, kept = 0; ///< candidate nets, and reroutes kept
  long long avoided = 0; ///< pd17route: nets avoided: over the ratio skipped for being near overflow
  long long wireBefore = 0, wireAfter = 0, overflowBefore = 0, overflowAfter = 0; ///< wire and overflow, before and after
  double seconds = 0; ///< wall time in seconds
};

inline long long netWire(const RoutedNet &rn) {
  long long w = 0;
  for (const ChargeRecord &c : rn.charges) {
    w += c.b - c.a;
  }
  return w;
}

// reclaimDetours, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimDetoursPart1(T0 &nets, T1 &g, T2 &rep, T3 &usage) {
  rep.overflowBefore = totalOverflow(g, usage);
  for (const RoutedNet &rn : nets) {
    if (!rn.giant && rn.pts.size() >= 2) {
      rep.wireBefore += netWire(rn);
    }
  }
}

// reclaimDetours, part 2: the next statements of the test
template <class T0, class T1, class T2> void reclaimDetoursPart2(T0 &usage, T1 &prices, T2 &cs) {
  cs.model = CostModel::kPresentDemand;
  configureCostModel(prices, usage, cs);
}

// reclaimDetours, part 3: the next statements of the test
template <class T0, class T1> void reclaimDetoursPart3(T0 &nets, T1 &mst) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant && nets[i].pts.size() >= 2) {
      mst[i] = pinTileMst(nets[i].pts);
    }
  }
}

// reclaimDetours, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimDetoursPart4(T0 &rs, T1 &g, T2 &usage, T3 &nearOverflow) {
  if (rs.avoid >= 0) {
    nearOverflow.assign(static_cast<size_t>(g.nx) * g.ny, 0);
    auto markAround = [&](int x0, int y0, int x1, int y1) {
      for (int y = std::max(0, y0 - rs.avoid); y <= std::min(g.ny - 1, y1 + rs.avoid); ++y) {
        for (int x = std::max(0, x0 - rs.avoid); x <= std::min(g.nx - 1, x1 + rs.avoid); ++x) {
          nearOverflow[static_cast<size_t>(y) * g.nx + x] = 1;
        }
      }
    };
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x + 1 < g.nx; ++x) {
        size_t i = g.hIndex(x, y, 0);
        if (usage.h[i] > usage.capH[i]) {
          markAround(x, y, x + 1, y);
        }
      }
    }
    for (int y = 0; y + 1 < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        size_t i = g.vIndex(x, y, 0);
        if (usage.v[i] > usage.capV[i]) {
          markAround(x, y, x, y + 1);
        }
      }
    }
  }
}

// reclaimDetoursLambdaNearAnyOverflow: the body of the helper nearAnyOverflow of reclaimDetours.
template <class T0, class T1> auto reclaimDetoursLambdaNearAnyOverflow(T0 &g, T1 &nearOverflow, const RoutedNet &rn) {
  if (nearOverflow.empty()) {
    return false;
  }
  for (const ChargeRecord &c : rn.charges) {
    for (int k = c.a; k <= c.b; ++k) {
      int x = c.horizontal ? k : c.cross, y = c.horizontal ? c.cross : k;
      if (nearOverflow[static_cast<size_t>(y) * g.nx + x]) {
        return true;
      }
    }
  }
  return false;
}

/// The nets that detour enough to be worth another try, the largest excess first, as (excess, net); counts those left out for being
/// near overflow.
template <class NearAnyOverflow>
std::vector<std::pair<long long, size_t>> reclaimCandidates(const std::vector<RoutedNet> &nets, const ReclaimSettings &rs,
                                                            const std::vector<long long> &mst, const NearAnyOverflow &nearAnyOverflow,
                                                            ReclaimReport &rep) {
  std::vector<std::pair<long long, size_t>> cand;
  for (size_t i = 0; i < nets.size(); ++i) {
    const RoutedNet &rn = nets[i];
    if (rn.giant || rn.pts.size() < 2) {
      continue;
    }
    const long long w = netWire(rn);
    if (!(static_cast<double>(w) > rs.ratio * static_cast<double>(mst[i]) && w - mst[i] >= rs.minExcess)) {
      continue;
    }
    if (nearAnyOverflow(rn)) {
      ++rep.avoided;
    } else {
      cand.push_back({w - mst[i], i});
    }
  }
  std::sort(cand.begin(), cand.end(), [](const auto &a, const auto &b) {
    return a.first != b.first ? a.first > b.first : a.second < b.second;
  });
  return cand;
}

/// Reroutes one net; true when it saved wire and more than rs.mu per unit of overflow it added, else its old route is put back.
template <class LayerPlanT, class Region>
bool reclaimNet(const RoutingGrid &g, const ReclaimSettings &rs, Prices &prices, Usage &usage, LayerPlanT &lp, Region &region,
                RoutedNet &rn) {
  const std::vector<ChargeRecord> oldCharges = rn.charges;
  const std::vector<Seg> oldSegs = rn.segs;
  const long long wireBefore = netWire(rn);
  const long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
  const int oldMargin = rn.boxMargin;
  rn.boxMargin = rs.margin;
  routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, rn);
  rn.boxMargin = oldMargin;
  const long long saved = wireBefore - netWire(rn);
  const long long added = overflowOverUnion(g, usage, oldCharges, rn.charges) - localBefore;
  if (static_cast<double>(saved) > rs.mu * static_cast<double>(std::max(0LL, added)) && saved > 0) {
    return true;
  }
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.charges = oldCharges;
  rn.segs = oldSegs;
  for (const ChargeRecord &c : rn.charges) {
    addCharge2D(g, usage, c);
  }
  return false;
}

// reclaimDetours, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void reclaimDetoursPart6(T0 &nets, T1 &g, T2 &rep, T3 &stageStart, T4 &usage) {
  rep.overflowAfter = totalOverflow(g, usage);
  for (const RoutedNet &rn : nets) {
    if (!rn.giant && rn.pts.size() >= 2) {
      rep.wireAfter += netWire(rn);
    }
  }
  rep.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
}

inline ReclaimReport reclaimDetours(const Design &d, std::vector<RoutedNet> &nets, const ReclaimSettings &rs) {
  const RoutingGrid &g = d.grid;
  ReclaimReport rep;
  auto stageStart = std::chrono::steady_clock::now();
  Usage usage = usageFromCharges(g, nets);
  reclaimDetoursPart1(nets, g, rep, usage);
  Prices prices(g);
  CostSettings cs;
  reclaimDetoursPart2(usage, prices, cs);
  LayerPlan lp(g);
  SearchRegion region;
  std::vector<long long> mst(nets.size(), 0);
  reclaimDetoursPart3(nets, mst);
  std::vector<char> nearOverflow;
  reclaimDetoursPart4(rs, g, usage, nearOverflow);
  auto nearAnyOverflow = [&](const RoutedNet &rn) { return reclaimDetoursLambdaNearAnyOverflow(g, nearOverflow, rn); };
  for (int pass = 0; pass < rs.passes; ++pass) {
    const std::vector<std::pair<long long, size_t>> cand = reclaimCandidates(nets, rs, mst, nearAnyOverflow, rep);
    rep.candidates += static_cast<long long>(cand.size());
    for (const auto &c : cand) {
      rep.kept += reclaimNet(g, rs, prices, usage, lp, region, nets[c.second]) ? 1 : 0;
    }
  }
  reclaimDetoursPart6(nets, g, rep, stageStart, usage);
  return rep;
}

// PD16ROUTE_RECLAIM (0/1), _RATIO (> 1), _MIN_EXCESS (>= 0), _MU (>= 0),
// _MARGIN (>= 1), _PASSES (>= 1). Unset leaves a value as it is.
/// The reclaim settings as given, each a text or null.
struct ReclaimTexts {
  const char *on = nullptr;        ///< PD16ROUTE_RECLAIM: 1 turns the stage on
  const char *ratio = nullptr;     ///< PD16ROUTE_RECLAIM_RATIO
  const char *minExcess = nullptr; ///< PD16ROUTE_RECLAIM_MIN_EXCESS, the smallest (min) excess
  const char *mu = nullptr;        ///< PD16ROUTE_RECLAIM_MU
  const char *margin = nullptr;    ///< PD16ROUTE_RECLAIM_MARGIN
  const char *passes = nullptr;    ///< PD16ROUTE_RECLAIM_PASSES
};

/// Reads the number v, if given, into dst; it must be above lo (strict) or at least lo. False, with err, if it is not.
inline bool parseReclaimNumber(const char *v, const char *name, double lo, bool strict, double &dst, std::string &err) {
  if (!v) {
    return true;
  }
  char *end = nullptr;
  double x = std::strtod(v, &end);
  if (end == v || *end != '\0' || !std::isfinite(x) || (strict ? !(x > lo) : !(x >= lo))) {
    err = std::string(name) + " must be a number " + (strict ? "> " : ">= ") + std::to_string(lo) + " (got '" + v + "')";
    return false;
  }
  dst = x;
  return true;
}

inline bool parseReclaimSettings(const ReclaimTexts &text, ReclaimSettings &out, std::string &err) {
  ReclaimSettings r = out;
  if (text.on) {
    std::string v(text.on);
    if (v != "0" && v != "1") {
      err = "PD16ROUTE_RECLAIM must be 0 or 1 (got '" + v + "')";
      return false;
    }
    r.enabled = v == "1";
  }
  double rat = r.ratio, mx = r.minExcess, m = r.mu, mg = r.margin, ps = r.passes;
  if (!parseReclaimNumber(text.ratio, "PD16ROUTE_RECLAIM_RATIO", 1.0, true, rat, err) ||
      !parseReclaimNumber(text.minExcess, "PD16ROUTE_RECLAIM_MIN_EXCESS", 0.0, false, mx, err) ||
      !parseReclaimNumber(text.mu, "PD16ROUTE_RECLAIM_MU", 0.0, false, m, err) ||
      !parseReclaimNumber(text.margin, "PD16ROUTE_RECLAIM_MARGIN", 1.0, false, mg, err) ||
      !parseReclaimNumber(text.passes, "PD16ROUTE_RECLAIM_PASSES", 1.0, false, ps, err)) {
    return false;
  }
  r.ratio = rat;
  r.minExcess = static_cast<int>(mx);
  r.mu = m;
  r.margin = static_cast<int>(mg);
  r.passes = static_cast<int>(ps);
  out = r;
  return true;
}

// pd17route: PD17ROUTE_RECLAIM_AVOID, an integer >= -1 (-1 = off).
inline bool parseReclaimAvoid(const char *v, ReclaimSettings &out, std::string &err) {
  if (!v) {
    return true;
  }
  char *end = nullptr;
  long x = std::strtol(v, &end, 10);
  if (end == v || *end != '\0' || x < -1 || x > 100000) {
    err = std::string("PD17ROUTE_RECLAIM_AVOID must be an integer >= -1 (got '") + v + "')";
    return false;
  }
  out.avoid = static_cast<int>(x);
  return true;
}
