# W7: GPU routing speedups, ray-tracing / 3D-graphics ideas, Fourier / spectral analysis (2026-12-20)

Scope: brief questions 6, 7, 8. W9 covers waiting between parallel streams; only the overlap is noted. ISPD 2027 is out of scope.
Reading discipline: "opened" = the page or PDF text was fetched and read (PDFs: text extracted locally with Ghostscript and read; two-column text is interleaved, so I quote only numbers I could tie to a sentence). Everything else is unverified. I did not read or use the GPT-6 or Gemini texts.
Reminder for any write-up: the contests' "blind"/"hidden" designs were not held out from our router.

## Findings by key question

### Q8. How published GPU global routers reach their speedups, and could our router?

#### Takeaway
Published GPU routers get their gains from (a) many-net batches routed in one kernel launch, with batches built from exact route geometry rather than bounding boxes (InstantGR), (b) parallelism inside one net's dynamic program by DAG depth (InstantGR), and (c) a CPU-GPU task graph instead of hard batch barriers (FastGR). Every router I could verify is a CUGR-family pattern/DAG router measured on ICCAD 2019 or ISPD 2024-25 inputs, none on ISPD 2008. Our Part 230 result (kernel 5.4x faster, stage slower, because tree building and batching stay on CPU and lose threads) is consistent with what these papers had to design around.

#### Cited Findings
- FastGR (Liu, Yu et al., IEEE TCAD vol. 42 no. 7, 2023; DATE 2022 earlier): GPU L-shape and hybrid-shape pattern routing for a *batch of nets as one task*, plus a heterogeneous CPU-GPU task graph scheduler; maze routing for rip-up and reroute stays on CPU. Full text opened (TCAD PDF). — [FastGR TCAD PDF](https://www.cse.cuhk.edu.hk/~byu/papers/J86-TCAD2023-FastGR.pdf)
- FastGR numbers (TCAD text): 2.489x overall for FastGR-L "without any quality degradation" against CUGR; 9.324x on the pattern stage with zero-copy transfers; FastGR-H (hybrid shapes) 1.970x overall and 27.855% fewer shorts than FastGR-L; hybrid shapes cut nets sent to rip-up by 23.3%. Hardware: Xeon Gold 6226R plus one GeForce RTX 3090; benchmarks: 12 ICCAD 2019 designs (not ISPD 2008); quality measured by contest score and detailed-routing shorts. — same PDF
- FastGR's own runtime breakdown shows CUGR designs are either pattern-dominated or maze-dominated, so the GPU pattern gain depends on the design. Batches are built by bounding-box overlap (Algorithm 1) and treated as one task each; nets inside a batch go to different GPU blocks. — same PDF
- The DATE 2022 abstract version reports 2.426x overall and 10.877x pattern (seen only in a search summary, DATE paper PDF not opened); TCAD gives 2.489x and 9.324x, so quote the TCAD figures. — [DATE 2022 page](https://past.date-conference.com/proceedings-archive/2022/html/0440.html) (not opened; unverified numbers)
- InstantGR (Lin, Xiao, Liu, Young; ICCAD 2024; journal version IEEE TCAD vol. 45 no. 1, Jan 2026): DAG-based routing (L-shape DAG then rip-up with an augmented DAG), with (1) batch generation from the nets' exact routing graphs (horizontal/vertical segment sets, "representative point exhaustion", bitsets) instead of bounding boxes, and (2) *node-level parallelism*: nodes of a net's DAG at the same depth are processed together, so a batch's bottleneck is the deepest net, not the largest. Journal version adds a GPU batch generator (3x over its CPU version), a "flexible layer transition" step (edge precompute: one thread per layer pair per edge), 1.56x faster than the ICCAD version with 0.7% better quality. Full text opened for both versions. — [ICCAD PDF](https://qqq1357962.github.io/pdf/instantgr.pdf), [journal PDF](https://qqq1357962.github.io/pdf/instantgr2.0.pdf)
- InstantGR batch counts, ISPD 2024 benchmark 12 / 13: bounding-box R-tree 4748 / 26038 batches; exact-graph representative point exhaustion 383 / 527 batches; batch-generation time 1742 s -> 14 s on benchmark 12 and 36033 s -> 105 s on benchmark 13. Cost: the representative-point check allows about 2% overlap in length. — ICCAD PDF, Table 2
- InstantGR node-level parallelism: bottleneck net's node count averages 14.3x its depth; kernel time on average 10.7x faster than net-per-thread (ICCAD text: "10.73"). — ICCAD PDF Table 4; journal Table V
- InstantGR vs the ISPD 2024 contest first place, on the contest's 14 designs and official evaluator, binaries run on the authors' machine: score ratio 1.02 for first place against 1.00 (so InstantGR about 2% better), 2.01x faster (ICCAD version); journal states 2.16x faster and 1.6% better than the winner, and 0.3% better and 11% faster than HeLEM-GR, with 1.2% more overflow but 3.7% fewer vias than HeLEM-GR. Hardware stated as 8 CPU threads with either 4 NVIDIA A800 (ICCAD text) or 1 A800 (journal text); the two papers disagree, I did not resolve it. Self-reported, unmodified official ISPD 2024 inputs. — ICCAD PDF section 5; journal section VI
- GAP-LA (ISPD 2025 layer assignment on GPU, arXiv 2507.13375): tree DP level by level, two kernels (enumerate via pairs, select best), backtrace as GPU BFS; 16 s GPU vs 35 s CPU on average (2.18x), 2.6x on large cases; timing gains versus the contest top 3 (WNS +0.3 to +9.9%), at +3.8% to +15.5% congestion against 1st/2nd place. A800 + 32-core Xeon. Full text (HTML) opened. — [GAP-LA](https://arxiv.org/html/2507.13375v2)
- GANGR (UIC, arXiv 2511.17665, Nov 2025): a GAN replaces InstantGR's batch builder; claims up to 40% runtime reduction with 0.002% score change on ISPD 2024 designs, RTX 4090 + Ryzen 9 7950X 8 threads; benchmark 12 batches 383 -> 68; says batching is up to 17.2% of InstantGR's runtime. Per-design: benchmark 5 scored about 1.3% worse. Full text (HTML) opened; preprint, not peer-reviewed as far as I saw. — [GANGR](https://arxiv.org/html/2511.17665v1)
- GAMER (Lin, Liu, Young, Wong; IEEE TCAD vol. 42 no. 2, 2023): maze routing as a prefix sum/min problem on GPU. InstantGR's introduction says it "reformulates maze routing as a prefix sum/min problem" with significant speedup inside CUGR (opened, secondary statement). Search summaries report about 2.7x overall inside CUGR and 16x for the coarsened maze stage on ICCAD 2019; I could not open the paper (publisher pages returned 403). — [InstantGR intro](https://qqq1357962.github.io/pdf/instantgr.pdf); numbers [HKBU record](https://scholars.hkbu.edu.hk/en/publications/gamer-gpu-accelerated-maze-routing-2/) (search snippet only, **unverified**)
- Lin and Wong, "Superfast Full-Scale GPU-Accelerated Global Routing" (ICCAD 2022): InstantGR's introduction says more than 13x over multithreaded CUGR. Paper not opened. — [InstantGR intro](https://qqq1357962.github.io/pdf/instantgr.pdf) (13x is the InstantGR authors' statement; paper itself unopened, **unverified**)
- Our record: Part 230 (read in `HISTORY_COST_SWEEP.md`): Metal kernel 5.4x faster in isolation; outputs byte-identical; pattern stage slower (ariane133_68 0.6 s -> 7.3 s, adaptec1 4.1 s -> 77-96 s) because busy threads fell from 6.35 to 1.89 and 53% of the CPU time is `exactSteinerTree`, which no GPU path touches. The pattern stage is 4 s of a 645-668 s adaptec1 run. — local file, read

#### Inferences
- No verified GPU router in my set reports a maze or negotiated-congestion stage on ISPD 2008; every GPU speedup is on ICCAD 2019 / ISPD 2024-25 inputs and mostly on pattern stages. A GPU gain on our ISPD 2008 flow is therefore unproven by this literature, and our 2008 time is in the slow tier, which FastGR leaves on CPU.
- The one transferable mechanism that is not GPU-specific is InstantGR's batch construction from exact route geometry (383 vs 4748 batches). It targets how many nets run at once, which matters to any threaded stage with batch barriers, our included. Whether our batches (bounding-box coloured, per CLAUDE.md) are the limit on thread use in the slow tier is **unverified**; Part 230's Instruments showed busy threads, not batch counts.
- Node-level (depth) parallelism helps when one huge net dominates a batch; our giant nets (over 1000 pins) are skipped on 2008 but not on 2024-25.
- Min-plus products and bounded-hop Bellman-Ford (CLAUDE.md's GPU plan) did not appear in any paper I opened; GAMER's prefix sum/min is the closest, and I could not open it.

#### Gaps
- GAMER, Lin-Wong 2022 and the DATE 2022 FastGR paper not opened. The ISPD 2024 contest winners' own write-ups (and HeLEM-GR, DGR, CUGR2/EDGE papers) were not searched; W2 should cover them.
- No search specifically for min-plus / Bellman-Ford GPU routing, nor for GPU negotiated-congestion (FPGA PathFinder on GPU belongs to W8/W9).
- GPU memory and PCIe costs for ISPD 2008 sized designs not found.

### Q7. Routers using ray tracing, BVH or 3D-graphics ideas

#### Takeaway
I found no published global router that uses ray tracing or BVHs as a routing mechanism. The nearest older family is line-probe routing (Hightower, Mikami-Tabuchi), which casts straight probes from terminals and turns at obstacles; it is not shortest-path-safe and my searches found no GPU version. The only spatial-index lesson with measured routing evidence is InstantGR's R-tree vs segment-set overlap queries (above). Our Part 267 closed the escape-ray idea for ISPD 2008; nothing found reopens it.

#### Cited Findings
- Line-probe routers extend probes toward the target and change direction on hitting an obstacle; Hightower's and Mikami-Tabuchi's algorithms do not guarantee the shortest path; a gridless "mycelium-router" line-search that does guarantee it is mentioned. — [LibrEDA line-probe page](https://libreda.codeberg.page/book/pnr/line_probe_routing.html) (opened; a documentation page, not a paper)
- Searches for ray tracing / BVH / ray casting with routing returned only graphics-hardware patents, a TU Delft thesis on ray tracing for semiconductor *structure* simulation, and routing dissertations that do not use the terms. — queries listed in the Coverage log; result lists seen, the thesis and patents not opened (summary of what the result lists contained, **unverified** beyond titles)
- Spatial indexes in routing do matter in the measured case: InstantGR's table shows R-tree on bounding boxes at 1742 s vs 14 s for its segment-bitset checker on one design (above). — [InstantGR ICCAD PDF](https://qqq1357962.github.io/pdf/instantgr.pdf)
- Our own: Part 267 measured walls and ray stops on ISPD 2008 routes: overflow enrichment at walls at most 1.0; 130 of 130 (bigblue4) and 130 of 132 (newblue4) overflow within 2 tiles of the top 1% crowded pin tiles. — local file, read

#### Inferences
- A BVH is a *query accelerator*, so its only plausible use here is the batch overlap test (InstantGR got its win from changing the geometry, not from a better tree). No evidence for any new routing mechanism from graphics.
- GPU ray-tracing hardware (RT cores) as a routing accelerator: no source found; speculative and not applicable to Apple Metal for this purpose without evidence.

#### Gaps
- Searches were five short queries; a negative result is "not found by these queries", not proof that none exists. Not searched: PCB router literature using ray-based "shove" or visibility, automotive/robotics visibility-graph shortest paths (W8).

### Q6. Fourier / spectral mathematics for layouts and routes

#### Takeaway
Fourier methods are established in placement (FFT Poisson solve in ePlace; FFT is its cost bottleneck) but I found none applied to global-routing congestion or route difficulty; our own Part 139 spectrum diagnostic reached the same conclusion in its literature check and then measured it: no spectral measure helped on 2008 or 2024, one did on the 2025 set (permutation p = 0.012, 12 designs). Spectral graph (Laplacian) features appear only as inputs to learned models.

#### Cited Findings
- Acc-ePlace (Zhang and Sapatnekar, arXiv 2510.21547, Oct 2025): electrostatic placement treats cells as charges on a grid, takes an FFT, multiplies by a Green's function, and inverts; their split (coarse long-range FFT plus 4x4 local FFTs) gives 5.78x FFT speedup and 1.32x total runtime vs ePlace-MS, about 1.0% better wirelength, on ISPD 2005/2006 designs. Full text opened. — [Acc-ePlace](https://arxiv.org/html/2510.21547v1)
- ePlace / ePlace-MS (Lu et al., 2015): density as electrostatic potential via a spectral (FFT) Poisson solve, Nesterov optimization; ePlace-MS about 8% better wirelength than NTUplace3 (search summary only, **unverified**; PDFs not opened). — [ePlace PDF listed in search](https://cseweb.ucsd.edu/classes/fa23/cse248-a/papers/placement/ePlaceACM.pdf)
- Spectral graph features: one RL macro-placement preprint computes the netlist Laplacian's Fiedler value and spectral radius as state features. Opened (text extracted); it is a single-author arXiv preprint (2205.09289, Mathur) with no routing result in what I read. — [arXiv 2205.09289](https://arxiv.org/pdf/2205.09289)
- A BEOL-aware study reports congestion-map values alone give 33.6% classification error for routability in 45nm GS (search summary; not opened, **unverified**). — [UCSD c343](https://vlsicad.ucsd.edu/Publications/Conferences/343/c343.pdf)
- Wavelet/Fourier congestion detection appears for *network traffic* (patents and one arXiv paper on multilayer data networks), not chip routing. Result lists only; not opened. — [arXiv 2106.03002](https://arxiv.org/pdf/2106.03002) (title/summary seen, **unverified**)
- Our Part 139: spectrum of the pre-routing RUDY map; leave-one-out R^2 of existing measures vs adding each spectral measure, 2008 (no gain, p 0.31-1.00), 2024 (no gain), 2025 overflow per GCell 0.22 -> 0.78 (p 0.012). — local file, read

#### Inferences
- Part 139 already covers the "analysis" use. The untested direction is *using* the transform rather than reading it: an ePlace-style Poisson solve of the excess (overflow) map gives a smooth potential whose gradient points flow away from crowded regions. That is a candidate price field, not a diagnostic. No published routing use found (narrow search), so it is speculative.
- The only positive spectral result on our side (2025) rests on 12 designs and a best-of-ten permutation test; the brief's 5% bar would need a strategy choice made from it, which has not been tested.

#### Gaps
- Not searched: wavelet/multiresolution routing (multigrid-style coarse-to-fine global routers are W1 territory), lithography-hotspot DCT features (cited in our Part 139, not opened here), spectral clustering for partitioning in parallel routers (W9).
- ePlace originals not opened.

## Coverage log

Queries run (WebSearch, standard mode): "GPU global routing FastGR speedup"; "GPU-accelerated global router CUGR ISPD 2024 2025 contest"; "ray tracing BVH VLSI routing"; "spectral analysis routing congestion Fourier FFT routability prediction"; "InstantGR GPU global routing ISPD 2024 contest"; "GAMER GPU maze routing net batching global routing"; "Superfast full-scale GPU-accelerated global routing Lin Wong ICCAD 2022"; ray-casting/escape-routing query; "spectral graph Laplacian eigenvalue routability congestion placement netlist predict"; "wavelet OR Fourier frequency-domain congestion map routing hotspot"; "ePlace electrostatics-based placement FFT density Poisson arXiv"; Hightower/line-probe/ray query. About 13 tool calls for search and fetch, plus local file reads of the brief and Parts 139, 230, 267.

Opened and read in full text: FastGR TCAD 2023 PDF; InstantGR ICCAD 2024 PDF; InstantGR journal (TCAD 2026) PDF; GAP-LA arXiv HTML; GANGR arXiv HTML; Acc-ePlace arXiv HTML; Mathur macro-placement preprint (only the Fiedler passage read); LibrEDA line-probe page. For PDFs the numbers come from machine-extracted text with interleaved columns; table cells for the journal version's Tables III and IV were lost, so I cite only sentences.

Seen in results, not opened: FastGR DATE 2022 (webarchive blocked by a verification page; DATE page not fetched); FastGR IJCAI 2023 extended abstract (downloaded, not read); GAMER (HKBU and IEEE pages: 403); Lin-Wong ICCAD 2022; NVIDIA contest page; ISPD 2024 contest slides (`ispd.cc/slides/2024/protected/16_1_slides_final.pdf`); HeLEM-GR; CUGR/CUGR2/EDGE; ePlace and ePlace-MS PDFs; UCSD c343 routability paper; the network-congestion wavelet paper; TU Delft ray-tracing thesis.

Could not reach: cse.cuhk.edu.hk worked through curl only (WebFetch refused the domain); the CUHK web archive copy; HKBU scholars page (403).

Not covered: the contest winners' own papers (W2), GPU FPGA routing and delta-stepping (W9/W8), learning-based congestion prediction in depth (W6), any code reading of the GitHub repositories (InstantGR, cu-gr). No ISPD 2008 GPU routing result found anywhere in my sources.

## Idea cards

Fields: id; title, authors, venue, year, link; mechanism; evidence; stage touched; cheapest test; effort; confidence. Gain estimates are from the papers, not from our router.

### W7-1 Batch construction from exact route geometry
- Source: Lin, Xiao, Liu, Young, InstantGR, ICCAD 2024 and IEEE TCAD 2026. [ICCAD PDF](https://qqq1357962.github.io/pdf/instantgr.pdf), [journal PDF](https://qqq1357962.github.io/pdf/instantgr2.0.pdf)
- Mechanism: instead of colouring nets by bounding-box overlap, store each net's actual candidate wire segments in per-batch bitsets (per layer, as the GANGR follow-up adds) and put a net in the first batch it does not overlap; far fewer, larger batches.
- Evidence: batch count 383 vs 4748 (benchmark 12) and 527 vs 26038 (benchmark 13) against a bounding-box R-tree; official ISPD 2024 inputs: yes; full text opened: yes. The 2% length overlap allowed by the cheap checker did not show a quality loss in the reported scores; speedup to the contest winner 2.01x is for the whole router, not batching alone.
- Stage touched: any threaded stage with batch barriers (pattern passes, region/slow tier); routes could differ from today's, so byte-identity would not hold.
- Cheapest test: first measure, no new algorithm: count our batches and the idle-thread share per batch on one ISPD 2024 design (mempool_cluster or a mid design) and adaptec1; if batches are few and large already, stop. If many small batches limit thread use, prototype the exact-geometry check on the pattern stage and compare batch count and stage seconds at identical overflow.
- Effort: medium (measurement small; new overlap structure medium).
- Confidence: medium-low that it matters for us (the gain is in batches, but our slow tier's time is search, not batch building); high that the mechanism works as reported.

### W7-2 Node-level (DAG-depth) parallelism for the 3D pattern DP
- Source: same InstantGR papers. 
- Mechanism: process all DAG nodes of equal depth together so a batch's critical path is the deepest net, not the largest.
- Evidence: bottleneck nodes/depth ratio 14.3x; 10.7x kernel gain on GPU; no CPU-thread result; ISPD 2024 official inputs; full text opened.
- Stage touched: joint 3D pattern passes.
- Cheapest test: measure the share of pattern-stage thread time lost to the largest net per batch on 2024 designs (Instruments, as in Part 230). Pattern stage is 0.6-4 s of runs of 2.5-668 s, so the ceiling is small.
- Effort: medium. Confidence: low (ceiling small by Part 230's numbers).

### W7-3 GPU maze (prefix sum/min sweeps) for the slow tier
- Source: GAMER, Lin, Liu, Young, Wong, IEEE TCAD 2023 (unopened; claims from InstantGR's description and search snippets). [HKBU record](https://scholars.hkbu.edu.hk/en/publications/gamer-gpu-accelerated-maze-routing-2/)
- Mechanism: maze search as alternating horizontal and vertical sweeps; each sweep as a parallel prefix min (cuts a sweep from O(n^2) to O(log^2 n) per snippet).
- Evidence: reported about 2.7x overall inside CUGR and 16x in the coarsened maze stage on ICCAD 2019 (**unverified**, abstract-level); not on ISPD 2008; baseline CUGR.
- Stage touched: the slow tier / maze region stage, where our 2008 time sits (adaptec1 about 645 s, pattern 4 s).
- Cheapest test: do not port. Paper-read first (needs opening; reading depth rule requires it), then a CPU emulation of sweep-based search on one real maze call to see the number of sweeps to convergence under our wall-aware heuristic and box growth; if sweeps needed are many (congested boxes with detours), the GPU form loses. Part 230's lesson applies: dispatch and synchronization cost per call.
- Effort: high. Confidence: low-medium (a real speedup on a stage we do spend time in, but Part 230 shows overheads dominate small calls and A* with box growth may beat sweeps).

### W7-4 Task-graph scheduling instead of batch barriers (overlaps W9)
- Source: FastGR, TCAD 2023. [PDF](https://www.cse.cuhk.edu.hk/~byu/papers/J86-TCAD2023-FastGR.pdf)
- Mechanism: nets that conflict get dependency edges; free tasks run as soon as their predecessors finish, with conflict-free "root" batches chosen first and the rest ordered by task ID.
- Evidence: reports 2.070x and, elsewhere in the text, 2.501x for the scheduler on the rip-up and reroute stage against batch-based CPU parallelism (the two figures appear in different sentences and I did not reconcile them); ICCAD 2019, RTX 3090 + Xeon; full text opened.
- Stage touched: slow tier, region stage threading.
- Cheapest test: W9 handles this; from our side, compare idle-thread time per round between barriers and a dependency-driven order on one design, at fixed settings.
- Effort: medium-high. Confidence: medium (claims measured, but against a CPU baseline with plain batches; our baseline is coloured batches with byte-identical output, which a dynamic schedule would lose unless the order is fixed).

### W7-5 Size-selected hybrid shapes (Z/hybrid only for medium nets)
- Source: FastGR, TCAD 2023. 
- Mechanism: L-shape for the 99% small nets, hybrid shapes for the 1% medium nets, L-shape again for the 0.1% largest; thresholds 100 and 500 (half-perimeter).
- Evidence: selection gave 2.304x on the pattern stage and 14.742% fewer shorts (their metric, ICCAD 2019); full text opened.
- Stage touched: pattern passes. We already run L and Z shapes plus joint 3D pattern passes, so the test is only whether a size cut would save time without raising rip-up counts.
- Cheapest test: if a setting for pattern-shape set by net size exists, sweep the cut on one 2024 design and compare pattern seconds and the number of nets left overflowed; otherwise skip.
- Effort: small if settings exist. Confidence: low (we likely have an equivalent; unverified whether our shapes are gated by net size).

### W7-6 Learned batching (GANGR)
- Source: Khodaei Jooshin and Partin-Vaisband, arXiv 2511.17665, 2025. [arXiv](https://arxiv.org/html/2511.17665v1)
- Mechanism: a WGAN-GP assigns nets to about 30 batches from pin coordinates; a layer-aware overlap check repairs the roughly 10% conflicts.
- Evidence: 40% runtime reduction, 0.002% score change versus InstantGR on ISPD 2024 (one design 1.3% worse); preprint; full text opened.
- Stage touched: batching only.
- Cheapest test: none worth running unless W7-1's measurement shows batching is a large share of our stage time; its useful part, the layer-aware overlap check, is cheaper than the GAN.
- Effort: high. Confidence: low.

### W7-7 Electrostatic (FFT Poisson) potential of the overflow map as a price field (speculative)
- Source: ePlace family, applied here by analogy; Acc-ePlace is the opened source for the FFT mechanics. [Acc-ePlace](https://arxiv.org/html/2510.21547v1)
- Mechanism: treat excess demand as charge, solve for a potential by FFT, use the field's smoothness to give a long-range, spatially smooth price for through-traffic, instead of only per-edge history.
- Evidence: none in routing found; in placement the method is the standard density engine. Not tested anywhere I could find. Full text opened for Acc-ePlace only.
- Stage touched: price seeding (`PD39ROUTE_PRICE_SEED`, Part 210) and possibly the maze stage cost. Related to Part 268's crowded-tile seed, whose outcome I did not read.
- Cheapest test: offline script: FFT-smooth the 2D overflow or the RUDY excess field of a finished bigblue4 / newblue4 route, write it as a price seed file, rerun with no router change; compare overflow against the Part 268 seed and the standard run over several reorderings (noise about 2 overflow units on residues).
- Effort: small (script plus existing seed). Confidence: low (speculative; the final units of overflow sit beside crowded pin tiles per Part 267, where smoothing at long wavelengths may not help).

### W7-8 Netlist Laplacian (Fiedler value) as a difficulty feature (speculative)
- Source: Mathur, arXiv 2205.09289 (RL macro placement features). [arXiv](https://arxiv.org/pdf/2205.09289)
- Mechanism: algebraic connectivity of the netlist graph as a coarse measure of how separable (partitionable) a design is.
- Evidence: used as an input feature only in an RL placement preprint; no routing result; weak source.
- Stage touched: diagnostics (Atlas) and, if it predicted anything, strategy choice per design.
- Cheapest test: compute the Fiedler value on the 41 2008 + 2024 + 2025 designs offline and add it to `atlas_spectrum_eval.py`'s leave-one-out fit as one more measure; success needs a permutation-test p below 0.05 with a gain over Part 139's baselines.
- Effort: small-medium (eigensolve on large hypergraph; sparse Lanczos). Confidence: low.

### Not-new / closed items noted for the cross-check
- Line probing (Hightower, Mikami-Tabuchi) as an escape/ray mechanism: closed by Part 267 for 2008 (no walls; overflow beside crowded pin tiles); sources add nothing materially different. [LibrEDA](https://libreda.codeberg.page/book/pnr/line_probe_routing.html)
- GPU pattern-kernel port: closed by Part 230; the sources above place the real gains in batching, per-net DP depth and maze, not the kernel.

## Ranked summary (within W7; for the brief's top-20 table, expected gain times confidence over effort)
1. W7-1 measure batch count and idle-thread share, then exact-geometry batches if warranted (cheap first step).
2. W7-7 FFT potential price seed (small effort, speculative).
3. W7-4 dependency-driven scheduling (shared with W9).
4. W7-3 GAMER-style sweeps (paper must be opened first).
5. W7-8, W7-5, W7-2, W7-6 (low).

Unsettled in my sources: the InstantGR GPU count (4 vs 1 A800), the FastGR scheduler speedup (2.070x vs 2.501x), and any figure for GAMER or Lin-Wong that I did not read in full.
