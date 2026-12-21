# W8: Neighbouring fields that solve the same structure as global routing

Written 2026-12-20. Scope: FPGA routing, traffic engineering (TE), PCB/detailed routing, 3D-graphics and road-network path acceleration, placement-routing co-optimization. W9 (parallel schemes) is deliberately not covered except where a card is also a negotiated-congestion idea. Out of scope: ISPD 2027. Reminder for any write-up: contests' "blind"/"hidden" designs were not held out from us. I did not read the GPT-6 or Gemini texts.

## Coverage log

Depth key: **FT** = full text fetched (read through the WebFetch tool, which summarizes, or by extracting the PDF with Ghostscript and grepping); **FT-partial** = fetched but only part of the text was read (stated); **snippet** = seen only in search-result text or an abstract, **unverified** beyond that.

Queries run (WebSearch, 15 distinct): FPGA connection-based negotiated congestion / PathFinder / VPR; RWRoute timing-driven partial routing; multiplicative weights TE / oblivious routing / SMORE; ISPD 2019 detailed routing winners; routability-driven placement with global-routing feedback; AIR router (Murray); CRoute connection-based (Vansteenkiste); VPR router lookahead; customizable contraction hierarchies (changing weights); PathFinder convergence/schedule theory; Potter FPGA 2024; POP / NCFlow / Teal TE partitioning; detailed-routing-aware global routing feedback.

Opened (FT or FT-partial):
- Parallel FPGA router, GLSVLSI 2024, https://arxiv.org/html/2407.00009v1 (FT, via fetch summary).
- SMORE, NSDI 2018, https://www.cs.cornell.edu/~praveenk/papers/smore-nsdi18.pdf (PDF extracted with Ghostscript; I read the path-selection description, the results paragraphs and Table 1 context, not every section; FT-partial).
- Dr. CU, ICCAD 2018 (Chen, Li, Yu et al.), https://baloneymath.github.io/files/ICCAD18_dr.pdf (extracted; read abstract, contributions, pin access, multithreaded scheme; FT-partial).
- GOALPlace, https://arxiv.org/html/2407.04579v1 (FT via fetch summary).
- DiffRouter, FCCM 2026, https://arxiv.org/pdf/2610.33510 (extracted; read abstract, intro, setup, results text; FT-partial).
- SSDO "A Fast Solver-Free Algorithm for Traffic Engineering", https://arxiv.org/html/2504.04027v3 (first 100,000 of 126,495 characters read; FT-partial).
- Customizable Contraction Hierarchies, https://arxiv.org/html/1402.0402 (first 100,000 of 181,786 characters; the experiments were in the unread part; FT-partial).

Seen in search results only (snippet; **unverified** beyond what the snippet says): AIR (ASP-DAC 2020, https://www.eecg.utoronto.ca/~kmurray/air/aspdac2020_air.pdf; the PDF fetch returned 404 and a curl returned an HTML page, not the paper), CRoute (FCCM 2019), the connection-based router of Vansteenkiste et al., RWRoute (TRETS 2022), the parallel connection-aware bounding-box router (https://dx.doi.org/10.1145/3406959), Potter (ICCAD 2024; page returned 403 to fetch; abstract numbers come from the search snippet only), POP (SOSP 2021; the PDF returned only compressed bytes), NCFlow, Teal, Kulfi, SimPLR, RoutePlacer, GRADPlace, TRADER, TritonRoute, RouteNet, PathFinder lecture notes, the VTR router-lookahead docs.

Not reachable / failed: AIR PDF and slides (404); Potter HKBU page (403); AMiner page (load error); POP PDF text.

Not covered: ISPD 2018/2019 contest-winner write-ups (the search did not return a winner list, and I did not find the contest papers; claims about winners are therefore absent, not negative); PCB autorouters (Freerouting, TopoR and similar) were not searched; ray-tracing acceleration (BVH, SAH builds) was not searched (Part 267 already closed a ray-tracing escape stage); FPGA work after mid-2025 other than DiffRouter was not searched; the Titan23 / VPR 9 router details; PathFinder convergence theory (one search, nothing rigorous found). Parallel schemes are W9.

Date note: arXiv IDs 2610.xxxxx and 2608.xxxxx are consistent with the present date (2026-12); DiffRouter's PDF carries an FCCM 2026 notice and DOI, so I treat it as real.

## Idea cards

Fields per brief 6B. "Unmodified official inputs" refers to the source's own benchmarks, since none of these report on ISPD global-routing designs. Router stage names follow CLAUDE.md. Every "cheapest test" is a proposal; nothing was run. Stage 2 must cross-check each against HISTORY_COST_SWEEP.md (I only used the brief's list of tried ideas).

### W8-1: Connection-level (not net-level) rip-up and reroute with per-connection bounding boxes
- Source: Vansteenkiste, Bruneel, Stroobandt, connection-based FPGA router (snippet only); CRoute, Vercruyce, Vansteenkiste, Stroobandt, FCCM 2019 (snippet only); parallel version with connection-aware bounding boxes, ACM TRETS, https://dx.doi.org/10.1145/3406959 (snippet only); the 2024 parallel router above also decomposes nets into two-pin connections and lets connections of one net share nodes (FT).
- Mechanism: split each multi-pin net into two-pin connections; on a congested iteration reroute only the connections that touch overused resources; give each connection its own bounding box. In the 2024 router, a cost "share" term lets sibling connections reuse the net's existing nodes.
- Evidence: the search results say the connection-based approach saves runtime because congested connections are rerouted instead of nets, and report 6.1x over serial VPR 7.0.7 with 8 threads for the connection-aware bounding-box variant. Baseline is VPR 7, which is a weak, old baseline. Benchmarks: VTR/Titan23 FPGA designs, not routing-contest inputs. Full text opened: no (snippet). Quality cost not read.
- Transfers because: our maze stage reroutes "nets still overflowed" and the box grows per net; in a global router a net is a Steiner tree whose overflowed two-pin edges are often a few of many. Rerouting only the overflowed tree edge (keeping the rest) is the same structure.
- Stage touched: maze/region stage, slow tier, per-net box growth.
- Cheapest test: check first whether pd39route already reroutes per tree edge (CLAUDE.md says the maze stage does "real per-tree-edge shortest-path search", so this may already exist; **unverified** which unit is ripped up). If it rips whole nets, add a mode that rips only edges whose path crosses overflow, keep the rest as zero-cost sources, on adaptec1 and newblue1 under the standard 2008 flow; compare total overflow and runtime.
- Effort: low if per-edge rip-up is not yet there, nil if it is. Confidence: low (evidence is a snippet against a weak baseline; may already be done).

### W8-2: Lazy / incremental routing: reuse routes that are not congested, reroute only on changed cost (AIR)
- Source: Murray, Zhong, Betz, "AIR: A Fast but Lazy Timing-Driven FPGA Router", ASP-DAC 2020, https://www.eecg.utoronto.ca/~kmurray/air/aspdac2020_air.pdf. **Snippet only; the PDF was not retrievable.**
- Mechanism (from the search summary, not the paper): solves routing "lazily" to minimize work, built on PathFinder as in VPR. A patent snippet says VPR 8 adopted the incremental method.
- Evidence: the search summary reports 7.1x faster route time, 15% less wirelength, 18% lower critical-path delay against VPR 7. Baseline is the old VPR 7 router, not the strongest. Unmodified official inputs: not checked. Full text opened: no.
- Transfers because: our flow's cost is dominated by repeated rip-up of nets whose route did not change in effect; skipping a reroute when no edge cost on the current route has risen is the same idea as our selective rip-up.
- Stage touched: rip-up selection in the pricing loop.
- Cheapest test: none until the paper is read. Reading AIR (or VPR's incremental-reroute code) is the first step; ask whether it differs from "reroute only overflowed nets".
- Effort: unknown. Confidence: low. Flag: the 7.1x claim is **unverified** here.

### W8-3: Pre-computed lookahead map for A* in a congestion-priced graph (VPR router lookahead)
- Source: VTR docs, "Router Lookahead", https://docs.verilogtorouting.org/en/latest/api/vprinternals/router_lookahead/ (snippet of search result only; I did not open the page).
- Mechanism (from snippet): the map lookahead precomputes delay and congestion cost of travel relative to a start tile, replacing a formula that assumes uniform wire types. The older lookahead assumes a minimum number of same-type wires.
- Evidence: no gain figures seen. Full text opened: no.
- Transfers because: CLAUDE.md already uses a Manhattan A* heuristic that ignores layer. A tabulated lookahead could account for layer-direction constraints, via cost and blocked layers (which the Manhattan bound ignores), making A* stronger on 3D graphs and wide boxes. It must stay admissible so routes are byte-identical, which would give a free correctness check.
- Stage touched: maze search heuristic ("wall-aware search heuristic" exists; so this is a variant).
- Cheapest test: per design, tabulate exact shortest cost with no congestion (base lengths plus via cost) over (dx, dy, layer-in, layer-out) from a tile-translation-invariant sample, use it as the A* heuristic; compare node expansions and runtime on a fixed set of nets with identical routes. A speedup under 5% means stop.
- Effort: medium. Confidence: low (no figure seen; the "wall-aware heuristic" may already capture much).

### W8-4: Customizable preprocessing for shortest paths when edge costs change every round
- Source: Dibbelt, Strasser, Wagner, "Customizable Contraction Hierarchies", SEA 2014, https://arxiv.org/html/1402.0402 (FT-partial: the experiments section was not read).
- Mechanism: three phases. (1) order vertices by nested dissection using only the unweighted topology; (2) a fast "customization" step recomputes upward/downward weights when the metric changes; (3) queries run on the customized hierarchy. The paper names changing edge weights (traffic, user preferences, game maps with buildings that appear) as motivation.
- Evidence read: qualitative claims only (query times below original CH for travel distance; slightly better queries but slower customization than Customizable Route Planning). I did not read speedup numbers, so **the gain is unverified**; the road-network sizes were in the unread part, apart from a statement of 10^7 vertices and treewidth about 10^2.
- Transfers because: our prices change after every round, so any metric-dependent preprocessing is rebuilt each round; CCH is built for exactly that.
- Why it may NOT transfer: a grid with 6 layers is not a road network; the per-round change touches most edges near congestion; our maze searches are box-bounded and A*-accelerated already, so the base cost is small. Ours are many short searches on a graph whose changed fraction per round is unknown.
- Stage touched: maze search backend.
- Cheapest test: measure first. Per round, what fraction of edge costs changed and what fraction of maze runtime is relaxation inside boxes (Instruments, as the project requires). If the changed fraction is high and boxes are large (box margin 48+ per Part 51), a customization of a coarse tile-level overlay could give long-hop jumps. Otherwise drop.
- Effort: high. Confidence: low.

### W8-5: Semi-oblivious two-phase routing: fix a diverse path set by Räcke-style trees, then re-weight on the fixed set
- Source: Kumar et al., "Semi-Oblivious Traffic Engineering: The Road Not Taken" (SMORE), NSDI 2018, https://www.cs.cornell.edu/~praveenk/papers/smore-nsdi18.pdf (FT-partial; PDF text extracted).
- Mechanism: choose paths per source-destination pair offline from a distribution over low-stretch routing trees (Räcke / FRT construction; the paper builds a sequence of trees by an iterative reweighting where edges used by earlier trees become more costly, so the ensemble is diverse and low-risk). Then, as demand changes, solve a small LP that minimizes maximum link utilization over only those paths.
- Evidence read in the PDF: on a large content provider's WAN (LBN), max congestion is within 16% of optimal on average (41% worst case) for SMORE; plain oblivious routing is within a factor of 2; k-shortest paths plus a multicommodity-flow LP (KSP+MCF) needs 8x as many paths as SMORE for similar performance; with a link failing every hour, SMORE stays within 18% of optimal on average (71% worst). Baselines include optimal MCF, KSP+MCF, FFC, CSPF and ECMP, so the baseline set is strong. Inputs are the authors' own production topologies and traffic (not public). Full text partly opened. The Facebook research blog (search result, unopened) says no practical semi-oblivious deployment at scale was known to its authors in 2018.
- Transfers because: our column-generation residue repair builds candidate routes on demand. SMORE says that a small, diverse, pre-chosen candidate set plus a re-weighting step reaches near-optimal congestion; the path set quality, not the optimizer, is the lever. The tree-ensemble construction is a concrete recipe for the candidate set.
- Why it may not: SMORE routes fractional splits of many flows over few paths; we need one tree per net, integral. The LP step is replaced by our rounding pipeline (random-walk rounding exists).
- Stage touched: column-generation candidate pool; the random-walk rounding of a fractional solution; per-net candidate seeding.
- Cheapest test: for the residue-repair LP/IP on newblue1 and bigblue4 residues, add candidates produced by routing each overflowed net against prices from a few random tree-embedding perturbations (multiply edge cost by a random factor from a distribution, 4-8 draws) and compare the fractional lower bound reached and the integral overflow after rounding with the current pool, over several seeds. Gain must be 5%+ in residual overflow.
- Effort: low-medium. Confidence: low-medium (strong result in TE; unclear transfer to integral trees; the cost-perturbed candidate pool is a cheap proxy, not the tree construction itself).

### W8-6: Decouple a problem into per-demand coordinate subproblems with a closed-form / binary-search solver (SSDO)
- Source: "A Fast Solver-Free Algorithm for Traffic Engineering" (Sequential Source-Destination Optimization), https://arxiv.org/html/2504.04027v3 (FT-partial: 100,000 of 126,495 characters).
- Mechanism: split TE into one subproblem per source-destination pair; each adjusts only its split ratios with others fixed, solved by a Balanced Binary Search Method (about 20 iterations at threshold 1e-6) instead of an LP. Each round only demands whose paths cross the currently most-utilized edges are chosen; stop when max-link-utilization improvement is below a threshold; supports hot start from another method's solution and early termination.
- Evidence read: on Meta data-center topologies (up to 367 nodes, 134,322 edges) with a four-path limit, 92% less time than the exact LP with under 1% error; POP's maximum link utilization is 2.44x SSDO's on the ToR web topology; LP over all paths fails within 45,000 s while SSDO finishes in 165 s on all-path Meta WEB. Baselines: Gurobi LP, POP (k=5), DOTE-m, Teal (NCFlow discussed but not evaluated). Own implementation, Python, CPU. Authors admit a small gap from "deadlock" stops; the guarantee covers max link utilization only.
- Transfers because: it is block-coordinate descent on the most congested resources, selecting the movers by congestion, with a hot start. That resembles our selective rip-up; the novel parts are (a) the per-mover subproblem solved exactly by bisection on the bottleneck, and (b) hot-starting from another solver's result. For nets with a fixed small candidate set it gives a minimum-max-congestion split without an LP.
- Stage touched: residue repair over candidate routes (replaces or pre-solves the integer program/LP); also the fractional bound solver (Part 213).
- Cheapest test: on the column-generation instances already built, run a bottleneck-bisection coordinate pass on the fractional variables from the existing LP optimum and compare solve time and objective with the current LP; if equal objective at less than half the time, adopt for the bound.
- Effort: medium. Confidence: low-medium (strong baselines in TE, but TE's objective is a single max, ours is sum of overflows).

### W8-7: Overlap-tolerant parallel routing with recursive partitioning, and a hybrid history update
- Source: GLSVLSI 2024 router (FT) https://arxiv.org/html/2407.00009v1; Potter, ICCAD 2024 (search snippet only; HKBU page 403).
- Mechanism (FT paper): recursive partitioning ternary tree: nets crossing a cutline go to a middle subtree routed first (blocking), left and right subtrees run in a thread pool. A "hybrid updating strategy" (HUS) for congestion cost; ablation: without HUS, mlcad_d181_lefttwo3rds is about 4.5x slower and two designs lose over 16% wirelength; replacing the ternary tree with a binary tree costs about 14% runtime. Result: average runtime ratio 1.00 vs Vivado 2.04 and RWRoute 2.10; wirelength ratio 1.00 vs 1.31 and 1.03 (13 FPGA24 designs, 16 threads, three runs averaged, Vivado in non-timing-driven mode). The paper gives no waiting-time figures (the middle-subtree barrier is unmeasured). Potter's snippet: 12x over RWRoute, 8x over Vivado (unverified).
- Transfers because: the HUS idea (change how congestion cost is updated) is the only part tied to negotiated congestion; the partitioning is W9's.
- Stage touched: price update in the pricing loop; W9 covers the rest.
- Cheapest test: the paper does not state the HUS rule numerically (the HUS threshold is not given in the text I read), so we cannot copy it; read Potter or the code first. Hand to W9 for the partitioning.
- Effort: unknown. Confidence: low.
- Flag: the 2024 contest is non-timing-driven and "runtime-first"; the winner score is 0.9 x runtime + 0.1 x critical-path wirelength, so quality is not what it was tuned for.

### W8-8: Differentiable (Lagrangian-relaxed, flow-based) routing in FPGAs
- Source: Gao, Xiong, Wang, Pan, "DiffRouter", IEEE FCCM 2026, https://arxiv.org/pdf/2610.33510 (FT-partial).
- Mechanism: per-net continuous routing variables on a pruned routing-resource graph; minimizes wirelength with connectivity and congestion enforced as relaxed (Lagrangian) terms, using a graph-Laplacian formulation of flow conservation, by gradient descent on GPU; then projects the continuous solution to a legal route. Preprocessing prunes resources per net to a box.
- Evidence read: on FPGA 2024 benchmarks (28 circuits, xcvu3p): about 5x faster than RWRoute with 5.3% lower critical-path wirelength; about 2x faster than Vivado with 42.6% lower critical-path wirelength; 18.2% less runtime than Potter, which it calls the strongest academic baseline. Vivado failed on three designs. The routing stage is GPU-accelerated (about 50x for that stage) but post-processing is the largest part of the runtime. Version 2 corrects the total-wirelength table (correction notice). Total wirelength is lowest among open-source routers; Vivado is lower on designs it routes successfully (as read; I did not fully read the table).
- Transfers because: it is the same pipeline our own DGR/lineage (W2/W6 own this) uses; an FPGA result adds a second field's evidence that projection from a continuous solution is the slow part.
- Stage touched: none directly; informs the fractional-solution rounding step (random-walk rounding).
- Cheapest test: none new. Pass to W2/W6; note that the post-processing dominating runtime matches our experience that rounding is the costly step (unverified for our router).
- Effort: high. Confidence: low for us.

### W8-9: Pin-access selection as bipartite matching / maximum independent set
- Source: Chen, Li, Yu et al., "A Multithreaded Initial Detailed Routing Algorithm Considering Global Routing Guides", ICCAD 2018 (Dr. CU), https://baloneymath.github.io/files/ICCAD18_dr.pdf (FT-partial).
- Mechanism: choose pin access points ("hit points") per pin; remove conflicting candidates by formulating a maximum independent set on a bipartite conflict graph, solved exactly via König's theorem and Hopcroft-Karp matching in O((V+E)sqrt(V)). Grows the candidate set when no valid point exists.
- Evidence: the paper's abstract says its router beats the top three 2018 contest winners, whose costs are 23%, 52% and 1224% higher than its own. That compares the full router, not pin access alone; no isolated gain figure for the pin-access step was read. ISPD 2018 official benchmarks (including hidden cases), authors ran the contest scorer. Only partly opened.
- Transfers because: in our records, remaining overflow sits beside crowded pin tiles (Part 267 result as given in the brief). When many pins share a tile, deciding which pin leaves by which side/layer is an assignment problem; an exact matching gives a lower-conflict starting state than greedy.
- Why it may not: global-routing pin tiles carry only a count and no geometry; unless our router has per-pin escape choices, the structure is absent. Part 267 may already cover pin-tile pressure.
- Stage touched: pin-tile handling at initial 3D assignment; layer assignment's pin-via stack.
- Cheapest test: for newblue1, count pin tiles whose pin demand exceeds capacity of the surrounding edges (the lower bound on overflow from pins alone). If that bound is a large share of the remaining overflow, test a matching-based assignment of pin layers; if small, stop.
- Effort: medium. Confidence: low.

### W8-10: Detailed-router history/negotiation with a global-guide penalty (guide honoring)
- Source: same Dr. CU paper (FT-partial).
- Mechanism: the detailed router's cost includes an out-of-guide penalty (wires and vias outside the guide add score), with a negotiation-based track assignment whose cost has wirelength, overlap, blockage and history terms, weights varying per iteration; routes disjoint nets in parallel without seeing each other's results and updates history after each iteration (also W9).
- Transfers because: this gives a statement of how a downstream stage would use our guides, which matters for ISPD 2024/2025 score only if the contest scores via detailed routing (unverified for our contests; the 2025 contest uses OpenROAD in the loop).
- Cheapest test: none for global routing alone. Listed for completeness; low value.
- Confidence: low.

### W8-11: Placement-routing feedback: learn per-cell targets from one post-route result (GOALPlace)
- Source: GOALPlace, https://arxiv.org/html/2407.04579v1 (FT via fetch).
- Mechanism: derives per-cell density targets from one commercial post-route result, shrinks them with an empirical-Bayes (James-Stein) step, enforces them by cell-width inflation during placement; no congestion estimation loop.
- Evidence: up to 10x fewer DRC violations (MemPool 2651 -> 142-210); about 5% wirelength reduction; max congestion improved 11.1% on a 5nm industrial design (not public). Baseline: AutoDMP; RePlace's routability flow failed to converge and was not usable as baseline. Overflow figures were not systematically reported. Public TILOS benchmarks, but not routing-contest inputs.
- Transfers because: the idea "use the router's own result as the feedback signal instead of an estimate" mirrors the routability check that may return to placement (CLAUDE.md's "one arrow not in the diagram"). But our inputs are fixed placements (ISPD contest files), so this cannot be tested in our setting.
- Stage touched: none (placement is not ours to change). **Not testable on our inputs; listed to answer the co-optimization question.**
- Confidence: n/a.

## Findings that did not yield cards

- Routability feedback from placement (SimPLR, RoutePlacer, GRADPlace, IPR): search snippets only, not opened. All of them act on placement; our inputs fix placement. Not testable here.
- PathFinder schedule theory: one search found no rigorous convergence bound for the present-congestion / history schedule. The 2024 parallel-router paper (FT) states that the growth rate of the present-congestion term causes net-order dependence and that the original PathFinder can be improved by updating the history cost alone (the snippet quotes factors of 1 and 5; the paper text I read did not confirm that). This echoes, and does not extend, our Parts 59-60 (present-demand pricing with history). **No new card.**
- Teal and learned TE (snippet only): a DeDe paper snippet reports Teal near 89% satisfied demand in about a second on GPU and POP-16 at 87.4% — different setups give different rankings, so TE speedup claims are fragile. That is W6's domain.
- ISPD 2018/2019 contest winners: no winner list was found, so no claim.
- 3D-graphics ray tracing: not searched; Part 267 closed the escape-stage version.

## Summary for the report writer

1. The strongest evidence found in these fields is not the FPGA speedups (all measured against VPR 7, RWRoute or Vivado, on different problems) but two ideas with strong baselines in TE: a diverse pre-chosen candidate set re-weighted afterwards (SMORE, W8-5) and congestion-selected coordinate subproblems solved by bisection with hot start (SSDO, W8-6). Both map onto our residue-repair stage, where column generation, rounding and the fractional bound already live.
2. FPGA claims for connection-level rerouting and lazy rerouting (W8-1, W8-2) were not verified past search snippets, and may already be in our maze stage.
3. Two cheap measurements before any code: pin-tile pressure share of the remaining overflow (W8-9), and fraction of cost changed per round vs. maze runtime (W8-4).
4. Placement-feedback ideas cannot be tested on fixed-placement contest inputs.
