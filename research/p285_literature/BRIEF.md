# Research brief: published work that could improve the global router (DRAFT for the user's review, 2026-12-20)

Status: a draft. Nothing in it has been run. It is meant to be given to `/deep-research` after the user approves it.

## 1. Purpose and what counts as a result

Find published ideas (papers, theses, contest write-ups, open-source routers) that could lead to:
(a) a new algorithm test on this router, or (b) an adjustment to something already working (the standard flows below).
An idea counts only if it comes with a test we can run on our router and a way to tell whether it helped.

The user's bar for "worth testing": a change of 5% or more in a scoring quantity (contest score, total overflow,
wirelength, runtime). Smaller shifts read as noise here (run-to-run noise is about 2 units of overflow on residues and
1.6-3.6% of wirelength).

## 2. What the router is and what already works (so the research starts from it)

A research prototype global router for integrated circuits. Records and goals: zero total overflow on ISPD 2008 and the
best contest score on ISPD 2024 and ISPD 2025 (2024: better than the best published score found on 12 of 13 designs).

Method families already in the router, each with a Part in `HISTORY_COST_SWEEP.md` (the research must not simply
re-propose these; it must say what is new about anything near them):
- Pricing: history cost growth, present-demand pricing with NTHU-Route 2.0's acceptance rule, Lagrangian multipliers,
  multiplicative-weights prices, demand-seeded prices (RUDY), via negotiation.
- Routing stages: batched pattern routing (L and Z shapes, 2D, then joint 3D pattern passes), a maze "region" stage
  with box growth and a wall-aware search heuristic, a slow tier, refinement, a late-stage portfolio and a
  portfolio over slow-tier reorderings, a "two-ended search".
- Steiner trees: MST Steinerization, exact Dreyfus-Wagner for small nets, FLUTE-style lookups.
- Layer assignment: greedy, then via-cost DP, then minimal-spanning-stack via cost, score-priced layer assignment,
  critical path first.
- Residue repair: column generation (purpose-made candidate routes), a large-neighbourhood search, integer programs,
  random-walk (discrepancy) rounding of a fractional solution, exact fractional lower bounds (Part 213).
- ISPD 2025: the contest's OpenROAD timing engine in the loop, timing bias, per-class timing strength.
- Diagnostics: congestion spectrum / "Routing Difficulty Atlas" (Part 139), congestion maps.
- Speed: threading (byte-identical routes at any thread count), a GPU pattern-stage port that was exact but slower
  (Part 230).

Ideas already taken from the literature and closed negative or no gain (do not repeat; report only if the new
source gives a materially different version): reversed net ordering and RUDY price seeding (Part 44);
three more NTHU-Route 2.0 techniques (Part 45); congestion-based region ordering and cluster rescue (Part 46);
joint branch-and-bound candidate assignment (Part 47); nets ordered by critical-path count, as in GAP-LA
(Part 279); a ray-tracing-style escape stage (Part 267: measured first, overflow sits beside crowded pin tiles).

Full index: `HISTORY_COST_SWEEP.md` (the Part titles), `STANDARDS_HISTORY.md`, `recaps/`.

## 3. The user's earlier questions this research must answer in full

1. Methods already used: is there any novel algorithm idea suggested for them, or already tried on related problems?
2. Methods not yet used: has anything been proposed or tried for a similar problem space?
3. The fundamental mathematical model of global routing as a class of problems; any area of mathematics that could be
   applied but has never been tested or even proposed (concepts, not specific algorithms).
4. Recent published mathematics results or proven conjectures that touch this problem space and might matter for
   experimental algorithms (including the recent result about the exponential time hypothesis computation).
5. Steiner tree construction since 2024, especially balancing against other cost constraints (capacity, maximum length,
   proximity, other parameters in the solution metric).
6. Use of Fourier or spectral mathematics to analyze layouts and routes, for judging complexity and choosing strategies
   per stage.
7. Routers in the literature that use ray tracing or ideas from 3D graphics software.
8. How published GPU routers reach their speedups, and whether this router could do the same.
9. Learning-based approaches, especially learning the cost model that a proven search uses (the user pointed at
   arXiv 2503.07268, Guo, Kong and Feng, 2025, an obstacle-avoiding routing flow).
10. The most recent contest wins in global routing: what they did that we have not.
11. Anything that explains the last units of overflow on the hardest ISPD 2008 designs (newblue1, newblue3, newblue7,
    bigblue4), where the published results reach 0 or lower than ours.
12. (Added 2026-12-20.) How anyone has claimed to make parallel execution work smoothly, without long waits between
    streams of execution, and what tokens (hand-off or ownership mechanisms) or separation (partitioning, colouring,
    snapshots) they say makes it work. Workstream W9, section 4a.

Two outside answers to the same questions exist and are inputs, not conclusions: `GPT-6_Global_Router_Research.txt` and
`Gemini_Global_Router_Research.txt` in the user's iCloud Documents folder. Their citations must be checked, not trusted.

## 4. Workstreams (one subagent each; they may split further)

W1. ISPD 2008 global routing: every contest entrant and later papers that report on adaptec1-5, bigblue1-4,
    newblue1-7 (starting points to verify, not facts: FastRoute 1-4, NTHU-Route 1/2, NCTUgr, BoxRouter, FGR, Archer,
    MaizeRouter, GRIP, and later work). What each does differently from our stages. Reported overflow per design.
W2. ISPD 2024 and 2025 contests: entrants' papers and write-ups, open-source code (GitHub), published scores,
    newer GPU and differentiable routers (starting points to verify: CUGR, DGR, InstantGR, HeLEM-GR, GAP-LA).
W3. Steiner trees (question 5): rectilinear, obstacle-avoiding, constrained and timing-balanced constructions since 2024.
W4. Layer assignment and vias: since 2020, including timing-driven layer assignment.
W5. Optimization theory (questions 1-4, 11): multicommodity flow and concurrent flow approximation, Lagrangian and
    column generation methods, large-neighbourhood search, rounding methods (randomized and discrepancy), integer
    programming for routing residues, negotiated-congestion theory. Recent mathematics touching these.
W6. Learning-based methods (question 9): learned cost models, differentiable routing, congestion prediction and what
    benefit they report on unmodified official inputs.
W7. Parallel and GPU routing, ray-tracing and spectral/Fourier analogies (questions 6-8).
W8. Neighbouring fields that solve the same structure: FPGA routing (PathFinder and descendants), network traffic
    engineering, PCB and detailed routing, 3D graphics ray tracing, VLSI placement-routing co-optimization. Only ideas
    that transfer.
W9. How anyone claims to have made parallel routing run smoothly, without long waits between streams of execution
    (added at the user's request, 2026-12-20). See section 4a.

### 4a. Workstream W9: claimed smooth parallel execution

Find every published or documented claim of parallel routing (global, detailed, FPGA, PCB, or any neighbouring
shortest-path or negotiated-congestion workload) that runs without large waits between its parallel streams, and
record what the authors say makes it work. The user's wording: "what kind of tokens or separation do they claim make it
work smoothly". Read "tokens" broadly: any ownership, locking or hand-off mechanism, such as tokens, locks, lock-free
or atomic updates, versioned or double-buffered price arrays, message passing, work stealing, batch barriers, task
graphs or dependency tracking. Read "separation" as any way the work is kept from colliding: partitioning the chip into
regions or strips, bounding-box colouring of the conflict graph, net-level or region-level ownership, halo or overlap
rules, speculative execution with conflict detection and rollback, or running nets against a stale price snapshot.

For each claim, record:
1. The mechanism, in the authors' own terms, and which of the two ideas above it uses (a token or hand-off, a
   separation, or both).
2. The measured evidence: cores or threads used, speedup against one thread, parallel efficiency, and any figure for
   time spent waiting (barrier wait, lock contention, idle thread time), if the paper gives one. State when it gives none.
3. What the claim cost in quality: overflow, wirelength or score against the sequential version, and whether the
   result is the same run to run or at any thread count.
4. Where it breaks: the design size or net mix at which the smoothness is lost, and anything the authors admit.
5. The machine: shared-memory CPU, GPU, cluster, number of memory domains, because memory bandwidth, not core count,
   is the ceiling our own notes expect (CLAUDE.md, "Parallelism plan").

Cover at least: parallel global routers (including the GPU routers behind the recent ISPD contests and any
open-source parallel routers), parallel FPGA routers, parallel maze and negotiated-congestion routing, parallel
shortest paths (delta-stepping and its descendants), and lock-free or relaxed-consistency price updates (Hogwild style).
Include negative results: a paper that reports that its parallel scheme did not scale is as useful as one that did.
Compare every finding with our own record (stage 2): batches coloured by disjoint bounding boxes, stale-price
stampede, Part 230 (Metal pattern offload exact but slower), and the thread-count results already recorded.

## 5. How to search and read

- Sources: arXiv, Semantic Scholar, Google Scholar, DBLP, ISPD / DAC / ICCAD / ASP-DAC / DATE proceedings pages,
  contest websites, GitHub, theses. Paywalled papers: say so, use an open copy or the abstract, and mark the depth.
- Reading depth rule: abstract-only is not enough for any idea ranked in the top 15. Open the paper (or the code) and
  confirm the claim, the benchmarks used, whether they are unmodified official inputs, and the baseline compared to.
- Claim discipline (the project's rule): every statement of what a paper reports cites the source and says whether the
  full text was opened. Anything not checked is written as unverified. No citation without a link that was opened.
- Out of scope: the ISPD 2027 buffering/sizing contest (the user declined it). Any write-up must also state that the
  contests' "blind"/"hidden" designs were not held out from us.

## 6. Required output

A. Coverage log: queries run per workstream, papers opened in full, papers seen but not opened, sources that could not
   be reached, and a statement of what was not covered.
B. Idea cards, one per candidate, with: id; title, authors, venue, year, link; the mechanism in three lines; the
   evidence (benchmarks, gain, baseline, unmodified official inputs yes/no, full text opened yes/no); which stage of our
   router it touches; the cheapest test on our router (a setting or small code change, the design to run, the number to
   compare); estimated effort; confidence (high/medium/low, with the reason).
C. A ranked table of the top 20 cards (expected gain times confidence, over effort), then the rest in an appendix.
D. A short list of claims in the outside GPT-6 and Gemini texts that checked out and that did not.
E. For W9, a table with one row per claimed smooth parallel scheme: source and link, mechanism (token or hand-off,
   separation, or both), threads and speedup, waiting time if reported, quality cost, where it breaks, whether the
   full text was opened. Then a plain-language summary: which mechanisms keep recurring, which claims have measured
   evidence and which are assertions only, and which one or two schemes could be tried on our router first.

## 7. Stage 2 (done by me after the report, with the project's records)

1. Cross-check each card against `HISTORY_COST_SWEEP.md`, `STANDARDS_HISTORY.md` and the recaps: new, already tried, or
   ruled out (with the Part).
2. Turn the new ones into numbered experiments with the standard flows as baselines, the 5%-or-more bar, and several
   runs or reorderings per design.
3. New or changed code follows the Teamscale standards recorded in `CLAUDE.md` (2026-12-20).

## 8. Limits and cost

Estimated cost: several hundred thousand to a few million tokens (an estimate; the cost of each subagent is unknown
until the run). Suggested cap: nine workstreams, two passes each (search, then read the top ones), a cap on the
subagents running together, and a report for the user's review before stage 2 begins.

## 9. Decisions for the user before running

1. Budget: a hard token cap, or the nine workstreams as written?
2. Add or drop workstreams (for example drop W8, or add FPGA routing as its own workstream)?
3. Seed the search with the GPT-6 and Gemini texts (faster, risks inheriting their blind spots), or search first and
   compare afterwards (cleaner)? Recommended: search first, compare afterwards.
4. Should stage 2 begin automatically after the report, or wait for the user's review?
