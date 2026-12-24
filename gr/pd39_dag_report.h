// pd39_dag_report.h -- the trace's report on a dependency graph's run (DAG): its critical path, its longest tasks, and simulated
// schedules; split out of pd39_core11.h in Part 298 (2026-12-23). Included once, by pd39_dag_run.h; not a standalone header.

#pragma once

/// The report on a dependency graph's run (DAG).
struct DagReport {
  const DagRun &r;       ///< the run
  const int T;           ///< the number of threads (T)
  double cp = 0;         ///< the critical path's seconds (cp)
  size_t cpEnd = 0;      ///< the critical path's end, a position (cp end)

  /// Prints the whole report.
  void print() {
    std::cerr << "dependency graph: workers' task time " << r.sWork << " s, waiting " << r.sWait << " s (" << r.sSleeps
              << " sleeps); tasks from the queue " << r.sQueued << ", handed on directly " << r.sDirect << "\n";
    printPath(criticalPath());
    printLongest();
    std::cerr << "dependency graph: time-weighted critical path " << cp << " s (ends at position " << cpEnd << " of " << r.n
              << "); work / threads " << r.sWork / T << " s\n";
    printSchedules();
  }

  /// The time-weighted longest path (the critical one): no schedule on any number of threads beats it. Returns its tasks' times,
  /// longest first.
  std::vector<float> criticalPath() {
    std::vector<double> start(r.n, 0.0);
    std::vector<int64_t> from(r.n, -1); // Part 132: the path's previous position
    for (size_t k = 0; k < r.n; ++k) {
      const double fin = start[k] + r.taskTime[k];
      if (fin > cp) {
        cp = fin;
        cpEnd = k;
      }
      for (uint32_t e = r.plan.succStart[k]; e < r.plan.succStart[k + 1]; ++e) {
        if (fin > start[r.plan.succ[e]]) {
          start[r.plan.succ[e]] = fin;
          from[r.plan.succ[e]] = static_cast<int64_t>(k);
        }
      }
    }
    std::vector<float> onPath;
    for (int64_t k = static_cast<int64_t>(cpEnd); k >= 0 && r.n; k = from[static_cast<size_t>(k)]) {
      onPath.push_back(r.taskTime[static_cast<size_t>(k)]);
    }
    std::sort(onPath.begin(), onPath.end(), std::greater<float>());
    return onPath;
  }

  /// Prints the first five of the times.
  static void printFive(const std::vector<float> &times) {
    for (size_t j = 0; j < std::min<size_t>(5, times.size()); ++j) {
      std::cerr << " " << times[j];
    }
    std::cerr << " s\n";
  }

  /// Part 132: prints what the critical path is made of.
  static void printPath(const std::vector<float> &onPath) {
    std::cerr << "dependency graph: critical path " << onPath.size() << " positions; in tasks";
    const std::pair<float, const char *> bins[] = {{1e-3f, " >= 1 ms "}, {1e-2f, ", >= 10 ms "}, {1e-1f, ", >= 100 ms "}};
    for (const auto &[least, label] : bins) {
      double sum = 0;
      size_t count = 0;
      for (float t : onPath) {
        if (t >= least) {
          sum += t;
          ++count;
        }
      }
      std::cerr << label << sum << " s (" << count << ")";
    }
    std::cerr << "; longest";
    printFive(onPath);
  }

  /// Prints the longest tasks of all.
  void printLongest() const {
    std::vector<float> all(r.taskTime);
    std::sort(all.begin(), all.end(), std::greater<float>());
    double top = 0;
    for (size_t j = 0; j < std::min<size_t>(100, all.size()); ++j) {
      top += all[j];
    }
    std::cerr << "dependency graph: longest 100 tasks " << top << " s of " << r.sWork << " s; longest";
    printFive(all);
  }

  /// Prints the finish times of simulated schedules of the measured tasks.
  void printSchedules() const {
    CommutingDagPlan oracle;
    oracle.n = r.n;
    oracle.succStart = r.plan.succStart;
    oracle.succ = r.plan.succ;
    oracle.indeg = r.plan.indeg;
    setCriticalPathPriority(oracle, [&](size_t k) { return static_cast<double>(r.taskTime[k]); });
    std::cerr << "dependency graph: simulated schedule on " << T << " threads -- lowest position first "
              << simulateDagSchedule(r.plan, r.taskTime, T, DagReadyOrder{nullptr}) << " s";
    if (r.prio) {
      std::cerr << ", estimated critical path first " << simulateDagSchedule(r.plan, r.taskTime, T, DagReadyOrder{r.prio})
                << " s";
    }
    std::vector<double> busy;
    std::cerr << ", measured critical path first "
              << simulateDagSchedule(oracle, r.taskTime, T, DagReadyOrder{oracle.prio.data()}, &busy) << " s\n";
    std::cerr << "dependency graph: that schedule's time with 1.." << T << " workers busy:";
    for (size_t b = 1; b < busy.size(); ++b) {
      std::cerr << " " << busy[b];
    }
    std::cerr << " s\n";
    if (r.prio) {
      printCorrelation(oracle.prio);
    }
  }

  /// Prints the Pearson correlation of log bottom levels, estimated vs measured.
  void printCorrelation(const std::vector<float> &measured) const {
    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
    size_t m2 = 0;
    for (size_t k = 0; k < r.n; ++k) {
      if (r.prio[k] > 0 && measured[k] > 0) {
        const double x = std::log(r.prio[k]), y = std::log(measured[k]);
        sx += x;
        sy += y;
        sxx += x * x;
        syy += y * y;
        sxy += x * y;
        ++m2;
      }
    }
    const size_t count = std::max<size_t>(1, m2);
    const double cov = sxy - sx * sy / count, vx = sxx - sx * sx / count, vy = syy - sy * sy / count;
    std::cerr << "dependency graph: log bottom level, estimated vs measured: correlation "
              << (vx > 0 && vy > 0 ? cov / std::sqrt(vx * vy) : 0.0) << " over " << m2 << " positions\n";
  }
};
