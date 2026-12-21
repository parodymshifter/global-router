# W4: Layer assignment and via handling in global routing, since 2020

Date of search: 2026-12-20. Searches were web searches; only pages that WebFetch returned readable text for count as "opened". Statement of depth is on every card. Coverage is thin (see Coverage log): one paper was read in full text (GAP-LA, HTML v2); everything else is search-snippet or abstract level and is **unverified** beyond what the snippet says.

## Coverage log

### Queries run (13 searches/fetch calls total)
1. layer assignment global routing 2021 2022 2023 via minimization GPU
2. CUGR detailed-routability-driven 3D global routing probabilistic resource model
3. GAP-LA GPU-accelerated performance-driven layer assignment
4. TILA timing-driven incremental layer assignment; COLA critical-path layer assignment
5. DGR differentiable global routing GPU layer assignment via ISPD 2024 2025
6. layer assignment global routing dynamic programming via overflow ISPD 2008 2022 2023 paper
7. COALA congestion-aware layer assignment Jiang Fang 2023 global routing
8. GAMER GPU-accelerated layer assignment Lin Wong global routing multi-layer
9. EDGE efficient detailed-routability global routing Liu Young 2023 layer assignment
10. timing-aware layer assignment via pillars OR MiniDelay OR LA-SVR global routing 2020 2022
11. DATE 2026 global router congestion-aware layer assignment GPU ISPD 2025

### Opened with readable text (full text unless noted)
- GAP-LA, https://arxiv.org/html/2507.13375v2 : opened (HTML full text, as summarized by the fetch tool's small model, not read verbatim by me).
- GANGR, https://arxiv.org/html/2511.17665v1 : opened (tool-summarized).

### Fetched but text unreadable (compressed PDF; content NOT verified)
- DGR DAC 2024 PDF https://wadmes.github.io/cv/raw/DAC24.pdf (only figure file names visible).
- CPLA DAC 2016 slides https://www.cse.cuhk.edu.hk/~byu/papers/C46-DAC2016-CPLA-slides.pdf
- CUGR DAC 2020 PDF https://cwpui.com/doc/c10.pdf (metadata only: title, DAC 2020).

### Could not be reached
- https://github.com/cuhk-eda/cu-gr (domain safety check failed).
- DATE 2026 PDF https://past.date-conference.com/proceedings-archive/2026/DATA/1157.pdf (HTTP 404 on direct fetch; only a search snippet exists).

### Seen only in search snippets / citation lists (not opened)
TILA (ICCAD 2015, TCAD 2018 TILA-S), CPLA (DAC 2016, TODAES 2017), MiniDelay (DATE 2020), VPT via-pillar LA (TCAD 2022), NCTU-GR, FastRoute 4.0, BoxRouter 2.0, DRG-3D (ASP-DAC 2026), COALA, GAMER, EDGE, Lin & Wong 2022, LA-SVR, "COLA/SOLA/APEC" (arXiv 2412.21035).

### Not covered
No full text of CUGR, DGR, InstantGR, HeLEM-GR, COALA, GAMER, EDGE, MiniDelay, VPT, TILA/CPLA. No search for wire-width/layer-range assignment papers, NVM-style layer assigners, or ISPD 2024 contest write-ups' layer assignment (W2 covers contests). No search for provable/exact layer-assignment guarantees (ILP, min-cost-flow) after 2020. No code was read. The name "NVM-style" was not identified anywhere; **unverified/unfound**. "COLA" appeared only as a snippet claim (see C-8).

## Key question 1: What do CUGR, DGR, GAP-LA, TILA, COLA and other assigners do differently from our sequence (greedy, via-cost DP, minimal-spanning-stack via cost, score-priced, critical-path-first)?

### Takeaway
GAP-LA (read) is tree-DP layer assignment like ours, but adds a look-ahead delay term, timing-based net ordering/batching and GPU execution; its actual novelty over our "critical path first" is the look-ahead and slack-bucket ordering. Everything else is unverified at depth.

### Cited Findings
- GAP-LA converts a 2D solution to 3D by tree DP; extra nodes are inserted so layer changes happen only at bends and Steiner points; delay is Elmore with a pi model. Net criticality is the count of reported critical paths through the net (more than 3 = critical; worst pin slack worse than 0.7×WNS = semi-critical); non-critical nets use a congestion-driven order. Pin weight is a logistic function of slack/WNS; an edge's weight is the max pin weight of its downstream subtree. Look-ahead cost adds w_d × (estimated upstream resistance) × (downstream capacitance), upstream resistance estimated from node distances and average unit resistance. — [GAP-LA v2](https://arxiv.org/html/2507.13375v2) (opened; tool-summarized)
- GAP-LA states a typical flow orders nets and runs a tree-DP kernel per net sequentially, with objective usually weighted overflow plus via count. — [GAP-LA v1 abstract via search](https://arxiv.org/abs/2507.13375v1) (snippet only)
- GAP-LA's related-work list names congestion-driven assigners (Lee & Wang 2008/2009; Hsu, Chen & Chang 2008; FastRoute 4.0 2009; Liu & Li 2011; NCTU-gr 2012; COALA, Jiang & Fang 2023; CUGR 2020; Lin & Wong 2022; GAMER 2023; EDGE, Liu & Young 2023) and timing-aware ones (TILA 2015; Liu 2016; Han 2017; MiniDelay 2020; LA-SVR 2022; via pillars 2022). — [GAP-LA v2](https://arxiv.org/html/2507.13375v2) (opened; list as reported by the tool, titles of those papers not checked)
- COALA assigns wires concurrently to avoid net-ordering restriction of the solution space (GAP-LA's characterization). — search snippet quoting [GAP-LA](https://arxiv.org/pdf/2507.13375) (snippet only; COALA itself not found)
- CUGR (DAC 2020, Liu, Pui, Wang, Young): works directly in 3D with a probabilistic resource model; 3D pattern routing (combining 2D pattern routing with layer assignment) then multilevel 3D maze routing with coarsening; evaluated with Dr. CU. — description from search snippets of [CUHK repo mirror](https://awesome.ecosyste.ms/projects/github.com%2Fcuhk-eda%2Fcu-gr) and title confirmed in [PDF metadata](https://cwpui.com/doc/c10.pdf); algorithm details NOT verified from the paper.
- DGR (DAC 2024): GPU differentiable router building a routing DAG forest over Steiner topologies and 2-pin paths; 2D routing requires subsequent layer assignment. — search snippet of [DAC24.pdf](https://wadmes.github.io/cv/raw/DAC24.pdf); PDF text unreadable, so unverified.
- TILA (Yu, Liu, Chowdhury, Pan, ICCAD 2015): timing-driven incremental LA with Lagrangian relaxation and min-cost network flow; includes via delay. CPLA (DAC 2016 / TODAES 2017) targets per-net critical path and says TILA approximates quadratic terms linearly. — search snippets ([TILA TCAD 2018 PDF](https://webarchive.lib.cuhk.edu.hk/20240123043000mp_/http:/www.cse.cuhk.edu.hk/~byu/papers/J28-TCAD2018-TILA.pdf), [CPLA](https://webarchive.lib.cuhk.edu.hk/20240123043000mp_/http:/www.cse.cuhk.edu.hk/~byu/papers/J24-TODAES2017-CPLA.pdf)) (not opened; these predate 2020 anyway).
- MiniDelay (DATE 2020): non-default-rule routing for critical nets, congestion assessment, "net scalpel" to cut max net delay; VPT (TCAD 2022) adds via pillars. — [DATE 2020 page](https://past.date-conference.com/proceedings-archive/2020/html/0377.html) (snippet only)
- "COLA" in a search snippet is Congestion-Constrained Layer Assignment built from SOLA and APEC. — [arXiv 2412.21035](https://arxiv.org/pdf/2412.21035) (snippet only; not opened; origin and date of COLA **unverified**)
- FastRoute 4.0's layer assignment (net/edge sorting + DP) reduced vias 13.8% on ISPD 2008 against FastRoute without its three techniques. — snippet of [search result](https://home.engineering.iastate.edu/cnchu/pubs/c52.pdf) (not opened; pre-2020)

### Inferences
- Our "critical path first" resembles GAP-LA's ordering; our Part 279 (nets ordered by critical-path count, as in GAP-LA) already covers the ordering half, so the new part is the look-ahead delay term and the slack-bucket batching. (Inference from brief section 2 and the GAP-LA description.)
- Our score-priced DP likely differs from GAP-LA's exponential overflow term only in form; unverified.

### Gaps
- Full algorithm of CUGR, DGR, COALA, GAMER, EDGE, MiniDelay, VPT not read. No "NVM-style" assigner found.

## Key question 2: Exact/provable guarantees, GPU-friendliness, and reported gains of 5% or more

### Takeaway
Tree DP is exact per net for a fixed topology and fixed edge costs (standard property; not re-verified in a source here). GAP-LA is the only GPU layer assigner found and read; its 5% gains are timing (WNS/TNS) on ISPD 2025 contest data, not overflow/vias, and its overflow is worse than two winners.

### Cited Findings
- GAP-LA GPU kernels: kernel 1 enumerates via-pair candidates per node and parent layer and picks best child candidates by look-ahead cost; kernel 2 picks the best per node; traceback by GPU-friendly BFS; nets batched as in CUGR/HeLEM-GR. Runtime ~16 s GPU vs ~35 s on 32-thread CPU (about 2.2×, over 2.6× on large cases). — [GAP-LA v2](https://arxiv.org/html/2507.13375v2) (opened)
- GAP-LA vs ISPD 2025 top three (average): WNS better by 9.9%, 0.3%, 4.4%; TNS by 4.5%, 5.4%, 2.0%; overflow 3.8% and 15.5% higher than 1st and 2nd, 35.2% lower than 3rd; vias about 21.1M vs 20.3M (1st), 17.7M (2nd), 23.6M (3rd), i.e. more vias than the first two. — [GAP-LA v2](https://arxiv.org/html/2507.13375v2) (opened)
- Applied to HeLEM-GR's topology: WNS +71.3%, TNS +49.4%, power −2.6%, congestion +27.7% (average). — same source.
- Inputs are the ISPD 2025 contest designs with a modified NanGate45 library (smaller R, C on upper layers); the tool summary says these are not unmodified originals. 12 designs, up to ~12.2M nets; blind designs were included (note brief section 5: blind/hidden designs were not held out from us). — same source.
- Ablation: removing net ordering worsens average WNS (−6.27 vs −4.96) and TNS (−59.9K vs −55.4K); removing look-ahead is a small average loss, large in some cases. — same source.
- Less than 1% of nets are critical; in case 8, optimizing 9 critical nets reaches zero slack. — same source.
- Provable/exact guarantees: GAP-LA says the 3D projection must match the input 2D solution (tree DP over fixed topology); no optimality proof for the look-ahead (heuristic estimate). — [GAP-LA v2](https://arxiv.org/html/2507.13375v2) (opened). TILA uses Lagrangian relaxation + min-cost flow (snippet only); guarantees **unverified**.
- DATE 2026 (paper identity not confirmed): maze routing then congestion-aware layer assignment; 9.5% fewer vias than OpenROAD on industrial benchmarks, wirelength comparable. — snippet of [DATE 2026 1157](https://past.date-conference.com/proceedings-archive/2026/DATA/1157.pdf) (fetch returned 404; authors, benchmarks unverified; OpenROAD baseline, not unmodified-official-benchmark evidence)
- GANGR: GPU batching for global routing on ISPD'24 designs; ~40% faster than InstantGR with 0.002% score degradation (via +0.001%, overflow +0.008%). Batching checks overlaps per metal layer independently. Does not discuss layer assignment itself. — [GANGR](https://arxiv.org/html/2511.17665v1) (opened; whether designs unmodified not stated). Only 8 CPU threads, RTX 4090.

### Inferences
- GAP-LA's 2.2× kernel speed-up is vs a 32-thread CPU implementation of itself; our layer assignment runtime share is not known here, and Part 230 found Metal pattern offload slower than CPU, so GPU LA is unlikely to pay unless LA is a large share of runtime.
- The 5% gain GAP-LA shows is a timing metric, relevant only to ISPD 2025 flow (timing_loop). On ISPD 2008/2024 (overflow/via/WL), no ≥5% layer-assignment gain was found in sources opened.

### Gaps
- No source opened reports ≥5% overflow/via/WL gain on unmodified ISPD 2008 or 2024. Exact (ILP) layer-assignment after 2020 not searched.

## Key question 3: Cheapest test on our router for each promising one

### Takeaway
Two cheap tests are worth running: (1) a look-ahead upstream-resistance×downstream-capacitance term in the ISPD 2025 layer assignment DP; (2) slack-bucket ordering/batching. Others need paper reading first.

### Idea cards (fields per brief 6B)

**C-1. GAP-LA look-ahead delay cost in tree-DP layer assignment**
- Title/authors/venue/year/link: GAP-LA: GPU-Accelerated Performance-Driven Layer Assignment; Zhao, Guo, Zhang, Lin (PKU); arXiv 2507.13375 (2025; v2 Jan 2026; venue of publication not confirmed) — https://arxiv.org/html/2507.13375v2
- Mechanism: (1) Standard tree DP picks layers per node ignoring effect on upstream delay. (2) Add w_d × R_up_estimate × C_down to a child's layer cost, R_up from node distance × average unit resistance. (3) Weights from logistic slack function; edge weight = max downstream pin weight.
- Evidence: 12 ISPD 2025 designs, contest evaluator for overflow, OpenROAD for WNS/TNS/power; vs contest top-3 and HeLEM-GR; WNS −0.3 to −9.9%, TNS 2.0–5.4% better; overflow +3.8%/+15.5% vs two winners. Inputs are contest data with modified library (not unmodified-official in the sense of the original NanGate45): modified yes. Full text opened: yes (tool-summarized HTML).
- Stage touched: layer assignment in the ISPD 2025 flow (timing_loop), critical-path-first stage.
- Cheapest test: add the term as a setting in the DP's node cost; run 2–3 ISPD 2025 designs through `gr/timing_loop.py`, compare WNS/TNS/score against standard25; several runs each. Needs STA slack per net (already in the loop).
- Effort: low-medium. Confidence: low-medium (gains are on the authors' flow; our Part 279 closed the ordering half as no gain).

**C-2. GAP-LA slack-bucket net ordering and batching (critical / semi-critical / non-critical)**
- Same source. Mechanism: critical nets (>3 critical paths) ordered first, split by halving ranges; semi-critical (<0.7×WNS) split into slack buckets; rest by congestion order.
- Evidence: ablation WNS −6.27 vs −4.96, TNS −59.9K vs −55.4K without ordering (opened, tool-summarized).
- Stage: layer assignment ordering. Cheapest test: reorder by slack bucket instead of path count; ISPD 2025 designs. Note Part 279 (critical-path count ordering) was closed negative/no gain, so the new part is only the slack-bucket split. Effort: low. Confidence: low.

**C-3. Concurrent (non-sequential) layer assignment, COALA (Jiang & Fang, 2023)**
- Link: none opened; named in GAP-LA's reference list https://arxiv.org/html/2507.13375v2. Mechanism per GAP-LA's characterization: assign wires concurrently so net order does not restrict the solution space. Evidence: **unverified** (paper not found or opened). Stage: layer assignment. Test: cannot specify until paper is found. Effort: unknown. Confidence: low.

**C-4. Via-pillar / non-default-rule timing-aware assignment (MiniDelay DATE 2020; VPT TCAD 2022)**
- Link: https://past.date-conference.com/proceedings-archive/2020/html/0377.html. Mechanism (snippet): NDR wide wires for critical nets, congestion assessment, "net scalpel" shrinking max net delay; VPT adds via pillars. Evidence: not opened; benchmarks unknown. Relevance: our design says wire width and layer range are frozen up front; NDR for critical nets resembles per-class timing strength in ISPD 2025. Test: unverified; probably not applicable unless contest models via pillars (unverified). Effort: high. Confidence: low.

**C-5. Layer-aware batching of nets for pattern routing (GANGR)**
- https://arxiv.org/html/2511.17665v1 (opened, tool-summarized). Mechanism: conflicts are checked per metal layer independently, so nets on different layers share a batch; WGAN predicts batches for ~90% of nets, greedy repair for ~10%. Evidence: ISPD'24 13 designs, 40% faster than InstantGR, score −0.002%; modified or not: not stated. Stage: our colouring of batches by disjoint bounding box (2D) and 3D pattern passes. Cheapest test, without the GAN: colour conflict graph by (bounding box, layer range) instead of box only in the joint-3D batches; compare batch count and runtime at fixed threads, check byte-identical or equal score on 2024 designs. Effort: low-medium. Confidence: low-medium (batch-count gain is plausible but our 3D pass uses all layers per net, so layer-separate conflict may not apply; unverified).

**C-6. Congestion-aware layer assignment cutting vias 9.5% vs OpenROAD (DATE 2026)**
- https://past.date-conference.com/proceedings-archive/2026/DATA/1157.pdf (404; snippet only). Baseline is OpenROAD on industrial benchmarks, not an official-benchmark comparison against strong routers. Test: unspecified. Confidence: low. Probably not worth a test until text is read.

## Overall summary for the report writer
- Only one source (GAP-LA) was read at any depth; its gains are timing gains on modified-library ISPD 2025 data and it trades overflow for them.
- Worth testing first: C-1 look-ahead term (ISPD 2025 only), then C-5 layer-split batching (speed).
- Nothing found, in sources opened, offers a ≥5% overflow/via/WL gain on unmodified ISPD 2008/2024 layer assignment. This does not show none exists: CUGR, DGR, COALA, GAMER, EDGE, TILA/CPLA PDFs were not readable or not found.
- Recommended follow-up: obtain readable text of CUGR (DAC 2020), DGR (DAC 2024), COALA, EDGE, and the DATE 2026 paper (try arXiv or the DOI), and search for ILP/min-cost-flow exact layer assignment since 2020.
