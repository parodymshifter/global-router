// pd39_p3d_dump.h -- PD39ROUTE_P3D_DUMP (Part 264, trace only): one net's 3D pattern problem and its answer as a file; split out of
// pd39_core19.h in Part 298 (2026-12-23), where it became a structure. Included once, by pd39_core19.h; not a standalone header.

#pragma once

/// The dump of one net's problem; written when it goes out of scope.
struct P3dNetDump {
  const Pattern3DNetScratch &sc;     ///< the net's problem and answer (scratch)
  bool on = false;                   ///< whether this net is dumped
  bool solved = false;               ///< whether the program was solved, so that there is something to write
  DumpClock::time_point t0 = gP3dDump.every > 0 ? DumpClock::now() : DumpClock::time_point(); ///< when the net began
  DumpClock::time_point t1 = {}, t2 = {}; ///< when the program began, and when it ended
  std::vector<int> off = {};         ///< per alternative: the offset of its rows, one per run and layer
  std::vector<double> rc = {}, vd = {}; ///< those rows: run costs (rc), and corners' via demand (vd)

  /// Writes the file, if the net's program was solved.
  ~P3dNetDump() {
    if (on && solved) {
      guardedFlush([this] { write(); }, "a 3D pattern dump file");
    }
  }

  /// Starts the dump: decides whether this net is dumped, and sizes its rows.
  void start() {
    on = gP3dDump.every > 0 && gP3dDump.seen.fetch_add(1, std::memory_order_relaxed) % gP3dDump.every == 0;
    if (!on) {
      return;
    }
    t1 = DumpClock::now();
    const int na = sc.nAlts();
    off.assign(na + 1, 0);
    for (int a = 0; a < na; ++a) {
      off[a + 1] = off[a] + sc.runsOf(a) * sc.L;
    }
    rc.assign(off[na], 0.0);
    vd.assign(off[na], 0.0);
  }

  /// Keeps the rows of alternative a.
  void keepAlt(int a) {
    if (on) {
      std::copy(sc.rc.begin(), sc.rc.end(), rc.begin() + off[a]);
      std::copy(sc.cornerVd.begin(), sc.cornerVd.end(), vd.begin() + off[a]);
    }
  }

  /// Notes the end of the program.
  void end() {
    if (on) {
      t2 = DumpClock::now();
      solved = true;
    }
  }

  /// Writes the whole file.
  void write() const {
    const DumpClock::time_point t3 = DumpClock::now();
    const long long k = gP3dDump.written.fetch_add(1, std::memory_order_relaxed);
    LaDumpFile out{std::ofstream(gP3dDump.prefix + "." + std::to_string(k) + ".bin", std::ios::binary)};
    for (int v : {0x31443350, sc.L, sc.K, static_cast<int>(sc.P), sc.nAlts(), p3d::mode2008() ? 1 : 0}) { // the first: "P3D1"
      out.i32(v);
    }
    out.f64(p3d::viaUnit());
    out.f64(sc.kInf);
    writeKeys(out);
    writePieces(out);
    for (const std::vector<double> *costs : {&rc, &vd}) {
      for (double v : *costs) {
        out.f64(v);
      }
    }
    writeAnswer(out);
    for (const DumpClock::duration d : {t1 - t0, t2 - t1, t3 - t2}) {
      const long long ns = static_cast<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
      out.f.write(reinterpret_cast<const char *>(&ns), sizeof ns);
    }
  }

  /// Writes the net's key nodes -- tile, pin layers (-1 without a pin), pieces below.
  void writeKeys(LaDumpFile &out) const {
    for (int k = 0; k < sc.K; ++k) {
      const int kn = sc.keyNode[k];
      out.i32(sc.xOf(sc.keys[k]));
      out.i32(sc.yOf(sc.keys[k]));
      out.i32(sc.isPin(kn) ? sc.pinLo[kn] : -1);
      out.i32(sc.isPin(kn) ? sc.pinHi[kn] : -1);
      out.i32(sc.pieceBegin[k]);
      out.i32(sc.pieceEnd[k]);
    }
  }

  /// Writes the pieces, their alternative routes and those routes' corners.
  void writePieces(LaDumpFile &out) const {
    for (size_t p = 0; p < sc.P; ++p) {
      out.i32(sc.pieceChild[p]);
      out.i32(sc.altBegin[p]);
    }
    out.i32(sc.altBegin[sc.P]);
    const int na = sc.nAlts();
    for (int a = 0; a <= na; ++a) {
      out.i32(sc.cornerBegin[a]);
    }
    for (int c = 0; c < sc.cornerBegin[na]; ++c) {
      out.i32(sc.corners[c].x);
      out.i32(sc.corners[c].y);
    }
  }

  /// Writes the key nodes' via-demand rows, then the answer -- the root's cost, and each piece's table by layer.
  void writeAnswer(LaDumpFile &out) const {
    const size_t rows = sc.P * sc.L;
    for (size_t q = 0; q < static_cast<size_t>(sc.K) * sc.L; ++q) {
      out.f64(sc.keyVd[q]);
    }
    out.f64(sc.nodeCost[static_cast<size_t>(sc.L)]);
    for (size_t q = 0; q < rows; ++q) {
      out.f64(sc.G[q]);
    }
    for (const std::vector<int> *choices : {&sc.gAlt, &sc.gLast}) {
      for (size_t q = 0; q < rows; ++q) {
        out.i32((*choices)[q]);
      }
    }
  }
};
