# W3: Steiner tree construction since 2024 (brief question 5)

Written 2026-12-20. Depth: a first, shallow pass (about 14 tool calls). Most items were read through a page-summarizing fetch tool, not a full-text read. Treat every number as "as reported by the fetch tool's summary of the source", and confirm in the paper before it goes in a ranked card. Brief section 5 requires full-text confirmation for any top-15 idea; **none of the cards below meets that bar yet**.

## Coverage log

Queries run (WebSearch, standard mode):
1. "Steiner tree construction global routing 2025 arXiv"
2. "GPU rectilinear Steiner minimum tree FLUTE successor 2025"
3. "timing-driven Steiner tree PD-II SALT shallow-light 2024 2025 routing"
4. "differentiable Steiner tree learning congestion-aware global routing 2025"
5. "NeuralSteiner ISPD 2008 benchmarks overflow results global routing Steiner learning GitHub"
6. "Steiner tree approximation algorithm improved ratio 2025 breakthrough rectilinear parameterized"
7. "timing-driven routing tree Pareto wirelength delay 2025 ICCAD DAC ISPD shallow-light Steiner obstacle-aware"

Opened (web page converted and summarized by the fetch tool; none read in raw full text by me):
- Held & Perner, arXiv 2503.04419 (HTML v1): sections on algorithm, tables, limitations summarized. Closest to a full read.
- Guo, Kong, Feng, arXiv 2503.07268 v3 (HTML): first 100,000 of 106,292 characters read; the last 6,292 not read.
- NeuralSteiner NeurIPS 2024 poster page (abstract only).
- arXiv abstract pages: 2503.02319, 2407.03792, 2305.03381, 2610.28246 (abstract only).

Fetched but unreadable (PDF returned as binary; no text extracted; no pdftotext on this machine): arXiv 2607.17005 (metadata only: title, author, date), arXiv 2503.02319 PDF, PatLabor PDF. PDFs are saved under `/Users/bobboyd/.claude/projects/-Users-bobboyd-Code-Global-Router/bb23c869-4e6a-4f9e-8349-2fecac97c1a9/tool-results/` (`webfetch-1797789970334-gdysq2.pdf`, `webfetch-1797789970306-493ejx.pdf`, `webfetch-1797790013925-53b1un.pdf`) for a later read with a PDF tool.

Seen in search results only, not opened: DGR (DAC 2024; the snippet states it selects Steiner trees and 2-pin paths together via Gumbel-Softmax; W2 should cover it); DRG-3D (ASP-DAC 2026, NVIDIA); GPU FLUTE (ICCAD 2022, Guo et al.; before the date window); SFP (Fallin, Kothari, Burtscher; PDSEC 2022); GAT-Steiner (arXiv 2407.01440); OASALT (ISEDA 2025 per a search result); PatLabor (venue unconfirmed); SALT (ICCAD 2017 / TCAD 2020); PD-II (ICCAD 2018 / Fast Steiner-tree line); Gupta & Traub Steiner forest preprint (arXiv 2511.18460) and Ahmadi et al. Steiner forest below 2 (arXiv 2504.11398).

Not covered: OpenROAD / CUGR 2.0 / other open routers' actual Steiner code (which topology generator each uses and whether it changed); FLUTE-successor candidates beyond those listed (e.g. any "FLUTE 4"-like lookup-table work); congestion-aware RSMT before 2024 (e.g. the cited HubRouter line); Arora-scheme implementations (NN-Steiner); parameterized-algorithm results for rectilinear Steiner trees (the one search found nothing: absence is **unverified**, scope = one query).

Contest-set statement (brief section 5): the contests' "blind"/"hidden" designs were not held out from this project; nothing here changes that.

## Key question 1: new constructions reporting gains on official benchmarks, and how a router uses them

### Takeaway
Almost nothing in 2024-2026 reports a Steiner-construction gain on an *unmodified official* routing benchmark with a named router. The strongest, Held & Perner (DAC 2025), uses proprietary 5 nm chips and an unnamed router, and its gain over Prim-Dijkstra is about 1% on timing totals. The obstacle-avoiding flow of Guo et al. uses *modified* ISPD 2024 inputs. NeuralSteiner names no contest suite on its summary page.

### Cited Findings
- Held & Perner (arXiv:2503.04419, March 2025; search result says DAC 2025): cost-distance Steiner tree, which minimizes congestion cost plus weighted source-to-sink delay under a linear delay model, as the Lagrangian subproblem of timing-constrained global routing, with a delay penalty per bifurcation. Randomized Kruskal-like merging; expected O(log t) approximation; runtime O(t(n log n + m)), a factor t better than Meyerson et al.'s O(t²(n log n + m)). Enhancements (component discounting, A*, two-level heap, Steiner vertex placement) weaken the guarantee. — [arXiv HTML](https://arxiv.org/html/2503.04419v1) (read via summarizing fetch, not raw full text; the DAC venue is from a search snippet, [search result](https://www.arxiv.org/abs/2503.04419))
- Same paper, benchmarks: cost-distance instances extracted from timing-constrained global routing on eight proprietary 5 nm chips (c1-c8, about 50k to 941k nets). Not an official public benchmark. Single-run numbers, no variance. — [arXiv HTML](https://arxiv.org/html/2503.04419v1)
- Same paper, tree level, average cost excess over the best of four methods, with bifurcation penalty: L1 4.85%, SL 3.57%, PD 2.49%, CD 1.34%; for nets with at least 30 sinks: PD 7.07%, CD 3.30%. For 3-5 sink nets CD is slightly worse than L1. — [arXiv HTML](https://arxiv.org/html/2503.04419v1)
- Same paper, full-chip totals with penalty: PD TNS -7.91M ps, WL 45.93 m, vias 33.07M, ACE4 89.68%, 6:08:24; CD TNS -7.83M ps, WL 46.35 m, vias 32.91M, ACE4 89.25%, 6:05:44. So CD vs PD: about 1% better TNS, about 0.5% fewer vias, about 0.9% more wirelength, runtime about equal. Overflow is not reported (ACE4 is the congestion measure). Without the penalty, CD wirelength is about 3% above PD. — [arXiv HTML](https://arxiv.org/html/2503.04419v1)
- Guo, Kong, Feng (arXiv:2503.07268, v3 Sept 2025): rule-based obstacle-avoiding RSMT. Run FLUTE ignoring obstacles, legalize nodes inside obstacles, update obstacle-crossing edges by rule (three enhancement rules, keep the shortest), range-list structure for obstacle queries. Used in initial routing in a CUGR 2.0 style flow (OARSMT, then pattern routing, layer assignment, OARSMT-guided sparse maze rip-up and reroute). — [arXiv HTML v3](https://arxiv.org/html/2503.07268v3) (first 100,000 of 106,292 characters read)
- Same paper, results: global-routing inputs are ISPD 2024 circuits *modified* (macros made obstacles, 60 random obstacles added). Against "enhanced" CUGR 2.0: zero obstacle violations (enhanced CUGR about 6.5k, original CUGR 2.0 about 623k), reported 1.96% wirelength gain and 28.06% overflow reduction, vias about 2% higher, runtime 15-23% higher. The summary flagged that a normalized-overflow table seems to imply a larger reduction than 28.06%, so the headline needs checking. OARSMT-level: 10x-2700x faster than Lin et al. with about 1.14% average wirelength gain on random cases; on standard OARSMT sets it is about 4-5% longer than GSLS and Lin et al. (1.00 vs 0.95/0.96). — [arXiv HTML v3](https://arxiv.org/html/2503.07268v3)
- NeuralSteiner (NeurIPS 2024; Liu et al.): a network predicts candidate Steiner points from full-net spatial and overflow information; graph post-processing selects points and connects pins into overflow-avoiding trees. Claims up to 99.8% overflow reduction against deep generative methods, wirelength loss within 1.8%. The poster page names no benchmarks; a third-party summary says 14 public benchmarks from ISPD98 and ISPD07, and a proceedings version says 99.6%. — [NeurIPS page](https://nips.cc/virtual/2024/poster/93636); [search result with the third-party summary](https://chatpaper.com/paper/80004) (not opened by me; unverified). The baselines are learned generators (e.g. HubRouter), not a classical router or ISPD 2008 results.
- NeuroSteiner (Manchanda et al., arXiv:2407.03792, July 2024, DAC'24 work-in-progress poster): graph transformer trained on GeoSteiner labels; a wirelength estimator for placement; about 0.3% error at 60% faster than GeoSteiner, on ISPD 2005 and ISPD 2019 data. Not a router component. — [arXiv abs](https://arxiv.org/abs/2407.03792) (abstract only)
- Yang & Li (arXiv:2503.02319, March 2025): augmented bounding volume hierarchy to boost RSMT solvers; with GeoSteiner reports 5.16% length error on 1000-pin nets at 0.46 s average. The search snippet says FLUTE costs at least 2 s regardless of degree and CPU-GPU transfer is a cost. Preprint; no venue listed. — [arXiv abs](https://arxiv.org/abs/2503.02319) (abstract only; PDF unreadable). Relevant only to very large nets, which our flow handles by net skipping above 1000 pins (2008) and splitting.
- OASALT (obstacle-avoiding Steiner shallow-light tree; ISEDA 2025 per a search result): reports worst delay 15% better and wirelength 10% better against PDOARST, which is a weak, old baseline. — [OASALT PDF](https://tomqingo.github.io/files/OASALT_On_the_Construction_of_Obstacle-Avoiding_Steiner_shAllow-Light_Tree.pdf) and [HKBU record](https://scholars.hkbu.edu.hk/en/publications/oasalt-on-the-construction-of-obstacle-avoiding-steiner-shallow-l/) (search snippets only, not opened; unverified)
- PatLabor (Chen, Yao, Yin; venue and year not confirmed): computes a set of Pareto-optimal wirelength-delay trees rather than predicting PD-II/SALT parameters with a network; claims a polynomially sized Pareto frontier in expectation by smoothed analysis. — [PDF](https://chen-zhi-yang.github.io/files/Pareto_Optimization_of_Timing_Driven_Routing_Trees.pdf) (search snippet only; the PDF would not convert; unverified)
- Zhu (arXiv:2607.17005, 21 July 2026): "Provably Good Prim-Dijkstra Revisited: New Theory and a Practical Algorithm ... with LLMs"; keywords bicriteria approximation, Prim-Dijkstra. Only metadata was readable; bounds and results **unverified**. — [arXiv PDF](https://arxiv.org/pdf/2607.17005)
- DiffRMST (Huang et al., arXiv:2610.28246, 20 Oct 2026): differentiable rectilinear-MST wirelength via the Kirchhoff matrix-tree theorem, for placement; ISPD 2019; routed wirelength 3.5% below a weighted-average model; 14.7x GPU speedup over 8-thread CPU. A placement tool, not a router. — [arXiv abs](https://arxiv.org/abs/2610.28246) (abstract only)

### Inferences
- The only 2024-2026 construction aimed at the same trade-off as our router (price-shaped length against delay in a Lagrangian loop) is Held & Perner. Its gain over PD is about 1% on totals, below the 5% bar, so alone it is not a test worth running; the 3-4 point tree-level gain on nets with 30 or more sinks is the part to watch, and only matters if timing tails dominate.
- Held & Perner's gain is a property of per-sink delay weights. Our ISPD 2008 flow has no delay term; it could help only on ISPD 2025 (OpenROAD timing in the loop).
- Obstacle-avoiding RSMT (Guo et al.) addresses macro/obstacle violations that ISPD 2008 does not score (the brief's contests score overflow and wirelength); likely irrelevant, and its inputs were modified.
- None of the learned constructors reports on the official contest scoring with a named strong router: unverified that any beats FLUTE plus rip-up in a full flow.

### Gaps
- No full-text read of any paper above; no check of released code. Whether Held & Perner or Guo et al. publish code: not checked.
- DGR's tree-candidate generation and its reported gain (W2/W6 scope) not read.
- No search found a "FLUTE successor" with a lookup-table design; the GPU-FLUTE (ICCAD 2022) and SFP (2022) results pre-date the window.
- NeuralSteiner benchmark identity and whether ISPD 2008 numbers exist: unresolved (two conflicting accounts).

## Key question 2: what each method would replace or add in our router, and the cheapest test

### Takeaway
Candidates attach to the topology step only (MST Steinerization, Dreyfus-Wagner, FLUTE lookup). The most plausible add-on is a per-net topology choice by radius/length trade-off for ISPD 2025 timing nets; for ISPD 2008 the evidence offers little beyond what congestion-priced maze routing already does.

### Cited Findings
(The router's current constructions come from the brief section 2, not from a source. The statements below are my inferences, with the source for what each method does.)
- Held & Perner pitch their tree as an *alternative to computing a topology first and embedding it* (SL, PD), by building the tree directly on the priced routing graph. — [arXiv HTML](https://arxiv.org/html/2503.04419v1)
- Guo et al. build topology with FLUTE first, then repair around obstacles. — [arXiv HTML v3](https://arxiv.org/html/2503.07268v3)

### Inferences (idea cards follow)
- Card S1 below is the only one with a plausible path to a 5% gain, and only on ISPD 2025 timing metrics.
- Our maze stages already search the priced graph per tree edge, which is the same "embed while building" principle; what Held & Perner add is sink-weighted merging order and the bifurcation penalty.

### Gaps
- Whether our slow-tier already approximates cost-distance merging: needs a read of `pd39route.cpp`, which is outside this workstream's remit.

## Key question 3: recent theory

### Takeaway
No 2024-2026 improvement to the Steiner tree ratio was found; the new theory is for Steiner forest and for cost-distance trees, and none gives a new practical rectilinear algorithm.

### Cited Findings
- Cost-distance (uniform) Steiner trees: approximation improved from 2.39 to 2.05, approaching 1 + 1/√2 if the Steiner tree subproblem can be solved to arbitrary accuracy (Foos, Held, Spitzley; v1 May 2023, revised July 2025). — [arXiv abs 2305.03381](https://arxiv.org/abs/2305.03381) (abstract only)
- Steiner forest below 2 (Ahmadi, Gholami, Hajiaghayi, Jabbarzade, Mahdavi; 2 - ε with ε around 1e-11) and a dual-based local search for Steiner tree with a 1.943 guarantee mentioned as a by-product; Gupta & Traub preprint 1.994 for forest. — search snippet via [arXiv 2511.18460](https://arxiv.org/abs/2511.18460) and [arXiv 2504.11398](https://arxiv.org/abs/2504.11398) (not opened; the 1.943 figure is **unverified**, and the summary also said the best Steiner tree ratio found stays near ln 4, so the two statements are not reconciled)
- Held & Perner: expected O(log t) for the randomized cost-distance method, matching the best known. — [arXiv HTML](https://arxiv.org/html/2503.04419v1)
- PatLabor: polynomial Pareto frontier size in expectation via smoothed analysis (claim from a snippet, unverified). — [PDF](https://chen-zhi-yang.github.io/files/Pareto_Optimization_of_Timing_Driven_Routing_Trees.pdf)
- Zhu 2026: bicriteria approximation theory for Prim-Dijkstra (title and keywords only, bounds unverified). — [arXiv PDF](https://arxiv.org/pdf/2607.17005)

### Inferences
- Rectilinear Steiner trees already have a PTAS (Arora, 1996/98; background knowledge, not checked in this pass), so approximation theory is not the bottleneck; practice is.
- Bicriteria (length, radius) bounds could matter for choosing the PD gamma per net; worth a real read of 2607.17005.

### Gaps
- Parameterized rectilinear Steiner tree results: one query found none. **Unverified** absence.
- The 1.943 Steiner tree claim conflicts with the "still ln 4" baseline statement in the same search summary.

## Idea cards

Format per brief 6B. All confidence ratings reflect that no full text was read.

### S1. Cost-distance (sink-weighted) Steiner trees inside the Lagrangian loop
- Title, authors, venue, year, link: Cost-Distance Steiner Trees for Timing-Constrained Global Routing; Held & Perner; DAC 2025 (per search snippet); [arXiv 2503.04419](https://arxiv.org/abs/2503.04419)
- Mechanism: build the tree directly on the price-weighted graph by randomized Kruskal-like merging; each sink carries a delay weight; merged components get a Steiner vertex placed at a terminal chosen with probability proportional to delay weight; optional bifurcation penalty.
- Evidence: 5 nm proprietary chips, unnamed Lagrangian router; about 1% better TNS and 0.5% fewer vias than PD, about 0.9% longer wirelength; tree cost 1.34% vs PD 2.49% above best (3.3% vs 7.1% at 30 or more sinks). Unmodified official inputs: **no**. Full text: **no** (summarized HTML).
- Stage touched: topology generation for timed nets (ISPD 2025); not ISPD 2008.
- Cheapest test: on one ISPD 2025 design, replace the topology for the worst-slack decile of nets with a sink-weighted PD (parameter gamma from slack, which the router already assigns per class), compare worst slack, TNS and score over several runs; the real cost-distance method is a code change to the tree builder.
- Effort: medium (PD variant: small; full method: a new constructor plus tests).
- Confidence: low-medium. The gain on totals (about 1%) is under the 5% bar; the large-fanout subset is where a test could show more.

### S2. Pareto set of length/delay trees per net (PatLabor) or provable PD variant (Zhu 2026)
- Title, authors, venue, year, link: PatLabor, Chen, Yao, Yin, venue unconfirmed, [PDF](https://chen-zhi-yang.github.io/files/Pareto_Optimization_of_Timing_Driven_Routing_Trees.pdf); Provably Good Prim-Dijkstra Revisited, K. Zhu, arXiv 2607.17005, 2026, [PDF](https://arxiv.org/pdf/2607.17005)
- Mechanism: compute several trade-off trees per net and let the pricing loop pick (S2a); or a PD with a proven length/radius bound (S2b).
- Evidence: not read (snippets and metadata only). Full text: **no**.
- Stage touched: candidate trees for timed nets; also candidate generation for column generation (residue repair), where several topologies per net are already the currency.
- Cheapest test: read both papers first; if PatLabor can emit a small Pareto set, feed it as extra candidate topologies to the existing column-generation stage on one residue design and see whether the fractional bound or overflow moves.
- Effort: medium. Confidence: low (nothing read).

### S3. Obstacle-aware legalization of FLUTE trees (Guo et al.)
- Title, authors, venue, year, link: A High Efficient and Scalable Obstacle-Avoiding VLSI Global Routing Flow; Guo, Kong, Feng; arXiv 2025 (v3 Sept 2025); [arXiv 2503.07268](https://arxiv.org/abs/2503.07268v3)
- Mechanism: take the plain RSMT, legalize nodes in obstacles, rule-based edge repair; fast.
- Evidence: modified ISPD 2024 inputs, against a CUGR 2.0 variant, 28.06% overflow reduction claimed (internal inconsistency flagged). Unmodified official inputs: **no**. Full text: mostly (100,000 of 106,292 characters, through a summarizer).
- Stage touched: initial topology and pattern stage; only where macro obstacles are scored.
- Cheapest test: none recommended until it is shown that ISPD 2024/2025 scoring penalizes the obstacle violations that this addresses (the paper's own metric, not the contest's).
- Effort: medium. Confidence: low for our scoring.

### S4. Learned Steiner point predictors (NeuralSteiner, NeuroSteiner)
- NeuralSteiner: Liu, Zeng, Ding, Sui, Li, Bu; NeurIPS 2024; [poster](https://nips.cc/virtual/2024/poster/93636). NeuroSteiner: Manchanda et al.; DAC'24 WIP poster; [arXiv 2407.03792](https://arxiv.org/abs/2407.03792).
- Mechanism: a network proposes Steiner points (NeuralSteiner uses an overflow map as input); classical post-processing builds the tree.
- Evidence: baselines are learned generators; no stated comparison against a rip-up-and-reroute router on ISPD 2008. Unmodified official inputs: unclear. Full text: **no**.
- Stage touched: would only replace the initial topology, which our rip-up stages overwrite.
- Cheapest test: none recommended; the initial topology is not where our last overflow units sit (brief section 2; Part 267 measured a related question for escapes). A direct check would be to take our final-iteration topologies and measure how many nets still use the first-pass tree: not done here.
- Effort: high. Confidence: low.

### S5. Large-net RSMT via bounding volume hierarchy (Yang & Li)
- [arXiv 2503.02319](https://arxiv.org/abs/2503.02319), 2025, preprint. Mechanism: partition large nets with a BVH, solve pieces with a small solver. 5.16% length error at 1000 pins, 0.46 s. Abstract only.
- Stage touched: giant-net handling (we leave 2008 nets over 1000 pins unrouted; ISPD 2024/2025 giant nets are decomposed).
- Cheapest test: none; 5% length error is far above what our decomposition probably costs (unmeasured). Confidence: low.

## Notes for the report writer
- The user's question 5 asked for balance against "capacity, maximum length, proximity, other parameters in the solution metric". Held & Perner (congestion cost against weighted delay, with a bifurcation penalty) is the one source found that balances length-like cost against a constraint inside the pricing loop. No source found treats maximum length or proximity as such, and none balances a contest score directly: absence is **unverified** (7 queries).
- Next step if this workstream is extended: read 2503.04419 in raw text (done as summary only), read 2607.17005 and PatLabor with a PDF reader, and search for code releases (GitHub) for each.
