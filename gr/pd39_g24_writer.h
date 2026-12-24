// pd39_g24_writer.h -- the routed nets as an ISPD 2024 / 2025 solution file; split out of pd39_core21.h in Part 298 (2026-12-23),
// where it became one structure instead of functions passing its variables along. Included once, by pd39_core21.h, at the place
// the code used to stand; not a standalone header.

#pragma once

/// Writes the routed nets as an ISPD 2024 solution file.
/// pd35route (Part 111): written directly, net by net, from each routed
/// net's segments (tile coordinates) -- no text round trip -- with the
/// netlist streamed again from in.netPath when it is not in memory. The same
/// segments, in the same order, as the old text path (g24::convertSolution).
struct G24SolutionWriter {
  const G24Input &in;                              ///< the design's input: resources and, if in memory, its netlist
  const std::vector<RoutedNet> &nets;              ///< the routed nets
  std::ofstream out;                               ///< the output (out): the solution file
  size_t n = 0;                                    ///< the number of nets in the netlist (n)
  std::vector<int> routedOf = {};                  ///< each netlist net's index among the routed nets, or -1
  g24::SolutionReport rep = {};                    ///< the counts reported (rep)
  g24::FastText nf = {};                           ///< pd37route: the fast reader's netlist file (nf, Part 117)
  std::unique_ptr<g24::FastNetStream> ns = nullptr; ///< the netlist streamed (ns), or null when it is in memory
  std::string err = {};                            ///< the reader's error text (err)

  /// Matches the nets and opens the netlist, writes the file, and returns the counts.
  g24::SolutionReport write() {
    n = in.nets.empty() ? in.nNets : in.nets.size();
    matchNets();
    openNetlist();
    if (gThreads > 1) {
      writeChunks();
    } else {
      writeOneByOne();
    }
    out.flush();
    if (!out) {
      fail("solution writer: write failed (disk full?)");
    }
    return rep;
  }

  /// Finds each netlist net's routed net by its id.
  void matchNets() {
    routedOf.assign(n, -1);
    for (size_t k = 0; k < nets.size(); ++k) {
      long long id = nets[k].net->id;
      if (id < 0 || static_cast<size_t>(id) >= n || routedOf[static_cast<size_t>(id)] >= 0) {
        fail("solution writer: a routed net's id is out of range or repeated");
      }
      routedOf[static_cast<size_t>(id)] = static_cast<int>(k);
    }
  }

  /// Opens the netlist again if it is not in memory.
  void openNetlist() {
    if (!in.nets.empty()) {
      return;
    }
    if (!nf.open(in.netPath)) {
      fail("cannot open " + in.netPath);
    }
    ns = std::make_unique<g24::FastNetStream>(nf);
  }

  /// Reads the next net from the stream.
  void readNext(g24::Net &net) {
    if (!ns->next(net, err)) {
      fail("solution writer: the netlist ended early" + (err.empty() ? std::string() : ": " + err));
    }
  }

  /// Fills sg with netlist net i's route, each segment's lower corner first.
  void segmentsOf(size_t i, std::vector<g24::Seg> &sg) const {
    sg.clear();
    if (routedOf[i] < 0) {
      return;
    }
    for (const Seg &q : nets[static_cast<size_t>(routedOf[i])].segs) {
      sg.push_back({std::min(q.x1, q.x2), std::min(q.y1, q.y2), std::min(q.l1, q.l2), std::max(q.x1, q.x2),
                    std::max(q.y1, q.y2), std::max(q.l1, q.l2)});
    }
  }

  /// One net after another, on this thread.
  void writeOneByOne() {
    g24::Net streamed;
    std::vector<g24::Seg> segs;
    for (size_t i = 0; i < n; ++i) {
      if (ns) {
        readNext(streamed);
        if (in.align) {
          g24::chooseAccessPointsNet(streamed);
        }
      }
      segmentsOf(i, segs);
      g24::emitNetSolution(in.res, ns ? streamed : in.nets[i], segs, out, rep);
    }
  }

  /// pd37route: chunks of nets read in order; access-point choice and the
  /// text of each contiguous slice on the pool; slices written in order --
  /// the same text. Report counters are sums.
  void writeChunks() {
    const size_t kChunkNets = 65536;
    std::vector<g24::Net> chunk;
    for (size_t base = 0; base < n; base += kChunkNets) {
      const size_t m = std::min(kChunkNets, n - base);
      if (ns) {
        chunk.resize(m);
        for (g24::Net &net : chunk) {
          readNext(net);
        }
      }
      writeChunk(chunk, base, m);
    }
  }

  /// Writes the m nets from `base` on; `chunk` holds them when the netlist is streamed.
  void writeChunk(std::vector<g24::Net> &chunk, size_t base, size_t m) {
    const size_t slices = std::min<size_t>(static_cast<size_t>(gThreads) * 4, m);
    std::vector<std::string> text(slices);
    std::vector<g24::SolutionReport> reps(slices);
    workerPool().run(slices, [&](size_t c) {
      std::vector<g24::Seg> sg;
      for (size_t j = c * m / slices; j < (c + 1) * m / slices; ++j) {
        if (ns && in.align) {
          g24::chooseAccessPointsNet(chunk[j]);
        }
        segmentsOf(base + j, sg);
        g24::emitNetSolutionFast(in.res, ns ? chunk[j] : in.nets[base + j], sg, text[c], reps[c]);
      }
    });
    for (size_t c = 0; c < slices; ++c) {
      out << text[c];
      addCounts(reps[c]);
    }
  }

  /// Adds one slice's counts to the report.
  void addCounts(const g24::SolutionReport &r) {
    rep.nets += r.nets;
    rep.wires += r.wires;
    rep.vias += r.vias;
    rep.droppedZero += r.droppedZero;
    rep.pinFixes += r.pinFixes;
    rep.unroutedNets += r.unroutedNets;
  }
};

/// Writes the solution file at path; returns what was written.
inline g24::SolutionReport writeG24Solution(const std::string &path, const G24Input &in, const std::vector<RoutedNet> &nets) {
  std::ofstream out(path);
  if (!out) {
    fail("cannot write " + path);
  }
  return G24SolutionWriter{in, nets, std::move(out)}.write();
}
