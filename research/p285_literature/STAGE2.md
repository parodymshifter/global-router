# Stage 2: the literature report checked against this project's records, and against the GPT-6 and Gemini texts

Written 2026-12-20 20:20 EST. Inputs: `REPORT.md` (13 research notes), `HISTORY_COST_SWEEP.md`, `STANDARDS_HISTORY.md`, router source
(`gr/pd39route.cpp`, read only where stated), and the two outside texts. **How each check was made:** by grep of the history
file and reading the Parts named; the router source was read only where a line is cited. "Not found" means "not found by those
greps", which is weaker than "not tried". Nothing was run on the router.

## 1. The result in short

The report's two best-ranked timing cards are already in our flow, so the literature adds less than the report said.
- **Card 2, gradient-guided RC weighting (ISPD 2026): already done.** Part 245 read it (2026-12-09), Part 252 showed its segment
  prices equal our path-aware tree without the driver term, Part 253 put its arc-gradient weights beside the slack classes as the
  standard, Part 254 added a floor on the weight scale, and the gradient ladder is skipped on the mempool designs (it lost there).
  The activity-weighted power term from the same reading became the 2025 standard (Part 247). Gemini said this overlaps our weights;
  Gemini was right and the report was wrong to rank it second.
- **Card 6, GAP-LA's Elmore look-ahead in layer assignment: already done.** Part 224 scoped and checked it offline, Part 227 made the
  path-aware tree the standard, Part 279 closed the critical-path-count ordering. Residue: its per-sink logistic weights (its Eq. 4
  is inconsistent as printed).
- **Card 7, Held-Perner cost-distance trees: closed by arithmetic.** Part 238 scoped cost-distance trees and did not build them;
  Part 239 measured the critical nets' trees at 0.5-1.0% above the Steiner minimum, so there is no 5% to find.
- **Card 1, HeLEM-GR's price rule, is a variant of something we adopted.** Part 135 has signed Lagrangian multipliers in the region
  stage (up by alpha x relative excess, down to zero), kept as a portfolio (lagr 0.05 / 0.2 / 1: newblue1 30 to 24, newblue4 154 to
  140); Parts 89-90 have FastRoute 3.0's virtual capacity. What HeLEM-GR changes is the form (multiplicative, exp, in absolute
  tracks), a stay-put bonus and sequential blocks. That is the one pricing test worth running (E1).
- **Card 4, SPRoute 2.0's dealing, is partly in:** Part 119 (slow tier) and Parts 157-159 (region stage) already deal nets
  round-robin over tiles into batches. Not tried: halving the batch each round, the small-net filter.

What survives as a test: E1 (pricing form), E2 and E3 (two measurements before any build), then smaller checks E4-E8.
None has evidence of a 5% gain on our flows; E1 is the only one with a published gain (on ISPD 2024, not 2008).

## 2. The 20 cards against the record

| # | Card | Verdict | Evidence in our record | Next |
|---|---|---|---|---|
| 1 | HeLEM-GR price rule | **Variant of adopted** | Part 135 (signed, capacity-normalized, region stage, adopted as portfolio), Parts 89-90 (static virtual capacity). Grep "proximal / exponential multiplier": 0 hits | E1 |
| 2 | Gradient-guided RC weighting | **Already done** | Parts 245, 247, 252, 253, 254 | none |
| 3 | InstantGR exact-segment batches | **New for pattern stage** | Pattern batches use disjoint coarse boxes of 8 tiles (Part 119's and pd11's colouring, `gr/pd39route.cpp` comments at lines 602 and 10116). Slow/region tiers use 64-net batches with redo, no colouring | E2 |
| 4 | SPRoute 2.0 dealing, halving | **Partly in** | Dealing: Part 119, Parts 157, 159. Halving and small-net filter: not found | E4 |
| 5 | Dependency edges instead of barriers | **In for layer assignment and 3D passes** | Part 116: per-net dependency graph over 4x4-tile cells, "a first version with batch barriers lost most of the parallelism". Slow/region tiers still use barrier batches plus redo (Part 92) | E3 |
| 6 | GAP-LA look-ahead | **Already done** | Parts 224, 227 (standard), 279 | none |
| 7 | Held-Perner cost-distance trees | **Closed** | Parts 238, 239 | none |
| 8 | Pin access held for ripped nets | **Open, check source first** | Part 102's M2 reservation (a via-charge idea, not this) was retired: +17% to +86% worse. Per-rip-up stub charge not found | E5 |
| 9 | History/present schedule switch (FPGA) | **Not found** | No grep hit for a present-vs-history schedule switch | E6 |
| 10 | FastRoute 4.1 signed virtual capacity | **Mostly in** | Parts 89-90 static; Part 135 dynamic signed multipliers | with E1 |
| 11 | Dual bound from final prices | **Partly in** | Parts 213, 275 (fractional bounds), `hotspot_cg.py --prices-out` | E8 |
| 12 | SSDO restricted master | **Speed only** | Part 275: bigblue4 bound is stuck on large-net pricing, not master size | none now |
| 13 | SMORE diverse candidates | **Low** | Column generation prices candidates already (Parts 209, 213) | none now |
| 14 | DGR, several trees per net | **Tested once** | Part 246: adaptec1, "DGR buys nothing"; our prototype used one tree (MST), not the paper's two | none now |
| 15 | Upper-layer (metal9/10) budget | **Measured** | Part 190: 95.4% of the bias's overflow cost on metal7-10, 69.3% on metal9-10 | none |
| 16 | Settings search per design | **Not found** | Part 135 portfolio and the 2008 reorder portfolio are hand-made diversity; no bandit or Bayesian search found | E7 |
| 17 | Oracle price seed | **Partly tried** | Part 210 (`PD39ROUTE_PRICE_SEED`, prices from `hotspot_cg.py`), Part 268 (crowded-tile seed), Part 44 (RUDY seed closed) | none |
| 18 | Serialise only the endgame | **Partly in** | Part 92 redo is serial per batch; later passes (92c-e) reduced it. No trigger rule found | with E3 |
| 19 | BFG-R large-net lock | **Not found** | the long-net capacity budget (Part 100) was tried and did not move newblue1 (history near line 8574); a lock-out period was not found | E8 |
| 20 | Weighted A* (inadmissible) | **Not found** | `heuristicScale()` returns admissible scales only (`gr/pd39route.cpp` line 2126); no test of an inflated heuristic found | E6 |

## 3. Experiments, in the order to do them

Each is a proposal; none has been run. Baselines are the standard flows; the bar is the user's 5%; results are judged over several
reorderings per design. New code follows the Teamscale standards in CLAUDE.md.

- **E2 (measure, no router change).** Count batches and mean batch size for the pattern stage under coarse boxes versus exact
  same-direction segments, on mempool_cluster, adaptec1 and newblue1. Build exact-segment batching only if it gives at least 5x
  fewer batches (InstantGR reports 26,038 to 527 on its largest 2024 design, GPU, 4,748 to 515 on another). Cost: small.
- **E3 (measure, one log line).** Per batch in the slow tier at 8 threads on newblue1: slowest net minus mean net, and redo ratio
  (Part 92 recorded 165,417 redone against 103,230 committed in the slow tier on newblue1). Build a dependency scheme only if idle
  exceeds about 10% of wall time. Note the one waiting figure we have, 41% (Part 129), is in a stage that already uses the
  dependency graph (Part 116), where ordering the ready list gained under 1%: that stage is bound by its critical path.
- **E1 (pricing form).** Add a second multiplier mode beside Part 135's: y <- y exp(rho (usage - capacity)) in absolute tracks,
  plus the stay-put bonus, region stage only, off by default (byte-identical with it off; e2e check; table row in
  `gr/pd39_settings.h`). Run newblue1 and newblue4 over three reorderings against Part 135's recorded 24-38 and 140-154. The bar:
  newblue4 at 133 or below. Effort: small to medium. Confidence low to medium; the paper's evidence is on 2024 designs and its own
  ablation is a normalized plot.
- **E5 (source check, then maybe test).** Read how the region stage removes and restores a net's demand in a batch. If a batch
  rips nets before rerouting, charge the ripped nets' pin tiles until their turn; if nets are rerouted one at a time, drop it.
- **E6 (two small switches).** Weighted A* at w = 1.1 and 1.25 in the region stage; and a two-phase present-then-history
  schedule. Both only on newblue4 first. Weighted A* is inadmissible, so judge by overflow over reorderings, not by route equality.
- **E7 (scripts only).** A search over a few existing settings per design at a fixed budget, through `gr/settings_env.py`.
- **E8 (diagnostics).** A weak-duality bound from final prices on newblue7 and bigblue4 against Part 213's 54 and Part 275's
  certified 0; and a lock-out period for the largest nets in the late tiers.
- **Do not run:** cards 2, 6, 7 (done or closed), 12-15, 17 (see table).

## 4. Output D: the GPT-6 and Gemini texts against the report

Both texts answer a narrower question (five post-2024 methods likely to give 5% or more) than the 12-question brief. Neither
covers ISPD 2008, theory, Steiner-tree theory, GPU speedup mechanisms beyond InstantGR, or parallel schemes.

**GPT-6 (5 rows; it says it cannot substantiate five methods at 5% or more).** Its bottom line agrees with the report's main result.

| Claim | Check | Verdict |
|---|---|---|
| Bai et al. 2024, "A fast and high-performance global router with enhanced congestion control": 71% fewer overflows, 65% faster, lower wirelength, ISPD 2018/2019 | Found: *Integration, the VLSI Journal*, Nov 2024, DOI 10.1016/j.vlsi.2024.102263; abstract (read on an aggregator page, not the publisher) gives the same 71% and 65%; keywords say ISPD 2018/2019. Baseline and method not seen | **A lead the report missed.** Full text not opened by anyone; unverified beyond the abstract |
| ISPD 2025 winners Hippo, RL-Route, "It's MyRoute!!!!!" | Matches W2's reading of the contest slides | Confirmed |
| Liang et al., ISPD 2024 "GPU/ML-Enhanced Large Scale Global Routing Contest", designs up to 50 million cells | Found on NVIDIA research page and contest page; a contest paper, as GPT-6 says (the report listed the organizers' paper as not opened) | Confirmed |
| An ML congestion paper with ROC-AUC 0.92 in 2024 | One search found no such paper; related papers report DRC (not congestion) AUCs near 0.94-0.95. GPT-6 gave no usable citation | **Unverified** |

**Gemini (4 methods; excludes a fifth).** All four are in the report. Its checks:

| Claim | Check | Verdict |
|---|---|---|
| HeLEM-GR: 4.8-5.8% quality, 15.8-28.0% lower overflow score, 1.62-2.07x, 15 designs | Same figures in R1's notes. Gemini did not notice that the 4.8-5.8% is a ratio of averaged scores | Confirmed as the paper's headline; the report's per-design correction stands |
| "Under 0.5% on designs under 1M nets except blackparrot_h at 2.6%" | R1's per-design arithmetic has blackparrot_p at +0.35% and the 13 small designs between -0.76% and +0.35%; no 2.6% appears | **Disagrees; unreconciled** (needs the paper's Table 1) |
| GAP-LA: WNS 8.5-18.3%, TNS 2.0-5.1%, score gain 0.501-0.933 | Same figures appear in R1 and W2 notes | Confirmed; and its test is Part 227 already |
| InstantGR: 2.01x, 2.1% better, 17.46% fewer vias; batching 36,033 s to 239 s (105 s); 26,038 to 527 | 26,038 to 527 is in the notes; the report's journal-version figures are 2.16x and 1.6%; 36,033 s, 239 s and 17.46% are in no note | Partly confirmed; the rest **unverified**; versions differ |
| DGR: 23.9% fewer overflowed edges, 0.95% wirelength, 1.28% vias vs CUGR2; 2.2-4.08% vs Yao/SPRoute 2.0 | Same as Part 246's transcription. The report flagged that the paper's ratio 1.2391 implies 19.3% | Confirmed as the paper's text; the 23.9% vs 19.3% question stays open |
| Open-source DGR repo `NVlabs/Differentiable-Global-Router` | `git ls-remote` returns refs (main, publish) | **Confirmed; the report's "no open-source code found" (W2) was wrong** |
| GANGR: up to 40% faster, 0.002% worse; "omits the largest benchmark" | 40% and 0.002% in the notes; the omission is in none | Partly confirmed; omission unverified |
| Gradient-Guided RC Weighting "overlaps your existing timing weights" | Parts 245-254 | **Confirmed. The report ranked it #2 and was wrong to** |

**What the outside texts add to the report:** one lead (Bai et al.), one correction (the DGR repository exists), one confirmation
of an error in the report's ranking. **What the report adds to them:** the parallel-scheme table, ISPD 2008 residues and the
published-versus-ours comparison, the theory and the exponential-time-hypothesis status, the contest podiums, the per-design
HeLEM-GR correction.

## 5. Corrections to the report found in stage 2
1. Cards 2 and 6 are already done, card 7 closed (section 2). The report's "three ideas clear the 5% bar" stands as a statement
   about the papers, but two of the three are already in our flow.
2. "No open-source code" for DGR is wrong: the repository exists.
3. Bai et al. 2024 is missing from the report.
4. Card 4 is partly in (Parts 119, 157, 159).
5. Card 5 is in for layer assignment and the 3D passes (Part 116); the 41% waiting is measured there.

## 6. What stage 2 did not do
- No router source audit beyond the lines cited; no experiment run.
- Bai et al. and the 2.6% blackparrot_h figure are open.
- The blind/hidden designs of the contests were not held out from us; the ISPD 2027 contest is out of scope.

## 7. Eleven ideas from the web-search survey runs (added 2026-12-21, for review)

Source: OpenRouter runs `llm_ask/answers/20261220-212221` (GPT-6.3 Astra, cards N1 to N8), `20261220-235721` (Grok 4.7, card N9) and `20261221-003407` (Claude Fable 5.2 and Gemini Helium reruns, cards N10 and N11), web-search prompt, 2006 to latest. Each source paper's
title was looked up in Crossref and is listed below as verified or not. **Verified means the paper exists, not that
the idea works here or that the model's reading of it is right.** The model gave no gain figures, so none are quoted;
nothing here has been tested. "Our record" is a keyword search of `HISTORY_COST_SWEEP.md`, this file and
`gr/pd39route.cpp`: zero hits is not proof of absence under another name. "Odds of 5%" is my judgement
(**unverified**), not a measurement.

| New # | Idea | Source (title lookup) | What it is | Our record | Cheapest test | Odds of 5% |
|---|---|---|---|---|---|---|
| N1 | Cyclic subnet locking | Hu, *Completing High-quality Global Routes*, ISPD 2010 (verified) | Large, expensive subnets become eligible for reroute only every k-th round, staggered by subnet id | Searched "cyclic", "BFG", "reroute period", "cool-down", "back-off": none. Existing "locked" hits (history lines 2235, 3492, 6809; source line 667) mean something else | Replace the reroute-eligibility rule with an area-dependent period; measure maze calls and wall time at equal overflow | Runtime, not overflow: possible on the slow tier, small for score |
| N2 | Path-length budget in maze search | Liu, *NCTU-GR 2.0 ... Bounded-Length Maze Routing*, TCAD 2013 (verified) | Prune search states whose length plus minimum remaining distance exceeds a per-subnet detour budget, even inside the box | Searched "length budget", "detour budget", "bounded-length": none. Our box growth (Part 51) bounds the area, not the length | Add a length coordinate to the maze state with budget = L0 x factor; relax on failure; compare time and overflow on adaptec1 | Medium for runtime; overflow effect unknown |
| N3 | Three-terminal simultaneous reconnection | Xu, *MGR: Multi-level Global Router*, ICCAD 2011 (verified) | At a congested degree-3 junction remove its three branches and rejoin all three at the cheapest meeting cell | **Partly in:** the exact 3-terminal Steiner point is used when a tree is built (history lines 2428-2531, source 2449-2477), but under length cost, not under current congestion prices during repair | Offline: on routed adaptec1, count degree-3 junctions on overflowed edges and the cost gain of the best meeting cell versus the current junction | Low to medium |
| N4 | Sink-detour edge flips | Alpert, *Prim-Dijkstra Revisited* (PD-II), ISPD 2018 (lookup returned the shorter title "Prim-Dijkstra Revisited", 2018, at 0.49 similarity: **not matched by machine**; I believe it is the same paper) | Reparent a subtree to cut driver-to-sink detour for a small wire increase | Searched "edge flip", "edge exchange", "reparent": none. But Parts 238 and 239 found critical trees only 0.5 to 1.0% above the Steiner minimum, which caps this | None until Parts 238 and 239 are reread; probably closed by them | **Low** (the headroom is under 1%) |
| N5 | Competitive layer displacement | Yu, *TILA*, ICCAD 2015 (verified; model marked it probable) | A critical wire takes a scarce fast layer by displacing the least timing-sensitive occupant, committed only if the score improves | **Related:** oroute Part 16 (cooperative eviction, "no decisive fixture") and Part 191 `PD39ROUTE_REFINE_EVICT` (blocker eviction chains for overflow). Not timing-driven, and not layer-specific | ISPD 2025 only: at saturated upper-layer edges list critical requesters against incumbents and count how many swaps would improve the contest score, offline | Medium for 2025 only |
| N6 | Floating hotspot boundaries | Wu, *GRIP*, journal version TCAD 2011 (verified; the 2009 DAC title was not matched) | In a windowed optimisation, let boundary crossings slide along the window edge instead of freezing them | Searched "boundary terminal", "boundary crossing", "fixed boundary": none. Our column-generation and large-neighbourhood windows (Parts on exact LNS) were not reread for this | Read how the LNS window handles terminals; if frozen, allow a short interval and charge the reconnection | Low to medium |
| N7 | Mixed-strategy reroute portfolio | Siddiqi, *A Game Theory Based Post-Processing Method*, IEEE Access 2017 (verified) | Pick the repair operator by its observed success per unit time, by congestion cluster type | Searched "operator ... success", "adaptive neighbourhood", "bandit", "UCB": none. `reorder_portfolio.py` portfolios whole runs, not operators | Log per-operator success and time in the slow tier first; build selection only if the spread is large | Low to medium; needs several operators to choose between |
| N8 | Owner-specific reservations in repair | Ahrens, *Faster Goal-Oriented Shortest Path Search for Bulk and Incremental Detailed Routing*, Math. Programming (verified; Crossref gives 2023, the model said 2024) | During repair, keep unchanged conflict-free trunks reserved for their owners, to stop displacement cascades | Searched "reservation", "owner", "trunk", "churn": only the unrelated pin-density reservation (Part 269) and the reroute-everyone churn notes. Card 8's pin-access question (section 2) is a close neighbour | Count in a late repair pass how often a rerouted net displaces a clean net; if rare, drop | Low |
| N9 | Dynamic Local Usage (tile-internal wiring model) | Bihler and Blankenburg, *Dynamic Local Usage: An Accurate Model for Usage of Tile-Internal Wiring in Global Routing*, DAC 2025, DOI 10.1109/DAC63849.2025.11132507 (verified; named by Grok 4.7, not by Astra) | Charge a tile's capacity for the exact wire shapes between pins and the tile's edges, rather than a pre-estimated pin-access cost, and optimise the route down to the pin shapes | Searched "tile-internal", "local usage": none. Nearest is Part 269's pin-density reservation, which is a fixed estimate. **Paper check:** the DAC text itself was not found open. The author's dissertation, *Dynamic Local Usage in BonnRouteGlobal* (University of Bonn, handle 20.500.11811/11185, open PDF), was downloaded and read as text. It evaluates only on industrial chips (3 nm to 5 nm, 245,000 to 1.7 million nets) and reports changes against its own earlier router state, e.g. vias -6% to -14% and wire length -5% to -12% for the added x-y-optimisation step, **not** against ISPD inputs (the word ISPD does not occur in it). The tables compare the optimisation variants with each other, so they do not isolate the usage model | Not testable on ISPD data: the 2008 and 2024 files give capacity per tile edge and no pin-shape geometry (**unverified** for the 2025 inputs; check `.net` pin records first) | **Low for contest score** (contests score tile-edge overflow, not wire shapes), possibly real for a production flow |
| N10 | Partial-tree rip-up and reconnection | Gemini Helium's rerun, from *A Fast Routability-Driven Router for FPGAs*, FPGA 1998, and *BoxRouter 2.0*, ICCAD 2007 (both titles verified) | Detach only the branches that cross an overflowed edge and search back to the surviving tree, instead of ripping up the whole net | **Already done.** Part 67 (`pd6route`, `PD6ROUTE_PIECES=1`): a 2-pin piece is removed and the two parts of the tree are rejoined by one maze search from every tile of one part to any tile of the other, which is more freedom than NTHU's endpoint-only reconnect. newblue1 overflow 236 to 90 (-62%). On in `standard.env` for refinement and the region stage, and for the slow tier (`PD9ROUTE_SLOW_PIECES=1`, Part 71). Still whole-net: the 3D tree-DP passes rebuild a net (source comments at lines 159 and 199) | none (the 3D passes are a separate question: whether piece-level rebuild helps there is **not tested**) | Already in |
| N11 | Topology contraction, then per-cluster solves | Abuzaid et al., *Contracting Wide-area Network Topologies to Solve Flow Problems Quickly* (NCFlow), NSDI 2021 (named by Fable's rerun with a wrong first author, none in Crossref; author list and claim taken from search-result excerpts, page text not read) | Solve the flow problem on a contracted network first, then solve each cluster in parallel and reconcile. The authors report near-deployed quality and about 8x faster in the median, on wide-area network traffic engineering, not routing | **No multilevel solve found.** Our coarse cells (`PD11ROUTE_PATTERN_CELL`, source lines 98-112, 602, 9004) only schedule disjoint batches. Part 38 (subnet decomposition of large nets) was negative. MGR's coarse-grid routing, the nearest published router idea, was a candidate in the Astra run and has no Part either | On routed adaptec1 and an ISPD 2024 design: contract tiles 4 to 1, solve the fractional routing there (our fractional bound tools), count how many fine-grid boundary crossings the coarse flow fixes and compare with the current windows. Offline, no router change | **Low to medium.** The claimed gain is runtime, our slow tier is the runtime cost (Part 71), and the 2008 gains we need are overflow |

**Reading across the eleven.** Only N2 and N1 look like the 2008-style speed and search ideas the report found nothing
better than our records for; both are runtime ideas, so they are unlikely to move overflow by 5%. N4 is probably closed by Parts 238
and 239. N5 is the only one that might matter for ISPD 2025 scoring. N10 turned out to be already done (Part 67), a reminder that a keyword search can miss our own work: the first grep for it found zero hits and the router comments found it. N11 is the only card from outside routing. None is proposed for implementation:
the hold on changes stands, and each needs the offline count in its "Cheapest test" column first.
