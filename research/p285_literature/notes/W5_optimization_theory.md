# W5: Optimization theory and mathematics relevant to global routing (written 2026-12-20)

Depth key: **opened** = the page or its text was read by this worker; **snippet** = search-result text only (unverified). PDFs were read as text with Ghostscript where WebFetch could not. Wikipedia and hackernoon could not be fetched (domain safety check failed). Nothing here was checked against the GPT-6 or Gemini texts (not read, per instruction). The contests' "blind"/"hidden" designs were not held out from us (statement required by the brief).

## Q3. The mathematical model of global routing, hardness, approximation

### Takeaway
Global routing is Steiner-tree packing in a capacitated graph (a min-max-congestion or min-cost integer packing problem). Its fractional relaxation is a multicommodity flow / min-max resource sharing problem solvable to (1+ε) by multiplicative-weights schemes. The integer problem is NP-hard even for two-terminal nets. Rounding the fractional solution is the standard bridge to integer routes.

### Cited Findings
- Vygen's lecture: global routing = "pack Steiner trees with respect to these edge capacities" in a grid graph; "Even simple special cases are NP-hard!"; the fractional relaxation is multicommodity flow; combinatorial FPTASs: Shahrokhi-Matula 1990, Plotkin-Shmoys-Tardos 1991, Young 1995, Grigoriadis-Khachiyan 1996, Garg-Könemann 1998, Fleischer 2000, Karakostas 2002; randomized rounding (Raghavan-Thompson 1987/1991) gives an integral solution violating capacities only slightly *if edges have sufficient capacity*; applied to Steiner trees instead of paths and efficient on large instances (Albrecht 2001). — [Vygen, Global Routing slides, 2009](https://www.or.uni-bonn.de/home/vygen/files/hz3h.pdf) (**opened**, text extracted)
- The same slides define min-max resource sharing: customers = nets, block = convex hull of Steiner trees per net, resources = edge capacities plus power, yield, timing; block solver = a Steiner-tree approximation under the current prices; randomized rounding with a Chernoff bound on the congestion λ. — same source (**opened**)
- Albrecht, Kahng, Mandoiu, Zelikovsky: multicommodity-flow algorithm for buffered global routing, "provably good", "near-optimal results ... with a practical runtime" (the abstract names no numbers, no chips, no bound). — [arXiv cs/0508045](https://arxiv.org/abs/cs/0508045) (**abstract opened**)
- Search snippets (**not opened**, unverified): NP-completeness of feasibility even for two-terminal nets (Raghavan-Thompson, IBM RC 12806) and for edge-disjoint paths in planar grids; min-congestion ≈ multicast congestion. Found by the search, URLs [Raghavan-Thompson RC12806](https://www.cs.auckland.ac.nz/~cthombor/Pubs/VLSI/RC12806.pdf) and [Vygen montreal](https://www.or.uni-bonn.de/home/vygen/files/montreal.pdf); neither opened.
- Müller, Radke, Vygen, "Faster min-max resource sharing in theory and practice", Math. Prog. Comp. 3 (2011): FPTAS used for global routing in the Bonn tools; keywords include parallelization; "practical runs much better than theoretical bounds" is from search-result text only. — [DOI](https://link.springer.com/doi/10.1007/s12532-011-0023-y) (**snippet; paper not opened**)
- Blankenburg 2021: min-max resource sharing FPTAS by multiplicative weights, O((|C|+|R|)/δ²·log|R|) oracle calls, "local weak duality" gives that the second-highest congestion is also near-minimal (not the third); no experiments mentioned on the page. — [arXiv 2111.06820](https://arxiv.org/abs/2111.06820) (**abstract opened**)

### Inferences
- Our router's multiplicative-weights prices, Steiner-tree oracle per net and Raghavan-Thompson-style rounding (Part 233) are the textbook structure; nothing in the model is missing. The distance between the theory and us is in the **integer step**: the rounding guarantee needs spare capacity, and our residues (a few to thousands of overflow units on saturated hotspots) are exactly the regime where it does not apply.
- Blankenburg's "second-highest also minimal" is a statement about congestion ordering, not total overflow; it says nothing directly about total overflow (our metric). Unverified how it would transfer.

### Gaps
- No source opened gives an approximation-ratio hardness (APX-hardness) statement for min-congestion Steiner packing; only "NP-hard" claims. Not found.
- Müller-Radke-Vygen and Müller's thesis ([bonndoc](https://bonndoc.ulb.uni-bonn.de/xmlui/bitstream/20.500.11811/7208/1/4782.pdf)) not opened, so no verified numbers for how close to optimal the Bonn router gets, or its parallel scheme (that belongs to W9/W7 too).

## Q1/Q2. Methods and what exists for them

### Takeaway
Fast multicommodity-flow theory has moved far past Garg-Könemann, but every faster scheme found is either not practical (almost-linear, via oblivious routing) or a refinement of the multiplicative-weights loop we already run. No evidence found that any of them improves *last-unit overflow*; they target fractional (1+ε) accuracy.

### Cited Findings
- Mądry 2010: faster (1−ε) schemes for max multicommodity flow, weighted version and max concurrent flow, by combining Garg-Könemann/Fleischer with dynamic graph algorithms; running times near the Ω(mn) flow-decomposition barrier (up to polylogs). — [arXiv 1003.5907](https://arxiv.org/abs/1003.5907) (**abstract opened**)
- Kelner-Lee-Orecchia-Sidford: ε-approximate undirected max flow in O(m^{1+o(1)}ε⁻²); max concurrent multicommodity flow with k commodities in O(m^{1+o(1)}ε⁻²k²); reduces both to constructing low-competitive-ratio oblivious routings. — [arXiv 1304.2338](https://arxiv.org/abs/1304.2338) (**abstract opened**)
- Chen and Ye (ICALP 2024, DOI 10.4230/LIPIcs.ICALP.2024.45, arXiv 2304.11252): high-accuracy multicommodity flow algorithms; I could read only metadata, so the claimed running time is **unverified**. — [par.nsf.gov PDF](https://par.nsf.gov/servlets/purl/10563420) (**opened but unreadable**)
- Räcke / FRT: tree embeddings with expected O(log n) stretch; a 2025 FOCS paper by Kyng, Probst Gutenberg, Rieder gives a simpler tight analysis, a tight O(log n) ℓ1-oblivious routing, and parallel and distributed constructions. — [arXiv 2510.09124](https://arxiv.org/abs/2510.09124) (**abstract opened**)
- Oblivious routing in VLSI global routing: the search returned nothing connecting the two. (**snippet-level search only; absence is a narrow check: one query**)
- Rounding: Bansal-Jiang, "Decoupling via affine spectral-independence" (2025): Beck-Fiala bound Õ(√k+√log n) (resolving the O(√k) conjecture for k ≥ log² n), Komlós discrepancy Õ(log^{1/4} n) versus Banaszczyk's O(√log n); results are algorithmic, polynomial time, via SDP-guided discrete Brownian motion. — [arXiv 2508.03961](https://arxiv.org/abs/2508.03961) (**abstract opened**). A STOC 2026 listing and a Quanta article are search snippets only.
- Negotiated congestion (PathFinder, McMurchie-Ebeling 1995): iterative rip-up and reroute with history costs; convergence claimed empirically. A lecture slide set (search snippet) says Chan and Schlag (FPGA 2000) exhibited non-convergence cases and a bipartite special case that converges; FCCM 2025 (Shrivastava et al.) says PathFinder is poorly understood and fails on constrained instances (snippet). — [DBLP/DOI record](https://www.doi.org/10.1145/201310.201328) (snippet only), [lecture](https://www.esa.informatik.tu-darmstadt.de/archive/twiki/pub/Lectures/AlgorithmenImChipEntwurfDe/router-pathfinder.pdf) (not opened). No convergence proof for PathFinder found.
- Our own records already include: exact fractional lower bound by column generation (`cgbound`, Part 213: newblue7 main hotspot fractional optimum exactly 54; newblue7's residue 56 sits 54 at the optimum + 2 avoidable), LNS, IP, rounding (Part 233), PDLP availability in HiGHS (Part 275). — local file `HISTORY_COST_SWEEP.md` Parts 65, 213, 275 (**opened**)

### Inferences
- The Garg-Könemann → Fleischer → Mądry → Müller-Radke-Vygen line differs from ours mainly in using a *bounded step length per round* and a certified duality gap; our price update is the same multiplicative form. The cheapest test (below, card W5-1) is to export our per-net trees and prices at a stage end and read off the multiplicative-weights *dual gap* as a stopping and diagnostic number rather than as an algorithm change.
- KLOS-style almost-linear methods hide large polylog and quality constants; no evidence of use in any router. Low priority.

### Gaps
- No Raecke/FRT application to chip global routing found (one search). The brief's mention of such tree embeddings for interface problems is plausible but untested anywhere I found.
- No source opened that reports LNS or IP on ISPD 2008 overflow other than our own Parts. W1 owns the router papers.

## Q4. Recent mathematics: the exponential time hypothesis result

### Takeaway
What the user is probably thinking of: in October 2026 OpenAI and Anthropic each posted a claimed refutation of the Exponential Time Hypothesis (ETH) by a deterministic subexponential algorithm for counting satisfying assignments of k-CNF formulas (hence 3-SAT). It is a claim with Lean-checked proofs and no independent certification yet. It is **asymptotic and says nothing about practical SAT or routing**.

### Cited Findings
- Per a news blog (a single secondary source, **opened**, unverified against the papers): both labs say the core algorithm was found on 16 October 2026; OpenAI's manuscript "The Exponential Time Hypothesis is False" is dated 17 October (revised 25 October); Anthropic's "A 2^o(n) Time Algorithm for 3-SAT" is dated 26 October; both deterministically count #k-SAT in time 2^{O(n log log n/√log n)}; Anthropic says it used 14 million output tokens with no human input; Anthropic says it also refutes SETH; Anthropic's bound beats brute force on typical instances only for more than about 10^10,000 variables and its README says it "says nothing about solving formulas in practice"; Impagliazzo, Paturi and Williams were consulted and said that this "should not be taken as certification"; Williams called parts routine with "two or three alien-looking parts". — [letsdatascience blog](https://letsdatascience.com/blog/openai-anthropic-broke-1999-conjecture-both-found-it-oct-16)
- MIT hardness group: "ETH is Dead, Long Live SH" (arXiv 2611.02650, v1 2 Nov, v2 16 Nov 2026) says two recent results disproved ETH with slightly subexponential k-SAT algorithms, that most ETH-based lower bounds survive with adjusted exponents, and that the 1990 Satisfiability Hypothesis (Stearns-Hunt) is equivalent to a "Weak ETH" ruling out O(2^{n^{1−ε}}) 3-SAT. — [arXiv abstract](https://arxiv.org/abs/2611.02650) (**abstract opened, paraphrased by fetch tool**)
- Majdoddin, "Lowered crossover points of Anthropic's subexponential 3-SAT algorithm" (arXiv 2610.41622, 30 Oct 2026, 56 pp.): makes the recursion explicit and lowers the crossover sizes; its further claims are unverified. — [arXiv abs](https://arxiv.org/abs/2610.41622) (**opened**)
- Fischer, "The Hyperclique Hypothesis is False" (arXiv 2611.03880, 2 Nov 2026): an algebraic algorithm detects k-cliques in h-uniform hypergraphs in O(n^{(1−ε_h)k}), refuting that hypothesis and the k-AP Hypothesis; the abstract says it "is almost entirely due to AI". — [arXiv abs](https://arxiv.org/abs/2611.03880) (**opened**)
- Other titles seen but not opened: Hyperclique/OV constant-depth (2611.06231), "Simulating Nondeterministic Turing Machines in Subexponential Deterministic Time" (2611.11832), LAIF autoresearch (2612.01141). Listed in [search results](https://arxiv.org/pdf/2612.01141) only.

### Inferences
- Relevance to routing: none direct. Global routing hardness is NP-hardness (unchanged: nothing found says P vs NP moved) and no routing hardness result in this brief rests on ETH. The result matters only for fine-grained lower bounds ("no algorithm faster than X"), which we have not used. The honest conclusion: *do not expect a faster router from it*.
- The identification of "the recent result the user referred to" is an inference from search results; the user did not give a title. If the user meant another result (e.g., the Hyperclique result), see the Fischer entry.

### Gaps
- Primary papers (OpenAI, Anthropic) not fetched; every statement about them rests on one blog. Wikipedia ETH page could not be fetched. Current verification status as of December 2026 not found.

## Q11. What explains the last units of overflow on newblue1/3/7 and bigblue4

### Takeaway
The literature found gives no direct explanation; what exists is our own bound work. Theory says integer rounding of fractional solutions needs spare capacity and loses additively; our measurements show newblue7's 54 of 56 is forced (a fractional optimum), newblue3 has ~7000 units in one hotspot with a cut-certified 25336, and bigblue4's floor is not established.

### Cited Findings
- newblue7: fractional optimum of the main hotspot is exactly 54 (column generation, 10 rounds), residue 56 = 54 there plus 2 on one avoidable edge. — `HISTORY_COST_SWEEP.md` Part 213 (**opened, local**)
- newblue3: three isolated tiles equal their cut bounds (928); 32390 within 20 tiles of (487, 668) against a cut-certified 25336 for that hotspot. — Part 213 (**opened, local**)
- newblue1: weak-duality lower bound by Frank-Wolfe gave certified 0 and an averaged fractional routing at 374 after 1000 iterations (inconclusive); later column generation found fractional bound 0 but no whole-route solution below 22 (Part 208 title line, **not opened beyond its heading**). — Part 65 (**opened**), Part 208 (heading only)
- bigblue4: the whole-chip fractional bound was inconclusive: certified 0 because "large-net slack" (~2000, from nets with more than 7 pin nodes priced by subset trees) swamps a master near 135, above the integral record 88. — Part 275 (**opened, local**)
- Bansal-Jiang give the best known discrepancy bounds; the rounding error such methods guarantee is a function of per-row degree k (the number of nets sharing an edge), which for a saturated hotspot edge is in the hundreds (newblue7: 107 nets on one edge, Part 213), so the guarantee, Õ(√k + √log n), is of the same order as the whole residue. — [arXiv 2508.03961](https://arxiv.org/abs/2508.03961) (**abstract opened**); the 107-net figure from Part 213.

### Inferences
- The gap to published zero results on newblue is (unverified) not a rounding gap but a **capacity-model or demand gap**: if the fractional optimum is 54 on newblue7's hotspot and a published router reports 0, either their capacity/net treatment differs (e.g., the Part 212 exempt-net finding) or the cut bound relies on something we model differently. This is a W1 cross-check: confirm that published zero-overflow routers see the same capacities and the same exempt nets. Not resolved here.
- Discrepancy rounding has a proven ceiling near the residue size for hotspot edges with ~100 nets, matching why Part 233's rounding found only limited gains (see Parts 233-234 headings; results not read here).

### Gaps
- No published explanation for last-unit overflow found. No published newblue overflow numbers opened by this worker (W1's job).

## Coverage log

Queries run (WebSearch, 12): ETH refuted 2026; global routing multicommodity flow hardness; Mądry multicommodity; PathFinder convergence theory; ETH OpenAI Williams verification; Bansal-Jiang discrepancy; Räcke oblivious routing; McMurchie-Ebeling PathFinder; negotiated congestion proof; Müller-Radke-Vygen; almost-linear multicommodity flow; Chan-Schlag.
Opened in full or as readable text: Vygen "Global Routing" slides (hz3h.pdf); arXiv abstract pages 1003.5907, cs/0508045, 2111.06820, 1304.2338, 2508.03961, 2510.09124, 2611.02650, 2610.41622, 2611.03880; letsdatascience blog; local `HISTORY_COST_SWEEP.md` Parts 65, 213, 275 (parts).
Opened but unreadable: Vygen rs-new.pdf (text extraction empty), Chen-Ye ICALP 2024 PDF, Princeton ToN.pdf.
Fetch failures: en.wikipedia.org, hackernoon.com (domain check failed).
Seen in search, not opened: Raghavan-Thompson RC12806, Garg-Könemann, Fleischer, Müller-Radke-Vygen full text, Müller thesis, Blankenburg-others, PathFinder paper, Chan-Schlag, FCCM 2025 Shrivastava, Quanta Bansal-Jiang article, OpenAI/Anthropic primaries, 2611.06231, 2611.11832, 2612.01141.
Not covered: Fischer-Hyperclique relevance; PCB/FPGA parallelism; real-benchmark evidence for LNS/IP in the literature; Räcke applied to VLSI (one query); PathFinder convergence beyond snippets; learning-based, GPU (other workstreams). Fewer than 16 tool calls of searching per area: coverage is a first pass.

## Idea cards

Fields per brief 6B. Full text opened: no for all (abstract or slides only) except where stated.

**W5-1. Dual-gap certificate from the resource-sharing view**
- Source: Müller, Radke, Vygen 2011 ([link](https://link.springer.com/doi/10.1007/s12532-011-0023-y)); Blankenburg 2021 ([link](https://arxiv.org/abs/2111.06820)); Vygen slides (opened).
- Mechanism: multiplicative-weights loop with a computable dual lower bound at every round (prices give a bound on optimal congestion), so the run states when to stop and how far it is from the fractional optimum.
- Evidence: theory plus the Bonn router (real chips; numbers not read). ISPD inputs: unknown. Full text: no.
- Stage: pricing loop / diagnostics.
- Cheapest test: at the end of the standard flow on newblue1 compute the dual value of the final prices (sum over nets of the cheapest tree cost under the prices, minus capacity times price); compare with the cgbound value. Metric: gap in overflow units. Effort: 1 day (a tool beside `lpbound`). Confidence: low-medium (the gap likely equals what Part 65/213 already measured).

**W5-2. Capacity/exempt-net audit against zero-overflow publishers**
- Source: our Part 213 bound plus W1's results; not a paper idea.
- Mechanism: reconcile why a cut-certified fractional floor (54 on newblue7) coexists with published 0, by running our verifier on a published router's route if available.
- Evidence: none yet. Stage: model. Cheapest test: obtain a published 0-overflow route (W1), run `gr_verify` and eval2008; compare capacity read. Effort: depends on W1. Confidence: low (unknown).

**W5-3. Discrepancy rounding with a better algorithm**
- Source: Bansal-Jiang 2025 ([link](https://arxiv.org/abs/2508.03961)).
- Mechanism: SDP-guided Brownian rounding with affine spectral-independence for sparse set systems.
- Evidence: theory only; no routing use found. Bound is a worst case over arbitrary set systems.
- Stage: Part 233's random-walk rounding. Cheapest test: none cheap; rows have degree ~100, and the bound is Õ(√k+√log n), about 10-15 per edge, not below our residue sizes. Likely not worth building. Effort: weeks. Confidence: low.

**W5-4. Räcke/FRT trees for the interface of window problems**
- Source: Kyng-Probst Gutenberg-Rieder 2025 ([link](https://arxiv.org/abs/2510.09124)); CLAUDE.md plan.
- Mechanism: hierarchical decomposition with oblivious routing across region boundaries to seed demand priors.
- Evidence: theory (O(log n) tight); no routing results found. Stage: price seeding (RUDY already closed negative, Part 44). Cheapest test: seed prices from an oblivious-routing load; one design. Effort: 1-2 weeks. Confidence: low.

**W5-5. Almost-linear / high-accuracy multicommodity flow**
- Source: KLOS ([link](https://arxiv.org/abs/1304.2338)); Chen-Ye.
- Evidence: theory; constants unknown. Not recommended; no test.

**W5-6. ETH refutation**
- No test: no routing implication. Report as context only.

Ranking: none of the W5 cards clears the 5% bar by evidence; W5-1 is the only one cheap enough to run and it is diagnostic.
