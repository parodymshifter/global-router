# R4: gap-closing round on neighbouring fields, GPU maze routing, learning, and detailed-routing contests

Written 2026-12-20 13:2x EST. Scope: the six objectives of the R4 assignment. Brief sections 1, 2, 5, 6 applied. I did not read the GPT-6 or Gemini texts. Nothing here was run on our router; every "cheapest test" is a proposal. Reminder required by the brief: the ISPD 2024 / 2025 contests' "blind"/"hidden" designs were not held out from us. Downloads are in `/Users/bobboyd/Code/GlobalRouterTemp/p285_r4/` (PDFs and Ghostscript text; untrusted data, read only).

Depth key: **FT** = full text opened and read (PDF extracted with Ghostscript, read by me; two-column text is interleaved, so I quote only numbers I could tie to a sentence or table row); **FT-partial** = opened, only the named sections read; **abstract/snippet** = search result or abstract only, so every number from it is **unverified**; **not reached** = could not be opened.

Cross-checks against our records used: `HISTORY_COST_SWEEP.md` Parts 67, 138, 150, 151, 213, 275 (read), plus grep hits listed where used. Stage 2 must still cross-check every card.

## Coverage log

### Queries run (WebSearch; about 27 distinct)
AIR fast-but-lazy FPGA router; RWRoute open-source timing-driven router; GAMER GPU maze routing; Potter parallel overlap-tolerant FPGA router (twice); CRoute connection-based router; Dr. CU 2.0; Ghent CRoute full text; Murray AIR incremental rerouting; GPU global routing on ISPD 2008 (twice, one extended); Lin and Wong superfast GPU global routing; RL-Ripper; MEDUSA; "To Rip or not to Rip"; ISPD 2018 contest winners (two phrasings); ISPD 2019 contest winners.

### Opened, full text read (FT)
- SMORE, Kumar et al., NSDI 2018: https://www.cs.cornell.edu/~praveenk/papers/smore-nsdi18.pdf (main text sections 1-6 read; appendices not read).
- SSDO, "A Fast Solver-Free Algorithm for Traffic Engineering", arXiv 2504.04027 (PDF, v-latest as served): https://arxiv.org/pdf/2504.04027 (main text sections 1-8 and appendix F read; appendices A-E skimmed only via grep).
- AIR, Murray, Zhong, Betz, ASP-DAC 2020: the author-site PDF returned 404 (`https://www.eecg.utoronto.ca/~kmurray/air/aspdac2020_air.pdf`). I read a copy obtained through the Internet Archive (this was fetched by one command before a later, similar archive request was refused by the permission classifier, so I stopped using archive copies). Provenance of this copy is therefore an archived copy of the author's file, not the author's live site; I read the text once, all sections.
- Dr. CU 2.0, Li, Chen, Jiang, Chen, Young, ICCAD 2019: https://chengengjie.github.io/papers/C12-ICCAD19-DrCU2.pdf (FT; 7 pages).
- TritonRoute, Kahng, Wang, Xu, ICCAD 2018: https://vlsicad.ucsd.edu/Publications/Conferences/363/c363.pdf (FT-partial: abstract, intro, panel parallelism, MILP flow headings).
- TritonRoute journal version (TCAD), https://vlsicad.ucsd.edu/Publications/Journals/j133.pdf (FT-partial: pin access, rip-up flow, Algorithm 1 and 2).
- Han, Ancajas, Chakraborty, Roy, "Exploring High Throughput Computing Paradigm for Global Routing", ICCAD 2011 (GPU+CPU router on ISPD 2007/2008): http://dbancajas.github.io/files/iccad2011.pdf (FT; 8 pages).
- SPRoute, He, Burtscher, Manohar, Pingali: https://csl.yale.edu/~rajit/ps/sproute.pdf (FT-partial: abstract and scaling text, grep only; this is W9 territory, used for the ISPD 2008 parallel numbers).
- HubRouter, Du, Wang, Zhong, Yan, NeurIPS 2023: https://papers.neurips.cc/paper_files/paper/2023/file/f7f98663c516fceb582354ee2d9d274d-Paper-Conference.pdf (FT-partial: Table 2, Section 4.1, limitations).
- Khan and Rovinski, "Accelerating Detailed Routing Convergence through Offline Reinforcement Learning", arXiv 2512.03594: https://arxiv.org/pdf/2512.03594 (FT-partial: abstract, method, results text; tables read for the headline claim).
- LHNN, Wang et al., arXiv 2203.12831: https://arxiv.org/pdf/2203.12831 (FT-partial: abstract, dataset, Table 2 text).
- ISPD 2018 contest page, https://www.ispd.cc/contests/18/index.html (final-result block read) and ISPD 2019 contest page, https://www.ispd.cc/contests/19/ (final-result block read).
- GLSVLSI 2024 parallel FPGA router (arXiv 2407.00009), https://arxiv.org/html/2407.00009v1: read through the WebFetch summarizer (second pass, with specific questions); the PDF text extraction was also downloaded but the numbers below come from the summarizer's answer, so treat as FT-via-summary.
- RapidWright/xszang repository README, https://github.com/xszang/parallel-routing (README via summarizer).
- POP, Narayanan et al., SOSP 2021, https://arxiv.org/pdf/2110.11927 (FT-partial: abstract, Section 3 procedure; I did not read the TE results tables).
- Mqrouter, FPT 2024, https://www.eecg.utoronto.ca/~mcj/papers/2024.mqrouter.fpt.pdf and the Swartz thesis, were downloaded and text extracted but **not read** (W9 / not needed).

### Seen as snippet or abstract only (details **unverified**)
- RWRoute (Zhou, Maidee, Lavin, Kaviani, TRETS 2022, DOI 10.1145/3491236): abstract-level only through search summaries (4.9x compile time over Vivado at about 10% QoR loss on 665 synthetic and six real designs; partial routing >9x). No full text: the paper is not on arXiv and I found no open copy. What I know about RWRoute's mechanics is second-hand from the 2024 parallel-router paper (above).
- CRoute (Vercruyce, Vansteenkiste, Stroobandt, FCCM 2019): search summaries only (11% less wirelength, 6% higher Fmax vs VPR 7.0.7; 3.4x less routing time for the high-quality results). The typeset.io link served a 403 page; core.ac.uk served a Cloudflare challenge. AIR's own text (opened) describes CRoute as decomposing nets into independent connections, so that is a first-hand statement of what CRoute does, but not of its numbers. The 2024 Ghent slides (WRC) were downloaded; the text extraction is mostly slide headings and I did not read them as evidence.
- Potter (Zang, Lin, Liu, Young, ICCAD 2024, DOI 10.1145/3676536.3676783): abstract-level (12x over RWRoute, 8x over Vivado, wirelength -4% and -45%, 30x on some congested designs; the abstract also says it "improves PathFinder's handling of resource overflows" with a new congestion-factor update). The paper is not open; the repository in the README is for the 2024 GLSVLSI predecessor, not Potter.
- GAMER (Lin, Liu, Young, Wong, ICCAD 2021 and TCAD 2023): not reached. IEEE and ACM links return challenge pages; the HKBU page returns 403. What I have: the TCAD abstract through search summaries (sweep operations cut from O(n^2) to O(log^2 n) on an n x n grid; 19.85x coarse and 2.59x fine stage, 2.7x overall inside CUGR; ICCAD abstract: 16x for the coarsened maze stage on ICCAD 2019 benchmarks) and one sentence in the InstantGR paper's introduction (opened in the W7 round, and re-read here: "reformulates maze routing as a prefix sum/min problem ... significant speedup when integrated into CUGR"). One search summary says the GAMER authors state they complete all routable ISPD 2008 benchmarks; that statement is from a search summary of an unnamed source, **unverified**.
- Lin and Wong, "Superfast Full-Scale GPU-Accelerated Global Routing", ICCAD 2022, DOI 10.1145/3508352.3549474: ACM served a challenge page. Not reached.
- MEDUSA (Zhou, Pan, Lemieux, Ivanov, TODAES 2023, DOI 10.1145/3590768): not reached (ACM). Abstract-level only (other estimators give 22-54% higher initial overflow and up to 5% more iterations, up to 3x more runtime). I found no open copy.
- RL-Ripper (Gandhi et al., GLSVLSI 2023; thesis Calgary 2024) and "To Rip or not to Rip" (PPO, global routing): ACM and Calgary pages not reached (403 / challenge). Abstract-level only.
- Learned congestion GNNs beyond LHNN (CongestionNet, Lay-Net, DE-HNN, HGRP): not opened in this round.
- Han et al. TVLSI 2014 journal version (USU digital commons): the PDF link returned HTML; not reached. The 2011 conference paper was read instead.
- VTR "router lookahead" documentation: the page I tried returned 404; not read. AIR's text (opened) describes the map lookahead, so VPR's lookahead is described first-hand only as AIR implemented it.
- ISPD 2019 contest overview paper (Liu et al., ISPD 2019) and the winners' own write-ups other than Dr. CU 2.0 (NTUidRoute, Kim and Lee, TripleZ, SmartDR): not found open. ISPD 2018 winners TritonRoute (opened) and Dr. CU (first-version paper opened in the W8 round, not re-read).
- Han Yiding's 2014 dissertation (USU): downloaded, scanned images, no text; not read.

### Not covered
GAMER's actual algorithm and numbers (paywalled); any GPU result for a negotiation-based maze stage on ISPD 2008 other than Han 2011; the contents of every ACM-hosted learned item named above; ISPD 2019 winners' write-ups other than Dr. CU 2.0; RWRoute and CRoute full text; Potter full text; the VPR documentation; PCB autorouters.

## Objective 1: SMORE and SSDO, exact algorithms, parameters, results, and the mapping to our column-generation pool and fractional bound

### Takeaway
SMORE's contribution is the choice of a small, diverse, capacity-aware candidate path set by a multiplicative-weights loop over randomized low-stretch trees, followed by a small LP over that set; its measured benefit is that 4 such paths per pair come within 16% (mean) of optimal congestion where k-shortest paths need 8x as many. SSDO is a coordinate method whose key levers are (a) choosing the movers by bottleneck, (b) a closed-form bisection per mover, (c) a "balanced" tie-break, (d) hot starts; both live in a min-max-utilization world, while our residue objective is a sum of overflows with integral trees, so the mapping gives candidate-pool and solver-speed ideas, not a drop-in. Neither bears on bigblue4's open question (Part 275), which is a pricing-exactness problem for nets with more than 7 pin nodes.

### Cited findings: SMORE (FT)
- Two-phase model: (i) path selection offline, rarely updated; (ii) rate adaptation (path weights), cheap and frequent. The paper's thesis: "path selection has a large impact on the performance and robustness of TE systems". Path properties it wants: low stretch, diversity, good load balancing (Table 1). — [SMORE](https://www.cs.cornell.edu/~praveenk/papers/smore-nsdi18.pdf) §2.
- Path selection algorithm: build a sequence of low-stretch routing trees (FRT hierarchical decomposition of the metric given by all-pairs shortest paths, cluster centres, tree edges mapped to shortest paths between centres). In each iteration the root is chosen at random and "the length of each edge is multiplied by an exponential function of the cumulative usage, relative to capacity, of that edge in previously computed routing trees". Footnote: this is the multiplicative-weights update method; implementation uses epsilon = 0.1. The union of paths over the trees (with suitable probabilities) is pruned to the highest-weight paths to meet a path budget, then renormalized. — same, §3.1 (parts A-C and footnote 4) and §3.2.
- Rate adaptation LP (Table 2): minimize Z subject to path weights summing to 1 per pair and every link utilization U_e <= Z. Solve time two orders of magnitude below the MCF LP (about 100 ms against 10 s with Gurobi on a 16-core machine). — same, §3.2, §4.1.
- Evidence: on the production backbone of a large content provider (not public), path budget 4: maximum congestion within 16% of optimal on average and 41% in the worst case; pure oblivious routing within a factor of 2; KSP+MCF "needs 8x as many total number of paths as SMORE to achieve similar performance"; with a link failing every hour, SMORE within 18% on average and 71% worst; 262 topologies and 17 TE algorithms in simulation (Yates). Baselines: optimal MCF, KSP+MCF, FFC, R-MCF, CSPF, ECMP. — same, §5.1, §5.3, §6.
- The authors cite a lower bound for any semi-oblivious scheme with polynomially many paths of Omega(log n / log log n) in the worst case (Hajiaghayi et al.) and say it uses contrived inputs. — same, §3.2.
- Inputs are the authors' own private topologies and traffic; Internet Topology Zoo graphs are public. Objective is maximum link utilization (min-max). — same.

### Cited findings: SSDO (FT)
- Decomposition: one subproblem per source-destination pair; each changes only its own split ratios with every other pair fixed ("SO"). The subproblem is solved by the Balanced Binary Search Method (BBSM): binary search on a utilization threshold u in [u_lb, u_ub]; each split ratio f_skd(u) is a nondecreasing function of u (proved in the appendix), so the search is valid; threshold epsilon about 1e-6, "approximately log2(1/epsilon) = 20 iterations"; each iteration O(|V|) after initialization. A secondary "balance" objective picks, among tied optima, the solution where every used path's maximum utilization equals one value u_e and every unused path's is at least that. — [SSDO](https://arxiv.org/pdf/2504.04027) §4.1-4.2.
- Mover selection: find the edges at the highest utilization; the pairs that touch them (at most 2|V|-3 per edge) are queued, ordered by a rule such as frequency of occurrence; stop when one pass lowers MLU by less than epsilon_0. Hot start (from any other method's split ratios) never raises MLU; cold start = all demand on shortest path (found best among rules tried). — same, §4.3-4.4.
- Evidence (all authors' own Python implementation, CPU Xeon Platinum 8260; baselines Gurobi LP-all, LP-top with alpha = 20, POP with k = 5, DOTE-m, Teal): PoD-level error below 1% within 0.3 s; ToR-level WEB (4 paths) error cut by 57% against alternatives in about 2 s; all-path ToR WEB (367 nodes, 134322 edges) done in 165 s where LP-all did not finish in 45,000 s; POP's MLU 2.44x SSDO's on ToR WEB (4 paths); LP-top's MLU 10.93x SSDO's on all-path ToR WEB; on Kdl, 9% lower MLU than the LP methods named. Table 2 (ToR-level WEB, 4 paths): SSDO 17.95 s; variant with LP-solved subproblems 2796.84 s; variant that "traverses all SDs per iteration" (no bottleneck selection) 3374.04 s. Table 3: using raw LP split ratios instead of balanced ones gives 5.06x higher MLU on that topology. — same, §5.2, §5.7 and Tables 2-3 (variant labels read from §5.7 text).
- Hot start from DOTE-m's output reduces MLU by up to 35.9% within 3 s (Table 4). — same, §5.6.
- Admitted limit ("deadlock"): the method can stop at a configuration where no single pair can improve MLU although a coordinated change of many pairs would. Appendix F gives a ring example in which the optimum needs all pairs to change together; authors say it is rare with their cold start and that guarantees hold only for MLU. — same, §7 and Appendix F.

### Mapping to our residue-repair column generation and fractional bound (Parts 213, 275, read)
What we have (Part 213, read): `cgbound` solves the fractional routing exactly by column generation, with an interior-point master (HiGHS) over generated Steiner trees per net, Dreyfus-Wagner pricing for nets of up to 7 pin nodes, a certified bound = master value minus "large-net slack" for larger nets; `hotspot_cg.py` takes the mix's routes, rounds by heaviest route, integer program, dive, large-neighbourhood integer program over nearby nets, and a Lovett-Meka-style random walk (`gr/dwalk.cpp`); a spare-track term (`--spare 2`: 0.05 per unit inside the last 2 units of capacity) is already a balance-like secondary objective. Facts that bound any gain: newblue7's main hotspot is exactly at its fractional optimum (54); its last 2 units are a rounding loss (below the 5% bar: 3.6%); newblue3's fractional floor is between 26264 and 32141 against our 33318, and two starts 19000 units apart ended within 16 units of each other, so the late stages, not the start, set 33300; bigblue4's whole-chip bound is **inconclusive** (Part 275: certified bound 0, large-net slack about 2000 against a master of about 135).

| Source idea | Our counterpart | What is genuinely new | Likely value |
|---|---|---|---|
| SMORE: MWU re-weighted sequence of randomized trees gives a small, diverse, load-balanced candidate set | CG columns are priced against the master's duals (optimal for the LP, but concentrated on the LP's support); rounding candidates come from the mix's heaviest routes and the dive | A candidate set built to be diverse and capacity-aware independent of the master's duals; the 8x-fewer-paths result says diversity beats count | Helps only the rounding step; newblue7 gap is 2 units (under the bar), newblue3 gap is real in the fractional (up to about 7000) but Part 213's Option 1 showed that a different start did not matter |
| SMORE: an LP over a fixed small path set is 100x cheaper than the full MCF | cgbound's master has 140000+ columns on newblue3 and rounds of 25 s to 45 min | Use the restricted LP for fast re-weighting, not the bound | Speed of the master, not the answer |
| SSDO: pick the movers by bottleneck, not all | hotspot_cg's `--only` windows, LNS over nets within 6 tiles of an overflowed edge | A queue ordered by edges' utilization, updated each pass; measured 188x on its own ablation (3374 s vs 17.95 s) | Medium for time; unknown for quality |
| SSDO: closed-form bisection per mover | our per-net subproblem is a small LP in the master | Not closed-form for a sum-of-overflows objective (the monotone threshold property is for a max); would need a convex piecewise-linear solve | Low |
| SSDO: hot start never worsens | our rounding starts from scratch each time | Nothing: our seeds (`--seed`) already start from a route; the LNS already never accepts a worse state | None |
| SSDO: "balanced" tie-break matters (5.06x worse MLU without it) | `--spare` | Evidence from a second field that the choice among tied optima changes the result a lot | Supports keeping `--spare`; not a new test |
| SSDO deadlock (coordinated change needed) | Part 213: newblue7's last 2 units need a coordinated change over about 4032 of 32148 nets | A second field naming the same failure for coordinate methods | Explains our rounding loss; no remedy given by SSDO |
| POP: random partition of demands into k parts with capacity/k each, solve independently | none | Gives feasible (primal) solutions fast, within 1.5% of optimal on its problems; SSDO's own result shows POP's MLU 2.44x worse than SSDO when the objective is a max | Primal side only; it cannot give a lower bound, so it does not help Part 275 |

### Inferences
- Neither paper offers a way to certify more of bigblue4's bound: Part 275's problem is that pricing for nets with more than 7 pin nodes is only a heuristic, which leaves a slack of about 2000. SMORE and SSDO have unit-capacity two-pin demands (paths), so they never meet it. **No idea card for bigblue4's bound comes from these two papers.**
- The one place where either could cut a measured cost is the master solve time (Part 213: rounds from 25 s to 45 min). SSDO-style bottleneck selection of which nets' columns to re-solve is a restricted-master idea; whether it converges to the same master value as the full interior-point master is the test (card R4-2).

### Gaps
- SMORE appendices and SSDO appendices A-E (proof details, extra figures) were not read.
- Whether a semi-oblivious candidate set improves integral rounding (as opposed to fractional congestion) is not tested by either paper; SMORE's LP is fractional.

## Objective 2: FPGA routing items versus our maze and rip-up stages

### Takeaway
After reading AIR in full and the 2024 parallel router's account of RWRoute, the main FPGA ideas (per-connection rip-up, per-connection bounding boxes with dynamic growth, tree-sharing cost terms, a heuristic lookahead) are already present in our router in some form (piece reroutes since Part 67; box growth by evidence, Part 138; the wall-aware heuristic, Part 150), and Part 150 measured that the heuristic's gain is limited by near-ties, not by the bound. Three AIR / Potter items I could not find in our records are small and mostly serve the 2024-2025 flows (high-fanout nets, congestion-factor schedule switching, post-convergence delay-degradation rip-up).

### Cited findings
- **AIR (FT, archived copy):** PathFinder in VPR; "incremental routing": each iteration rips up only illegal sub-trees of a net's route tree ("pruned route tree"), keeps the legal part as branch points, and reroutes only the pruned sinks; applied only to nets with fanout at least delta = 16 ("values between 1 and 512 all performed well"). Table I (Titan benchmarks, normalized geomean vs baseline that always rips up nets): incremental alone, wirelength 0.99, critical path delay 1.00, route time 0.75; high-fanout routing (beta = 64, gamma = 1.0) route time 0.75 and delay 1.03; both together, route time 0.55 and 0.60 at gamma = 0.9. — AIR §II, Table I.
- AIR high-fanout routing: instead of putting the whole route tree on the search heap for every sink (O(k^2 log k)), it puts only parts of the net's existing route near the target ("nearby routing", O(k log k)), falling back to the full tree when no path is found; critical connections (criticality above gamma) always use the full tree. High-fanout nets "consume 12-34% of run-time on the Titan benchmarks". — AIR §II.B.
- AIR lookahead: the "map" lookahead profiles delay and congestion cost with an undirected Dijkstra flood from sample locations, stored as a table by wire type, orientation and (dx, dy), assuming translational invariance. Table II: map lookahead alone, wirelength 0.98, critical path delay 0.91, route time 5.94 (so about 6x slower); with base costs scaled by wire length, route time 0.89 and wirelength 0.92 (7-8% less wirelength for both lookaheads). The paper footnotes that the lookahead is "akin to a heuristic lower bound, but not strictly admissible". — AIR §III.A-B, Table II. The VTR documentation for the lookahead was not reached.
- AIR dynamic bounding box: when a route uses a resource adjacent to the bounding-box edge, the box is expanded for that net; minimum routable channel width improves by 2% on large VTR designs. — AIR §III.C, Table III.
- AIR multi-convergence: after the first legal routing, reset present congestion to its initial value, keep history, and rip up only connections whose delay got worse than before; a second convergence cuts critical path delay by 2.3% at minimum channel width, more convergences give "minimal quality benefit", second convergence costs about 30% more route time. — AIR §IV, Fig. 8.
- AIR headline against VPR 7: 7.1x faster, 15% less wirelength, 18% lower critical path delay; a Quartus 18.0 comparison reports AIR at 1.27x wirelength and 1.23x critical-path against Quartus, 0.23x route time (Table VI, as read from the extracted text; **column assignment of that last row is unverified**). — AIR abstract, Table IV, Table VI.
- **RWRoute (second-hand, via the 2024 parallel-router paper):** connection-based; splits each net into two-pin connections routed one at a time; node cost c(n) = b(n) h(n) p(n) / (1 + share(n)) where share(n) is the number of connections of the same net already using n; history h^i(n) = h^(i-1)(n) + h_f (occ(n) - 1) with h_f = 1; present p^i(n) = 1 + p_0 p_f^(i-1) occ(n) with p_f = 2 (p_0 not stated). Per-connection bounding boxes and the rip-up rule are not stated in that paper. — [arXiv 2407.00009](https://arxiv.org/html/2407.00009v1) (via summarizer; the RWRoute paper itself not opened).
- **Hybrid updating strategy (HUS), same paper:** for congested designs, after a few present-centric iterations, switch to history-centric: p_f from 2 down to 1.1 and h_f from 1 up to 2; the "enhanced PathFinder" of Zha and Li uses p_f = 1, h_f = 5, up to 1500 iterations; trigger threshold and number of present-centric iterations are not stated. Ablation: without HUS, one design (mlcad_d181_lefttwo3rds) is about 4.5x slower and two designs lose over 16% wirelength. Without the recursive partitioning ternary tree, runtime +14% and wirelength +1%. Result: 2.04x faster than Vivado (non-timing-driven) and 2.10x faster than RWRoute at 16 threads, wirelength ratio 1.31 and 1.03 respectively, on the 13 FPGA24 public benchmarks, three runs averaged. No figure for waiting or idle time in the text read. — same.
- **Potter** (abstract only): 12x over RWRoute, 8x over Vivado, 4% and 45% less wirelength, with overlap-tolerant partitions and a new congestion-factor update. **Full text not opened; every number above is the abstract's.** — [HKBU record via search](https://scholars.hkbu.edu.hk/en/publications/potter-a-parallel-overlap-tolerant-router-for-ultrascale-fpgas/) (search summary only).
- **CRoute** (as AIR describes it, FT of AIR; numbers abstract-level): decomposes nets into independent connections to cut run time; AIR keeps "the natural net-based structure" instead, arguing this improves resource reuse and reduces redundant search. — AIR §I.

### Comparison with our router (grep and reading of `HISTORY_COST_SWEEP.md`)
- Connection-level rip-up: **already done.** Part 67 builds "2-pin-piece reroutes" (`pd6route`, then the piece mode used in the standard flow); the line 6042 table in the history file compares a "segment-level" rip-up (only 2-pin segments crossing an overflowed edge; the rest of the tree stays) with whole-net regrowth. The 18-35% of piece reroutes that end in pattern-first (L/Z) searches (Part 235 text) show the unit is the piece.
- Per-connection box with growth: **already done.** Part 138 / `PD39ROUTE_REGION_BOX_EVIDENCE` grows the region-stage box by evidence; CLAUDE.md records box growth by congestion history with a cap and doubling retry.
- Heuristic lookahead: **tried, measured, no gain.** Part 150: a wall-aware admissible heuristic reduced expansions by 60% on synthetic walled fixtures but only about 0.4-2.2% on newblue1 (box 8 and 32) and about 0.4% on newblue4 ("no real pruning"), because the late-round expense is a near-tie flood around a hotspot with the wirelength term decayed to about 0, which "no admissible heuristic removes" (Part 150 text, read). AIR's map lookahead exists to model heterogeneous wire types and to be translation-invariant; our grid has uniform edges and spatially varying prices, so AIR's construction does not carry over. Two small leftovers: the 3D layer/via structure (our Manhattan bound ignores layers, CLAUDE.md) and whether any weighted (inadmissible) A* has been tried: grep for "inadmissible", "weighted A*" and "heuristic weight" returned nothing in the history file, so **not found tried** (a narrow check: three phrases, one file).
- Tree sharing in the cost: our multi-source maze starts from the whole tree, which is the effect of share(n) without a division; no test needed.
- HUS (switching the schedule from present- to history-centric on congested designs): our standard uses present-demand pricing with a history term (Parts 59-60). Whether we have swept the present-term growth against the history increment on the hard 2008 designs: `HISTORY_COST_SWEEP.md` Part 1 swept history-cost growth rate and trigger on the early routers; later present-demand pricing (Part 59-60) is tuned; **I did not find a sweep that mimics HUS's phase switch**, but did not check every Part: unverified.
- Multi-convergence / delay-degradation rip-up (AIR): not found in the history file for ISPD 2025 (grep "multi-convergence", "converge twice" gave nothing); the 2025 flow already uses OpenROAD in the loop, so partly overlapping. Stage 2 should check `timing_loop.py` and Parts 279-283.

### Inferences
- AIR's own table shows the incremental net-level idea gives 25% less run time at no quality change on FPGA designs; our own piece mode started from the same observation, so the finding supports what we have rather than adding to it.
- The AIR lookahead gain (9% delay) comes from knowing which wire type is fast; there is no analogue on our uniform grid except layers, which matters for 2024-2025 3D searches only.

### Gaps
- RWRoute's bounding-box and rip-up rules, CRoute's numbers and Potter's HUS-like congestion update remain **unverified** (no open full text).
- No FPGA source I could open reports a result against a strong global-router-class baseline; every FPGA comparison is against VPR 7, RWRoute or Vivado.

## Objective 3: GAMER and GPU routers on ISPD 2008

### Takeaway
The only router I could open that reports a GPU result on ISPD 2008 is Han et al. (ICCAD 2011): 3.34x over NTHU-Route 2.0 with four CPU threads and 3.96x with a GPU added, on overflow-free designs only, with 1.1% more wirelength. The GPU contributes about 0.6x of that, and the authors report that they "rarely observed more than 30 concurrently routable nets". GAMER's numbers (2.7x inside CUGR) are on ICCAD 2019 benchmarks and I could not open the paper. No GPU router I could open reports ISPD 2008 results on the overflowed designs (newblue3, newblue7, bigblue4).

### Cited findings
- Han et al. 2011 (FT): hybrid GPU+CPU router built on an NTHU-Route-2.0-like flow (FLUTE decomposition, edge shifting, negotiation-based rip-up and reroute, layer assignment); NVIDIA GTX 470 and an Intel quad-core 2.4 GHz machine. A scheduler builds a dependency graph from the routing order: each tile is "coloured" by the first, highest-priority subnet whose bounding region covers it, subnets that fully own their regions are dispatched together, the map is recoloured after they finish, and dependency level (number of regions a subnet invades) sets urgency; the result is stated to be deterministic and to preserve the sequential order. The GPU runs a breadth-first search (not A*) for small nets; large-bounding-box nets and urgent nets go to CPU threads. — [Han 2011](http://dbancajas.github.io/files/iccad2011.pdf) §V-VI.
- Results (Table III, overflow-free designs adaptec1-5, newblue1, 2, 5, 6, bigblue1-3 of the 12 listed; the hard ones are absent): wirelength within an average of 1.1% above NTHU-Route 2.0; 3.34x average speedup with 4 CPU threads and 3.96x (nearly 4x) with the GPU router added; for example adaptec1 9.95 s (NTHU-Route 2.0) versus 2.07 s (4 cores plus GPU) with wirelength 5.44e6 versus 5.34e6, newblue1 6.2 s versus 1.88 s. GPU BFS vs a single CPU A* search: about 5x for 30 nets, 73x for 1000 nets (not shown in the paper's figure), but "we have rarely observed more than 30 concurrently routable nets" and the GPU "can even ... wait in idle" when independent nets run short. — same, §VII.
- SPRoute (parallel CPU, W9): average 11.5x speedup on 28 cores with 0.6% wirelength penalty on overflow-free ISPD 2008 designs; 4.5x with a 7% total-overflow penalty on hard-to-route designs (abstract; FT-partial). Livelock from stale usage in net-level parallelism is described in its Section II. — [SPRoute](https://csl.yale.edu/~rajit/ps/sproute.pdf) abstract and §II.
- GAMER and Lin-Wong: see the coverage log; not opened.

### Comparison with our records
Part 230 (read in the W7 round) found a 5.4x faster Metal kernel for the pattern stage but a slower stage, because busy threads fell from 6.35 to 1.89 and 53% of CPU time sits in `exactSteinerTree`; Han et al.'s "few concurrently routable nets" and idle GPU are the same bottleneck seen in 2011. Our slow tier on 2008 is maze search, which FastGR leaves on the CPU; GAMER is the only published GPU maze, and I could not read it.

### Gaps
- GAMER algorithm, its cost per sweep and how many sweeps converge under congestion-priced edges: not reachable. The prefix-min sweep formulation applies to a uniform-cost grid and its convergence under wall-like prices (Part 150) is unknown.
- No GPU result at all on newblue3, newblue7 or bigblue4.

## Objective 4: learned items W6 could not open

### Takeaway
No item I could open or verify gives a gain of 5% or more over a strong classical global-routing baseline on unmodified official benchmarks. The only learned item with a 5%-class gain against a classical baseline on official unseen inputs is a detailed-routing result: offline reinforcement learning of the per-iteration cost-weight schedule, 1.56x average runtime on ISPD 2019 (preprint). The ACM-hosted global-routing items (MEDUSA, RL-Ripper) remain abstract-only.

### Cited findings
- **Khan and Rovinski, arXiv 2512.03594 (FT-partial; preprint, December 2025):** a conservative Q-learning (CQL) policy picks the detailed router's violation-cost weights each iteration (four weights incl. a DRC-marker cost and its decay), trained on 5,782 runs over 17 designs (10 OpenROAD Design Suite designs and 7 ISPD 2018 designs). On the ISPD 2019 designs, reported as "completely unseen": 1.56x average runtime speedup, up to 3.01x, "while maintaining or improving the DRV count in all cases"; converges in 5% fewer iterations on average and up to 31%; wirelength penalty under 1% on seen data; inference overhead matters on small designs (gcd, ibex see no gain; ispd19_test9 also limited); baseline is the OpenROAD (TritonRoute-derived) detailed router, whose weights are statically scheduled by hand. The paper reports that random exploration of weights gives mostly worse solutions and that weights tuned on one design do not transfer. — [arXiv 2512.03594](https://arxiv.org/pdf/2512.03594) abstract, §III-V.
- **HubRouter (FT-partial):** generative hub model plus actor-critic connector; trained on routes made by NCTU-GR on ISPD 2007 designs; compared with the earlier learned PRNet on four sample classes (correctness 100% against PRNet's 4.0%-80.6%; wirelength rate 1.002-1.242 relative to the reference routes, i.e. no better than the classical reference) and with FLUTE, GeoSteiner and others on small nets and ISPD 1998 designs. The authors list as a limitation that "further decrease on overflow needs a reroute process" and that the method is not end-to-end. No comparison with a negotiation-based global router's total overflow. — [HubRouter](https://papers.neurips.cc/paper_files/paper/2023/file/f7f98663c516fceb582354ee2d9d274d-Paper-Conference.pdf) Table 2, Section 4.1, limitations.
- **LHNN (FT-partial):** lattice hypergraph neural network predicting congestion spots from a placement; ISPD 2011 and DAC 2012 designs placed by DREAMPlace; "more than 35% improvements ... on the F1 score" over U-net and Pix2Pix (37.44% and 35.39% in the text). The comparison is with other learned predictors, not with any router. — [LHNN](https://arxiv.org/pdf/2203.12831) abstract, §4.
- **MEDUSA, RL-Ripper, "To Rip or not to Rip", Calgary RL thesis:** abstract-level only (see coverage log). RL-Ripper's reported metric is detailed-route short violations after the first iteration against CUGR guides, on ISPD 2018; not global overflow.
- Our earlier W6 finding stands: GanRoute (opened in W6) swapped a congestion estimator into NTHU-Route 2.0 on the official ISPD 2008 designs and got small quality change and 18.8% less total runtime, with newblue3 31050 and bigblue4 160, both above our records (30914, 88).

### Inferences
- The 2025 CQL result is the first source I found that learns a per-iteration cost-weight schedule and measures it on unseen official designs against a hand-set schedule. For us the transfer is the idea of a per-round schedule for pricing weights; CLAUDE.md records that moving the per-round pricing threshold hurt monotonically (ramping or excusing nets), so a learned schedule would need to change the history/present weights, not the threshold, and the gain would be in rounds (runtime), which the project's score does not weigh the way overflow is weighed.
- Across HubRouter, LHNN, GanRoute: when a learned component is isolated, it is compared with learned baselines or with no negotiation loop; none of them tested against an NTHU-Route 2.0-class router's final overflow beyond GanRoute.

### Gaps
- MEDUSA body, RL-Ripper body, "To Rip or not to Rip" body: not reached; magnitudes **unverified**.
- Congestion-prediction GNNs beyond LHNN not opened.

## Objective 5: ISPD 2018 / 2019 detailed-routing contest winners, pin access and rip-up ideas

### Takeaway
ISPD 2018: 1st TritonRoute (UCSD), 2nd Dr. CU, 3rd LuLuRoute and NTHU-DR tied (contest page, read). ISPD 2019: 1st Dr. CU (CUHK), 2nd NTUidRoute (NTU), 3rd Kim and Lee (POSTECH) and TripleZ (Fuzhou and NTHU), 5th SmartDR (contest page, read). Of those, I could read TritonRoute and Dr. CU 2.0. Two ideas transfer in principle to our sequential reroute stages: reserving pin access for not-yet-rerouted nets, and ordering reroutes by distance to the nearest violation; both need a first measurement because our stage may already behave this way.

### Cited findings
- Contest results: [ISPD 2018 page](https://www.ispd.cc/contests/18/index.html) (1st TritonRoute, 2nd Dr. CU, 3rd LuLuRoute and NTHU-DR); [ISPD 2019 page](https://www.ispd.cc/contests/19/) (1st Dr. CU, CUHK; 2nd NTUidRoute; 3rd Kim and Lee, TripleZ; 5th SmartDR; no 4th). Pages opened.
- **TritonRoute (FT-partial):** panel-parallel routing: each layer is split into unit-width panels; even-index panels route in parallel, then odd-index, each panel by a mixed-integer linear program that selects among candidate routing realizations per access-point-connection; layers are done in sequence from the bottom; no inter-panel rip-up iteration in this version. The authors report a contest-metric reduction of up to 74%, 50% on average, against the first-place contest solution per test case. — [TritonRoute ICCAD 2018](https://vlsicad.ucsd.edu/Publications/Conferences/363/c363.pdf) abstract, §3-4.
- **TritonRoute journal version (FT-partial), rip-up flow (Algorithm 1):** each iteration adds a decaying marker cost for existing violations, collects the nets associated with violation markers, orders them "according to their distance to the nearest marker", rips them up, then **reserves the pin access of all unrouted (ripped-up) nets by adding the object cost of their preferred pin access as if used**, and before routing each net unreserves that net's own access; sequential reroute; marker-cost history persists only within a worker, not across outer iterations; maxIter per outer iteration (1, 4, 4, 4, 4, 4, 4) over seven outer iterations. — [TritonRoute journal](https://vlsicad.ucsd.edu/Publications/Journals/j133.pdf) §V.C-D, Algorithm 1.
- **Dr. CU 2.0 (FT):** pin access pre-processing: several same-layer grid points per pin as access points; when no violation-free same-layer point exists, assign upper-layer grid points and an off-track via, fixed during rip-up; "we also penalize the grid points on the upper layer above the pin for other nets to guarantee that the pin can be reached and fade the penalty after the pin is successfully connected"; the local grid graph (from route guides) is expanded in x and y every rip-up iteration, and extended to adjacent layers where the violation count exceeds a threshold; guides on adjacent layers are expanded to restore connectivity; via type selection by lookup tables and batches of nets without topology overlap in parallel. Results: 2% better average score than the best contest score per ISPD 2019 design (Table I: 1.02 average ratio against best contest score, run time ratio 0.66 as printed; quality-score 69% better than the earlier Dr. CU on the ISPD 2018 designs with 41% more memory). — [Dr. CU 2.0](https://chengengjie.github.io/papers/C12-ICCAD19-DrCU2.pdf) §III-A, III-B, IV, Table I.
- ISPD 2019 winners' write-ups other than Dr. CU 2.0 (NTUidRoute, Kim and Lee, TripleZ, SmartDR): not found open.

### Comparison with our records
- Marker-driven rip-up of only offending nets, ordered by distance to the nearest marker, with decaying marker history: our selective rip-up uses overflow and history already; Part 46 tested congestion-based region ordering and cluster rescue (closed, negative per the brief). The distance-to-marker ordering is a narrower variant; not in the brief's closed list by name.
- Box expansion by violation count with extension to adjacent layers (Dr. CU 2.0) matches Part 138's evidence-driven boxes, but the layer extension has an analogue only in 3D searches (2024-2025).
- **Pin-access reservation during a sequential reroute round (both Dr. CU 2.0 and TritonRoute)**: Part 267 (read in W7) found overflow within 2 tiles of crowded pin tiles (130 of 130 on bigblue4, 130 of 132 on newblue4). The only reservation experiment I found in the history file is a static capacity cut on M2 ("G24_BRIDGE_RESERVE", retired, +17%/+86% worse, Part ~8652): a different mechanism from reserving the pin-tile demand of nets that are ripped up but not yet rerouted. Whether our rip-up stages remove a net's demand before it is rerouted, so that earlier reroutes see its pin edges as free, I did **not** check in the router source: unverified.

### Gaps
- NTUidRoute, Kim and Lee, TripleZ, SmartDR write-ups and the contest overview paper: not found open.

## Objective 6: placement-routing co-optimization (list only)

Placement is fixed in the official ISPD 2008 inputs, and in the ISPD 2024 and 2025 contest inputs; the one place our own pipeline can change a placement is Part 276's `gr/g25_capnet.py` (regenerates an ISPD 2025 design's `.cap` / `.net` from a new placement), which I did not read in this round. Candidates, none tested here:
- GOALPlace (W8 round, full text via summarizer): per-cell density targets from one post-route result; up to 10x fewer DRC violations on one design and about 5% wirelength reduction; not testable unless the placement is ours to change.
- SimPLR, RoutePlacer, GRADPlace, IPR, and learned congestion predictors (LHNN, this round): act on placement or predict from placement; LHNN's reported gain (above 35% F1) is against other learned predictors, not against a router outcome.
- None of these can be tested on our router without controlling placement; if the user wants any tried, the route is Part 276's regeneration, outside this round's scope.

## Idea cards

Fields per brief 6B. "Unmodified official inputs" refers to the source's own evaluation inputs. Router stage names follow CLAUDE.md. All gain figures are the sources', not ours.

### R4-1: Pin-access reservation for ripped-but-not-yet-rerouted nets
- Source: TritonRoute, Kahng, Wang, Xu, TCAD (journal) https://vlsicad.ucsd.edu/Publications/Journals/j133.pdf (Algorithm 1, "reservePA"); Dr. CU 2.0, Li et al., ICCAD 2019 https://chengengjie.github.io/papers/C12-ICCAD19-DrCU2.pdf (upper-layer penalty above pins, faded after the pin connects).
- Mechanism: when a round rips up a set of nets and reroutes them one at a time, charge each ripped net's preferred pin-access demand to the edges around its pins until its turn; remove the charge just before it is rerouted. Stops early reroutes from taking pin-adjacent tracks that later nets cannot do without.
- Evidence: both routers use it as part of full flows that won ISPD 2018 (TritonRoute) and ISPD 2019 (Dr. CU 2.0) on official benchmarks; neither paper isolates its gain (no ablation read). Detailed routing, not global. Full text opened: yes (partial for TritonRoute).
- Stage touched: region stage and slow tier, wherever a batch of nets is ripped together (round 0 of the region stage reroutes everything: Part 151 option 4 text says "round 0's blanket reroute multiplied overflow 1.8-30x on spread cases"); pin-tile edges.
- Cheapest test: first check in `gr/pd39route.cpp` whether a net's demand is removed at its rip-up and added back only at its reroute while other ripped nets are waiting; if the router rips and reroutes one net at a time, the card is moot. If it rips a batch first, add a setting that keeps a stub charge (the net's pin-tile exit edges at demand 1) until its reroute, run newblue1 and newblue4 (pin-bound per Part 267) at the standard 2008 flow over several reorderings, compare total overflow with the 2-unit noise level; the bar is a 5% change.
- Effort: low if the first check shows a batch rip-up; nil otherwise.
- Confidence: low. Reason: no ablation in the sources; Part 267 says the overflow sits beside crowded pin tiles, which fits, but our reroutes are mostly one net at a time (unverified).

### R4-2: SSDO-style bottleneck-ordered restricted master for the fractional mix
- Source: SSDO, arXiv 2504.04027 https://arxiv.org/pdf/2504.04027 (§4.3 mover selection; §5.7 ablation: 17.95 s vs 3374.04 s for all-pairs sweeps).
- Mechanism: each master round re-solves only nets whose current columns touch the most overflowed edges, with the rest fixed; hot-start from the previous master; stop when one pass reduces the master by less than a threshold.
- Evidence: TE only (max link utilization, Meta data-centre graphs of up to 134322 edges), authors' own CPU code, baselines Gurobi LP, POP, learned. Not routing; unmodified public traces (Meta, Topology Zoo) yes. Full text opened: yes.
- Stage touched: `cgbound` master (Parts 213, 275): 140000+ columns and rounds of up to 45 min on newblue3's hotspot; the fractional bound.
- Cheapest test: on the newblue3 hotspot instance already built (`p213/nb3_main.*`, seeded from the portfolio route), run the master with columns restricted to nets whose heaviest tree touches an edge at or above capacity (others fixed at their current mix), compare the master value after the same wall-clock time (Part 213's reference: 31213 after 18 rounds in 4 h; certificate 22020) against the full master. If the restricted master is within 1% in a quarter of the time, adopt; else stop.
- Effort: medium (a restriction in `cgbound`, which is a tool, not the router).
- Confidence: low-medium. It targets time to a bound; it does not change overflow results on its own, and it does not address Part 275's pricing-slack problem. It could settle whether newblue3 has 5% (about 1665 units) of room, the open question in Part 213.

### R4-3: Diverse capacity-aware candidate set for rounding (SMORE-style multiplicative-weights tree ensemble)
- Source: SMORE, Kumar et al., NSDI 2018 https://www.cs.cornell.edu/~praveenk/papers/smore-nsdi18.pdf (§3.1, §3.2).
- Mechanism: repeat R times: set edge lengths = base times exp(epsilon x cumulative usage / capacity) from the previous trees' usage; route every net in the window by its exact (or Dreyfus-Wagner) tree under those lengths, with a random tie-break or random root; collect all trees; keep the highest-weight few per net; give the union to the integer program and the random-walk rounding.
- Evidence: TE, private production topology and 262 simulated topologies; maximum congestion within 16% of optimal (mean) with 4 paths per pair; k-shortest paths need 8x as many. Not routing; integral trees not tested. Full text opened: yes.
- Stage touched: candidate pool of `hotspot_cg.py` (the 4340 routes over 2117 split nets on newblue7's edge (161, 329) in Part 213); random-walk rounding (`gr/dwalk.cpp`).
- Cheapest test: newblue7's edge (161, 329) instance: build 6-8 MW rounds with epsilon 0.1 (SMORE's value), add their trees to the existing 4340 routes, rerun the integer program, the large-neighbourhood program and the dive; compare with the existing result of 2 (base) and 8-14 (rounded). The route's 2 units are 3.6% above the floor, under the 5% bar, so the test is a proof of mechanism; the real target is newblue3's hotspot, where the fractional floor is below our 33318 and a better pool might lower the late-stage floor, but Part 213's Option 1 (a very different start) gave no change.
- Effort: low-medium (script around existing tools).
- Confidence: low. Reason: candidate diversity may help rounding, yet the fractional mix already has the LP-optimal support, and newblue7's residue is a coordinated-change problem (Part 213).

### R4-4: Post-convergence delay-degradation rip-up with present cost reset (AIR multi-convergence) for ISPD 2025
- Source: AIR, Murray, Zhong, Betz, ASP-DAC 2020 (archived copy of https://www.eecg.utoronto.ca/~kmurray/air/aspdac2020_air.pdf), §IV.
- Mechanism: once a legal (zero-overflow) routing exists, keep it as best, reset the present-congestion term, keep history, rip up only connections whose delay worsened versus earlier iterations, reroute them delay-first; accept the new routing only if still legal and delay is better.
- Evidence: FPGA (VTR and Titan benchmarks), second convergence cuts critical path delay by 2.3% at minimum channel width, further convergences add little; second convergence +30% route time. Official inputs for those suites; baseline VPR 7-derived. Full text opened: yes (archived copy).
- Stage touched: ISPD 2025 timing loop (`gr/timing_loop.py`) after the last legal round; timing bias.
- Cheapest test: on one ISPD 2025 design that the standard flow already routes legally, take the OpenROAD slacks of the last two iterations, reroute only nets whose slack worsened by more than a threshold with the timing bias raised for them, one extra loop; compare contest score. Stage 2 must first check whether `timing_loop.py` already reroutes by slack change (grep not done in this round).
- Effort: low-medium.
- Confidence: low. The measured gain (2.3% delay) is below the 5% bar and is on FPGA timing, not on the contest's score.

### R4-5: Hybrid present/history schedule switch for congested designs (HUS)
- Source: Zang et al., "An Open-Source Fast Parallel Routing Approach for Commercial FPGAs", GLSVLSI 2024, https://arxiv.org/html/2407.00009v1 (read through the fetch summarizer); the later Potter paper (ICCAD 2024) is abstract-only.
- Mechanism: after a few present-centric iterations, switch to history-centric: present-growth factor 2 -> 1.1, history factor 1 -> 2 (the paper's exact numbers); trigger on a ratio of congested nodes to connections, value not stated.
- Evidence: without it, one design is about 4.5x slower and two designs lose over 16% wirelength (13 FPGA24 public designs, three runs averaged, RWRoute baseline). Not global routing. Full text via summarizer.
- Stage touched: price update in the pricing loop (present-demand pricing with history, Parts 59-60).
- Cheapest test: look in `HISTORY_COST_SWEEP.md` and `STANDARDS_HISTORY.md` for a prior sweep of present-term versus history-term weights on newblue1, newblue3, bigblue4; if none, run a two-phase schedule on newblue1 and bigblue4: first K rounds at the standard setting, then history increment x2 and present growth x0.55 (1.1/2), several reorderings, compare total overflow against 5%.
- Effort: low (settings only if the setting names exist, otherwise a small code change).
- Confidence: low. Our present-demand pricing differs from PathFinder's multiplicative present factor; CLAUDE.md also records that moving schedules inside the main loop hurt (the per-round threshold), which is a related, not identical, finding.

### R4-6: Learned (offline RL) per-round cost-weight schedule
- Source: Khan and Rovinski, arXiv 2512.03594 https://arxiv.org/pdf/2512.03594 (preprint).
- Mechanism: a conservative Q-learning policy sets the router's cost weights for the next iteration from design features and violation counts; trained on previous routing trajectories.
- Evidence: ISPD 2019 (unseen, official) 1.56x average and up to 3.01x runtime over the OpenROAD detailed router at maintained or better DRV; 5% fewer iterations on average, up to 31%; some small designs get no gain. Detailed routing; preprint; speed, not quality. Full text opened: yes (partial).
- Stage touched: price update schedule, portfolio settings.
- Cheapest test: do not build a learner. Use the routes and logs we already have to ask whether any fixed per-round schedule beats the standard (card R4-5 is the cheapest instance); only if schedule variation moves overflow by 5% on three designs consider learning one.
- Effort: low for the probe; high for a learner.
- Confidence: low. Source is a preprint on a different problem, and the gain is runtime.

### R4-7: Weighted (inadmissible) A* or layer-aware bound in the 3D maze
- Source: AIR §III.A footnote (its lookahead is "not strictly admissible") and Table II (map lookahead improves delay by 9%, wirelength by 2%, with length-scaled base costs also route time 0.89).
- Mechanism: scale the heuristic by w > 1 (bounded suboptimality) or add a layer-change lower bound to the Manhattan bound.
- Evidence: FPGA; not global routing. Our Part 150 measured that admissible pruning does not remove the near-tie flood, so a weighted heuristic is the only variant that would change expansions there; **our history file shows no test of a weighted heuristic (narrow grep)**.
- Stage touched: region stage and slow tier maze search.
- Cheapest test: run the region stage on newblue4 with w = 1.1 and 1.25 on the heuristic (a one-line change behind a setting, with the self-test and `e2e_settings.py` check required by CLAUDE.md), compare overflow and fallback expansions with Part 140's 45.77e9 (box cap 200) or 20.33e9 (box cap 100) baseline.
- Effort: low.
- Confidence: low. It trades exactness for speed; the project's ranking is overflow first, and the per-search loss of route quality is unknown.

### R4-8: High-fanout net search from nearby route only (AIR "nearby routing")
- Source: AIR §II.B.
- Mechanism: for nets with many pins, put only the parts of the existing tree spatially near the target onto the search heap; fall back to the whole tree when no path is found.
- Evidence: Titan benchmarks, high-fanout nets are 12-34% of route time; this change alone 25% less route time at 1.03x critical path delay (Table I). FPGA, not global. Full text opened: yes.
- Stage touched: maze stage for nets above a pin count; relevant for ISPD 2024 and 2025, where giant nets are routed (they are left unrouted on 2008).
- Cheapest test: profile (Instruments, as the project requires) the share of region-stage time spent in nets above about 64 pins on one 2024 design (mempool_cluster or a mid design); if under 5%, stop.
- Effort: low for the measurement; medium for the change.
- Confidence: low-medium that time is saved; low that it changes score.

### R4-9: Order-preserving dependency-graph scheduler (Han et al. 2011)
- Source: Han, Ancajas, Chakraborty, Roy, ICCAD 2011, http://dbancajas.github.io/files/iccad2011.pdf (§V).
- Mechanism: colour tiles by the highest-priority subnet whose region covers them; dispatch the subnets that own all their tiles together; recolour after they finish; sequential routing order is preserved, so the result is deterministic and equal to the sequential result (stated, not tested by me).
- Evidence: ISPD 2007/2008, overflow-free designs only: 3.34x over NTHU-Route 2.0 with 4 CPU threads, 3.96x with GPU, wirelength +1.1%; GTX 470 and a quad-core; "rarely more than 30 concurrently routable nets". Full text opened: yes.
- Stage touched: threaded region and slow stages (W9 owns the comparison with our coloured batches).
- Cheapest test: none beyond W9's: compare number of concurrently dispatchable nets per round under our bounding-box colouring versus the dependency-level scheme on adaptec1 and newblue1 (counts only, no routing change).
- Effort: low for the count.
- Confidence: low-medium (the result is old and on easy designs; useful as an ordering-preserving scheme because our standard demands byte-identical output at any thread count).

## Items that did not yield cards
- RWRoute `share(n)` division: equivalent to our multi-source growth from the whole tree.
- AIR dynamic bounding box, per-piece rip-up: already in the router (Parts 138, 67).
- AIR's map lookahead: constructed for heterogeneous wires; Part 150 measured the limit of admissible heuristics.
- GAMER: cannot be assessed without the paper.
- SSDO closed-form per-mover bisection: for a max objective only.
- POP random partition: gives primal solutions only; cannot help the bound.
- MEDUSA, RL-Ripper, HubRouter, LHNN: no result against a strong classical global router on official unmodified inputs that I could verify; HubRouter reports no gain over its classical reference; MEDUSA and RL-Ripper abstract-only.
- Co-optimization items: not testable without placement control (listed above).

## Summary for the report writer
1. SMORE and SSDO both read in full. Their transferable parts are a diverse MW-built candidate set (SMORE) and bottleneck-ordered coordinate updates with a balance tie-break (SSDO). They map onto our rounding and the fractional master but cannot help Part 275's bound, whose obstacle is exact pricing of nets above 7 pin nodes.
2. FPGA ideas were mostly already present in our router (Parts 67, 138, 150); AIR's novel parts for us are high-fanout nearby search, a weighted heuristic and multi-convergence timing rip-up, all small; the only parameter-level transferable fact is HUS's 2 -> 1.1 and 1 -> 2.
3. GPU on ISPD 2008: only Han et al. 2011 (easy designs; the GPU added about 0.6x on a 3.34x CPU gain). GAMER stayed unreachable.
4. No learned global-routing item verified at 5% or more over a strong classical baseline on unmodified official inputs; the one learned item at that size (per-iteration weight schedule, 1.56x runtime) is detailed routing and a preprint.
5. Contest write-ups: ISPD 2018 and 2019 winners identified from the contest pages; the pin-access reservation (R4-1) is the cheapest transferable test.
