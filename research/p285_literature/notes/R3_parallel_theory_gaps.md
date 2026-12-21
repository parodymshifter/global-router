# R3: gap-closing round for parallel schemes (W9, W7) and theory (W5)

Written 2026-12-20 13:30 EST. Nothing here was run. "Opened full text" means I converted the PDF with Ghostscript (`gs -sDEVICE=txtwrite`) or
read the raw file, and read the passages named; two-column text was interleaved, so I quote only sentences I could tie together, and I say
when a figure or table could not be read. Downloads are in `/Users/bobboyd/Code/GlobalRouterTemp/p285_r3/` (`par/`, `theory/`, `eth/`).
I did not read the GPT-6 or Gemini texts. The contests' "blind"/"hidden" designs were not held out from our router; any write-up must say so.
Our own records quoted below are from `HISTORY_COST_SWEEP.md` Parts 92, 99, 100, 116, 129, 163, 224, 230, 281 and CLAUDE.md "Parallelism plan"
(opened, local).

## Part A. Parallel schemes

### A1. What the sources say about waiting, idle and barrier time (the exact figures)

#### Takeaway
Only two outside sources give any figure at all for waiting: Gort and Anderson (FPT 2010) measure stall time with hardware counters but the
values are in plots I could not read as text, and report that pthread barriers made fine-grained routing "an order of magnitude" slower; Chan and
Schlag (FPGA 2000) give none. The only hard waiting numbers I have are our own (Part 129: workers waiting 462 s of about 1120 worker-seconds).
No source I opened reports a memory-bandwidth limit as a number; the one hardware finding is that speed-up depended on which cores share a cache.

#### Cited Findings
- Gort and Anderson, "Deterministic Multi-Core Parallel Routing for FPGAs," FPT 2010 (opened full text). Coarse-grained: signals are split among
  processes (MPI); each process sends a non-blocking update after each signal and issues a **blocking receive** only when a work counter says the
  other process's update has already been sent, so the receive points are identical run to run and the result is deterministic. Their goal in
  their words: "it is desirable to minimize processor stall time ... balancing the amount of work between VPR instances, and only issuing a
  blocking receive at points when it is likely that an update has already been sent." — [paper](https://janders.eecg.utoronto.ca/pdfs/fpt_2010_marcel.pdf)
- Same paper, load balance: four predictors of a signal's routing time were compared by "average stall time over all VPR instances as a percentage of the
  total time needed to route all signals," "measured using the hardware counters internal to an Intel Core 2 Quad." The best predictor was the number of
  routing-graph nodes visited for that signal in the previous iteration (better than fanout, bounding box); wall-clock time was lowest but excluded
  because it is non-deterministic. The percentages are in Figs. 4 and 5, which did not extract as numbers. — same paper
- Same paper, barriers: "using the pthread library barriers resulted in an order of magnitude slow down in routing time," so they wrote a busy-wait
  barrier ("threads 'spin' until they can proceed"). This is for the fine-grained scheme (parallel expansion inside one maze search), a much finer
  grain than our 64-net batches. — same paper
- Same paper, results: coarse-grained speed-ups "1.5x, 1.7x, 2.1x ... with 2, 3 and 4 processor cores"; fine-grained "1.2x with two threads; slow
  downs are observed with more than two threads" on the Core 2 Quad, which they attribute to cache layout: cores 0/1 and 2/3 share an L2, so with
  three or four threads "communication between some threads must happen through main memory ... eliminating the chance for speed-up." On a Core i5
  with a shared L3 the fine-grained scheme did better beyond two threads but "poor in comparison with ... coarse-grained." Wire segments within
  about 0.5% of serial (Table VI, geomean relative to serial 0.999-1.005). — same paper
- Same paper, endgame: "Near the end of negotiated congestion routing ... it becomes more important for VPR instances to have an up-to-date picture ...
  Without this, PathFinder may not converge." Rule: when shorts fall below 50 x N processes and decrease by less than 5% between iterations, drop one
  active process, down to one. — same paper
- Chan and Schlag, "New Parallelization and Convergence Results for NC: A Negotiation-Based FPGA Router," FPGA 2000 (opened full text). Parallel
  PathFinder, each processor owns a disjoint set of signals on a distributed-memory network of workstations: "it is possible that each processor would
  'see' the same cost landscape ... the two signals would oscillate between routing iterations, since each processor only knows where the other
  processor's signal was in the last iteration." Their remedy: "restrain its parallelism by collapsing to single mode when the number of shared
  resources is less than a certain value (typical value is 5)": one processor finishes the last few signals. Nets are sorted by fanout and dealt
  so each processor has about the same number of sinks. They ran each design 10 times because of non-determinism. Speed-up: "sat_r2 ... has the best
  speedup," "xor_neural's speedup saturates very early at about 2 processors," "speedup of 2.5 is attainable using 3 processors"; up to 5 processors
  on 167 MHz workstations (the extracted line is truncated). No waiting figure. — [paper](https://www.cecs.uci.edu/~papers/compendium94-03/papers/2000/fpga00/pdffiles/7_2.pdf)
- Multi-queue relaxed schedulers: Postnikova, Koval, Nadiradze et al., "Multi-Queues Can Be State-of-the-Art Priority Schedulers" (arXiv 2109.00657, opened
  full text, skimmed results). The cost they measure is "wasted work" (extra tasks relative to the sequential run), not idle time: "much of the performance
  improvement comes from significantly less wasted work, which is linked to ... rank guarantees." Delta-stepping SSSP on road graphs (USA 24M nodes,
  WEST 6M) on 256 hardware threads (two EPYC 7702) and 128 threads (four Xeon Gold 5218). They report that "Lower performance after 128 threads is
  explained by the fact that hyper-threads share their cache." A NUMA-aware variant minimizes out-of-socket accesses. Up to 3.4x from cache-locality
  optimizations over the classic Multi-Queue, up to 1.84x over OBIM/PMOD on the other tasks. No idle-time figure. — [arXiv](https://arxiv.org/pdf/2109.00657)
- Parallel multiplicative-weights solver: Ju, Yesil, Sun, Chekuri, Solomonik (arXiv 2307.03307, opened abstract and scaling section): synchronous
  (bulk) parallel MWU for graph LPs (matching, densest subgraph, vertex cover), OpenMP and MPI on Stampede2; "up to 5.2x speedup relative to MWU
  implemented with PETSc." It is not a routing or concurrent-flow solver and does not study stale or asynchronous weights. — [arXiv](https://arxiv.org/pdf/2307.03307)
- Our own measured waiting (Part 129, mempool_cluster_ranking layer assignment, 8 threads): task time 650.7 s, time-weighted critical path 95.5 s, run
  140.2 s, "workers waiting 462 s" (8 x 140.2 = 1121.6 worker-seconds, so about 41% waiting); a replay of the measured task times found only 1 worker busy for
  48.8 s; ordering the ready list by critical path gained under 1% ("the order is not where the time goes"). On mempool_group_rank the same stage ran
  work-bound: task time 110.5 s, waiting 2.1 s. — `HISTORY_COST_SWEEP.md` Part 129 (opened, local)
- Our own batched slow/region tiers (Part 163, newblue1, Instruments): busy threads 2.0 to 6.8-6.9; "useful cycles 34-36% to 30-32%, back-end (data) stalls
  23-27% to 34-36% (eight threads share the caches and memory bandwidth, each with its own usage replica)"; "about one thread idle at batch boundaries";
  total CPU +37%. Part 92c: ~202 CPU-minutes over 39 wall minutes (about 5.9 cores busy) against ~94 CPU-minutes one-threaded: the conflict rule's
  re-searches inflate work about 2x, and "small conflict passes leave most workers idle at each pass barrier." — Parts 163 and 92 (opened, local)
- Our thread-count record: Part 281 (mempool_cluster, same routes at 8/10/12/14 threads): wall means 575/521/506/539 s, CPU 2012-2207 s, peak 21.4-25.6 GB on a
  24 GB Mac; "not separated from the noise"; Part 224: the spread is paging, not threads. — Parts 224, 281 (opened, local)

#### Inferences
- Both outside "smooth" claims that carry numbers (Gort-Anderson's deterministic blocking-receive scheme; Chan-Schlag's single-mode collapse) restrict
  the serial step to the endgame and use a stated trigger (fewer than 5 shared resources; fewer than 50 x N shorts and under 5% progress). Our redo is serial
  at every batch boundary, from the first batch of a stage (Part 92: "redoes those one at a time on the main thread -- the cap on the speedup"). That
  difference is real, but pd25 (parallel redo passes) and pd27 (carry conflicts into the next batch) already removed most of it (2.44x, then 3.82x on newblue1).
- Gort-Anderson's cache finding matches our own ceiling note (data stalls rise from 23-27% to 34-36% at 8 threads; Part 163), but nobody measured bandwidth
  directly; our evidence is a stall share, theirs a speed-up that depended on cache sharing.

#### Gaps
- No waiting or idle time in seconds from any outside paper I opened. SPRoute 1.0/2.0 and ParaDRo (W9) also gave none.
- Gort-Anderson Figs. 4-5 (stall percentages) and Chan-Schlag Fig. 9 (speed-ups per design) are plots; numbers unread.

### A2. Items W9 and W7 could not open

#### Takeaway
Of the seven named items I opened two in full (Chan-Schlag; TritonRoute) and could not open five: Lin-Wong, GAMER, NCTU-GR 2.0, the Galois deterministic FPGA
router and Kos-Stojilovic. Each is blocked by a paywall or a human-verification page; every statement about them below is unverified abstract-level.

#### Cited Findings
- **Lin and Wong, "Superfast Full-Scale GPU-Accelerated Global Routing," ICCAD 2022** (DOI 10.1145/3508352.3549474): not opened. Search results confirm only
  the title and the abstract's statement that earlier GPU work covered limited stages with limited overall speedup. The ">13x over multithreaded CUGR" appears only in
  InstantGR's introduction (W7), not in anything I opened of Lin-Wong. **Unverified.** — [record](https://experts.illinois.edu/en/publications/superfast-full-scale-cpu-accelerated-global-routing/)
- **GAMER** (ICCAD 2021, TCAD 2023): not opened. The search tool's summary of the abstracts: the journal version splits the search into alternating horizontal and
  vertical sweeps, "accelerate a sweep operation from O(n2) to O(log2 n)," coarse/fine maze stages "19.85x and 2.59x," overall 2.7x inside CUGR "without
  quality degradation"; the conference version "16x" in the coarsened stage on ICCAD 2019. The numbers come from search-result text, **unverified**. — [HKBU record](https://scholars.hkbu.edu.hk/en/publications/gamer-gpu-accelerated-maze-routing-2/)
- **NCTU-GR 2.0** (TCAD 2013): Semantic Scholar lists it as closed access (openAccessPdf status CLOSED); only the abstract-level facts in W9 stand (2.71x and 3.12x on four
  cores, task-based, collision-aware). Not opened. — [Semantic Scholar record](https://api.semanticscholar.org/graph/v1/paper/search?query=NCTU-GR+2.0+multithreaded+collision-aware+global+routing&limit=3&fields=title,year,openAccessPdf)
- **Moctar, Stojilovic, Brisk, Galois-based deterministic FPGA router (FPL 2018)**: the EPFL open copy returned an HTML verification page to curl and HTTP 405
  to WebFetch; not opened. A search summary gives 3.67x deterministic vs 5.46x nondeterministic at 8 threads, but a second summary gives "1.84x and 3.67x" and
  "2.67x and 5.46x" for two variants, and the pairings disagree between summaries, so the figures stay as W9 recorded them (abstract-level, unreconciled). — [EPFL record](https://infoscience.epfl.ch/record/266882)
- **Kos, Stojilovic, Betz, "Parallel FPGA Routing with On-the-Fly Net Decomposition," FPT 2024**: not opened; search summary only: 2.14x and 2.38x at eight
  threads on intra-cluster Titan routing, 2.15x flat, "deterministic and serially equivalent." **Unverified.**
- **Deterministic Galois (Nguyen, Lenharth, Pingali, ASPLOS 2014)**: one search did not find a copy; not opened.
- **Parallel detailed routers.** TritonRoute, ICCAD 2018 (opened full text): "Our router works in parallel within each metal layer": each layer's route guides are split into
  unit-width panels routed in parallel (MILP per panel, OpenMP), layers in sequence; scalability sweep 2 to 16 threads on ispd18_test10 normalized to one thread: "both the
  runtime speedup and peak memory usage increase linearly as the number of threads increases" (the plot, Fig. 6, is not readable as text; no numbers in the prose); machine 2.6 GHz dual-CPU Xeon. —
  [paper](https://vlsicad.ucsd.edu/Publications/Conferences/363/c363.pdf). The TritonRoute journal version (opened) reports single-thread runs and lists "support of multi-threading" as ongoing work. —
  [paper](https://vlsicad.ucsd.edu/Publications/Journals/j133.pdf). Dr.CU's parallel scheme: not found. Sun et al., "A Multithreaded Initial Detailed Routing Algorithm Considering Global Routing
  Guides," ICCAD 2018: named in TritonRoute's reference list, not opened.
- **RapidWright parallel FPGA router (Zang et al., GLSVLSI 2024; arXiv 2407.00009, opened full text)**: recursive partitioning ternary tree, hybrid update of congestion coefficients; "2x speedup compared to the
  academic serial router RWRoute," 16 threads by default, 2.90 GHz CPU with 768 GB. The recursive-partitioning tree alone cut runtime 14%. No waiting figure. — [arXiv](https://arxiv.org/pdf/2407.00009)

#### Inferences
- The two measured parallel detailed-routing sources give no waiting figures, and TritonRoute's own tools do not isolate a memory limit; the "memory grows linearly with threads" statement
  matches our replica-per-worker memory cost (Part 163; Part 281 peak 21.4 to 25.8 GB for 8 to 14 threads).

#### Gaps
- Lin-Wong, GAMER, NCTU-GR 2.0, Moctar, Kos-Stojilovic, Deterministic Galois not read. If these matter, the user's university library or a DOI proxy would be needed; WebFetch and curl cannot pass them.

### A3. Asynchronous or stale-price solvers, delta-stepping with idle measures

#### Takeaway
I found no paper on asynchronous or stale-price multiplicative weights for routing, traffic engineering or concurrent flow. What exists is synchronous parallel MWU (Ju et al.) and the
Bonn group's remark that their resource-sharing algorithm can be parallelized "without loss of theoretical guarantees," with no scheme given in the slides I opened. The closest primary evidence
that stale state does not break a negotiation scheme is Chan-Schlag's single-mode endgame and Hogwild's sparsity condition (W9).

#### Cited Findings
- Vygen's slides ("Resource Sharing, Routing, Chip Design," opened full text): listed "Extensions for practical application: ... Parallelization (without loss of theoretical guarantees!)"; no description of the scheme, thread
  counts or speed-ups appear in the slides. — [slides](https://www.or.uni-bonn.de/home/vygen/files/rs-new.pdf)
- Search for asynchronous or stale-weight MWU returned only synchronous solvers (Luby-Nisan-type parallel positive LPs; Ju et al.; one TE survey). Teal (arXiv 2210.13763) and POP (arXiv 2110.11927) are decomposition or learning
  methods for traffic engineering; a primal-dual GPU multicommodity-flow solver (arXiv 2501.17996) was downloaded but not read beyond its title. Not a stale-price source. — [search result list](https://arxiv.org/pdf/2501.17996)
- Delta-stepping relaxed ordering costs "wasted work", measured as the work increase against sequential (SMQ paper above), not as idle time; W9 recorded the stepping paper's 96-core self-speedup 5.5 to 36.9.

#### Gaps
- No stale-price concurrent-flow result. The searches were two queries; "not found" means not found by those.

### A4. Compare with our own record, and the two named schedulers

#### Takeaway
SPRoute 2.0's scheduler would not remove our redo as such, because SPRoute 2.0 has no redo: it commits routes searched on batch-start state and relies on the next iteration plus smaller batches. That is closest to our
"fresh" rule, which cost newblue1 +53% overflow (Part 92e). Its spatial dealing could still lower our redo count if our batches are spatially clumped (unmeasured). InstantGR's segment-overlap batching targets
batches of nets whose candidate routes are known in advance (pattern DAGs), so it cannot reduce redo in the maze tiers; it could matter for our pattern stage on large 2024 designs.

#### Cited Findings
- SPRoute 2.0 mechanics (opened full text): each thread "reads the usage of the global graph and performs rip-up and reroute in its thread-local graph"; usage changes go to a buffer applied "after all nets of a batch finish";
  nets "make decisions based on the stale usages ... nets in the same batch can compete for the same routing resources repeatedly and result in livelock." Scheduler (Algorithm 1): iteration 1 filters out small nets
  (`n.bbox > bbox_thold`) and deals the rest `id % nbatch`; later, when total overflow exceeds a threshold, nets are sorted by overflow edge X (even iterations) or Y (odd) and dealt `sorted_rank % nbatch`, so nearby nets land in
  different batches; near convergence random order; "the batch size is reduced by half in each iteration" while `s >= 2 * nthreads`. There is no conflict check and no redo. — [paper](https://csl.yale.edu/~rajit/ps/ASPDAC_2022.pdf)
- SPRoute 2.0 evidence: "On 8 threads, the filter technique improves performance from 3.2X to 4.0X and sort further improves to 4.3X" (maze routing, five metal5 benchmarks, baseline the non-deterministic SPRoute 1.0 scheme; whether the axis is a 1-thread run is not
  stated in the text I read). Quality: "the difference between the quality scores of deterministic and non-deterministic maze routing is negligible (<0.1%)." The score is the ICCAD 2019 contest score (shorts, DRCs, wirelength), checked
  with Dr.CU and Innovus, not total overflow; 2.2 GHz Xeon Gold, 196 GB. — same paper
- InstantGR batch generation (opened full text): "horizontal-on-horizontal or vertical-on-vertical segment" overlap of each net's routing DAG decides conflicts instead of bounding boxes; on ISPD 2024's two largest designs batch counts 4748 and 26038 (R-tree on boxes) against 383 and 527
  (representative-point) and 515 and 554 (exact), at about 2% length cost for the representative-point variant (W7 and W9 read the same tables; I re-read the batch-generation section). — [paper](https://qqq1357962.github.io/pdf/instantgr.pdf)
- Our redo (Part 92, pd24route): batch 64 nets searched against the batch-start state on per-worker usage replicas, "committed in net order, a net whose new route crosses an edge changed by an earlier commit in the batch and now
  overflowing is rerouted live"; newblue1 slow tier "165417 redone vs 103230 committed; region 150511 vs 115638"; 2.0x at 8 threads. pd25 parallel passes: 2.44x. pd27 carry + "fresh" rule: 3.82x but overflow 54/48/48 (mean 50.0)
  against the one-thread 24/38/36 (32.7), "+53% overflow"; carry + the old "any" rule: 34, 2083 s (2.5x); Part 99 three cells: mean 39.3 (+20%, not significant, Mann-Whitney p ~ 0.3); Part 100a batch 32: mean 42.0 at ~2.6x.
  Part 116: for layer assignment and the 3D passes a per-net dependency graph replaced batch barriers because "a first version with batch barriers lost most of the parallelism to long nets holding each batch." — `HISTORY_COST_SWEEP.md` Parts 92, 99, 100, 116 (opened, local)
- Our "fresh" rule: "re-searches a net only if its new route crosses an edge that had room when it was searched and that an earlier commit in the pass filled -- a net that knowingly took an already-full edge is committed as searched" (Part 92). That is the
  SPRoute 2.0 commit rule, applied only to edges already full at search time.

#### Inferences (labelled; not measured)
- SPRoute 2.0 vs our redo cost: SPRoute 2.0's own quality claim (<0.1% score difference) does not carry to total overflow on newblue1, because our closest equivalent (commit as searched) measured +53% there. Only its **batch composition**
  (spatial dealing plus halving the batch toward 2 x threads) can lower our redo count, and only if our batches today are spatially coherent (net order within a batch not randomized). Whether pd39route's batches are, I did not check (**unverified**).
  A free pre-test: take the logged batch composition of one newblue1 slow-tier round, count pairs of nets in the same batch whose routes or boxes overlap, and recompute after the SPRoute dealing. If pairs fall under 5x, the redo count (1.6 re-searches per commit at pd24route, 0.45 at pd27 carry+fresh) cannot fall much.
  Part 100a also showed that halving batch 64 to 32 gained only a little speed ("slightly faster and no better on overflow"), so a halving schedule is not expected to be large either.
- InstantGR vs our redo cost: the maze tiers' candidate routes are not known before the search (a box-growing A* search can end anywhere in its box), so the segment test degenerates to the box test and cannot make a batch conflict-free
  there. In the pattern stage (Part 116's batch colouring is already by "per-cell bitsets"; whether those cells are the box or the candidate pieces: **unverified**), InstantGR's evidence is on ISPD 2024 and the pattern stage is about a third of mempool_cluster's wall time
  in Part 281 (167-211 s of 484-582 s). So it targets a different cost than our redo.
- Overall: neither scheme "reduces our redo" on its face. The redo cost is a property of nets searching the same congested edges on stale state; both published schemes accept or defer that cost rather than remove it. What does reduce it in our own record is carrying conflicts into the next batch (pd27), a deferral too.

#### Gaps
- Whether pd39route's current batched tiers still run Part 92's redo or pd27's carry, and the current redo-to-commit ratios, are not in what I read (**unverified**; I read Part 92 and the later threading Parts 99-100, 116, 163).

## Part B. Theory

### B1. The claimed October 2026 refutation of the exponential time hypothesis (primary sources)

#### Takeaway
Two preprints exist, both posted on GitHub: OpenAI (17 October 2026, revised 25 October) and Anthropic (26 October). Both give a deterministic algorithm that counts the satisfying assignments of a k-CNF in time 2^{O(n log log n / sqrt(log n))} (times polynomial factors), which is subexponential and so contradicts ETH.
Both are asymptotic only. Both are machine-checked in Lean in the form their repositories state, but neither is a refereed paper, and I found no independent human certification in anything I opened.

#### Cited Findings
- OpenAI, "The Exponential Time Hypothesis is False" (opened full text, read abstract, Theorem 1.1, corollaries and related work; proofs not checked). "Date: 17 October 2026, revised 25 October 2026." Theorem 1.1: for each fixed k >= 2 a deterministic algorithm counts #F "in (n+m)^{O_k(1)} 2^{O_k(n log log n / sqrt(log n))} bit operations and (n+m)^{O_k(1)} bits of space"; for m <= D n the time is "(n+m)^{O_{k,D}(1)} 2^{O_{k,D}(n / sqrt(log n))}." Also: "runtime bounds of the form 2^{o(n)} do not transfer under general polynomial-time reductions (2^{n^{o(1)}} would be needed for this), so our result does not imply that general NP problems admit subexponential time algorithms."
  Corollaries: counting independent sets, proper q-colourings and perfect matchings in 2^{o(v)}; a language in E^NP without circuits of size c n sqrt(log n) infinitely often. Paper is 64+ pages. — [paper](https://github.com/openai/math/blob/main/preprints/The-Exponential-Time-Hypothesis-is-False-October-25-2026/paper.pdf)
- OpenAI repository status statement (opened README): "This collection includes results at different stages of verification. Not all have accompanying Lean formalizations ... Some of the unformalized results could have issues." "The repository has ~42% top-line results formalized."
  Its Lean page for this result states the scope proved in Lean: a deterministic machine counts satisfying assignments of a canonically encoded k-CNF in time (L+1)^{O_k(1)} 2^{O_k(n (log log n)^2 / sqrt(log n))}, where L is the encoding length; "the October 25 manuscript gives the sharper time bound," i.e. the sharper bound in the paper is not the one Lean proves. — [README](https://github.com/openai/math), [Lean scope page](https://github.com/openai/math/blob/main/lean/docs/378.md)
- Anthropic, "A 2^{o(n)} Time Algorithm for 3-SAT," author "Claude (Anthropic)," dated 26 October 2026 (opened full text, read abstract, introduction, Theorem 1; proofs not checked). Theorem 1: a deterministic algorithm counts the satisfying assignments of a k-CNF in time "2^{O(min{k^2 n log log n / sqrt(log n), k m / sqrt(log m)})}." The paper says: "our result does not bear on the P vs NP question directly, nor does it yield any practical algorithms for NP-complete problems." Consequences listed: Independent Set, Clique, Vertex Cover, Dominating Set in 2^{delta n} for every delta > 0; "E^NP does not have Boolean circuits of linear size." — [paper](https://github.com/anthropics/formal-math/blob/main/eth/paper.pdf)
- Anthropic's README (opened): "The result is purely asymptotic and says nothing about solving formulas in practice." "The result was discovered by an internal research Claude model. ... the Lean 4 formalization ... was written by AI models." "Research artifact. Not maintained and not accepting contributions." It states what `lake build` plus `lake env lean scripts/PrintAxioms.lean` should print: `ethIsFalse` and `mainTheorem` depend only on `[propext, Classical.choice, Quot.sound]`, with a second check by Comparator and the independent `nanoda` kernel in CI; a link to Hexagon "to appear." I did **not** run the build or read CI results, so "Lean-checked" here is the README's statement.
  It also says: "no machine checks that this file says what the paper says" (the statement file `MainResults.lean`, which I read: it defines ETH as `0 < s 3`, the infimum of delta such that some deterministic Mathlib `FinTM2` machine decides 3-SAT within c * 2^{delta n} steps, and `ETHIsFalse := not ETH`, i.e. s_3 = 0). The README adds a note: from a condensed hint, a model "can rederive ... only that 3-SAT can be decided in time O(2^{delta n}) for every delta > 0, not the sharper bounds." — [README](https://github.com/anthropics/formal-math/blob/main/eth/README.md), [statement file](https://github.com/anthropics/formal-math/blob/main/eth/MainResults.lean)
- Verification claims I did not verify: a single news blog says the original ETH authors called it "not certification" and that the bound beats brute force only above about 10^10,000 variables (W5, one source). I grepped both primary papers for "crossover", "brute", "practical", "galactic" and found only the statements quoted above, so the 10^10,000 figure is not in the primary text I extracted. Majdoddin (arXiv 2610.41622) and the MIT group (arXiv 2611.02650) are listed by W5 at abstract level. — [W5 notes](W5_optimization_theory.md)

#### Precisely what is proven (as stated in the primary papers; proofs not independently checked by me)
- For every fixed k, a deterministic algorithm counts the satisfying assignments of any k-CNF with n variables in time 2^{O(n log log n / sqrt(log n))} times a polynomial (OpenAI, Anthropic), so 3-SAT is in 2^{delta n} for every delta > 0 and ETH is false. Exact exponents differ in the first appearance of k (Anthropic k^2) and in the Lean-proved weaker log log factor on the OpenAI side.
- Not proven: P = NP (both papers say not); any bound polynomial in n; any practical speed-up; 2^{o(n)} algorithms for general NP problems (OpenAI says so explicitly).

#### Inferences
- Relevance to routing: none direct. Global routing's hardness is NP-hardness in the instance size (Vygen, W5); a SAT encoding of a routing instance has millions of variables, and the bound 2^{n/sqrt(log n)} is not smaller than 2^{n/5} until n is astronomically large (my arithmetic; the papers do not give constants). Do not expect a faster router from it.
- The status is "claimed, Lean-checked per its authors, not refereed" as of the files I opened (read 2026-12-20).

#### Gaps
- No independent certification, journal acceptance, or retraction found in anything I opened; I did not search for post-26-October commentary beyond the search results W5 already recorded.

### B2. Garg-Koenemann, Fleischer, Karakostas, Madry: what they prove and what that means for width

#### Takeaway
All four are about fractional multicommodity flow and packing; the iteration count is independent of the "width" after Garg-Koenemann, which removes the issue CLAUDE.md flags (mixing 1- and 6-track nets) for the fractional problem. The step and price rule is the one we use. None of the four gives a statement about integer overflow.

#### Cited Findings
- Garg and Koenemann, "Faster and Simpler Algorithms for Multicommodity Flow and other Fractional Packing Problems" (FOCS 1998 version, opened): earlier methods' running time "depends upon the maximum extent to which any constraint could be violated; this is referred to as the width of the problem"; their analysis lets them "argue that the contribution of a constraint to the running time of the procedure cannot exceed a certain bound which is independent of the width." Lengths are multiplied along the routed path by (1 + eps * flow / capacity); the result is scaled to be feasible. — [paper copy](https://lemon.elte.hu/trac/lemon/raw-attachment/wiki/AlkMod2017/garg97faster.pdf)
- Karakostas, "Faster approximation schemes for fractional multicommodity flow problems" (opened): "we can reduce [Garg-Koenemann and Fleischer] running time ... from O~(eps^-2 (m^2 + k m^2))" to O~(eps^-2 m^2) for an implicit representation. Fleischer's idea, quoted there: "approximate shortest paths ... avoid recalculations of shortest paths for commodities with a common source" and "making the greatest possible advance for every source (instead for every commodity)." — [paper](https://optimization-online.org/wp-content/uploads/2003/06/677.pdf)
- Madry (arXiv 1003.5907, opened abstract and introduction): combines Garg-Koenemann and Fleischer with dynamic graph algorithms; running times near the Omega(mn) flow-decomposition barrier; Fleischer's bound for maximum multicommodity flow is O~(m^2 eps^-2), "independent of the number of commodities." — [arXiv](https://arxiv.org/pdf/1003.5907)
- Fleischer 2000 (SIAM J. Discrete Math 13(4)): original not obtained; statements about it come from Karakostas and Madry above. — [DOI record](https://portal.mardi4nfdi.de/wiki/Publication:2706182) (search result, not opened)

#### Inferences
- Fractional theory is not the bottleneck on our hard residues (CLAUDE.md and Part 213: the fractional optimum on newblue7's hotspot is 54), and no one of these papers is about an integer rounding gap.

#### Gaps
- Fleischer's paper itself was not read.

### B3. Chan-Schlag on negotiated congestion (PathFinder) convergence

#### Takeaway
Chan and Schlag (FPGA 2000, opened full text) prove convergence only for a **graph** (bipartite matching) model of negotiation and give an explicit example where negotiation on a multi-sink (hypergraph) problem cycles forever though a solution exists. They found no such case in practice.

#### Cited Findings
- Model: signals X and routing resources Y; "A routing problem is modeled by a graph or hypergraph matching problem"; an edge is a route, a hyperedge a routing tree; a solution picks one edge per signal with no resource used twice. — [paper](https://www.cecs.uci.edu/~papers/compendium94-03/papers/2000/fpga00/pdffiles/7_2.pdf)
- Non-convergence: Figure 2 / Table 1 give a three-signal hypergraph problem on which NC never terminates; "the sequence of assignments repeats every 10 iterations since each signal's edge costs increase by the same amount." The conclusion says negotiation "will not always converge for hypergraphs." They add "In practice we do not expect nor have we encountered cases in which the interactions between the signals are as complicated as in Figure 2." — same paper
- Convergence results: Theorem 1: if the graph version with ReassignAll = FALSE (using SelectCheapest or SelectOpen) does not terminate, the bipartite graph has no matching, i.e. it terminates whenever a solution exists; Table 2 says three of the four parameter combinations converge (the table did not extract; one example, Fig. 5, shows a combination that never terminates though a solution exists, and the caption's wording on which setting is garbled in my extraction: **unverified which**). Fig. 6 shows that changing the order in which signals are examined can keep the algorithm from finding the solution. Guidelines: fixed order each iteration; second-order (history) costs may be updated immediately or at iteration end; "first-order congestion information must be updated within an iteration." — same paper
- I found no iteration bound in the text I extracted (a lecture slide summary had claimed O(|E|) reroutes; not found in the paper text I read, so unverified).
- The 2025 FCCM paper (Shrivastava et al.) is reported by W5 and a search summary as showing PathFinder failing on constrained instances where a solution exists; not opened by me. — [EPFL record](https://infoscience.epfl.ch/handle/20.500.14299/247877) (HTML only; PDF not downloaded)

#### Inferences
- The relevant case for us is the hypergraph one (Steiner trees), where the only published result is a failure example plus an empirical remark. Their requirement of a fixed signal order matches the way our reorderings portfolio varies order only between runs; our carry rule (conflicting nets to the front of the next batch) changes order within a run. No evidence that this matters (pd27 carry + "any" reached 34, in range).

#### Gaps
- No proof of PathFinder convergence for Steiner trees found. I did not read McMurchie-Ebeling beyond downloading it (not read).

### B4. Mueller-Radke-Vygen 2011 and practical results

#### Takeaway
I could not open the 2011 paper itself (Springer returns a login redirect). Jens Vygen's own slides on the same algorithm, which I opened in full, give practical results: 20-100 iterations suffice, few violations remain after rounding, and fractional lower bounds certify gaps of about 1-3%.

#### Cited Findings
- Algorithm: min-max resource sharing; customers = nets, resources = edge capacities (and power, yield, timing); block solver = a sigma-approximate Steiner-tree oracle under the current prices; multiplicative-weights phases; runtime "O((omega^-2 + log log|R|)(|C|+|R|) theta log|R|)" (theta the oracle time) for a sigma(1+omega)-approximate solution, claimed faster and more general than previous algorithms. Weak duality gives a certified lower bound lambda_lb at any price vector. — [Vygen slides](https://www.or.uni-bonn.de/home/vygen/files/rs-new.pdf)
- Practice, verbatim from the slides: "In practice, results are much better than theoretical performance guarantees. Usually 20-100 iterations suffice." "Only few constraints are violated (even after rounding); these are corrected easily by ripup-and-reroute." "Small integrality gap and approximate dual solution => infeasibility proof can be found for most infeasible instances." Extensions listed: "Most oracle calls not necessary; reuse previous result if still good enough," "Parallelization (without loss of theoretical guarantees!)," open problems "Warmstart with good prices?" and "Need binary search?" — same slides
- Near-optimality table (slides, chips of 594,084 to 7,039,094 nets): lambda_fract about 0.95 with lambda_lb 0.918-0.942, gap (fractional) 1.53-3.34% at the 0.5, 1.0 and 5.0 settings of the accuracy parameter, running times 0:00:28 to 1:18:54, and the 5.0 setting is roughly 3.7-4.5x faster than 0.5 (Rose 1:45 to 0:28, Camilla 51:09 to 11:23) at the cost of about 0.2-0.8 percentage points of gap (my reading of the table); the instance "Tomoko" had lambda_fract 1.63-1.67 with lambda_lb 1.37-1.45, i.e. a certified infeasible instance. Final rounded congestion 1.0 on four of five chips. — same slides
- Overall result (slides): BonnRoute against an industrial router on a 14 nm testbed, "both routers with 20 threads": total time 9:18:14 vs 3:55:32 (-57.81%), wires -10.3%, vias -22.6%, scenic nets -93.9% to -98.9%, errors -61.1%; BonnRoute followed by an industrial cleanup tool. Quality numbers are for the whole detailed routing flow, not global routing alone. — same slides
- Rotter's thesis (Bonn 2017, opened, grep): the global router parallel runs used "16 threads on a machine with a 2.20GHz Intel Xeon E5-2699"; no scheme for parallel resource sharing beyond the machine description. W5's link to this PDF as "Muller's thesis" is wrong: it is Rotter's thesis on timing-constrained global routing. — [thesis](https://bonndoc.ulb.uni-bonn.de/xmlui/bitstream/20.500.11811/7208/1/4782.pdf)

#### Inferences
- The certified-gap output is the transferable practice: a run states how far its fractional value is from a computed lower bound and stops there. Whether it helps total overflow (our metric) rather than max congestion is unknown.

#### Gaps
- Müller-Radke-Vygen's paper body, its parallelization method and its numbers on named instances were not read; the slides give no thread count for the parallelization.

## Coverage log

Queries run (WebSearch, 16): Lin-Wong GPU global routing; GAMER arXiv; Anthropic 2^o(n) 3-SAT README; Kos-Stojilovic partitioned FPGA router; github anthropics eth Lean; OpenAI "ETH is False" pdf; Mueller-Radke-Vygen pdf; Chan-Schlag PathFinder convergence (two phrasings); Garg-Koenemann pdf; Fleischer pdf; multi-queue relaxed priority; asynchronous parallel multiplicative weights; parallel detailed routing speed-up; traffic-engineering parallel solver; Deterministic Galois; Moctar deterministic FPGA router. Plus GitHub API listings of anthropics/formal-math and openai/math, Semantic Scholar API (rate-limited on most calls), curl downloads.

Opened and read (full text converted; passages named above): Chan-Schlag FPGA 2000; Gort-Anderson FPT 2010; SPRoute 2.0 (re-read scheduler and results); InstantGR (re-read batch section); TritonRoute ICCAD 2018 (parallel and scalability passages) and journal version (thread statements); RapidWright parallel router (arXiv 2407.00009); SMQ (arXiv 2109.00657, abstract, introduction, experiments); Ju et al. MWU (arXiv 2307.03307, abstract and scaling); OpenAI ETH paper and README, Lean scope page; Anthropic ETH paper, README, `MainResults.lean`, top-level README; Vygen slides (rs-new.pdf, full text via gs); Garg-Koenemann (conference copy, intro); Karakostas, Madry (abstract and intro); Rotter thesis (grep for parallel/thread); our Parts 92, 99, 100, 116, 129, 163, 224, 230 (setup), 281, CLAUDE.md parallelism plan.

Downloaded but not read, or only first lines read: Engineering MultiQueues (arXiv 2504.11652), arXiv 2411.11277 (turned out to be "Massively Parallel Maximum Coverage Revisited," unrelated), arXiv 2501.17996 (GPU multicommodity flow), PathFinder (McMurchie-Ebeling, FPGA 1995) PDF, the stepping algorithms paper (W9 read it), the Princeton file `packing.pdf` (turned out to be Fleischer-Wayne generalized flow, not Garg-Koenemann; not used).

Could not reach (paywall, human verification, HTTP 405, or not found): Lin-Wong ICCAD 2022; GAMER (ICCAD 2021, TCAD 2023); NCTU-GR 2.0 (TCAD 2013; closed access); Moctar-Stojilovic-Brisk FPL 2018 (EPFL copy blocked); Kos-Stojilovic-Betz FPT 2024; Deterministic Galois (ASPLOS 2014); Mueller-Radke-Vygen 2011 body (Springer login redirect); Fleischer 2000 original; Shrivastava FCCM 2025 PDF (not downloaded); Sun et al. ICCAD 2018 and Dr.CU parallel scheme (not found). I did not use the unpaywall API (it asked for a personal email, which I did not supply).

Not covered: ISPD 2025 write-ups (W2); OpenROAD/FastRoute threading source; delta-stepping on GPUs; a search for post-26-October-2026 commentary on the ETH claim beyond W5's records; Garg-Koenemann's original MPI report PDF (the pure.mpg.de link returned HTML).

## Idea cards

Fields per brief 6B. Evidence includes whether full text was opened and whether the inputs were official.

### R3-1. Serialize only the endgame, with a stated trigger
- Source: Chan and Schlag, FPGA 2000 (opened; [link](https://www.cecs.uci.edu/~papers/compendium94-03/papers/2000/fpga00/pdffiles/7_2.pdf)); Gort and Anderson, FPT 2010 (opened; [link](https://janders.eecg.utoronto.ca/pdfs/fpt_2010_marcel.pdf)).
- Mechanism: run the parallel scheme (stale state, many workers) until few conflicts are left, then drop to fewer workers or one: Chan-Schlag collapse "when the number of shared resources is less than ... 5"; Gort-Anderson drop one active process when shorts are below 50 x N and fall under 5% per iteration. Both say the stale state otherwise oscillates and prevents convergence.
- Evidence: FPGA routing, not global routing; Xilinx XC4000 designs (Chan-Schlag, 5 processors, speed-up 2.5 at 3) and MCNC/Titan-style circuits on 4 cores (Gort-Anderson, 2.1x). No official global-routing inputs. Full text opened: yes.
- Stage touched: slow tier and region stage batching (threading Parts 92, 99, 163).
- Cheapest test: from the trace of one threaded newblue1 run, count per round the ratio of re-searches to commits and where the serial redo time goes; if the serial redo share is concentrated in late rounds the idea adds nothing; if it is spread from round 1, try a switch that uses the parallel pass while overflowed edges exceed a threshold and the serial rule only below it. Compare overflow over three reorderings against the 32.7 mean (one thread) and 39.3 (threaded candidate); the 5% bar is about 2 overflow units, below the noise (Part 99: p ~ 0.3 at three runs).
- Effort: small to medium. Confidence: low (our pd25/pd27 already moved redo to parallel passes and carry; the remaining gain is unknown).

### R3-2. Spatial dealing of nets into batches, halving toward 2 x threads (SPRoute 2.0)
- Source: He, Agarwal, Yang, Manohar, Pingali, ASPDAC 2022 (opened; [link](https://csl.yale.edu/~rajit/ps/ASPDAC_2022.pdf)).
- Mechanism: sort the overflowed nets by the x (or y, alternating by iteration) of the overflow edge and deal them round-robin to batches so near nets share no batch; shrink the batch each round while larger than 2 x threads; filter small nets in round 1.
- Evidence: maze stage 3.2x to 4.0x (filter) to 4.3x (sort) at 8 threads on ICCAD 2019 designs with the contest's shorts/DRC score, not overflow; quality difference to the non-deterministic baseline <0.1%. Unmodified official inputs: yes, under their own score; not ISPD 2008. Full text opened: yes.
- Stage touched: batch composition of the slow tier and region stage (Part 92 lineage).
- Cheapest test: offline first (no routing change): from logged batches of one slow-tier round on newblue1, count same-batch net pairs with overlapping boxes or routes under (a) our order and (b) the SPRoute dealing. If (b) is under 5x lower, stop. If higher, run the threaded standard with the dealing at three reorderings and compare redone per committed net and overflow against 32.7 (one thread) and 39.3 (candidate).
- Effort: small (batch builder) after the measurement. Confidence: low to medium: it targets our measured cap (redone/committed 1.6 at pd24route), but SPRoute commits stale routes without redo, which our "fresh" rule showed costs +53% overflow on newblue1, so the dealing must be paired with our redo, not replace it.

### R3-3. Segment-overlap batching for the pattern stage only (InstantGR) — scoped
- Source: Lin, Xiao, Liu, Young, ICCAD 2024 (opened; [link](https://qqq1357962.github.io/pdf/instantgr.pdf)); related cards W7-1 and W9-1.
- Mechanism: nets conflict only when same-layer, same-direction segments of their candidate-route DAGs overlap (bitsets), not when boxes overlap.
- Evidence: ISPD 2024 largest two designs, 4748 and 26038 box batches against 383 and 527 (representative-point) or 515 and 554 (exact); 2.01x over the contest first place for the whole router. Unmodified inputs: yes. Full text opened: yes.
- Stage touched: the pattern stage's batch colouring (Part 116: "the bitset coloring = the first-fit scan on 40000 random boxes"); not the maze tiers (candidate routes are not known before the search, so the test reduces to a box test).
- Cheapest test: in the pattern stage, print the batch count and mean nets per batch for mempool_cluster and one 2008 design under the existing box colouring; compute the count under the candidate-piece rule offline; if it falls by at least 5x and the pattern stage (167-211 s of a 484-582 s run, Part 281) is limited by batch count, build it.
- Effort: small for the count, medium for the batch change; routes would change (byte-identity lost). Confidence: low: our colouring may already be on exact cells, which I did not check (**unverified**).

### R3-4. Replace sleeping barriers with spin barriers where grain is fine
- Source: Gort and Anderson, FPT 2010 (opened). Claim: pthread barriers gave "an order of magnitude slow down" at fine grain; they used a busy-wait barrier.
- Evidence: FPGA fine-grained maze expansion on 4 cores; not our grain (batches of 64 nets). Full text opened: yes.
- Stage touched: any place pd39route's worker pool synchronizes at sub-millisecond grain (Part 127 "persistent worker pool"; barrier type not checked: **unverified**).
- Cheapest test: grep the worker pool for its barrier or condition-variable wait; measure wake-up latency per batch boundary on newblue1 from a trace (Part 129's waiting measure); do nothing unless wake-up cost exceeds a few percent of batch time.
- Effort: small to check. Confidence: low.

### R3-5. Certified dual gap as a stop signal (Bonn resource sharing)
- Source: Mueller, Radke, Vygen, Math. Prog. Comp. 2011 (body not opened) and Vygen's slides ([link](https://www.or.uni-bonn.de/home/vygen/files/rs-new.pdf), opened); extends W5-1.
- Mechanism: the multiplicative-weights loop yields a lower bound on optimal congestion at every price vector (weak duality); the run reports "% gap" and stops at an accuracy; with a small integrality gap the same bound proves infeasibility.
- Evidence: Bonn chips of 0.6 to 7.0 million nets: fractional gap 1.12 to 3.34% in 28 s to 79 min; official ISPD inputs: no. Full text of slides opened: yes; of the paper: no.
- Stage touched: diagnostics beside `cgbound`/`lpbound`; pricing loop stop rule.
- Cheapest test: at the end of the standard flow on newblue7 and bigblue4 compute the lower bound from the final prices (weak duality) and compare with Part 213's fractional optimum (54 on newblue7's hotspot) and Part 275's inconclusive bigblue4 bound; the number is the gap in overflow units. Success: a lower bound within 5% of Part 213's on one design with no new column generation.
- Effort: small to medium (a tool). Confidence: low to medium (matches work already done; main-effect unknown for total overflow).

### R3-6. Fixed net order inside each round for convergence guarantees
- Source: Chan and Schlag (opened). Fig. 6: changing the order in which signals are examined can stop convergence in the bipartite model; guideline "signals should be examined in a fixed order in each iteration."
- Mechanism: keep the sequence of net order identical across iterations within a run; vary it only between runs.
- Evidence: a small hand example in a model; the paper says three of four parameter combinations converge. No routing experiment. Full text opened: yes.
- Stage touched: the carry rule (conflicting nets move to the front of the next batch, Part 92c/d) and the reorderings portfolio.
- Cheapest test: none cheap; read the carry code to see whether net order within a round differs from the previous round's, and compare the run-to-run spread of threaded vs one-thread slow tiers. Part 99 found threaded +20% overflow (n.s.), so a fixed-order variant would have to beat 39.3 by 5% or more over several reorderings.
- Effort: medium. Confidence: low (an existence example for NC, not evidence about our pricing).

### R3-7. ETH refutation: no test
- Source: OpenAI and Anthropic preprints (both opened). Asymptotic, not practical (the papers say so). No router experiment follows. Confidence: none.

### Ranked summary within R3
1. R3-2 (measure batch overlap offline, then dealing; the only card that targets our measured redo ratio).
2. R3-5 (cheap diagnostic, matches existing bound work).
3. R3-1 (endgame-only serialization; most evidence for the *shape* of the rule, least that it changes our numbers).
4. R3-3 (pattern stage; check whether our colouring is already exact).
5. R3-4 and R3-6 (checks, not experiments).
