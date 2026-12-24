// pd39_read_refine.h -- the readers of the refinement (Part 299): each parses the settings it names and
// reports a bad value through fail(), which the calling step() records. Included once, by pd39_run.h, before RouterRun; not a standalone header.
#pragma once

/// Reads the refinement's lateral shifts, k[,radius] (PD39ROUTE_REFINE_SHIFT).
inline void readRefineShift(RefineSettings &refine) {
  if (const char *v = settings::get("PD39ROUTE_REFINE_SHIFT"); v) { // Part 152: k[,radius]
    int k = -1, r = 2;
    char tail = 0;
    const int n = std::sscanf(v, "%d,%d%c", &k, &r, &tail);
    if (!(n == 1 || n == 2) || k < 0 || k > 1000 || r < 0 || r > 1000) {
      fail(std::string("PD39ROUTE_REFINE_SHIFT must be k[,radius] (0-1000 each; got '") + v + "')");
    }
    refine.shiftK = k;
    refine.shiftRadius = r;
  }
}

/// Reads the refinement's evictions, nets[,margin[,blockers[,passes]]] (PD39ROUTE_REFINE_EVICT).
inline void readRefineEvict(RefineSettings &refine) {
  if (const char *v = settings::get("PD39ROUTE_REFINE_EVICT"); v) { // Part 191: nets[,margin[,blockers[,passes]]]
    int n = -1, m = 10, b = 8, p = 3;
    char tail = 0;
    const int got = std::sscanf(v, "%d,%d,%d,%d%c", &n, &m, &b, &p, &tail);
    if (got < 1 || got > 4 || n < 0 || n > 10000000 || m < 0 || m > 10000 || b < 1 || b > 10000 || p < 1 ||
        p > 1000) {
      fail(std::string("PD39ROUTE_REFINE_EVICT must be nets[,margin[,blockers[,passes]]] (nets 0-1e7, margin "
                       "0-1e4, blockers 1-1e4, passes 1-1000; got '") + v + "')");
    }
    refine.evictNets = n;
    refine.evictMargin = m;
    refine.evictBlockers = b;
    refine.evictPasses = p;
  }
}

/// Reads the refinement's overflow above which every reroute is kept (PD39ROUTE_REFINE_KEEP_ABOVE).
inline void readRefineKeepAbove(RefineSettings &refine) {
  if (const char *v = settings::get("PD39ROUTE_REFINE_KEEP_ABOVE"); v) { // Part 213: N
    char *end = nullptr;
    const long long x = std::strtoll(v, &end, 10);
    if (!*v || *end || x < 0) {
      fail(std::string("PD39ROUTE_REFINE_KEEP_ABOVE must be an integer >= 0 (got '") + v + "')");
    }
    refine.keepAbove = x;
  }
}

/// Reads the refinement's stop after iterations without gain (PD39ROUTE_REFINE_STOP).
inline void readRefineStop(RefineSettings &refine) {
  if (const char *v = settings::get("PD39ROUTE_REFINE_STOP"); v) { // Part 168: W
    char *end = nullptr;
    const long x = std::strtol(v, &end, 10);
    if (!*v || *end || x < 0 || x > 1000000) {
      fail(std::string("PD39ROUTE_REFINE_STOP must be an integer >= 0 (got '") + v + "')");
    }
    refine.lowStop = static_cast<int>(x);
    if (x > 0) {
      std::cerr << "refinement: below PD12ROUTE_PLATEAU_MIN, stop after " << x
                << " iterations in a row without gain (PD39ROUTE_REFINE_STOP)\n";
    }
  }
}

/// Reads the refinement's annealing, T0,alpha (PD39ROUTE_REFINE_ANNEAL).
inline void readRefineAnneal(RefineSettings &refine) {
  if (const char *v = settings::get("PD39ROUTE_REFINE_ANNEAL"); v) { // Part 147: T0,alpha
    double t0 = -1, alpha = -1;
    char tail = 0;
    if (std::sscanf(v, "%lf,%lf%c", &t0, &alpha, &tail) != 2 || !(t0 >= 0) || !(alpha > 0 && alpha <= 1)) {
      fail(std::string("PD39ROUTE_REFINE_ANNEAL must be T0,alpha (T0 >= 0, 0 < alpha <= 1; got '") + v + "')");
    }
    refine.annealT0 = t0;
    refine.annealAlpha = alpha;
    if (t0 > 0 && refine.accept != AcceptMode::kRevert) {
      fail("PD39ROUTE_REFINE_ANNEAL needs PD4ROUTE_REFINE_ACCEPT=revert (it softens the revert rule)");
    }
    if (t0 > 0) {
      std::cerr << "refinement annealing: T0 " << t0 << ", x" << alpha << " per iteration\n";
    }
  }
}

/// Reads the refinement's settings.
inline void readRefine(RefineSettings &refine) {
  std::string err;
  if (!parseRefineSettings(settings::get("PD4ROUTE_REFINE"), settings::get("PD4ROUTE_REFINE_ITERS"),
                           settings::get("PD4ROUTE_REFINE_BOX_INIT"), settings::get("PD4ROUTE_REFINE_BOX_INC"),
                           settings::get("PD4ROUTE_REFINE_ACCEPT"), refine, err) ||
      !parseRefineOrder(settings::get("PD5ROUTE_REFINE_ORDER"), settings::get("PD5ROUTE_SEED"), refine, err)) {
    fail(err);
  }
  readRefineShift(refine);
  readRefineEvict(refine);
  readRefineKeepAbove(refine);
  readRefineStop(refine);
  readRefineAnneal(refine);
}
