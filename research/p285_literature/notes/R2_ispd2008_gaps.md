# R2: closing the ISPD 2008 gaps left by W1 and W5

Written 2026-12-20 (a server date header read 18:20 GMT during the work). Method: PDFs downloaded with `curl` into `/Users/bobboyd/Code/GlobalRouterTemp/p285_r2/` (untrusted data; scripts elsewhere), text extracted with Ghostscript `txtwrite`; where a table was an image, `tesseract` was tried. "Opened" means the extracted text was read by me. Anything not checked is marked **unverified**. The contests' "blind"/"hidden" designs were not held out from us (statement required by the brief). I did not read the GPT-6 or Gemini texts and did not modify anything under `/Users/bobboyd/Code/Global Router` (I read `STANDARDS_HISTORY.md` lines 300-316 and two benchmark `.gr` files, read-only).

## Q(a). Resolving the conflicting published numbers, from primary tables

### Takeaway
All the conflicting figures are explained by different versions or runs of the same routers, and every number below is printed in a table I opened. Best published residues on the hard four, by primary table: newblue7 **54** (FastRoute 4.1 own paper, and NTHU-Route 2.0 author page), newblue4 **136** (GRIP after its overflow step; FastRoute 4.1 and NTHU-Route 2.0 report 142 and 138), bigblue4 **138** (FastRoute 4.1), newblue3 **31024** (NTUgr, post-contest). None is below ours (newblue3 30914, bigblue4 88, newblue4 132; newblue7 56 against a published 54 that equals our own certified floor).

### Cited Findings

**NTHU-Route 2.0, bigblue4: 182 / 160 / 162 / 256 are four different runs.**
- 182: the contest run (7533 s, max overflow 2), W1 read it in the contest slides. Not re-read here beyond a grep, see W1.
- **162 (131.6 CPU min)** and newblue7 **62 (143.9 min)**, newblue4 138 (96.7 min), newblue3 31454 (122.4 min): Table IV of the ICCAD 2008 paper; the same paper's Table IV shows NTHU-Route (version 1) failed to produce a solution on bigblue4, newblue5 and newblue7 (out of memory, as its text says). — [Chang, Lee, Wang, NTHU-Route 2.0, ICCAD 2008](https://www.cecs.uci.edu/~papers/iccad08/PDFs/Papers/05A.1.pdf) (Table III-IV, conclusion and references read; text from the start to the middle was read by W1)
- **160 (82.2 min)** bigblue4, **54 (107.8 min, wirelength 355.22e5)** newblue7, newblue4 138, newblue3 31454: the author page, whose table is headed "as of 10/20/2008" and whose footer says "Last updated: 3/1/2010". So the page holds a later run than the ICCAD paper's table (bigblue4 162 -> 160, newblue7 62 -> 54). — [NTHU-Route 2.0 page](https://www.cs.nthu.edu.tw/~tcwang/nthuroute/) (whole page read)
- 162 appears again as a re-run by others: FastRoute paper Table III (6159 s) and GRIP Table II. — [FastRoute (Pan, Xu, Zhang, Chu)](https://citeseerx.ist.psu.edu/document?doi=148ba448457cdb87286234864b22ca8ec4c30dba&repid=rep1&type=pdf); [GRIP](https://jlinderoth.github.io/papers/Wu-Davoodi-Linderoth-10-PP.pdf)
- 256: BFG-R's default-mode run on its own machine (W1). Not re-read.
- Conclusion: the author-page figures (160, 54) are the best the authors printed; the paper's printed figures are 162 and 62.

**FastRoute 4.1, newblue7: 54 (the authors) vs 58 (SPRoute).**
- FastRoute's own paper, Table III: newblue7 **54**, wirelength 352.9e5 (via 166.8, sum of the two columns shown), **16,888 s** (scaled to 2.8 GHz); bigblue4 **138** (2144 s); newblue4 142 (2140 s); newblue3 31532 (1353 s). Table IV repeats 54, 138, 142, 31532. The paper states FastRoute 4.1 uses "a single set of tuning" while "all the participants in ISPD 08 contest use benchmark specific tuning". — [FastRoute paper](https://citeseerx.ist.psu.edu/document?doi=148ba448457cdb87286234864b22ca8ec4c30dba&repid=rep1&type=pdf) (the experiment section, Tables II-IV, and the virtual-capacity section read; this is a CiteSeerX copy of a paper that appeared as VLSI Design 2012, Article 608362; I could not open the journal PDF (403), so which revision this copy is is **unverified**)
- 58 (28,044 s on a 28-core machine) is SPRoute's own re-run of FastRoute 4.1 (W1 read the table; I re-checked the paper's livelock and table sections by search only). — [SPRoute](https://csl.yale.edu/~rajit/ps/sproute.pdf)
- The Iowa State page snippet (54 at 51,809 s) disagrees with the paper's 16,888 s; I could not load that page (rejected request), so the time difference is unexplained and **unverified**.
- Conclusion: 54 is the authors' number from their own machine and tuning; 58 is a different machine and a re-run, a plausible parameter or timing-dependent difference. Not a contradiction in the code's reported result.

**NTUgr: 31106 (contest) vs 31024 (later).** FastRoute's Table III prints NTUgr newblue3 **31024** at 53,040 s, newblue4 142 (67,086 s), newblue7 310 (86,730 s), bigblue4 188 (24,786 s), newblue1 6 (58,650 s). The contest slides (W1) print 31106. So 31024 is a post-contest figure that FastRoute's authors quote; the NTUgr paper itself was not opened. — [FastRoute paper](https://citeseerx.ist.psu.edu/document?doi=148ba448457cdb87286234864b22ca8ec4c30dba&repid=rep1&type=pdf), Table III. BoxRouter 2.0 figures in the same table (newblue3 38958, newblue4 200, newblue7 208, bigblue4 472) are "quoted from the ISPD08 contest results" per the paper's text, so they are the contest numbers.

**Other primary-table numbers, hard four** (all from tables opened here):
| Router | newblue3 | newblue4 | newblue7 | bigblue4 | Source |
|---|---|---|---|---|---|
| FastRoute 4.0 | 31634 | 144 | 62 | 152 | GRIP Table II |
| FastRoute 4.1 | 31532 | 142 | **54** | **138** | FastRoute Table III |
| NTHU-Route 2.0 (paper) | 31454 | 138 | 62 | 162 | ICCAD 2008 Table IV |
| NTHU-Route 2.0 (author page) | 31454 | 138 | 54 | 160 | author page |
| NTUgr | 31024 | 142 | 310 | 188 | FastRoute Table III |
| BoxRouter 2.0 (contest) | 38958 | 200 | 208 | 472 | FastRoute Table III |
| GRIP, before / after overflow step | 52518 / 45960 | 196 / **136** | 110 / **54** | 232 / 180 | GRIP Table II |
| SPRoute sequential / FastRoute 4.1 re-run | 31270 / 31284 | 138 / 136 | 76 / 58 | 138 / 138 | W1 (SPRoute Table) |
| Game-theory post-process on NCTU-GR 2.0 | 31786 (from 37118) | 146 (from 162) | 58 (from 66) | 176 (from 214) | patent tables, below |

### Inferences
- The residues 54 / ~136-138 / ~138 are reproduced by three unrelated methods (FastRoute 4.1, NTHU-Route 2.0, GRIP), with different machines. This supports W1's inference that they sit near an input-forced floor, but it is an inference; the only certified floor is our own newblue7 bound (Part 213 as quoted in W5).
- newblue3: the best published 31024 is 110 above our 30914 (ours is 0.35% lower). Below the 5% bar.

### Gaps
- The contest slide's bigblue4 182 was not re-opened here (taken from W1).
- FastRoute 3.0 and 4.0 papers (separate) were not opened; FastRoute 4.0's numbers are only via GRIP's table.

## Q(b). Any ISPD 2008 result on the hard four dated 2013-2026

### Takeaway
I found one real post-2012 line of work that reports the hard four, from King Fahd University of Petroleum and Minerals (Siddiqi and Sait): a game-theory rip-up-and-reroute post-processor, documented in two US patents (filed 2018 and 2019) and a 2017 IEEE Access paper (abstract level only). Its figures are above ours and above the 2008-2012 bests. **No 2013-2026 result I found reaches zero or goes below our records**, and no 2013-2026 paper reports a number below 54 on newblue7. This is a statement about my searches (about 10 queries, listed below), not proof none exists.

### Cited Findings
- Patent US 10,409,944 B2 (filed 2018-01-12, published 2019-09-10, inventors Siddiqi and Sait, assignee King Fahd University of Petroleum and Minerals) and its continuation US 10,891,416 B2 (filed 2019-07-26, published 2021-01-12): a game-theory post-processing for rip-up and reroute. Nets are players; the pure strategies are different ways to rip up and reroute a net's spanning tree; mixed strategies are estimated from how often each pure strategy reduced overflow or wirelength; the game runs until a Nash equilibrium or a runtime limit. — [Google Patents US10409944](https://patents.google.com/patent/US10409944) and [US10891416](https://patents.google.com/patent/US10891416) (page text read; Table III and IV read)
- Patent Table III (NCTU-GR 2.0 solutions, hours in the first column of each pair, total overflow, a 12 h cap), improved by the method: newblue3 37118 -> 31786 (12.69% gain, 0.8 h extra), newblue4 162 -> 146, newblue7 66 -> 58 (gain 0), bigblue4 214 -> 176. Table IV (BFG-R solutions, 24 h cap): newblue3 33864 -> 31752, newblue4 220 -> 180, newblue7 484 -> 410, bigblue4 438 -> 330. The text says "the difference between sigma and Delta remains zero or very small, even when beta is much bigger than alpha", i.e. the base routers stall, which is the same observation as FGR's "last gasp". Benchmarks: the ISPD 2008 suite, with four "hard-to-route" problems. — same patent pages. Note the patent's own Table II prints some grid and capacity values that differ from the benchmark files (e.g. "bigblue4 403 x 205"; "adaptec1 227 x 227"), so I treat that table as unreliable and used only Tables III and IV.
- The related papers are Siddiqi and Sait, "A Game Theory Based Post-Processing Method to Enhance VLSI Global Routers", IEEE Access 5, 1328-1339 (2017), and Sait and Siddiqi, "A stochastic evolution algorithm based 2D VLSI global router", Integration 53, 115-125 (2016). Seen only as listing text (DOAJ, KFUPM repository: 403 on both; IEEE Xplore PDF requests returned 418). **Not opened**; their per-design tables are unverified.
- Contest follow-up in 2012: the NCTU-GR paper's narrative says that on the four hard designs, among four routers, untuned NCTU-GR was best on newblue4, NTUgr on newblue3, and FastRoute 4.1 on newblue7 and bigblue4; the untuned router completed 12 of 16 designs; its Tables III-IV are images and the OCR of them was unusable for the hard rows. — [Dai, Liu, Li, NCTU-GR, IEEE TVLSI 20(3), March 2012](https://ir.lib.nycu.edu.tw/server/api/core/bitstreams/476e0dec-bd86-4a3c-90c9-a6c133de7229/content) (narrative of Section VI read; no per-design numbers for the hard four obtained)
- NCTU-GR 2.0 (Liu, Kao, Li, Chao, IEEE TCAD 32(5), 2013, pp. 709-722): multithreaded, collision-aware, "task-based" concurrency, speed-up 2.71x and 3.12x on four cores. The table could not be opened (the NYCU PDF link returned 404; scholar.nycu 403). Its hard-four numbers appear only through the patent (NCTU-GR 2.0 as base: 37118 / 162 / 66 / 214) and SPRoute (W1: 37182 / 172 / 286 / 512 for "regular" mode). — [record](https://ir.lib.nycu.edu.tw:443/handle/11536/21646), search-result summary only
- A 2014 ACM paper, "A Study on Unroutable Placement Recognition", states (search snippet only, **not opened**) that no router has overflow-free results for newblue3, newblue4, newblue7, bigblue4. — [ACM](https://dl.acm.org/doi/pdf/10.1145/2560519.2560522)
- Newer surveys: no 2015-2026 paper turned up that reports ISPD 2008 overflow on the hard four in my queries (queries: "newblue7 ... 2019 2021 2023", "ISPD08 ... 2015..2026 GPU / deep learning / reinforcement", "arXiv ISPD 2008 2024-2025", "ISPD 2008 benchmarks 2015-2023" (W1), "Lagrangian ... thesis", "Siddiqi Sait ..."). The ISPD 2024 / 2025 work is in W2 and reports on different benchmark sets.

### Inferences
- The game-theory patents give an independent measure of the stall: after a long run the base router's overflow no longer falls, and a post-processor with a different move set removes another 0-17% on bigblue4 and newblue4 within hours. That matches the use of a separate repair stage in our flow (LNS, columns, IP), so it is a confirmation of structure, not a new tool.
- No 2013-2026 hard-four result is below ours, so the literature offers no new target number.

### Gaps
- IEEE Access 2017 and Integration 2016 full texts (paywalled or blocked): their per-design tables were not read. NCTU-GR 2.0 TCAD table not read.
- Nothing searched in Chinese, Japanese, Korean or in theses repositories (only English web search).

## Q(c). Do published zero-overflow routers treat nets over 1000 pins or capacity differently; is a zero-overflow route file downloadable?

### Takeaway
The rule is the contest's own, so every ISPD 2008 router may skip those nets; the published papers I opened do not say what each router does, except indirect hints. A downloadable zero-overflow route file exists on paper (NTHU-Route 2.0 author page lists "Output Data" for all 16 designs) but the host (`vlsicdb.cs.nthu.edu.tw`) no longer resolves and the Wayback Machine has no copy I could reach; GRIP's solution page is also gone. So I could not obtain any file to verify.

### Cited Findings
- Official rule, quoted from the contest page: "If a net has more than 1000 sinks (i.e., #pins > 1000), you don't have to route it. If all pins of a net fall in the same tile, you don't have to route it." Scoring: each via adds k = 1 tile of wirelength (M1 to M5 adds 4); utilization is the sum of the widths of nets crossing an edge plus the minimum spacing times the number of nets; "if an edge's capacity is 0, the overflow of an edge is simply the actual usage". The contest page also says the benchmark pin positions are real coordinates and tiles are `floor((x - llx)/tile_width)`, and allows up to 4 CPUs in parallel and a 24 h wall limit. — [ISPD 2008 contest page](https://www.ispd.cc/contests/08/ispd08rc.html) (the page text read in full up to the CPU details)
- The benchmark files: in the copies under `/Users/bobboyd/Code/Global Router/gr/bench/`, newblue7 has 2 nets above 1000 pins (n146 with 13187 pins, n1479 with 17324 pins) and bigblue4 has 2 (n0 with 20766, n787 with 15214), counted by my own script (`pins.py` in the scratchpad). So the rule matters on exactly the four-design set where overflow remains, and agrees with our `STANDARDS_HISTORY.md` note ("every design has one or two"; Part 212). — local files, read-only
- FastRoute 4.1's Table II prints `#Routed Nets` and `Max Deg` for all 16 designs; `Max Deg` is at most 260 (bigblue2) and is 113 for newblue7 and 129 for bigblue4, while our count above shows nets of 13,000-21,000 pins in those two designs. So FastRoute's table counts only nets it routes and the giant nets are not among them; `#Routed Nets` is 1.65M of 2.64M for newblue7 and 1.13M of 2.23M for bigblue4, which also removes single-tile nets. This is the table's own evidence; the text does not say "we skip nets above 1000 pins" in the part I read, so the reason is an **inference**. — [FastRoute paper](https://citeseerx.ist.psu.edu/document?doi=148ba448457cdb87286234864b22ca8ec4c30dba&repid=rep1&type=pdf), Table II
- GRIP's Table I prints `# Nets` = 176715 for adaptec1 but 636195 for newblue4, 2635625 for newblue7, 2228903 for bigblue4 (total file counts for the last three, a routed-net count for the first); the text does not say how it treated >1000-pin nets, and its "capacity" columns differ from the files (newblue7 212 here, 122 in the patent's table, 80 + 20 in the benchmark file name), so I do not rely on that table for the model. — [GRIP](https://jlinderoth.github.io/papers/Wu-Davoodi-Linderoth-10-PP.pdf) (Table I read)
- None of NTHU-Route 2.0 (ICCAD), FGR (ICCAD 2007), BFG-R, SPRoute, GRIP or the contest slides contains a sentence on 1000-pin nets in the text I could extract: a text search for "1000", "1,000", "large net", "same tile" found nothing relevant in those files (grep over the extracted text; the NTHU-Route 2.0 ICCAD text I read only partly: its experiments are ISPD98/07/08 tables). Our `STANDARDS_HISTORY.md` records that NTHU-Route 2.0 leaves them out (found by comparing its routes net by net); I did not re-verify that.
- Route files: the NTHU-Route 2.0 page links `http://vlsicdb.cs.nthu.edu.tw/~lab221/nthuroute/result/{a1..a5,b1..b4,n1..n7}.res.gz` as "Output Data"; `curl` exit code 6 (cannot resolve host) and `nslookup` gives NXDOMAIN on 2026-12-20; the Wayback availability API returned no snapshot for n7.res.gz and b4.res.gz and the CDX service was offline ("Temporarily Offline"); the same author's `www.cs.nthu.edu.tw` paths for the PDFs return 404. GRIP's footnote 1 says solutions "can be downloaded at http://wiscad.ece.wisc.edu/gr/"; that URL now serves the lab's home page. BoxRouter's site (`www.cerc.utexas.edu`) did not connect from `curl` (code 000), so I could not look for BoxRouter output. — [NTHU-Route 2.0 page](https://www.cs.nthu.edu.tw/~tcwang/nthuroute/), [GRIP](https://jlinderoth.github.io/papers/Wu-Davoodi-Linderoth-10-PP.pdf), [WISCAD](http://wiscad.ece.wisc.edu/gr/)
- NTHU-Route 2.0's source can be had on request (a licence form, academic use only, per the page); a GitHub repository `luckyrantanplan/nthu-route` was seen in a search result only. The project already has NTHU-Route routes (`GlobalRouterRuns/p212/newblue7_late_nthu.route.xz` exists), so a published-router route for diagnostics is available locally; results from other routers are diagnostics only (memory: own-pipeline results only).

### Inferences
- A model difference through the 1000-pin rule is the only difference the sources support; I found no sign of a different capacity model in any opened source (all quote the contest's capacity rules). The question W5 raised (how 0 is published beside our fractional 54 on newblue7) is not raised by this evidence, since no router published 0 on newblue7: the best published is 54, equal to our floor. W5's "gap to published zero" refers to newblue1, where our router reaches 0 too.
- The published routes would let us cross-check capacity reading, but none is obtainable; the cheapest substitute is to run the NTHU-Route code on the two designs and compare its capacity reading and exempt-net handling against `gr_verify`, which the project has done before (p212).

### Gaps
- No source states, for FastRoute, NCTU-GR, NTUgr or BoxRouter, whether the giant nets are routed. Only the contest rule and FastRoute's table imply they are not.
- BoxRouter 1/2, NTUgr and Archer papers were not opened, so their handling is unknown.

## Q(d). The remaining entrants, one by one (what was reachable)

### Takeaway
Full text was opened for FastRoute 4.1 (journal copy), NTHU-Route 2.0 (conference), GRIP, NCTU-GR (2012 narrative), SPRoute, BFG-R and FGR (W1). Not reachable: NTUgr, BoxRouter 1/2, Archer, NCTU-GR 2.0 tables, FastRoute 3.0, Chi Dispersion, DpRouter, Labyrinth. MaizeRouter and Sidewinder reported no ISPD 2008 hard-design results in the text I read.

### Cited Findings
- **FastRoute 4.1** (opened: sections on virtual capacity, the experiments, Tables II-IV): rip-up and reroute where "virtual capacity" replaces the original capacity to guide the maze router instead of negotiated history. For each congested edge the virtual capacity is reduced by the overflow (`vc_e := c_e - o_e`), and after every iteration it is updated `vc_e := vc_e - o_e` with `o_e = u_e - c_e`, which can be negative, so the virtual capacity of an edge that is no longer congested rises again. Initialization by "Alternative Congestion Estimation" (ACE: usage assigned to 2-pin nets, small spans first, about 2% of run time). Maze cost is a logistic function of the virtual usage. Other parts: via-aware Steiner tree, 3-bend routing, spiral layer assignment with net and segment ordering. Table IV ablations (overflow / wirelength e5 / CPU s): without virtual capacity adjustment (VCA) newblue1 goes from 0 to 1362 and newblue5, newblue6, bigblue1-3 from 0 to 166 / 42 / 84 / 48 / 268, adaptec2 to 126, bigblue4 138 -> 648; without 3-bend newblue7 54 -> 86 and 138 -> 142; without tree adjustment newblue7 54 -> 80; with input-order layer assignment wirelength rises 5-11% with no overflow change. One thread, 2.8 GHz Intel, 32 GB. — [FastRoute paper](https://citeseerx.ist.psu.edu/document?doi=148ba448457cdb87286234864b22ca8ec4c30dba&repid=rep1&type=pdf)
- **NTHU-Route 2.0** (opened tables and conclusion): in the paper's Table III, on ISPD07, 2.0 gets newblue1 to 0 where Archer, BoxRouter 2.0, MaizeRouter, FGR 1.1 and NTHU-Route leave 494 / 400 / 1348 / 400 / 352, and newblue3 31454; on ISPD08 it is 28x faster than FGR 1.1 and 6.4-6.8x faster than NTHU-Route (version 1). The paper names its own next target: "the remaining 3 ISPD08 benchmarks (excluding the unroutable newblue3)". — [ICCAD 2008 paper](https://www.cecs.uci.edu/~papers/iccad08/PDFs/Papers/05A.1.pdf)
- **GRIP, the overflow step** (opened, Sections VI-C and VIII): after the main run, overflow appeared on only 3 of the ISPD08 benchmarks and sat in "very few hot spots"; GRIP defines small subregions around the hot spots "with their net assignments", applies the IP-based overflow procedure there and leaves other routes untouched. The overflow LP (RMLP-OV) generates candidate routes by column generation with dual-priced edge weights (Dijkstra on `-pi`), the pricing stops when the LP "tails off", and a branch-and-bound solver (CPLEX) solves ILP-OV. One subproblem sufficed for newblue7 (110 -> 54), two for newblue4 (196 -> 136), one for bigblue4 (232 -> 180), 38 for newblue3 (52518 -> 45960). Costs: 30 minutes wall time for column generation plus a 5-hour limit for the IP, per problem, on a shared Condor grid of 2 GB machines; the overflow step's wirelength penalty is about 0.11%. At most 40 candidate routes per net per column-generation round. Newblue7's first subproblem took 60 column-generation rounds, one net got 2292 candidates, the average was 24.67 per net. — [GRIP](https://jlinderoth.github.io/papers/Wu-Davoodi-Linderoth-10-PP.pdf)
- **SPRoute** is already in W1/W9 (livelock, thread reduction, the hard-four table). I re-grepped its text for the lock and livelock sections only.
- **MaizeRouter** (abstract and introduction): extreme edge shifting, edge retraction, interdependent net decomposition, garbage collection; ISPD07 results only (adaptec1-5, newblue1-3 via a comparison table); no ISPD08 table. — [MaizeRouter, ASP-DAC 2008](https://www.cecs.uci.edu/~papers/aspdac08/pdf/p226_3A-1.pdf)
- **Sidewinder** (Hu, Roy, Markov, SLIP 2008): an ILP-based advanced pattern router; a text search for "newblue", "2008" and "overflow" in the extracted text found nothing; no ISPD08 hard-design result. — [Sidewinder](https://web.eecs.umich.edu/~imarkov/pubs/conf/slip08-side.pdf) (grep only)
- **Chi Dispersion, DpRouter, Labyrinth**: only seen as references inside MaizeRouter and NTHU-Route 2.0 (earlier routers on ISPD98); no ISPD08 result exists in anything opened. No search beyond one query found any. — see Coverage log
- **Archer** (Ozdal and Wong, ICCAD 2007; TCAD 2009): history-based rip-up with a Lagrangian-relaxation Steiner-tree improvement; ISPD07 results appear in NTHU-Route 2.0's Table III (all ISPD07 designs, newblue1 494 / 682 on 2D / 3D, newblue3 31928 / 33394). Not an ISPD08 entrant (it does not appear in the contest's ranking; W1). Paper itself not opened (listing only). — [NTHU-Route 2.0 Table III](https://www.cecs.uci.edu/~papers/iccad08/PDFs/Papers/05A.1.pdf)
- **Stability and Scalability in Global Routing** (Han, Jeong, Kahng, Lu, SLIP 2011): shifting the gcell array relative to the pins (grid offset) changes the routing instance, and four academic routers on ISPD benchmarks show "scaling suboptimality and substantial noise"; one figure uses bigblue4 with NTHU-Route. Abstract and introduction read only. Relevant to our rule that noise is judged over several runs. — [UCSD paper](https://vlsicad.ucsd.edu/Publications/Conferences/277/c277.pdf)

### Inferences
- FastRoute 4.1 is the one entrant with a pricing form different from our listed ones: additive virtual capacity updated every round (a first-order, signed price), not multiplicative lambda nor history added when overflowed. Its ablation (overflow explodes without it, at no wirelength cost) says it is the load-bearing part of that router. Whether it duplicates our "present-demand pricing with history" is a Stage-2 cross-check; I did not find "virtual capacity" in the brief's section 2 list.
- GRIP's overflow step is structurally the same as our column-generation and IP repair (hot-spot windows, candidate routes priced by duals, an IP). The numbers it reaches (136, 54) are at or above ours, so there is no unreported ingredient there that would beat ours; the one detail we may not have is the "floating terminals" boundary treatment (W1-08).

### Gaps
- NTUgr, BoxRouter 1/2, NCTU-GR 2.0 (tables), FastRoute 3.0/4.0 papers, Chi Dispersion, DpRouter, Labyrinth: not opened; for BoxRouter the host `www.cerc.utexas.edu` never answered `curl` (code 000).
- Per-design wirelength for the hard four in the NCTU-GR 2012 paper: image tables, OCR unusable.

## Coverage log

**Queries (WebSearch), this round, 16:** FastRoute 4.1 ISPD 2008 newblue7 overflow table VLSI Design; global routing ISPD 2008 benchmarks zero overflow newblue7 bigblue4 2019-2023 new router (extended); NTUgr high-performance global routing fast overflow reduction pdf; BoxRouter 2.0 architecture hybrid pdf; NCTU-GR 2.0 multithreaded newblue7; global router ISPD 2008 hard benchmarks 2014-2018 comparison (extended); ISPD 2008 contest "1000 pins" rule; Archer history-driven pdf; ISPD 2008 benchmark solution files download; ISPD 2008 results new router 2025 arXiv; Siddiqi Sait game theory rip-up hard-to-route; "newblue7" 2020-2025 overflow (extended); Lagrangian relaxation router ISPD 2008 thesis; Sidewinder / Chi Dispersion / DpRouter / Labyrinth ISPD 2008; hard-four with stochastic evolution / GPU / learning 2015-2026 (extended); Sait Siddiqi stochastic evolution 2D router.

**Opened (text read):**
- FastRoute (Pan, Xu, Zhang, Chu), CiteSeerX copy: abstract, the virtual-capacity section, the experiment section, Tables II-IV (full text not read line by line; layer assignment and Steiner-tree sections skimmed).
- NTHU-Route 2.0 ICCAD 2008: Tables III-IV and the conclusion in this round; W1 read the front part.
- NTHU-Route 2.0 author page: all.
- ISPD 2008 contest page: all up to the CPU description.
- GRIP (TCAD preprint): Sections VI-C and VII-VIII, Tables I-III; the formulation sections were read by W1 in part.
- NCTU-GR (TVLSI 2012): Section VI narrative and conclusion; table images not readable.
- US 10,409,944 and US 10,891,416 (Google Patents pages): summary, Tables III-IV, the sections around the benchmarks. The USPTO PDFs are scans and gave no text.
- MaizeRouter, ASP-DAC 2008 (abstract and introduction); Sidewinder (grep only); Stability and Scalability (abstract, introduction, Table 1); SPRoute, BFG-R, FGR, contest slides (re-extracted this round; searched for the 1000-pin rule only, with no hit).
- Local read-only: two benchmark `.gr` files (net pin counts) and `STANDARDS_HISTORY.md` lines 300-316.

**Seen, not opened:** NTUgr ASP-DAC 2009 (paywalled; Scribd and academia.edu blocked or 3 KB); BoxRouter 1/2 and TODAES version (`cerc.utexas.edu` unreachable by `curl`; their results appear only via FastRoute's Table III); NCTU-GR 2.0 TCAD (NYCU PDF 404, scholar 403); IEEE Access 2017 game-theory paper (418 / 403); Integration 2016 stochastic evolution paper (listing); "Study on Unroutable Placement Recognition" (snippet); Archer (listing); FastRoute 3.0 and 4.0 papers; US 10,891,417 (PCB variant, search listing only); GitHub `luckyrantanplan/nthu-route`; `cu-gr` GitHub (ISPD 2024 router, W2); Hu's dissertation (downloaded, the text extraction came out empty).

**Unreachable:** `home.engineering.iastate.edu` (request rejected), `www.cerc.utexas.edu` (no connection), `downloads.hindawi.com` and Wiley (403), `dominoweb.draco.res.ibm.com` (no connection), `vlsicdb.cs.nthu.edu.tw` (NXDOMAIN), Internet Archive CDX ("Temporarily Offline").

**Not covered:** the NTUgr, BoxRouter, Archer, FastRoute 3.0/4.0 papers' own text; any non-English or thesis source; per-design wirelength tables for the hard four; whether any published router routes the giant nets.

## Idea cards (brief 6B fields)

**R2-01. Signed additive "virtual capacity" price with decay (FastRoute 4.1).**
- Source: Pan, Xu, Zhang, Chu, "FastRoute: An Efficient and High-Quality Global Router", VLSI Design 2012 (Article 608362); earlier FastRoute 3.0, ICCAD 2008. [CiteSeerX copy](https://citeseerx.ist.psu.edu/document?doi=148ba448457cdb87286234864b22ca8ec4c30dba&repid=rep1&type=pdf)
- Mechanism: each round, set `vc_e := vc_e - (u_e - c_e)` for every edge (the overflow can be negative, which raises the price back); the maze router sees `vc` instead of `c` in a logistic cost; initial `vc` from a cheap usage estimate (ACE).
- Evidence: Table IV ablation: without it 11 designs fail that otherwise reach 0 (newblue1 1362); FastRoute 4.1 reaches newblue7 54 and bigblue4 138 with one parameter set; ISPD 2008 official inputs yes; baselines NTHU-Route 2.0, NTUgr, BoxRouter 2.0; full text: the section and tables, yes.
- Stage: pricing and acceptance rule (Parts 59-60, 213 history cost; Part 44 RUDY seeding is a related but different seed).
- Cheapest test: a setting that adds the signed virtual-capacity term to the region-stage edge cost (default off), run on newblue4, newblue7, bigblue4 over several reorderings; compare residue at equal wall time against the standard flow. Cross-check first whether the present pricing is already an additive signed form.
- Effort: small to medium. Confidence: low (our router already beats FastRoute's published residues on three of four; the literature gain is in convergence, which we have solved on eleven designs).

**R2-02. Post-stall move portfolio per net with learned strategy probabilities (game-theory post-processor, KFUPM).**
- Source: Siddiqi and Sait, US 10,409,944 / 10,891,416 (patents; paper IEEE Access 2017 not opened). [patent](https://patents.google.com/patent/US10409944)
- Mechanism: each net chooses among several rip-up-and-reroute variants; selection probability is estimated from how often each variant reduced overflow; iterate until equilibrium or time out; used after a base router stalls.
- Evidence: gains on base-router outputs: newblue4 162 -> 146, bigblue4 214 -> 176, newblue3 37118 -> 31786, newblue7 66 -> 58 (NCTU-GR 2.0 base); 6-24% on BFG-R outputs. Official inputs yes; baseline weaker than ours; patent text read, paper not opened.
- Stage: post-convergence repair (our LNS / portfolio).
- Cheapest test: log, for our late-stage reroutes, which variant (box size, cost form, order) reduced overflow; weight the next round by the success rate; compare residues across 3 reorderings on newblue4 and bigblue4. A 5%+ gain would have to come from 132 -> 125 or 88 -> 84, which is within the reordering spread.
- Effort: medium. Confidence: low.

**R2-03. GRIP's overflow-reduction recipe: hot-spot windows with floating boundary terminals plus an IP (restating W1-08 with the numbers).**
- Source: Wu, Davoodi, Linderoth, GRIP, IEEE TCAD (preprint). [GRIP](https://jlinderoth.github.io/papers/Wu-Davoodi-Linderoth-10-PP.pdf)
- Evidence: from 196 / 110 / 232 to 136 / 54 / 180 with 1-2 windows (newblue7 first window: 60 column-generation rounds, 5 h IP cap); full text: results and overflow sections, yes.
- Cheapest test: as W1-08: check whether our window repair fixes boundary pins; if so, free them in one run on newblue4. Effort medium, confidence low.

**R2-04. Audit our model against the contest page rules once more (not an algorithm).**
- Source: the contest page and my pin-count scan. The two rules (more than 1000 pins; single-tile nets) are already in the project (Part 212, and `gr_verify`). New fact from this round: FastRoute 4.1's printed `Max Deg` column suggests it also excludes them, so its 54 and 138 are on the same footing as ours.
- Cheapest test: none needed; Stage 2 can note the comparison is on equal terms. Effort none. Confidence medium (for the comparability only).

**R2-05. Noise estimate by grid-offset perturbation (Han, Jeong, Kahng, Lu).**
- Source: SLIP 2011, UCSD. [paper](https://vlsicad.ucsd.edu/Publications/Conferences/277/c277.pdf)
- Mechanism: shift the gcell array against the pins to create near-identical instance variants; measure the spread of overflow; the paper finds substantial noise for four academic routers.
- Evidence: the abstract and introduction only; not opened further. Could give an instance-variant way to run "several runs per design" beyond reorderings; but it alters the official benchmark input, so it fits diagnostics only, not records.
- Effort: small. Confidence: low.

Not carded: SPRoute's livelock handling (W1-07 and workstream W9); Bansal-Jiang and other theory (W5); NTUgr prerouting (W1-03: still no full text, so the rule remains unknown).
