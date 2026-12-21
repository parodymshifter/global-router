# W6: Learning-based methods for global routing and congestion (brief question 9)

Date of search: 2026-12-20. "Opened in full" below means the PDF/HTML text was read by me (PDFs converted to text with Ghostscript and searched; I read the sections cited, not every page). "Abstract/snippet only" means a search-result snippet or an abstract page, so every number from it is **unverified** against the paper body. Statement required by the brief: the ISPD 2024/2025 contests' "blind"/"hidden" designs were not held out from us.

## Headline findings (read this first)

1. **arXiv 2503.07268 is not a learning paper.** It is a rule-based obstacle-avoiding Steiner tree plus a guided sparse maze stage, built into CUGR 2.0. The one learned item it mentions is a prior reinforcement-learning OARSMT agent (reference [12], Chen et al., ISPD 2022), which it says handles only small cases (12 pins, 20 obstacles). Details in Question 1.
2. **I found no learned component that replaced or tuned a strong classical global-routing search and gave a 5%+ gain, measured on unmodified official benchmarks, against a strong baseline with full rip-up and reroute.** Closest candidates and why each falls short are in the table in Question 2.
3. The only learned component I opened that was put inside a strong classical global router on the official ISPD 2008 designs is GanRoute's congestion-map estimator inside NTHU-Route 2.0 (MLCAD 2019). It reports a *small* change in overflow and wirelength and 18.8% less rip-up-and-reroute runtime on its own estimator swap. Its overflow on the hard designs (newblue3 31,050, bigblue4 160) is far above our records in `CLAUDE.md` (30,914 and 88).
4. The "differentiable" router (DGR, DAC 2024) is gradient-based per-instance optimisation with no trained model. It is the best-evidenced idea in this workstream because it beat CUGR 2.0 on overflowed edges (-23.9%) on ISPD 2019 congested cases, but it works on the 2D pattern stage only and the inputs are derived ISPD 2018/2019 cases, not ISPD 2008.
5. One 2026 paper that combines LLMs, a graph network and an overflow-attribution analyser (AlphaRoute) reports huge ISPD 2025 gains but its own ablation says the LLM and graph-network layers add essentially nothing to overflow. See Question 3.

## Question 1: What exactly does arXiv 2503.07268 (Guo, Kong, Feng) do?

### Takeaway
It is a classical, rule-based flow (no neural network, no training): FLUTE tree, then a rule-based edge repair that bends tree edges around obstacles, then pattern routing, then an obstacle-guided sparse-grid maze stage, then an obstacle-aware maze pass for any nets still crossing obstacles. Its claimed 28.06% overflow-cost and 1.96% wirelength gains are against CUGR 2.0 enhanced (the table's 28% matches plain CUGR 2.0), on ISPD 2024 designs **modified by the authors** (macros made no-cross obstacles, plus 60 random obstacles in half the cases), so they are not results on unmodified official inputs.

### Cited Findings
- Title "A High Efficient and Scalable Obstacle-Avoiding VLSI Global Routing Flow"; authors Junhao Guo, Hongxin Kong, Lang Feng; arXiv v1 10 March 2025, v3 September 2025; the arXiv page says it was accepted by ACM TODAES. — [arXiv abstract page](https://arxiv.org/abs/2503.07268) (abstract page opened) and [PDF](https://arxiv.org/pdf/2503.07268) (full text opened).
- Flow: (1) rule-based OARSMT generation starting from a FLUTE tree, updating only the edges that cross obstacles; (2) pattern routing; (3) "OARSMT-guided sparse maze routing" for overflowed nets; (4) "obstacle-aware sparse maze routing" with obstacle boundaries added to the sparse grid, for nets still violating. — [PDF](https://arxiv.org/pdf/2503.07268), Sections 3-5 (full text opened).
- Learning appears only in related work: reference [12] (Chen et al., "A Reinforcement Learning Agent for Obstacle-Avoiding Rectilinear Steiner Tree Construction", ISPD 2022) "explores machine learning, employing a reinforcement learning algorithm to generate tree structures for small cases (12 pins, 20 obstacles) within limited runtimes"; the authors say their method beats it in speed on large cases. — [PDF](https://arxiv.org/pdf/2503.07268), related-work text and reference list (full text opened). I did not open reference [12].
- Implementation: their algorithms replace CUGR 2.0's routing phases; wirelength, via count and overflow cost come from CUGR 2.0's own evaluator unchanged; obstacle violations are counted separately and are not part of the overflow cost. Machine: Intel Xeon Gold 6348. — same PDF, Section 6.1.
- Inputs: ISPD 2024 contest circuits, with the **macros set as obstacles forbidden to wires on all layers**, and "we also add 60 random obstacles to each testcase" for a second set (marked `*`). Seven designs (ariane133_51, ariane133_68, nvdla, mempool_tile, bsg_chip, mempool_group, cluster), twice each. — same PDF, Section 6.1 and Table 3.
- Result (Table 3, columns CUGR 2.0 / CUGR 2.0 enhanced / "Lin et al." variant / "Ours", normalised so Ours = 1.00; read from the extracted table text): average overflow 1.39 / 1.71 / 1.07 / 1.00; average wirelength 1.02 / 1.02 / 0.99 / 1.00; average via count 0.98 / 0.98 / 0.97 / 1.00; average runtime 0.81 / 0.87 / 9.21 / 1.00. Obstacle violations (count, average): 622.57k / 6.51k / 0 / 0. — same PDF, Table 3.
- **Inconsistency to flag:** the text says "1.96% wirelength and 28.06% overflow-cost reduction compared to enhanced CUGR 2.0", but in the table the 28% figure (1/1.39 = 0.72) matches the plain CUGR 2.0 column, while the enhanced column's average overflow is 1.71 (which would be a 41% reduction). I could not tell which is right from the text. Quote the paper's sentence as the authors' claim, not as verified. Per design, Ours has *higher* overflow than a baseline on some cases (mempool_tile 0.77 and mempool_group 0.69 for CUGR 2.0 vs 1.00). Via count is 2-3% higher and runtime 1.15x-1.23x higher than CUGR 2.0 and enhanced.
- "Enhanced CUGR 2.0" is the authors' own modification (a large edge cost for obstacles in maze routing), so the baseline is partly their construction. — same PDF, Section 6.4.
- Ablation: rule-based OARSMT alone and guided maze alone both do worse than the two together. Obstacle-aware maze consumes at most 0.14% of runtime. The OARSMT algorithm itself is 10x-2700x faster than a prior OARSMT method on random cases (single-net tests, not global routing). — same PDF, Sections 6.5-6.5.5.
- Admitted limits: the OARSMT algorithm is polynomial and not optimal; legality is shown experimentally, not proved; only obstacles inside a net's bounding box are considered in initial routing, so violations remain after that step. — same PDF, Section 6.6.

### Inferences
- For our project the relevant part is not learning but the idea "build the tree so it already avoids zero-capacity regions, then guide the maze stage by that tree". It matters only if some official input has regions that no wire may cross. Whether the ISPD 2008/2024/2025 official files have such regions beyond zero-capacity edges we already handle is **unverified** (not checked against our router). It belongs with W3 (Steiner trees).
- Its gains are on modified inputs against a baseline the authors changed, so by the project's rule it does not count as evidence for a 5% gain on official inputs.

### Gaps
- Table 3 column mapping could not be fully recovered from text extraction; the exact normalised overflow for each baseline is therefore not quoted per design.
- Reference [12] (RL OARSMT agent) not opened.

## Question 2: Which learned components gave a 5%+ gain over a strong classical baseline?

### Takeaway
None that I could verify. The nearest are NeuralSteiner (large overflow cuts, but against learned and no-rip-up baselines) and DGR (gradient optimisation, -23.9% overflowed edges against CUGR 2.0, but not a trained model and not ISPD 2008). GanRoute is the only one inside a strong ISPD 2008 router, and its gain is small in quality and moderate in runtime.

### Cited Findings (one block per method)

**GanRoute (Zhu, Yu et al., MLCAD 2019; conditional deep convolutional GAN as congestion estimator inside NTHU-Route 2.0)** — full text opened: [PDF](https://www.cse.cuhk.edu.hk/~byu/papers/C87-MLCAD2019-GanRoute.pdf).
- Baseline router is NTHU-Route 2.0; compared with NTUgr2 and NCTU-gr 2.0 on the ISPD 2008 designs (adaptec1-5, bigblue1-4, newblue1-6 as listed in its Table II). Estimator: 64x64x3-channel image model, trained 300 epochs (about 8 h) on one 1080 Ti, 80/20 split of the benchmark designs themselves (the test split is drawn from the same set of designs). Pearson correlation of estimated and actual edge congestion is above 0.84 on most designs, 0.18 on newblue3 (a synthetic design).
- Swapping NTHU-Route 2.0's estimator for the GAN estimator in their modified router gave "a small improvement in both total wirelength and total TOF, but a large improvement in total routing runtime"; 18.8% total runtime reduction, and "about 19% of this speedup comes from the improved congestion estimation model"; the rest of the speedup is from their multi-stage routing algorithm. The authors say the runtime improvement comes from reduced router effort, not a faster estimate.
- Table II totals: total overflow 31,606 (theirs) vs 31,536 NTUgr2 and 37,978 NCTU-gr; runtime 6,804 s vs 81,411 s NTUgr2 and 23,379 s NCTU-gr; NTHU-Route 2.0 did not finish newblue3 in 24 h. Per-design: newblue3 31,050; bigblue4 160; newblue4 172; newblue1 18; bigblue2 8; zero on adaptec1,3,4,5, bigblue1, newblue2, newblue6, adaptec2, newblue5, bigblue3.
- Comparison to our records (from `CLAUDE.md`, not re-checked here): our newblue3 30,914 and bigblue4 88 are below the figures above. So GanRoute is not a route to our last units of overflow.
- Caveats: the learned part is only the estimator; the router is otherwise classical; the training and test designs overlap in kind (same benchmark suite); the routes were produced with an NTHU-Route 2.0 base which we already have the main techniques of (Parts 44-46, 59-60).

**NeuralSteiner (Liu, Zeng, Ding, Sui, Li, Bu; NeurIPS 2024)** — full text opened (open proceedings copy, 23 pages): [PDF](https://www.proceedings.com/content/079/079017-4045open.pdf); venue page [NeurIPS poster](https://neurips.cc/virtual/2024/poster/93636) (search snippet only).
- Network predicts likely Steiner-point locations from per-net overflow and pin maps; graph post-processing selects points; then an overflow-avoiding tree is built. Trained on ISPD07-derived small nets (HPWL < 128); CUGR's overflow cost function and rip-up/reroute produce the training labels.
- On eight two-layer ISPD07 designs (adaptec01-05_2d, newblue01-03_2d) in one pass: total overflow adaptec01_2d 82 vs FLUTE+edge-shifting 32,518, HubRouter(GAN) 35,441, GeoSteiner 35,945; newblue03_2d 10,343 vs 558,047. Wirelength +0.7% to +1.8% above HubRouter and about +0.6% to +1.2% above FLUTE+ES (computed from Table 2: 3,438,717 vs 3,418,461 on adaptec01_2d); time 347 s vs 118 s FLUTE+ES on adaptec01_2d. Authors' headline: "up to 99.8% reduction in overflow" against HubRouter.
- Inside CUGR on ISPD18/19 with detailed routing by DRCU: shorts -4.4% and spaces -19.1% on average, "with minimal losses in wirelength and vias" (Section 4.4, Table 3). This is the one place it is compared with a strong classical router, and the measured quantity is post-detailed-route violations, not global overflow.
- Caveats: the ISPD07 baselines have no rip-up and reroute (so 32,518 is the overflow of a congestion-blind tree builder); even the learned result (82 to 10,343) is nowhere near zero; the ISPD07 "_2d" designs are the authors' converted versions of ISPD 2007 files (conversion steps not checked). Authors' stated limitation: still relies on heuristic post-processing to build trees.

**HubRouter (Du, Wang, Zhong, Yan; NeurIPS 2023)** — snippet and slide summary only: [NeurIPS 2023 paper PDF](https://papers.neurips.cc/paper_files/paper/2023/file/f7f98663c516fceb582354ee2d9d274d-Paper-Conference.pdf) (not opened), [poster page](https://nips.cc/virtual/2023/poster/70927) (snippet). Two-phase generative hub generator plus actor-critic pin-hub connector; ISPD98 and ISPD07; slide-listed limits include no end-to-end training, heavy training data, and overflow needing a reroute step. **Unverified** beyond that. NeuralSteiner's paper (opened) says HubRouter's routes still show considerable congestion and reports its seed choice (best of 3 seeds for HubRouter GAN).

**DGR, Differentiable Global Router (Liu, Zhang, ... , DAC 2024; authors' copy)** — full text opened: [PDF on a co-author's page](https://wadmes.github.io/cv/raw/DAC24.pdf). (I could not read the author list reliably from the converted text; cite as "DGR, DAC 2024".)
- Mechanism: a DAG forest holds every candidate Steiner-tree topology and 2-pin L/Z/C-shape path for all nets; each candidate gets a probability through a sigmoid/softmax with Gumbel noise and temperature annealing; Adam minimises a differentiable overflow-plus-wirelength-plus-via loss for 1000 iterations (learning rate 0.3, temperature x0.9 every 100 iterations); the discrete choice is then fed to CUGR2's dynamic-programming layer assignment and maze refinement. **No training data, no trained network**: it is per-instance gradient optimisation on a GPU (PyTorch).
- Proof of concept against an integer linear program on synthetic 2-layer cases: overflow matches the ILP within about 1e-5 relative; ILP did not finish within 8 h on bigger cases while DGR took 75 s to 924 s (Table 1).
- Against CUGR2 on six congested 5-layer cases from ISPD 2018/2019 (ispd18_5m, 8m, 10m, ispd19_7m, 8m, 9m): overflowed G-cell edges -23.9%, wirelength -0.95%, vias -1.28% on average (Table 2 and text). The "5m ... 9m" cases appear to be derived 5-layer versions of the official designs used by CUGR2's authors; I did not verify they are unmodified.
- Against Yao and SPRoute 2.0 on ISPD18 test1-10: both show zero overflowed edges; wirelength -2.2% and -4.08% on average (Table 3).
- Runtime: slightly above CUGR2 below one million nets, below it above that (Figure 5a). Hardware: RTX 2080 Ti (A100 for the largest case), single CPU thread. Authors "aim to open-source" the code; I did not find it.
- Caveats: 2D pattern stage only (maze refinement and 3D are CUGR2's); no ISPD 2008 results; gains over 5% only in overflowed-edge count on hard cases.

**Reinforcement-learning routers (Liao et al., "A Deep Reinforcement Learning Approach for Global Routing", arXiv 1906.08809; follow-up arXiv 2010.09465)** — first one opened in full: [PDF](https://arxiv.org/pdf/1906.08809); follow-up search snippet only: [PDF](https://arxiv.org/pdf/2010.09465).
- DQN agent routes two-pin connections on small synthetic grids (example: 8x8x2, 50 nets), compared against sequential A* on the same grids. Reported: DQN better than A* in 80% of "Type II dominant" problems for wirelength, A* better in most "Type I" ones (22.5% DQN wins); evaluation uses the ISPD 2008 evaluator script. No ISPD benchmark design is routed.
- Verdict: weak baseline (sequential A* with no rip-up and reroute), tiny synthetic scale; no evidence for our setting.

**RL-Ripper (Gandhi and Behjat, ACM TODAES 2024, DOI 10.1145/3664286) and "To Rip or not to Rip" (PPO agent)** — abstract-level only (search snippets; the ACM page returned HTTP 403 to me): [DOI](https://doi.org/10.1145/3664286). Reported: an A2C agent picks which nets to rip up and reroute and "can reduce the number of short violations for ISPD 2018 benchmarks compared to CUGR". Magnitude **unverified**. The metric is detailed-route shorts, not global overflow.

**MEDUSA (ACM TODAES 2023, DOI 10.1145/3590768; multi-resolution CNN congestion estimator for 2D and 3D global routing)** — search snippet only (publisher page 403): [DOI](https://doi.org/10.1145/3590768). Snippet states other estimators lead to "22% to 54% higher initial overflow counts", up to 5% more routing iterations and up to 3x more runtime in the same router. **Unverified** from the paper body; baseline router not identified from the snippet.

**Net ordering with learning**
- Layer-assignment net ordering, Choi et al., arXiv 2412.21035 — full HTML text opened: [paper](https://arxiv.org/html/2412.21035v1). MLP predicts the best order of nets for the layer-assignment stage (COLA) on **synthetic** 5x5 grids with 15 pins per layer, 3 or 5 nets, aimed at multilayer package substrates; exact-match accuracy about 40% for 3 nets and below 8% for 5 nets, baseline the original heuristic score and random order. Data not public. Not applicable to chip global routing.
- Detailed-routing net ordering, Zhou, Zhuo, Zhou, Wen, "Transformer-based Reinforcement Learning for Net Ordering in Detailed Routing", IJCAI 2025 — full text opened: [PDF](https://www.ijcai.org/proceedings/2025/1055.pdf). GCN plus transformer actor-critic orders nets for a rip-up-and-reroute detailed router on all 20 ISPD 2018/2019 detailed-routing designs, compared with TritonRoute and an earlier RL ordering (Lin et al.). All three reach zero design-rule violations except ISPD19 test10; the new method has lower routing cost on large cases (18t4-18t10, 19t4, 19t6, 19t8-19t10) but costs more elapsed time than TritonRoute, and the authors admit it "does not consistently surpass TritonRoute's heuristic-based approach across all test cases". I did not extract the percentage gains. Net ordering for *global* routing with learning: not found (search snippet from the search tool says the same).

**Learned Steiner trees**
- GAT-Steiner (Onal, Dogan, Khan, Guthaus; arXiv 2407.01440, ICCAD 2024) — abstract page only: [arXiv](https://arxiv.org/abs/2407.01440). Graph attention network predicts optimal Steiner points; reported 99.846% of ISPD19 nets and 99.942% of random nets predicted correctly, average wirelength increase 0.480% / 0.420% on the suboptimal ones. Baselines not named on the page; **unverified**. This is a single-net accuracy result and says nothing about overflow.
- NN-Steiner (Kahng et al., arXiv 2312.10589) and NeuroSteiner (arXiv 2407.03792): search snippets only; not opened (arXiv 2407.03792 downloaded as a 1-page file, so no body text read). **Unverified**.

**Learned congestion prediction from placement** (LHNN arXiv 2203.12831, Lay-Net TCAD 2025, DE-HNN arXiv 2404.00477, HGRP): search snippets only. These predict congestion before routing for placement use, not for steering a router. One result worth noting (snippet only): CNN/GNN congestion predictors are brittle to small placement perturbations ([robustness paper, arXiv 2403.00103](https://arxiv.org/pdf/2403.00103), snippet only).

**Contest evidence (ISPD 2024 GPU/ML-enhanced contest)** — slides opened: [organiser slides](https://ispd.cc/slides/2024/protected/16_1_slides_final.pdf).
- 52 teams registered, 18 final submissions; of the top three, one (team C, which ranked 3rd in the main track and 1st in the special-honour track) did **not** use a GPU; all three top teams were deterministic; the slides do not say which teams used machine learning, and I found no write-up showing a learned component in a top-three entry. Which learning methods the entrants used is **unverified**. (W2 should cover entrants.)

### Inferences
- The GanRoute swap suggests a learned estimator's value is mostly *runtime* (fewer rip-up iterations because the first pass is better placed), not final overflow. Our router already seeds prices from RUDY (Part 44, closed negative), so a better estimator might change that result only if the first pass is the bottleneck, which our profiling (Part 267, overflow beside crowded pin tiles) does not suggest. This is an inference, not a measurement.
- DGR's gain pattern (initial routing better, so less rip-up) is the same mechanism as our column-generation and fractional-rounding work (Part 213); the new element is the single concurrent optimisation over tree topology and path together.

### Gaps
- No learned method found that was run on the ISPD 2008 designs against NTHU-Route 2.0-level routers after 2019, other than GanRoute (and NeuralSteiner/HubRouter on converted two-layer cases without rip-up).
- MEDUSA, RL-Ripper, HubRouter body text, NN-Steiner, NeuroSteiner and the UBC thesis (UBC-GR, blocked by the site) not read.
- I did not find the DGR code release.

## Question 3: Negative results and weak-baseline caveats

### Takeaway
Most learned global-routing results are against weak baselines (sequential A*, tree builders with no rip-up and reroute, other learned routers) or on synthetic grids. The one 2026 paper that stacks LLM, graph network and overflow attribution reports, in its own ablation, no benefit from the learned layers.

### Cited Findings
- AlphaRoute (Murjani, Bhavsar, Patel, Talukdar; arXiv 2607.19768, July 2026) — full text opened: [PDF](https://arxiv.org/pdf/2607.19768). Claims on ISPD 2025 designs: overflow -98.6% on mempool; on ariane an overflow of 146,109 and score 0.0538 against a quoted "state of the art" 1.780. Its own ablation (A1-A8): "flexible L-routing, SHAP-targeted rip-up, and maze rerouting account for nearly all overflow reduction, while the knowledge graph and LLM layers provide interpretability without degrading routing quality"; LLM-guided policy adaptation "yields identical results to A4 and A5" and "slightly over-penalize[s]" an already near-optimal design (A7/A8 overflow slightly up). The run is pure Python, wall clock "approximately 136x above the contest median" (tmed = 19 s). I could not verify where the "SOTA" values come from, or that the overflow and score are computed under the contest's evaluator the same way as the contest scores, so the 29.8x and 33.1x headline is **unverified** for comparison purposes.
- GR-Evolve (arXiv 2604.22234) — HTML opened: [paper](https://arxiv.org/html/2604.22234v1). An LLM agent evolves the *source code* of FastRoute, CUGR and SPRoute per design, 12-24 h per design. Main results are on ORFS-generated designs, not contest files; headline up to 8.72% detailed-route wirelength; on ISPD 2019 post-global-route results versus CUGR "most WL gains are under 0.5%" with one outlier +16.43% (test4), versus FastRoute 1.6-6.9%; several rows are worse than baseline (for example -1.34%); the authors say global-route improvements do not reliably carry to detailed routing and that they did not compare with hyperparameter tuning. (Those ISPD 2019 figures were summarised by the fetch tool; the table itself was not read, so the per-design numbers are **unverified**.)
- DGR's authors note different routers use different overflow metrics that change wirelength and via counts, and so compare only with CUGR2's own metric (text in Section 5.2 of [the DGR PDF](https://wadmes.github.io/cv/raw/DAC24.pdf), full text opened). The same caution applies to every quoted number here.
- XRoute environment paper (arXiv 2305.13823; downloaded but **not read**): its figure names concern net-ordering conflicts; detailed routing; not used.
- The par.nsf.gov file I first opened as a candidate "To Rip or not to Rip" PDF was a different paper (Chen et al., ISPD 2023, RL-guided detailed routing for custom analog circuits, industrial designs). Not relevant; noted so no one reuses the link. — [PDF](https://par.nsf.gov/servlets/purl/10455945) (opened).
- No paper found that applies reinforcement learning or learning to PathFinder-style congestion parameters in a global router with a measured speedup (search tool summary only; a FPGA-detailed-routing RL paper was listed, not opened). Georgia Tech's learned parameter tuner for placement (Agnesina et al., ICCAD 2020, [PDF](https://gtcad.gatech.edu/www/papers/agnesina-iccad20.pdf), snippet only) is the nearest analogue for learned per-design settings, but it is for placement.

### Inferences
- Pattern across the opened papers: where the learned part is isolated by an ablation, its share of the gain is small (GanRoute 19% of the speedup; AlphaRoute ~0 of the overflow gain). The large gains come from changing the *classical* structure around it (multi-stage routing, maze, pattern DAG).

### Gaps
- No pre-registered or multi-seed negative-result paper for learned global routing was found; absence of a negative result is not evidence of success.

## Question 4: Which could apply to our router, and the cheapest test?

See Idea cards below. In short, the cheapest *informative* tests need no learning code: (a) fit an offline model on the reordering-portfolio logs we already have; (b) a relaxed (softmax) selection over our existing pattern candidates, outside the router, to see whether concurrent selection beats our sequential batched pattern pass; (c) check whether any official input has regions a tree must avoid.

## Coverage log

Queries run (WebSearch, standard mode): "learning-based global routing ISPD 2008 reinforcement learning"; "differentiable global routing GPU DGR ISPD"; "congestion prediction global routing neural network net ordering learned"; "RL-Ripper reinforcement learning rip-up and reroute net selection global routing ISPD 2018"; "NeuralSteiner learning Steiner tree large-scale rectilinear neural network FLUTE comparison"; "machine learning guided global routing congestion-aware cost ISPD 2008 overflow improvement neural"; "Bayesian optimization parameter tuning global router OpenROAD FastRoute learned parameters"; "MEDUSA multi-resolution machine learning congestion estimation 2D 3D global routing results ISPD 2008"; "learned heuristic A* maze routing neural cost global routing 2025"; "NeuralSteiner: Learning Steiner Tree for Overflow-avoiding Global Routing in Chip Design arXiv"; "GPU/ML-enhanced global routing contest ISPD 2024 machine learning used by winning team"; "learning net ordering rip-up reroute global routing graph neural network ranking ISPD overflow"; "HubRouter learning-based routing generation hub-based diffusion global routing ISPD"; "reinforcement learning tune PathFinder congestion cost parameters FPGA router learned history cost speedup". Fetch/read about 22 pages. Search was capped near the brief's guide of about 15 searches plus reads; not exhaustive.

Opened in full (text read, relevant sections):
- arXiv 2503.07268 (Guo, Kong, Feng) — abstract page and full PDF.
- DGR (DAC 2024), authors' copy PDF.
- Liao et al., arXiv 1906.08809 (full PDF, read the method and result sections).
- GanRoute, MLCAD 2019 PDF.
- NeuralSteiner, NeurIPS 2024 open PDF (read abstract, experiments, limitation).
- AlphaRoute, arXiv 2607.19768 (read method summary, ablation and results).
- Choi et al., arXiv 2412.21035 (HTML).
- Zhou et al., IJCAI 2025 net ordering (read abstract, results, limitation).
- GR-Evolve, arXiv 2604.22234 (HTML, via summariser; tables not read).
- ISPD 2024 contest organisers' slides (text).
- par.nsf.gov 10455945 (turned out to be a custom-circuit detailed-routing RL paper; skimmed first page only).
- GAT-Steiner arXiv abstract page only (not full text).

Seen only through search snippets or abstract pages (**unverified** details): HubRouter (NeurIPS 2023); RL-Ripper (TODAES 2024) and "To Rip or not to Rip"; MEDUSA; NN-Steiner (2312.10589); NeuroSteiner (2407.03792); Liao et al. follow-up 2010.09465; LHNN 2203.12831; Lay-Net; DE-HNN 2404.00477; HGRP 2610.20209; the robustness study 2403.00103; learned-heuristic A* papers (arXiv 2602.23789, 2509.22626, 2105.01480, iA*); ORFS AutoTuner docs; Georgia Tech placement-parameter RL (ICCAD 2020); FPGA RL router (Electronics 2022); XRoute (2305.13823, file downloaded, not read).

Could not reach: ACM Digital Library pages (HTTP 403, so MEDUSA and RL-Ripper bodies unread); UBC thesis page (access block); Calgary thesis page (403); paperswithcode (redirect); one z0ngqing.github.io TCAD PDF (downloaded as a 0-page file; this is the "learned ordering transfer on ISPD 2018/2019" paper the search snippet mentioned, not read); NeuroSteiner PDF (1-page file).

Not covered: the code of any method; GPU router entrants' internals (W2); Steiner-tree methods beyond learned ones (W3); non-learned parallel schemes (W9, W7); FPGA/PCB learned routers beyond one snippet; any search on LLM-based router code generation beyond GR-Evolve and AlphaRoute; no search on learned Lagrangian/price initialisation or "warm start" models by name; ISPD 2008 post-2019 learned papers other than those listed.

## Idea cards

Fields per brief 6B. "Official unmodified" refers to the paper's own evaluation inputs.

### L1: Concurrent relaxed selection over tree and path candidates (DGR)
- Source: DGR, DAC 2024, authors' copy [PDF](https://wadmes.github.io/cv/raw/DAC24.pdf).
- Mechanism: give every candidate topology and 2-pin path a probability; optimise all nets together by gradient descent on a smooth overflow loss; anneal to a discrete choice.
- Evidence: -23.9% overflowed edges vs CUGR2 on six congested 5-layer ISPD18/19-derived cases; wirelength -0.95% and vias -1.28%; zero overflow vs Yao and SPRoute 2.0 on ISPD18 test1-10 with wirelength -2.2% and -4.08%. Official unmodified inputs: **unverified** (the "5m..9m" cases appear derived). Full text opened: yes. Baseline CUGR2 is strong.
- Stage touched: batched pattern routing (initial routes) and candidate generation for residue repair.
- Cheapest test: outside the router, take our batched pattern stage's candidate set (L/Z for each 2-pin subnet) on one ISPD 2008 design where the pattern stage leaves residue (for example adaptec1 at the screen budget), optimise a softmax relaxation with Adam, round, and compare total overflow after the pattern stage with ours. Compare the fractional optimum with our Part 213 lower bound.
- Effort: medium (a Python prototype; no router change). Router integration would be high.
- Confidence: low-medium. Evidence is on ISPD18/19-derived 2D cases, not 2008; our router already has a fractional/rounding path (Part 213), so the gain may overlap.

### L2: Learned congestion estimator to start the first rip-up round (GanRoute, MEDUSA)
- Source: GanRoute [PDF](https://www.cse.cuhk.edu.hk/~byu/papers/C87-MLCAD2019-GanRoute.pdf); MEDUSA [DOI](https://doi.org/10.1145/3590768) (snippet only).
- Mechanism: a convolutional network predicts final edge congestion from partial routing, replacing the router's own estimate in the price/cost.
- Evidence: ISPD 2008 official designs, baseline NTHU-Route 2.0; estimator swap alone: small change in overflow and wirelength, 18.8% runtime; training on the same suite. Full text opened: GanRoute yes, MEDUSA no.
- Stage touched: price seeding and the first round of rip-up/reroute (we already seed with RUDY, Part 44, closed negative).
- Cheapest test: replace the RUDY seed with the *final* edge-usage map of a previous run on the same design (an oracle upper bound for any estimator). If even the oracle seed moves total overflow or runtime under 5%, drop the idea without training anything.
- Effort: low for the oracle test; high for a model.
- Confidence: low (our Part 44 result and the small quality effect reported).

### L3: Overflow-aware learned Steiner points (NeuralSteiner)
- Source: NeuralSteiner, NeurIPS 2024 [PDF](https://www.proceedings.com/content/079/079017-4045open.pdf).
- Mechanism: predict Steiner-point candidates from per-net overflow and pin maps, select by graph post-processing.
- Evidence: ISPD07-derived two-layer designs: overflow 82 to 10,343 against 32,518 to 558,047 for FLUTE+edge-shifting (no rip-up); inside CUGR on ISPD18/19, detailed-route shorts -4.4%, spaces -19.1%. Official unmodified inputs: ISPD18/19 yes (post-detailed-route measure); ISPD07 two-layer conversions unverified. Full text opened: yes.
- Stage touched: Steiner topology (MST Steinerization, FLUTE-style lookups, Dreyfus-Wagner for small nets).
- Cheapest test: a non-learned analogue first: build trees with our own price-aware Steinerization at the first round of nets in the slow tier and measure whether overflow at the end of the pattern stage drops; only then consider training.
- Effort: medium (analogue) / high (model).
- Confidence: low. Baselines have no rip-up; absolute overflow stays far above zero.

### L4: Learned net ordering for the slow tier / reordering portfolio
- Source: IJCAI 2025 transformer RL (detailed routing) [PDF](https://www.ijcai.org/proceedings/2025/1055.pdf); layer-assignment ordering [arXiv 2412.21035](https://arxiv.org/html/2412.21035v1).
- Mechanism: a policy ranks nets before sequential rip-up and reroute.
- Evidence: detailed routing only, ISPD18/19, versus TritonRoute and an earlier RL ordering: lower cost on large cases but more time and not consistently better; global routing: none found; synthetic only for layer assignment. Full text opened: yes.
- Stage touched: slow-tier ordering and the portfolio of reorderings (Part 44 reversed order negative; Part 279 critical-path count order).
- Cheapest test: offline. From the runs our reordering portfolio already produced, fit a small model (net features such as bounding box, pin count, overflow history, previous-round rank) to predict which reordering gives the lowest final overflow per design, then run it as a selector on held-out designs; compare with "best of N" and with the median reordering. Needs our run logs; no router change.
- Effort: low-medium.
- Confidence: low. No global-routing evidence; run-to-run noise (about 2 units on residues) may swamp the signal.

### L5: Learned or searched per-design settings for the portfolio
- Source: no global-routing paper found; nearest are ORFS AutoTuner (documentation seen in a search snippet only), a Georgia Tech reinforcement-learning tuner for placement parameters [PDF](https://gtcad.gatech.edu/www/papers/agnesina-iccad20.pdf) (snippet only), and GR-Evolve [HTML](https://arxiv.org/html/2604.22234v1), which evolves router source code per design and reports small global-route gains against CUGR.
- Evidence: not demonstrated for global routing; GR-Evolve's own paper says it did not compare against hyperparameter tuning.
- Stage touched: the late-stage portfolio and the 2008 reordering portfolio.
- Cheapest test: a bandit or Bayesian optimiser over a handful of already-listed settings (history growth, box margin, escalation threshold) per design with a fixed run budget, scored over several runs, against our current standard flow with the same budget. Uses `gr/settings_env.py` and the batch scripts; no new router code.
- Effort: low-medium (scripts only).
- Confidence: low-medium that tuning gains exist; low that a *learned* model beats plain search at this scale.

### L6: Learned choice of which nets to rip (RL-Ripper)
- Source: RL-Ripper [DOI](https://doi.org/10.1145/3664286) (abstract/snippet only).
- Evidence: reported fewer detailed-route shorts than CUGR on ISPD 2018; magnitude unverified; full text opened: no.
- Stage touched: selection of nets to reroute in the maze and slow tiers (we select by overflow and history).
- Cheapest test: none until the paper is read; first read it (publisher page needs institutional or alternate access), then compare its features with our per-net overflow-history selection.
- Effort: unknown. Confidence: low.

### L7: Learned heuristic for the maze search
- Source: general path-planning papers found only by snippets ([arXiv 2602.23789](https://arxiv.org/html/2602.23789), [arXiv 2509.22626](https://arxiv.org/abs/2509.22626v1)); none for chip routing.
- Reported (snippet only): up to 2.2x less search effort with solutions within about 3% of optimal cost (not exact); an admissible-loss variant exists.
- Stage touched: maze "region" stage with the Manhattan or wall-aware heuristic.
- Cheapest test: measure how much of our maze time is spent expanding nodes the Manhattan heuristic fails to prune (a profiling step, no learning); a learned heuristic can only help up to that fraction, and an inadmissible one breaks the "proven search" property we rely on.
- Effort: low for the measurement. Confidence: low.

### L8: Obstacle-aware tree building as a first step (2503.07268, not learned)
- Source: Guo, Kong, Feng [PDF](https://arxiv.org/pdf/2503.07268).
- Evidence: -28.06% overflow cost and -1.96% wirelength as claimed versus enhanced CUGR 2.0 (table suggests the 28% matches plain CUGR 2.0) on ISPD 2024 designs *with macros turned into obstacles and 60 added random obstacles*; via +2-3%, runtime about 1.15-1.23x. Not unmodified official inputs. Full text opened: yes.
- Stage touched: Steiner/topology and the maze guidance.
- Cheapest test: count how many of our trees on the official 2008, 2024 and 2025 inputs cross edges of zero capacity at the end of the pattern stage; if the count is near zero the idea has no room. (Not run; I have not checked this against our code.)
- Effort: low for the count. Confidence: low for any gain on official inputs.

## Ranked table (top cards; expected gain x confidence over effort)

| Rank | Card | Why here |
|---|---|---|
| 1 | L5 settings search over the portfolio | Cheap, uses existing launchers; gain unproven; low learning content |
| 2 | L2 oracle-seed test (upper bound for any estimator) | One cheap run per design decides whether to pursue any estimator |
| 3 | L4 offline reordering selector from logs | No router change; may be swamped by noise |
| 4 | L1 DGR-style relaxation prototype | Best-evidenced gain, but 2D pattern stage and not ISPD 2008 |
| 5 | L7 maze-expansion measurement | Cheap; probably caps the gain |
| 6 | L8 zero-capacity crossing count | Cheap check; likely nothing on official inputs |
| 7 | L3 price-aware Steinerization analogue | Evidence is weak-baseline |
| 8 | L6 RL rip selection | Unread; blocked on access |

None of these is ranked as "likely 5%+" by the evidence found.

## Appendix: papers seen with nothing applicable
- Liao et al. DQN global routing (arXiv 1906.08809): synthetic 8x8x2 grids against sequential A*.
- Choi et al. layer-assignment ordering (arXiv 2412.21035): synthetic package-substrate data.
- AlphaRoute (arXiv 2607.19768): headline gains unverified; learned layers contribute ~0 per own ablation.
- GR-Evolve (arXiv 2604.22234): code evolution per design, small global-route gains.
