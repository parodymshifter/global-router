# Global router project

Context file for Claude Code. Read at session start.

## What this is

A global router for integrated circuits, built as a research prototype. The
central idea is that heterogeneous routing requirements (timing criticality,
wire width, via cost, layer preference) all reduce to one framework: a
Lagrangian relaxation where each net solves a min-cost Steiner tree in a graph
whose costs are shaped per net, and shared resources carry prices that rise
with use.

Target: results in the same range as published academic routers on the ISPD
global routing benchmarks, reproducible run to run, with at least one novel
contribution.

## Current standards and records

The full dated record of how each standard and record was reached (2026-09-05 to 2026-12-12, with its numbers
and Parts) is in `STANDARDS_HISTORY.md`, moved there from this file on 2026-12-17; the Parts are in
`HISTORY_COST_SWEEP.md`. Read it before changing a standard flow or claiming a record. The "Target" line above is
stale: the goal is zero total overflow on ISPD 2008 and the best contest score on ISPD 2024 / 2025. The discipline
-- verification first, `eval2008.pl` cross-checks, empirical tuning over reasoned guesses -- still governs every router.

Standard flows (new experiments start from these):
- ISPD 2008: `python3 gr/reorder_portfolio.py <design.gr ...> <work dir> --out <route>` (a run without the slow
  tier first, then slow-tier reorderings; `--jobs 3` for several designs), routing with
  `./pd39route @standard.env @fast08.env @speed08.env`. Nets with more than 1000 pins are left unrouted
  (`PD39ROUTE_SKIP_GIANT=1`; ISPD 2008 only).
- ISPD 2024: `./pd39route @standard.env @standard24.env @fast24.env PD37ROUTE_THREADS=8`.
- ISPD 2025: `python3 gr/timing_loop.py <design dir> <work dir> --out <solution>` (the contest's OpenROAD in the
  loop); its last stage tries layer swaps and keeps them only when they score better (Part 310; `--no-swaps`;
  mempool_cluster needs `--swaps`). `@standard25.env` is the one-route fallback where OpenROAD is not available.

Records off the standard flow: newblue3 30914 (Part 233, `GlobalRouterRuns/p233/p233_lns3.route.gz`) and bigblue4
88 (Part 234, `GlobalRouterRuns/p234/p234_r2w60.route.gz`).

Lessons that govern the work:
- Audit the model against the contest's rules before tuning (Part 212: leaving the exempt nets unrouted gained
  more than every late-stage mechanism).
- Measure a diagnosis, or a parallel scheme's ceiling, before building on it (Parts 118, 150).
- Run-to-run noise is ~2 units of overflow on residues and 1.6-3.6% of wirelength (Part 78): judge an idea over
  several runs or reorderings per design, never one.
- A pricing model and its acceptance rule go together: under present-demand pricing keep every reroute
  (Parts 59-60, 213).

mempool_cluster on the 24 GB Mac: `timing_loop.py --no-session --lean --slack-bands 16`, `--resume` after any stop;
pause Time Machine first (local snapshots pin compressed routes; `tmutil listlocalsnapshots /`). A loop takes 20-30 h.

## Build order

Each stage must pass the benchmarks before the next begins.

1. **Verification first.** `.gr` reader, overflow verifier, connectivity
   checker, congestion visualizer. Done before any router exists.
2. **L-router.** Throwaway pattern router, no congestion awareness. Exists only
   to produce valid solution files so the verifiers can be cross-checked.
3. **Pattern router.** L and Z shapes, 2D, rip-up and reroute.
4. **Pricing loop.** Replace ad hoc congestion cost with multiplicative weights.
5. **3D.** Layered graph, direction-split vertices, via pricing. Roughly triples
   the code. Most debugging lives here.
6. **Net typing.** Weights, widths, nested constraints. Needs a timing engine.
7. **Parallelism.** Last. A parallel bug in a router you do not yet trust is
   unfindable.

Scope cuts available if time runs short: synthetic criticality instead of real
static timing analysis; single threaded; shallow 3D. A minimum publishable
version is stages 1 through 4 plus one novel piece.

## Core cost model

Each net sees, on each edge:

    cost = length + lambda_e * width_i / w_i

where `lambda_e` is the edge price, `width_i` the net's wire width, and `w_i`
its priority weight. Priority divides the price, so a critical net ignores
congestion; width multiplies consumption, so a wide net detours first.

Prices update multiplicatively after each round:

    lambda_e  <-  lambda_e * exp(epsilon * usage_e / capacity_e)

Every heterogeneous requirement enters as either a per-net cost multiplier or a
per-resource consumption coefficient. Nothing needs a special case.

Caveat from Garg and Koenemann: iteration count scales with the LP's width,
meaning the largest consumption-to-capacity ratio. Mixing 1-track and 6-track
nets in one instance genuinely slows convergence. Bucket nets by width class or
rescale.

## Design decisions already made

**Vias are ordinary edges.** Build the 3D layered graph with vertical edges
between layers carrying via cost. Replace each vertex with direction-labeled
copies so turn and via penalties stay edge-additive and shortest-path still
works. Via sites get their own capacity and their own price.

**Wire width is a consumption coefficient, not a cost.** The capacity
constraint becomes `sum(x_ie * width_i) <= cap_e`. To let the router choose
width, expand each grid edge into parallel edges, one per allowed width, each
with its own (delay, consumption) pair. Dijkstra then picks width as a side
effect of picking the path.

**Tree shape is a per-net parameter.** Prim-Dijkstra with a single parameter
gamma slides continuously between minimum wirelength and minimum radius. Set
gamma per net from timing slack.

**Layer ranges are assigned up front and frozen.** Long nets to thick upper
metal, short nets to lower layers for pin access. Most conflict disappears by
construction. What survives is via and pin-access contention, which is why via
sites need their own price. Do not change layer range or width class mid-flow:
it invalidates every accumulated price on the affected layers.

**Nested capacity constraints, not a single budget.** Impose both
`sum(all nets) <= cap` and `sum(long-range nets) <= alpha * cap`. The dual
produces two prices; long nets pay both, short nets pay one. Long nets get
squeezed out of a contested edge before local nets feel anything. Set alpha per
tile from a pre-routing demand estimate.

**Consider a fair-share objective.** Minimizing `sum(w_i * cost_i)` will starve
a class, because the optimum happily inflicts a large penalty on many cheap
nets to save one expensive one. An alpha-fair or proportional-fair utility such
as `sum(log(slack remaining))` prevents collapse. Costs some wirelength, buys
routability. Measure both.

**Seed prices from a demand estimate.** Flat initial prices cause a stampede in
the parallel setting, and long nets stampede hardest because they touch the
most edges. Run RUDY or a cheap pattern route first.

**Decompose giant nets.** A 200-terminal net should be split at the coarse
level into subnets, not routed as a monolith. Also removes a parallelism
serialization point. A giant net that skips the search entirely for
performance must still charge usage for whatever route it emits — omitting
that silently hides real capacity consumption from every other net's pricing
decisions, and the bug won't show up in that net's own routability, only as
an unexplained mismatch against an independent overflow count.

**Size maze search boxes for real detours, and grow them for nets that stay
overflowed -- don't cap them at a small constant.** (Revised 2026-09-24; the
earlier rule said the opposite.) The earlier rule came from `mroute.cpp`,
where the box scaled with net span (`span/2`, uncapped) and a handful of long
nets searched nearly the whole grid -- one call covered all 629856 cells of
324x324x6 against a 4184-cell average, making a round take 105 seconds. A
sweep of a fixed cap from 2 to 20 then found overflow flat (458-461K) while
runtime rose, and 6 was chosen for speed. That sweep was real, but it ran at
~460K total overflow on a 3D fixed-topology router, where search breadth
wasn't the binding constraint; every later router inherited the 6 without
re-testing it. Re-tested on `nv4route` (MSMV, 2D collapse) in
`HISTORY_COST_SWEEP.md` Part 51, adaptec1 at the 30/75/100 screen budget:
margin 6 -> 74984 overflow, 12 -> 59124, 24 -> 44336, 48 -> 31778, still
improving; runtime grew far more slowly than the margin. The ISPD 2008
winner (NTHU-Route 2.0, Part 52), which reaches zero on adaptec1 and bigblue1
here, starts its search box at 10-25 tiles and grows it every iteration.

What still holds from the old rule: never scale the box with net span alone
(that's what blew up runtime), and keep the retry-on-no-path doubling as a
safety net. Grow the box by congestion history -- for nets that remain
overflowed, round after round -- with a hard cap, so breadth is spent where
it buys detours instead of on every search. Once real shortest-path search is
in play, use A* over plain Dijkstra: a Manhattan-distance heuristic (ignoring
layer) is admissible, since every H/V/via edge costs at least 1, so it
changes nothing about which path is found and roughly halves the work again;
it matters more, not less, with wider boxes.

**Combine a cheap solver and an expensive solver by escalating individual
nets, not by choosing one algorithm for the whole design.** A real per-tree-
edge shortest-path search finds routes a fixed pattern menu structurally
cannot, but at an order of magnitude more runtime, and which whole design
benefits is not predictable in advance from a handful of benchmarks — one
router beat another outright on one benchmark and lost clearly on the other
two. Run the cheap tier to convergence first; escalate to the expensive tier
only the nets still overflowed afterward, and once a net escalates, leave it
there for the rest of the run — no reason to downgrade after paying for a real
search.

**Escalation, or any switch to a more powerful mode, must be supervised per
net — never accepted as an unconditional batch.** Reroute, check the overflow
delta local to the edges that net touches (not a full grid rescan), and revert
on the spot if it made things worse — the same rule a post-convergence cleanup
pass should already follow. This is not a hypothetical guard: accepting every
escalated net's reroute unconditionally in one pass put 30% of a design's nets
on the expensive tier at once, spiked overflow to roughly 25x the cheap tier's
own result, and never recovered past it even after further rounds.

**This rule belongs to the pricing model it was found under** (revised
2026-09-26). Under the lambda price, which only ever rises, it is
load-bearing: `pd2route` with lambda pricing and every reroute kept sent 2D
overflow from 219786 to 8 million and never came back below its starting
point (`HISTORY_COST_SWEEP.md` Part 60, J3). Under NTHU-Route's
present-demand price it is the obstacle: the revert rule undid most
reroutes (an edge at capacity is barely dearer than one just under it, so
reroutes land on just-full edges), and the run plateaued at +38% vs lambda
(Part 59). Keeping every reroute under that price converged adaptec1's 2D
stage to zero (Part 60). So: supervise per net under a monotone price;
under a present-demand price with history, keep every reroute and let the
history term do the policing. Changing the pricing model means re-testing
this rule, not inheriting it.

**The per-round pricing threshold is fixed, not a scheduled or excused one.**
Ramping it up or down across rounds, or permanently excusing nets that stayed
under it, were both tried directly and both made results monotonically worse
the more aggressively they relaxed. The common cause: once already-routed
nets must react to a moving threshold, the loop has to reroute everyone every
round, which reintroduces exactly the churn selective rip-up exists to
prevent. Relaxation only pays off as a one-time, supervised, post-convergence
pass — never as a moving target inside the main loop.

## Net typing: detour slack

Timing slack is in picoseconds, routing spends microns. Convert with the Elmore
derivative at the current estimated length L0:

    dd/dL = R_d * c + r * C_L + r * c * L0
    L_slack = slack_i / (dd/dL)

Then divide by track pitch to get a detour budget in grid units.

Two properties worth noting. The derivative is net-specific, so a weak driver
into a heavy load has a much larger `dd/dL` than a strong driver into a light
one at identical length. And it grows with L0, so long nets pay more per
additional micron. That second effect is the real reason long nets look
inflexible, and it is a timing fact rather than a geometry fact.

Combine with route freedom:

    F_i = L_slack_i * log(route_count_i)

Route count proxies, cheapest first: bounding box entropy (for a two-pin net
with separation dx by dy, `log C(dx+dy, dx)`); randomized tie-break sampling;
blockage-aware sampling.

**Bucket F into three to five classes. Do not map it to a continuous weight.**
Early slack numbers are noisy, and a continuous weight fits the noise. Coarse
buckets are stable across iterations, which keeps the pricing loop from
thrashing.

Failure modes: nets crossing a clock domain boundary have meaningless slack
until the crossing is modeled, so class them separately. Nets with huge fanout
are driver-limited, so `dd/dL` is dominated by `R_d * c` and the net looks
falsely rigid; buffer first, type second. Nets whose slack sits within noise of
zero go to the middle bucket, not the critical one. The critical bucket is a
scarce resource and filling it with false positives starves the nets that
genuinely need it.

**Size is not the same as inflexibility.** A net spanning half the die has
combinatorially many near-shortest routes. A short net crossing one congested
channel may have two. Order by detour slack over topology count, not span.

## Module structure

Setup pass, runs once:

    netlist input -> net typing -> grid builder -> seed prices

Pricing loop, runs to convergence:

    price vector -> scheduler -> Steiner solvers -> usage accumulator
                 -> price update -> routability check -> output
                                 -> (loop back to price vector)

    usage accumulator -> timing analysis -> (weights back to price vector)

Only two things move inside the loop. Downward, prices flow into the solvers as
a read-only cost overlay. Upward, usage flows back as a sparse vector of
resource increments. The solvers never talk to each other. The only shared
write is the accumulator.

The scheduler is not just a work queue: it decides which nets are routed
against the same price snapshot, which sets the effective step size. Coloring
by disjoint bounding boxes gives run-to-run reproducibility *and* reduces the
stampede, since same-color nets cannot contend for the same edges.

Timing runs on a slower clock than the main loop. Refreshing criticality every
iteration is wasted work and destabilizes pricing, since weights and prices
then chase each other. Every third or fourth iteration.

**One arrow not in the diagram:** if the routability check fails badly enough,
the right answer is a return to placement, not another pricing round. Build
that exit explicitly. Routers that lack it burn hours proving something
unroutable.

## Parallelism plan (stage 7, not before)

(2026-09-28) Concrete GPU plan: `GPU_BACKEND_PLAN.md` -- batched pattern
routing on Metal (local, M4 Pro, kernel compiled at run time since only
the Command Line Tools are installed) and CUDA (cloud GPU CI), one binary
choosing its backend at run time (`GR_GPU=auto|cuda|metal|cpu`), integer
fixed-point costs so every backend is bit-identical to the CPU reference.

- **Over nets, given prices.** Once prices are fixed, every net's tree is
  independent. Hazard is stampede: all nets see the same stale prices and pile
  into the same cheap region. Parallel runs want a smaller epsilon than
  sequential ones, which eats part of the speedup.
- **Asynchronously.** Atomic fetch-and-add on prices, Hogwild style. Updates
  are sparse and nearly commutative.
- **Inside a net.** Maze routing is single-source shortest path. Delta-stepping
  on CPU. On GPU, bounded-hop Bellman-Ford wavefronts, which is a sparse
  matrix-vector product in the min-plus semiring. Batch nets as columns for one
  min-plus SpGEMM kernel per wavefront.
- **Geometrically.** Tile, route inside tiles, solve a small interface problem.
  Raecke and FRT tree embeddings turn the interface problem into a tree problem
  at O(log n) distortion.

Protect determinism: color the conflict graph so simultaneously routed nets
have disjoint bounding boxes.

**Determinism is negotiable for large gains** (the user, 2026-12-10): contest
score matters more than identical routes run to run or at any thread count.
Keep it where it is free -- byte-identical routes remain the cheapest proof
that a pure speed change cost no quality -- but do not reject or down-rank an
idea for being nondeterministic. Judge such an idea by the best or the average
of several runs per design, as the 2008 reorderings portfolio does.

Expect memory bandwidth, not core count, to be the ceiling. Random access into
a multi-gigabyte price array from many threads. Parallel efficiency 30 to 50
percent, not 90. This is invisible on a laptop with unified memory and a single
NUMA domain; it appears on a dual-socket server. Plan for a partitioned or
replicated price array from the start.

## ISPD `.gr` specification details

These are easy to get wrong and quietly corrupt results.

- **Capacity measures available space, not tracks.** Edge utilization is the
  sum of the widths of nets crossing it, plus the layer minimum spacing charged
  once per net. Their example: width 20, spacing 10, capacity 450 means 15
  tracks.
- **Nets with more than 1000 pins need not be routed.** Nor need nets whose
  pins all fall in one tile. Flagging these produces thousands of false
  positives.
- **Scoring charges 1 tile of wirelength per via crossing.** An M1 to M5 change
  costs 4.
- **Capacity adjustments use tile indices**, format
  `column row layer column row layer reduced_capacity`. Pin positions, by
  contrast, are real coordinates: convert with
  `floor((pin_x - llx) / tile_width)`.
- Preferred direction is expressed as zero capacity in the other direction.
- Solution net header is `<name> <id> <numSegments>` (three fields).
- Ranking is total overflow first, max overflow as tiebreak, then wirelength
  with a CPU time factor.

## Verification principles

**The verifier is not primarily for catching router bugs.** Historical
experience on production systems: its dominant yield is bad input data, meaning
circuit descriptions and geometry codings that were wrong before the router
touched them. Garbage inputs are indistinguishable from routing bugs when you
only look at the output, and every hour spent debugging a correct router
against corrupt data is wasted twice.

The ISPD benchmarks are curated and clean, so developing only against them
never builds the instinct that inputs might be lying. Anyone going from
benchmarks to real LEF and DEF hits that wall hard.

**In a router, wrong code still runs and still produces a route.** It just
produces a worse one. The danger is not a crash, it is quietly accepting a
subtly wrong cost function and spending months tuning around it. Every piece of
code needs a test that would fail if it were wrong.

**A test suite that only feeds good input is indistinguishable from one that
always passes.** The self test in `gr_verify.cpp` deliberately feeds broken
solutions: a net in two disconnected pieces, a net omitted, a diagonal segment.

**Cross-check against the official Perl evaluator** (`eval2008.zip`; not kept
in the repository since it carries no license -- `sh gr/fetch_eval2008.sh`
downloads it from ispd.cc into `gr/eval2008/` and checks its SHA-256). Total
overflow, max overflow, and wirelength must agree. If they diverge, assume our
code is wrong first: theirs scored an actual contest. Note that 2008-era Perl
may fail on modern interpreters, usually `defined(@array)`, removed in 5.22.

**The readers are strict** (2026-10-24, Part 155): `gr/gr_io.h` and `gr/g24_io.h` stop the run, naming the file
and line, on anything out of spec -- malformed or misaligned records, out-of-range values, pins outside the grid
(tile = floor((x - llx) / tileW)), duplicate names, adjustments that join layers or non-neighbours or raise
capacity, text after the end of the design -- instead of silently repairing or skipping it. `gr/input_check`
reads a design without routing it (`./input_check design.gr`, `./input_check design.cap design.net`); a new input
rule gets a broken-file case in its `--selftest`.

**Claims and evidence** (2026-11-18). Every statement that something is possible, impossible, installed, absent,
already tried, forced, optimal, or "not found" must name the check that established it -- the command, file or
source, and what it showed -- with a scope that covers the claim. A narrow check supports only a narrow claim
(`import numpy` failing says nothing about Eigen or Accelerate). Anything not checked is written as **unverified**
(an inference, with its basis). When a claim proves wrong, say so, correct the record, and re-check the other claims
made alongside it. Why: the user judges the project's direction by these statements; on 2026-11-18 two of them
were made without checks ("linear-algebra libraries aren't installed" -- Eigen 5.0.1, OpenBLAS and Accelerate
were; "model audit found no other mismatch" -- no audit had been run; it was then run, Part 213).

**Run the Perl evaluator every time, not just when something looks wrong.**
After any round that produces a new result on all three ISPD benchmarks
(adaptec1, newblue1, bigblue1) — a new router, a tuning change, a bug fix —
run the downloaded Perl evaluator against each of the three solution files
and compare its total overflow, max overflow, and wirelength against
`gr_verify`'s numbers for the same file before recording the result as
settled. A result only checked against our own verifier is checked against
our own possible bug; agreement with the independent scorer is what makes a
number trustworthy enough to compare across commits.

**Provenance tracking.** Record, for every committed edge, which net asked for
it, which constraint permitted it, and which input record supplied that
constraint. Then a verifier hit resolves in one step instead of a debugging
session: the failure either traces to a router decision (router bug) or to an
input record (data bug, display it). Costs 20 to 40 bytes per committed edge.
Usual compromise: run without it, re-run with it enabled on the failing region
only. Add this at the verification stage; it is painful to retrofit.

Limit worth knowing: provenance identifies which input record was involved. It
cannot tell you whether that record reflects what the designer meant.

## Testing arithmetic edge cases

Every formula in this project divides, exponentiates, or takes a log of a
quantity that can legitimately be zero, negative, or huge. Wrong behavior
there doesn't crash — it silently produces a worse route, which is the
failure mode "Verification principles" above already warns about. Any code
implementing one of these needs a test for its edge case, not just its
happy path:

- `cost = length + lambda_e * width_i / w_i` — `w_i == 0` (unset or
  zero priority weight).
- `lambda_e <- lambda_e * exp(epsilon * usage_e / capacity_e)` —
  `capacity_e == 0` (a `.gr` reduced-capacity adjustment can zero an edge),
  and `lambda_e` overflowing after many rounds on a persistently congested
  edge.
- `L_slack = slack_i / (dd/dL)` — `dd/dL == 0` or negative (a slack sign
  flip, or a driver/load combination that degenerates the Elmore term).
- `F_i = L_slack_i * log(route_count_i)` — `route_count_i <= 1`, where
  `log` is undefined or zero.
- `log C(dx+dy, dx)` for bounding-box entropy — `dx == 0` or `dy == 0`
  (a net whose pins share a row or column).
- `alpha * cap` nested capacity budgets — `alpha == 0`, and integer overflow
  when `width_i` or `cap_e` values are summed across many nets on one edge.

Write the test to fail on the current code before fixing it, per the
self-test pattern in `gr_verify.cpp`.

## Porting seam

`RoutingGrid` owns geometry, edge indexing, and capacity, and knows nothing
about file formats. Replacing the `.gr` reader with an OpenDB front end should
not touch anything below it. Keep it that way.

Plan is to move into OpenROAD at stage 5, where its LEF/DEF parsing, OpenSTA,
TritonRoute, and DRC checking start paying for themselves, and where its
existing FastRoute-derived global router provides a known-good baseline to
compare against. Standalone until then, because the way this project dies is
spending months on infrastructure before testing whether the central idea
helps.

## Conventions

- C++17. **Dependencies beyond the standard library are allowed where they
  enable the roadmap's required improvements** (revised 2026-09-28; the
  earlier rule was "no dependencies beyond the standard library at the
  standalone stage"). The roadmap, in order: CPU runtime work including a
  batched pattern-routing stage; the remaining ISPD 2008 benchmarks; the
  ISPD 2024 `.cap`/`.net` format; CPU multithreading; a GPU port of the
  pattern-routing kernel (Metal locally, CUDA on a cloud GPU -- see
  `GPU_BACKEND_PLAN.md`); OpenROAD. Conditions on every dependency:
  - It is isolated behind an interface in new files. The CPU path stays
    buildable and testable with only a C++17 compiler (the one-line `g++`
    build every router uses today), and the CPU implementation is the
    reference any accelerated path must match bit for bit.
  - It is optional at run time where the hardware may be absent: a GPU
    build detects its device and falls back to the CPU backend.
  - Its reason is recorded where it is introduced (the file header, and
    the plan or `HISTORY_COST_SWEEP.md` Part that motivated it). Vendored
    code (e.g. `third_party/metal-cpp`) keeps its license file.
  - A build system beyond the one-line `g++` (CMake) is allowed for the
    targets that need it.
- Build with `-Wall -Wextra`, keep it warning-clean.
- Tile coordinates zero based internally; `.gr` layers are one based, convert
  at the reader boundary.
- Prefer dense arrays over hash maps for per-edge data. The access pattern
  determines the parallel ceiling later.
- **Licensing** (2026-10-11): source code is Apache-2.0 (`LICENSE`),
  documents -- the top-level Markdown files and `recaps/` -- are CC BY 4.0
  (`LICENSE-DOCS`); `NOTICE` says which is which. New files follow the same
  split. Third-party code or data comes in only under a license compatible
  with Apache-2.0, with its license file kept beside it; anything without
  one (like the ISPD 2008 evaluator) is fetched from its source by a
  script, never committed.

## Long-running work and background agents

Learned the hard way during the zero-overflow effort: a background agent
that goes idle waiting on a long-running experiment cannot always be woken
back up to continue -- `SendMessage` to resume it is not reliably available,
and when it isn't, the parent session ends up re-deriving everything the
agent knew from scratch just to keep going. Two rules follow from that:

- **Write each step's state to a file, not just conversation context.**
  Tuning sweeps, convergence experiments, and multi-run comparisons should
  land their raw numbers in a file (a trace log, a small results table) as
  they're produced, not only summarized in a chat turn. A stuck or
  unresumable agent's work is still usable if the next session can read
  what it already measured off disk instead of starting over. `ZERO_OVERFLOW_CONVERGENCE_EXPERIMENT.md`
  is the pattern to follow: raw traces first, conclusion written up once
  they're in.
- **Cap concurrent background processes at 3.** A tuning sweep that
  launches one process per parameter value is tempting to run all at once
  (this project ran 6-7 router processes in parallel at one point, on the
  reasoning that there were enough CPU cores) -- but more concurrent runs
  means more of them finish while no one is watching, which is exactly
  when an unresumable agent's progress goes unobserved the longest. Batch
  sweeps in groups of 3 or fewer, even when hardware headroom would allow
  more.

## Coding standards: Teamscale -- a requirement for every change (the user, 2026-12-20, 12-22 and 12-29)

**All new code, and every extension or modification of existing code, comes as close as possible to Teamscale's
recommendations, comments included. A change is not finished until its new Teamscale findings are fixed.** (Restated
2026-12-29: the rule was already here, but Part 321 was pushed with two functions over the limit and nobody looked.)

The one set of limits for code that is written or touched:
- a function of at most 30 source lines, nesting depth at most 3, a file of at most 300 source lines, no copied blocks;
- a doc comment on **every** function, type and member (`///` before it or `///<` after it), one line per member group, that
  says what it is for **and uses its name** (Teamscale flags a comment sharing no word with the name as unrelated);
- braces around every `if` / `else` / `for` / `while` body; no nested `a ? b : c`; no unused variables; no `atoi`-style calls.

**What a change must bring up to them:** every function it touches, in the same change, and the rest of the file as far as
is practical. When splitting a touched file or function further would be out of proportion, say so and why in the Part.
Untouched existing code is held at the red bars (function 75, nesting 5, file 750) and is not rewritten for its own sake.

**Steps, for every change that touches code:**
1. Before the commit: read the diff against the list above; count the lines of each touched function.
2. Prove the output identical on the same inputs (Part 284 lists how) when the change only restructures.
3. After the push: run `~/Code/GlobalRouterRuns/teamscale/new_findings.sh` (kept off the public repository). It waits for the
   analysis of HEAD and lists what the push added.
4. Fix every finding it lists, in a follow-up commit, and run it again. Only a finding that cannot reasonably be fixed may
   stay (e.g. `subprocess` warnings): accept it with `--accept "reason"`, which logs it, and name it in the report.
5. Report the result (new, fixed, accepted and why). Do not report the change as done before step 4.

## Automatic checks (2026-10-11)

- `QUALITY_CHECKS.md` explains the automatic checks: static analysis,
  sanitizers, a nightly Valgrind run and a timing canary
  (`.github/workflows/quality-checks.yml`), and GitHub's CodeQL scanner
  (`.github/workflows/codeql.yml`), next to the per-router build and
  self-test matrix (`build-and-validate.yml`).
- Do not use `[skip ci]` on commits that change routing code.
- When a new router generation (like `pd39route`) becomes current, change
  `ROUTER` at the top of `quality-checks.yml` and the file names in
  `codeql.yml`.
- Run `./<router> --selftest` on the Mac before each commit.
- **Every new setting read in `main()` gets a check in `gr/e2e_settings.py`** (2026-10-22, Part 149): run the
  router itself with the setting given through the environment, and look for evidence the mechanism acted (a
  trace line only it writes while it runs, or a change in its stage's own trace) -- never a start-up echo.
  A self-test that sets the variable directly cannot catch a setting `main()` reads after its stage has run
  (Part 148's slow-tier stop). Run `python3 gr/e2e_settings.py <router>` (about a minute) before committing a
  router change that adds a setting; CI runs it on every push.
- **Every setting pd39route reads is listed in `gr/pd39_settings.h`** (2026-11-24, Part 215: name, kind, one-line
  meaning). A new setting goes into that table in the same change: the router stops on reading a name the table lacks,
  stops at start-up on a variable named like a setting but not in it (naming the nearest one: a misspelling no longer
  runs the default silently) and on an Int / Real setting whose value is not a number, and `gr/settings_check.py`
  (CI) checks the table against the source and every `gr/*.env`. `./pd39route --settings` lists them all, with what
  the environment sets.
- **Nothing runs until everything is checked** (2026-11-24, the user; Part 216). `pd39route` is `RouterRun`
  (`gr/pd39_run.h`): `commandLine()`, `readSettings()`, `readInputs()`, then `work()`. A new setting's parse goes in
  its own `step()` of one of the nine `readSettingsGroup1()` ... `readSettingsGroup9()` that `readSettings()` runs in order
  (since Part 299 the parsing itself sits in named readers, `gr/pd39_read_*.h`, that the groups call)
  (the group of its topic, R4, 2026-12-17; never between stages), its name in `gr/pd39_settings.h`. A new input check
  goes in `readInputs()`. Both report through `fail()`, which throws while validating, so every problem is listed in
  one report and no work starts. The flow scripts do the same through `gr/flowcheck.py`: an unknown option, a bad value
  or a missing input is reported with all the others before anything runs.
- **pd39route's source is a main file, the parts split out of it and the settings table** (R3, Part 216; the parts
  split further in Part 286 so no file passes 750 source lines): `gr/pd39route.cpp` (a short main file that includes the routing's 22 parts, `pd39_core01.h` to `22`, each of at
  most 700 source lines; Part 286 batch c8; the parts include further `pd39_*.h` files, one structure or stage each: Parts 291-298), `gr/pd39_run.h` (the run: `RouterRun`, the command line, `run()`) with `pd39_run_settings1.h` to `3` (the settings
  groups), `pd39_run_inputs.h` and `pd39_run_work.h`, and `gr/pd39_selftest.h` (the self-test, its tests in `pd39_selftest1.h` to `13`), each included once
  into the same translation unit, so the one-line g++ build is unchanged. `gr/settings_env.py`, `settings_check.py` and
  `settings_doc.py` read every `pd39_*.h` by name pattern, so a new part is covered without editing them. Change them in place, checked byte-identical (or measured
  as a flow change), rather than copying a whole generation to a new file.
- **Ignored settings are logged, and every resume is checked against the run it resumes** (the user, 2026-12-12;
  Part 257). pd39route prints `setting ignored: NAME=value: <why>` for a set setting that cannot act (a child without
  its parent, a stage switched off, a 2024 / 2025 setting on a 2008 design; table `kNeeds` in `gr/pd39_settings.h`
  -- a new gated setting gets a row, traced to its read site). `timing_loop.py` logs `ignored: <option>` and writes
  `WORK/run.json`; `--resume` / `--reuse` stop on any must-match difference (router, design, scripts, settings, power
  multipliers, gradient) -- `--allow-changed FIELD` for one deliberate difference, `--accept-unrecorded` for a folder
  from before Part 257. `reorder_portfolio.py` logs every settings-file value a run replaces; `cloud/la_threads.sh`
  resumes only a matching `config.txt`. A new resume path must check the same way.
- **No leaked or silently combined settings** (the user, 2026-12-12; Part 258). Load settings files only through
  `gr/settings_env.py` (by hand: `python3 gr/settings_env.py run @standard.env @fast08.env -- ./pd39route ...`):
  every router a flow starts gets an environment built from nothing (system variables + its settings), sealed with
  `GR_SETTINGS_SEAL`, and pd39route stops on any setting not in the seal. A settings file that replaces an earlier
  file's value must mark the line `override NAME=value`; an unmarked one stops loading. Explicit `NAME=value` after
  the files may replace any value, and is reported. OpenROAD sessions get clean environments too; the slack bands
  are `timing_loop.py --slack-bands N` (an exported `SLACK_BANDS` is refused). A new launcher uses the same module.
  Never source a settings file or load it with `cat`/`grep` (`override` lines; `fast08.env`'s `;`).
- **Every documented record names its router build and its configuration** (the user, 2026-12-13; Part 258). A result
  recorded as a record or a best (a Part's table, `CLAUDE.md`, `README.md`, a recap) quotes the run's `record:` line:
  the router binary's name, path and SHA-256 and its build time, the source commit with any uncommitted change to the
  router's source and the source's digest, and the configuration as given (settings files and explicit `NAME=value`)
  with the resolved settings' count and digest. Every launcher writes it (`gr/settings_env.py`): `run_batch.sh` in
  `<name>.settings.log`, `reorder_portfolio.py` in its log for the kept run, `timing_loop.py` at the top of each
  candidate's `.err`, `settings_env.py run` on stderr; `python3 gr/settings_env.py record --router PATH ITEM...` prints
  it by hand. A loop's record also names the loop's options (its `run.json`). A record whose line says `uncommitted` or
  `binary older than its source` is pinned only by the binary's hash: keep that binary (never overwrite it) or rerun
  from a commit. A result from before this rule is marked with what its files show and what is **unverified**. The
  records from before it were audited (Part 260, `SETTINGS_PROVENANCE_AUDIT.md`): 42 of 43 replay exactly on their
  documented build and settings, and identically on the current `gr/pd39route` (b32a7d0); visible mempool_cluster on
  7014df0 (Part 301); blind mempool_cluster's current record (-2.3898, Part 317)
  and the four small blind designs' (Parts 309-310) replayed byte-identical on c9e600f (Part 320).
- **`SETTINGS.md`'s "How settings combine" is generated** (the user, 2026-12-13; Part 258): one entry per setting that
  interacts with another, from `kNeeds`, the router's `fail(...)` messages that name two settings (or one and a contest
  format), and the settings files' `override` lines. A new interaction must be expressed in one of those forms --
  a refusal whose message names both settings, or a `kNeeds` row -- so it is documented and checked; rerun
  `python3 gr/settings_doc.py` (CI fails if `SETTINGS.md` is stale).
- **`INTRODUCTION.md`, `USAGE.md` and `SETTINGS.md` have HTML versions, `INTRODUCTION.html`, `USAGE.html` and
  `SETTINGS.html`** (the user, 2026-12-13): generated by `gr/docs_html.py`, cross-linked (a bar naming every page and the
  Glossary, links between the files, every setting name linked to its row, each italic glossary word linked to its entry).
  `INTRODUCTION.md` (what the router does and why, how chips are physically built, what data it is given) is written at
  the glossary's reading level and is covered by the same jargon check. `gr/settings_doc.py` rewrites both whenever it rewrites
  `SETTINGS.md`; after editing `INTRODUCTION.md` or `USAGE.md`, run `python3 gr/docs_html.py`. CI (`gr/settings_check.py`) fails if a page is
  stale. The Glossary (`gr/settings_glossary.md`) is written for a reader of 10-11 with no background: no jargon from chip
  design, electricity, computing or maths without its own plain entry; `settings_doc.JARGON` lists the words checked (CI).
- Write a new router binary to a fresh file (`rm` it first, or build to a new name): copying over an
  existing binary in place leaves macOS's code-signature cache stale and later launches are killed
  at once (Part 134: three mempool_cluster runs and a test run lost that way).

## Profiling (2026-10-12)

`PROFILING.md`: Apple Instruments on any run -- `gr/instruments_profile.sh` (launch, or attach to a
running router for a window) and `gr/instruments_report.py` (per stage: CPU time, busy threads,
core types, cycle breakdown with CPU Counters, top functions). Stage markers are on in
`standard.env` (`GR_SIGNPOSTS=1`, pd39route on; routes unchanged). Profile before tuning runtime,
and on a quiet machine before comparing times.

## Memory tracking

Every run recorded as a measured result -- not just overflow, max
overflow, and wirelength -- should also capture memory, the same way
runtime already gets recorded. `gr/run_tracked.sh benchmark.gr out.route`
wraps a router invocation: `/usr/bin/time -l` gives the kernel-tracked
physical peak (maximum resident set size and peak memory footprint,
tracked over the whole process lifetime, not a poll-based guess), and a
5-second-interval `ps` poll gives visibility into virtual memory (VSZ)
over the run. Virtual size has no equivalent kernel-tracked peak on macOS
-- it is dominated by the dyld shared-cache mapping and reserved-but-
uncommitted address space, and was observed pinned at essentially the
same ~435GB across every router process regardless of actual workload
size or phase. A flat VSZ *is* the honest, complete result in that case,
not a metric this project needs to chase harder for a peak of; physical
RSS is where real signal about a router's actual footprint shows up.

Retrofitting memory tracking onto an already-running process does not
work -- there is no way to recover peak RSS or VSZ after the fact for a
process that already exited without something watching it while it ran.
Wrap the launch before starting it, every time, the same discipline
"write each step's state to a file" already asks for above.

## Router naming convention (2026-09-09 addendum)

Every single-letter prefix a-z is now used (`gr/aroute.cpp` through
`gr/zroute.cpp`). New routers use **two letters plus a generation
number**: the letters identify a *species* -- a core algorithmic
approach -- and the number increments for direct descendants that refine
that species (a new coefficient, a new formula term, a relaxation
mechanism) without changing its core algorithm. Only change the letters
when a new file's core solve method is genuinely different, not merely a
new tunable on an existing one -- e.g. the MSMV maze-growth lineage
(`vroute`/`zroute`) and the joint-candidate-assignment/branch-and-bound
lineage (`broute` through `qroute`) would each be their own species under
this scheme, had it existed when they were built; existing single-letter
files are not renamed retroactively.

First use: `gr/kr1route.cpp`, species `kr` (rooted at `kroute` -- the
ancestor that defined "negotiated congestion via a 2-tier fast/slow
pricing loop with LIFO-relaxable multiplicative terms" as this species'
defining trait, as opposed to MSMV search or joint B&B assignment),
generation 1. A further refinement of the same mechanism becomes
`kr2route.cpp`, and so on. Env var prefixes follow the same file-stem-in-
caps convention every prior router already uses (`KR1ROUTE_...`).
