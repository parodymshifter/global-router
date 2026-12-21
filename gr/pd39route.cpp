// pd39route.cpp
//
// Forked from pd38route.cpp (committed). Species `pd`, generation 39: the
// same routes on every platform (HISTORY_COST_SWEEP.md Part 123). pd38route
// is deterministic on one machine at any thread count, but the Mac and Linux
// routed the same design differently. Measured on three platforms (Linux GCC,
// Linux Clang, macOS Clang) with six builds each (Part 123), two causes:
//   1. Ties in the maze search's priority queue. Entries compared on
//      priority alone, so equal priorities left the queue in an order set by
//      each standard library's heap code -- libc++ and libstdc++ differ. This
//      alone made the synthetic design's routes differ. Here both A* queues
//      order by (priority, node index, distance): a total order, so the
//      queue's output no longer depends on the heap's implementation.
//   2. Fused multiply-add. Apple's Clang contracts a*b+c into one fused
//      instruction by default (one rounding instead of two); x86-64 Linux
//      builds cannot. Contraction is turned off for this file (the pragma
//      below, honoured by Clang; GCC in ISO mode -- -std=c++17 -- already
//      does not contract), and a self-test fails if a build contracts anyway.
// And as insurance, though no difference was measured: exp, log and pow are
// computed here from IEEE basic operations only (detmath), not by the
// platform's math library, whose last bits no standard pins down; one
// floating-point sum over a hash set (score-mode layer assignment) now runs
// in sorted order; and the refinement shuffle option uses its own
// Fisher-Yates instead of std::shuffle (its algorithm is library-defined).
// Not byte-identical to pd38route on any platform (tie order changes); the
// same at any thread count, as before. No new settings.
// Build: g++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -o pd39route pd39route.cpp
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 123.
//
// --- pd38route.cpp's own header, inherited unchanged: ---
//
// pd38route.cpp
//
// Forked from pd37route.cpp (committed). Species `pd`, generation 38: the
// slow tier on threads (HISTORY_COST_SWEEP.md Part 118). Not byte-identical
// to pd37route when on; deterministic and the same at every thread count.
//
//   PD38ROUTE_SLOW_DAG=1 (default 0 = pd37route byte for byte): each slow
//     round first escalates every net then overflowed (pd37route escalates
//     a net the moment an earlier reroute in the round overflows it; here
//     that waits for the next round), then runs the escalated nets through
//     the commuting dependency graph (runCommutingDagFn). A net's region is
//     its route's box widened by its search margin: every search it makes
//     stays there unless it needs the no-path retry, which widens the box.
//     A net that would retry is put back exactly as it was and deferred to
//     a sequential pass after the graph, where it may retry as before. So
//     the round equals the sequential round over the escalated nets in
//     order with the deferred ones moved to the end -- at any thread count.
//
//   PD38ROUTE_SLOW_BATCH=B (default 0 = off; overrides PD38ROUTE_SLOW_DAG):
//     pd27route's batched executor, the 2008 way. The trace showed why the
//     graph cannot help (mempool_cluster: 54283 escalated nets, longest
//     dependency chain 19176 -- their margin-48 boxes pile onto the same
//     hotspots): it can run at most 2.8x, and in practice ran 1x. Here each
//     round's escalated nets (escalated at round start, as above) go in
//     batches of B, searched on PD37ROUTE_THREADS workers, each against its
//     own copy of the batch-start usage (the 2D cost reads it through
//     gLiveOverride; prices are shared, read-only within a round, present-
//     demand cost only), and committed in net order. A net whose new route
//     crosses an edge that had room when it was searched and that an
//     earlier commit in the batch filled is put back and leads the next
//     batch (pd27route's "fresh" rule with carry); the first changed net of
//     a batch always commits. Routes depend on B, not on the thread count.
//     PD38ROUTE_SLOW_LPT=1 (default): workers take a batch's nets biggest
//     search box first (the same routes; 0 = net order).
//     PD38ROUTE_SLOW_SPREAD=T (default 0 = net order): the round's nets are
//     ordered round-robin over T x T-GCell tiles (spreadByTile), so a batch
//     draws from many places instead of one hotspot.
//     PD38ROUTE_SLOW_CONFLICT=0 (default 1): no conflict rule -- every net
//     commits as searched against its batch-start snapshot (nothing is
//     carried); present-demand history polices what that lets through.
//
//   PD38ROUTE_REGION_COST_REL=F (default 0 = off, byte for byte): the
//     region stage's work-gated stop (pd14route) is scaled to the design.
//     Its threshold becomes min(PD14ROUTE_REGION_COST_POPS, F x the search
//     expansions the run made before the region stage) -- 150 flat rounds
//     that cost F times everything searched so far end the stage even when
//     they are cheap in absolute terms (a small design, Part 122). Counted
//     in expansions, so the stop stays deterministic. No search before the
//     region stage gives a threshold of 0: the plain plateau rule.
//
// RESULTS: see HISTORY_COST_SWEEP.md Parts 118-122.
//
// --- pd37route.cpp's own header, inherited unchanged: ---
//
// pd37route.cpp
//
// Forked from pd36route.cpp (committed). Species `pd`, generation 37: step
// 3 of the ISPD 2024 runtime plan, threads (PARALLEL_2024_PLAN.md,
// HISTORY_COST_SWEEP.md Part 116). Every output byte-identical to
// pd36route at every thread count.
//
//   PD37ROUTE_THREADS=T (default 1 = pd36route's sequential loops): the
//     net-by-net stages run on T threads, batch by batch. A batch holds
//     nets whose boxes -- every tile the net reads or writes, its 2D route
//     and pins plus one GCell around them (via demand reaches a neighbour)
//     -- cover disjoint coarse cells. Each net goes in the first batch
//     after the last one holding an earlier net (in the stage's own order)
//     whose box overlaps its own. Overlapping nets therefore keep their
//     order and the rest commute, so every net sees exactly the usage it
//     saw in the sequential order and makes the same choice; no usage is
//     copied per thread.
//     Run as a dependency graph (runCommutingDag): each net waits only for
//     the earlier nets overlapping it, not for a whole batch.
//     Threaded so far: the per-net Steiner trees (independent: no
//     scheduling needed), layer assignment's first round, the 3D pattern
//     passes, and inside the pattern stage the overflow scan, the full
//     cost refresh, each batch's solve and its pieces' edge lists (the
//     batch's pieces read only the frozen cost grid).
//   - The pattern stage's batch coloring keeps a bitset of occupied batches
//     per coarse cell instead of an occupancy grid per batch (the same
//     first-fit batches; ~1.3 GB of grids on mempool_cluster round 0).
//   - Layer assignment allocates no wire history when it runs no
//     negotiation rounds (round 0 reads 1.0 everywhere, the no-history
//     factor): -4.1 GB on mempool_cluster.
//   - With no negotiation rounds, each net's packed 2D route is freed right
//     after its round-0 tree is built (nothing else reads it).
//   - The 2024 inputs (and the writer's re-read of the netlist) go through
//     g24::FastText readers: the same values without iostream's per-value
//     locale machinery (Part 117).
//   - The solution writer formats contiguous slices of each chunk of nets
//     on the pool and writes them in order (the same text).
//   - The pattern stage copies, at each new best round, only the pieces
//     rerouted since the last best (same snapshot; was every piece).
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 116.
//
// --- pd36route.cpp's own header, inherited unchanged: ---
//
// pd36route.cpp
//
// Forked from pd35route.cpp (committed). Species `pd`, generation 36:
// runtime, with every output byte-identical to pd35route
// (HISTORY_COST_SWEEP.md Part 115).
//
// Part 115 found the contest winner (InstantGR) runs mempool_cluster in
// 217 s against our 16.9 h, and that most of the gap is work, not
// hardware. Two exact speedups here, no new knobs:
//
//   - The batched pattern stage refreshed the cost of every 2D edge before
//     every batch (46M edges on mempool_cluster, thousands of batches per
//     run). Within a round only usage changes, and only on the edges the
//     batches touch, so the stage now refreshes everything once per round
//     and, before each later batch, only the edges whose usage changed
//     since the last refresh. Same costs, same routes.
//   - The ISPD 2024 loss exp(0.5 (d - c)) is read from a table per
//     (capacity value, demand) when the design's capacities fit the
//     1-byte capacity table (pd35route): the table holds the values
//     g24Loss computes, from the same arguments, so they are bit for bit
//     the same. Demands past the table, and designs without the capacity
//     table, compute it directly as before.
//   - Layer assignment's tree DP keeps its table in one flat array and one
//     scratch choice vector per node resolution, instead of a vector per
//     edge and a fresh vector per candidate via range.
//   - The 3D pattern reroute (pattern3DNet) computes each point's
//     via-demand costs once per layer -- per key node, and per inner corner
//     of each alternative -- instead of once per (layer pair, range) in its
//     inner loops; the net is ripped up and usage fixed throughout its DP,
//     so the same values are added in the same order. The score check
//     (localScore) reads the loss table too.
//   - Layer assignment's DP evaluates each node's candidate via ranges
//     (span cost, children's best layers) once per node, not once per
//     parent layer; only the parent-dependent via-demand terms are added
//     per parent layer, in the same order.
//   - The 3D pattern reroute builds each net's tree and runs its DP in
//     flat scratch arrays reused across nets (sorted node keys and CSR
//     adjacency in place of maps and sets), in the same orders.
//   - Layer assignment's DP computes each tree node's via-demand terms once
//     per layer instead of once per parent layer and candidate range.
//   - The CPU pattern backend sums each piece's own bounding box
//     (gpu::CpuLocalPatternBackend) instead of building whole-grid prefix
//     sums per batch; integer costs, so the same choices and costs.
//   - The stage report: every run ends with a table of each stage's wall
//     time, footprint, objective (2D overflow; then the router's own 2024
//     score, or real overflow on 2008 designs) and its change, wire and
//     via totals, and work counts. Diagnostics only.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 115.
//
// --- pd35route.cpp's own header, inherited unchanged: ---
//
// pd35route.cpp
//
// Forked from pd34route.cpp (committed). Species `pd`, generation 35: a
// joint 3D pattern reroute after layer assignment, on the ISPD 2024 score
// path (HISTORY_COST_SWEEP.md Part 107).
//
// Parts 105-106: the remaining gap to the contest winner is overflow cost;
// layer assignment is at its local optimum on fixed 2D routes, and pricing
// the 2D stage with the score changes nothing (pattern choices are decided
// by length). What the winner (InstantGR) does that we do not: it picks
// each 2-pin piece's L orientation together with its layers, in 3D, at the
// exact score. Ours fixes the orientation in 2D against summed capacity,
// before layer assignment sees any per-layer cost.
//
//   PD35ROUTE_PATTERN3D=k (passes, default 0 = pd34route byte for byte;
//     needs PD33ROUTE_LA_COST=score): after layer assignment, every
//     tree-DP net in layer-assignment order is ripped up and rebuilt: its
//     wires' 2D tree (cycle edges dropped, non-pin leaves pruned) is split
//     at pins and branch points into pieces; each piece keeps its shape or
//     takes either L (a straight run if aligned); one tree DP picks every
//     piece's shape and run layers and every key node's via stack, priced
//     at the exact marginal score with the net removed (wire GCells:
//     unitLength x pitch + w (loss(d + a) - loss(d)); vias: unitVia; every
//     stack layer no wire covers at that GCell: its via-demand marginal).
//     The new route is kept only if score over every GCell either version
//     touches + wirelength + vias falls -- the exact change in the total --
//     so the total never rises. A pass with no accepted net stops early.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 107.
//
// --- pd34route.cpp's own header, inherited unchanged: ---
//
// pd34route.cpp
//
// Forked from pd33route.cpp (committed; the ISPD 2024 front end). Species
// `pd`, generation 34: score-aware 2D routing on the ISPD 2024 path
// (HISTORY_COST_SWEEP.md Part 106).
//
// Part 105 found the remaining gap to the contest winners on ISPD 2024 is
// overflow cost, and that layer assignment is at its local optimum once the
// 2D routes are fixed (re-pricing every net gained 0.01-0.02%). The 2D
// stages still negotiate NTHU's present-demand cost toward zero 2D
// overflow, a different objective from the score's: the score charges
// every GCell exp(0.5 (demand - capacity)) per layer -- soft, convex, and
// cheap near capacity (one track over a full GCell, weight 5: 3.2; a
// two-GCell detour: ~10) -- and wirelength in real pitches.
//
//   PD34ROUTE_2D_COST=score (ISPD 2024 only; default off = pd33route byte
//     for byte): wherever the present-demand cost is read (every 2D search:
//     pattern stage, slow tier, region stage), a 2D edge costs
//       unitLength x pitch(edge) + hist x M(D),
//       M(D) = n w (exp(0.5 ((D + a)/2 - C) / n) - exp(0.5 (D/2 - C) / n)),
//     the score's marginal for one more net (a = width + spacing half
//     tracks) if the edge's 2D demand D (half tracks) were spread evenly
//     over its n routable layers in that direction (summed real capacity C
//     tracks, mean overflow weight w) -- the split that minimises a sum of
//     equal-weight exponentials. An edge with no routable layer: the
//     evaluator's exp(0.75 x 2d) zero-capacity rule. hist is the inherited
//     present-demand history (+1 per round boundary the edge ends
//     overflowed). A* is scaled by the smallest unitLength x pitch.
//     Refinement's full-edge cost, the virtual capacity zone and the WL
//     recovery passes are unchanged.
//   PD34ROUTE_2D_HIST=0: hist stays 1 under the score cost (overflow
//     purely soft).
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 106.
//
// --- pd33route.cpp's own header, inherited unchanged: ---
//
// pd33route.cpp
//
// Forked from pd23route.cpp (committed; the standard with gr/standard.env).
// Species `pd`, generation 33: the native ISPD 2024 front end (roadmap
// step 3, ISPD24_FORMAT.md step 2; HISTORY_COST_SWEEP.md Part 103).
//
//   pd33route <design.cap> <design.net> <solution>   ISPD 2024
//   pd33route <benchmark.gr> <solution.route>        ISPD 2008, pd23route
//                                                     byte for byte
//
// The 2024 path reads the .cap / .net files directly (g24_io.h), builds
// the same gr_io::Design the Part 102 bridge's .gr file reads into
// (g24::toDesign; the self test checks the two agree edge for edge and pin
// for pin), routes it unchanged, and writes the ISPD 2024 GCell solution
// (g24::convertSolution: pin coverage fixes, via stacks for nets inside one
// GCell). The 2024 data the Design cannot hold -- pitches, layer
// directions and overflow weights, every access point of every pin -- is
// kept alongside (g24Input) for the mechanisms that follow. Generation 33
// changes no routing decision: on mempool_tile_rank it must score exactly
// what the bridge did (14272258.9298, Part 102).
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 103.
//
// --- pd23route.cpp's own header, inherited unchanged: ---
//
// pd23route.cpp
//
// Forked from pd22route.cpp (committed). Species `pd`, generation 23:
// virtual capacity on the fallback's standard path only.
//
// pd22route's virtual capacity (PD22ROUTE_VCAP) applies to every region
// stage, including the reclaim path B's. There the zone is built from the
// overflow the reclaim injects on purpose -- spread over the whole chip,
// not a hotspot (bigblue1: 46061 zone edges on B vs 13249 on A) -- and it
// made B's renegotiation slower and longer: bigblue1's B region stage took
// 61 rounds instead of 31 and ended with 4.2% more 2D wire, so the
// fallback kept A and the final WL rose 1.7% (HISTORY_COST_SWEEP.md Part
// 90). The mechanism is meant for the residue the standard path cannot
// clear.
//   PD23ROUTE_VCAP_B=0: the reclaim path's region stage runs without
//     virtual capacity (path A keeps PD22ROUTE_VCAP). Default 1: pd22route
//     byte for byte.
// With it, B is exactly pd21route's B, so wherever B wins (every
// zero-overflow benchmark measured so far) the kept routes are the
// current standard's.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 90.
//
// --- pd22route.cpp's own header, inherited unchanged: ---
//
// pd22route.cpp
//
// Forked from pd21route.cpp (committed). Species `pd`, generation 22: two
// independent mechanisms, both off by default (pd21route byte for byte).
//
// 1. Virtual capacity in the region stage (FastRoute 3.0's idea, in a
//    static form). newblue1's last 48 overflow sits in one hotspot the
//    region stage cannot clear: 500 rounds oscillate between ~76 and ~124
//    around a best of 64 (HISTORY_COST_SWEEP.md Part 89). NTHU's history
//    term only targets edges that are overflowed; an edge exactly at
//    capacity stays at cong^5 <= 1, so the hotspot's full-but-legal edges
//    keep attracting nets and an overflowed net finds no free path through
//    them. Pricing the hotspot's edges against a lowered capacity makes
//    full edges there look overflowed, so nets with room elsewhere leave
//    and free tracks -- negotiation over-corrects on purpose.
//      PD22ROUTE_VCAP=k (tracks, default 0 = off): at the region stage's
//        start, every 2D edge with an end tile within R tiles (x and y) of
//        an overflowed edge is priced against capacity
//        max(cap - k * (1 + minSpacing), ceil(cap / 2)). Only the
//        present-demand cost reads it: overflow, the best-state rule, the
//        stops, refinement and the fallback's choice all use the real
//        capacity.
//      PD22ROUTE_VCAP_RADIUS=R (default 5, the region stage's own expand).
//    FastRoute 3.0 adapts its virtual capacities every iteration; this is
//    the simplest form (one zone, fixed at the stage start, a fixed
//    reduction), to learn whether the idea moves the residue at all.
//
// 2. The fallback's two paths on two threads. With PD21ROUTE_FALLBACK_A_MAX
//    the reclaim path B runs after the standard path A ends at or below
//    the threshold: on zero-overflow benchmarks that adds B's region stage
//    and refinement to the wall time (+7% newblue2, +10% bigblue2, Part
//    88). Both paths start from the same saved state and share nothing.
//      PD22ROUTE_FALLBACK_PARALLEL=1 (needs PD21ROUTE_FALLBACK_A_MAX >= 0):
//        start B on a second thread when A starts; if A ends above the
//        threshold, cancel B at its next region round and discard it.
//    Kept routes are identical to the sequential order's: the search-pop
//    counter the work-gated stop reads is per thread (thread_local), so
//    each path's stop sees exactly its own work. B's per-round trace lines
//    are suppressed in this mode (two threads would interleave them); its
//    summary is still printed.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 89.
//
// --- pd21route.cpp's own header, inherited unchanged: ---
//
// pd21route.cpp
//
// Forked from pd20route.cpp (committed). Species `pd`, generation 21: the
// reclaim fallback ordered so residue benchmarks pay nothing for it.
//
// The fallback (pd19route, B-first in pd20route) shortened every
// zero-overflow benchmark (all 11; -0.16% to -4.1%) and never cost
// overflow, but on newblue1 -- whose residue the reclaim path never
// matched -- it paid a second region stage for nothing (+85% runtime);
// the B-first order pays that on every benchmark that does not reach zero
// (HISTORY_COST_SWEEP.md Parts 86-87).
//   PD21ROUTE_FALLBACK_A_MAX=T (with PD19ROUTE_RECLAIM_FALLBACK=1): run the
//     standard path A first; run the reclaim path B only if A ends with 2D
//     overflow <= T, then choose exactly as pd19route does. Above T, A is
//     kept and B never runs. Default -1: pd20route's behavior (its
//     PD20ROUTE_FALLBACK_ORDER applies), byte for byte.
// Where B runs, its result is the same as in either earlier order (it
// starts from the same saved state), so the kept routes match pd19route's
// wherever the choice is the same.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 88.
//
// --- pd20route.cpp's own header, inherited unchanged: ---
//
// pd20route.cpp
//
// Forked from pd19route.cpp (committed). Species `pd`, generation 20: the
// reclaim fallback in the cheaper order.
//
// pd19route runs both paths from the slow tier's state -- A, the region
// stage and refinement as standard; B, the reclaim pass and then the same
// -- and keeps B only if no worse on overflow and shorter. On newblue1
// (B's overflow higher every time) that second region stage cost +85%
// runtime for nothing; on bigblue2 and newblue2 B reached zero and won
// (HISTORY_COST_SWEEP.md Part 86).
//   PD20ROUTE_FALLBACK_ORDER=bfirst: run B first; if B ends with 2D
//     overflow 0, keep it without running A (A cannot have lower overflow);
//     otherwise run A and choose exactly as pd19route does. The kept result
//     differs from pd19route's only when A and B both reach zero and A is
//     shorter -- in every pd19route run where both reached zero, B was
//     shorter (by 0.4-16%).
//   PD20ROUTE_FALLBACK_ORDER=both (default): pd19route's order.
// Used with PD19ROUTE_RECLAIM_FALLBACK=1. Default: pd19route byte for byte.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 87.
//
// --- pd19route.cpp's own header, inherited unchanged: ---
//
// pd19route.cpp
//
// Forked from pd18route.cpp (committed). Species `pd`, generation 19: the
// detour reclaim pass with a fallback, so it can never cost overflow.
//
// The reclaim (pd16route, mu 8) cut wirelength significantly wherever it
// ran -- bigblue2 -4.1% with its zero kept 3/3, newblue2 -0.24% -- but on
// newblue1, whose residue never clears, every variant tried (before the
// region stage, avoiding the overflow, inside the slow tier) ended a few
// units of overflow higher (HISTORY_COST_SWEEP.md Parts 83-85). Choosing
// which nets or when did not fix that; comparing does.
//   PD19ROUTE_RECLAIM_FALLBACK=1: save the 2D state the slow tier hands
//     on. Path A: the region stage and refinement on it, as standard.
//     Path B: the reclaim pass (PD16ROUTE_RECLAIM_* / PD17ROUTE_RECLAIM_AVOID
//     settings), then the region stage and refinement, on a copy of the
//     same saved state. B is kept only if its 2D overflow is lower than
//     A's, or equal with less 2D wire; otherwise A is kept. Every later
//     stage runs on the kept one. (Real overflow equals 2D overflow on
//     every benchmark measured -- layer assignment adds none, Part 78.)
//     PD16ROUTE_RECLAIM is ignored in this mode (B is the reclaim path).
// Off by default: pd18route byte for byte. Cost: one more region stage
// and refinement.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 86.
//
// --- pd18route.cpp's own header, inherited unchanged: ---
//
// pd18route.cpp
//
// Forked from pd17route.cpp (committed). Species `pd`, generation 18: the
// detour reclaim pass inside the slow tier, so its injected overflow is
// renegotiated by more slow rounds (growing boxes, history) instead of
// being handed to the region stage, which on newblue1 settled above the
// old residue (HISTORY_COST_SWEEP.md Parts 83-84).
//   PD18ROUTE_RECLAIM_AT_STOP=1: when the slow tier reaches PD9ROUTE_STOP_AT
//     the first time, run the reclaim pass (PD16ROUTE_RECLAIM_* and
//     PD17ROUTE_RECLAIM_AVOID settings), reset the best-state tracking (so
//     the post-reclaim states are what the tier returns) and keep running
//     slow rounds until the stop condition holds again or the round budget
//     ends.
//   PD18ROUTE_RECLAIM_EVERY=K: also run it after every K-th slow round
//     (same reset), for benchmarks that never reach the stop.
// Both off by default: pd17route byte for byte. PD16ROUTE_RECLAIM still
// controls the separate pass before the region stage.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 85.
//
// --- pd17route.cpp's own header, inherited unchanged: ---
//
// pd17route.cpp
//
// Forked from pd16route.cpp (committed). Species `pd`, generation 17: keep
// the detour reclaim pass away from the remaining overflow.
//
// pd16route's reclaim at mu 8 cut wirelength on every benchmark tested
// (bigblue2 -4.1%, newblue1 -1.6%, newblue2 -0.24%; all three runs below all
// three baselines) but worsened newblue1's overflow (54-70 vs 46-48), and a
// strict version that adds no overflow kept almost none of the gain
// (HISTORY_COST_SWEEP.md Part 83). The gain needs the temporary overflow
// and the renegotiation that clears it; newblue1's residue does not absorb
// overflow injected near its hotspot.
//   PD17ROUTE_RECLAIM_AVOID=D: a net is not a reclaim candidate if any of
//     its wire's tiles lies within D tiles (in x and in y) of a tile of an
//     edge overflowed when the pass starts. Proximity to each overflowed
//     edge, not one bounding box: the leftover overflow is scattered (the
//     region stage's single box was 80 x 338 tiles on bigblue2).
// Default -1 (off): pd16route byte for byte.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 84.
//
// --- pd16route.cpp's own header, inherited unchanged: ---
//
// pd16route.cpp
//
// Forked from pd15route.cpp (committed). Species `pd`, generation 16: a
// detour reclaim pass between the slow tier and the region stage
// (IDEAS_TEST_PLAN.md idea 4; HISTORY_COST_SWEEP.md Part 83).
//
// The per-stage trace (Part 82) showed the same shape on every benchmark:
// the pattern stage ends at the pins' MST, the slow tier adds +24-34%
// detour, and 1.6-3.4% of the nets carry 78-90% of it. Those nets were
// detoured while congestion was everywhere and are never rerouted again
// once it clears, because the slow tier only reroutes overflowed pieces --
// and by then its WL weight has decayed to ~1e-7. A fresh present-demand
// price puts the WL weight back near 1 (pdFactorForIter(0) = 0.993).
//   PD16ROUTE_RECLAIM=1: before the region stage, every non-giant net
//     whose 2D wire exceeds PD16ROUTE_RECLAIM_RATIO (1.5) x its pin-tile
//     MST and the MST by at least PD16ROUTE_RECLAIM_MIN_EXCESS (4) tiles is
//     rerouted whole (MSMV, margin PD16ROUTE_RECLAIM_MARGIN = 16) under
//     fresh present-demand prices, most excess first. A reroute is kept
//     only if (wire saved) > PD16ROUTE_RECLAIM_MU (8) x (local overflow
//     added, capacity units); otherwise it is undone. Overflow it adds is
//     left to the region and refinement stages.
//     PD16ROUTE_RECLAIM_PASSES (1) repeats the selection and reroutes.
// Off by default: pd15route byte for byte.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 83.
//
// --- pd15route.cpp's own header, inherited unchanged: ---
//
// pd15route.cpp
//
// Forked from pd14route.cpp (committed). Species `pd`, generation 15: a
// stage-by-stage detour trace for the wirelength investigation
// (IDEAS_TEST_PLAN.md idea 4; HISTORY_COST_SWEEP.md Parts 78-79). The
// remaining wirelength gap to NTHU-Route 2.0 follows detour -- 2D wire over
// each net's pin-tile rectilinear MST (+5.9 to +13.4% on the outliers vs
// NTHU's +2.2% on adaptec1) -- and holding the slow tier's WL term up did
// not reduce it. This says which stage puts the detour in.
//   PD15ROUTE_DETOUR_TRACE=1: after the pattern stage, the slow tier, the
//     region stage, refinement, the tree rebuild and WL recovery, print the
//     non-giant nets' total 2D wire (tile edges charged), the sum of their
//     pin-tile MSTs, the excess, and how much of it sits in nets more than
//     1.5x their MST.
// Trace only: routes are pd14route's byte for byte, on or off.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 82.
//
// --- pd14route.cpp's own header, inherited unchanged: ---
//
// pd14route.cpp
//
// Forked from pd13route.cpp (committed). Species `pd`, generation 14: a
// work-gated plateau stop for the hotspot (region) stage (roadmap step 1,
// runtime). pd12route's plateau rule only applies while the best overflow
// is >= PD12ROUTE_PLATEAU_MIN, because small residues close in the long
// tail -- bigblue2 reached zero at region rounds 308-442 across five runs.
// But that tail costs bigblue2 almost nothing (500 rounds in 198-361 s),
// while bigblue4 spent 15.1 h of 500 rounds going 408 -> 404 even at
// margin cap 200 (HISTORY_COST_SWEEP.md Parts 76-79). The cost of a
// round, not the size of the residue, is what should decide.
//   PD14ROUTE_REGION_COST_WINDOW=N, PD14ROUTE_REGION_COST_POPS=P: the region
//     stage also stops when its best has not fallen by
//     max(1, PD12ROUTE_PLATEAU_GAIN% of the best N rounds earlier) over
//     the last N rounds AND those N rounds expanded at least P search
//     nodes, whatever the residue.
// Work is counted as search-node expansions (heap pops past the stale-
// entry check in multiSourceDijkstra), not wall time, so the stop -- and
// the route -- stay deterministic run to run. The region trace line and
// the stage summary report the expansions. Both settings default to 0
// (off): pd13route byte for byte.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 80.
//
// --- pd13route.cpp's own header, inherited unchanged: ---
//
// pd13route.cpp
//
// Forked from pd12route.cpp (committed). Species `pd`, generation 13: a hard
// cap on the search margin of the two post-search stages (roadmap step 1,
// runtime). The hotspot stage (regionNegotiate) searches each reroute with
// margin PD5ROUTE_REGION_BOX_INIT + round * PD5ROUTE_REGION_BOX_GROW (10 +
// 2r by default) and refinement with PD4ROUTE_REFINE_BOX_INIT + iteration *
// PD4ROUTE_REFINE_BOX_INC -- neither capped, unlike the slow tier's
// NV11ROUTE_BOX_CAP (200). By round 499 a region search spans 1008 tiles
// each way: newblue3's first 59 region rounds took 34 s each, its rounds
// past 200 took 10-13 minutes, and bigblue4 spent ~22 of its 23.3 hours in
// 500 region rounds on a 20 x 25-tile hotspot (HISTORY_COST_SWEEP.md Parts
// 73b-74). CLAUDE.md's box rule: grow by congestion history, with a hard
// cap.
//   PD13ROUTE_REGION_BOX_CAP=N: the region margin never exceeds N.
//   PD13ROUTE_REFINE_BOX_CAP=N: the refinement margin never exceeds N.
// Both default to 0 (uncapped): pd12route byte for byte. The retry-on-no-
// path doubling inside the search is untouched.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 76.
//
// --- pd12route.cpp's own header, inherited unchanged: ---
//
// pd12route.cpp
//
// Forked from pd11route.cpp (committed). Species `pd`, generation 12: a
// plateau stop for the two post-search stages (roadmap step 1, runtime).
// pd11route's hotspot rip-up (regionNegotiate) always runs all
// PD5ROUTE_REGION_ROUNDS rounds and refinement (refine2D) all
// PD4ROUTE_REFINE_ITERS iterations unless overflow reaches zero -- on the
// large ISPD 2008 benchmarks that is most of the run: bigblue4's hotspot
// stage found its best (406) and then spent hundreds more rounds within a
// few percent of it; newblue3's sat within 0.1% of 39100 from round 49 on at
// ~13 minutes a round (HISTORY_COST_SWEEP.md Part 73b). Both stages already
// keep the best state seen, so stopping early can only lose improvements
// the remaining rounds would have found.
//   PD12ROUTE_REGION_PLATEAU=N: stop the hotspot stage once its best 2D
//     overflow has not fallen by the required gain over the last N rounds.
//   PD12ROUTE_REFINE_PLATEAU=N: the same for refinement iterations.
//   PD12ROUTE_PLATEAU_GAIN=P: the required gain, percent of the best N
//     rounds earlier (default 1); at least 1 overflow unit always.
//   PD12ROUTE_PLATEAU_MIN=M: the rule applies only while the best is >= M
//     (default 0: always). Replaying the recorded traces showed why: the
//     hotspot stage's long tail is where small residuals reach zero --
//     bigblue2 went 10 -> 4 -> 0 at round 437 after long flat stretches, so
//     a 50- or 100-round window alone would have cost its zero -- while
//     newblue3 (~39000, not routable to zero) gains nothing after round ~50.
// Both windows default to 0 (off): pd11route byte for byte. The stage
// summaries also report each stage's wall time.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 74.
//
// --- pd11route.cpp's own header, inherited unchanged: ---
//
// pd11route.cpp
//
// Forked from pd10route.cpp (committed). Species `pd`, generation 11: the
// batched pattern-routing stage (roadmap step 1; GPU_BACKEND_PLAN.md phase
// A), replacing phase A's 60 whole-net L/Z fast rounds and the cleanup pass
// (patternStage2D; PD11ROUTE_PATTERN=1, default on; 0 reproduces pd10route).
// Pieces are the nets' topology edges; each round routes a set of them in
// color batches (disjoint coarse boxes, PD11ROUTE_PATTERN_CELL = 8 tiles),
// one IPatternBackend::solve per batch against a frozen fixed-point cost
// snapshot (gr/gpu/pattern_kernel.h: straight, both Ls, a Z at every interior
// column and row). Round 0 routes everything; later rounds only pieces on
// overflowed edges; PD11ROUTE_PATTERN_ROUNDS (30). The slow tier and every
// later stage follow unchanged.
//
// Backends: the one-line g++ build uses the CPU reference (header-only).
// Built through gr/gpu/CMakeLists.txt with GR_PATTERN_SELECT, the backend is
// chosen at run time (GR_GPU=auto|cpu|metal|cuda).
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 72.
//
// --- pd10route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd9route.cpp (committed). Species `pd`, generation 10: roadmap
// step 1's pattern-routing stage, first part -- NTHU-Route's
// monotonic-before-maze rule at piece granularity. PD10ROUTE_PATTERN_FIRST=1
// (default): when rerouteNetPieces takes a piece out, its two endpoints are
// first joined by the cheapest L or Z shape (generateCandidates) whose every
// tile edge has room for the net and which touches the net's tree only at
// those endpoints; only if no shape fits does the MSMV maze search run. The
// shape evaluation is the part GPU_BACKEND_PLAN.md later batches onto a GPU.
// PD10ROUTE_PATTERN_FIRST=0 reproduces pd9route.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 72.
//
// --- pd9route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd8route.cpp (committed). Species `pd`, generation 9: the
// search stage's cost. pd8route's pipeline takes ~1.3h (adaptec1) to ~6h
// (newblue1), almost all of it in pd2route's slow tier, which regrows every
// escalated overflowed net as a whole each round (~90000 whole-net reroutes
// in adaptec1's first slow round) -- and, under a WL weight decayed to ~1e-3,
// gives every part of such a net a congestion-only shape, which is where the
// extra wirelength comes from (Part 70). NTHU-Route reroutes only the 2-pin
// pieces crossing overflow and stops its main stage at an overflow
// threshold.
//   PD9ROUTE_SLOW_PIECES=1: the slow tier reroutes only the pieces of a net
//     that cross overflow (rerouteNetPieces, under the stage's pricing and
//     acceptance rule), falling back to the whole net when its wiring is not
//     a tree.
//   PD9ROUTE_STOP_AT=N: the slow tier stops once 2D overflow <= N; the
//     region / refinement stages finish.
// Both off by default: pd8route byte for byte.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 71.
//
// --- pd8route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd7route.cpp (committed). Species `pd`, generation 8: a
// whole-net tree rebuild (rebuild2D) before pd7route's piece recovery.
// Each net (<= PD8ROUTE_REBUILD_MAX_PINS pins, default 32) is regrown from
// its pins alone, Prim-style, by the bend-aware search over only tile edges
// with room for it (box: pins' bbox + PD8ROUTE_REBUILD_MARGIN, default 16),
// and kept only if its shape cost (tile edges + bend * corner tiles) is
// strictly lower -- piece recovery can shorten a piece but never change a
// net's topology. Overflow cannot rise. PD8ROUTE_REBUILD=0 reproduces
// pd7route.
//
// Measured (HISTORY_COST_SWEEP.md Part 70): small -- adaptec1 5991707 ->
// 5958029 (-0.6%) with ~49000 nets rebuilt. Near zero overflow almost every
// edge is full, so capacity-respecting local moves are locked in; the
// extra wire is created earlier, by the search stage's whole-net reroutes
// under a WL weight decayed to ~1e-3.
//
// --- pd7route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd6route.cpp (committed). Species `pd`, generation 7:
// wirelength. pd6route reaches 0 / 0 / 66 overflow but scores 7.8-8.7M
// wirelength, against NTHU-Route's 5.36M on adaptec1 (HISTORY_COST_SWEEP.md
// Part 69). The gap was mostly vias (adaptec1: 3.93M vs NTHU's 1.77M),
// and 64% of ours sat at pin tiles.
//
// Two mechanisms, both overflow-neutral:
//   1. PD7ROUTE_LA_PINS=1 (default): pin-aware layer assignment. In the
//      nthu DP a pin node's via stack must reach its pins' layers
//      (nodePinRange), so pin access is priced inside the DP -- NTHU's
//      rec_count does the same -- instead of stitchPinAccess bolting a stack
//      on after the DP chose layers blind to it (it put wires next to pins on
//      the top layers: 4-5 vias per pin).
//   2. PD7ROUTE_WL=1 (default): wirelength and bend recovery (wlRecover2D),
//      the last 2D stage. Every piece of every net is regrown by a
//      bend-aware search (1 per tile edge + PD7ROUTE_WL_BEND per corner) over
//      only tile edges with room for it, and kept only if strictly cheaper --
//      so overflow can never rise. Defaults bend 3, 4 passes, margin 8
//      (adaptec1 sweep).
// PD7ROUTE_WL=0 PD7ROUTE_LA_PINS=0 reproduces pd6route byte for byte.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 69.
//
// --- pd6route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd5route.cpp (committed). Species `pd`, generation 6:
// NTHU-Route 2.0's rip-up granularity for the post-2D stages.
//
// Why: pd5route's hotspot rip-up on newblue1 reroutes every net touching
// the box as a whole -- 10000-22000 nets -- and its first round blows 2D
// overflow up 30-40x before recovering (HISTORY_COST_SWEEP.md Part 64). NTHU
// rips up only the 2-pin pieces of a net that cross overflow and leaves the
// rest of the net's tree in place.
//
// The mechanism (rerouteNetPieces; PD6ROUTE_PIECES=1 switches both
// refine2D and regionNegotiate to it): a net's 2D wiring is its tree of
// unit tile edges; a piece is a maximal path between key tiles (pins, and
// tiles of degree != 2). A piece is taken out and the two parts of the tree
// it joined are reconnected by one MSMV search from every tile of one part
// to any tile of the other (NTHU reconnects only the piece's endpoints).
// Refinement reroutes pieces with an overflowed tile edge, under its
// keep/revert rule per piece; region round 0 reroutes every piece with a
// tile in the box, later rounds the overflowed ones, all kept. Nets whose
// wiring is not a tree fall back to the whole-net reroute. MSMV gains a
// sink-bounding-box heuristic (admissible; O(1) per push) for these
// many-sink searches. Default (pieces off) reproduces pd5route byte for
// byte.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 67.
//
// --- pd5route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd4route.cpp (committed). Species `pd`, generation 5: two
// attacks on newblue1's last 484 (HISTORY_COST_SWEEP.md Part 63), one
// 30 x 29-tile hotspot that pd4route's refinement stops moving on.
//   1. PD5ROUTE_REFINE_ORDER=shuffle (PD5ROUTE_SEED): each refinement
//      iteration reroutes its overflowed nets in a seeded random order,
//      differing per iteration, instead of NTHU's fixed (overflow, bbox)
//      order -- which re-derived the same routes every iteration once the
//      plateau set in (~2900 reroutes, ~180 reverts, no change).
//   2. PD5ROUTE_REGION=1: hotspot rip-up (regionNegotiate) before
//      refinement. The box around every overflowed 2D edge, expanded by
//      PD5ROUTE_REGION_EXPAND (5); every non-giant net with wire in it --
//      overflowed or not -- is rerouted under pd2route's winning
//      negotiation (present-demand pricing, keep every reroute), then the
//      still-overflowed ones for PD5ROUTE_REGION_ROUNDS (60) rounds with
//      MSMV margin BOX_INIT (10) + round * BOX_GROW (2); the best state is
//      kept. Refinement only ever moved overflowed nets; this also moves
//      the legal nets packed around them.
// Defaults (nthu order, region off) reproduce pd4route.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 64.
//
// --- pd4route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd3route.cpp (committed). Species `pd`, generation 4: adds
// NTHU-Route 2.0's refinement stage (Post_processing.cpp, read directly)
// between the 2D stage and layer assignment.
//
// Why: after pd3route made layer assignment lossless, the remaining
// overflow was the 2D stage's, and on bigblue1 and newblue1 it sat on
// plateaus the negotiation could not leave (HISTORY_COST_SWEEP.md Part 61:
// 2D oscillating 84-126 and 1108-1186 for the last ~80 rounds of a full
// budget). NTHU switches regime there: a refinement stage whose edge cost
// is 1 for a full edge and 0 otherwise, rerouting only what crosses
// overflow, most overflowed and largest first, with search boxes of 10 + 15
// per iteration for up to 20 iterations.
//
// The mechanism (refine2D, after route() or after PD3ROUTE_LA_FROM's
// projection; CostModel::kRefine, refineCost):
//   - cost: 1 for an edge one more net would overflow (or with capacity
//     <= 0), kRefineEps otherwise -- fewest full edges, length only a
//     tie-break;
//   - each iteration, every non-giant net crossing an overflowed edge is
//     regrown by MSMV (whole nets; NTHU reroutes 2-pin pieces), ordered by
//     its overflow then its pin bounding box, descending;
//   - margin = PD4ROUTE_REFINE_BOX_INIT + it * PD4ROUTE_REFINE_BOX_INC
//     (10, 15), PD4ROUTE_REFINE_ITERS (20);
//   - PD4ROUTE_REFINE_ACCEPT=keep (NTHU, default) or revert (undo a reroute
//     whose local overflow got worse);
//   - the best whole-grid state seen is what goes on to layer assignment.
// PD4ROUTE_REFINE=0 turns it off, reproducing pd3route.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 63.
//
// --- pd3route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd2route.cpp (committed). Species `pd`, generation 3: the 2D
// stage is pd2route's unchanged; layer assignment is replaced by NTHU-Route
// 2.0's approach (its Layerassignment.cpp, read directly).
//
// Why: pd2route (present-demand pricing + keep every reroute) converged
// adaptec1's 2D stage to zero overflow, yet the real result was 7570 --
// all of it added by the inherited layer assignment (nv2route's DP). That
// DP assigns one layer per whole straight leg, prices wire with a soft
// usage/capacity ratio averaged over the leg (no cliff at capacity, so one
// full tile inside a long leg barely registers), and prices vias against a
// via-site capacity model that ISPD 2008 scoring does not have. NTHU's
// layer assignment reaches real zero on adaptec1 from its own 2D-zero
// solution: per-tile layer choice, wire capacity as a hard constraint, the
// via count as the objective, nets ordered by pins per unit length.
//
// The mechanisms (PD3ROUTE_LA=nthu, the default; =inherited restores
// pd2route's layer assignment exactly):
//   - splitToUnitEdges: each net's tree is split into one-tile edges, so the
//     DP may change layer at any tile.
//   - layerAssignDP(nthuCost): a tile edge the net would push over its real
//     capacity costs kLaOverflowPenalty per unit of overflow (times wire
//     history, for the repair rounds); vias cost 1 per layer crossed, no
//     via-site capacity term. Overflow first, vias second.
//   - laNetOrder: NTHU's order, most pins per 2D tile edge first, ties to
//     fewer pins.
//   - Repair rounds re-assign only nets with real wire overflow.
// PD3ROUTE_LA_FROM=<route file> skips the 2D stage and reruns layer
// assignment alone on an existing solution, projected back to 2D
// (readRouteAs2D) -- seconds instead of an hour per variant.
//
// RESULTS: see HISTORY_COST_SWEEP.md Part 62.
//
// --- pd2route.cpp's own header, inherited unchanged: ---
//
//
// Forked from pd1route.cpp (committed). Species `pd`, generation 2: same
// present-demand pricing, plus the other half of NTHU-Route 2.0's
// negotiation -- its acceptance rule -- and a speed fix.
//
// Why: pd1route's screens (HISTORY_COST_SWEEP.md Part 59) lost to lambda
// pricing at the same budget (+37% / +60% on adaptec1) at 3.2-3.8x the
// runtime. The traces showed the inherited supervision rule (undo a reroute
// that made its local overflow worse) keeping far fewer reroutes under
// present-demand pricing (by slow round 9, ~9000 per round vs lambda's
// 13700-15400). Under NTHU's cost an edge exactly at capacity is barely
// dearer than one just below, so reroutes land on just-full edges and get
// undone. NTHU never undoes a reroute; it keeps every new route and lets
// history pricing sort it out. The two look like a matched pair.
//
// The mechanisms:
//   PD2ROUTE_ACCEPT=revert (default) -- the inherited rule, unchanged.
//   PD2ROUTE_ACCEPT=keep             -- every slow-tier reroute is kept
//       (revertReroute). The cleanup pass stays supervised. The slow tier's
//       patience stop is off under keep (overflow is expected to rise before
//       it falls; NTHU runs a fixed budget), and the best snapshot is still
//       what route() returns. VROUTE_TRACE adds each round's count of kept
//       reroutes that made local overflow worse.
//   cong^5 is computed by multiplication, not std::pow, in every edge
//       relaxation (agrees to 1e-13 relative;
//       testPdCongPowerByMultiplicationMatchesPow). pd results therefore
//       differ from pd1route's in the last bits; lambda results do not, and
//       stay byte-identical to nv11route.
// Knobs inherited unchanged: PD1ROUTE_COST, PD1ROUTE_WL_FLOOR, NV11ROUTE_BOX_*.
//
// RESULTS: pending -- see HISTORY_COST_SWEEP.md Part 60.
//
// --- pd1route.cpp's own header, inherited unchanged: ---
//
//
// Forked from nv11route.cpp (committed; its `round` 48/+2/200 setting is the
// current best, 112086 total -- HISTORY_COST_SWEEP.md Part 57). New species
// `pd` ("present demand"), generation 1: the search, rip-up and supervision
// machinery are nv11route's, but the negotiation model -- how an edge's cost
// responds to the nets on it -- is replaced, which is a different core
// dynamic, not a new coefficient.
//
// Why: Part 57 showed wider search boxes have given what they can (bigblue1
// and newblue1 stay flat with boxes covering most of the grid), and Part
// 58's side-by-side with NTHU-Route 2.0 -- which reaches zero overflow on
// adaptec1 and bigblue1 on this machine -- found the pricing model to be the
// deepest difference. Every router in this lineage prices an edge with
// lambda <- lambda * exp(eps * term), which only ever rises; an edge that
// was once badly congested stays expensive after the nets leave it (only
// the separate LIFO history term relaxes). NTHU-Route prices from the
// edge's *present* demand, recomputed on every insert/remove:
//
//   cong = (demand + inc) / (cap * (1 - (hist - 1) / (iter * (1.5 + 3 f))))
//   cost = WL + hist * cong^5,   WL = f = 1 - exp(-5 exp(-0.1 iter))
//
// hist counts iterations the edge has ended overflowed (from 1) and also
// shrinks the edge's effective capacity ("overflow prediction"); the WL
// weight f decays from ~0.99 toward 0, so late iterations price congestion
// almost alone. See presentDemandCost / advancePresentDemand.
//
// The mechanism: every 2D wire-edge cost -- the fast tier's pattern and
// layer choice and both slow-tier searches -- goes through one seam
// (wireCostH/wireCostV). PD1ROUTE_COST picks the model:
//   pd (default) -- NTHU's cost above, read from live Usage. iter advances
//                   and hist grows at every round boundary (after each fast
//                   round, the cleanup pass, and each slow round), so one
//                   schedule spans the whole 2D rip-up loop, as NTHU's main
//                   stage does. The lambda/LIFO-history updates still run
//                   but nothing reads them.
//   lambda       -- nv11route's cost exactly; byte-identical output (Stage
//                   0 parity check).
// PD1ROUTE_WL_FLOOR (default 0 = NTHU) keeps the WL term at max(f, floor).
// A* scales its Manhattan heuristic by a true lower bound on an edge's cost
// (1 under lambda, the WL term under pd) -- under pd an edge can cost far
// below 1, and the unscaled heuristic returns wrong paths (self-test
// testAStarStaysExactUnderPdPricing). The cost: as f decays, A* degrades
// toward Dijkstra.
//
// Not ported (on purpose, to test the pricing change alone): NTHU's
// segment-level rip-up with no revert, congestion-band ordering, monotonic
// routing, per-iteration topology rebuild, refinement stage, and 2D bend
// cost. The supervision rule (revert if local overflow got worse) stays.
// The box-growth knobs are nv11route's (NV11ROUTE_BOX_*).
//
// RESULTS: pending -- see HISTORY_COST_SWEEP.md Part 59.
//
// --- nv11route.cpp's own header, inherited unchanged: ---
//
//
// Forked from nv4route.cpp (the committed best -- NOT from nv10route; the
// nv5-nv10 generations' cluster-rescue/joint-assignment mechanisms all
// closed negative and are deliberately left out). Species `nv`,
// generation 11: no new core algorithm, a change to how wide the slow
// tier's maze searches may look.
//
// Why: every router from mroute onward capped the slow tier's search box
// at VROUTE_MAX_MARGIN=6 tiles past the net's own bounding box, widening
// it only when no path existed at all -- never when every path inside the
// box was congested. That cap came from a speed fix in mroute.cpp (see
// CLAUDE.md's revised rule) and was never re-tested. HISTORY_COST_SWEEP.md
// Part 51 re-tested it on nv4route: margin 24 alone cut total overflow
// 42.5% at the full budget on all three benchmarks (277344 -> 159592), and
// the screen showed margin 48 better still. The ISPD 2008 winner,
// NTHU-Route 2.0 (Part 52), which reaches zero here on adaptec1 and
// bigblue1, starts its box at 10-25 tiles and grows it by 1 every
// iteration, applied only to nets whose cheap monotonic route overflows.
//
// The mechanism: each net carries its own boxMargin, passed to both slow-
// tier search entry points (routeStepMSMV, routeSegment) as the starting
// margin instead of VROUTE_MAX_MARGIN. NV11ROUTE_BOX_MODE picks how it's set:
//   fixed  (default) -- boxMargin stays -1, i.e. VROUTE_MAX_MARGIN: exactly
//                       nv4route. Stage 0 parity checks this byte-for-byte.
//   round  -- NTHU-Route style: in slow round k every net's margin is
//             NV11ROUTE_BOX_INIT + k * NV11ROUTE_BOX_GROW.
//   pernet -- a net starts at INIT and grows by GROW after each round in
//             which it is still overflowed; nets that resolve stop
//             growing. Spends breadth only where it buys detours.
// Both non-fixed modes clamp at NV11ROUTE_BOX_CAP. The no-path doubling
// retry is unchanged. Invalid settings (unknown mode, INIT < 1, GROW < 0,
// CAP < INIT, non-numeric) fail loudly rather than being clamped.
// VROUTE_TRACE=1 adds each slow round's mean margin and at-cap count.
//
// RESULTS: pending -- see HISTORY_COST_SWEEP.md Part 53.
//
// --- nv4route.cpp's own header material below, inherited unchanged as
// accurate history of the mechanisms this generation builds on. ---
//
// nv4route.cpp
//
// Forked from nv3route.cpp -- inherits the giant-net-into-fast-tier
// mechanism and everything below it completely unchanged; see
// nv3route.cpp's own header (retained below) for that mechanism's
// derivation. Species `nv`, generation 4 -- no new core algorithm, just a
// coefficient retune (`VROUTE_THRESHOLD` 0.2->0.05, `VROUTE_POWER`
// 2.5->1.5) of the same fast-tier pricing curve nv3route already uses,
// per CLAUDE.md's naming convention.
//
// Why this is worth trying again: Part 33 (HISTORY_COST_SWEEP.md) swept
// these same two coefficients on nv2route -- *before* nv3route's own
// giant-fast-tier mechanism existed -- and found threshold=0.05/power=1.0
// the best of 15 screened combinations, but it reversed at the real round
// budget to a mixed, net-negligible three-benchmark result (282354 ->
// 282356, one benchmark up, two down). That closed the coefficient-tuning
// angle on its own. It was never tried *combined* with nv3route's later,
// structurally different giant-net fix -- the two mechanisms touch the
// same fast-tier pricing curve from different angles (nv3route changes
// *which nets* reach it; a coefficient retune changes *how it prices*
// once they're there) and this session's own repeated finding is that
// individually-diagnosed fixes do not compose additively by default (see
// Part 39, delayed supervision: two real root causes addressed correctly,
// still a net loss). Two prior joint-mechanism attempts this session
// (corner-choice + giant-fast-tier, delayed supervision) were both
// negative -- this is the third, and the first to actually hold.
//
// Methodology change, motivated by this session's own track record:
// every coefficient- or dynamics-altering mechanism screened so far at
// the lineage's original reduced budget (`VROUTE_FAST_ROUNDS=15
// VROUTE_SLOW_ROUNDS=25 NV2ROUTE_VIA_ROUNDS=20`) has had its screen-level
// result reverse or collapse at the real round budget at least once
// (Part 33's own coefficient sweep, Part 37's MSMV eligibility, Part 39's
// delayed supervision -- three separate mechanisms, three reversals).
// This sweep screened instead at roughly half the real budget
// (`VROUTE_FAST_ROUNDS=30 VROUTE_SLOW_ROUNDS=75 NV2ROUTE_VIA_ROUNDS=100`),
// a genuine cost/reliability tradeoff (each screen run ~35 minutes
// instead of a few), made affordable by the same abundant-compute
// authorization that raised this project's own concurrent-process cap
// from 3 to 10 for this investigation.
//
// Screen (adaptec1, nv3route's own giant-fast-tier mechanism left at its
// default-on setting, baseline 76550 at this larger budget): a 3x3 grid
// around Part 33's own winning region --
//
//   threshold \ power   0.5      1.0      1.5
//   0.0                 78052    74984    76390
//   0.05                76432    76048    74984
//   0.1                 79186    75522    76026
//
// Two combinations tied for best at -2.05% (threshold=0.0/power=1.0 and
// threshold=0.05/power=1.5) -- both real per `gr_verify` (0 malformed/
// disconnected/incomplete/unrouted), and both a visibly smaller edge than
// Part 33's own -9.6% screen-level result at the shorter budget, exactly
// the pattern this methodology change was meant to surface rather than
// be misled by.
//
// **Mandatory round-budget sanity check** (this investigation lineage's
// own hard-won discipline -- no promotion without it) on both tied
// candidates, at the real committed operating point (default 60/150 2D
// rounds, `NV2ROUTE_VIA_ROUNDS=200`), against nv3route's own already-
// committed adaptec1 baseline (74210, Part 36): threshold=0.0/power=1.0
// held at 73024 (-1.60%); threshold=0.05/power=1.5 held slightly better
// at 72882 (-1.79%). **Neither reversed** -- the first coefficient- or
// dynamics-related sweep in this entire session (after three straight
// reversals: Parts 33, 37, 39) whose screen-stage signal survived the
// real-budget check intact. threshold=0.05/power=1.5 was carried forward
// as the winner.
//
// **Full three-benchmark result** at the committed operating point,
// `gr_verify`-confirmed legal on all three (0 malformed/out-of-bounds/
// disconnected/incomplete/unrouted) and cross-checked exactly against
// `eval2008.pl` (total overflow, max overflow, and scored wirelength
// matching to the unit on every benchmark):
//
//   benchmark   nv3route (committed best)   nv4route   delta
//   adaptec1    74210                       72882      -1.79%
//   newblue1    21634                       21418      -1.00%
//   bigblue1    185246                      183044      -1.19%
//   sum         281090                      277344      -1.33%
//
// **Decision: `gr/nv4route.cpp` is this project's new best real result,
// replacing `gr/nv3route.cpp`.** Unanimous on all three benchmarks --
// clears this project's own promotion bar cleanly, no hedging needed.
// This is the first genuinely positive joint-mechanism combination found
// in this session's own explicit search for one (see HISTORY_COST_SWEEP.md
// Part 39's closing line), and it answers the user's own question from
// earlier in this session more concretely than either individual result
// could: combining a structural fix (which nets can negotiate) with a
// dynamics fix (how negotiation prices congestion once they can) compounds
// where combining two dynamics-only fixes (delayed supervision) or a
// structural fix with a second small structural tweak (corner-choice) did
// not. Not proof that's the general rule -- a sample of three joint
// attempts is far too small -- but a concrete, verified data point in
// that direction, worth keeping in mind for future joint-mechanism
// candidates. See `HISTORY_COST_SWEEP.md` Part 41 for the full record.
//
// --- nv3route.cpp's own header material below, inherited unchanged as
// accurate history of the mechanism this generation builds on. ---
//
// Forked from nv2route.cpp -- inherits historyWire, historyVia, MSMV
// escalation, RSMT/Steinerize topology construction, and the entire
// negotiated-congestion 2D pricing loop completely unchanged; see
// nv2route.cpp's own header for that mechanism's full derivation. Species
// `nv`, generation 3 -- a direct refinement (widening which nets
// participate in the existing fast tier's own per-leg price negotiation),
// not a new core algorithm, per CLAUDE.md's naming convention. Scoped in
// ~/.claude/plans/async-shimmying-pancake.md.
//
// Why: a per-net ranking diagnostic (`diag7`, throwaway, not part of the
// repo, complementing `diag5`'s pin-count buckets and `diag6`'s
// processing-order deciles with an actual per-net leaderboard) found that
// in every one of the three real benchmarks, the single largest "giant
// net" (`n.pins.size() > kGiantNetPins`=1000 raw pins -- the ISPD contest's
// own official "need not be routed" exemption threshold, not a tuned
// performance constant, matching `gr_verify.cpp`'s identical exemption
// check) is the #1 or #2 worst overflow offender by both total attributed
// overflow and distinct-overflowed-edges-touched, out of a population of
// 176,716 to 270,715 routed nets:
//
//   benchmark   giant nets (raw pins)         rank by overflow breadth
//   adaptec1    n7807 (2271)                  #1 -- 344 distinct edges
//   bigblue1    n10760 (2621), n10756 (1342)  #1 and #2 -- 530/531 edges
//   newblue1    n71 (12335), n1211 (4682)     #1 and #2 -- 368/93 edges
//
// Only 1-2 such nets exist per benchmark -- a small, concentrated
// population, meaning per-net cost tolerance for a fix is much higher
// than anywhere else in this codebase.
//
// Root cause, confirmed by direct code reading: giant nets are routed via
// `routeGiantNet`, which gets `steinerizeTree`'s topology (the same as
// any net too large for exact RSMT) but then commits each MST edge as a
// fixed horizontal-then-vertical L-shape with zero price awareness
// (`routeGiantNet`'s own signature takes `Usage&`, never `Prices&`) and
// zero congestion awareness (no search, unconditional commit) -- and is
// entirely excluded from `route()`'s fast tier, slow tier, and cleanup
// pass. A giant net's initial, congestion-blind route is never revisited
// at the 2D level, while every other net gets up to 60+150 rounds of
// price-based negotiation to escape congestion. It does still charge
// usage for whatever it emits (`chargeH`/`chargeV` call `usage.h`/
// `usage.v` directly), so its congestion is fully counted in the final
// score -- it just never gets a chance to negotiate it away. CLAUDE.md's
// own "Design decisions already made" section already prescribes a
// bigger fix for this class of net ("Decompose giant nets... route it as
// subnets, not a monolith") -- this generation takes the narrower, first
// question directly: is the problem "no negotiation at all," or is it
// structural (topology)? Answered empirically below, not assumed.
//
// The new mechanism: let giant nets participate in the fast tier's own
// per-leg price-negotiated reroute (`routeNetFast`), unchanged from how
// every other net already uses it -- no new function, no signature
// change. `routeGiantNet`'s own initial commit still runs first (every
// net needs a starting route), and giant nets still never reach the slow
// tier's MSMV escalation or the cleanup pass -- this generation only
// widens fast-tier eligibility, nothing else. Cost, measured directly
// (not assumed): `routeNetFast` on the real giant net (adaptec1's n7807,
// 1926 unique points) took ~1.07ms per call -- negligible even across 60
// rounds.
//
// Known risk, disclosed up front: this is the narrowest possible test of
// "does negotiation help at all," deliberately not yet answering whether
// slow-tier eligibility or genuine subnet decomposition would help
// further -- both are real, named next steps, not implied by this
// generation's own result either way.
//
// Real result: a genuine, verified win on all three real benchmarks --
// the first positive result in this investigation lineage since
// nv2route itself (RSMT-cap sweep, coefficient sweep, net-ordering
// probe, and fast-tier accept/revert supervision were all negative or
// negligible; see HISTORY_COST_SWEEP.md Parts 32-35). A reduced-round
// screen showed a promising delta that a mandatory round-budget sanity
// check (this investigation lineage's own hard-won discipline, after
// Part 33 caught a screen-level effect collapsing at the real budget)
// confirmed held at the real 2D round budget. Full three-benchmark
// result at the committed operating point (`NV2ROUTE_VIA_ROUNDS=200`),
// `gr_verify`-confirmed legal on all three (0 malformed/out-of-bounds/
// disconnected/incomplete/unrouted) and cross-checked exactly against
// `eval2008.pl` (total overflow, max overflow, and scored wirelength all
// matching to the unit on every benchmark):
//
//   benchmark   nv2route (committed best)   nv3route   delta
//   adaptec1    75192                       74210      -1.31%
//   newblue1    21904                       21634      -1.23%
//   bigblue1    185258                      185246     -0.006% (flat, not worse)
//
// **Decision: `gr/nv3route.cpp` is this project's new best real result,
// replacing `gr/nv2route.cpp`.** No benchmark regressed; two improved
// meaningfully and the third held essentially flat -- clears this
// project's own established bar (every prior adopted result won
// unanimously or, as here, unanimously non-negative with a clearly
// net-positive aggregate: 281090 vs. 282354, -0.448%). Modest in
// magnitude, but the first real progress after four straight
// negative/mixed generations, and it directly validates that
// negotiation -- not just topology -- was genuinely withheld from this
// small, concentrated, disproportionately-congested population. See
// `HISTORY_COST_SWEEP.md` Part 36 for the full record. Two directions
// are already scoped as immediate next steps: slow-tier (MSMV) eligibility
// for giant nets (this generation still withholds it), and a
// congestion-aware corner choice inside `routeGiantNet`'s own initial
// commit (cheap, compounds with this fix).
//
// --- nv2route.cpp's own header material below, inherited unchanged as
// accurate history of the mechanisms this generation builds on. ---
//
// Why: nv1route's own real newblue1 result (46908 -- a real, large
// improvement over fr7route's 79420, but still +75.2% over fr5route's
// committed 26776) prompted a knob sweep (patience, round budget, history
// growth rate) that found only sub-1% further gains -- the same
// diminishing-returns shape this project's own vroute header already names
// for coefficient tuning generally. Rather than keep tuning nv1route's
// existing knobs, a read-only diagnostic (not part of the repo) measured
// *where* the remaining real overflow on that exact output actually comes
// from, comparing real per-layer overflow against what the 2D pricing
// stage's own summed-across-layers metric sees at the same grid positions:
//
//   real per-layer overflow:             46908  (matches gr_verify exactly)
//   2D-combined (summed-across-layers):  18156  (matches nv1route's own
//                                                reported "2D overflow"
//                                                exactly)
//
// Of the 46908, **27002 (57.6%) sits at (x,y) positions where the
// aggregate capacity across all 6 real layers was actually sufficient** --
// a pure per-layer *distribution* problem, structurally invisible to the
// 2D pricing stage's own metric (it only ever sees the summed total, by
// construction, since it prices a 2D-collapsed grid -- see route()'s own
// header comment). The remaining 19906 (42.4%) sits at positions with
// genuine aggregate shortage, closely matching the 2D stage's own 18156
// (confirming that smaller slice is already correctly identified there).
//
// This matters because nv1route's own negotiateViaAssignment already has
// every piece of infrastructure needed to negotiate real wire congestion --
// charge logs, a round loop, supervised accept/revert, and (after this
// file's own predecessor's metric fix) real-overflow-driven bestRound
// tracking -- it just gives the DP no *memory* of wire congestion, only of
// via congestion (historyVia). layerAssignDP's own wireCostForEdge reacts
// only to the current round's usage/capacity ratio: exactly the single-
// round-only limitation this project's zero-overflow mandate already
// diagnosed and fixed once before (hroute -> iroute/kroute), just never
// applied to *wire* congestion inside the layer-assignment stage
// specifically. Retuning the 2D pricing stage itself was considered and
// explicitly deferred: it is a bigger, previously-untried change (no prior
// generation has ever fed real per-layer capacity back into it), and could
// in any case only ever reach the smaller 42.4% aggregate-shortage slice.
//
// The new mechanism: historyWire, a direct port of historyVia's own
// mechanism (itself ported from kroute.cpp -- see nv1route.cpp's header)
// to real per-layer wire edges instead of via sites:
//   - WirePrices (hist/streak/histOps, sized g.hCount()/g.vCount()) and
//     updateWireHistory -- verbatim port of updateViaHistory's own
//     streak-gated, LIFO-relaxable formula, keyed by real wire-edge index.
//     No std::max(1, ...) clamp on the trigger condition (usage > cap) --
//     the same lesson nv1route's own metric fix already established: a
//     genuinely zero-capacity edge with any usage is a real, full-
//     magnitude overflow, not one clamped short. The clamp still appears,
//     correctly, wherever a capacity is used as a *divisor* (the
//     scaleByOverflow ratio term) -- the same distinction that fix drew
//     between a cost denominator and an overflow computation.
//   - wireCostForEdge multiplies its existing (unchanged) usage/capacity
//     ratio by the *maximum* historyWireH/V value found among the unit
//     tile-edges the leg spans -- not a per-tile sum-of-ratios, which
//     would change behavior even at history=1.0 whenever capacity varies
//     along a span. The max-over-span choice is exactly backward
//     compatible (nullptr, every pre-existing call site, reproduces
//     nv1route's own formula unchanged) and means a whole leg is
//     discouraged from a layer if *any* tile-edge along its span has grown
//     historically expensive.
//   - negotiateViaAssignment gains a second WirePrices instance alongside
//     its existing ViaPrices, and calls updateWireHistory at the same
//     round boundaries updateViaHistory already fires at. Candidate
//     selection (netOverflowedVia, already checking wire overflow) and the
//     accept/revert judgment (localOverflow, already wire-only per the
//     prior generation's own metric fix) needed **no changes at all** --
//     they already select and judge by exactly the resource historyWire
//     now gives the DP genuine memory of. historyVia and historyWire stay
//     cleanly separated: via history only affects spanCost, wire history
//     only affects wireCostForEdge, no mixing.
//   - Both history mechanisms' own knob sets (8 each) are bundled into one
//     HistKnobs struct per mechanism, passed by value, to keep
//     negotiateViaAssignment's own signature from growing past 20 raw
//     parameters -- every pre-existing self-test call site already used
//     all-default trailing arguments, so this is a safe, contained change.
//
// Known risks, disclosed up front (see the plan this was scoped from for
// the full discussion):
//   - The distribution-only gap being theoretically reachable doesn't
//     guarantee this specific mechanism reaches all of it -- a max-over-
//     span multiplicative term discourages a whole leg, not a sub-span,
//     from a hot layer, and could still leave some of the 27002 units
//     unaddressed or trade overflow at one location for overflow at
//     another (the same interaction-effect risk nv1route's own best-round
//     rollback guards against at the round level, not perfectly at the
//     per-net level within a round).
//   - Two independent history mechanisms (via, wire) now compound,
//     tuned/validated in isolation from each other -- whether they
//     interact well together is untested until the real-benchmark run.
//   - This still cannot reach the 42.4% genuine-aggregate-shortage slice
//     -- if the real result still falls well short of fr5route, that
//     remaining gap is the strongest evidence yet that the 2D-pricing-loop
//     retune (deferred, not attempted here) is the next place to look, not
//     further tuning of this mechanism.
//
// Real result: the first unanimous win over fr5route in this project's
// entire via-cost-aware exploration. Screened on newblue1 alone first
// (default NV2ROUTE_VIA_ROUNDS=60): 22118, already -17.4% vs fr5route's
// own committed 26776 -- the first generation in the fr6route/fr7route/
// nv1route/nv2route lineage to beat it at all. A round-cap sweep followed
// (60 -> 200 -> 400, on newblue1 alone, then all three real benchmarks at
// 200 and 400) to check how much of that was still-improving vs.
// converged: 60->200 bought another -1.1% (22118 -> 21904), 200->400
// bought only -0.37% more (21904 -> 21824) -- real, but sharply
// diminishing, the same shape as the discredited coefficient-tuning
// sweeps this generation was built specifically to move past. Full
// three-benchmark result at NV2ROUTE_VIA_ROUNDS=200/400 (essentially
// equivalent; 200 is nearly as good and roughly half the runtime), all
// legal per `gr_verify` (0 malformed/out-of-bounds/disconnected/
// incomplete/unrouted) and cross-checked exactly against `eval2008.pl`
// on every benchmark:
//
//   benchmark   fr5route (real)   nv2route (real, r=400)   delta
//   adaptec1    93764             75028                     -19.98%
//   newblue1    26776             21824                     -18.49%
//   bigblue1    191976            184922                     -3.67%
//
// **Decision: `gr/nv2route.cpp` is this project's new best real result,
// replacing `gr/fr5route.cpp`.** Unanimous, verified, non-trivial on two
// of three benchmarks; bigblue1's own margin is real but much thinner,
// and none of the three had fully converged even at 400 rounds (all
// still finding new bests on the final rounds) -- diminishing, not
// exhausted. `NV2ROUTE_VIA_ROUNDS=200` (default 60; not the file's own
// implicit default) is the recommended operating point: captures
// essentially all of the measured gain for about half the runtime of
// 400. See `HISTORY_COST_SWEEP.md` Part 30 for the full record,
// including the round-cap sweep's own numbers on all three benchmarks
// and the historical context (five prior generations -- fr6route,
// fr7route, and nv1route's own three knob variants -- all failed to
// beat fr5route before this one did).

// Build:
//     clang++ -std=c++17 -O2 -Wall -Wextra -o nv3route nv3route.cpp
//
// Use:
//     ./nv3route benchmark.gr solution.route
//     ./nv3route --selftest
//
// Environment variables (all optional; every VROUTE_*/KROUTE_*/FR1ROUTE_*/
// FR3ROUTE_*/FR4ROUTE_*/NV2ROUTE_* var below behaves exactly as in
// nv2route.cpp and its own ancestors, since the 2D collapse, MSMV,
// phases, history, and topology construction are unchanged):
//     NV3ROUTE_GIANT_FAST_TIER=0|1  this file's own new mechanism,
//                                 default 1 (enabled) -- 0 excludes giant
//                                 nets from the fast tier's own per-leg
//                                 reroute, reproducing nv2route's exact
//                                 output for direct comparison, the same
//                                 toggle-reproduces-the-parent pattern
//                                 every generation in this lineage uses.
//     NV2ROUTE_VIA_AWARE=0|1       carried over from NV1ROUTE_VIA_AWARE,
//                                 default 1 (enabled) -- 0 bypasses the
//                                 whole negotiation loop and reproduces
//                                 fr5route's exact independent-greedy-
//                                 plus-stitching behavior for direct
//                                 comparison.
//     NV2ROUTE_VIA_WEIGHT=<float>  carried over unchanged from
//                                 NV1ROUTE_VIA_WEIGHT, scales the DP's
//                                 spanCost term relative to wire cost,
//                                 default 1.0.
//     NV2ROUTE_HIST_STEP=<float>, NV2ROUTE_HIST_MODE=add|mult|ratio,
//     NV2ROUTE_HIST_FACTOR=<float>, NV2ROUTE_HIST_STREAK=<int>,
//     NV2ROUTE_HIST_SCALE=flat|overflow, NV2ROUTE_HIST_RELAX=0|1,
//     NV2ROUTE_HIST_RATIO_EXPONENT=<float>,
//     NV2ROUTE_HIST_EXPONENT_ESCALATION=<float>
//                                 the historyVia mechanism's own knobs,
//                                 carried over unchanged in role from
//                                 NV1ROUTE_HIST_*, renamed for this file's
//                                 own functional reads.
//     NV2ROUTE_VIA_ROUNDS=<int>    round cap for the negotiation loop,
//                                 default 60. Carried over from
//                                 NV1ROUTE_VIA_ROUNDS.
//     NV2ROUTE_VIA_PATIENCE=<int>  stop after this many rounds with no
//                                 improvement in best-known total overflow,
//                                 default 20. Carried over from
//                                 NV1ROUTE_VIA_PATIENCE.
//     NV2ROUTE_WIRE_AWARE=0|1      this file's own new mechanism, default 1
//                                 (enabled) -- 0 passes nullptr for both
//                                 historyWire pointers, reproducing
//                                 nv1route's exact output for direct
//                                 comparison, the same toggle-reproduces-
//                                 the-parent pattern every generation in
//                                 this lineage uses.
//     NV2ROUTE_WIRE_HIST_STEP=<float>, NV2ROUTE_WIRE_HIST_MODE=add|mult|ratio,
//     NV2ROUTE_WIRE_HIST_FACTOR=<float>, NV2ROUTE_WIRE_HIST_STREAK=<int>,
//     NV2ROUTE_WIRE_HIST_SCALE=flat|overflow, NV2ROUTE_WIRE_HIST_RELAX=0|1,
//     NV2ROUTE_WIRE_HIST_RATIO_EXPONENT=<float>,
//     NV2ROUTE_WIRE_HIST_EXPONENT_ESCALATION=<float>
//                                 this file's own new historyWire
//                                 mechanism's own knob set, same roles as
//                                 the via ones above, independent WirePrices
//                                 instance.
//     NV2ROUTE_TRACE=1             print each round's overflow and
//                                 accepted/rejected counts to stderr.
//     FR1ROUTE_TWOD_ONLY=1         skips negotiateViaAssignment() entirely,
//                                 reproducing fr4route's exact
//                                 single-layer, zero-via output.
//     FR4ROUTE_EXACT_STEINER=0|1  default 1. See fr4route.cpp's header.
//     FR4ROUTE_EXACT_MAX_PINS=<int>
//                                 default 8. See fr4route.cpp's header.
//     FR3ROUTE_STEINERIZE=0|1     default 1. See fr3route.cpp's header.
//     VROUTE_MSMV=0|1              default 1. See fr1route.cpp's header.
//     VROUTE_EPS=<float>          fast-tier step size epsilon, default 0.02
//     VROUTE_THRESHOLD=<float>    fast-tier early-warning curve start,
//                                 default 0.05 (nv3route's default was 0.2;
//                                 see this file's own header for why it
//                                 changed)
//     VROUTE_POWER=<float>        fast-tier curve escalation power,
//                                 default 1.5 (nv3route's default was 2.5)
//     VROUTE_FAST_ROUNDS=<int>    max phase-A (fast tier) rounds, default 60
//     VROUTE_SLOW_ROUNDS=<int>    max phase-B (slow tier) rounds, default
//                                 150
//     VROUTE_CLEANUP_THRESHOLD=<float>, VROUTE_CLEANUP_PASSES=<int>
//                                 phase A's cleanup pass (defaults 0.5 / 30)
//     VROUTE_MAX_MARGIN=<int>     slow-tier Dijkstra search margin cap,
//                                 default 6
//     VROUTE_TRACE=1              print each round's overflow, the cleanup
//                                 pass's before/after, and phase B's
//                                 accepted/rejected counts, to stderr
//     VROUTE_HIST_STEP=<float>, VROUTE_HIST_MODE=add|mult|ratio,
//     VROUTE_HIST_FACTOR=<float>, VROUTE_HIST_STREAK=<int>,
//     VROUTE_HIST_SCALE=flat|overflow, VROUTE_HIST_RELAX=0|1,
//     VROUTE_HIST_RATIO_EXPONENT=<float>, VROUTE_HIST_EXPONENT_ESCALATION=<float>
//                                 kroute's own history mechanism, unchanged
//                                 -- see kroute.cpp's own header for the
//                                 full derivation of each.
// pd39route: no floating-point contraction in this file (see the header).
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <condition_variable>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <queue>
#include <random>
#include <set>
#include <sstream>
#include <tuple>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <mutex>
#include <optional>
#include <thread>
#include <time.h>
#include <sys/stat.h> // Part 216: inputProblem / outputProblem
#include <unistd.h>   // access()
#ifdef __APPLE__
#include <mach/mach.h>
#include <malloc/malloc.h>
#endif
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "gr_io.h"
#include "g24_io.h"
#include "cut_bound.h" // Part 162: the forced-overflow report
#include "gpu/pattern_kernel.h"
#include "signpost.h"
#include "pd39_settings.h" // Part 215 (2026-11-24): every setting, and the checks on them

using gr_io::Design;
using gr_io::fail;
using gr_io::Net;
using gr_io::Pin;
using gr_io::readGr;
using gr_io::RoutingGrid;

constexpr size_t kGiantNetPins = 1000;
constexpr double kForbiddenPrice = 1e9;

// ---------------------------------------------------------------------------
// Shared: prices, usage, layer plan, cost curve -- identical to nproute's
// and mroute's (which are identical to each other; mroute inherited this
// from nproute unchanged).
// ---------------------------------------------------------------------------

// `histH`/`histV` are the new permanent term this file adds on top of
// hroute's `h`/`v` (lambda, the reactive current-round price): initialized
// to 1.0 (a no-op multiplier) and only ever grown by `updateHistory`, never
// read or written by the per-net-commit code path lambda uses. Keeping them
// in the same struct rather than a parallel one is deliberate -- every call
// site that prices an edge (bestHLayer, bestVLayer, boundedDijkstra) needs
// both terms together, and threading two structs through the same call
// chains that already thread one is a needless chance to pass the wrong
// pair.
// `streakH`/`streakV` count consecutive round-boundary over-capacity
// observations per edge -- reset to 0 the instant an edge reads clear,
// incremented (never decremented, unlike history itself which never
// decreases even across a clear round) whenever it's still over. Added to
// support VROUTE_HIST_STREAK, which gates history growth behind N
// consecutive over-capacity rounds instead of every single one -- see the
// file header's "Growth trigger" section for why this was worth trying:
// the default (N=1) reproduces every prior call site's behavior exactly.
// A single history-growth operation applied to one edge on one round,
// recorded so it can be undone exactly (not just decayed approximately) on
// a later clean round. `multiplicative` distinguishes an additive delta
// (undo: subtract) from a multiplicative factor (undo: divide) -- kroute's
// three inherited growth modes (add/mult/ratio) map onto exactly these two
// undo operations, so one struct covers all of them.
struct HistOp {
  double amountOrFactor;
  bool multiplicative;
};

// pd35route (memory): the LIFO history stacks, kept only for the edges or
// via sites that have one -- a std::vector per element cost 24 bytes on
// every one of tens of millions, used by the few that ever overflow
// (bsg_chip_rank: 2.2 GB of empty vectors; Part 107). Same pushes, pops and
// sizes, so the same history arithmetic.
struct OpStacks {
  std::unordered_map<size_t, std::vector<HistOp>> m;
  void push(size_t i, HistOp op) { m[i].push_back(op); }
  bool empty(size_t i) const {
    if (m.empty()) {
      return true;
    }
    auto it = m.find(i);
    return it == m.end() || it->second.empty();
  }
  size_t size(size_t i) const {
    if (m.empty()) {
      return 0;
    }
    auto it = m.find(i);
    return it == m.end() ? 0 : it->second.size();
  }
  HistOp pop(size_t i) {
    auto it = m.find(i);
    HistOp op = it->second.back();
    it->second.pop_back();
    if (it->second.empty()) {
      m.erase(it);
    }
    return op;
  }
};


// ---------------------------------------------------------------------------
// This file's own new mechanism: collapse the 3D grid to a single 2D plane
// with summed cross-layer capacity, per HISTORY_COST_SWEEP.md Part 9 and
// the ISPD-competitive routers' own architecture (FastRoute, NTHU-Route
// 2.0, NCTU-GR 2.0: "compress the grid graph to an overflow-free 2D
// solution, then assign layers"). `h2dCount`/`v2dCount` size the 2D edge
// arrays; `computeCapH2d`/`computeCapV2d` sum every real layer's capacity
// at a given (x,y) into that one 2D slot. A subtle but load-bearing
// identity used throughout the rest of this file: `g.hIndex(x, y, 0)`
// (layer 0's own 3D index formula, `(0*ny+y)*(nx-1)+x`) already reduces to
// exactly `y*(nx-1)+x` -- the correct 2D index -- so every existing
// `g.hIndex(x, y, l)`/`g.vIndex(x, y, l)` call site in the code inherited
// from vroute works unmodified as long as `l` is always 0, which this
// file's own edits (LayerPlan, boundedDijkstra, multiSourceDijkstra)
// guarantee. No separate 2D index function is introduced; reusing layer
// 0's own formula avoids a second parallel indexing scheme to keep in
// sync with the first.
// ---------------------------------------------------------------------------

size_t h2dCount(const RoutingGrid &g) {
  return static_cast<size_t>(g.ny) * static_cast<size_t>(std::max(g.nx - 1, 0));
}
size_t v2dCount(const RoutingGrid &g) {
  return static_cast<size_t>(std::max(g.ny - 1, 0)) * static_cast<size_t>(g.nx);
}
std::vector<int> computeCapH2d(const RoutingGrid &g) {
  std::vector<int> cap(h2dCount(g), 0);
  for (int l = 0; l < g.nLayers; ++l) {
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x + 1 < g.nx; ++x) {
        cap[g.hIndex(x, y, 0)] += std::max(0, g.hcap[g.hIndex(x, y, l)]);
      }
    }
  }
  return cap;
}
std::vector<int> computeCapV2d(const RoutingGrid &g) {
  std::vector<int> cap(v2dCount(g), 0);
  for (int l = 0; l < g.nLayers; ++l) {
    for (int y = 0; y + 1 < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        cap[g.vIndex(x, y, 0)] += std::max(0, g.vcap[g.vIndex(x, y, l)]);
      }
    }
  }
  return cap;
}

struct Usage {
  std::vector<int> h, v;
  // This file's own new mechanism: 2D-collapsed capacity, computed once
  // per Usage construction and carried alongside live usage so every
  // function that already threads a `Usage` reference (negotiateWire,
  // updateHistory, totalOverflow, netOverflowed, overflowOverUnion) has
  // capacity available without a second grid-like parameter.
  std::vector<int> capH, capV;
  explicit Usage(const RoutingGrid &g)
      : h(h2dCount(g), 0), v(v2dCount(g), 0), capH(computeCapH2d(g)), capV(computeCapV2d(g)) {}
};

// This file's own mechanism: which pricing model every 2D wire-edge cost
// reads (see the file header). kLambda is the inherited nv11route model,
// byte for byte; kPresentDemand is NTHU-Route 2.0's.
enum class CostModel { kLambda, kPresentDemand, kRefine };

struct CostSettings {
  CostModel model = CostModel::kLambda; // route()'s default; main() defaults to pd
  double wlFloor = 0.0;                 // PD1ROUTE_WL_FLOOR: WL term = max(factor, floor)
};

// NTHU-Route 2.0's per-iteration wirelength weight (Construct_2d_tree.cpp):
// 1 - exp(-5 exp(-0.1 iter)). ~0.989 at iter 1, ~0.49 at 20, ~0.033 at 50.
// pd39route: exp, log and pow from IEEE basic operations only (+ - * /,
// floor, frexp, ldexp -- each exactly specified by IEEE 754 / C), so every
// platform computes the same bits. Accuracy: within a few units in the last
// place of a good libm (self-tested).
// Runs a cleanup function from a destructor. An exception leaving a destructor ends the program, so catch it and say so on stderr
// (never silently): what was being written, and why. Used by the three trace writers that flush as a scope ends (R4, 2026-12-17).
// Returns whether the flush completed. `warn` false is for the self-test: the warning's text names the exception, which differs between
// the Linux and macOS standard libraries, and CI compares the self-test's output across the two.
static bool guardedFlush(const std::function<void()> &f, const char *what, bool warn = true) noexcept {
  try {
    f();
    return true;
  } catch (const std::exception &e) {
    if (warn) {
      std::fprintf(stderr, "warning: could not write %s: %s\n", what, e.what());
    }
  } catch (...) {
    if (warn) {
      std::fprintf(stderr, "warning: could not write %s\n", what);
    }
  }
  return false;
}

namespace detmath {
inline double exp(double x) {
  if (x != x) {
    return x;
  }
  if (x > 709.782712893384) {
    return std::numeric_limits<double>::infinity();
  }
  if (x < -745.1332191019412) {
    return 0.0;
  }
  const double ln2hi = 6.93147180369123816490e-01, ln2lo = 1.90821492927058770002e-10;
  double kd = std::floor(x * 1.44269504088896338700e+00 + 0.5);
  double r = (x - kd * ln2hi) - kd * ln2lo; // |r| <= ~0.347; kd * ln2hi is exact
  double p = 1.0 / 6227020800.0;            // Taylor series to r^13, Horner's rule
  const double coef[] = {1.0 / 479001600.0, 1.0 / 39916800.0, 1.0 / 3628800.0, 1.0 / 362880.0, 1.0 / 40320.0,
                         1.0 / 5040.0,      1.0 / 720.0,      1.0 / 120.0,      1.0 / 24.0,      1.0 / 6.0,
                         0.5,               1.0,              1.0};
  for (double c : coef) {
    p = p * r + c;
  }
  return std::ldexp(p, static_cast<int>(kd));
}
inline double log(double x) {
  if (x != x || x < 0.0) {
    return std::numeric_limits<double>::quiet_NaN();
  }
  if (x == 0.0) {
    return -std::numeric_limits<double>::infinity();
  }
  if (x == std::numeric_limits<double>::infinity()) {
    return x;
  }
  int e = 0;
  double m = std::frexp(x, &e); // x = m * 2^e, m in [0.5, 1)
  if (m < 0.70710678118654752440) {
    m *= 2.0;
    --e;
  }
  double s = (m - 1.0) / (m + 1.0), s2 = s * s, sum = 0.0; // |s| <= 0.1716
  for (int k = 23; k >= 3; k -= 2) {                       // log m = 2 atanh(s) = 2 (s + s^3/3 + ... + s^23/23)
    sum = (sum + 1.0 / k) * s2;
  }
  double lm = 2.0 * s + 2.0 * s * sum;
  return static_cast<double>(e) * 1.90821492927058770002e-10 + lm + static_cast<double>(e) * 6.93147180369123816490e-01;
}
inline double pow(double x, double y) {
  if (y == std::floor(y) && std::fabs(y) <= 64.0) { // integer powers by squaring
    long long n = static_cast<long long>(std::fabs(y));
    double r = 1.0, b = x;
    while (n) {
      if (n & 1) {
        r *= b;
      }
      b *= b;
      n >>= 1;
    }
    return y < 0 ? 1.0 / r : r;
  }
  if (x == 0.0) {
    return y > 0 ? 0.0 : std::numeric_limits<double>::infinity();
  }
  return exp(y * log(x));
}
} // namespace detmath

double pdFactorForIter(int iter) { return 1.0 - detmath::exp(-5.0 * detmath::exp(-0.1 * iter)); }

struct Prices {
  std::vector<double> h, v;
  std::vector<double> histH, histV;
  std::vector<int> streakH, streakV;
  // Per-edge LIFO stack of every still-"active" growth operation -- see
  // this file's header for why a stack (not just a running total) is
  // required: VROUTE_HIST_RELAX pops and undoes exactly one entry, in
  // reverse order, on each clean round, so an edge dirty for N rounds
  // needs exactly N consecutive clean rounds to fully return to baseline.
  // Empty for almost every edge (only edges that have ever gone over
  // capacity accumulate entries), so the memory cost is proportional to
  // actual congestion, not grid size.
  OpStacks histOpsH, histOpsV; // pd35route: sparse (see OpStacks)
  explicit Prices(const RoutingGrid &g)
      : h(h2dCount(g), 1.0), v(v2dCount(g), 1.0), histH(h2dCount(g), 1.0), histV(v2dCount(g), 1.0),
        streakH(h2dCount(g), 0), streakV(v2dCount(g), 0) {}

  // This file's own mechanism: present-demand pricing state. Unused (and
  // left empty) under kLambda. `live` points at route()'s one Usage object,
  // so every cost read sees demand as of this instant -- a net ripped off
  // an edge makes it cheaper at once, no price to decay. pdHist counts the
  // round boundaries at which the edge was overflowed, starting at 1
  // (NTHU's Edge_2d::history). Invariant: pdHist <= pdIter, because each
  // round boundary raises pdHist by at most 1 and pdIter by exactly 1 --
  // it is what keeps pdShrink above 1/3 (see presentDemandCost).
  CostModel model = CostModel::kLambda;
  const Usage *live = nullptr;
  std::vector<int> pdHistH, pdHistV;
  int pdIter = 1;
  double pdFactor = pdFactorForIter(1);
  double pdWlFloor = 0.0;
  // Self-test hook only: >= 0 replaces heuristicScale()'s answer, so a
  // test can show what an inadmissible (unscaled) heuristic does.
  double heuristicScaleOverride = -1.0;
  // pd22route: virtual capacity. When set (the region stage only), the
  // present-demand cost prices edge e against virtualCap(cap, red[e]).
  const std::vector<int> *vredH = nullptr, *vredV = nullptr;
  // pd39route (Part 135): the region stage's Lagrangian multipliers (PD39ROUTE_REGION_LAGRANGE), one per
  // 2D edge, added as lambda x demand to the present-demand cost; null = none (the cost unchanged).
  const std::vector<double> *lagH = nullptr, *lagV = nullptr;
  // Part 144: the region stage's route-change damping (PD39ROUTE_REGION_DAMP). While a net is rerouted, an
  // edge whose stamp equals incStamp is on the net's previous route, and the congestion part of its cost (all
  // but the WL term, which floors the heuristic) is multiplied by 1 - incBeta. Null = off.
  const std::vector<uint32_t> *incH = nullptr, *incV = nullptr;
  uint32_t incStamp = 0;
  double incBeta = 0;
  // Part 179: the region stage's over-capacity cost (PD39ROUTE_REGION_OVER, portfolio key over=). >= 0: the demand
  // the present-demand cost reads is capped at capacity + floor(overSlack x capacity) (see overClampDemand); < 0 = off.
  double overSlack = -1;
};

// `threshold` is a parameter, not a fixed static lookup, specifically so
// the cleanup pass can price nets against a more relaxed curve than normal
// routing uses -- matching nproute.cpp's actual current architecture
// (which grew this parameter to support round-scheduling experiments that
// didn't pan out, but the parameter itself is exactly what a relaxed
// cleanup pass needs).
// Defaults changed from nv3route's 2.5/0.2 to 1.5/0.05 -- this file's own
// joint-mechanism result (header below): retuning these two coefficients
// on top of nv3route's already-committed giant-fast-tier mechanism, not
// merely reproducing nv2route's Part 33 coefficient sweep (which never
// coexisted with the giant-fast-tier win and reversed to net-zero at the
// real round budget). Both values are still overridable via VROUTE_POWER/
// VROUTE_THRESHOLD for further tuning; VROUTE_POWER=2.5 VROUTE_THRESHOLD=0.2
// reproduces nv3route's own exact curve.
double priceExponentTerm(double usage, double cap, double threshold) {
  static const double power = [] {
    const char *p = settings::get("VROUTE_POWER");
    return p ? settings::realValue("VROUTE_POWER", p) : 1.5;
  }();
  if (threshold >= 1.0) {
    return std::max(0.0, usage / cap - 1.0);
  }
  double ratio = usage / cap;
  double r = std::max(0.0, (ratio - threshold) / (1.0 - threshold));
  return detmath::pow(r, power);
}

double defaultThreshold() {
  static const double threshold = [] {
    const char *t = settings::get("VROUTE_THRESHOLD");
    return t ? settings::realValue("VROUTE_THRESHOLD", t) : 0.05;
  }();
  return threshold;
}

// `hist` multiplies the whole present-congestion cost (base wirelength
// included), not just the lambda*amount term -- see the file header for
// why: an edge with a permanent history penalty needs to look expensive
// to pass through at all, not merely more expensive to add usage to,
// otherwise a net with slack elsewhere still has no reason to avoid a
// zero-marginal-cost pass through a historically bad edge. `hist` is 1.0
// (a no-op) for every edge that has never sat over capacity at a round
// boundary, so this is exactly hroute's edgeCost when history is unused.
double edgeCost(double lambda, double hist, int amount) { return hist * (1.0 + lambda * amount); }

// This file's own mechanism: NTHU-Route 2.0's edge cost
// (Congestion.cpp, pre_evaluate_congestion_cost_all, HISTORY_COST branch):
//   cong = (demand + inc) / (cap * (1 - (hist - 1) / (iter * (1.5 + 3 factor))))
//   cost = WL + hist * cong^5
// `inc` is one more net: `amount` (width + spacing) in this project's raw
// capacity units, where NTHU counts nets against cap/2 tracks -- the same
// ratio. The shrink term is NTHU's overflow prediction: an edge overflowed
// for many iterations looks fuller than it is. With pdHist <= pdIter (see
// Prices) the shrink is > 1 - 1/1.5 = 1/3, so kPdMinShrink never binds in a
// real run; it is there so a broken invariant degrades to a large finite
// cost instead of a division by zero or a negative "congestion". Zero or
// negative capacity (a .gr reduced-capacity adjustment) -> kForbiddenPrice,
// the same deterrent negotiateWire gives such an edge.
constexpr double kPdMinShrink = 1.0 / 3.0;

double pdShrink(int hist, int iter, double factor) {
  double s = 1.0 - static_cast<double>(hist - 1) /
                       (static_cast<double>(std::max(1, iter)) * (1.5 + 3.0 * factor));
  return std::max(kPdMinShrink, s);
}

double presentDemandCost(long long demand, int cap, int amount, int hist, int iter, double factor,
                         double wl) {
  if (cap <= 0) {
    return kForbiddenPrice;
  }
  double cong = static_cast<double>(demand + amount) /
                (static_cast<double>(cap) * pdShrink(hist, iter, factor));
  // pd2route: cong^5 by multiplication. pd1route called std::pow here, in
  // every edge relaxation; its screens ran 3.2-3.8x slower than lambda
  // pricing (HISTORY_COST_SWEEP.md Part 59). Agrees with std::pow to a few
  // ulps (testPdCongPowerByMultiplicationMatchesPow), so pd results differ
  // from pd1route's only in the last bits.
  double c2 = cong * cong;
  return std::min(kForbiddenPrice, wl + hist * (c2 * c2 * cong));
}

// The WL term: NTHU sets WL_Cost = factor each iteration. PD1ROUTE_WL_FLOOR
// (default 0 = NTHU exactly) keeps it from decaying below a floor.
double pdWl(const Prices &pr) { return std::max(pr.pdFactor, pr.pdWlFloor); }

// The single seam every 2D wire-edge cost goes through (fast-tier layer
// choice, both slow-tier searches).
// pd4route: NTHU-Route 2.0's refinement cost (Congestion.cpp, the
// MADEOF_COST branch; Post_processing.cpp): an edge that is already full --
// one more net would overflow it -- costs 1, any other edge costs nothing.
// Here "nothing" is kRefineEps, a length tie-break (NTHU breaks ties by
// full-edge distance, then bends) small enough that no path inside any
// search box can trade a full edge for length: 1e-5 * (324 * 324 tiles) ~ 1.
// Zero or negative capacity counts as full.
constexpr double kRefineEps = 1e-5;
double refineCost(long long demand, int cap, int amount) {
  return (cap <= 0 || demand + amount > cap) ? 1.0 : kRefineEps;
}

// pd22route: the capacity the present-demand cost prices against when
// virtual capacity is on: `red` capacity units less, but never below half
// the real capacity (rounded up), so a reduced edge is dearer, never
// forbidden. Zero or negative capacity is returned unchanged (it stays
// kForbiddenPrice in presentDemandCost).
int virtualCap(int cap, int red) {
  if (cap <= 0 || red <= 0) {
    return cap;
  }
  return std::max(cap - red, (cap + 1) / 2);
}

// Part 179 (BEST_RESULTS_PLAN.md B1): the over-capacity cost. The ISPD 2008 score charges every unit beyond
// capacity the same, wherever it lands, but cong^5 charges an edge 50 units over far more than a just-full one,
// so the present-demand cost pushes nets off edges that stay over capacity whatever happens (newblue3: >= 26264 of
// its overflow is forced, Part 91) onto detours that overflow other edges. With slack s >= 0 the cost reads demand
// capped at capacity + floor(s x capacity): at s = 0 one more net on any full or over-full edge costs what it
// costs on a just-full one -- one more unit of overflow, as the score sees it; larger s keeps cong^5's gradient up
// to that much excess. The history term still multiplies it, so an edge over capacity round after round stays
// dear. `cap` is the real capacity (overflow is scored against it); s < 0 or cap <= 0 leaves demand unchanged.
long long overClampDemand(long long demand, int cap, double slack) {
  if (slack < 0 || cap <= 0) {
    return demand;
  }
  const long long lim = static_cast<long long>(cap) + static_cast<long long>(std::floor(slack * cap));
  return std::min(demand, lim);
}

// pd34route: the score-aware 2D cost (see the file header).
struct Score2D {
  bool on = false;
  bool hist = true;
  double w = 5;                     // mean overflow weight of the routing layers
  std::vector<double> wlH, wlV;     // unitLength x pitch, per 2D edge
  std::vector<double> capH, capV;   // summed real capacity (tracks)
  std::vector<int> nH, nV;          // routable layers (capacity > 0.001)
  double minWl = 1;                 // the A* scale
};
Score2D gScore2D;

double score2dMarginal(double C, int n, double w, long long D, int amount) {
  if (n <= 0) {
    // every layer blocked: the evaluator's zero-capacity loss, exp(0.75 x 2d)
    double a = detmath::exp(std::min(700.0, 0.75 * static_cast<double>(D + amount)));
    double b = D > 0 ? detmath::exp(std::min(700.0, 0.75 * static_cast<double>(D))) : 0.0;
    return std::min(kForbiddenPrice, w * (a - b));
  }
  double before = 0.5 * (static_cast<double>(D) / 2.0 - C) / n;
  double after = 0.5 * (static_cast<double>(D + amount) / 2.0 - C) / n;
  return std::min(kForbiddenPrice, n * w * (detmath::exp(std::min(700.0, after)) - detmath::exp(std::min(700.0, before))));
}

double score2dCost(double wl, double C, int n, double w, long long D, int amount, int hist) {
  return std::min(kForbiddenPrice, wl + (gScore2D.hist ? hist : 1) * score2dMarginal(C, n, w, D, amount));
}

// Part 210: PD39ROUTE_PRICE_SEED=<file>[,scale] -- fixed per-edge prices added to the present-demand cost from the
// start of the run (every stage that prices wire by present demand: the slow tier, the region stage, the fallback's
// stages), as scale x price x amount, the way the region stage's Lagrangian multipliers are (Part 135). The file
// comes from gr/hotspot_cg.py --prices-out: the edge prices at which the hotspot program's best mix clears the
// window (its duals) -- the router is sent back to route the whole design again under the prices a solved window
// says it needs, rather than repairing a finished route. One line per 2D edge: "H x y price" (the edge from tile
// (x, y) to (x + 1, y)) or "V x y price" ((x, y) to (x, y + 1)); '#' lines are comments; an edge not listed has 0.
// Prices are >= 0, so the A* heuristic and the two-ended search's potentials stay admissible and consistent.
std::vector<float> gSeedH, gSeedV; // empty: off
// Part 210: PD39ROUTE_REGION_ROUND0=over -- the region stage's round 0 reroutes only the nets on over-capacity edges, as
// every later round does, instead of every net with wire in the box (all, the default). For a start that is already
// a negotiated answer (PD3ROUTE_LA_FROM: the hotspot program's rounded mix), so the stage rounds it rather than
// ripping it up: round 0's blanket reroute took newblue1's 22 to 5388 (2026-11-15).
bool gRegionRound0Over = false;
double gSeedScale = 1.0;
bool loadPriceSeed(const std::string &path, const RoutingGrid &g, std::vector<float> &h, std::vector<float> &v,
                   size_t &listed, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  h.assign(static_cast<size_t>(g.ny) * std::max(0, g.nx - 1), 0.0f);
  v.assign(static_cast<size_t>(std::max(0, g.ny - 1)) * g.nx, 0.0f);
  listed = 0;
  std::string line;
  size_t lineNo = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    std::string dir, extra;
    long long x = -1, y = -1;
    double p = 0;
    bool ok = static_cast<bool>(ls >> dir >> x >> y >> p) && !(ls >> extra) && std::isfinite(p) && p >= 0 && p <= 1e6 &&
              (dir == "H" || dir == "V");
    if (ok && dir == "H") {
      ok = x >= 0 && x + 1 < g.nx && y >= 0 && y < g.ny;
    }
    if (ok && dir == "V") {
      ok = x >= 0 && x < g.nx && y >= 0 && y + 1 < g.ny;
    }
    if (!ok) {
      err = path + ":" + std::to_string(lineNo) + ": expected 'H|V <x> <y> <price in [0, 1e6]>' on the grid, got '" +
            line + "'";
      return false;
    }
    if (dir == "H") {
      h[g.hIndex(static_cast<int>(x), static_cast<int>(y), 0)] = static_cast<float>(p);
    } else {
      v[g.vIndex(static_cast<int>(x), static_cast<int>(y), 0)] = static_cast<float>(p);
    }
    ++listed;
  }
  return true;
}
std::atomic<long long> gSeedReads{0}; // trace: reads that paid a seeded price (see countRead)
std::atomic<bool> gSeedAny{false};
thread_local unsigned gSeedLocal = 0;
// A trace counter bumped on a hot path (Part 268): one shared atomic on every read makes the threads contend, so each
// thread counts privately and adds whole blocks of 1024; `any` records that at least one read happened (a load of a
// line nobody writes after the first store). countTotal: the blocks counted, or 1 if a read happened but no block
// filled -- evidence the mechanism acted, not an exact count.
inline void countRead(std::atomic<long long> &n, std::atomic<bool> &any, unsigned &local) {
  if (!any.load(std::memory_order_relaxed)) {
    any.store(true, std::memory_order_relaxed);
  }
  if (++local == 1024) {
    n.fetch_add(1024, std::memory_order_relaxed);
    local = 0;
  }
}
inline long long countTotal(const std::atomic<long long> &n, const std::atomic<bool> &any) {
  const long long v = n.load();
  return v > 0 ? v : (any.load() ? 1 : 0);
}

// Part 266: capacity reserved for detailed routing by pin density (PD39ROUTE_PIN_RESERVE=alpha[,p0]; ISPD 2008 only;
// idea #16 of recaps/unexplored-2026-11-26.md, after SPRoute 2.0's soft capacity). Each tile's pin density is the
// number of nets with a pin in it; a 2D edge between tiles a and b is priced against its capacity less
// alpha x max(0, (p_a + p_b) / 2 - p0) tracks (one track = 1 + the first layer's spacing, as the virtual capacity
// counts it), with virtualCap's floor (never below half the real capacity). Price only: overflow, the history
// term and every stop and keep rule still read the real capacity. Reaches every present-demand stage (pattern,
// slow tier, region, reclaim); refinement and layer assignment price on their own.
std::vector<int> gPinResH, gPinResV; // capacity units reserved per 2D edge; empty: off
double gPinResAlpha = 0, gPinResP0 = 0;
std::atomic<long long> gPinResReads{0}; // trace: reads priced against a reserved capacity (see countRead)
std::atomic<bool> gPinResAny{false};
thread_local unsigned gPinResLocal = 0;
double gPinResUnit = 2; // capacity units per track the reservation was counted in (1 + spacing of layer 1)
// The 2024 / 2025 score-aware cost counts capacity C in tracks; `red` is in units of gPinResUnit per track. Never below
// half of C (virtualCap's rule); zero capacity stays zero.
double pinResCapTracks(double C, int red, double unit) {
  if (red <= 0 || !(C > 0)) {
    return C;
  }
  return std::max(C - static_cast<double>(red) / unit, 0.5 * C);
}
// Fills h / v (2D edges) from the nets' pins; returns the number of edges with a reservation. maxRed: the largest.
size_t buildPinReserve(const RoutingGrid &g, const std::vector<Net> &nets, double alpha, double p0,
                       std::vector<int> &h, std::vector<int> &v, int &maxRed) {
  const size_t nx = static_cast<size_t>(std::max(0, g.nx)), ny = static_cast<size_t>(std::max(0, g.ny));
  std::vector<int> dens(nx * ny, 0);
  std::vector<size_t> tiles;
  for (const Net &n : nets) {
    tiles.clear();
    for (const Pin &p : n.pins) {
      tiles.push_back(static_cast<size_t>(p.y) * nx + static_cast<size_t>(p.x));
    }
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    for (size_t t : tiles) {
      ++dens[t];
    }
  }
  const double unit = 1.0 + (g.minSpacing.empty() ? 0 : g.minSpacing[0]);
  gPinResUnit = unit;
  auto red = [&](size_t a, size_t b) {
    const double excess = std::max(0.0, 0.5 * (dens[a] + dens[b]) - p0);
    return static_cast<int>(std::min(1e9, std::floor(alpha * excess * unit + 0.5)));
  };
  h.assign(ny * (nx > 0 ? nx - 1 : 0), 0);
  v.assign((ny > 0 ? ny - 1 : 0) * nx, 0);
  size_t edges = 0;
  maxRed = 0;
  for (size_t y = 0; y < ny; ++y) {
    for (size_t x = 0; x + 1 < nx; ++x) {
      const int r = red(y * nx + x, y * nx + x + 1);
      h[g.hIndex(static_cast<int>(x), static_cast<int>(y), 0)] = r;
      edges += r > 0;
      maxRed = std::max(maxRed, r);
    }
  }
  for (size_t y = 0; y + 1 < ny; ++y) {
    for (size_t x = 0; x < nx; ++x) {
      const int r = red(y * nx + x, (y + 1) * nx + x);
      v[g.vIndex(static_cast<int>(x), static_cast<int>(y), 0)] = r;
      edges += r > 0;
      maxRed = std::max(maxRed, r);
    }
  }
  return edges;
}

// Part 212: PD39ROUTE_SKIP_GIANT=1 (ISPD 2008 only) -- the nets the contest exempts from routing (more than
// kGiantNetPins = 1000 pins; gr_verify and eval2008.pl skip them when their route is empty) are dropped from the design
// right after it is read: never routed, never charged, never written. The router has routed them since its first
// generation (Part 36 found them the worst or second-worst overflow offender on every benchmark it ranked, and made
// them negotiate). NTHU-Route 2.0 leaves them out, and its 2D routes, finished by this router's late stages, took
// bigblue4 to 136 against our 196 (2026-11-16). The ids of the dropped nets: a PD3ROUTE_LA_FROM route that still holds
// them has those blocks skipped.
std::set<long long> gSkippedIds;
size_t dropGiantNets(Design &d, std::set<long long> &ids) {
  ids.clear();
  for (const Net &n : d.nets) {
    if (n.pins.size() > kGiantNetPins) {
      ids.insert(n.id);
    }
  }
  d.nets.erase(std::remove_if(d.nets.begin(), d.nets.end(),
                              [](const Net &n) { return n.pins.size() > kGiantNetPins; }),
               d.nets.end());
  return ids.size();
}

// pd38route: a batched slow-tier worker's own usage copy (null: pr.live).
thread_local const Usage *gLiveOverride = nullptr;
inline const Usage *liveOf(const Prices &pr) { return gLiveOverride ? gLiveOverride : pr.live; }

double wireCostH(const Prices &pr, size_t e, int amount) {
  const Usage *lv = liveOf(pr);
  if (pr.model == CostModel::kRefine) {
    return refineCost(lv->h[e], lv->capH[e], amount);
  }
  if (pr.model == CostModel::kLambda) {
    return edgeCost(pr.h[e], pr.histH[e], amount);
  }
  if (gScore2D.on) {
    double C = gScore2D.capH[e];
    if (!gPinResH.empty() && gPinResH[e] > 0) { // Part 269: the pin-density reservation on the 2024 / 2025 cost
      C = pinResCapTracks(C, gPinResH[e], gPinResUnit);
      countRead(gPinResReads, gPinResAny, gPinResLocal);
    }
    return score2dCost(gScore2D.wlH[e], C, gScore2D.nH[e], gScore2D.w, lv->h[e], amount,
                       pr.pdHistH[e]);
  }
  int red = pr.vredH ? (*pr.vredH)[e] : 0;
  if (!gPinResH.empty() && gPinResH[e] > 0) { // Part 266: the pin-density reservation
    red += gPinResH[e];
    countRead(gPinResReads, gPinResAny, gPinResLocal); // trace (per-thread blocks)
  }
  int cap = virtualCap(lv->capH[e], red);
  const long long d = pr.overSlack < 0 ? lv->h[e] : overClampDemand(lv->h[e], lv->capH[e], pr.overSlack); // Part 179
  const double c = presentDemandCost(d, cap, amount, pr.pdHistH[e], pr.pdIter, pr.pdFactor, pdWl(pr));
  double t = pr.lagH ? c + (*pr.lagH)[e] * amount : c;
  if (!gSeedH.empty() && gSeedH[e] > 0.0f) { // Part 210: the price seed
    t = std::min(kForbiddenPrice, t + gSeedScale * gSeedH[e] * amount);
    countRead(gSeedReads, gSeedAny, gSeedLocal); // trace (Part 268: per-thread blocks)
  }
  if (pr.incH && (*pr.incH)[e] == pr.incStamp) { // Part 144: damping on the net's previous route
    const double wl = pdWl(pr);
    return wl + (1.0 - pr.incBeta) * (t - wl);
  }
  return t;
}
double wireCostV(const Prices &pr, size_t e, int amount) {
  const Usage *lv = liveOf(pr);
  if (pr.model == CostModel::kRefine) {
    return refineCost(lv->v[e], lv->capV[e], amount);
  }
  if (pr.model == CostModel::kLambda) {
    return edgeCost(pr.v[e], pr.histV[e], amount);
  }
  if (gScore2D.on) {
    double C = gScore2D.capV[e];
    if (!gPinResV.empty() && gPinResV[e] > 0) { // Part 269: the pin-density reservation on the 2024 / 2025 cost
      C = pinResCapTracks(C, gPinResV[e], gPinResUnit);
      countRead(gPinResReads, gPinResAny, gPinResLocal);
    }
    return score2dCost(gScore2D.wlV[e], C, gScore2D.nV[e], gScore2D.w, lv->v[e], amount,
                       pr.pdHistV[e]);
  }
  int red = pr.vredV ? (*pr.vredV)[e] : 0;
  if (!gPinResV.empty() && gPinResV[e] > 0) { // Part 266: the pin-density reservation
    red += gPinResV[e];
    countRead(gPinResReads, gPinResAny, gPinResLocal); // trace (per-thread blocks)
  }
  int cap = virtualCap(lv->capV[e], red);
  const long long d = pr.overSlack < 0 ? lv->v[e] : overClampDemand(lv->v[e], lv->capV[e], pr.overSlack); // Part 179
  const double c = presentDemandCost(d, cap, amount, pr.pdHistV[e], pr.pdIter, pr.pdFactor, pdWl(pr));
  double t = pr.lagV ? c + (*pr.lagV)[e] * amount : c;
  if (!gSeedV.empty() && gSeedV[e] > 0.0f) { // Part 210: the price seed
    t = std::min(kForbiddenPrice, t + gSeedScale * gSeedV[e] * amount);
    countRead(gSeedReads, gSeedAny, gSeedLocal); // trace (Part 268: per-thread blocks)
  }
  if (pr.incV && (*pr.incV)[e] == pr.incStamp) { // Part 144: damping on the net's previous route
    const double wl = pdWl(pr);
    return wl + (1.0 - pr.incBeta) * (t - wl);
  }
  return t;
}

// A* multiplies its Manhattan heuristic by a lower bound on any one edge's
// cost, which keeps it admissible and consistent. kLambda: every edge costs
// hist * (1 + lambda * amount) >= 1, so 1.0 -- exactly the inherited
// heuristic (x * 1.0 == x in IEEE arithmetic, so byte parity holds).
// kPresentDemand: cost = wl + hist * cong^5 > wl (hist >= 1, cong > 0), and
// kForbiddenPrice >= wl, so the WL term. It decays toward 0 as the factor
// does, and A* degrades toward plain Dijkstra with it -- the runtime price
// of NTHU's schedule, measured rather than assumed away.
double heuristicScale(const Prices &pr) {
  if (pr.heuristicScaleOverride >= 0.0) {
    return pr.heuristicScaleOverride;
  }
  if (pr.model == CostModel::kRefine) {
    return kRefineEps; // every refinement edge costs >= kRefineEps
  }
  if (pr.model == CostModel::kPresentDemand && gScore2D.on) {
    return gScore2D.minWl; // pd34route: every score edge costs >= its wl >= the smallest
  }
  return pr.model == CostModel::kLambda ? 1.0 : pdWl(pr);
}

void configureCostModel(Prices &pr, const Usage &u, const CostSettings &cs) {
  pr.model = cs.model;
  pr.pdWlFloor = cs.wlFloor;
  if (cs.model == CostModel::kPresentDemand) {
    pr.live = &u;
    pr.pdHistH.assign(u.h.size(), 1);
    pr.pdHistV.assign(u.v.size(), 1);
    pr.pdIter = 1;
    pr.pdFactor = pdFactorForIter(1);
  }
}

// Round boundary under kPresentDemand (called right after updateHistory at
// all three of route()'s round boundaries; a no-op under kLambda): every
// edge overflowed in the settled state gains 1 history, then the iteration
// counter and its WL factor advance. NTHU's pre_evaluate_congestion_cost
// does the same at the start of each iteration.
// pd39route (Part 135): one subgradient step of the region stage's Lagrangian multipliers -- each edge's
// lambda moves by alpha x its relative excess, (usage - capacity) / capacity, and never below 0: it grows
// while the edge stays over capacity and gives the price back once nets leave it (unlike the history
// term, which only grows). LMgr reached zero on newblue1 with multipliers (BEST_RESULTS_PLAN.md B3).
void advanceLagrange(std::vector<double> &lam, const std::vector<int> &use, const std::vector<int> &cap,
                     double alpha) {
  for (size_t i = 0; i < lam.size(); ++i) {
    const double excess = static_cast<double>(use[i] - cap[i]) / static_cast<double>(std::max(1, cap[i]));
    lam[i] = std::max(0.0, lam[i] + alpha * excess);
  }
}

void advancePresentDemand(Prices &pr, const Usage &u) {
  if (pr.model != CostModel::kPresentDemand) {
    return;
  }
  for (size_t i = 0; i < u.h.size(); ++i) {
    if (u.h[i] > u.capH[i]) {
      ++pr.pdHistH[i];
    }
  }
  for (size_t i = 0; i < u.v.size(); ++i) {
    if (u.v[i] > u.capV[i]) {
      ++pr.pdHistV[i];
    }
  }
  ++pr.pdIter;
  pr.pdFactor = pdFactorForIter(pr.pdIter);
}

// Parses PD1ROUTE_COST (pd | lambda; unset = pd) and PD1ROUTE_WL_FLOOR (a
// finite number >= 0; unset = 0). Fails loudly on anything else.
// pd39route (Part 133): "a,b,c" -> {a, b, c}; every entry a finite number.
bool parseDoubleList(const char *v, std::vector<double> &out) {
  out.clear();
  if (!v || !*v) {
    return false;
  }
  const char *p = v;
  while (true) {
    char *end = nullptr;
    double x = std::strtod(p, &end);
    if (end == p || !std::isfinite(x)) {
      return false;
    }
    out.push_back(x);
    if (*end == '\0') {
      return true;
    }
    if (*end != ',') {
      return false;
    }
    p = end + 1;
  }
}

bool parseCostSettings(const char *model, const char *floor, CostSettings &out, std::string &err) {
  CostSettings c;
  c.model = CostModel::kPresentDemand;
  if (model) {
    std::string m(model);
    if (m == "pd") {
      c.model = CostModel::kPresentDemand;
    } else if (m == "lambda") {
      c.model = CostModel::kLambda;
    } else {
      err = "PD1ROUTE_COST must be pd or lambda (got '" + m + "')";
      return false;
    }
  }
  if (floor) {
    char *end = nullptr;
    double f = std::strtod(floor, &end);
    if (end == floor || *end != '\0' || !std::isfinite(f) || f < 0.0) {
      err = std::string("PD1ROUTE_WL_FLOOR must be a finite number >= 0 (got '") + floor + "')";
      return false;
    }
    c.wlFloor = f;
  }
  out = c;
  return true;
}

// The permanent term itself. `usage` must be the settled, whole-grid usage
// snapshot at a round boundary -- never a mid-round, single-net delta, or
// this stops meaning "has this edge been over capacity for a while" and
// starts meaning something round-schedule-dependent and noisy. Called once
// per round (see the three call sites in route()): after phase A's fast
// tier, after the cleanup pass, and after each phase B slow-tier round.
//
// Zero (or negative, from a malformed .gr adjustment) capacity edges are
// skipped outright, same as negotiateWire's own kForbiddenPrice branch --
// they are already maximally deterred, and "usage_e / capacity_e" is
// exactly the kind of division CLAUDE.md's arithmetic-edge-case section
// warns about when capacity_e == 0. There is no division here (a plain
// usage > capacity comparison), but the *reason* to skip is the same one:
// nothing meaningful to accumulate against an edge that was never usable
// in the first place. See testHistoryIgnoresZeroCapacityEdges.
enum class HistMode { kAdditive, kMultiplicative, kRatio };

constexpr double kHistoryCap = 1e6; // defensive ceiling; never reached in
                                     // practice at realistic round counts,
                                     // but a formula that can only grow
                                     // needs a stated bound per this
                                     // project's own arithmetic-edge-case
                                     // discipline, the same reasoning
                                     // negotiateWire's kForbiddenPrice
                                     // clamp already applies to lambda.

// `streakThreshold` (VROUTE_HIST_STREAK, default 1): an edge must be over
// capacity for this many *consecutive* round boundaries before growth is
// applied at all -- not merely "was over capacity this round," which is
// what every call site did before this parameter existed. Threshold 1
// reproduces that exact prior behavior (every over-capacity round grows
// immediately), so this is a strict generalization, never a behavior
// change at its default. Below threshold, the streak counter still
// advances -- it just doesn't unlock growth yet.
//
// `scaleByOverflow` (VROUTE_HIST_SCALE=overflow): instead of a flat step
// (or a flat factor) applied uniformly to every over-capacity edge
// regardless of how far over it is, scale by the current round's
// usage/capacity ratio -- an edge at 3x capacity accumulates history three
// times as fast as one just barely over. This is the one asymmetry between
// history's update and lambda's own: lambda already scales with
// usage/capacity via priceExponentTerm; history previously did not. Ratio
// is computed from THIS round's usage even when growth is gated by a
// multi-round streak, matching "how bad is it right now that finally
// triggered growth," not an average over the streak.
// `relaxEnabled` (VROUTE_HIST_RELAX, default true): when an edge is over
// capacity, the growth applied this round is pushed onto that edge's
// histOps stack as well as applied to histH -- exactly what was applied,
// not the nominal step/factor, so a clamp against kHistoryCap still undoes
// cleanly. When an edge is *not* over capacity and its stack is non-empty,
// the single most-recently-pushed operation is popped and undone (additive:
// subtract; multiplicative: divide), clamped at the 1.0 floor as a defensive
// guard against floating-point drift after many push/pop cycles -- by
// construction this should never actually bind (each push and its eventual
// pop are exact inverses), but the guard costs nothing and this project's
// own arithmetic-edge-case discipline (CLAUDE.md) asks for a stated bound on
// any quantity that changes over many rounds. `relaxEnabled=false`
// reproduces iroute's exact permanent, non-decreasing behavior.
// updateHistory, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void updateHistoryPart1(T0 &g, T1 &pr, T2 &u, T3 &histStep, T4 &mode, T5 &histFactor, T6 &streakThreshold, T7 &scaleByOverflow, T8 &relaxEnabled, T9 &ratioExponent, T10 &exponentEscalation) {
  (void)g;
  for (size_t i = 0; i < u.h.size(); ++i) {
    if (u.capH[i] <= 0) {
      continue;
    }
    if (u.h[i] > u.capH[i]) {
      ++pr.streakH[i];
      if (pr.streakH[i] < streakThreshold) {
        continue;
      }
      double ratio = scaleByOverflow ? static_cast<double>(u.h[i]) / u.capH[i] : 1.0;
      double before = pr.histH[i];
      if (mode == HistMode::kAdditive) {
        pr.histH[i] = std::min(kHistoryCap, pr.histH[i] + histStep * ratio);
        if (relaxEnabled) {
          pr.histOpsH.push(i, {pr.histH[i] - before, false});
        }
      } else if (mode == HistMode::kMultiplicative) {
        pr.histH[i] = std::min(kHistoryCap, pr.histH[i] * (1.0 + (histFactor - 1.0) * ratio));
        if (relaxEnabled) {
          pr.histOpsH.push(i, {pr.histH[i] / before, true});
        }
      } else {
        double effExponent =
            ratioExponent + exponentEscalation * static_cast<double>(pr.histOpsH.size(i));
        pr.histH[i] = std::min(
            kHistoryCap,
            pr.histH[i] * detmath::pow(static_cast<double>(u.h[i]) / u.capH[i], effExponent));
        if (relaxEnabled) {
          pr.histOpsH.push(i, {pr.histH[i] / before, true});
        }
      }
    } else {
      pr.streakH[i] = 0;
      if (relaxEnabled && !pr.histOpsH.empty(i)) {
        HistOp op = pr.histOpsH.pop(i);
        pr.histH[i] = op.multiplicative ? std::max(1.0, pr.histH[i] / op.amountOrFactor)
                                         : std::max(1.0, pr.histH[i] - op.amountOrFactor);
      }
    }
  }
}

// updateHistory, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void updateHistoryPart2(T0 &pr, T1 &u, T2 &histStep, T3 &mode, T4 &histFactor, T5 &streakThreshold, T6 &scaleByOverflow, T7 &relaxEnabled, T8 &ratioExponent, T9 &exponentEscalation) {
  for (size_t i = 0; i < u.v.size(); ++i) {
    if (u.capV[i] <= 0) {
      continue;
    }
    if (u.v[i] > u.capV[i]) {
      ++pr.streakV[i];
      if (pr.streakV[i] < streakThreshold) {
        continue;
      }
      double ratio = scaleByOverflow ? static_cast<double>(u.v[i]) / u.capV[i] : 1.0;
      double before = pr.histV[i];
      if (mode == HistMode::kAdditive) {
        pr.histV[i] = std::min(kHistoryCap, pr.histV[i] + histStep * ratio);
        if (relaxEnabled) {
          pr.histOpsV.push(i, {pr.histV[i] - before, false});
        }
      } else if (mode == HistMode::kMultiplicative) {
        pr.histV[i] = std::min(kHistoryCap, pr.histV[i] * (1.0 + (histFactor - 1.0) * ratio));
        if (relaxEnabled) {
          pr.histOpsV.push(i, {pr.histV[i] / before, true});
        }
      } else {
        double effExponent =
            ratioExponent + exponentEscalation * static_cast<double>(pr.histOpsV.size(i));
        pr.histV[i] = std::min(
            kHistoryCap,
            pr.histV[i] * detmath::pow(static_cast<double>(u.v[i]) / u.capV[i], effExponent));
        if (relaxEnabled) {
          pr.histOpsV.push(i, {pr.histV[i] / before, true});
        }
      }
    } else {
      pr.streakV[i] = 0;
      if (relaxEnabled && !pr.histOpsV.empty(i)) {
        HistOp op = pr.histOpsV.pop(i);
        pr.histV[i] = op.multiplicative ? std::max(1.0, pr.histV[i] / op.amountOrFactor)
                                         : std::max(1.0, pr.histV[i] - op.amountOrFactor);
      }
    }
  }
}

void updateHistory(const RoutingGrid &g, Prices &pr, const Usage &u, double histStep,
                    HistMode mode, double histFactor, int streakThreshold = 1,
                    bool scaleByOverflow = false, bool relaxEnabled = true,
                    double ratioExponent = 1.0, double exponentEscalation = 0.0) {
  updateHistoryPart1(g, pr, u, histStep, mode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
  updateHistoryPart2(pr, u, histStep, mode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
}

// This file's own new mechanism: the 2D collapse means there is exactly
// one synthetic "layer" -- index 0 -- shared by both the H and V edge
// arrays (which are already separate, so no real ambiguity), standing in
// for "the 2D plane" rather than any real physical layer. Every call site
// that asks "is layer l horizontal/vertical" (bestHLayer/bestVLayer,
// boundedDijkstra, multiSourceDijkstra) is only ever asked about l == 0,
// and a 2D node must be able to relax in *both* directions from the same
// synthetic layer (unlike a real layer, which is exclusively one
// direction) -- hence isH/isV both always true, unconditionally, rather
// than looked up from vroute's own per-layer hCapLayer/vCapLayer scan.
struct LayerPlan {
  std::vector<int> hLayers{0}, vLayers{0};
  explicit LayerPlan(const RoutingGrid &) {}
  bool isH(int) const { return true; }
  bool isV(int) const { return true; }
};

struct Point {
  int x, y;
};

std::vector<std::pair<int, int>> mstEdges(const std::vector<Point> &pts) {
  size_t n = pts.size();
  std::vector<std::pair<int, int>> edges;
  if (n < 2) {
    return edges;
  }
  std::vector<bool> inTree(n, false);
  std::vector<int> bestDist(n, std::numeric_limits<int>::max());
  std::vector<int> bestFrom(n, -1);
  inTree[0] = true;
  for (size_t i = 1; i < n; ++i) {
    bestDist[i] = std::abs(pts[i].x - pts[0].x) + std::abs(pts[i].y - pts[0].y);
    bestFrom[i] = 0;
  }
  for (size_t step = 1; step < n; ++step) {
    int pick = -1;
    for (size_t i = 0; i < n; ++i) {
      if (!inTree[i] && (pick < 0 || bestDist[i] < bestDist[pick])) {
        pick = static_cast<int>(i);
      }
    }
    inTree[pick] = true;
    edges.emplace_back(bestFrom[pick], pick);
    for (size_t i = 0; i < n; ++i) {
      if (inTree[i]) {
        continue;
      }
      int d = std::abs(pts[i].x - pts[pick].x) + std::abs(pts[i].y - pts[pick].y);
      if (d < bestDist[i]) {
        bestDist[i] = d;
        bestFrom[i] = pick;
      }
    }
  }
  return edges;
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: cheap, local Steinerization of the plain
// MST, applied once per net at construction time. See the file header
// for the full derivation (Ho-Vijayan-Wong style, scoped to degree-2
// nodes only, since the exact optimal Steiner point for exactly 3
// terminals is the well-known coordinate-wise median -- degree >= 3
// branch points would need the more complex Hanan-grid Steiner DP FLUTE
// actually solves, deliberately deferred).
// ---------------------------------------------------------------------------

int manhattan(const Point &a, const Point &b) {
  return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}

// The exact rectilinear Steiner point for 3 terminals: the median of the
// three x-coordinates and the median of the three y-coordinates,
// independently -- a classical result (x and y are separable in
// Manhattan distance, so each axis's total span is minimized by its own
// median regardless of the other axis). A plain 3-element sort, not
// hand-branched comparisons, to keep this obviously correct.
int median3(int a, int b, int c) {
  int arr[3] = {a, b, c};
  std::sort(arr, arr + 3);
  return arr[1];
}

struct SteinerResult {
  std::vector<Point> pts;
  std::vector<std::pair<int, int>> edges;
};

// For every degree-2 node i (tree-neighbors a, b): compute the median
// Steiner point S. If S is a genuinely new point and connecting all
// three of {i, a, b} through S has strictly less total Manhattan span
// than the plain MST's own two edges (i,a) and (i,b), replace those two
// edges with three new ones through a newly-appended point S. Every
// other node (degree 1 leaves, degree >= 3 branch points, or a degree-2
// node whose edges were already consumed by an earlier transformation in
// this same pass) is left exactly as the plain MST already had it --
// processing happens in a fixed order (point index), so two *adjacent*
// degree-2 nodes are Steinerized greedily front-to-back, not jointly
// optimized (a disclosed, deliberate simplification, not a bug).
SteinerResult steinerizeTree(const std::vector<Point> &pts,
                              const std::vector<std::pair<int, int>> &mst) {
  SteinerResult result;
  result.pts = pts;
  size_t n = pts.size();

  std::vector<std::vector<std::pair<int, int>>> adj(n); // node -> (neighbor, edge index)
  for (size_t e = 0; e < mst.size(); ++e) {
    int a = mst[e].first, b = mst[e].second;
    adj[a].push_back({b, static_cast<int>(e)});
    adj[b].push_back({a, static_cast<int>(e)});
  }

  std::vector<bool> edgeConsumed(mst.size(), false);
  std::vector<std::pair<int, int>> outEdges;

  for (size_t i = 0; i < n; ++i) {
    if (adj[i].size() != 2) {
      continue; // only degree-2 nodes qualify -- see the function's own header
    }
    int e0 = adj[i][0].second, e1 = adj[i][1].second;
    if (edgeConsumed[e0] || edgeConsumed[e1]) {
      continue; // an earlier node's transformation already claimed one of these edges
    }
    int a = adj[i][0].first, b = adj[i][1].first;
    Point pi = pts[i], pa = pts[a], pb = pts[b];
    Point s{median3(pi.x, pa.x, pb.x), median3(pi.y, pa.y, pb.y)};
    if (s.x == pi.x && s.y == pi.y) {
      continue; // the median coincides with the node itself -- nothing to gain
    }
    int before = manhattan(pi, pa) + manhattan(pi, pb);
    int after = manhattan(pi, s) + manhattan(pa, s) + manhattan(pb, s);
    if (after >= before) {
      continue; // not strictly better -- leave the plain MST edges alone
    }

    edgeConsumed[e0] = true;
    edgeConsumed[e1] = true;
    int sIdx = static_cast<int>(result.pts.size());
    result.pts.push_back(s);
    outEdges.push_back({static_cast<int>(i), sIdx});
    outEdges.push_back({a, sIdx});
    outEdges.push_back({b, sIdx});
  }

  for (size_t e = 0; e < mst.size(); ++e) {
    if (!edgeConsumed[e]) {
      outEdges.push_back(mst[e]);
    }
  }

  result.edges = std::move(outEdges);
  return result;
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: an exact rectilinear Steiner minimal tree
// (RSMT) via the classical Dreyfus-Wagner dynamic program over the Hanan
// grid. See the file header for the full derivation and the framing
// decision (why this, not literal FLUTE's own lookup tables). Applied to
// nets with unique terminal count in [3, FR4ROUTE_EXACT_MAX_PINS];
// steinerizeTree (above) remains the fallback for larger nets.
// ---------------------------------------------------------------------------

// Exact RSMT for a small terminal set `pts` (3 <= pts.size() <= ~8 in
// practice -- the DP is correct for any k, but cost is exponential in k).
// Returns the reconstructed tree, not just its cost: new Steiner points
// that don't coincide with an existing point get appended to result.pts,
// mirroring steinerizeTree's own append pattern.
// exactSteinerTree, part 1: the next statements of the test
template <class T0, class T1, class T2> void exactSteinerTreePart1(T0 &pts, T1 &k, T2 &verts) {
  verts.reserve(static_cast<size_t>(k) * static_cast<size_t>(k));
  for (const Point &px : pts) {
    for (const Point &py : pts) {
      verts.push_back({px.x, py.y});
    }
  }
}

// exactSteinerTree, part 2: No relax pass for singletons: a direct Manhattan edge from a lone
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void exactSteinerTreePart2(T0 &pts, T1 &k, T2 &verts, T3 &V, T4 &dist, T5 &numMasks, T6 &kInf, T7 &dp, T8 &parentSub, T9 &relayFrom) {
  for (int i = 0; i < k; ++i) {
    int mask = 1 << i;
    for (int v = 0; v < V; ++v) {
      dp[mask][v] = dist(pts[i], verts[v]);
    }
    // No relax pass for singletons: a direct Manhattan edge from a lone
    // terminal to v is already optimal -- no intermediate hop can beat it.
  }

  for (int mask = 3; mask < numMasks; ++mask) {
    if ((mask & (mask - 1)) == 0) {
      continue; // singleton -- already seeded above
    }

    // Merge: split mask's terminals into two nonempty parts that both
    // reach the same meeting point v.
    for (int v = 0; v < V; ++v) {
      long long best = kInf;
      int bestSub = -1;
      for (int sub = (mask - 1) & mask; sub > 0; sub = (sub - 1) & mask) {
        int comp = mask ^ sub;
        if (sub > comp) {
          continue; // process each unordered split once
        }
        long long cand = dp[sub][v] + dp[comp][v];
        if (cand < best) {
          best = cand;
          bestSub = sub;
        }
      }
      dp[mask][v] = best;
      parentSub[mask][v] = bestSub;
    }

    // Relax: let a cheaper nearby vertex take over as the meeting point --
    // a plain O(V^2) array Dijkstra over the complete Hanan-vertex graph,
    // seeded with the merge step's own dp[mask][*] values. V stays small
    // (<= 64 at the default 8-pin cap), so no heap is needed.
    std::vector<bool> done(V, false);
    for (int iter = 0; iter < V; ++iter) {
      int u = -1;
      for (int v = 0; v < V; ++v) {
        if (!done[v] && (u < 0 || dp[mask][v] < dp[mask][u])) {
          u = v;
        }
      }
      if (u < 0 || dp[mask][u] >= kInf) {
        break;
      }
      done[u] = true;
      for (int v = 0; v < V; ++v) {
        if (done[v]) {
          continue;
        }
        long long cand = dp[mask][u] + dist(verts[u], verts[v]);
        if (cand < dp[mask][v]) {
          dp[mask][v] = cand;
          relayFrom[mask][v] = u;
        }
      }
    }
  }
}

// exactSteinerTree, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void exactSteinerTreePart3(T0 &V, T1 &dp, T2 &fullMask, T3 &bestV) {
  for (int v = 1; v < V; ++v) {
    if (dp[fullMask][v] < dp[fullMask][bestV]) {
      bestV = v;
    }
  }
}

// exactSteinerTree, part 4: the next statements of the test
template <class T0, class T1> void exactSteinerTreePart4(T0 &pts, T1 &result) {
  result.pts = pts;
}

// exactSteinerTree, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void exactSteinerTreePart5(T0 &fullMask, T1 &bestV, T2 &result, T3 &edges, T4 &build) {
  build(fullMask, bestV);

  result.edges = std::move(edges);
}

SteinerResult exactSteinerTree(const std::vector<Point> &pts) {
  int k = static_cast<int>(pts.size());
  std::vector<Point> verts;
  exactSteinerTreePart1(pts, k, verts);
  int V = static_cast<int>(verts.size());
  auto dist = [](const Point &a, const Point &b) {
    return std::abs(a.x - b.x) + std::abs(a.y - b.y);
  };
  int numMasks = 1 << k;
  const long long kInf = std::numeric_limits<long long>::max() / 4;
  std::vector<std::vector<long long>> dp(numMasks, std::vector<long long>(V, kInf));
  std::vector<std::vector<int>> parentSub(numMasks, std::vector<int>(V, -1));
  std::vector<std::vector<int>> relayFrom(numMasks, std::vector<int>(V, -1));
  exactSteinerTreePart2(pts, k, verts, V, dist, numMasks, kInf, dp, parentSub, relayFrom);
  int fullMask = numMasks - 1;
  int bestV = 0;
  exactSteinerTreePart3(V, dp, fullMask, bestV);
  SteinerResult result;
  exactSteinerTreePart4(pts, result);
  std::vector<std::pair<int, int>> edges;
  auto pointIndexOf = [&](const Point &p) -> int {
    for (size_t i = 0; i < result.pts.size(); ++i) {
      if (result.pts[i].x == p.x && result.pts[i].y == p.y) {
        return static_cast<int>(i);
      }
    }
    result.pts.push_back(p);
    return static_cast<int>(result.pts.size()) - 1;
  };
  std::function<void(int, int)> build = [&](int mask, int v) {
    if (relayFrom[mask][v] >= 0) {
      int u = relayFrom[mask][v];
      int vi = pointIndexOf(verts[v]);
      int ui = pointIndexOf(verts[u]);
      if (vi != ui) {
        edges.push_back({ui, vi});
      }
      build(mask, u);
      return;
    }
    if ((mask & (mask - 1)) == 0) {
      int i = 0;
      while (!((mask >> i) & 1)) {
        ++i;
      }
      int ti = pointIndexOf(pts[i]);
      int vi = pointIndexOf(verts[v]);
      if (ti != vi) {
        edges.push_back({ti, vi});
      }
      return;
    }
    int sub = parentSub[mask][v];
    build(sub, v);
    build(mask ^ sub, v);
  };
  exactSteinerTreePart5(fullMask, bestV, result, edges, build);
  return result;
}

// pd35route (memory, Part 113): 16-bit fields (were int). A route keeps a
// Seg and a ChargeRecord per tile edge -- ~320M of each on
// mempool_cluster_ranking, 15.3 GB at 48 bytes a pair -- and every tile
// coordinate, layer and charge amount here fits 16 bits (checkSegRange
// refuses a design where one would not). The int constructors keep every
// existing brace initialisation working; arithmetic promotes to int.
struct Seg {
  int16_t x1, y1, l1, x2, y2, l2;
  Seg() = default;
  Seg(int ax1, int ay1, int al1, int ax2, int ay2, int al2)
      : x1(static_cast<int16_t>(ax1)), y1(static_cast<int16_t>(ay1)), l1(static_cast<int16_t>(al1)),
        x2(static_cast<int16_t>(ax2)), y2(static_cast<int16_t>(ay2)), l2(static_cast<int16_t>(al2)) {}
};
struct ChargeRecord {
  bool horizontal;
  // pd38route: the byte the compiler would leave as padding after the bool,
  // named and always zero, so a record has no uninitialised bytes (NetSpill
  // writes records whole; Valgrind flagged the padding). Same size and layout.
  uint8_t pad = 0;
  int16_t cross, a, b, layer, amount;
  ChargeRecord() = default;
  ChargeRecord(bool h, int c, int aa, int bb, int l, int am)
      : horizontal(h), cross(static_cast<int16_t>(c)), a(static_cast<int16_t>(aa)), b(static_cast<int16_t>(bb)),
        layer(static_cast<int16_t>(l)), amount(static_cast<int16_t>(am)) {}
};
static_assert(sizeof(ChargeRecord) == 12, "ChargeRecord: a bool, a zero byte and five int16 -- no hidden padding");

// Fails loudly on a design whose tile coordinates, layers or per-net charge
// amounts (width + spacing) would not fit Seg's and ChargeRecord's 16 bits.
void checkSegRange(const Design &d) {
  const int lim = 32767;
  bool ok = d.grid.nx <= lim && d.grid.ny <= lim && d.grid.nLayers <= lim;
  int maxSpacing = 0;
  for (int sp : d.grid.minSpacing) {
    maxSpacing = std::max(maxSpacing, sp);
  }
  for (const Net &n : d.nets) {
    ok = ok && static_cast<long long>(n.minWidth) + maxSpacing <= lim;
  }
  if (!ok) {
    fail("design too large for 16-bit route records (grid, layers or width + spacing above 32767)");
  }
}

void undoCharge(const RoutingGrid &g, Usage &u, const ChargeRecord &c) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      u.h[g.hIndex(x, c.cross, c.layer)] -= c.amount;
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      u.v[g.vIndex(c.cross, y, c.layer)] -= c.amount;
    }
  }
}

void reconcile(std::vector<int> &nodeLayer, int idx, int layer, Point at,
               std::vector<Seg> &out) {
  if (nodeLayer[idx] == -1) {
    nodeLayer[idx] = layer;
  } else if (nodeLayer[idx] != layer) {
    out.push_back({at.x, at.y, nodeLayer[idx], at.x, at.y, layer});
    nodeLayer[idx] = layer;
  }
}

struct RoutedNet {
  const Net *net = nullptr;
  std::vector<Point> pts;
  std::vector<std::pair<int, int>> mst;
  std::vector<Seg> segs;
  std::vector<ChargeRecord> charges;
  bool giant = false;
  // Once true, this net is always routed by the Dijkstra tier from here on
  // -- see the file header for why there's no reason to downgrade back.
  bool escalated = false;
  // This file's own mechanism: the slow tier's search-box margin for this
  // net, in tiles. -1 means "not set" -- the searches then fall back to
  // VROUTE_MAX_MARGIN exactly as nv4route does (BoxMode::Fixed).
  int boxMargin = -1;
};

// pd39route (Part 131): per-net routing time, for the difficulty analysis
// (PD39ROUTE_NET_TIMES=<file>; off by default, routes unchanged). Each
// stage's per-net work runs inside a NetClock, which adds its wall time to
// that net's total in one of four kinds; a NetClock inside another on the
// same thread counts nothing (the outer one already does). The pattern
// stage's batched round-0 solve is split evenly over its batch's pieces.
// The file: "GRNT1\n", uint64 net count, then per net (the input's order)
// four float seconds: pattern, maze search, layer assignment, 3D passes.
enum NetTimeKind { kNtPattern = 0, kNtMaze = 1, kNtLayer = 2, kNt3D = 3 };
const Net *gNetBase = nullptr;
std::vector<std::array<float, 4>> gNetTime;
thread_local int tNetClockDepth = 0;
inline void addNetTime(const Net *net, int kind, double secs) {
  if (gNetTime.empty() || !net) {
    return;
  }
  size_t k = static_cast<size_t>(net - gNetBase);
  if (k < gNetTime.size()) {
    gNetTime[k][static_cast<size_t>(kind)] += static_cast<float>(secs);
  }
}
// Part 133: the calling thread's CPU time, seconds. The clock was
// steady_clock (elapsed time) until Part 133, which counted time a thread
// spent waiting for a core and time the Mac slept: per-net totals came to
// 97-1530% of the run's CPU time on the 2008 designs.
inline double threadCpuSeconds() {
  timespec ts{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
  return static_cast<double>(ts.tv_sec) + 1e-9 * static_cast<double>(ts.tv_nsec);
}
struct NetClock {
  const Net *net = nullptr;
  int kind = 0;
  bool counted = false, outer = false;
  double t0 = 0;
  NetClock(const Net *n, int k) : net(n), kind(k) {
    if (gNetTime.empty() || !n) {
      return;
    }
    counted = true;
    outer = tNetClockDepth++ == 0;
    if (outer) {
      t0 = threadCpuSeconds();
    }
  }
  ~NetClock() {
    if (!counted) {
      return;
    }
    --tNetClockDepth;
    if (outer) {
      addNetTime(net, kind, threadCpuSeconds() - t0);
    }
  }
  NetClock(const NetClock &) = delete;
  NetClock &operator=(const NetClock &) = delete;
};

// This file's own mechanism: how the slow tier's search-box margin is
// chosen. Fixed reproduces nv4route (VROUTE_MAX_MARGIN for every search).
// Round mirrors NTHU-Route 2.0's main stage: every net's margin in slow
// round k is init + k*grow. PerNet widens only the nets that stay
// overflowed: a net starts at init and grows by grow after each round it
// is still overflowed. Both non-Fixed modes clamp at cap.
// pd35route (memory): a delta snapshot of a vector of routed nets. Instead
// of copying every net at a "best state so far" point, it keeps the
// original of each net only when that net is first modified after the
// point -- the state at the point is the current nets with those originals
// put back. Callers must save(i) before *any* change to nets[i] (route,
// charges, flags, margin). mark() makes the current state the snapshot;
// restore() returns nets to it exactly. Memory scales with the nets a
// stage actually changes, not with the design (Part 110).
struct NetDelta {
  std::unordered_map<size_t, RoutedNet> orig;
  void save(const std::vector<RoutedNet> &nets, size_t i) {
    if (orig.find(i) == orig.end()) {
      orig.emplace(i, nets[i]);
    }
  }
  void saveAll(const std::vector<RoutedNet> &nets) {
    for (size_t i = 0; i < nets.size(); ++i) {
      save(nets, i);
    }
  }
  void mark() { orig.clear(); }
  void restore(std::vector<RoutedNet> &nets) {
    for (auto &kv : orig) {
      nets[kv.first] = std::move(kv.second);
    }
    orig.clear();
  }
};

enum class BoxMode { Fixed, Round, PerNet };

struct BoxGrowth {
  BoxMode mode = BoxMode::Fixed;
  int init = 24;
  int grow = 4;
  int cap = 160;
};

int boxMarginForRound(const BoxGrowth &box, int round) {
  long long m = static_cast<long long>(box.init) + static_cast<long long>(round) * box.grow;
  return static_cast<int>(std::min<long long>(box.cap, m));
}

int grownBoxMargin(const BoxGrowth &box, int current) {
  long long m = static_cast<long long>(current) + box.grow;
  return static_cast<int>(std::min<long long>(box.cap, m));
}

// Phase B, before a net's slow-tier search: Fixed leaves boxMargin at -1
// (nv4route's VROUTE_MAX_MARGIN); Round sets it from the round index for
// every net alike; PerNet sets init the first time and otherwise keeps
// whatever growBoxMarginIfStillOverflowed left it at.
void assignBoxMarginForSearch(const BoxGrowth &box, int round, RoutedNet &rn) {
  if (box.mode == BoxMode::Round) {
    rn.boxMargin = boxMarginForRound(box, round);
  } else if (box.mode == BoxMode::PerNet && rn.boxMargin < 1) {
    rn.boxMargin = box.init;
  }
}

// Phase B, after a net's supervised reroute (PerNet only): widen the box
// for next round if the net is still overflowed; leave it alone otherwise.
void growBoxMarginIfStillOverflowed(const BoxGrowth &box, bool stillOverflowed, RoutedNet &rn) {
  if (box.mode == BoxMode::PerNet && stillOverflowed) {
    rn.boxMargin = grownBoxMargin(box, rn.boxMargin);
  }
}

// Parses NV11ROUTE_BOX_{MODE,INIT,GROW,CAP} (any may be null = default).
// Returns false with a message in *err on invalid input rather than
// silently clamping: an unintended margin quietly changes routing quality
// and runtime, the "wrong code still runs" failure this project guards
// against. Rules: mode is fixed|round|pernet; init >= 1; grow >= 0;
// cap >= init. Non-numeric or trailing-garbage numbers are rejected.
bool parseBoxGrowth(const char *mode, const char *init, const char *grow, const char *cap,
                    BoxGrowth &out, std::string &err) {
  BoxGrowth b;
  if (mode) {
    std::string m(mode);
    if (m == "fixed") {
      b.mode = BoxMode::Fixed;
    } else if (m == "round") {
      b.mode = BoxMode::Round;
    } else if (m == "pernet") {
      b.mode = BoxMode::PerNet;
    } else {
      err = "NV11ROUTE_BOX_MODE must be fixed, round, or pernet (got '" + m + "')";
      return false;
    }
  }
  auto parseInt = [&](const char *s, const char *name, int &v) {
    if (!s) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(s, &end, 10);
    if (end == s || *end != '\0' || x < INT_MIN || x > INT_MAX) {
      err = std::string(name) + " must be an integer (got '" + s + "')";
      return false;
    }
    v = static_cast<int>(x);
    return true;
  };
  if (!parseInt(init, "NV11ROUTE_BOX_INIT", b.init) || !parseInt(grow, "NV11ROUTE_BOX_GROW", b.grow) ||
      !parseInt(cap, "NV11ROUTE_BOX_CAP", b.cap)) {
    return false;
  }
  if (b.init < 1) {
    err = "NV11ROUTE_BOX_INIT must be >= 1 (got " + std::to_string(b.init) + ")";
    return false;
  }
  if (b.grow < 0) {
    err = "NV11ROUTE_BOX_GROW must be >= 0 (got " + std::to_string(b.grow) + ")";
    return false;
  }
  if (b.cap < b.init) {
    err = "NV11ROUTE_BOX_CAP (" + std::to_string(b.cap) + ") must be >= NV11ROUTE_BOX_INIT (" +
          std::to_string(b.init) + ")";
    return false;
  }
  out = b;
  return true;
}

// pd2route's own mechanism: what the slow tier does with a reroute that
// made its local overflow worse. kRevert (default) is the inherited
// supervision rule: undo it. kKeep is NTHU-Route 2.0's rule: keep every new
// route and let history pricing move nets off over later rounds.
enum class AcceptMode { kRevert, kKeep };

// Part 147: annealed acceptance (PD39ROUTE_REFINE_ANNEAL). While `on` (set by refine2D on its own thread
// only), a reroute that adds dl > 0 units of local overflow is kept with probability exp(-dl / T) instead of
// always reverted; the draws come from a seeded splitmix64 stream, so a run is reproducible.
struct AnnealState {
  bool on = false;
  double T = 0;
  uint64_t rng = 0;
  long long worse = 0, kept = 0; // worse reroutes seen, and kept, since the last reset
};
thread_local AnnealState gAnneal;

double annealUniform(uint64_t &state) { // splitmix64 -> [0, 1)
  uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
  z ^= z >> 31;
  return static_cast<double>(z >> 11) * (1.0 / 9007199254740992.0);
}

bool revertReroute(AcceptMode mode, long long localBefore, long long localAfter) {
  if (mode != AcceptMode::kRevert || localAfter <= localBefore) {
    return false;
  }
  if (gAnneal.on && gAnneal.T > 0) {
    ++gAnneal.worse;
    const double dl = static_cast<double>(localAfter - localBefore);
    if (annealUniform(gAnneal.rng) < detmath::exp(-dl / gAnneal.T)) {
      ++gAnneal.kept;
      return false;
    }
  }
  return true;
}

// Parses PD2ROUTE_ACCEPT (revert | keep; unset = revert). Fails loudly on
// anything else.
bool parseAcceptMode(const char *v, AcceptMode &out, std::string &err) {
  if (!v) {
    out = AcceptMode::kRevert;
    return true;
  }
  std::string m(v);
  if (m == "revert") {
    out = AcceptMode::kRevert;
  } else if (m == "keep") {
    out = AcceptMode::kKeep;
  } else {
    err = "PD2ROUTE_ACCEPT must be revert or keep (got '" + m + "')";
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Fast tier: nproute's L/Z pattern candidates, verbatim.
// ---------------------------------------------------------------------------

struct Leg {
  bool horizontal;
  int cross;
  int a, b;
  int entry;
};
using Candidate = std::vector<Leg>;

std::vector<int> jogPositions(int lo, int hi) {
  std::vector<int> out;
  int span = hi - lo;
  if (span < 2) {
    return out;
  }
  for (int num : {1, 2, 3}) {
    int p = lo + (span * num) / 4;
    if (p > lo && p < hi) {
      out.push_back(p);
    }
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

std::vector<Candidate> generateCandidates(Point p1, Point p2) {
  std::vector<Candidate> out;
  int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
  int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
  bool dx = xa != xb, dy = ya != yb;

  if (!dx && !dy) {
    return out;
  }
  if (!dy) {
    out.push_back({{true, p1.y, xa, xb, p1.x}});
    return out;
  }
  if (!dx) {
    out.push_back({{false, p1.x, ya, yb, p1.y}});
    return out;
  }

  out.push_back({{true, p1.y, xa, xb, p1.x}, {false, p2.x, ya, yb, p1.y}});
  out.push_back({{false, p1.x, ya, yb, p1.y}, {true, p2.y, xa, xb, p1.x}});

  for (int mid : jogPositions(xa, xb)) {
    Candidate c;
    c.push_back({true, p1.y, std::min(p1.x, mid), std::max(p1.x, mid), p1.x});
    c.push_back({false, mid, ya, yb, p1.y});
    c.push_back({true, p2.y, std::min(mid, p2.x), std::max(mid, p2.x), mid});
    out.push_back(std::move(c));
  }
  for (int mid : jogPositions(ya, yb)) {
    Candidate c;
    c.push_back({false, p1.x, std::min(p1.y, mid), std::max(p1.y, mid), p1.y});
    c.push_back({true, mid, xa, xb, p1.x});
    c.push_back({false, p2.x, std::min(mid, p2.y), std::max(mid, p2.y), mid});
    out.push_back(std::move(c));
  }
  return out;
}

struct LayerChoice {
  int layer;
  double cost;
};

LayerChoice bestHLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int y, int a, int b, int width) {
  LayerChoice best{layers.front(), std::numeric_limits<double>::max()};
  for (int l : layers) {
    int amount = width + g.minSpacing[l];
    double cost = 0;
    for (int x = a; x < b; ++x) {
      size_t idx = g.hIndex(x, y, l);
      cost += wireCostH(pr, idx, amount);
    }
    if (cost < best.cost) {
      best = {l, cost};
    }
  }
  return best;
}
LayerChoice bestVLayer(const RoutingGrid &g, const Prices &pr, const std::vector<int> &layers,
                        int x, int a, int b, int width) {
  LayerChoice best{layers.front(), std::numeric_limits<double>::max()};
  for (int l : layers) {
    int amount = width + g.minSpacing[l];
    double cost = 0;
    for (int y = a; y < b; ++y) {
      size_t idx = g.vIndex(x, y, l);
      cost += wireCostV(pr, idx, amount);
    }
    if (cost < best.cost) {
      best = {l, cost};
    }
  }
  return best;
}

struct Priced {
  double cost;
  std::vector<int> legLayer;
};

Priced priceCandidate(const RoutingGrid &g, const Prices &pr, const LayerPlan &lp,
                       const Candidate &cand, int width) {
  Priced p;
  p.cost = 0;
  int prevLayer = -1;
  for (const Leg &leg : cand) {
    LayerChoice lc = leg.horizontal
                          ? bestHLayer(g, pr, lp.hLayers, leg.cross, leg.a, leg.b, width)
                          : bestVLayer(g, pr, lp.vLayers, leg.cross, leg.a, leg.b, width);
    p.cost += lc.cost;
    if (prevLayer != -1 && prevLayer != lc.layer) {
      p.cost += 1.0;
    }
    prevLayer = lc.layer;
    p.legLayer.push_back(lc.layer);
  }
  return p;
}

struct EdgeResult {
  int layerAtP1, layerAtP2;
};

EdgeResult commitCandidate(const Candidate &cand, const std::vector<int> &legLayer,
                            const RoutingGrid &g, Usage &u, int width, std::vector<Seg> &segs,
                            std::vector<ChargeRecord> &charges) {
  int curLayer = -1;
  int layerAtP1 = -1;
  for (size_t i = 0; i < cand.size(); ++i) {
    const Leg &leg = cand[i];
    int l = legLayer[i];
    if (curLayer != -1 && curLayer != l) {
      if (leg.horizontal) {
        segs.push_back({leg.entry, leg.cross, curLayer, leg.entry, leg.cross, l});
      } else {
        segs.push_back({leg.cross, leg.entry, curLayer, leg.cross, leg.entry, l});
      }
    }
    curLayer = l;
    if (i == 0) {
      layerAtP1 = l;
    }

    int amount = width + g.minSpacing[l];
    if (leg.horizontal) {
      for (int x = leg.a; x < leg.b; ++x) {
        u.h[g.hIndex(x, leg.cross, l)] += amount;
      }
      segs.push_back({leg.a, leg.cross, l, leg.b, leg.cross, l});
    } else {
      for (int y = leg.a; y < leg.b; ++y) {
        u.v[g.vIndex(leg.cross, y, l)] += amount;
      }
      segs.push_back({leg.cross, leg.a, l, leg.cross, leg.b, l});
    }
    charges.push_back({leg.horizontal, leg.cross, leg.a, leg.b, l, amount});
  }
  return {layerAtP1, curLayer};
}

void negotiateWire(const RoutingGrid &g, Prices &pr, const Usage &u, const ChargeRecord &c,
                    double epsilon, double threshold) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      size_t i = g.hIndex(x, c.cross, c.layer);
      if (u.capH[i] <= 0) {
        pr.h[i] = kForbiddenPrice;
      } else {
        // Clamped at kForbiddenPrice, the same finite deterrent a
        // hard-blocked edge already gets: ported from mroute.cpp, where an
        // edge under sustained deep overflow for enough rounds was found to
        // compound std::exp(...) past DBL_MAX to literal infinity. inf is
        // never "<" a search's own infinity sentinel, so the slow tier's
        // Dijkstra can't relax that edge at all -- and if every alternative
        // is in the same state, the search reports no path on a grid that
        // is in fact still connected. See mroute.cpp's negotiateWire
        // comment and testPriceClampPreventsInfinity for the full story;
        // the bug is in the shared price-update pattern, not anything
        // mroute-specific, so it applies here too even though the fast
        // tier's own routeNetFast doesn't route by real search.
        pr.h[i] = std::min(kForbiddenPrice, pr.h[i] * detmath::exp(epsilon * priceExponentTerm(u.h[i], u.capH[i], threshold)));
      }
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      size_t i = g.vIndex(c.cross, y, c.layer);
      if (u.capV[i] <= 0) {
        pr.v[i] = kForbiddenPrice;
      } else {
        pr.v[i] = std::min(kForbiddenPrice, pr.v[i] * detmath::exp(epsilon * priceExponentTerm(u.v[i], u.capV[i], threshold)));
      }
    }
  }
}

// Routes one net with the fast tier: same shape as nproute's routeNet.
void routeNetFast(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                   double epsilon, double threshold, RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    auto candidates = generateCandidates(p1, p2);

    size_t bestIdx = 0;
    Priced bestPriced = priceCandidate(g, prices, lp, candidates[0], rn.net->minWidth);
    for (size_t i = 1; i < candidates.size(); ++i) {
      Priced pr = priceCandidate(g, prices, lp, candidates[i], rn.net->minWidth);
      if (pr.cost < bestPriced.cost) {
        bestPriced = std::move(pr);
        bestIdx = i;
      }
    }

    size_t chargesBefore = rn.charges.size();
    EdgeResult r = commitCandidate(candidates[bestIdx], bestPriced.legLayer, g, usage,
                                    rn.net->minWidth, rn.segs, rn.charges);
    for (size_t i = chargesBefore; i < rn.charges.size(); ++i) {
      negotiateWire(g, prices, usage, rn.charges[i], epsilon, threshold);
    }

    reconcile(nodeLayer, e.first, r.layerAtP1, p1, rn.segs);
    reconcile(nodeLayer, e.second, r.layerAtP2, p2, rn.segs);
  }

  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

// ---------------------------------------------------------------------------
// Slow tier: mroute's bounded Dijkstra, verbatim (including the margin cap
// and A* fixes that brought it from 105s to 20s per round on adaptec1).
// ---------------------------------------------------------------------------

// Part 154: the search queue. A 4-ary min-heap with decrease-key, ordered by (priority, index) -- the same total
// order the std::priority_queue it replaces used (priority, then index, then dist) -- so the searches expand the
// same nodes in the same order:
//  - the old queue was lazy: an improved node was pushed again and its older, costlier entries popped later and
//    were skipped as stale (37% of all pops on real region-stage searches). Here a node holds one entry, moved up
//    in place when its distance improves (`pos`, kept in the SearchRegion), so the minimum entry is always the
//    old queue's minimum live one, and stale entries never pop;
//  - two entries with equal priority and index are the same node at the same distance; whichever pops first, the
//    search does the same thing;
//  - a node pushed again at an unchanged distance -- only a source listed twice; relaxations push strictly
//    shorter distances -- gets a second entry (`ghost`, not position-tracked), as the old queue had: the search
//    expanded it twice, and the expansion count drives the work-gated stops.
// Why: Instruments found the search branch-bound (Part 153: 51% of its cycles discarded on mispredicted
// branches, 1% waiting on memory), and the old queue took 58% of its time (Part 154). Here the order is one
// integer key -- the priority's bits made order-preserving, then the index -- the smallest of four children is
// picked by selects, not branches, and the storage is kept across searches.
struct SearchHeap {
  struct Item {
    double priority;
    int index;
  };
  // Part 158: 16 bytes, no distance -- with decrease-key an entry's distance is always its node's current one
  // (a duplicated source's too: 0), so the search reads it from the node. Four entries -- one node's children --
  // fill one 64-byte line: the buffer is 64-byte aligned and the root sits at slot 3, so the children of heap
  // position p (4p+1..4p+4) are slots 4p+4..4p+7.
  struct Entry {
    uint64_t key; // orderedBits(priority)
    int index;
    int ghost; // 1: a second entry for a node already in the heap (a source listed twice; not in pos)
  };
  static_assert(sizeof(Entry) == 16, "four heap entries per 64-byte line");
  static constexpr size_t kOff = 3;
  int *pos = nullptr; // pos[node]: its entry's slot, -1 if none; valid for nodes the search has touched

  SearchHeap() = default;
  SearchHeap(const SearchHeap &) {} // scratch storage: a copy starts empty
  SearchHeap &operator=(const SearchHeap &o) {
    if (this != &o) {
      n_ = 0;
      pos = nullptr;
    }
    return *this;
  }
  ~SearchHeap() { release(); }

  static uint64_t orderedBits(double p) {
    p += 0.0; // -0.0 -> +0.0: they compare equal as doubles
    uint64_t u;
    std::memcpy(&u, &p, sizeof u);
    return u ^ ((0 - (u >> 63)) | 0x8000000000000000ULL); // negatives: flip all bits; others: flip the sign bit
  }
  static double fromOrdered(uint64_t u) {
    u = (u >> 63) ? (u ^ 0x8000000000000000ULL) : ~u;
    double p;
    std::memcpy(&p, &u, sizeof p);
    return p;
  }
  static bool less(const Entry &a, const Entry &b) {
    return (a.key < b.key) | ((a.key == b.key) & (a.index < b.index));
  }
  bool empty() const { return n_ == 0; }
  size_t size() const { return n_; }
  void start(int *positions) { // a new search: pos must read -1 for every node it has not pushed
    n_ = 0;
    pos = positions;
  }
  Item top() const { return {fromOrdered(at(0).key), at(0).index}; }
  // A relaxation's push (a strictly shorter distance than the node had): a node already in the heap has its key
  // lowered in place. A source's push (`source`): a node already in the heap gets a second entry, as the lazy
  // queue had (the search expands it twice; the expansion count drives the work-gated stops).
  void push(double priority, int index, bool source = false) {
    Entry e{orderedBits(priority), index, 0};
    const int at0 = pos[index];
    size_t i;
    if (at0 >= 0 && !source) {
      i = static_cast<size_t>(at0); // decrease-key: a shorter distance, so a key no larger
    } else {
      e.ghost = at0 >= 0;
      if (n_ + kOff + 4 > cap_) {
        grow();
      }
      i = n_++;
    }
    while (i > 0) {
      const size_t parent = (i - 1) >> 2;
      if (!less(e, at(parent))) {
        break;
      }
      place(i, at(parent));
      i = parent;
    }
    place(i, e);
  }
  void pop() {
    if (!at(0).ghost) {
      pos[at(0).index] = -1;
    }
    const Entry last = at(n_ - 1);
    const size_t n = --n_;
    if (n == 0) {
      return;
    }
    size_t i = 0;
    for (;;) {
      const size_t c = 4 * i + 1;
      if (c >= n) {
        break;
      }
      size_t best;
      if (c + 4 <= n) {
        const size_t b01 = less(at(c + 1), at(c)) ? c + 1 : c;
        const size_t b23 = less(at(c + 3), at(c + 2)) ? c + 3 : c + 2;
        best = less(at(b23), at(b01)) ? b23 : b01;
      } else {
        best = c;
        for (size_t k = c + 1; k < n; ++k) {
          best = less(at(k), at(best)) ? k : best;
        }
      }
      if (!less(at(best), last)) {
        break;
      }
      if (4 * best + 1 < n) {
        __builtin_prefetch(&at(4 * best + 1)); // the next level's four children, one line
      }
      place(i, at(best));
      i = best;
    }
    place(i, last);
  }

private:
  Entry *buf_ = nullptr;
  size_t cap_ = 0, n_ = 0;
  const Entry &at(size_t i) const { return buf_[i + kOff]; }
  Entry &at(size_t i) { return buf_[i + kOff]; }
  void place(size_t i, const Entry &e) {
    at(i) = e;
    if (!e.ghost) {
      pos[e.index] = static_cast<int>(i);
    }
  }
  void grow() {
    const size_t cap = std::max<size_t>(256, 2 * cap_);
    Entry *nb = static_cast<Entry *>(::operator new(cap * sizeof(Entry), std::align_val_t(64)));
    if (buf_) {
      std::memcpy(nb, buf_, (n_ + kOff) * sizeof(Entry));
    }
    release();
    buf_ = nb;
    cap_ = cap;
  }
  void release() {
    if (buf_) {
      ::operator delete(buf_, std::align_val_t(64));
    }
    buf_ = nullptr;
    cap_ = 0;
  }
};

struct SearchRegion {
  int x0 = 0, y0 = 0, w = 0, h = 0, nLayers = 0;
  std::vector<double> dist;
  std::vector<int> parent;
  std::vector<int> stamp;
  int generation = 0;
  SearchHeap heap;               // Part 154: the search queue's storage, kept across searches
  std::vector<int> heapPos;      // Part 154: the queue's slot of each node (-1: none), reset with dist
  std::vector<int> sinkOf, sinkStamp; // Part 154: which sink a tile is, valid where sinkStamp == generation
  // Part 197: the backward side of a two-ended search (PD39ROUTE_SEARCH_BIDIR), valid where stampB == generation
  std::vector<double> distB;
  std::vector<int> parentB, stampB, heapPosB;
  SearchHeap heapB;

  void reset(int x0_, int y0_, int w_, int h_, int nLayers_, bool bidir = false) {
    x0 = x0_;
    y0 = y0_;
    w = w_;
    h = h_;
    nLayers = nLayers_;
    size_t needed = static_cast<size_t>(w) * h * nLayers;
    if (dist.size() < needed) {
      dist.resize(needed);
      parent.resize(needed);
      stamp.resize(needed, -1);
      sinkOf.resize(needed);
      sinkStamp.resize(needed, -1);
      heapPos.resize(needed, -1);
    }
    if (bidir && distB.size() < needed) { // Part 197: only searches that use the backward side pay for it
      distB.resize(needed);
      parentB.resize(needed);
      stampB.resize(needed, -1);
      heapPosB.resize(needed, -1);
    }
    ++generation;
  }

  bool inRegion(int x, int y) const { return x >= x0 && x < x0 + w && y >= y0 && y < y0 + h; }
  int idx(int x, int y, int l) const { return (l * h + (y - y0)) * w + (x - x0); }
  void coordsOf(int i, int &x, int &y, int &l) const {
    l = i / (w * h);
    int rem = i % (w * h);
    y = y0 + rem / w;
    x = x0 + rem % w;
  }
  // Part 154: coordsOf for a one-layer region (the 2D searches), one division
  void coordsOf2D(int i, int &x, int &y) const {
    const int q = i / w;
    y = y0 + q;
    x = x0 + (i - q * w);
  }
  void markSink(int i, int s) {
    sinkOf[i] = s;
    sinkStamp[i] = generation;
  }
  int sinkAt(int i) const { return sinkStamp[i] == generation ? sinkOf[i] : -1; }

  double distAt(int i) {
    if (stamp[i] != generation) {
      stamp[i] = generation;
      dist[i] = std::numeric_limits<double>::infinity();
      parent[i] = -1;
      heapPos[i] = -1;
    }
    return dist[i];
  }
  void setDist(int i, double d, int p) {
    stamp[i] = generation;
    dist[i] = d;
    parent[i] = p;
  }
  // Part 197: the backward side, and reads of either side that do not touch a node
  double distAtB(int i) {
    if (stampB[i] != generation) {
      stampB[i] = generation;
      distB[i] = std::numeric_limits<double>::infinity();
      parentB[i] = -1;
      heapPosB[i] = -1;
    }
    return distB[i];
  }
  void setDistB(int i, double d, int p) {
    stampB[i] = generation;
    distB[i] = d;
    parentB[i] = p;
  }
  double peek(int i) const { return stamp[i] == generation ? dist[i] : std::numeric_limits<double>::infinity(); }
  double peekB(int i) const { return stampB[i] == generation ? distB[i] : std::numeric_limits<double>::infinity(); }
};

struct PathNode {
  int x, y, l;
};
struct DijkstraResult {
  bool found = false;
  std::vector<PathNode> path;
};

/// Relaxes the in-region neighbours of the popped node (x, y, l) of a search collapsed to one synthetic layer: the two
/// horizontal ones on a horizontal layer, the two vertical ones on a vertical layer (boundedDijkstra and multiSourceDijkstra).
template <class H>
static void relaxNeighbours(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp, SearchRegion &region,
                            SearchHeap &pq, const H &heuristic, int x, int y, int l, int i, double d, int amount) {
  if (lp.isH(l)) {
    for (int nx : {x - 1, x + 1}) {
      if (!region.inRegion(nx, y)) {
        continue;
      }
      int ex = std::min(x, nx);
      size_t e = g.hIndex(ex, y, l);
      double w = wireCostH(prices, e, amount);
      int ni = region.idx(nx, y, l);
      if (d + w < region.distAt(ni)) {
        region.setDist(ni, d + w, i);
        pq.push(d + w + heuristic(nx, y), ni);
      }
    }
  }
  if (lp.isV(l)) {
    for (int ny : {y - 1, y + 1}) {
      if (!region.inRegion(x, ny)) {
        continue;
      }
      int ey = std::min(y, ny);
      size_t e = g.vIndex(x, ey, l);
      double w = wireCostV(prices, e, amount);
      int ni = region.idx(x, ny, l);
      if (d + w < region.distAt(ni)) {
        region.setDist(ni, d + w, i);
        pq.push(d + w + heuristic(x, ny), ni);
      }
    }
  }
}

DijkstraResult boundedDijkstra(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                                SearchRegion &region, Point p1, int p1Layer, Point p2, int width,
                                int margin) {
  int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
  int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
  int x0 = std::max(0, xa - margin), x1 = std::min(g.nx - 1, xb + margin);
  int y0 = std::max(0, ya - margin), y1 = std::min(g.ny - 1, yb + margin);
  // This file's own new mechanism: one synthetic layer (see LayerPlan's
  // own comment) -- SearchRegion is sized for nLayers=1, not g.nLayers,
  // and every node lives at l=0.
  region.reset(x0, y0, x1 - x0 + 1, y1 - y0 + 1, 1);

  const double hScale = heuristicScale(prices);
  auto heuristic = [&](int x, int y) {
    return hScale * static_cast<double>(std::abs(x - p2.x) + std::abs(y - p2.y));
  };
  // pd39route: a total order, so ties leave the queue the same way on every standard library; Part 154: the
  // same order in a faster heap (SearchHeap).
  SearchHeap &pq = region.heap;
  pq.start(region.heapPos.data());

  // vroute's p1Layer<0 ("reachable at any layer") case collapses to a
  // single push at the one synthetic layer -- there is no "any layer" to
  // search among anymore, so p1Layer's value (0 or -1, per reconcile's
  // own convention) no longer changes anything.
  {
    int i = region.idx(p1.x, p1.y, 0);
    region.distAt(i); // Part 154: a node's queue slot is valid once touched
    region.setDist(i, 0.0, -1);
    pq.push(heuristic(p1.x, p1.y), i, /*source=*/true);
  }
  (void)p1Layer;

  DijkstraResult result;
  int foundIdx = -1;
  while (!pq.empty()) {
    const SearchHeap::Item top = pq.top();
    pq.pop();
    const int i = top.index;
    const double d = region.distAt(i); // Part 158: an entry's distance is its node's (decrease-key)
    int x, y, l;
    region.coordsOf(i, x, y, l);
    if (x == p2.x && y == p2.y) {
      foundIdx = i;
      break;
    }
    int amount = width + g.minSpacing[l];

    relaxNeighbours(g, prices, lp, region, pq, heuristic, x, y, l, i, d, amount);
    // No via block here -- this file's own 2D collapse has exactly one
    // synthetic layer, so there is no layer to change to. See this file's
    // header for why via cost/placement is deferred to a later
    // generation's layer-assignment stage entirely.
  }

  if (foundIdx < 0) {
    return result;
  }

  result.found = true;
  for (int i = foundIdx; i != -1; i = region.parent[i]) {
    int x, y, l;
    region.coordsOf(i, x, y, l);
    result.path.push_back({x, y, l});
  }
  std::reverse(result.path.begin(), result.path.end());
  return result;
}

// marginOverride >= 1 (this file's own mechanism: the net's own boxMargin)
// replaces VROUTE_MAX_MARGIN as the cap; -1 reproduces nv4route exactly.
DijkstraResult routeSegment(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                             SearchRegion &region, Point p1, int p1Layer, Point p2, int width,
                             int marginOverride = -1) {
  static const int maxMargin = [] {
    const char *m = settings::get("VROUTE_MAX_MARGIN");
    return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
  }();
  int cap = marginOverride >= 1 ? marginOverride : maxMargin;
  int span = std::abs(p1.x - p2.x) + std::abs(p1.y - p2.y);
  int margin = std::min(cap, std::max(4, span / 8));
  for (int attempt = 0; attempt < 6; ++attempt) {
    DijkstraResult r = boundedDijkstra(g, prices, lp, region, p1, p1Layer, p2, width, margin);
    if (r.found) {
      return r;
    }
    margin *= 2;
  }
  return DijkstraResult{};
}

void commitPath(const RoutingGrid &g, Prices &prices, Usage &usage, double epsilon, int width,
                const std::vector<PathNode> &path, std::vector<Seg> &segs,
                std::vector<ChargeRecord> &charges) {
  size_t i = 0;
  while (i + 1 < path.size()) {
    const PathNode &a = path[i];
    const PathNode &b = path[i + 1];
    if (a.l != b.l) {
      segs.push_back({a.x, a.y, a.l, b.x, b.y, b.l});
      ++i;
      continue;
    }
    bool horizontal = a.y == b.y;
    int l = a.l;
    size_t j = i + 1;
    while (j + 1 < path.size() && path[j + 1].l == l &&
           (horizontal ? (path[j + 1].y == a.y) : (path[j + 1].x == a.x))) {
      ++j;
    }
    int aCoord = horizontal ? a.x : a.y;
    int bCoord = horizontal ? path[j].x : path[j].y;
    int lo = std::min(aCoord, bCoord), hi = std::max(aCoord, bCoord);
    int amount = width + g.minSpacing[l];
    ChargeRecord c{horizontal, horizontal ? a.y : a.x, lo, hi, l, amount};
    if (horizontal) {
      for (int x = lo; x < hi; ++x) {
        usage.h[g.hIndex(x, c.cross, l)] += amount;
      }
    } else {
      for (int y = lo; y < hi; ++y) {
        usage.v[g.vIndex(c.cross, y, l)] += amount;
      }
    }
    charges.push_back(c);
    negotiateWire(g, prices, usage, c, epsilon, defaultThreshold());
    segs.push_back({horizontal ? lo : a.x, horizontal ? a.y : lo, l, horizontal ? hi : a.x,
                     horizontal ? a.y : hi, l});
    i = j;
  }
}

// ---------------------------------------------------------------------------
// Multi-source multi-sink (MSMV) maze routing -- this file's own new
// mechanism. See the file header for the full motivation. Every prior
// router in this lineage builds a net's Steiner topology once, up front,
// from an abstract Manhattan-distance MST over the pins (`mstEdges`), then
// routes each fixed tree edge as an independent 2-terminal search between
// its two specific endpoint pins. That has two structural limits real
// competition routers (FastRoute, NTHU-Route) avoid: the topology itself is
// decided before any congestion information exists, and a tree edge can
// only attach at its two designated pin endpoints, never at some other
// point along wire the net has *already* committed elsewhere.
//
// MSMV routing removes both limits by growing the tree incrementally with
// real search instead of committing to an abstract topology at all: start
// connected with just one pin; repeatedly treat every tile the net has
// committed so far as a simultaneous source and every not-yet-connected
// pin as a simultaneous sink, and run one Dijkstra wave to find the
// genuinely cheapest next connection, wherever it attaches. Whichever pin
// is reached first joins "connected"; repeat until every pin is in the
// tree. This is literally Prim's algorithm, but each step's edge weight is
// a real congestion-aware grid search instead of an abstract Manhattan
// distance, and reconnection can tap into the middle of already-built wire
// (see testMSMVAttachesToExistingWireNotJustPinEndpoints below for a fixture
// where this measurably shortens the tree relative to a fixed topology).
// ---------------------------------------------------------------------------

struct MSMVResult {
  bool found = false;
  std::vector<PathNode> path;
  int sinkIndex = -1;
  bool boxLimited = false; // Part 138: the box may have kept a cheaper route out (see multiSourceDijkstra)
};

// `sources` are tiles already part of the growing tree; `layer == -1` means
// "reachable at any layer" (used for a pin that hasn't been routed to yet),
// matching boundedDijkstra's own p1Layer convention exactly. `sinks` are
// the remaining unconnected pin locations (2D only -- like boundedDijkstra,
// a sink is reached at whatever layer is cheapest; reconcile() stitches the
// layer afterward). The search stops at the first sink node popped off the
// queue, which by Dijkstra's own correctness guarantee is the cheapest
// reachable sink from the whole source set combined -- exactly "which pin
// is cheapest to connect next," decided by real cost, not distance.
// pd14route: search-node expansions, the deterministic work measure the
// region stage's work-gated plateau stop counts (never read by routing).
// pd22route: per thread, so each fallback path counts only its own work.
thread_local long long gSearchPops = 0;
// Part 236 (trace only): PD39ROUTE_REGION_SPEC. While non-null, every node a search pops appends its tile (y * nx + x)
// here, and rerouteNetPieces appends each attempted piece's bounding box (pattern-first reads its L / Z edges) -- what
// a reroute read, for the speculative-exact ceiling.
thread_local std::vector<int> *gReadTiles = nullptr;
thread_local int gReadNx = 0;
std::map<int, std::pair<double, double>> gRegionSpecTotal; // Part 236: per B, pops and time units summed
std::mutex gRegionSpecMutex; // portfolio variants run region stages on other threads
std::vector<int> gRegionSpec; // Part 236: PD39ROUTE_REGION_SPEC window sizes (empty: off)
struct SpecWindow { // one window size's tally, per round
  int B = 0;
  long long win = 0, inWin = 0, nets = 0, conflicts = 0;
  double pops = 0, conflictPops = 0, units = 0, winSum = 0, winMax = 0;
  std::vector<long long> stamp; // per tile: 1 + the window that last wrote it
};
// Part 138: set when a search's box may have limited it (MSMVResult::boxLimited, or the no-path retry);
// a caller clears it before a reroute and reads it after. Never read by routing itself.
thread_local bool gBoxLimited = false;
// Part 138 (trace only, PD39ROUTE_SEARCH_TRACE=1): per thread, what each successful search cost against
// what its heuristic expected. ratio = found cost / (hScale x Manhattan length from the path's source end
// to its sink); fill = pops / box cells. Buckets weight both by count and by pops (where the work is).
// Never read by routing.
bool gSearchTraceOn = false;
struct SearchTraceStats {
  static constexpr int kR = 6; // ratio < 2, 2-10, 10-100, 100-1e3, >= 1e3, heuristic 0 (scale or length)
  static constexpr int kF = 4; // fill < 0.1, 0.1-0.5, 0.5-0.9, >= 0.9
  long long n = 0, pops = 0;
  long long nR[kR] = {}, popsR[kR] = {}, nF[kF] = {}, popsF[kF] = {};
  void add(double ratio, bool zero, double fill, long long p) {
    const int r = zero ? 5 : ratio < 2 ? 0 : ratio < 10 ? 1 : ratio < 100 ? 2 : ratio < 1000 ? 3 : 4;
    const int f = fill < 0.1 ? 0 : fill < 0.5 ? 1 : fill < 0.9 ? 2 : 3;
    ++n;
    pops += p;
    ++nR[r];
    popsR[r] += p;
    ++nF[f];
    popsF[f] += p;
  }
};
thread_local SearchTraceStats gSearchTrace;

// pd38route: a search region limit (slow tier on the dependency graph).
// While gSearchLimitOn, a search whose box would leave gSearchLimit, or
// that would need the no-path retry, sets gSearchWantedOut and finds
// nothing; the caller puts its net back and defers it.
thread_local bool gSearchLimitOn = false, gSearchWantedOut = false;
thread_local int gSearchLimitX0 = 0, gSearchLimitY0 = 0, gSearchLimitX1 = -1, gSearchLimitY1 = -1;

// Part 153 (trace only): PD39ROUTE_SEARCH_DUMP=prefix,every,minpops writes every `every`-th region-stage search
// that expanded at least `minpops` nodes as a binary instance (prefix.<n>.bin) -- the box, its 2D edge costs as the
// search saw them, sources, sinks, the cost it found and its pops -- so a parallel scheme's ceiling can be measured
// offline on real searches (gr/search_parallel_sim.py). Never read by routing.
// Part 197: a fourth field `all` (prefix,every,minpops,all) samples every MSMV search of the run, not only the
// sequential region stage's, and each instance's tail carries a fourth value: 1 if the search ran inside a region
// stage's reroute, 2 inside a slow-tier batch, 0 elsewhere.
struct SearchDump {
  std::string prefix;
  long long every = 0, minPops = 0;
  bool all = false;
  std::atomic<long long> seen{0}, written{0};
};
SearchDump gSearchDump;
thread_local bool gSearchDumpHere = false; // set by the region stage around its reroutes
thread_local int gSlowTaskRoundHere = -1;  // Part 197 (trace): the slow round whose batch task this thread is in
thread_local bool gRegionTaskHere = false; // Part 197 (trace): this thread is in a batched region stage's task
// Part 157 (BEST_RESULTS_PLAN.md track A, step A1; trace only): PD39ROUTE_REGION_A1=r1,r2,... -- at the start of
// each listed round, path A's region stage replays the round's reroutes through the slow tier's batched
// executor (runSlowBatched: snapshots, commit in net order, "fresh" conflicts carried) on copies of its state,
// and measures the sequential round's exact dependency chain. Nothing of the replay is kept: routes are
// byte-identical with it on.
std::vector<int> gRegionA1Rounds;
thread_local bool gA1Dry = false; // inside a replay: run-wide counters are left alone
// Part 165: the threads a batched region stage may use on this thread (0 = PD37ROUTE_THREADS). Portfolio
// variants that run at once each get an equal share, instead of all the threads each (Part 163: four variants
// at 8 threads each oversubscribed the machine). Results do not depend on the thread count.
// Part 165: the late-stage portfolio's variants running at the same time share the machine's cores. Every
// batched round asks again: cores / (variants still running), at most PD37ROUTE_THREADS -- so the threads of a
// variant that has finished go to the ones still running. Batched results do not depend on the thread count.
struct ThreadShare {
  std::atomic<int> running{0};
  std::atomic<int> primary{0}; // Part 168: 1 while path A's own variant runs beside speculative ones
};
thread_local ThreadShare *tShare = nullptr;
thread_local bool tPrimary = false; // Part 168: this thread runs path A's own variant
extern int gThreads; // PD37ROUTE_THREADS, defined with the worker pool
int shareCores() {
  static const int cores = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
  return cores;
}
int batchThreads() {
  if (!tShare) {
    return gThreads;
  }
  const int running = std::max(1, tShare->running.load(std::memory_order_relaxed));
  // Part 168: while path A's own variant runs, it keeps its full share and the speculative variants beside it
  // split what is left; the routes are the same at any thread count, so this changes only the time.
  if (tShare->primary.load(std::memory_order_relaxed) > 0) {
    const int own = std::max(1, std::min(gThreads, shareCores()));
    if (tPrimary) {
      return own;
    }
    return std::max(1, std::min(gThreads, (shareCores() - own) / std::max(1, running - 1)));
  }
  return std::max(1, std::min(gThreads, shareCores() / running));
}

// Part 150: the wall-aware heuristic (PD39ROUTE_REGION_WALL_H=B[,from]). A route from (x, y) to a sink at (sx, sy)
// crosses every column boundary between x and sx on some horizontal edge, and every row boundary between y and sy
// on some vertical edge -- different edges -- so the sum, over those columns, of the cheapest horizontal edge in
// the column, plus the same over the rows with vertical edges, is a lower bound on its remaining cost (Manhattan
// distance x the cheapest edge anywhere is the special case). Consistent: a step along a horizontal edge changes
// the bound by at most its column's minimum, which is at most that edge's cost. The minimum is taken over the rows
// (columns) the search box covers, from a table of minima per block of B rows (columns), so a gapless congested
// wall is charged in full while a cheap gap still counts as one. The table must stay a lower bound while costs
// move: costs only fall when usage falls, so regionNegotiate rebuilds it at each round start and, before each
// reroute, lowers the blocks on the net's current route to their cost without the net.
struct WallBound {
  int B = 0, nbx = 0, nby = 0, amount = 2;
  std::vector<double> minH; // minH[x * nby + by]: cheapest H edge x -> x+1 in rows of block by
  std::vector<double> minV; // minV[y * nbx + bx]: cheapest V edge y -> y+1 in columns of block bx
  std::vector<double> P, Q; // per search: prefix sums of the column / row minima across the box
  int x0 = 0, y0 = 0;       // per search: the box origin P and Q are indexed from
  long long builds = 0, lowered = 0;
};
thread_local WallBound *gWall = nullptr;

double wireCostH(const Prices &pr, size_t e, int amount);
double wireCostV(const Prices &pr, size_t e, int amount);

void wallBuild(WallBound &wb, const RoutingGrid &g, const Prices &pr) {
  const int B = wb.B;
  wb.nbx = (g.nx + B - 1) / B;
  wb.nby = (g.ny + B - 1) / B;
  const double inf = std::numeric_limits<double>::infinity();
  wb.minH.assign(static_cast<size_t>(std::max(g.nx - 1, 0)) * wb.nby, inf);
  wb.minV.assign(static_cast<size_t>(std::max(g.ny - 1, 0)) * wb.nbx, inf);
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      double &m = wb.minH[static_cast<size_t>(x) * wb.nby + y / B];
      m = std::min(m, wireCostH(pr, g.hIndex(x, y, 0), wb.amount));
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      double &m = wb.minV[static_cast<size_t>(y) * wb.nbx + x / B];
      m = std::min(m, wireCostV(pr, g.vIndex(x, y, 0), wb.amount));
    }
  }
  ++wb.builds;
}

// Lowers the blocks holding `charges`' edges to those edges' cost with the charges' own usage removed (what they
// will cost once the net is ripped up). `usage` is the live usage the prices read; restored before returning.
void wallLower(WallBound &wb, const RoutingGrid &g, const Prices &pr, Usage &usage,
               const std::vector<ChargeRecord> &charges) {
  for (const ChargeRecord &c : charges) {
    for (int t = c.a; t < c.b; ++t) {
      if (c.horizontal) {
        const size_t e = g.hIndex(t, c.cross, 0);
        usage.h[e] -= c.amount;
        const double v = wireCostH(pr, e, wb.amount);
        usage.h[e] += c.amount;
        double &m = wb.minH[static_cast<size_t>(t) * wb.nby + c.cross / wb.B];
        if (v < m) {
          m = v;
          ++wb.lowered;
        }
      } else {
        const size_t e = g.vIndex(c.cross, t, 0);
        usage.v[e] -= c.amount;
        const double v = wireCostV(pr, e, wb.amount);
        usage.v[e] += c.amount;
        double &m = wb.minV[static_cast<size_t>(t) * wb.nbx + c.cross / wb.B];
        if (v < m) {
          m = v;
          ++wb.lowered;
        }
      }
    }
  }
}

// Per search: P[i] = sum of the column minima of columns x0 .. x0+i-1 over the box's rows; Q likewise for rows.
void wallPrefix(WallBound &wb, int x0, int y0, int x1, int y1) {
  wb.x0 = x0;
  wb.y0 = y0;
  const int by0 = y0 / wb.B, by1 = y1 / wb.B, bx0 = x0 / wb.B, bx1 = x1 / wb.B;
  wb.P.assign(static_cast<size_t>(x1 - x0 + 1), 0.0);
  for (int x = x0; x < x1; ++x) {
    double m = std::numeric_limits<double>::infinity();
    for (int by = by0; by <= by1; ++by) {
      m = std::min(m, wb.minH[static_cast<size_t>(x) * wb.nby + by]);
    }
    wb.P[x - x0 + 1] = wb.P[x - x0] + m;
  }
  wb.Q.assign(static_cast<size_t>(y1 - y0 + 1), 0.0);
  for (int y = y0; y < y1; ++y) {
    double m = std::numeric_limits<double>::infinity();
    for (int bx = bx0; bx <= bx1; ++bx) {
      m = std::min(m, wb.minV[static_cast<size_t>(y) * wb.nbx + bx]);
    }
    wb.Q[y - y0 + 1] = wb.Q[y - y0] + m;
  }
}

// Part 197: PD39ROUTE_SEARCH_BIDIR=1 -- the MSMV search from both ends. Part 196 measured why the late searches
// flood their boxes: the sink pin sits in a small expensive pocket (the hotspot) and the tree in cheap open ground,
// so 99.7% of the median heavy search's box is cheaper to reach from the sources than the route found while 0.19%
// is cheaper to finish from; exact two-ended search needed 27.6x fewer expansions on 188 real searches.
//
// Bidirectional Dijkstra inside the same box: one search from the sources, one from the sinks, the side with fewer
// settled nodes expanded next (so the work is about twice the cheaper side's, whichever that is); `mu` is the
// cheapest meeting seen when an edge is relaxed onto a node the other side has reached; stop when the two queue
// tops sum to at least mu (or, with one queue empty, when the other's top reaches mu). Exact: the route costs what
// the one-ended search's does (the self-test compares them); among equal-cost routes it may be another one, so a
// run with the setting is not byte-identical to one without. No heuristic is used (the Manhattan bound explains
// 0.0000% of a late found cost, Part 196), so the wall bound and the evidence-driven boxes, which rest on it, are
// refused with this setting; boxLimited is still a proof: a route leaving the box passes a growable border node b
// after a prefix inside the box, so it costs at least g(b) -- the smallest forward distance settled on such a
// border, or the forward queue's top if the cheapest such node was never settled (so a box with a growable side
// is reported limited more often than the one-ended proof would; a box covering the grid never is).
bool gSearchBidir = false;
// Part 199: PD39ROUTE_SEARCH_BIDIR=2 -- the two-ended search with the one-ended search's heuristic on both sides
// (bidirectional A*, consistent average potentials). Part 198: without it the fallback of the zero-overflow designs
// did 20-60% more expansions, their region stages ending while the WL term still guides a search; on uniform samples
// (adaptec3 5.72 M one-ended, 3.31 M two-ended, 2.60 M with potentials; newblue1 17.99 / 1.67 / 1.58 M) it is as
// good as choosing the better search per search. With t(v) = hScale x the Manhattan distance to the sinks' bounding
// box and s(v) likewise to the sources', p = (t - s) / 2 changes by at most hScale per step and every edge costs at
// least hScale, so the reduced costs c(u, v) - p(u) + p(v) are >= 0. A super source at pS = min over sources of p
// and a super sink at pT = max over sinks keep their zero-cost entry edges non-negative. Forward key d + p - pS,
// backward key d - p + pT; a path's reduced cost is its cost + pT - pS, so the stop compares with mu + pT - pS.
// With hScale 0 (the WL term underflowed) p is 0 and this is value 1's search.
bool gSearchBidirPotentials = false;
std::atomic<long long> gBidirSearches{0}, gBidirFwd{0}, gBidirBwd{0}; // trace: searches and settled nodes per side

// bidirMSMV, part 1: the next statements of the test
template <class T0, class T1, class T2> void bidirMSMVPart1(T0 &region, T1 &pf, T2 &pb) {
  pf.start(region.heapPos.data());
  pb.start(region.heapPosB.data());
}

// bidirMSMV, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void bidirMSMVPart2(T0 &region, T1 &sources, T2 &sinks, T3 &tx0, T4 &tx1, T5 &ty0, T6 &ty1, T7 &ux0, T8 &ux1, T9 &uy0, T10 &uy1, T11 &haveT, T12 &haveS) {
  for (const Point &q : sinks) {
    if (region.inRegion(q.x, q.y)) {
      tx0 = haveT ? std::min(tx0, q.x) : q.x;
      tx1 = haveT ? std::max(tx1, q.x) : q.x;
      ty0 = haveT ? std::min(ty0, q.y) : q.y;
      ty1 = haveT ? std::max(ty1, q.y) : q.y;
      haveT = true;
    }
  }
  for (const PathNode &q : sources) {
    if (region.inRegion(q.x, q.y)) {
      ux0 = haveS ? std::min(ux0, q.x) : q.x;
      ux1 = haveS ? std::max(ux1, q.x) : q.x;
      uy0 = haveS ? std::min(uy0, q.y) : q.y;
      uy1 = haveS ? std::max(uy1, q.y) : q.y;
      haveS = true;
    }
  }
}

// bidirMSMV, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void bidirMSMVPart3(T0 &region, T1 &sources, T2 &sinks, T3 &haveT, T4 &haveS, T5 &pot, T6 &pS, T7 &pT) {
  for (const PathNode &q : sources) {
    if (region.inRegion(q.x, q.y)) {
      pS = std::min(pS, pot(q.x, q.y));
    }
  }
  for (const Point &q : sinks) {
    if (region.inRegion(q.x, q.y)) {
      pT = std::max(pT, pot(q.x, q.y));
    }
  }
  if (!haveS || !haveT) {
    pS = pT = 0.0;
  }
}

// bidirMSMV, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void bidirMSMVPart4(T0 &region, T1 &sources, T2 &pf, T3 &pot, T4 &pS, T5 &same) {
  for (const PathNode &s : sources) {
    if (!region.inRegion(s.x, s.y)) {
      continue;
    }
    const int i = region.idx(s.x, s.y, 0);
    if (region.sinkAt(i) >= 0 && (same < 0 || i < same)) {
      same = i;
    }
    if (region.distAt(i) != 0.0) { // a source listed twice enters once
      region.setDist(i, 0.0, -1);
      pf.push(pot(s.x, s.y) - pS, i);
    }
  }
}

// bidirMSMV, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void bidirMSMVPart5(T0 &region, T1 &sinks, T2 &pb, T3 &pot, T4 &pT) {
  for (size_t k = 0; k < sinks.size(); ++k) {
    if (!region.inRegion(sinks[k].x, sinks[k].y)) {
      continue;
    }
    const int i = region.idx(sinks[k].x, sinks[k].y, 0);
    if (region.sinkAt(i) != static_cast<int>(k)) {
      continue; // a tile listed twice: its last listing owns it (markSink)
    }
    region.distAtB(i);
    region.setDistB(i, 0.0, -1);
    pb.push(pT - pot(sinks[k].x, sinks[k].y), i);
  }
}

// bidirMSMV, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27> void bidirMSMVPart6(T0 &g, T1 &prices, T2 &region, T3 &x0, T4 &y0, T5 &x1, T6 &y1, T7 &inf, T8 &amount, T9 &pf, T10 &pb, T11 &pot, T12 &pS, T13 &pT, T14 &off, T15 &growX0, T16 &growX1, T17 &growY0, T18 &growY1, T19 &mu, T20 &minEdgeG, T21 &topF, T22 &meetF, T23 &meetB, T24 &nf, T25 &nb, T26 &isH, T27 &isV) {
  for (;;) {
    const bool ef = pf.empty(), eb = pb.empty();
    topF = ef ? inf : pf.top().priority;
    const double tb = eb ? inf : pb.top().priority;
    if (ef && eb) {
      break;
    }
    if (ef ? tb >= mu + off : eb ? topF >= mu + off : topF + tb >= mu + off) {
      break;
    }
    const bool fwd = eb || (!ef && nf <= nb);
    SearchHeap &pq = fwd ? pf : pb;
    const int i = pq.top().index;
    pq.pop();
    ++gSearchPops;
    int x, y;
    region.coordsOf2D(i, x, y);
    if (gReadTiles) {
      gReadTiles->push_back(y * gReadNx + x); // Part 236
    }
    const double d = fwd ? region.distAt(i) : region.distAtB(i);
    if (fwd) {
      ++nf;
      if ((x == x0 && growX0) || (x == x1 && growX1) || (y == y0 && growY0) || (y == y1 && growY1)) {
        minEdgeG = std::min(minEdgeG, d);
      }
    } else {
      ++nb;
    }
    auto relax = [&](int ni, int nx_, int ny_, double w) {
      const double nd = d + w;
      if (fwd) {
        if (nd < region.distAt(ni)) {
          region.setDist(ni, nd, i);
          pf.push(nd + pot(nx_, ny_) - pS, ni);
        }
        const double od = region.peekB(ni);
        if (nd + od < mu) {
          mu = nd + od;
          meetF = i;
          meetB = ni;
        }
      } else {
        if (nd < region.distAtB(ni)) {
          region.setDistB(ni, nd, i);
          pb.push(nd - pot(nx_, ny_) + pT, ni);
        }
        const double od = region.peek(ni);
        if (nd + od < mu) {
          mu = nd + od;
          meetF = ni;
          meetB = i;
        }
      }
    };
    if (isH) {
      if (region.inRegion(x - 1, y)) {
        relax(i - 1, x - 1, y, wireCostH(prices, g.hIndex(x - 1, y, 0), amount));
      }
      if (region.inRegion(x + 1, y)) {
        relax(i + 1, x + 1, y, wireCostH(prices, g.hIndex(x, y, 0), amount));
      }
    }
    if (isV) {
      if (region.inRegion(x, y - 1)) {
        relax(i - region.w, x, y - 1, wireCostV(prices, g.vIndex(x, y - 1, 0), amount));
      }
      if (region.inRegion(x, y + 1)) {
        relax(i + region.w, x, y + 1, wireCostV(prices, g.vIndex(x, y, 0), amount));
      }
    }
  }
}

// bidirMSMV, part 7: the next statements of the test
template <class T0, class T1> void bidirMSMVPart7(T0 &nf, T1 &nb) {
  gBidirSearches.fetch_add(1, std::memory_order_relaxed);
  gBidirFwd.fetch_add(nf, std::memory_order_relaxed);
  gBidirBwd.fetch_add(nb, std::memory_order_relaxed);
}

// bidirMSMV, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3> void bidirMSMVPart8(T0 &region, T1 &meetF, T2 &meetB, T3 &nodes) {
  for (int i = meetF; i != -1; i = region.parent[i]) {
    nodes.push_back(i);
  }
  std::reverse(nodes.begin(), nodes.end());
  for (int i = meetB; i != -1; i = region.parentB[i]) {
    nodes.push_back(i);
  }
}

// bidirMSMV, part 9: the next statements of the test
template <class T0, class T1, class T2> void bidirMSMVPart9(T0 &region, T1 &nodes, T2 &end) {
  for (size_t k = 0; k < nodes.size(); ++k) {
    if (region.sinkAt(nodes[k]) >= 0) {
      end = k;
      break;
    }
  }
}

// bidirMSMV, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3> void bidirMSMVPart10(T0 &region, T1 &nodes, T2 &end, T3 &begin) {
  for (size_t k = 0; k <= end; ++k) {
    if (region.peek(nodes[k]) == 0.0 && region.parent[nodes[k]] == -1) {
      begin = k;
    }
  }
}

// bidirMSMV, part 11: Part 199: with potentials an unsettled border node b has g(b) + p(b) - pS >= the forward top, and the rest of a
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void bidirMSMVPart11(T0 &region, T1 &result, T2 &foundCost, T3 &pS, T4 &nodeOf, T5 &growX0, T6 &growX1, T7 &growY0, T8 &growY1, T9 &mu, T10 &minEdgeG, T11 &topF, T12 &nodes, T13 &end, T14 &begin, T15 &simple) {
  for (size_t k = begin; k <= end; ++k) {
    const auto it = std::find(simple.begin(), simple.end(), nodes[k]);
    if (it != simple.end()) {
      simple.erase(it + 1, simple.end());
    } else {
      simple.push_back(nodes[k]);
    }
  }
  result.found = true;
  result.sinkIndex = region.sinkAt(simple.back());
  for (int i : simple) {
    result.path.push_back(nodeOf(i));
  }
  foundCost = mu;
  // Part 199: with potentials an unsettled border node b has g(b) + p(b) - pS >= the forward top, and the rest of a
  // route through it costs at least hScale x its distance to the sinks' box, which is >= max(0, 2 p(b)); so the
  // route costs at least top + pS + |p(b)| >= top + pS.
  result.boxLimited =
      (growX0 || growX1 || growY0 || growY1) && std::min(minEdgeG, topF + pS) < mu - 1e-9 * std::max(1.0, mu);
  if (result.boxLimited) {
    gBoxLimited = true;
  }
}

bool bidirMSMV(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp, SearchRegion &region,
               const std::vector<PathNode> &sources, const std::vector<Point> &sinks, int width, int x0, int y0,
               int x1, int y1, MSMVResult &result, double &foundCost) {
  const double inf = std::numeric_limits<double>::infinity();
  const int amount = width + g.minSpacing[0];
  SearchHeap &pf = region.heap, &pb = region.heapB;
  bidirMSMVPart1(region, pf, pb);
  const double hHalf = gSearchBidirPotentials ? 0.5 * heuristicScale(prices) : 0.0;
  int tx0 = 0, tx1 = 0, ty0 = 0, ty1 = 0, ux0 = 0, ux1 = 0, uy0 = 0, uy1 = 0; // the sinks' box, the sources' box
  bool haveT = false, haveS = false;
  bidirMSMVPart2(region, sources, sinks, tx0, tx1, ty0, ty1, ux0, ux1, uy0, uy1, haveT, haveS);
  auto pot = [&](int x, int y) {
    if (hHalf == 0.0 || !haveT || !haveS) {
      return 0.0;
    }
    const int dt = std::max({0, tx0 - x, x - tx1}) + std::max({0, ty0 - y, y - ty1});
    const int ds = std::max({0, ux0 - x, x - ux1}) + std::max({0, uy0 - y, y - uy1});
    return hHalf * static_cast<double>(dt - ds);
  };
  double pS = inf, pT = -inf;
  bidirMSMVPart3(region, sources, sinks, haveT, haveS, pot, pS, pT);
  const double off = pT - pS; // reduced cost of a path = its cost + off
  int same = -1; // a source tile that is a sink: the empty route, as the one-ended search finds at its first pop
  bidirMSMVPart4(region, sources, pf, pot, pS, same);
  auto nodeOf = [&](int i) {
    int x, y;
    region.coordsOf2D(i, x, y);
    return PathNode{x, y, 0};
  };
  if (same >= 0) {
    ++gSearchPops;
    result.found = true;
    result.sinkIndex = region.sinkAt(same);
    result.path.push_back(nodeOf(same));
    foundCost = 0.0;
    return true;
  }
  bidirMSMVPart5(region, sinks, pb, pot, pT);
  const bool growX0 = x0 > 0, growX1 = x1 < g.nx - 1, growY0 = y0 > 0, growY1 = y1 < g.ny - 1;
  double mu = inf, minEdgeG = inf, topF = inf;
  int meetF = -1, meetB = -1;
  long long nf = 0, nb = 0;
  const bool isH = lp.isH(0), isV = lp.isV(0);
  bidirMSMVPart6(g, prices, region, x0, y0, x1, y1, inf, amount, pf, pb, pot, pS, pT, off, growX0, growX1, growY0, growY1, mu, minEdgeG, topF, meetF, meetB, nf, nb, isH, isV);
  bidirMSMVPart7(nf, nb);
  if (meetF < 0) {
    return false;
  }
  std::vector<int> nodes;
  bidirMSMVPart8(region, meetF, meetB, nodes);
  size_t end = nodes.size() - 1;
  bidirMSMVPart9(region, nodes, end);
  size_t begin = 0;
  bidirMSMVPart10(region, nodes, end, begin);
  std::vector<int> simple;
  bidirMSMVPart11(region, result, foundCost, pS, nodeOf, growX0, growX1, growY0, growY1, mu, minEdgeG, topF, nodes, end, begin, simple);
  return true;
}

// multiSourceDijkstra, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void multiSourceDijkstraPart1(T0 &sources, T1 &sinks, T2 &xa, T3 &xb, T4 &ya, T5 &yb) {
  for (const PathNode &s : sources) {
    xa = std::min(xa, s.x);
    xb = std::max(xb, s.x);
    ya = std::min(ya, s.y);
    yb = std::max(yb, s.y);
  }
  for (const Point &s : sinks) {
    xa = std::min(xa, s.x);
    xb = std::max(xb, s.x);
    ya = std::min(ya, s.y);
    yb = std::max(yb, s.y);
  }
}

// multiSourceDijkstra, part 2: O(1) "is this tile a sink, and which one" lookup, scoped to this call
template <class T0, class T1, class T2, class T3, class T4, class T5> void multiSourceDijkstraPart2(T0 &region, T1 &sinks, T2 &x0, T3 &x1, T4 &y0, T5 &y1) {
  region.reset(x0, y0, x1 - x0 + 1, y1 - y0 + 1, 1, gSearchBidir);

  // O(1) "is this tile a sink, and which one" lookup, scoped to this call
  // only -- sinks can number in the hundreds for a large net, and a linear
  // scan per popped node would make this quadratic in the net's pin count.
  // Part 154: a dense per-tile mark in the region instead of a hash map (later duplicates win, as they did).
  for (size_t i = 0; i < sinks.size(); ++i) {
    if (region.inRegion(sinks[i].x, sinks[i].y)) {
      region.markSink(region.idx(sinks[i].x, sinks[i].y, 0), static_cast<int>(i));
    }
  }
}

// multiSourceDijkstra, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void multiSourceDijkstraPart3(T0 &sinks, T1 &sx0, T2 &sx1, T3 &sy0, T4 &sy1) {
  for (const Point &s : sinks) {
    sx0 = std::min(sx0, s.x);
    sx1 = std::max(sx1, s.x);
    sy0 = std::min(sy0, s.y);
    sy1 = std::max(sy1, s.y);
  }
}

// multiSourceDijkstra, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void multiSourceDijkstraPart4(T0 &x0, T1 &x1, T2 &y0, T3 &y1, T4 &wall) {
  if (wall) {
    wallPrefix(*wall, x0, y0, x1, y1);
  }
}

// multiSourceDijkstraLambdaHeuristic: the body of the helper heuristic of multiSourceDijkstra.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto multiSourceDijkstraLambdaHeuristic(T0 &sinks, T1 &boxHeuristic, T2 &hScale, T3 &sx0, T4 &sx1, T5 &sy0, T6 &sy1, T7 &wall, T8 &colSum, T9 &rowSum, int x, int y) {
  if (wall) {
    if (boxHeuristic) {
      return (x < sx0 ? colSum(x, sx0) : x > sx1 ? colSum(sx1, x) : 0.0) +
             (y < sy0 ? rowSum(y, sy0) : y > sy1 ? rowSum(sy1, y) : 0.0);
    }
    double best = std::numeric_limits<double>::infinity();
    for (const Point &s : sinks) {
      best = std::min(best, colSum(x, s.x) + rowSum(y, s.y));
    }
    return best;
  }
  if (boxHeuristic) {
    return hScale * static_cast<double>(std::max({0, sx0 - x, x - sx1}) + std::max({0, sy0 - y, y - sy1}));
  }
  int best = std::numeric_limits<int>::max();
  for (const Point &s : sinks) {
    best = std::min(best, std::abs(x - s.x) + std::abs(y - s.y));
  }
  return hScale * static_cast<double>(best);
}

// multiSourceDijkstraStep: one statement of multiSourceDijkstra that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> std::optional<MSMVResult> multiSourceDijkstraStep(T0 &g, T1 &prices, T2 &lp, T3 &region, T4 &sources, T5 &sinks, T6 &width, T7 &x0, T8 &x1, T9 &y0, T10 &y1, T11 &heuristic, T12 &result, T13 &foundCost) {
if (gSearchBidir) { // Part 197
  if (!bidirMSMV(g, prices, lp, region, sources, sinks, width, x0, y0, x1, y1, result, foundCost)) {
    return std::optional<MSMVResult>(result);
  }
} else {
  SearchHeap &pq = region.heap;
  pq.start(region.heapPos.data());

  for (const PathNode &s : sources) {
    if (!region.inRegion(s.x, s.y)) {
      continue;
    }
    // vroute's s.l<0 ("reachable at any layer") case collapses to the one
    // synthetic layer, same as boundedDijkstra's own p1Layer -- there is
    // no "any layer" to search among anymore.
    {
      int i = region.idx(s.x, s.y, 0);
      region.distAt(i); // Part 154: a node's queue slot is valid once touched
      region.setDist(i, 0.0, -1);
      pq.push(heuristic(s.x, s.y), i, /*source=*/true);
    }
  }

  int foundIdx = -1;
  // Part 138: the smallest f = g + h of any popped node on a box edge that could grow (an edge on the
  // grid border cannot) -- the proof below the loop.
  const bool growX0 = x0 > 0, growX1 = x1 < g.nx - 1, growY0 = y0 > 0, growY1 = y1 < g.ny - 1;
  double minEdgeF = std::numeric_limits<double>::infinity();
  while (!pq.empty()) {
    const SearchHeap::Item top = pq.top();
    pq.pop();
    const int i = top.index;
    const double d = region.distAt(i); // Part 158: an entry's distance is its node's (decrease-key)
    ++gSearchPops;
    int x, y;
    const int l = 0;
    region.coordsOf2D(i, x, y);
    if (gReadTiles) {
      gReadTiles->push_back(y * gReadNx + x); // Part 236
    }
    if (const int sk = region.sinkAt(i); sk >= 0) {
      foundIdx = i;
      result.sinkIndex = sk;
      break;
    }
    if ((x == x0 && growX0) || (x == x1 && growX1) || (y == y0 && growY0) || (y == y1 && growY1)) {
      minEdgeF = std::min(minEdgeF, top.priority);
    }
    int amount = width + g.minSpacing[l];

    relaxNeighbours(g, prices, lp, region, pq, heuristic, x, y, l, i, d, amount);
    // No via block here -- see boundedDijkstra's own identical comment.
  }

  if (foundIdx < 0) {
    return std::optional<MSMVResult>(result);
  }

  result.found = true;
  // Part 138 (nv12route's proof, Part 54, for this cost model): every edge costs at least hScale (the
  // present-demand cost is wl + hist * cong^5 + lambda * amount with wl = hScale; lambda pricing >= 1;
  // refinement >= kRefineEps), and h is hScale x a Manhattan distance to the sinks (or to their box), so h
  // is consistent: nodes pop in nondecreasing f, each popped node's g exact within the box. A route that
  // leaves the box does so first at some growable edge node b, after a prefix inside the box, so it costs
  // at least g(b) + hScale x dist(b, nearest sink) >= f(b). If b popped before the sink, minEdgeF <= f(b);
  // if it never popped, f(b) >= C, the found cost. So unless minEdgeF < C, no route outside is cheaper.
  {
    const double found = region.distAt(foundIdx);
    result.boxLimited = minEdgeF < found - 1e-9 * std::max(1.0, found);
    if (result.boxLimited) {
      gBoxLimited = true;
    }
  }
  for (int i = foundIdx; i != -1; i = region.parent[i]) {
    int x, y, l;
    region.coordsOf(i, x, y, l);
    result.path.push_back({x, y, l});
  }
  std::reverse(result.path.begin(), result.path.end());
  foundCost = region.distAt(foundIdx);
} // one-ended
  return std::nullopt;
}

// multiSourceDijkstra, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void multiSourceDijkstraPart5(T0 &g, T1 &prices, T2 &lp, T3 &sources, T4 &sinks, T5 &width, T6 &x0, T7 &x1, T8 &y0, T9 &y1, T10 &hScale, T11 &result, T12 &foundCost, T13 &popsAtSearchStart) {
  if ((gSearchDumpHere || gSearchDump.all) && gSearchDump.every > 0 &&
      gSearchPops - popsAtSearchStart >= gSearchDump.minPops &&
      gSearchDump.seen.fetch_add(1) % gSearchDump.every == 0) { // Part 153 (trace only)
    const long long n = gSearchDump.written.fetch_add(1);
    FILE *f = std::fopen((gSearchDump.prefix + "." + std::to_string(n) + ".bin").c_str(), "wb");
    if (f) {
      const int32_t hdr[6] = {x0, y0, x1 - x0 + 1, y1 - y0 + 1, static_cast<int32_t>(sources.size()),
                              static_cast<int32_t>(sinks.size())};
      std::fwrite(hdr, sizeof hdr, 1, f);
      for (const PathNode &p : sources) {
        const int32_t xy[2] = {p.x, p.y};
        std::fwrite(xy, sizeof xy, 1, f);
      }
      for (const Point &p : sinks) {
        const int32_t xy[2] = {p.x, p.y};
        std::fwrite(xy, sizeof xy, 1, f);
      }
      const int amount = width + g.minSpacing[0];
      std::vector<double> costs;
      for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x < x1; ++x) {
          costs.push_back(lp.isH(0) ? wireCostH(prices, g.hIndex(x, y, 0), amount) : -1.0);
        }
      }
      for (int y = y0; y < y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
          costs.push_back(lp.isV(0) ? wireCostV(prices, g.vIndex(x, y, 0), amount) : -1.0);
        }
      }
      std::fwrite(costs.data(), sizeof(double), costs.size(), f);
      const double tail[4] = {foundCost, static_cast<double>(gSearchPops - popsAtSearchStart), hScale,
                              gSearchDumpHere || gRegionTaskHere ? 1.0 : gSlowTaskRoundHere >= 0 ? 2.0 : 0.0};
      std::fwrite(tail, sizeof tail, 1, f);
      std::fclose(f);
    }
  }
  if (gSearchTraceOn) { // Part 138 (trace only)
    const PathNode &a = result.path.front(), &b = result.path.back();
    const double expect = hScale * static_cast<double>(std::abs(a.x - b.x) + std::abs(a.y - b.y));
    const double cells = static_cast<double>(x1 - x0 + 1) * static_cast<double>(y1 - y0 + 1);
    const long long p = gSearchPops - popsAtSearchStart;
    const double found = foundCost;
    gSearchTrace.add(expect > 0 ? found / expect : 0.0, !(expect > 0), static_cast<double>(p) / cells, p);
  }
}

MSMVResult multiSourceDijkstra(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                                SearchRegion &region, const std::vector<PathNode> &sources,
                                const std::vector<Point> &sinks, int width, int margin,
                                bool boxHeuristic = false) {
  int xa = sources[0].x, xb = sources[0].x, ya = sources[0].y, yb = sources[0].y;
  multiSourceDijkstraPart1(sources, sinks, xa, xb, ya, yb);
  int x0 = std::max(0, xa - margin), x1 = std::min(g.nx - 1, xb + margin);
  int y0 = std::max(0, ya - margin), y1 = std::min(g.ny - 1, yb + margin);
  if (gSearchLimitOn &&
      (x0 < gSearchLimitX0 || x1 > gSearchLimitX1 || y0 < gSearchLimitY0 || y1 > gSearchLimitY1)) {
    gSearchWantedOut = true; // pd38route: outside the net's region
    return MSMVResult{};
  }
  multiSourceDijkstraPart2(region, sinks, x0, x1, y0, y1);
  const double hScale = heuristicScale(prices);
  int sx0 = sinks[0].x, sx1 = sinks[0].x, sy0 = sinks[0].y, sy1 = sinks[0].y;
  multiSourceDijkstraPart3(sinks, sx0, sx1, sy0, sy1);
  WallBound *const wall = gWall && gWall->B > 0 ? gWall : nullptr;
  multiSourceDijkstraPart4(x0, x1, y0, y1, wall);
  auto colSum = [&](int a, int b) { // columns between a and b (any order), within the box
    a = std::clamp(a, x0, x1) - wall->x0;
    b = std::clamp(b, x0, x1) - wall->x0;
    return a < b ? wall->P[b] - wall->P[a] : wall->P[a] - wall->P[b];
  };
  auto rowSum = [&](int a, int b) {
    a = std::clamp(a, y0, y1) - wall->y0;
    b = std::clamp(b, y0, y1) - wall->y0;
    return a < b ? wall->Q[b] - wall->Q[a] : wall->Q[a] - wall->Q[b];
  };
  auto heuristic = [&](int x, int y) { return multiSourceDijkstraLambdaHeuristic(sinks, boxHeuristic, hScale, sx0, sx1, sy0, sy1, wall, colSum, rowSum, x, y); };
  MSMVResult result;
  double foundCost = std::numeric_limits<double>::infinity();
  const long long popsAtSearchStart = gSearchPops; // Part 138 (trace)
  if (auto optPart = multiSourceDijkstraStep(g, prices, lp, region, sources, sinks, width, x0, x1, y0, y1, heuristic, result, foundCost)) {
    return std::move(*optPart);
  }
  multiSourceDijkstraPart5(g, prices, lp, sources, sinks, width, x0, x1, y0, y1, hScale, result, foundCost, popsAtSearchStart);
  return result;
}

// marginOverride >= 1 (this file's own mechanism: the net's own boxMargin)
// replaces VROUTE_MAX_MARGIN as the starting margin; -1 reproduces
// nv4route exactly. The no-path doubling retry is unchanged either way.
MSMVResult routeStepMSMV(const RoutingGrid &g, const Prices &prices, const LayerPlan &lp,
                          SearchRegion &region, const std::vector<PathNode> &sources,
                          const std::vector<Point> &sinks, int width, int marginOverride = -1,
                          bool boxHeuristic = false) {
  static const int maxMargin = [] {
    const char *m = settings::get("VROUTE_MAX_MARGIN");
    return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
  }();
  int margin = marginOverride >= 1 ? marginOverride : maxMargin;
  for (int attempt = 0; attempt < 6; ++attempt) {
    MSMVResult r = multiSourceDijkstra(g, prices, lp, region, sources, sinks, width, margin, boxHeuristic);
    if (r.found) {
      return r;
    }
    if (gSearchLimitOn) { // pd38route: a retry would widen the box -- defer instead
      gSearchWantedOut = true;
      return MSMVResult{};
    }
    gBoxLimited = true; // Part 138: no path inside the box at all
    margin *= 2;
  }
  return MSMVResult{};
}

// Every tile currently occupied by this net's committed wire, one PathNode
// per tile per layer it's actually on -- the full "already part of the
// tree" source set MSMV needs, not just the original pin locations. Via
// segments (c.l1 != c.l2 at a single x,y) contribute one tile at each of
// the two layers they connect.
std::vector<PathNode> netFootprint(const std::vector<Seg> &segs) {
  std::vector<PathNode> out;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      out.push_back({s.x1, s.y1, s.l1});
      out.push_back({s.x1, s.y1, s.l2});
      continue;
    }
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        out.push_back({x, s.y1, s.l1});
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        out.push_back({s.x1, y, s.l1});
      }
    }
  }
  return out;
}

// Grows the whole net incrementally via MSMV, replacing rn.mst's fixed
// per-edge loop entirely -- the topology itself is decided by this
// process, not read from a precomputed MST. Pin order (which pin starts
// "connected") doesn't matter for correctness, only for which of several
// equal-cost trees comes out; pts[0] is as good a start as any.
void routeNetSlowMSMV(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                       SearchRegion &region, double epsilon, RoutedNet &rn) {
  NetClock netClock(rn.net, kNtMaze); // Part 131
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  std::vector<size_t> remaining;
  for (size_t i = 1; i < rn.pts.size(); ++i) {
    remaining.push_back(i);
  }
  // The starting pin is "connected" with no committed wire yet -- source at
  // "any layer," matching how a fresh pin has never been assigned one.
  std::vector<PathNode> sourceSet = {{rn.pts[0].x, rn.pts[0].y, -1}};

  while (!remaining.empty()) {
    std::vector<Point> sinks;
    for (size_t idx : remaining) {
      sinks.push_back(rn.pts[idx]);
    }

    MSMVResult r = routeStepMSMV(g, prices, lp, region, sourceSet, sinks, rn.net->minWidth,
                                 rn.boxMargin);
    if (!r.found) {
      if (gSearchWantedOut) {
        return; // pd38route: the caller puts the net back and defers it
      }
      fail("vroute: MSMV found no path to any remaining pin even after margin "
           "expansion -- this should not happen on a fully connected grid");
    }

    commitPath(g, prices, usage, epsilon, rn.net->minWidth, r.path, rn.segs, rn.charges);

    size_t reachedIdx = remaining[r.sinkIndex];
    reconcile(nodeLayer, static_cast<int>(reachedIdx), r.path.back().l, rn.pts[reachedIdx], rn.segs);
    // The other end of this path attached somewhere in the existing
    // source set -- record that attachment's layer too, in case it lands
    // on a pin's own point rather than mid-wire.
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == r.path.front().x && rn.pts[i].y == r.path.front().y) {
        reconcile(nodeLayer, static_cast<int>(i), r.path.front().l, rn.pts[i], rn.segs);
      }
    }

    remaining.erase(remaining.begin() + r.sinkIndex);
    sourceSet = netFootprint(rn.segs);
  }

  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

// Part 215 (2026-11-24): fixed-topology slow-tier searches run (VROUTE_MSMV=0) -- the self-test's evidence that its
// congested design reaches this path (review F2: the old test's design never escalated a net, so it passed at 0%).
std::atomic<long long> gFixedTopologySlowRoutes{0};

// Routes one net with the slow tier: same shape as mroute's routeNet.
void routeNetSlow(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                   SearchRegion &region, double epsilon, RoutedNet &rn) {
  gFixedTopologySlowRoutes.fetch_add(1, std::memory_order_relaxed);
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.segs.clear();
  rn.charges.clear();
  std::vector<int> nodeLayer(rn.pts.size(), -1);

  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    int p1Layer = nodeLayer[e.first];
    DijkstraResult r = routeSegment(g, prices, lp, region, p1, p1Layer, p2, rn.net->minWidth,
                                    rn.boxMargin);
    if (!r.found) {
      fail("vroute: no path found between tree points even after margin expansion -- "
           "this should not happen on a fully connected grid");
    }

    commitPath(g, prices, usage, epsilon, rn.net->minWidth, r.path, rn.segs, rn.charges);
    reconcile(nodeLayer, e.first, r.path.front().l, p1, rn.segs);
    reconcile(nodeLayer, e.second, r.path.back().l, p2, rn.segs);
  }

  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

// Giant nets: same fixed-shape, usage-charging exemption as mroute's, using
// whichever tier's charging convention (the two are identical) since giant
// nets never search either way.
void routeGiantNet(const RoutingGrid &g, Usage &usage, const LayerPlan &lp, RoutedNet &rn) {
  std::vector<int> nodeLayer(rn.pts.size(), -1);
  auto chargeH = [&](int y, int a, int b, int l) {
    if (a == b) {
      return;
    }
    int amount = rn.net->minWidth + g.minSpacing[l];
    for (int x = a; x < b; ++x) {
      usage.h[g.hIndex(x, y, l)] += amount;
    }
    rn.charges.push_back({true, y, a, b, l, amount});
  };
  auto chargeV = [&](int x, int a, int b, int l) {
    if (a == b) {
      return;
    }
    int amount = rn.net->minWidth + g.minSpacing[l];
    for (int y = a; y < b; ++y) {
      usage.v[g.vIndex(x, y, l)] += amount;
    }
    rn.charges.push_back({false, x, a, b, l, amount});
  };
  for (auto &e : rn.mst) {
    Point p1 = rn.pts[e.first], p2 = rn.pts[e.second];
    int hl = lp.hLayers.front(), vl = lp.vLayers.front();
    int xa = std::min(p1.x, p2.x), xb = std::max(p1.x, p2.x);
    int ya = std::min(p1.y, p2.y), yb = std::max(p1.y, p2.y);
    int layerAtP1 = hl, layerAtP2 = vl;
    if (xa != xb) {
      chargeH(p1.y, xa, xb, hl);
      rn.segs.push_back({xa, p1.y, hl, xb, p1.y, hl});
    } else {
      layerAtP1 = layerAtP2 = (ya != yb) ? vl : hl;
    }
    if (ya != yb) {
      if (xa != xb) {
        rn.segs.push_back({p2.x, p1.y, hl, p2.x, p1.y, vl});
      }
      chargeV(p2.x, ya, yb, vl);
      rn.segs.push_back({p2.x, ya, vl, p2.x, yb, vl});
    }
    reconcile(nodeLayer, e.first, layerAtP1, p1, rn.segs);
    reconcile(nodeLayer, e.second, layerAtP2, p2, rn.segs);
  }
  for (const Pin &p : rn.net->pins) {
    for (size_t i = 0; i < rn.pts.size(); ++i) {
      if (rn.pts[i].x == p.x && rn.pts[i].y == p.y) {
        reconcile(nodeLayer, static_cast<int>(i), p.layer, rn.pts[i], rn.segs);
        break;
      }
    }
  }
}

// ---------------------------------------------------------------------------
// The loop: phase A (fast tier, exactly nproute's algorithm including its
// cleanup pass) then phase B (escalate whatever's still overflowed to the
// slow tier and keep negotiating).
// ---------------------------------------------------------------------------

long long totalOverflow(const RoutingGrid &g, const Usage &u) {
  (void)g; // capacity now lives in Usage (u.capH/capV); g kept for call-site consistency
  long long total = 0;
  for (size_t i = 0; i < u.h.size(); ++i) {
    if (u.h[i] > u.capH[i]) {
      total += u.h[i] - u.capH[i];
    }
  }
  for (size_t i = 0; i < u.v.size(); ++i) {
    if (u.v[i] > u.capV[i]) {
      total += u.v[i] - u.capV[i];
    }
  }
  return total;
}

bool netOverflowed(const RoutingGrid &g, const Usage &u, const RoutedNet &rn) {
  for (const ChargeRecord &c : rn.charges) {
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        if (u.h[g.hIndex(x, c.cross, c.layer)] > u.capH[g.hIndex(x, c.cross, c.layer)]) {
          return true;
        }
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        if (u.v[g.vIndex(c.cross, y, c.layer)] > u.capV[g.vIndex(c.cross, y, c.layer)]) {
          return true;
        }
      }
    }
  }
  return false;
}

long long overflowOverUnion(const RoutingGrid &g, const Usage &u,
                             const std::vector<ChargeRecord> &a,
                             const std::vector<ChargeRecord> &b) {
  std::vector<std::pair<bool, size_t>> edges;
  auto add = [&](const std::vector<ChargeRecord> &charges) {
    for (const ChargeRecord &c : charges) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          edges.push_back({true, g.hIndex(x, c.cross, c.layer)});
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          edges.push_back({false, g.vIndex(c.cross, y, c.layer)});
        }
      }
    }
  };
  add(a);
  add(b);
  std::sort(edges.begin(), edges.end());
  edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
  long long total = 0;
  for (auto &e : edges) {
    if (e.first) {
      total += std::max(0, u.h[e.second] - u.capH[e.second]);
    } else {
      total += std::max(0, u.v[e.second] - u.capV[e.second]);
    }
  }
  return total;
}

// ---------------------------------------------------------------------------
// pd4route's own mechanism: NTHU-Route 2.0's refinement stage
// (Post_processing.cpp), run on the finished 2D solution before layer
// assignment. See the file header.
// ---------------------------------------------------------------------------

struct RefineSettings {
  bool enabled = true;
  int iters = 20;  // NTHU's iteration_p3
  int boxInit = 10; // NTHU's init_box_size_p3
  int boxInc = 15;  // NTHU's box_size_inc_p3
  AcceptMode accept = AcceptMode::kKeep; // NTHU keeps every reroute
  // Part 213: PD39ROUTE_REFINE_KEEP_ABOVE=N (0 = off): a refinement entered at N or more units of 2D overflow keeps
  // every reroute whatever `accept` says (newblue3: revert threw away half its reroutes, 33318 -> 31434 with keep).
  long long keepAbove = 0;
  // pd5route: PD5ROUTE_REFINE_ORDER=shuffle reroutes each iteration's
  // overflowed nets in a seeded random order (seed PD5ROUTE_SEED, mixed with
  // the iteration) instead of NTHU's fixed (overflow, bbox) order, which on
  // newblue1 re-derived the same routes every iteration once it plateaued.
  bool shuffle = false;
  unsigned seed = 1;
  bool pieces = false; // pd6route: PD6ROUTE_PIECES
  int plateau = 0;            // pd12route: PD12ROUTE_REFINE_PLATEAU (0 = off)
  double plateauGain = 0.01;  // pd12route: PD12ROUTE_PLATEAU_GAIN / 100
  long long plateauMin = 0;   // pd12route: PD12ROUTE_PLATEAU_MIN
  int boxCap = 0;             // pd13route: PD13ROUTE_*_BOX_CAP (0 = uncapped)
  // Part 147: PD39ROUTE_REFINE_ANNEAL=T0,alpha (T0 0 = off): with the revert rule, a worse reroute is kept with
  // probability exp(-added local overflow / T), T = T0 x alpha^iteration; the best state is still what is kept.
  double annealT0 = 0;
  double annealAlpha = 0.9;
  // Part 152: PD39ROUTE_REFINE_SHIFT=k[,radius] (k 0 = off): before refinement's first iteration, legal nets'
  // straight pieces on full edges within `radius` parallel rows (columns) of an overflowed edge are shifted
  // sideways by up to k rows (columns) where every new edge has room -- making room for the overflowed nets.
  int shiftK = 0, shiftRadius = 2;
  // Part 191: PD39ROUTE_REFINE_EVICT=nets[,margin[,blockers[,passes]]] (nets 0 = off): before refinement's first
  // iteration, blocker eviction chains (evictChains) for up to `nets` overflowed nets per pass, `passes` passes
  // while a pass keeps a chain.
  int evictNets = 0, evictMargin = 10, evictBlockers = 8, evictPasses = 3;
  // Part 168: PD39ROUTE_REFINE_STOP=W (0 = off): below PD12ROUTE_PLATEAU_MIN, where the plateau rule does not
  // apply, refinement stops after W iterations in a row without any gain. Its overflow never rises (the revert
  // rule), and on every residue run traced its last gain came by iteration 9.
  int lowStop = 0;
};

// pd5route: parses PD5ROUTE_REFINE_ORDER (nthu | shuffle; unset = nthu) and
// PD5ROUTE_SEED (integer >= 0; unset = 1). Fails loudly on anything else.
bool parseRefineOrder(const char *order, const char *seed, RefineSettings &r, std::string &err) {
  if (order) {
    std::string o(order);
    if (o == "nthu") {
      r.shuffle = false;
    } else if (o == "shuffle") {
      r.shuffle = true;
    } else {
      err = "PD5ROUTE_REFINE_ORDER must be nthu or shuffle (got '" + o + "')";
      return false;
    }
  }
  if (seed) {
    char *end = nullptr;
    long v = std::strtol(seed, &end, 10);
    if (end == seed || *end != '\0' || v < 0 || v > 2000000000L) {
      err = std::string("PD5ROUTE_SEED must be an integer >= 0 (got '") + seed + "')";
      return false;
    }
    r.seed = static_cast<unsigned>(v);
  }
  return true;
}

// PD4ROUTE_REFINE (0|1), _ITERS (>= 0), _BOX_INIT (>= 1), _BOX_INC (>= 0),
// _ACCEPT (keep|revert). Unset = NTHU's values above. Fails loudly.
bool parseRefineSettings(const char *enabled, const char *iters, const char *boxInit,
                         const char *boxInc, const char *accept, RefineSettings &out,
                         std::string &err) {
  RefineSettings r;
  if (enabled) {
    std::string e(enabled);
    if (e == "1") {
      r.enabled = true;
    } else if (e == "0") {
      r.enabled = false;
    } else {
      err = "PD4ROUTE_REFINE must be 0 or 1 (got '" + e + "')";
      return false;
    }
  }
  auto parseInt = [&](const char *v, const char *name, int lo, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < lo || x > 1000000) {
      err = std::string(name) + " must be an integer >= " + std::to_string(lo) + " (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  if (!parseInt(iters, "PD4ROUTE_REFINE_ITERS", 0, r.iters) ||
      !parseInt(boxInit, "PD4ROUTE_REFINE_BOX_INIT", 1, r.boxInit) ||
      !parseInt(boxInc, "PD4ROUTE_REFINE_BOX_INC", 0, r.boxInc)) {
    return false;
  }
  if (accept) {
    std::string a(accept);
    if (a == "keep") {
      r.accept = AcceptMode::kKeep;
    } else if (a == "revert") {
      r.accept = AcceptMode::kRevert;
    } else {
      err = "PD4ROUTE_REFINE_ACCEPT must be keep or revert (got '" + a + "')";
      return false;
    }
  }
  out = r;
  return true;
}

// Sum over a net's charged 2D tile edges of that edge's overflow -- NTHU's
// per-path total_overflow (an edge shared by several of this net's pieces
// is counted each time, as NTHU counts per 2-pin path).
long long netOverflowAmount(const RoutingGrid &g, const Usage &u, const RoutedNet &rn) {
  long long total = 0;
  for (const ChargeRecord &c : rn.charges) {
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        size_t i = g.hIndex(x, c.cross, c.layer);
        total += std::max(0, u.h[i] - u.capH[i]);
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        size_t i = g.vIndex(c.cross, y, c.layer);
        total += std::max(0, u.v[i] - u.capV[i]);
      }
    }
  }
  return total;
}

// NTHU's refinement order (Post_processing.cpp: COUNTER sorted descending by
// (total_overflow, bsize)): most overflow first, then the larger pin
// bounding box. Only nets with overflow > 0 are returned. Stable.
std::vector<size_t> refineOrder(const std::vector<long long> &overflow, const std::vector<int> &bbox) {
  std::vector<size_t> order;
  for (size_t i = 0; i < overflow.size(); ++i) {
    if (overflow[i] > 0) {
      order.push_back(i);
    }
  }
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    if (overflow[a] != overflow[b]) {
      return overflow[a] > overflow[b];
    }
    return bbox[a] > bbox[b];
  });
  return order;
}

// The order refine2D reroutes in, iteration `it`: NTHU's, or (shuffle) the
// same set in a seeded permutation that differs per iteration and is
// reproducible run to run.
std::vector<size_t> refineOrderFor(const std::vector<long long> &overflow, const std::vector<int> &bbox,
                                   const RefineSettings &rs, int it) {
  std::vector<size_t> order = refineOrder(overflow, bbox);
  if (rs.shuffle) {
    std::mt19937 rng(rs.seed * 1000003u + static_cast<unsigned>(it));
    // pd39route: Fisher-Yates on the engine's raw output (fully specified),
    // not std::shuffle (library-defined).
    for (size_t i = order.size(); i > 1; --i) {
      uint64_t r = (static_cast<uint64_t>(rng()) << 32) | rng();
      std::swap(order[i - 1], order[static_cast<size_t>(r % i)]);
    }
  }
  return order;
}

// Gives nets read back from a route file (readRouteAs2D: 2D wire segs
// only) what the 2D stage's own nets carry: unique pin tiles as pts, the
// giant flag, and 2D charges for every wire seg (amount = width + layer-0
// spacing, commitPath's own rule on the synthetic layer).
void prepareFor2DRefine(const Design &d, std::vector<RoutedNet> &nets) {
  const RoutingGrid &g = d.grid;
  for (RoutedNet &rn : nets) {
    rn.pts.clear();
    for (const Pin &p : rn.net->pins) {
      bool dup = false;
      for (const Point &q : rn.pts) {
        dup = dup || (q.x == p.x && q.y == p.y);
      }
      if (!dup) {
        rn.pts.push_back({p.x, p.y});
      }
    }
    rn.giant = rn.net->pins.size() > kGiantNetPins;
    rn.charges.clear();
    int amount = rn.net->minWidth + g.minSpacing[0];
    for (const Seg &sg : rn.segs) {
      if (sg.l1 != sg.l2 || (sg.x1 == sg.x2 && sg.y1 == sg.y2)) {
        continue;
      }
      bool h = sg.y1 == sg.y2;
      int lo = h ? std::min(sg.x1, sg.x2) : std::min(sg.y1, sg.y2);
      int hi = h ? std::max(sg.x1, sg.x2) : std::max(sg.y1, sg.y2);
      rn.charges.push_back({h, h ? sg.y1 : sg.x1, lo, hi, 0, amount});
    }
  }
}

Usage usageFromCharges(const RoutingGrid &g, const std::vector<RoutedNet> &nets) {
  Usage u(g);
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          u.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          u.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
        }
      }
    }
  }
  return u;
}

// pd13route: a stage's search margin in round k -- init + k * step, never
// above cap when cap > 0 (computed in 64 bits, so a long run cannot wrap).
int stageMargin(int init, int step, int k, int cap) {
  long long m = static_cast<long long>(init) + static_cast<long long>(step) * k;
  if (cap > 0 && m > cap) {
    m = cap;
  }
  return static_cast<int>(std::min<long long>(m, std::numeric_limits<int>::max()));
}

// pd13route: PD13ROUTE_REGION_BOX_CAP and PD13ROUTE_REFINE_BOX_CAP, integers
// >= 0 (0 = uncapped). Unset leaves a value as it is.
bool parseBoxCaps(const char *region, const char *refine, int &regionCap, int &refineCap, std::string &err) {
  auto one = [&](const char *v, const char *name, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < 0 || x > 1000000) {
      err = std::string(name) + " must be an integer >= 0 (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  return one(region, "PD13ROUTE_REGION_BOX_CAP", regionCap) && one(refine, "PD13ROUTE_REFINE_BOX_CAP", refineCap);
}

struct RefineReport {
  long long before = 0, after = 0;
  int itersRun = 0;
  bool plateaued = false; // pd12route: stopped by the plateau rule
  double seconds = 0;     // pd12route: stage wall time
  int lastMargin = 0;     // pd13route: the margin of the last round run
  long long annealWorse = 0, annealKept = 0; // Part 147: worse reroutes seen / kept by annealing
  long long shiftCandidates = 0, shiftShifted = 0, shiftWire = 0; // Part 152: the lateral-shift probe
  long long evictTried = 0, evictKept = 0, evictMoved = 0, evictWire = 0; // Part 191: eviction chains
  long long evictBefore = -1, evictAfter = -1;
  bool cancelled = false; // Part 168: stopped by a cancel flag
  bool lowStopped = false; // Part 168: stopped by PD39ROUTE_REFINE_STOP
  int lastGain = -1;       // Part 168 (trace): the last iteration that lowered the best (-1: none)
  int longestWait = 0;     // Part 168 (trace): the most iterations without gain that a later gain ended
};

// Part 168 (trace): how a refinement's gains were spread over its iterations.
std::string refineGains(const RefineReport &r) {
  return std::to_string(r.itersRun) + " iterations, last gain at " +
         (r.lastGain >= 0 ? "iteration " + std::to_string(r.lastGain) : std::string("none")) +
         ", longest wait before a gain " + std::to_string(r.longestWait) +
         (r.lowStopped ? ", PD39ROUTE_REFINE_STOP" : r.plateaued ? ", plateau stop" : "");
}

// pd12route: the plateau rule. bestAfter[k] is the best overflow after k
// rounds (bestAfter[0] = the stage's starting overflow). With window N > 0,
// the stage stops after round k >= N when the best has not fallen by at
// least max(1, gain * bestAfter[k - N]) over those N rounds -- and only
// while that best is still >= minOverflow. Window 0: never.
bool plateauReached(const std::vector<long long> &bestAfter, int window, double gain, long long minOverflow = 0) {
  if (window <= 0 || bestAfter.size() < static_cast<size_t>(window) + 1) {
    return false;
  }
  size_t k = bestAfter.size() - 1;
  long long then = bestAfter[k - window], now = bestAfter[k];
  if (now < minOverflow) {
    return false;
  }
  double need = std::max(1.0, gain * static_cast<double>(then));
  return static_cast<double>(then - now) < need;
}

// pd12route: PD12ROUTE_REGION_PLATEAU, PD12ROUTE_REFINE_PLATEAU (rounds,
// >= 0) and PD12ROUTE_PLATEAU_GAIN (percent, 0-100). Unset leaves a value
// as it is.
bool parsePlateauSettings(const char *region, const char *refine, const char *gain, const char *minOverflow,
                          int &regionWindow, int &refineWindow, double &gainFrac, long long &minOut,
                          std::string &err) {
  auto window = [&](const char *v, const char *name, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < 0 || x > 1000000) {
      err = std::string(name) + " must be an integer >= 0 (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  if (!window(region, "PD12ROUTE_REGION_PLATEAU", regionWindow) ||
      !window(refine, "PD12ROUTE_REFINE_PLATEAU", refineWindow)) {
    return false;
  }
  if (gain) {
    char *end = nullptr;
    double x = std::strtod(gain, &end);
    if (end == gain || *end != '\0' || !(x >= 0.0 && x <= 100.0)) {
      err = std::string("PD12ROUTE_PLATEAU_GAIN must be a percentage in [0, 100] (got '") + gain + "')";
      return false;
    }
    gainFrac = x / 100.0;
  }
  if (minOverflow) {
    char *end = nullptr;
    long long x = std::strtoll(minOverflow, &end, 10);
    if (end == minOverflow || *end != '\0' || x < 0) {
      err = std::string("PD12ROUTE_PLATEAU_MIN must be an integer >= 0 (got '") + minOverflow + "')";
      return false;
    }
    minOut = x;
  }
  return true;
}

// NTHU's refinement, on whole nets (this project's MSMV reroutes a net, not
// a 2-pin piece): each iteration, every non-giant net whose route crosses
// an overflowed edge -- most overflow first, then largest bounding box --
// is ripped up and regrown by MSMV under refineCost (fewest full edges;
// length only breaks ties), with a search-box margin of boxInit + it *
// boxInc. kKeep keeps every reroute (NTHU); kRevert undoes one whose local
// overflow got worse. The best whole-grid state seen is what `nets` ends
// holding.
// pd6route's own mechanism: 2-pin-piece reroutes (defined after the tree
// helpers it needs, buildNetTree/splitToUnitEdges; see its definition).
struct TileBox;
struct PieceStats {
  bool ok = true; // false: the net's wiring is not a tree -- caller falls back to a whole-net reroute
  int pieces = 0, reverted = 0;
  int patterned = 0; // pd10route: pieces rerouted by an L/Z shape, no maze search
};

// Part 235 (idea #11, trace only): PD39ROUTE_DETOUR_PROBE=N. For 1 in N of the piece reroutes that reach the maze
// search (no L/Z fits), chosen by a hash of the piece's ends, the probe prices every one-detour route between the
// piece's two ends -- an L from end A to a detour tile d, then an L from d to end B, d anywhere in the ends' bounding
// box grown by the search margin -- on the same costs the maze search saw, under pattern-first's rules (every tile
// edge has room for the net; no tile but the two ends already on the net's tree; the path visits no tile twice), and
// compares the cheapest with the maze's route. Z legs are not tried. Nothing it computes reaches the route.
int gDetourProbe = 0;
struct DetourProbeStats {
  std::atomic<long long> sampled{0}, fit{0}, tie{0}, cheaper{0}, within1{0}, within5{0}, mazeFits{0}, cells{0};
  std::atomic<long long> mazeNs{0}, probeNs{0};
};
DetourProbeStats gDetourStats;
inline bool detourProbeSample(long long endA, long long endB) {
  if (gDetourProbe <= 0) {
    return false;
  }
  unsigned long long h = static_cast<unsigned long long>(endA) * 0x9E3779B97F4A7C15ULL ^
                         (static_cast<unsigned long long>(endB) + 0x632BE59BD9B4E019ULL);
  h ^= h >> 31;
  h *= 0xBF58476D1CE4E5B9ULL;
  h ^= h >> 29;
  return h % static_cast<unsigned long long>(gDetourProbe) == 0;
}
double wireCostH(const Prices &pr, size_t e, int amount);
double wireCostV(const Prices &pr, size_t e, int amount);
// mazeEdges: the maze route's unit tile edges as (horizontal, x, y), (x,y)-(x+1,y) or (x,y)-(x,y+1).
struct DetourProbeCand {
  double cost;
  int dx, dy;
  bool h1, h2;
  bool operator<(const DetourProbeCand &o) const { return cost < o.cost; }
};

// detourProbe, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart1(T0 &g, T1 &prices, T2 &amount, T3 &mazeEdges, T4 &roomH, T5 &roomV, T6 &mazeCost, T7 &mazeFits) {
  for (const auto &e : mazeEdges) {
    if (e[0]) {
      mazeCost += wireCostH(prices, g.hIndex(e[1], e[2], 0), amount);
      mazeFits = mazeFits && roomH(e[1], e[2]) >= amount;
    } else {
      mazeCost += wireCostV(prices, g.vIndex(e[1], e[2], 0), amount);
      mazeFits = mazeFits && roomV(e[1], e[2]) >= amount;
    }
  }
}

// detourProbe, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void detourProbePart2(T0 &g, T1 &usage, T2 &prices, T3 &amount, T4 &x0, T5 &x1, T6 &y0, T7 &y1, T8 &W, T9 &H, T10 &ph, T11 &pv, T12 &bh, T13 &bv) {
  for (int y = y0; y <= y1; ++y) {
    size_t r = static_cast<size_t>(y - y0) * W;
    ph[r] = 0;
    bh[r] = 0;
    for (int x = x0; x < x1; ++x) {
      size_t i = g.hIndex(x, y, 0);
      ph[r + (x - x0) + 1] = ph[r + (x - x0)] + wireCostH(prices, i, amount);
      bh[r + (x - x0) + 1] = bh[r + (x - x0)] + (usage.capH[i] - usage.h[i] < amount ? 1 : 0);
    }
  }
  for (int x = x0; x <= x1; ++x) {
    size_t c = static_cast<size_t>(x - x0) * H;
    pv[c] = 0;
    bv[c] = 0;
    for (int y = y0; y < y1; ++y) {
      size_t i = g.vIndex(x, y, 0);
      pv[c + (y - y0) + 1] = pv[c + (y - y0)] + wireCostV(prices, i, amount);
      bv[c + (y - y0) + 1] = bv[c + (y - y0)] + (usage.capV[i] - usage.v[i] < amount ? 1 : 0);
    }
  }
}

// detourProbe, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart3(T0 &a, T1 &b, T2 &x0, T3 &x1, T4 &y0, T5 &y1, T6 &lCost, T7 &keep) {
  for (int dy = y0; dy <= y1; ++dy) {
    for (int dx = x0; dx <= x1; ++dx) {
      for (int k = 0; k < 4; ++k) {
        double c = 0;
        Point d{dx, dy};
        if (lCost(a, d, k & 1, c) + lCost(d, b, k & 2, c) != 0) {
          continue;
        }
        if (keep.size() < 64) {
          keep.push({c, dx, dy, (k & 1) != 0, (k & 2) != 0});
        } else if (c < keep.top().cost) {
          keep.pop();
          keep.push({c, dx, dy, (k & 1) != 0, (k & 2) != 0});
        }
      }
    }
  }
}

// detourProbe, part 4: the next statements of the test
template <class T0, class T1> void detourProbePart4(T0 &keep, T1 &cands) {
  while (!keep.empty()) {
    cands.push_back(keep.top());
    keep.pop();
  }
  std::sort(cands.begin(), cands.end());
}

// detourProbe, part 5: walk the path's tiles: no repeats, no tree tile but the two ends
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart5(T0 &a, T1 &b, T2 &tree, T3 &key, T4 &cands, T5 &best, T6 &ka, T7 &kb) {
  for (const DetourProbeCand &cd : cands) {
    // walk the path's tiles: no repeats, no tree tile but the two ends
    std::vector<long long> tiles;
    Point cur = a;
    tiles.push_back(ka);
    auto run = [&](Point to) {
      while (cur.x != to.x || cur.y != to.y) {
        if (cur.x != to.x) {
          cur.x += to.x > cur.x ? 1 : -1;
        } else {
          cur.y += to.y > cur.y ? 1 : -1;
        }
        tiles.push_back(key(cur.x, cur.y));
      }
    };
    Point d{cd.dx, cd.dy};
    run(cd.h1 ? Point{d.x, a.y} : Point{a.x, d.y});
    run(d);
    run(cd.h2 ? Point{b.x, d.y} : Point{d.x, b.y});
    run(b);
    bool ok = true;
    for (size_t i = 1; i + 1 < tiles.size() && ok; ++i) {
      ok = !tree.count(tiles[i]) && tiles[i] != ka && tiles[i] != kb;
    }
    if (ok) {
      std::vector<long long> s = tiles;
      std::sort(s.begin(), s.end());
      ok = std::adjacent_find(s.begin(), s.end()) == s.end();
    }
    if (ok) {
      best = cd.cost;
      break;
    }
  }
}

// detourProbe, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void detourProbePart6(T0 &mazeNs, T1 &t0, T2 &mazeCost, T3 &mazeFits, T4 &W, T5 &H, T6 &best, T7 &st) {
  st.sampled++;
  st.cells += static_cast<long long>(W) * H;
  st.mazeNs += mazeNs;
  if (mazeFits) {
    st.mazeFits++;
  }
  if (best < std::numeric_limits<double>::infinity()) {
    st.fit++;
    const double tol = 1e-9 * std::max(1.0, std::fabs(mazeCost));
    if (best <= mazeCost + tol) {
      st.tie++;
    }
    if (best < mazeCost - tol) {
      st.cheaper++;
    }
    if (best <= mazeCost * 1.01 + tol) {
      st.within1++;
    }
    if (best <= mazeCost * 1.05 + tol) {
      st.within5++;
    }
  }
  st.probeNs += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
}

void detourProbe(const RoutingGrid &g, const Usage &usage, const Prices &prices, int amount, Point a, Point b,
                 int margin, const std::set<long long> &tree, const std::vector<std::array<int, 3>> &mazeEdges,
                 long long mazeNs) {
  auto t0 = std::chrono::steady_clock::now();
  auto key = [](int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); };
  auto roomH = [&](int x, int y) { size_t i = g.hIndex(x, y, 0); return usage.capH[i] - usage.h[i]; };
  auto roomV = [&](int x, int y) { size_t i = g.vIndex(x, y, 0); return usage.capV[i] - usage.v[i]; };
  double mazeCost = 0;
  bool mazeFits = true;
  detourProbePart1(g, prices, amount, mazeEdges, roomH, roomV, mazeCost, mazeFits);
  const int x0 = std::max(0, std::min(a.x, b.x) - margin), x1 = std::min(g.nx - 1, std::max(a.x, b.x) + margin);
  const int y0 = std::max(0, std::min(a.y, b.y) - margin), y1 = std::min(g.ny - 1, std::max(a.y, b.y) + margin);
  const int W = x1 - x0 + 1, H = y1 - y0 + 1;
  std::vector<double> ph(static_cast<size_t>(W) * H), pv(static_cast<size_t>(W) * H);
  std::vector<int> bh(static_cast<size_t>(W) * H), bv(static_cast<size_t>(W) * H);
  detourProbePart2(g, usage, prices, amount, x0, x1, y0, y1, W, H, ph, pv, bh, bv);
  auto rowC = [&](int y, int xa, int xb) {
    size_t r = static_cast<size_t>(y - y0) * W;
    return std::fabs(ph[r + (xb - x0)] - ph[r + (xa - x0)]);
  };
  auto rowB = [&](int y, int xa, int xb) {
    size_t r = static_cast<size_t>(y - y0) * W;
    return std::abs(bh[r + (xb - x0)] - bh[r + (xa - x0)]);
  };
  auto colC = [&](int x, int ya, int yb) {
    size_t c = static_cast<size_t>(x - x0) * H;
    return std::fabs(pv[c + (yb - y0)] - pv[c + (ya - y0)]);
  };
  auto colB = [&](int x, int ya, int yb) {
    size_t c = static_cast<size_t>(x - x0) * H;
    return std::abs(bv[c + (yb - y0)] - bv[c + (ya - y0)]);
  };
  auto lCost = [&](Point p, Point q, bool hFirst, double &cost) {
    if (hFirst) {
      cost += rowC(p.y, p.x, q.x) + colC(q.x, p.y, q.y);
      return rowB(p.y, p.x, q.x) + colB(q.x, p.y, q.y);
    }
    cost += colC(p.x, p.y, q.y) + rowC(q.y, p.x, q.x);
    return colB(p.x, p.y, q.y) + rowB(q.y, p.x, q.x);
  };
  std::priority_queue<DetourProbeCand> keep; // the 64 cheapest that fit, largest on top
  detourProbePart3(a, b, x0, x1, y0, y1, lCost, keep);
  std::vector<DetourProbeCand> cands;
  detourProbePart4(keep, cands);
  double best = std::numeric_limits<double>::infinity();
  const long long ka = key(a.x, a.y), kb = key(b.x, b.y);
  detourProbePart5(a, b, tree, key, cands, best, ka, kb);
  DetourProbeStats &st = gDetourStats;
  detourProbePart6(mazeNs, t0, mazeCost, mazeFits, W, H, best, st);
}
void reportDetourProbe(std::ostream &os) {
  const DetourProbeStats &st = gDetourStats;
  auto pct = [&](long long v) { return st.sampled ? 100.0 * static_cast<double>(v) / static_cast<double>(st.sampled) : 0.0; };
  os << std::fixed << std::setprecision(1) << "detour probe: 1 in " << gDetourProbe << ", " << st.sampled.load()
     << " maze piece reroutes sampled; a one-detour route fits " << pct(st.fit) << "%, as cheap as the maze's "
     << pct(st.tie) << "% (cheaper " << pct(st.cheaper) << "%), within 1% " << pct(st.within1) << "%, within 5% "
     << pct(st.within5) << "%; the maze's own route fits " << pct(st.mazeFits) << "%; maze "
     << std::setprecision(3) << 1e-9 * static_cast<double>(st.mazeNs.load()) << " s, probe "
     << 1e-9 * static_cast<double>(st.probeNs.load()) << " s, " << st.cells.load() << " box tiles\n"
     << std::defaultfloat;
}

// pd10route: PD10ROUTE_PATTERN_FIRST (set once in main()).
bool patternFirst = false;
std::atomic<long long> patternedTotal{0}, piecesTotal{0}; // run-wide counts (pd38route: atomic)
PieceStats rerouteNetPieces(const RoutingGrid &g, Usage &usage, const Prices &prices, const LayerPlan &lp,
                            SearchRegion &region, RoutedNet &rn, int margin, AcceptMode accept,
                            const TileBox *box);

// Part 152: lateral shifts ("make room", Part 151's option 1). For each legal net (none of its edges over
// capacity), in net order: if a straight piece of its tree -- a maximal run of unit edges in one row (column)
// between key tiles (pins, or tiles of degree other than 2) -- uses a target edge (one with no room for one more
// net, lying within `radius` parallel rows (columns) of an over-capacity edge, or over capacity itself), try
// replacing the piece by a U of the same two ends shifted s = 1, -1, 2, -2, ... k rows (columns) over. The first
// U whose every edge has room for this net and whose tiles, other than the two ends, are not already on the net
// is kept: the net stays a connected tree, no edge goes over capacity (every new edge had room; the old ones only
// lose usage), and the net's wire grows by 2|s|. At most one shift per net. Overflow is unchanged by the pass
// itself; it frees tracks next to the overflow for refinement to use.
struct ShiftOutcome {
  long long candidates = 0, shifted = 0, wireAdded = 0;
};

struct ShiftLegalPiecesUE {
  bool h;
  int x, y;
};

// shiftLegalPieces, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void shiftLegalPiecesPart1(T0 &g, T1 &usage, T2 &R, T3 &nearH, T4 &nearV) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      if (usage.h[g.hIndex(x, y, 0)] > usage.capH[g.hIndex(x, y, 0)]) {
        for (int dy = -R; dy <= R; ++dy) {
          if (y + dy >= 0 && y + dy < g.ny) {
            nearH[g.hIndex(x, y + dy, 0)] = 1;
          }
        }
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      if (usage.v[g.vIndex(x, y, 0)] > usage.capV[g.vIndex(x, y, 0)]) {
        for (int dx = -R; dx <= R; ++dx) {
          if (x + dx >= 0 && x + dx < g.nx) {
            nearV[g.vIndex(x + dx, y, 0)] = 1;
          }
        }
      }
    }
  }
}

// shiftLegalPiecesPart2Case, part 1: the next statements of the test
template <class T0, class T1> void shiftLegalPiecesPart2CasePart1(T0 &rn, T1 &ue) {
  for (const ChargeRecord &c : rn.charges) {
    for (int t = c.a; t < c.b; ++t) {
      ue.push_back(c.horizontal ? ShiftLegalPiecesUE{true, t, c.cross} : ShiftLegalPiecesUE{false, c.cross, t});
    }
  }
}

// shiftLegalPiecesPart2Case, part 2: the next statements of the test
template <class T0, class T1, class T2> void shiftLegalPiecesPart2CasePart2(T0 &ue, T1 &target, T2 &any) {
  for (const ShiftLegalPiecesUE &u : ue) {
    any = any || target(u);
  }
}

// shiftLegalPiecesPart2Case, part 3: the next statements of the test
template <class T0> void shiftLegalPiecesPart2CasePart3(T0 &out) {
  ++out.candidates;
}

// shiftLegalPiecesPart2Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void shiftLegalPiecesPart2CasePart4(T0 &key, T1 &ue, T2 &adj, T3 &seenE, T4 &dup) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    const long long a = key(ue[i].x, ue[i].y), b = ue[i].h ? key(ue[i].x + 1, ue[i].y) : key(ue[i].x, ue[i].y + 1);
    dup = dup || !seenE.insert({a, b}).second;
    adj[a].push_back(i);
    adj[b].push_back(i);
  }
}

// shiftLegalPiecesPart2Case, part 5: the next statements of the test
template <class T0, class T1, class T2> void shiftLegalPiecesPart2CasePart5(T0 &key, T1 &rn, T2 &pins) {
  for (const Point &p : rn.pts) {
    pins.insert(key(p.x, p.y));
  }
}

// shiftLegalPiecesPart2CasePart6CasePart1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void shiftLegalPiecesPart2CasePart6CasePart1CasePart1(T0 &adj, T1 &isKey, T2 &other, T3 &done, T4 &piece, T5 &t, T6 &e) {
  while (true) {
    piece.push_back(e);
    done[e] = 1;
    t = other(e, t);
    if (isKey(t)) {
      break;
    }
    e = adj[t][0] == e ? adj[t][1] : adj[t][0];
  }
}

// shiftLegalPiecesPart2CasePart6CasePart1Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void shiftLegalPiecesPart2CasePart6CasePart1CasePart2(T0 &ue, T1 &target, T2 &piece, T3 &horiz, T4 &cross, T5 &straight, T6 &hasTarget, T7 &lo, T8 &hi) {
  for (int i : piece) {
    straight = straight && ue[i].h == horiz && (horiz ? ue[i].y : ue[i].x) == cross;
    hasTarget = hasTarget || target(ue[i]);
    const int at = horiz ? ue[i].x : ue[i].y;
    lo = std::min(lo, at);
    hi = std::max(hi, at + 1);
  }
}

// shiftLegalPiecesPart2CasePart6CasePart1Case, part 3: the U's tiles other than its two ends must not be on the net already
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void shiftLegalPiecesPart2CasePart6CasePart1CasePart3(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &adj, T10 &shifted, T11 &piece, T12 &horiz, T13 &cross, T14 &lo, T15 &hi) {
  for (int m = 1; m <= k && !shifted; ++m) {
    for (int sgn : {1, -1}) {
      const int off = sgn * m, c2 = cross + off;
      if (c2 < 0 || c2 >= (horiz ? g.ny : g.nx)) {
        continue;
      }
      std::vector<ShiftLegalPiecesUE> fresh;
      auto jog = [&](int along) { // the edges from (along, cross) to (along, c2)
        for (int c = std::min(cross, c2); c < std::max(cross, c2); ++c) {
          fresh.push_back(horiz ? ShiftLegalPiecesUE{false, along, c} : ShiftLegalPiecesUE{true, c, along});
        }
      };
      jog(lo);
      for (int a = lo; a < hi; ++a) {
        fresh.push_back(horiz ? ShiftLegalPiecesUE{true, a, c2} : ShiftLegalPiecesUE{false, c2, a});
      }
      jog(hi);
      bool ok = true;
      for (const ShiftLegalPiecesUE &u : fresh) {
        ok = ok && room(u);
      }
      // the U's tiles other than its two ends must not be on the net already
      const long long endA = horiz ? key(lo, cross) : key(cross, lo), endB = horiz ? key(hi, cross) : key(cross, hi);
      for (const ShiftLegalPiecesUE &u : fresh) {
        if (!ok) {
          break;
        }
        for (long long tt : {key(u.x, u.y), u.h ? key(u.x + 1, u.y) : key(u.x, u.y + 1)}) {
          if (tt != endA && tt != endB && adj.count(tt)) {
            ok = false;
            break;
          }
        }
      }
      if (!ok) {
        continue;
      }
      for (int i : piece) {
        (ue[i].h ? usage.h : usage.v)[edgeOf(ue[i])] -= amount;
      }
      for (const ShiftLegalPiecesUE &u : fresh) {
        (u.h ? usage.h : usage.v)[edgeOf(u)] += amount;
      }
      std::vector<char> inPiece(ue.size(), 0);
      for (int i : piece) {
        inPiece[i] = 1;
      }
      std::vector<ShiftLegalPiecesUE> next;
      for (size_t i = 0; i < ue.size(); ++i) {
        if (!inPiece[i]) {
          next.push_back(ue[i]);
        }
      }
      next.insert(next.end(), fresh.begin(), fresh.end());
      ue = std::move(next);
      out.wireAdded += static_cast<long long>(fresh.size()) - static_cast<long long>(piece.size());
      ++out.shifted;
      shifted = true;
      break;
    }
  }
}

// shiftLegalPiecesPart2CasePart6CasePart1Case: the body of a loop of shiftLegalPiecesPart2CasePart6CasePart1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> void shiftLegalPiecesPart2CasePart6CasePart1Case(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done, T15 &it, T16 &start) {
  if (done[start] || shifted) {
    return;
  }
  std::vector<int> piece;
  long long t = it->first;
  int e = start;
  shiftLegalPiecesPart2CasePart6CasePart1CasePart1(adj, isKey, other, done, piece, t, e);
  const bool horiz = ue[piece[0]].h;
  const int cross = horiz ? ue[piece[0]].y : ue[piece[0]].x;
  bool straight = true, hasTarget = false;
  int lo = std::numeric_limits<int>::max(), hi = std::numeric_limits<int>::min();
  shiftLegalPiecesPart2CasePart6CasePart1CasePart2(ue, target, piece, horiz, cross, straight, hasTarget, lo, hi);
  if (!straight || !hasTarget) {
    return;
  }
  shiftLegalPiecesPart2CasePart6CasePart1CasePart3(g, usage, k, out, key, amount, ue, edgeOf, room, adj, shifted, piece, horiz, cross, lo, hi);
}

// shiftLegalPiecesPart2CasePart6Case, part 1: the U's tiles other than its two ends must not be on the net already
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void shiftLegalPiecesPart2CasePart6CasePart1(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done, T15 &it) {
  for (int start : it->second) {
    shiftLegalPiecesPart2CasePart6CasePart1Case(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done, it, start);
  }
}

// shiftLegalPiecesPart2CasePart6Case: the body of a loop of shiftLegalPiecesPart2CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void shiftLegalPiecesPart2CasePart6Case(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done, T15 &it) {
  if (!isKey(it->first)) {
    return;
  }
  shiftLegalPiecesPart2CasePart6CasePart1(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done, it);
}

// shiftLegalPiecesPart2Case, part 6: the U's tiles other than its two ends must not be on the net already
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void shiftLegalPiecesPart2CasePart6(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &key, T5 &amount, T6 &ue, T7 &edgeOf, T8 &room, T9 &target, T10 &adj, T11 &isKey, T12 &other, T13 &shifted, T14 &done) {
  for (auto it = adj.begin(); it != adj.end() && !shifted; ++it) {
    shiftLegalPiecesPart2CasePart6Case(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done, it);
  }
}

// shiftLegalPiecesPart2Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3> void shiftLegalPiecesPart2CasePart7(T0 &rn, T1 &amount, T2 &ue, T3 &shifted) {
  if (shifted) {
    rn.segs.clear();
    rn.charges.clear();
    for (const ShiftLegalPiecesUE &u : ue) {
      rn.charges.push_back(u.h ? ChargeRecord{true, u.y, u.x, u.x + 1, 0, amount} : ChargeRecord{false, u.x, u.y, u.y + 1, 0, amount});
      rn.segs.push_back(u.h ? Seg{u.x, u.y, 0, u.x + 1, u.y, 0} : Seg{u.x, u.y, 0, u.x, u.y + 1, 0});
    }
  }
}

// shiftLegalPiecesPart2Case: the body of a loop of shiftLegalPiecesPart2.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void shiftLegalPiecesPart2Case(T0 &g, T1 &usage, T2 &k, T3 &out, T4 &nearH, T5 &nearV, T6 &key, T7 &rn) {
  if (rn.giant || rn.pts.size() < 2 || netOverflowed(g, usage, rn)) {
    return;
  }
  const int amount = rn.net->minWidth + g.minSpacing[0];
  std::vector<ShiftLegalPiecesUE> ue;
  shiftLegalPiecesPart2CasePart1(rn, ue);
  auto edgeOf = [&](const ShiftLegalPiecesUE &u) { return u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0); };
  auto room = [&](const ShiftLegalPiecesUE &u) {
    const size_t e = edgeOf(u);
    return u.h ? usage.h[e] + amount <= usage.capH[e] : usage.v[e] + amount <= usage.capV[e];
  };
  auto target = [&](const ShiftLegalPiecesUE &u) {
    const size_t e = edgeOf(u);
    return !room(u) && (u.h ? nearH[e] : nearV[e]);
  };
  bool any = false;
  shiftLegalPiecesPart2CasePart2(ue, target, any);
  if (!any) {
    return;
  }
  shiftLegalPiecesPart2CasePart3(out);
  std::map<long long, std::vector<int>> adj;
  std::set<std::pair<long long, long long>> seenE;
  bool dup = false;
  shiftLegalPiecesPart2CasePart4(key, ue, adj, seenE, dup);
  if (dup || adj.size() != ue.size() + 1) {
    return; // a repeated edge or a cycle: leave this net alone
  }
  std::set<long long> pins;
  shiftLegalPiecesPart2CasePart5(key, rn, pins);
  auto isKey = [&](long long t) { return pins.count(t) || adj[t].size() != 2; };
  auto other = [&](int i, long long t) {
    const long long a = key(ue[i].x, ue[i].y);
    return a == t ? (ue[i].h ? key(ue[i].x + 1, ue[i].y) : key(ue[i].x, ue[i].y + 1)) : a;
  };
  bool shifted = false;
  std::vector<char> done(ue.size(), 0);
  shiftLegalPiecesPart2CasePart6(g, usage, k, out, key, amount, ue, edgeOf, room, target, adj, isKey, other, shifted, done);
  shiftLegalPiecesPart2CasePart7(rn, amount, ue, shifted);
}

// shiftLegalPieces, part 2: the tree: tiles, adjacency, key tiles; skip anything that is not a tree
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void shiftLegalPiecesPart2(T0 &g, T1 &usage, T2 &nets, T3 &k, T4 &out, T5 &nearH, T6 &nearV, T7 &key) {
  for (RoutedNet &rn : nets) {
    shiftLegalPiecesPart2Case(g, usage, k, out, nearH, nearV, key, rn);
  }
}

ShiftOutcome shiftLegalPieces(const RoutingGrid &g, Usage &usage, std::vector<RoutedNet> &nets, int k, int radius) {
  ShiftOutcome out;
  const int R = std::max(0, radius);
  std::vector<char> nearH(usage.h.size(), 0), nearV(usage.v.size(), 0);
  shiftLegalPiecesPart1(g, usage, R, nearH, nearV);
  auto key = [](int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); };
  shiftLegalPiecesPart2(g, usage, nets, k, out, nearH, nearV, key);
  return out;
}


// Part 191: blocker eviction chains ("make room", Part 151's option 2). Lateral shifts (Part 152) could move 2 of
// ~1500 legal nets: the parallel rows beside a hotspot are full along the whole run. A chain sends the blockers
// further away. For an overflowed net N (most overflow first, then smallest box):
//   1. its wanted route: N rerouted against a copy of the usage in which every legal edge (at or under capacity
//      with N on the grid) has room for N -- as if the legal nets on it could move -- while the edges already over
//      capacity keep their demand (refinement's cost: a full edge costs 1, any other kRefineEps);
//   2. N's wanted route is committed to the real usage, pushing the edges it takes from legal nets over capacity;
//   3. the nets on the edges it pushed over capacity -- edges that were full but legal before ("blockers",
//      longest box first, at most `blockers` of them) -- are rerouted one by one under refinement's own cost, each
//      while it still has an edge over capacity, and each kept only if the overflow over its old and new edges does
//      not rise (refinement's revert rule);
//   4. the chain is kept only if the design's total 2D overflow fell; otherwise N and every blocker are put back
//      exactly (supervised, CLAUDE.md: a new move class is accepted per move, never as a batch).
// At most `nets` candidates per pass; each search uses box margin `margin`. Deterministic (one thread, fixed order).
void addCharge2D(const RoutingGrid &g, Usage &u, const ChargeRecord &c); // defined below
struct EvictOutcome {
  long long tried = 0, kept = 0, blockersTried = 0, blockersMoved = 0, wireAdded = 0;
  long long before = 0, after = 0;
  // diagnostics (trace): chains whose wanted route needed no one to move; blocker reroutes kept inside chains that
  // were then undone; failed chains whose blockers all left the wanted route's edges (the total still did not fall)
  long long noBlockers = 0, movedInFailed = 0, clearedButFailed = 0;
};

struct EvictChainsSaved {
  int id;
  std::vector<ChargeRecord> charges;
  std::vector<Seg> segs;
};

// evictChains, part 1: the next statements of the test
template <class T0, class T1, class T2> void evictChainsPart1(T0 &g, T1 &usage, T2 &out) {
  out.before = out.after = totalOverflow(g, usage);
}

// evictChains, part 2: the next statements of the test
template <class T0, class T1> void evictChainsPart2(T0 &nets, T1 &indexAdd) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant) {
      indexAdd(static_cast<int>(i));
    }
  }
}

// evictChains, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void evictChainsPart3(T0 &g, T1 &usage, T2 &nets, T3 &maxNets, T4 &bboxOf, T5 &cand) {
  for (size_t i = 0; i < nets.size(); ++i) {
    const RoutedNet &rn = nets[i];
    if (rn.giant || rn.pts.size() < 2) {
      continue;
    }
    const long long ov = netOverflowAmount(g, usage, rn);
    if (ov > 0) {
      cand.emplace_back(-ov, bboxOf(rn), static_cast<int>(i));
    }
  }
  std::sort(cand.begin(), cand.end());
  if (cand.size() > static_cast<size_t>(maxNets)) {
    cand.resize(static_cast<size_t>(maxNets));
  }
}

// evictChainsPart4Case, part 1: the next statements of the test
template <class T0> void evictChainsPart4CasePart1(T0 &out) {
  ++out.tried;
}

// evictChainsPart4Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void evictChainsPart4CasePart2(T0 &g, T1 &usage, T2 &rn, T3 &amount, T4 &rel) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, rel, c);
  }
  for (size_t e = 0; e < rel.h.size(); ++e) {
    if (usage.h[e] <= usage.capH[e] && rel.capH[e] - amount >= 0) {
      rel.h[e] = std::min(rel.h[e], rel.capH[e] - amount);
    }
  }
  for (size_t e = 0; e < rel.v.size(); ++e) {
    if (usage.v[e] <= usage.capV[e] && rel.capV[e] - amount >= 0) {
      rel.v[e] = std::min(rel.v[e], rel.capV[e] - amount);
    }
  }
}

// evictChainsPart4Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void evictChainsPart4CasePart3(T0 &g, T1 &prices, T2 &lp, T3 &region, T4 &margin, T5 &liveBefore, T6 &rel, T7 &want) {
  want.charges.clear(); // already off `rel`
  want.segs.clear();
  want.boxMargin = margin;
  gLiveOverride = &rel;
  routeNetSlowMSMV(g, prices, rel, lp, region, 0.0, want);
  gLiveOverride = liveBefore;
}

// evictChainsPart4Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void evictChainsPart4CasePart4(T0 &usage, T1 &onH, T2 &onV, T3 &forEdges, T4 &id, T5 &amount, T6 &want, T7 &blockers) {
  {
    Usage &u = usage;
    forEdges(want.charges, [&](bool h, size_t e) {
      const int cap = h ? u.capH[e] : u.capV[e];
      const int now = h ? u.h[e] : u.v[e];
      if (now > cap) { // already over: its nets are overflowed, not blockers
        return;
      }
      if (now + amount <= cap) {
        return; // room for N here even with everyone staying
      }
      for (int b : (h ? onH : onV)[e]) {
        if (b != id && std::find(blockers.begin(), blockers.end(), b) == blockers.end()) {
          blockers.push_back(b);
        }
      }
    });
  }
}

// evictChainsPart4Case, part 5: the next statements of the test
template <class T0, class T1, class T2> void evictChainsPart4CasePart5(T0 &nets, T1 &bboxOf, T2 &blockers) {
  std::stable_sort(blockers.begin(), blockers.end(), [&](int a, int b) {
    return bboxOf(nets[static_cast<size_t>(a)]) > bboxOf(nets[static_cast<size_t>(b)]);
  });
}

// evictChainsPart4Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void evictChainsPart4CasePart6(T0 &g, T1 &usage, T2 &indexAdd, T3 &indexRemove, T4 &id, T5 &rn, T6 &want, T7 &undo) {
  undo.push_back({id, rn.charges, rn.segs});
  indexRemove(id);
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  rn.charges = want.charges;
  rn.segs = want.segs;
  for (const ChargeRecord &c : rn.charges) {
    addCharge2D(g, usage, c);
  }
  indexAdd(id);
}

// evictChainsPart4Case, part 7: 4. keep the chain only if the total fell
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void evictChainsPart4CasePart7(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &nets, T6 &margin, T7 &maxBlockers, T8 &out, T9 &forEdges, T10 &indexAdd, T11 &indexRemove, T12 &wireOf, T13 &putBack, T14 &rn, T15 &tot0, T16 &wire0, T17 &blockers, T18 &undo, T19 &wireB, T20 &moved, T21 &triedB) {
  for (int b : blockers) {
    if (triedB >= maxBlockers) {
      break;
    }
    RoutedNet &bn = nets[static_cast<size_t>(b)];
    if (!netOverflowed(g, usage, bn)) {
      continue; // the edges it shared with N have room again
    }
    ++triedB;
    EvictChainsSaved s{b, bn.charges, bn.segs};
    const long long localBefore = overflowOverUnion(g, usage, s.charges, s.charges);
    const long long w0 = wireOf(bn.charges);
    indexRemove(b);
    const int savedMargin = bn.boxMargin;
    bn.boxMargin = margin;
    routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, bn);
    bn.boxMargin = savedMargin;
    indexAdd(b);
    if (overflowOverUnion(g, usage, s.charges, bn.charges) > localBefore) {
      putBack(s);
      continue;
    }
    undo.push_back(std::move(s));
    wireB += wireOf(bn.charges) - w0;
    ++moved;
  }
  out.blockersTried += triedB;
  // 4. keep the chain only if the total fell
  if (totalOverflow(g, usage) < tot0) {
    ++out.kept;
    out.blockersMoved += moved;
    out.wireAdded += wireOf(rn.charges) - wire0 + wireB;
  } else {
    out.movedInFailed += moved;
    bool cleared = true;
    forEdges(rn.charges, [&](bool h, size_t e) {
      cleared = cleared && (h ? usage.h[e] <= usage.capH[e] : usage.v[e] <= usage.capV[e]);
    });
    out.clearedButFailed += cleared;
    for (auto it = undo.rbegin(); it != undo.rend(); ++it) {
      putBack(*it);
    }
  }
}

// evictChainsPart4Case: the body of a loop of evictChainsPart4.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> void evictChainsPart4Case(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &nets, T6 &margin, T7 &maxBlockers, T8 &out, T9 &onH, T10 &onV, T11 &forEdges, T12 &indexAdd, T13 &indexRemove, T14 &bboxOf, T15 &wireOf, T16 &putBack, T17 &liveBefore, T18 &cd) {
  const int id = std::get<2>(cd);
  RoutedNet &rn = nets[static_cast<size_t>(id)];
  if (!netOverflowed(g, usage, rn)) {
    return; // an earlier chain already cleared it
  }
  evictChainsPart4CasePart1(out);
  const long long tot0 = totalOverflow(g, usage);
  const long long wire0 = wireOf(rn.charges);
  const int amount = rn.net->minWidth + g.minSpacing[0];
  Usage rel = usage;
  evictChainsPart4CasePart2(g, usage, rn, amount, rel);
  RoutedNet want = rn;
  evictChainsPart4CasePart3(g, prices, lp, region, margin, liveBefore, rel, want);
  std::vector<int> blockers;
  evictChainsPart4CasePart4(usage, onH, onV, forEdges, id, amount, want, blockers);
  if (blockers.empty()) {
    ++out.noBlockers;
    return; // the wanted route needs no one to move: plain refinement's job
  }
  evictChainsPart4CasePart5(nets, bboxOf, blockers);
  std::vector<EvictChainsSaved> undo;
  evictChainsPart4CasePart6(g, usage, indexAdd, indexRemove, id, rn, want, undo);
  long long wireB = 0;
  int moved = 0, triedB = 0;
  evictChainsPart4CasePart7(g, usage, prices, lp, region, nets, margin, maxBlockers, out, forEdges, indexAdd, indexRemove, wireOf, putBack, rn, tot0, wire0, blockers, undo, wireB, moved, triedB);
}

// evictChains, part 4: 1. the wanted route, against the relaxed copy
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> void evictChainsPart4(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &nets, T6 &margin, T7 &maxBlockers, T8 &out, T9 &onH, T10 &onV, T11 &forEdges, T12 &indexAdd, T13 &indexRemove, T14 &bboxOf, T15 &wireOf, T16 &cand, T17 &putBack, T18 &liveBefore) {
  for (const auto &cd : cand) {
    evictChainsPart4Case(g, usage, prices, lp, region, nets, margin, maxBlockers, out, onH, onV, forEdges, indexAdd, indexRemove, bboxOf, wireOf, putBack, liveBefore, cd);
  }
}

// evictChains, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void evictChainsPart5(T0 &g, T1 &usage, T2 &out, T3 &liveBefore) {
  gLiveOverride = liveBefore;
  out.after = totalOverflow(g, usage);
}

EvictOutcome evictChains(const RoutingGrid &g, Usage &usage, Prices &prices, LayerPlan &lp, SearchRegion &region,
                         std::vector<RoutedNet> &nets, int maxNets, int margin, int maxBlockers) {
  EvictOutcome out;
  evictChainsPart1(g, usage, out);
  if (out.before <= 0 || maxNets <= 0) {
    return out;
  }
  std::vector<std::vector<int>> onH(usage.h.size()), onV(usage.v.size());
  auto forEdges = [&](const std::vector<ChargeRecord> &cs, auto &&f) {
    for (const ChargeRecord &c : cs) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          f(true, g.hIndex(x, c.cross, c.layer));
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          f(false, g.vIndex(c.cross, y, c.layer));
        }
      }
    }
  };
  auto indexAdd = [&](int id) {
    forEdges(nets[static_cast<size_t>(id)].charges, [&](bool h, size_t e) { (h ? onH : onV)[e].push_back(id); });
  };
  auto indexRemove = [&](int id) {
    forEdges(nets[static_cast<size_t>(id)].charges, [&](bool h, size_t e) {
      std::vector<int> &l = (h ? onH : onV)[e];
      auto it = std::find(l.begin(), l.end(), id);
      if (it != l.end()) {
        l.erase(it);
      }
    });
  };
  evictChainsPart2(nets, indexAdd);
  auto bboxOf = [&](const RoutedNet &rn) {
    int x0 = rn.pts[0].x, x1 = x0, y0 = rn.pts[0].y, y1 = y0;
    for (const Point &p : rn.pts) {
      x0 = std::min(x0, p.x);
      x1 = std::max(x1, p.x);
      y0 = std::min(y0, p.y);
      y1 = std::max(y1, p.y);
    }
    return (x1 - x0) + (y1 - y0);
  };
  auto wireOf = [&](const std::vector<ChargeRecord> &cs) {
    long long w = 0;
    for (const ChargeRecord &c : cs) {
      w += c.b - c.a;
    }
    return w;
  };
  std::vector<std::tuple<long long, int, int>> cand; // (-overflow, bbox, id)
  evictChainsPart3(g, usage, nets, maxNets, bboxOf, cand);
  auto putBack = [&](const EvictChainsSaved &s) {
    RoutedNet &rn = nets[static_cast<size_t>(s.id)];
    indexRemove(s.id);
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    rn.charges = s.charges;
    rn.segs = s.segs;
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, usage, c);
    }
    indexAdd(s.id);
  };
  const Usage *const liveBefore = gLiveOverride;
  evictChainsPart4(g, usage, prices, lp, region, nets, margin, maxBlockers, out, onH, onV, forEdges, indexAdd, indexRemove, bboxOf, wireOf, cand, putBack, liveBefore);
  evictChainsPart5(g, usage, out, liveBefore);
  return out;
}

// Part 213: refinement's acceptance for a stage entered at `total` units of 2D overflow.
AcceptMode refineAcceptFor(const RefineSettings &rs, long long total) {
  return (rs.keepAbove > 0 && total >= rs.keepAbove) ? AcceptMode::kKeep : rs.accept;
}

// refine2D, part 1: the next statements of the test
template <class T0, class T1> void refine2DPart1(T0 &usage, T1 &prices) {
  prices.model = CostModel::kRefine;
  prices.live = &usage;
}

// refine2D, part 2: the next statements of the test
template <class T0, class T1> void refine2DPart2(T0 &rep, T1 &total) {
  rep.before = rep.after = total;
}

// refine2D, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void refine2DPart3(T0 &nets, T1 &rs, T2 &trace, T3 &g, T4 &rep, T5 &usage, T6 &prices, T7 &lp, T8 &region, T9 &total, T10 &bestAfter) {
  if (rs.shiftK > 0 && total > 0) { // Part 152: make room before the first iteration
    const ShiftOutcome so = shiftLegalPieces(g, usage, nets, rs.shiftK, rs.shiftRadius);
    rep.shiftCandidates = so.candidates;
    rep.shiftShifted = so.shifted;
    rep.shiftWire = so.wireAdded;
    if (trace) {
      std::cerr << "refine shift: k " << rs.shiftK << " radius " << rs.shiftRadius << ": " << so.candidates
                << " legal nets on full edges near overflow, " << so.shifted << " shifted, +" << so.wireAdded
                << " wire, 2D overflow " << totalOverflow(g, usage) << "\n";
    }
  }
  if (rs.evictNets > 0 && total > 0) { // Part 191: blocker eviction chains before the first iteration
    rep.evictBefore = total;
    for (int p = 0; p < rs.evictPasses && total > 0; ++p) {
      const EvictOutcome eo =
          evictChains(g, usage, prices, lp, region, nets, rs.evictNets, rs.evictMargin, rs.evictBlockers);
      rep.evictTried += eo.tried;
      rep.evictKept += eo.kept;
      rep.evictMoved += eo.blockersMoved;
      rep.evictWire += eo.wireAdded;
      total = eo.after;
      if (trace) {
        std::cerr << "refine evict: pass " << p << ": " << eo.tried << " overflowed nets tried, " << eo.kept
                  << " chains kept (" << eo.blockersMoved << " of " << eo.blockersTried << " blockers moved, +"
                  << eo.wireAdded << " wire), 2D overflow " << eo.before << " -> " << eo.after << "; "
                  << eo.noBlockers << " needed no move, " << eo.movedInFailed << " blocker moves undone with their "
                  << "chain, " << eo.clearedButFailed << " failed chains cleared their route\n";
      }
      if (eo.kept == 0) {
        break;
      }
    }
    rep.evictAfter = total;
    rep.after = total;
    bestAfter.assign(1, rep.after);
  }
}

// refine2D, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3> void refine2DPart4(T0 &rs, T1 &trace, T2 &total, T3 &accept) {
  if (trace && rs.keepAbove > 0) {
    std::cerr << "refinement: entering at " << total << " units of 2D overflow, "
              << (accept == AcceptMode::kKeep && rs.accept != AcceptMode::kKeep
                      ? "keeping every reroute (PD39ROUTE_REFINE_KEEP_ABOVE)"
                      : "acceptance unchanged")
              << "\n";
  }
}

// refine2D, part 5: the next statements of the test
template <class T0, class T1> void refine2DPart5(T0 &rs, T1 &anneal) {
  if (anneal) {
    gAnneal = AnnealState{};
    gAnneal.on = true;
    gAnneal.rng = 0x51ED2701ULL ^ (static_cast<uint64_t>(rs.seed) << 32);
  }
}

// refine2DPart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void refine2DPart6CasePart1(T0 &nets, T1 &g, T2 &usage, T3 &ov, T4 &bbox) {
  for (size_t i = 0; i < nets.size(); ++i) {
    const RoutedNet &rn = nets[i];
    if (rn.giant || rn.pts.size() < 2) {
      continue;
    }
    ov[i] = netOverflowAmount(g, usage, rn);
    int x0 = rn.pts[0].x, x1 = x0, y0 = rn.pts[0].y, y1 = y0;
    for (const Point &p : rn.pts) {
      x0 = std::min(x0, p.x);
      x1 = std::max(x1, p.x);
      y0 = std::min(y0, p.y);
      y1 = std::max(y1, p.y);
    }
    bbox[i] = (x1 - x0) + (y1 - y0);
  }
}

// refine2DPart6Case, part 2: the next statements of the test
template <class T0, class T1> void refine2DPart6CasePart2(T0 &rep, T1 &margin) {
  rep.lastMargin = margin;
}

// refine2DPart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2> void refine2DPart6CasePart3(T0 &rs, T1 &anneal, T2 &it) {
  if (anneal) { // Part 147
    gAnneal.T = rs.annealT0 * detmath::pow(rs.annealAlpha, static_cast<double>(it));
  }
}

// refine2DPart6Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20> void refine2DPart6CasePart4(T0 &nets, T1 &rs, T2 &trace, T3 &g, T4 &rep, T5 &usage, T6 &prices, T7 &lp, T8 &region, T9 &total, T10 &best, T11 &accept, T12 &anneal, T13 &it, T14 &ov, T15 &bbox, T16 &margin, T17 &rerouted, T18 &reverted, T19 &worse0, T20 &kept0) {
  for (size_t i : refineOrderFor(ov, bbox, rs, it)) {
    RoutedNet &rn = nets[i];
    if (!netOverflowed(g, usage, rn)) {
      continue; // an earlier reroute this iteration already cleared it
    }
    best.save(nets, i);
    if (rs.pieces) {
      PieceStats ps = rerouteNetPieces(g, usage, prices, lp, region, rn, margin, accept, nullptr);
      if (ps.ok) {
        rerouted += ps.pieces;
        reverted += ps.reverted;
        continue;
      }
    }
    std::vector<ChargeRecord> oldCharges = rn.charges;
    std::vector<Seg> oldSegs = rn.segs;
    long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
    rn.boxMargin = margin;
    routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, rn);
    ++rerouted;
    long long localAfter = overflowOverUnion(g, usage, oldCharges, rn.charges);
    if (revertReroute(accept, localBefore, localAfter)) {
      for (const ChargeRecord &c : rn.charges) {
        undoCharge(g, usage, c);
      }
      rn.charges = oldCharges;
      rn.segs = oldSegs;
      for (const ChargeRecord &c : rn.charges) {
        if (c.horizontal) {
          for (int x = c.a; x < c.b; ++x) {
            usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
          }
        } else {
          for (int y = c.a; y < c.b; ++y) {
            usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
          }
        }
      }
      ++reverted;
    }
  }
  total = totalOverflow(g, usage);
  rep.itersRun = it + 1;
  if (trace) {
    std::cerr << "refine iter " << it << " margin " << margin << ": 2D overflow " << total
              << " (rerouted " << rerouted << ", reverted " << reverted << ")";
    if (anneal) {
      std::cerr << " anneal T " << gAnneal.T << ": kept " << gAnneal.kept - kept0 << " of "
                << gAnneal.worse - worse0 << " worse";
    }
    std::cerr << "\n";
  }
}

// refine2DPart6Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void refine2DPart6CasePart5(T0 &rep, T1 &total, T2 &bestAfter, T3 &best, T4 &it) {
  if (total < rep.after) {
    rep.after = total;
    best.mark();
    rep.longestWait = std::max(rep.longestWait, it - rep.lastGain - 1); // Part 168 (trace)
    rep.lastGain = it;
  }
  bestAfter.push_back(rep.after);
}

// refine2DPart6Case: the body of a loop of refine2DPart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> bool refine2DPart6Case(T0 &nets, T1 &rs, T2 &trace, T3 &cancel, T4 &g, T5 &rep, T6 &usage, T7 &prices, T8 &lp, T9 &region, T10 &total, T11 &bestAfter, T12 &best, T13 &accept, T14 &anneal, T15 &it) {
  if (cancel && cancel->load()) { // Part 168: a speculative variant no longer needed
    rep.cancelled = true;
    return true;
  }
  std::vector<long long> ov(nets.size(), 0);
  std::vector<int> bbox(nets.size(), 0);
  refine2DPart6CasePart1(nets, g, usage, ov, bbox);
  int margin = stageMargin(rs.boxInit, rs.boxInc, it, rs.boxCap);
  refine2DPart6CasePart2(rep, margin);
  int rerouted = 0, reverted = 0;
  refine2DPart6CasePart3(rs, anneal, it);
  const long long worse0 = gAnneal.worse, kept0 = gAnneal.kept;
  refine2DPart6CasePart4(nets, rs, trace, g, rep, usage, prices, lp, region, total, best, accept, anneal, it, ov, bbox, margin, rerouted, reverted, worse0, kept0);
  refine2DPart6CasePart5(rep, total, bestAfter, best, it);
  if (total > 0 && plateauReached(bestAfter, rs.plateau, rs.plateauGain, rs.plateauMin)) {
    rep.plateaued = true;
    return true;
  }
  if (total > 0 && rs.lowStop > 0 && rep.after < rs.plateauMin && // Part 168
      plateauReached(bestAfter, rs.lowStop, 0.0, 0)) {
    rep.lowStopped = true;
    return true;
  }
  return false;
}

// refine2D, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void refine2DPart6(T0 &nets, T1 &rs, T2 &trace, T3 &cancel, T4 &g, T5 &rep, T6 &usage, T7 &prices, T8 &lp, T9 &region, T10 &total, T11 &bestAfter, T12 &best, T13 &accept, T14 &anneal) {
  for (int it = 0; it < rs.iters && total > 0; ++it) {
    if (refine2DPart6Case(nets, rs, trace, cancel, g, rep, usage, prices, lp, region, total, bestAfter, best, accept, anneal, it)) {
      break;
    }
  }
}

// refine2D, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void refine2DPart7(T0 &nets, T1 &rep, T2 &stageStart, T3 &best, T4 &anneal) {
  best.restore(nets);
  if (anneal) { // Part 147
    rep.annealWorse = gAnneal.worse;
    rep.annealKept = gAnneal.kept;
    gAnneal.on = false;
  }
  rep.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
}

RefineReport refine2D(const Design &d, std::vector<RoutedNet> &nets, const RefineSettings &rs,
                      bool trace, const std::atomic<bool> *cancel = nullptr) {
  const RoutingGrid &g = d.grid;
  RefineReport rep;
  Usage usage = usageFromCharges(g, nets);
  Prices prices(g);
  refine2DPart1(usage, prices);
  LayerPlan lp(g);
  SearchRegion region;
  auto stageStart = std::chrono::steady_clock::now();
  long long total = totalOverflow(g, usage);
  refine2DPart2(rep, total);
  std::vector<long long> bestAfter{rep.after};
  NetDelta best; // pd35route: the best state as a delta (was a full copy)
  refine2DPart3(nets, rs, trace, g, rep, usage, prices, lp, region, total, bestAfter);
  const AcceptMode accept = refineAcceptFor(rs, total);
  refine2DPart4(rs, trace, total, accept);
  const bool anneal = rs.annealT0 > 0 && accept == AcceptMode::kRevert;
  refine2DPart5(rs, anneal);
  refine2DPart6(nets, rs, trace, cancel, g, rep, usage, prices, lp, region, total, bestAfter, best, accept, anneal);
  refine2DPart7(nets, rep, stageStart, best, anneal);
  return rep;
}

// ---------------------------------------------------------------------------
// pd5route's own mechanism 2: hotspot rip-up. Every net touching the box
// around the remaining overflow is rerouted -- overflowed or not -- under
// pd2route's winning negotiation (present-demand pricing, every reroute
// kept), round after round for the nets still overflowed, and the best
// whole-grid state seen is kept. Refinement reroutes only overflowed nets;
// this also moves the legal nets packed around them.
// ---------------------------------------------------------------------------

// pd14route: the work-gated plateau rule. bestAfter[k] and popsAfter[k]
// are the best overflow and the cumulative search expansions after k rounds
// ([0] = at the stage's start). With window N > 0: stop after round k >= N
// when those N rounds expanded at least `pops` nodes and the best fell by
// less than max(1, gain * bestAfter[k - N]).
bool workGatedPlateau(const std::vector<long long> &bestAfter, const std::vector<long long> &popsAfter, int window,
                      long long pops, double gain) {
  if (window <= 0 || bestAfter.size() != popsAfter.size() || bestAfter.size() < static_cast<size_t>(window) + 1) {
    return false;
  }
  size_t k = bestAfter.size() - 1;
  if (popsAfter[k] - popsAfter[k - window] < pops) {
    return false;
  }
  return plateauReached(bestAfter, window, gain, 0);
}

// pd14route: PD14ROUTE_REGION_COST_WINDOW (rounds) and _COST_POPS
// (expansions), integers >= 0. Unset leaves a value as it is.
bool parseCostPlateau(const char *window, const char *pops, int &windowOut, long long &popsOut, std::string &err) {
  if (window) {
    char *end = nullptr;
    long x = std::strtol(window, &end, 10);
    if (end == window || *end != '\0' || x < 0 || x > 1000000) {
      err = std::string("PD14ROUTE_REGION_COST_WINDOW must be an integer >= 0 (got '") + window + "')";
      return false;
    }
    windowOut = static_cast<int>(x);
  }
  if (pops) {
    char *end = nullptr;
    long long x = std::strtoll(pops, &end, 10);
    if (end == pops || *end != '\0' || x < 0) {
      err = std::string("PD14ROUTE_REGION_COST_POPS must be an integer >= 0 (got '") + pops + "')";
      return false;
    }
    popsOut = x;
  }
  return true;
}

// pd38route: PD38ROUTE_REGION_COST_REL. The work-gated stop's threshold,
// scaled to the design: min(absPops, rel x before), where `before` is the
// search expansions made before the region stage. rel <= 0 leaves absPops;
// absPops 0 (no absolute threshold) gives rel x before alone; the product
// saturates instead of overflowing.
long long relativeCostPops(long long absPops, double rel, long long before) {
  if (!(rel > 0.0)) {
    return absPops;
  }
  double t = rel * static_cast<double>(std::max(0LL, before));
  long long scaled = t >= 9.0e18 ? std::numeric_limits<long long>::max() : static_cast<long long>(t);
  return absPops > 0 ? std::min(absPops, scaled) : scaled;
}

// pd38route: PD38ROUTE_REGION_COST_REL, a number >= 0 (0 = off). Unset
// leaves the value as it is.
bool parseCostRel(const char *v, double &out, std::string &err) {
  if (!v) {
    return true;
  }
  char *end = nullptr;
  double x = std::strtod(v, &end);
  if (end == v || *end != '\0' || !(x >= 0.0) || x > 1.0e6) {
    err = std::string("PD38ROUTE_REGION_COST_REL must be a number from 0 to 1e6 (got '") + v + "')";
    return false;
  }
  out = x;
  return true;
}

struct RegionSettings {
  bool enabled = false; // PD5ROUTE_REGION
  int expand = 5;       // PD5ROUTE_REGION_EXPAND: tiles added around the overflow's bbox
  int rounds = 60;      // PD5ROUTE_REGION_ROUNDS
  int boxInit = 10;     // PD5ROUTE_REGION_BOX_INIT: MSMV margin in round 0
  int boxGrow = 2;      // PD5ROUTE_REGION_BOX_GROW: added per round
  bool pieces = false;  // pd6route: PD6ROUTE_PIECES
  int costWindow = 0;         // pd14route: PD14ROUTE_REGION_COST_WINDOW (0 = off)
  long long costPops = 0;     // pd14route: PD14ROUTE_REGION_COST_POPS
  // Part 199: PD39ROUTE_REGION_COST_REROUTES=N (0 = off) -- the work-gated stop also fires when the window's rounds
  // rerouted at least N nets (the count each round's trace line reports) without the gain. Expansions stopped
  // measuring a round's cost once the search could run from both ends (Part 198: 43x fewer per round on bigblue4,
  // 5x on newblue7, so no rescaled PD14ROUTE_REGION_COST_POPS fits both); a round's reroutes do not depend on how
  // each is searched, and stay deterministic. 1.6 M per 150 rounds is 3.2e10 expansions at bigblue4's one-ended
  // 19060 per reroute: replayed on the sixteen one-ended traces it stops exactly where the expansion rule did.
  long long costReroutes = 0;
  int plateau = 0;            // pd12route: PD12ROUTE_REGION_PLATEAU (0 = off)
  double plateauGain = 0.01;  // pd12route: PD12ROUTE_PLATEAU_GAIN / 100
  long long plateauMin = 0;   // pd12route: PD12ROUTE_PLATEAU_MIN
  int boxCap = 0;             // pd13route: PD13ROUTE_*_BOX_CAP (0 = uncapped)
  int vcapTracks = 0;         // pd22route: PD22ROUTE_VCAP (0 = off)
  int vcapRadius = 5;         // pd22route: PD22ROUTE_VCAP_RADIUS
  double lagrange = 0;        // pd39route (Part 135): PD39ROUTE_REGION_LAGRANGE, the multipliers' step (0 = off)
  double overSlack = -1;      // Part 179: PD39ROUTE_REGION_OVER, the over-capacity cost's slack (< 0 = off)
  // Part 138: PD39ROUTE_REGION_BOX_EVIDENCE = step (0 = off): each net keeps its own margin, from boxInit,
  // grown by `step` (to boxCap) after a reroute whose search was box-limited and left the net overflowed,
  // instead of every net's margin being boxInit + boxGrow x round.
  int evidenceStep = 0;
  // Part 138: PD39ROUTE_REGION_WL_FLOOR (>= 0; 0 = off, NTHU's decay): the region stage's present-demand
  // WL term is max(factor, floor). PD1ROUTE_WL_FLOOR never reached this stage (its own CostSettings).
  double wlFloor = 0;
  std::string dumpTag = "A"; // Part 140 (trace): this stage's file name tag (A, A<variant>, B)
  // Part 141: PD39ROUTE_REGION_BOX_CAP_B -- the reclaim path's region box cap (-1 = the same as boxCap). That
  // path starts from the overflow the reclaim injects (bigblue2: 20734), which needs wider boxes.
  int boxCapB = -1;
  // Part 144: damping for the residue's oscillation. damp (PD39ROUTE_REGION_DAMP, 0-1; 0 = off): while a net is
  // rerouted, the congestion part of the cost of the edges on its previous route is scaled by 1 - damp.
  // cooldown (PD39ROUTE_REGION_COOLDOWN, rounds; 0 = off): a net rerouted in round r is not rerouted in rounds
  // r+1 .. r+cooldown.
  double damp = 0;
  int cooldown = 0;
  // Part 150: PD39ROUTE_REGION_WALL_H=B[,from] (B 0 = off): the wall-aware heuristic with minima kept per block
  // of B rows / columns, from region round `from` on.
  int wallB = 0, wallFrom = 0;
  // Part 146: PD39ROUTE_REGION_ABORT=above,rounds (above 0 = off): when more than `above` units of 2D overflow
  // enter the stage and its best is still not below its start after `rounds` rounds, stop -- such a stage
  // returned its start in every run seen (Part 142), so the routes are the same, sooner.
  long long abortAbove = 0;
  int abortRounds = 20;
  // Part 159 (track A, step A2): PD39ROUTE_REGION_BATCH=B[,spread] (B 0 = off) -- path A's rounds through the
  // slow tier's batched executor: each batch of B nets searched against a snapshot on PD37ROUTE_THREADS threads,
  // committed in net order, "fresh" conflicts carried to the next batch; the round's nets dealt round-robin over
  // spread x spread-tile cells first (0 = net order). Deterministic, the same at any thread count; not
  // byte-identical to the sequential stage.
  int batch = 0, batchSpread = 0;
  // Part 160: PD39ROUTE_REGION_BATCH=B,spread,1 -- the box conflict rule: a net is carried when an earlier commit
  // in its batch touched any tile it can read (its net box plus the search margin), not only when it would push
  // an edge an earlier commit filled. PD39ROUTE_REGION_BATCH_UNTIL=K (0 = every round): batched rounds before
  // round K, sequential from K on.
  bool batchBox = false;
  int batchUntil = 0;
  // Part 161: PD39ROUTE_REGION_BATCH_ADAPT=F (0 = off): the stage's round budget is counted in sequential rounds,
  // a batched round counting 1/F (a batched round costs a third to a quarter of a sequential one; Part 160: twice
  // the rounds recovered newblue1). While batched, a stall -- its best not improved by the plateau gain within the
  // plateau window, with no overflow floor (the standard's plateau floor, 1000, never lets the plateau rule act on
  // a residue) -- switches it to sequential rounds for the rest of the budget, with fresh windows.
  int batchAdapt = 0;
  // Part 163: PD39ROUTE_REGION_BATCH_ROUNDS=F (0 = off): a batched (path A) stage gets F x the round budget, all
  // batched -- Parts 160-161's rule (newblue1 30 = sequential, newblue4 148 vs 154). Unlike raising
  // PD5ROUTE_REGION_ROUNDS, it leaves the reclaim path's sequential region stage as it is.
  int batchRounds = 0;
  // Part 165: PD39ROUTE_REGION_BATCH_MAX=N (0 = no limit): batch only a stage entering with at most N units of 2D
  // overflow -- the hotspot regime; a stage entering with more (newblue3's spread overflow, 41504) runs
  // sequentially with its normal budget (Part 163: batched, it ended worse and slower).
  long long batchMax = 0;
  // Part 167: PD39ROUTE_REGION_BATCH_FALLBACK=G (0 = off): a batched stage that ends having improved on its start
  // by less than G units (1: never beat its start -- Part 166's bigblue4, 406 -> 406 in 150 batched rounds where
  // sequential rounds reach 396) puts its members back on their entry routes and runs again as the sequential
  // stage, with its normal budget. The rerun is the sequential stage exactly: the stage builds its usage and
  // prices from the routes it is given.
  long long batchFallback = 0;
};

// pd22route: PD22ROUTE_VCAP (tracks, 0-1000) and PD22ROUTE_VCAP_RADIUS
// (tiles, 0-1000); unset keeps the defaults. Fails loudly on anything else.
bool parseVirtualCap(const char *tracks, const char *radius, RegionSettings &out, std::string &err) {
  auto one = [&](const char *v, const char *name, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < 0 || x > 1000) {
      err = std::string(name) + " must be an integer 0-1000 (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  int t = out.vcapTracks, r = out.vcapRadius;
  if (!one(tracks, "PD22ROUTE_VCAP", t) || !one(radius, "PD22ROUTE_VCAP_RADIUS", r)) {
    return false;
  }
  out.vcapTracks = t;
  out.vcapRadius = r;
  return true;
}

bool parseRegionSettings(const char *enabled, const char *expand, const char *rounds, const char *boxInit,
                         const char *boxGrow, RegionSettings &out, std::string &err) {
  RegionSettings r;
  if (enabled) {
    std::string e(enabled);
    if (e == "1") {
      r.enabled = true;
    } else if (e == "0") {
      r.enabled = false;
    } else {
      err = "PD5ROUTE_REGION must be 0 or 1 (got '" + e + "')";
      return false;
    }
  }
  auto parseInt = [&](const char *v, const char *name, int lo, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < lo || x > 1000000) {
      err = std::string(name) + " must be an integer >= " + std::to_string(lo) + " (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  if (!parseInt(expand, "PD5ROUTE_REGION_EXPAND", 0, r.expand) ||
      !parseInt(rounds, "PD5ROUTE_REGION_ROUNDS", 0, r.rounds) ||
      !parseInt(boxInit, "PD5ROUTE_REGION_BOX_INIT", 1, r.boxInit) ||
      !parseInt(boxGrow, "PD5ROUTE_REGION_BOX_GROW", 0, r.boxGrow)) {
    return false;
  }
  out = r;
  return true;
}

struct TileBox {
  int x0, y0, x1, y1; // inclusive tile bounds
};

bool tileInBox(const TileBox *box, int x, int y) {
  return x >= box->x0 && x <= box->x1 && y >= box->y0 && y <= box->y1;
}

// The bounding box of every overflowed 2D edge's tiles (both ends),
// expanded by `expand` and clipped to the grid. False when nothing
// overflows.
bool overflowRegion(const RoutingGrid &g, const Usage &u, int expand, TileBox &box) {
  bool any = false;
  box = {g.nx, g.ny, -1, -1};
  auto add = [&](int x, int y) {
    box.x0 = std::min(box.x0, x);
    box.y0 = std::min(box.y0, y);
    box.x1 = std::max(box.x1, x);
    box.y1 = std::max(box.y1, y);
    any = true;
  };
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      size_t i = g.hIndex(x, y, 0);
      if (u.h[i] > u.capH[i]) {
        add(x, y);
        add(x + 1, y);
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      size_t i = g.vIndex(x, y, 0);
      if (u.v[i] > u.capV[i]) {
        add(x, y);
        add(x, y + 1);
      }
    }
  }
  if (!any) {
    return false;
  }
  box.x0 = std::max(0, box.x0 - expand);
  box.y0 = std::max(0, box.y0 - expand);
  box.x1 = std::min(g.nx - 1, box.x1 + expand);
  box.y1 = std::min(g.ny - 1, box.y1 + expand);
  return true;
}

// Does any of this net's charged 2D tile edges have an end inside `box`?
bool netTouchesBox(const RoutedNet &rn, const TileBox &box) {
  auto in = [&](int x, int y) { return x >= box.x0 && x <= box.x1 && y >= box.y0 && y <= box.y1; };
  for (const ChargeRecord &c : rn.charges) {
    for (int k = c.a; k <= c.b; ++k) {
      if (c.horizontal ? in(k, c.cross) : in(c.cross, k)) {
        return true;
      }
    }
  }
  return false;
}

struct RegionReport {
  long long before = 0, after = 0;
  int regionNets = 0, roundsRun = 0;
  TileBox box{0, 0, -1, -1};
  bool costStopped = false; // pd14route: stopped by the work-gated rule
  long long pops = 0;       // pd14route: search-node expansions in the stage
  bool plateaued = false; // pd12route: stopped by the plateau rule
  double seconds = 0;     // pd12route: stage wall time
  int lastMargin = 0;     // pd13route: the margin of the last round run
  long long vcapEdges = 0; // pd22route: 2D edges priced against a virtual capacity
  int vcapReduction = 0;   // pd22route: capacity units taken off each
  bool cancelled = false;  // pd22route: stopped by the fallback's cancel flag
  bool aborted = false;    // Part 146: stopped early, no better than its start (PD39ROUTE_REGION_ABORT)
  int switchedAt = -1;     // Part 161: the round a batched stage switched to sequential (-1: it did not)
  int threadsMin = 0, threadsMax = 0; // Part 165: the fewest and most threads a batched round ran on
  bool fallbackDue = false;    // Part 167: a batched stage short of PD39ROUTE_REGION_BATCH_FALLBACK, routes reset
  int fallbackFrom = -1;       // Part 167: the batched rounds run before the sequential rerun (-1: none)
  long long fallbackBest = 0;  // Part 167: the batched rounds' best
  double fallbackSeconds = 0;  // Part 167: their time (included in `seconds`)
  long long wallBuilds = 0, wallLowered = 0; // Part 150: the wall-aware heuristic's table
  long long evReroutes = 0, evLimited = 0, evGrew = 0; // Part 138: box evidence, summed over rounds
  double evMeanMargin = 0;                               // Part 138: members' mean margin at the end
};

// pd22route: the virtual-capacity zone. Every 2D edge with an end tile
// within `radius` tiles (x and y) of a tile of an edge overflowed in `u`
// gets reduction `reduction`; every other edge 0. Returns the number of
// edges reduced (0 when reduction <= 0 or nothing overflows).
long long virtualCapZone(const RoutingGrid &g, const Usage &u, int reduction, int radius, std::vector<int> &redH,
                         std::vector<int> &redV) {
  redH.assign(u.h.size(), 0);
  redV.assign(u.v.size(), 0);
  if (reduction <= 0) {
    return 0;
  }
  std::vector<char> hot(static_cast<size_t>(g.nx) * g.ny, 0);
  auto mark = [&](int x, int y) {
    for (int yy = std::max(0, y - radius); yy <= std::min(g.ny - 1, y + radius); ++yy) {
      for (int xx = std::max(0, x - radius); xx <= std::min(g.nx - 1, x + radius); ++xx) {
        hot[static_cast<size_t>(yy) * g.nx + xx] = 1;
      }
    }
  };
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      size_t i = g.hIndex(x, y, 0);
      if (u.h[i] > u.capH[i]) {
        mark(x, y);
        mark(x + 1, y);
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      size_t i = g.vIndex(x, y, 0);
      if (u.v[i] > u.capV[i]) {
        mark(x, y);
        mark(x, y + 1);
      }
    }
  }
  auto isHot = [&](int x, int y) { return hot[static_cast<size_t>(y) * g.nx + x] != 0; };
  long long n = 0;
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      if (isHot(x, y) || isHot(x + 1, y)) {
        redH[g.hIndex(x, y, 0)] = reduction;
        ++n;
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      if (isHot(x, y) || isHot(x, y + 1)) {
        redV[g.vIndex(x, y, 0)] = reduction;
        ++n;
      }
    }
  }
  return n;
}

// Part 140 (trace only): PD39ROUTE_REGION_DUMP=prefix writes, per region stage, prefix.<tag>.txt with each
// round's overflowed edges and every reroute's margin, box limit, work and halo (below). Never read by routing.
std::string gRegionDumpPrefix;

// Part 140: the halo -- for every 2D edge, the Manhattan distance (in edge steps over the same direction's
// edges, 4-neighbour) to the nearest edge of that direction with room for one more net of `unit`; 0 on an
// edge with room. A multi-source breadth-first search per direction, O(edges). -1 if no edge has room.
void edgeHalo(const RoutingGrid &g, const Usage &u, int unit, std::vector<int> &haloH, std::vector<int> &haloV) {
  auto one = [&](const std::vector<int> &use, const std::vector<int> &cap, int w, int h, std::vector<int> &dist) {
    dist.assign(use.size(), -1);
    std::vector<size_t> q;
    q.reserve(use.size());
    for (size_t i = 0; i < use.size(); ++i) {
      if (use[i] + unit <= cap[i]) {
        dist[i] = 0;
        q.push_back(i);
      }
    }
    for (size_t head = 0; head < q.size(); ++head) {
      const size_t i = q[head];
      const int x = static_cast<int>(i % w), y = static_cast<int>(i / w);
      const int nb[4][2] = {{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}};
      for (const auto &n : nb) {
        if (n[0] >= 0 && n[0] < w && n[1] >= 0 && n[1] < h) {
          const size_t j = static_cast<size_t>(n[1]) * w + n[0];
          if (dist[j] < 0) {
            dist[j] = dist[i] + 1;
            q.push_back(j);
          }
        }
      }
    }
  };
  one(u.h, u.capH, std::max(g.nx - 1, 0), g.ny, haloH);
  one(u.v, u.capV, g.nx, std::max(g.ny - 1, 0), haloV);
}

// Part 140: a net's halo now -- the largest halo over its 2D edges that are over capacity (0 if none).
int netHalo(const RoutingGrid &g, const Usage &u, const RoutedNet &rn, const std::vector<int> &haloH,
            const std::vector<int> &haloV) {
  int worst = 0;
  for (const ChargeRecord &c : rn.charges) {
    for (int t = c.a; t < c.b; ++t) {
      const size_t e = c.horizontal ? g.hIndex(t, c.cross, 0) : g.vIndex(c.cross, t, 0);
      const bool over = c.horizontal ? u.h[e] > u.capH[e] : u.v[e] > u.capV[e];
      if (over) {
        worst = std::max(worst, c.horizontal ? haloH[e] : haloV[e]);
      }
    }
  }
  return worst;
}

struct NetBox {
  int x0 = 0, y0 = 0, x1 = -1, y1 = -1;
};

// Every tile a net's per-net stage reads or writes: its segments and pins,
// one GCell around them (via demand charges a via's neighbours), clamped.
NetBox netBoxOf(const RoutingGrid &g, const RoutedNet &rn) {
  NetBox b{std::numeric_limits<int>::max(), std::numeric_limits<int>::max(), std::numeric_limits<int>::min(),
           std::numeric_limits<int>::min()};
  auto add = [&](int x, int y) {
    b.x0 = std::min(b.x0, x);
    b.y0 = std::min(b.y0, y);
    b.x1 = std::max(b.x1, x);
    b.y1 = std::max(b.y1, y);
  };
  for (const Seg &sg : rn.segs) {
    add(sg.x1, sg.y1);
    add(sg.x2, sg.y2);
  }
  for (const Pin &p : rn.net->pins) {
    add(p.x, p.y);
  }
  if (b.x1 < b.x0) {
    return NetBox{0, 0, g.nx - 1, g.ny - 1}; // nothing to place: the whole grid, conservatively
  }
  return NetBox{std::max(0, b.x0 - 1), std::max(0, b.y0 - 1), std::min(g.nx - 1, b.x1 + 1),
                std::min(g.ny - 1, b.y1 + 1)};
}

// Part 159: one region round through runSlowBatched (PD39ROUTE_REGION_BATCH); defined after it.
struct RegionBatchStats {
  long long rerouted = 0, batches = 0, committed = 0, unchanged = 0, carried = 0;
  double searchS = 0, commitS = 0, syncS = 0, taskS = 0, longestS = 0; // Part 164 (trace): the phases' times
  int threads = 0;                                                      // Part 165: the round's thread count
};
RegionBatchStats regionBatchedRound(const RoutingGrid &g, std::vector<RoutedNet> &nets, const std::vector<size_t> &list,
                                    Usage &usage, Prices &prices, const LayerPlan &lp, int margin, const TileBox *box,
                                    bool pieces, int round, int B, int spread, bool boxRule);
// Part 157 (trace only): the A1 replay of one region round; defined after runSlowBatched.
void regionA1Replay(const RoutingGrid &g, const std::vector<RoutedNet> &nets, const std::vector<size_t> &list,
                    const Usage &usage, Prices &prices, const LayerPlan &lp, int margin, const TileBox *box,
                    bool pieces, int round);

// One region stage as configured; regionNegotiate (below) adds Part 167's sequential rerun.
// regionNegotiateOnce, part 1: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart1(T0 &g, T1 &rep, T2 &usage) {
  rep.before = rep.after = totalOverflow(g, usage);
}

// regionNegotiateOnce, part 2: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart2(T0 &nets, T1 &rep, T2 &members) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant && nets[i].pts.size() >= 2 && netTouchesBox(nets[i], rep.box)) {
      members.push_back(i);
    }
  }
  rep.regionNets = static_cast<int>(members.size());
}

// regionNegotiateOnce, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void regionNegotiateOncePart3(T0 &rs, T1 &usage, T2 &prices, T3 &cs) {
  cs.model = CostModel::kPresentDemand;
  cs.wlFloor = rs.wlFloor; // Part 138 (0 = NTHU's decay, as before)
  configureCostModel(prices, usage, cs);
}

// regionNegotiateOnce, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void regionNegotiateOncePart4(T0 &rs, T1 &trace, T2 &g, T3 &rep, T4 &usage, T5 &prices, T6 &vredH, T7 &vredV) {
  if (rs.vcapTracks > 0) {
    rep.vcapReduction = rs.vcapTracks * (1 + g.minSpacing[0]);
    rep.vcapEdges = virtualCapZone(g, usage, rep.vcapReduction, rs.vcapRadius, vredH, vredV);
    prices.vredH = &vredH;
    prices.vredV = &vredV;
    if (trace) {
      std::cerr << "region virtual capacity: " << rep.vcapEdges << " edges within " << rs.vcapRadius
                << " tiles of the overflow priced " << rep.vcapReduction << " capacity units lower ("
                << rs.vcapTracks << " tracks)\n";
    }
  }
}

// regionNegotiateOnce, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void regionNegotiateOncePart5(T0 &rs, T1 &trace, T2 &usage, T3 &prices, T4 &lagH, T5 &lagV) {
  if (rs.lagrange > 0) {
    lagH.assign(usage.h.size(), 0.0);
    lagV.assign(usage.v.size(), 0.0);
    prices.lagH = &lagH;
    prices.lagV = &lagV;
  }
  prices.overSlack = rs.overSlack; // Part 179
  if (rs.overSlack >= 0 && trace) {
    std::cerr << "region over-capacity cost: demand priced at most capacity + " << rs.overSlack << " x capacity\n";
  }
}

// regionNegotiateOnce, part 6: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart6(T0 &nets, T1 &members, T2 &best) {
  for (size_t i : members) {
    best.push_back({nets[i].charges, nets[i].segs});
  }
  gSearchTrace = SearchTraceStats{}; // Part 138 (trace): this stage's rounds only
}

// regionNegotiateOnce, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart7(T0 &rs, T1 &g, T2 &rep, T3 &members, T4 &dump) {
  if (!gRegionDumpPrefix.empty()) {
    dump = std::make_unique<std::ofstream>(gRegionDumpPrefix + "." + rs.dumpTag + ".txt");
    if (!*dump) {
      fail("PD39ROUTE_REGION_DUMP: cannot write " + gRegionDumpPrefix + "." + rs.dumpTag + ".txt");
    }
    *dump << "G " << g.nx << " " << g.ny << " members " << members.size() << " start " << rep.before
          << " lagrange " << rs.lagrange << " vcap " << rs.vcapTracks << " over " << rs.overSlack << "\n";
  }
}

// regionNegotiateOnce, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart8(T0 &rs, T1 &usage, T2 &prices, T3 &incH, T4 &incV) {
  if (rs.damp > 0) {
    incH.assign(usage.h.size(), 0);
    incV.assign(usage.v.size(), 0);
    prices.incH = &incH;
    prices.incV = &incV;
    prices.incBeta = rs.damp;
  }
}

// regionNegotiateOnce, part 9: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart9(T0 &rs, T1 &g, T2 &wall) {
  wall.B = rs.wallB;
  wall.amount = 1 + g.minSpacing[0];
}

// regionNegotiateOnce, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart10(T0 &rs, T1 &trace, T2 &rep, T3 &pathA, T4 &batchEntry) {
  if (rs.batch > 0 && pathA && trace) {
    std::cerr << "region stage: " << rep.before << " units of 2D overflow entering; "
              << (batchEntry ? "batched rounds on " + std::to_string(batchThreads()) + " threads"
                             : "sequential rounds (above PD39ROUTE_REGION_BATCH_MAX " + std::to_string(rs.batchMax) + ")")
              << "\n";
  }
}

// regionNegotiateOnce, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void regionNegotiateOncePart11(T0 &nets, T1 &rs, T2 &members, T3 &pathA, T4 &batchEntry, T5 &entryRoutes) {
  if (rs.batchFallback > 0 && rs.batch > 0 && pathA && batchEntry) {
    entryRoutes.reserve(members.size());
    for (size_t i : members) {
      entryRoutes.push_back(nets[i]);
    }
  }
}

// regionNegotiateOncePart12Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void regionNegotiateOncePart12CasePart1(T0 &rs, T1 &g, T2 &rep, T3 &usage, T4 &dump, T5 &haloH, T6 &haloV, T7 &haloUnit, T8 &r) {
  rep.lastMargin = stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap);
  if (dump) {
    edgeHalo(g, usage, haloUnit, haloH, haloV); // Part 140: at the round's start
  }
}

// regionNegotiateOncePart12Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void regionNegotiateOncePart12CasePart2(T0 &g, T1 &prices, T2 &wall, T3 &wallOn) {
  if (wallOn) {
    wallBuild(wall, g, prices);
  }
  gWall = wallOn ? &wall : nullptr;
}

// regionNegotiateOncePart12Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void regionNegotiateOncePart12CasePart3(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T7 &lp, T8 &r, T9 &wallOn, T10 &a1, T11 &a1Chain, T12 &a1Weight) {
  if (a1) {
    if (rs.evidenceStep > 0 || rs.cooldown > 0 || rs.damp > 0 || wallOn) {
      std::cerr << "region A1 round " << r << ": skipped (evidence boxes, cooldown, damping or the wall bound "
                   "keep per-net state the replay does not copy)\n";
    } else {
      std::vector<size_t> list;
      for (size_t k = 0; k < members.size(); ++k) {
        if ((r == 0 && !gRegionRound0Over) || netOverflowed(g, usage, nets[members[k]])) {
          list.push_back(members[k]);
        }
      }
      regionA1Replay(g, nets, list, usage, prices, lp, stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap),
                     (r == 0 && !gRegionRound0Over) ? &rep.box : nullptr, rs.pieces, r);
      a1Chain.assign(static_cast<size_t>(g.nx) * g.ny, 0);
      a1Weight.assign(a1Chain.size(), 0.0);
    }
  }
}

// regionNegotiateOncePart12Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart12CasePart4(T0 &rs, T1 &wallOn, T2 &batched) {
  if (batched && (rs.evidenceStep > 0 || rs.cooldown > 0 || rs.damp > 0 || wallOn)) {
    fail("PD39ROUTE_REGION_BATCH: a batched region stage cannot run with evidence boxes, cooldown, damping or the "
         "wall bound (a portfolio variant asked for one)");
  }
}

// regionNegotiateOncePart12Case, part 5: the next statements of the test
template <class T0, class T1, class T2> void regionNegotiateOncePart12CasePart5(T0 &g, T1 &spec, T2 &specW) {
  if (spec) {
    for (int B : gRegionSpec) {
      SpecWindow w;
      w.B = B;
      w.stamp.assign(static_cast<size_t>(g.nx) * g.ny, 0);
      specW.push_back(std::move(w));
    }
  }
}

// regionNegotiateOncePart12CasePart6Case: the body of a branch of regionNegotiateOncePart12CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void regionNegotiateOncePart12CasePart6Case(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T7 &lp, T8 &r, T9 &rerouted, T10 &bstats) {
  std::vector<size_t> list; // the round's nets: overflowed at its start (every member in round 0)
  for (size_t k = 0; k < members.size(); ++k) {
    if ((r == 0 && !gRegionRound0Over) || netOverflowed(g, usage, nets[members[k]])) {
      list.push_back(members[k]);
    }
  }
  bstats = regionBatchedRound(g, nets, list, usage, prices, lp, stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap),
                              (r == 0 && !gRegionRound0Over) ? &rep.box : nullptr, rs.pieces, r, rs.batch, rs.batchSpread, rs.batchBox);
  rerouted = static_cast<int>(bstats.rerouted);
  rep.threadsMin = rep.threadsMin > 0 ? std::min(rep.threadsMin, bstats.threads) : bstats.threads;
  rep.threadsMax = std::max(rep.threadsMax, bstats.threads);
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void regionNegotiateOncePart12CasePart6Case2Part1CasePart1(T0 &g, T1 &a1Chain, T2 &a1Weight, T3 &a1Seq, T4 &rn, T5 &margin, T6 &a1Box, T7 &a1In, T8 &a1WIn, T9 &a1Old) {
  if (a1Seq) {
    a1Box = netBoxOf(g, rn);
    a1Box.x0 = std::max(0, a1Box.x0 - margin);
    a1Box.y0 = std::max(0, a1Box.y0 - margin);
    a1Box.x1 = std::min(g.nx - 1, a1Box.x1 + margin);
    a1Box.y1 = std::min(g.ny - 1, a1Box.y1 + margin);
    for (int y = a1Box.y0; y <= a1Box.y1; ++y) {
      for (int x = a1Box.x0; x <= a1Box.x1; ++x) {
        const size_t t = static_cast<size_t>(y) * g.nx + x;
        a1In = std::max(a1In, a1Chain[t]);
        a1WIn = std::max(a1WIn, a1Weight[t]);
      }
    }
    a1Old = rn.charges;
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void regionNegotiateOncePart12CasePart6Case2Part1CasePart2(T0 &rs, T1 &g, T2 &usage, T3 &prices, T4 &incH, T5 &incV, T6 &incStamp, T7 &wall, T8 &wallOn, T9 &rn) {
  if (rs.damp > 0) {       // Part 144: stamp the net's current route
    if (++incStamp == 0) { // wrapped: clear and restart
      std::fill(incH.begin(), incH.end(), 0);
      std::fill(incV.begin(), incV.end(), 0);
      incStamp = 1;
    }
    prices.incStamp = incStamp;
    for (const ChargeRecord &c : rn.charges) {
      for (int t = c.a; t < c.b; ++t) {
        if (c.horizontal) {
          incH[g.hIndex(t, c.cross, 0)] = incStamp;
        } else {
          incV[g.vIndex(c.cross, t, 0)] = incStamp;
        }
      }
    }
  }
  if (wallOn) { // Part 150: what the net's own rip-up will make cheaper
    wallLower(wall, g, prices, usage, rn.charges);
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void regionNegotiateOncePart12CasePart6Case2Part1CasePart3(T0 &g, T1 &spec, T2 &specRead, T3 &specTiles, T4 &rn, T5 &specOld) {
  if (spec) { // Part 236: the reroute's reads start with its own route (its overflow test reads it)
    specRead.clear();
    specOld = rn.charges;
    specTiles(specOld, [&](int t) { specRead.push_back(t); });
    gReadNx = g.nx;
    gReadTiles = &specRead;
  }
  gSearchDumpHere = true; // Part 153 (trace only)
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 4: the next statements of the test
void regionNegotiateOncePart12CasePart6Case2Part1CasePart4() {
  gBoxLimited = false;
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 5: Round 0: every piece with wire in the box; later: overflowed ones.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void regionNegotiateOncePart12CasePart6Case2Part1CasePart5(T0 &rs, T1 &g, T2 &rep, T3 &usage, T4 &prices, T5 &lp, T6 &region, T7 &r, T8 &rerouted, T9 &spec, T10 &specW, T11 &specRead, T12 &specTiles, T13 &rn, T14 &margin, T15 &specOld, T16 &popsBefore, T17 &done) {
  if (rs.pieces) {
    // Round 0: every piece with wire in the box; later: overflowed ones.
    PieceStats ps = rerouteNetPieces(g, usage, prices, lp, region, rn, margin, AcceptMode::kKeep,
                                     (r == 0 && !gRegionRound0Over) ? &rep.box : nullptr);
    if (ps.ok) {
      rerouted += ps.pieces;
      done = true;
    }
  }
  if (!done) {
    rn.boxMargin = margin;
    routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, rn);
    ++rerouted;
  }
  gSearchDumpHere = false; // Part 153
  if (spec) {              // Part 236: did an earlier reroute of this window write a tile this one read?
    gReadTiles = nullptr;
    const double p = static_cast<double>(gSearchPops - popsBefore);
    const double T = std::max(1, gThreads);
    for (SpecWindow &w : specW) {
      if (w.inWin == w.B) { // the window closes: its parallel phase
        w.units += std::max(w.winSum / T, w.winMax);
        ++w.win;
        w.inWin = 0;
        w.winSum = w.winMax = 0;
      }
      bool conflict = false;
      for (int t : specRead) {
        if (w.stamp[static_cast<size_t>(t)] == w.win + 1) {
          conflict = true;
          break;
        }
      }
      ++w.nets;
      ++w.inWin;
      w.pops += p;
      w.winSum += p; // every net is searched speculatively
      w.winMax = std::max(w.winMax, p);
      if (conflict) { // and searched again, in order, at commit
        ++w.conflicts;
        w.conflictPops += p;
        w.units += p;
      }
      specTiles(specOld, [&](int t) { w.stamp[static_cast<size_t>(t)] = w.win + 1; });
      specTiles(rn.charges, [&](int t) { w.stamp[static_cast<size_t>(t)] = w.win + 1; });
    }
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26> void regionNegotiateOncePart12CasePart6Case2Part1CasePart6(T0 &rs, T1 &g, T2 &rep, T3 &usage, T4 &members, T6 &dump, T7 &evCap, T8 &evMargin, T9 &r, T10 &roundLimited, T11 &roundGrew, T12 &a1Chain, T13 &a1Weight, T14 &a1MaxChain, T15 &a1MaxWeight, T16 &a1Nets, T17 &a1Pops, T18 &a1Seq, T19 &k, T20 &rn, T21 &margin, T22 &a1In, T23 &a1WIn, T24 &a1Old, T25 &haloNow, T26 &popsBefore) {
  if (a1Seq) { // Part 157: the net's writes -- every tile of its old and new routes -- carry its chain on
    const long long p = gSearchPops - popsBefore;
    const int c = a1In + 1;
    const double w = a1WIn + static_cast<double>(p);
    ++a1Nets;
    a1Pops += p;
    a1MaxChain = std::max(a1MaxChain, c);
    a1MaxWeight = std::max(a1MaxWeight, w);
    auto mark = [&](const std::vector<ChargeRecord> &cs) {
      for (const ChargeRecord &ch : cs) {
        for (int t = ch.a; t <= ch.b; ++t) {
          const int x = ch.horizontal ? t : ch.cross, y = ch.horizontal ? ch.cross : t;
          const size_t i = static_cast<size_t>(y) * g.nx + x;
          a1Chain[i] = std::max(a1Chain[i], c);
          a1Weight[i] = std::max(a1Weight[i], w);
        }
      }
    };
    mark(a1Old);
    mark(rn.charges);
  }
  if (dump) { // Part 140: N round net margin limited pops halo
    *dump << "N " << r << " " << members[k] << " " << margin << " " << (gBoxLimited ? 1 : 0) << " "
          << gSearchPops - popsBefore << " " << haloNow << "\n";
  }
  if (rs.evidenceStep > 0) {
    ++rep.evReroutes;
    if (gBoxLimited) {
      ++roundLimited;
      if (evMargin[k] < evCap && netOverflowed(g, usage, rn)) {
        evMargin[k] =
            static_cast<int>(std::min<long long>(evCap, static_cast<long long>(evMargin[k]) + rs.evidenceStep));
        ++roundGrew;
      }
    }
  }
}

// regionNegotiateOncePart12CasePart6Case2Part1Case: the body of a loop of regionNegotiateOncePart12CasePart6Case2Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36> void regionNegotiateOncePart12CasePart6Case2Part1Case(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &spec, T33 &specW, T34 &specRead, T35 &specTiles, T36 &k) {
  RoutedNet &rn = nets[members[k]];
  if ((r > 0 || gRegionRound0Over) && !netOverflowed(g, usage, rn)) {
    return;
  }
  const int margin = rs.evidenceStep > 0 ? evMargin[k] : stageMargin(rs.boxInit, rs.boxGrow, r, rs.boxCap);
  NetBox a1Box;
  int a1In = 0;
  double a1WIn = 0;
  std::vector<ChargeRecord> a1Old;
  regionNegotiateOncePart12CasePart6Case2Part1CasePart1(g, a1Chain, a1Weight, a1Seq, rn, margin, a1Box, a1In, a1WIn, a1Old);
  if (rs.cooldown > 0) { // Part 144: sit out the rounds after a reroute
    if (r - lastRerouted[k] <= rs.cooldown) {
      return;
    }
    lastRerouted[k] = r;
  }
  regionNegotiateOncePart12CasePart6Case2Part1CasePart2(rs, g, usage, prices, incH, incV, incStamp, wall, wallOn, rn);
  std::vector<ChargeRecord> specOld;
  regionNegotiateOncePart12CasePart6Case2Part1CasePart3(g, spec, specRead, specTiles, rn, specOld);
  const int haloNow = dump ? netHalo(g, usage, rn, haloH, haloV) : 0;
  const long long popsBefore = gSearchPops;
  regionNegotiateOncePart12CasePart6Case2Part1CasePart4();
  bool done = false;
  regionNegotiateOncePart12CasePart6Case2Part1CasePart5(rs, g, rep, usage, prices, lp, region, r, rerouted, spec, specW, specRead, specTiles, rn, margin, specOld, popsBefore, done);
  regionNegotiateOncePart12CasePart6Case2Part1CasePart6(rs, g, rep, usage, members, dump, evCap, evMargin, r, roundLimited, roundGrew, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, k, rn, margin, a1In, a1WIn, a1Old, haloNow, popsBefore);
}

// regionNegotiateOncePart12CasePart6Case2, part 1: Part 157: what this reroute can read -- the net's box plus the search margin -- and the chain into it
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35> void regionNegotiateOncePart12CasePart6Case2Part1(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &spec, T33 &specW, T34 &specRead, T35 &specTiles) {
  for (size_t k = 0; k < members.size(); ++k) {
    regionNegotiateOncePart12CasePart6Case2Part1Case(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, spec, specW, specRead, specTiles, k);
  }
}

// regionNegotiateOncePart12CasePart6Case2: the body of a branch of regionNegotiateOncePart12CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35> void regionNegotiateOncePart12CasePart6Case2(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &spec, T33 &specW, T34 &specRead, T35 &specTiles) {
  regionNegotiateOncePart12CasePart6Case2Part1(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, spec, specW, specRead, specTiles);
}

// regionNegotiateOncePart12Case, part 6: Part 157: what this reroute can read -- the net's box plus the search margin -- and the chain into it
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36, class T37> void regionNegotiateOncePart12CasePart6(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &members, T6 &prices, T8 &lp, T9 &region, T10 &dump, T11 &haloH, T12 &haloV, T13 &incH, T14 &incV, T15 &incStamp, T16 &lastRerouted, T17 &wall, T18 &evCap, T19 &evMargin, T20 &r, T21 &rerouted, T22 &roundLimited, T23 &roundGrew, T24 &wallOn, T25 &a1Chain, T26 &a1Weight, T27 &a1MaxChain, T28 &a1MaxWeight, T29 &a1Nets, T30 &a1Pops, T31 &a1Seq, T32 &batched, T33 &spec, T34 &specW, T35 &specRead, T36 &specTiles, T37 &bstats) {
  if (batched) {
    regionNegotiateOncePart12CasePart6Case(nets, rs, g, rep, usage, members, prices, lp, r, rerouted, bstats);
  } else {
    regionNegotiateOncePart12CasePart6Case2(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, spec, specW, specRead, specTiles);
  }
}

// regionNegotiateOncePart12Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void regionNegotiateOncePart12CasePart7(T0 &rs, T1 &rep, T2 &usage, T3 &prices, T4 &lagH, T5 &lagV, T6 &r, T7 &roundLimited, T8 &roundGrew, T9 &a1MaxChain, T10 &a1MaxWeight, T11 &a1Seconds, T12 &a1Nets, T13 &a1Pops, T14 &a1Seq, T15 &a1T0, T16 &spec, T17 &specW) {
  if (a1Seq) { // Part 157
    a1Seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - a1T0).count();
    std::cerr << "region A1 round " << r << " sequential: " << a1Nets << " nets rerouted, " << a1Seconds
              << " s, pops " << a1Pops << "; exact dependency chain " << a1MaxChain << " (ceiling "
              << (a1MaxChain > 0 ? double(a1Nets) / a1MaxChain : 0.0) << "x), work-weighted critical path "
              << a1MaxWeight << " pops (ceiling " << (a1MaxWeight > 0 ? double(a1Pops) / a1MaxWeight : 0.0)
              << "x)\n";
  }
  if (spec && !specW.empty() && specW[0].nets > 0) { // Part 236
    std::cerr << "region spec round " << r << ": " << specW[0].nets << " reroutes, pops " << std::fixed
              << std::setprecision(0) << specW[0].pops << std::setprecision(1);
    for (SpecWindow &w : specW) {
      w.units += std::max(w.winSum / std::max(1, gThreads), w.winMax);
      std::cerr << "; B " << w.B << ": replayed " << w.conflicts << " (" << 100.0 * w.conflicts / w.nets
                << "% of reroutes, " << (w.pops > 0 ? 100.0 * w.conflictPops / w.pops : 0.0) << "% of pops), ceiling "
                << std::setprecision(2) << (w.units > 0 ? w.pops / w.units : 0.0) << "x on " << gThreads
                << " threads" << std::setprecision(1);
      std::lock_guard<std::mutex> lock(gRegionSpecMutex);
      gRegionSpecTotal[w.B].first += w.pops;
      gRegionSpecTotal[w.B].second += w.units;
    }
    std::cerr << std::defaultfloat << std::setprecision(6) << "\n";
  }
  rep.evLimited += roundLimited;
  rep.evGrew += roundGrew;
  advancePresentDemand(prices, usage);
  if (rs.lagrange > 0) {
    advanceLagrange(lagH, usage.h, usage.capH, rs.lagrange);
    advanceLagrange(lagV, usage.v, usage.capV, rs.lagrange);
  }
}

// regionNegotiateOncePart12Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void regionNegotiateOncePart12CasePart8(T0 &rep, T1 &usage, T2 &dump, T3 &r, T4 &total) {
  rep.roundsRun = r + 1;
  if (dump) { // Part 140: R round total, then O h|v edge excess for every edge over capacity
    *dump << "R " << r << " " << total << "\n";
    for (size_t e = 0; e < usage.h.size(); ++e) {
      if (usage.h[e] > usage.capH[e]) {
        *dump << "O h " << e << " " << usage.h[e] - usage.capH[e] << "\n";
      }
    }
    for (size_t e = 0; e < usage.v.size(); ++e) {
      if (usage.v[e] > usage.capV[e]) {
        *dump << "O v " << e << " " << usage.v[e] - usage.capV[e] << "\n";
      }
    }
  }
  grprof::event("region round", r); // Part 126: Instruments marker
}

// regionNegotiateOncePart12Case, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void regionNegotiateOncePart12CasePart9(T0 &nets, T1 &rs, T2 &trace, T3 &rep, T4 &popsAtStart, T5 &popsAfter, T6 &members, T7 &best, T8 &wall, T9 &evMargin, T10 &r, T11 &rerouted, T12 &roundLimited, T13 &roundGrew, T14 &wallOn, T15 &batched, T16 &bstats, T17 &total) {
  if (trace) {
    std::cerr << "region round " << r << ": 2D overflow " << total << " (rerouted " << rerouted << ", pops "
              << gSearchPops - (popsAfter.empty() ? popsAtStart : popsAfter.back()) << ")";
    if (wallOn) { // Part 150
      std::cerr << " wall-h B " << wall.B << " (lowered " << wall.lowered << ")";
    }
    if (batched) { // Part 159
      std::cerr << " batched B " << rs.batch << " spread " << rs.batchSpread << (rs.batchBox ? " box rule" : "")
                << ": " << bstats.batches
                << " batches, committed " << bstats.committed << ", unchanged " << bstats.unchanged << ", carried "
                << bstats.carried << std::fixed << std::setprecision(3) << " (search " << bstats.searchS << " s, commit "
                << bstats.commitS << " s, sync " << bstats.syncS << " s; task sum " << bstats.taskS
                << " s, batches' longest " << bstats.longestS << " s)" << std::defaultfloat << std::setprecision(6);
    }
    if (rs.evidenceStep > 0) {
      long long sum = 0;
      int mx = 0;
      for (int m : evMargin) {
        sum += m;
        mx = std::max(mx, m);
      }
      std::cerr << " box evidence: limited " << roundLimited << ", grew " << roundGrew << ", margin mean "
                << (evMargin.empty() ? 0.0 : double(sum) / evMargin.size()) << " max " << mx;
    }
    if (gSearchTraceOn) { // Part 138: this round's searches, by cost ratio and box fill (share of pops)
      const SearchTraceStats &t = gSearchTrace;
      auto pct = [&](long long x) { return t.pops > 0 ? 100.0 * double(x) / double(t.pops) : 0.0; };
      std::cerr << std::fixed << std::setprecision(1) << " searches " << t.n << ", pops% by ratio <2 "
                << pct(t.popsR[0]) << " 2-10 " << pct(t.popsR[1]) << " 10-100 " << pct(t.popsR[2]) << " 100-1e3 "
                << pct(t.popsR[3]) << " >=1e3 " << pct(t.popsR[4]) << " h=0 " << pct(t.popsR[5])
                << "; by box fill <0.1 " << pct(t.popsF[0]) << " 0.1-0.5 " << pct(t.popsF[1]) << " 0.5-0.9 "
                << pct(t.popsF[2]) << " >=0.9 " << pct(t.popsF[3]) << "; searches by ratio";
      for (int ri = 0; ri < SearchTraceStats::kR; ++ri) {
        std::cerr << " " << t.nR[ri];
      }
      std::cerr << std::defaultfloat << std::setprecision(6);
    }
    std::cerr << "\n";
  }
  gSearchTrace = SearchTraceStats{};
  if (total < rep.after) {
    rep.after = total;
    for (size_t k = 0; k < members.size(); ++k) {
      best[k] = {nets[members[k]].charges, nets[members[k]].segs};
    }
  }
}

// regionNegotiateOncePart12Case, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void regionNegotiateOncePart12CasePart10(T0 &rs, T1 &rep, T2 &bestAfter, T3 &popsAfter, T4 &reroutesAfter, T5 &adaptive, T6 &spent, T7 &trajBest, T8 &rerouted, T9 &batched, T10 &total) {
  bestAfter.push_back(rep.after);
  popsAfter.push_back(gSearchPops);
  reroutesAfter.push_back(reroutesAfter.back() + rerouted); // Part 199
  spent += batched && adaptive ? 1.0 / rs.batchAdapt : 1.0; // Part 161
  trajBest.push_back(trajBest.empty() ? total : std::min(trajBest.back(), total));
}

// regionNegotiateOncePart12CaseStep: one statement of regionNegotiateOncePart12Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> std::optional<bool> regionNegotiateOncePart12CaseStep(T0 &rs, T1 &trace, T2 &rep, T3 &bestAfter, T4 &popsAfter, T5 &reroutesAfter, T6 &adaptive, T7 &budget, T8 &switched, T9 &spent, T10 &trajBest, T11 &r, T12 &batched) {
if (adaptive && batched && plateauReached(trajBest, rs.plateau, rs.plateauGain, 0)) { // Part 161: stalled
  switched = true;
  rep.switchedAt = r + 1;
  bestAfter.assign(1, rep.after);
  popsAfter.assign(1, gSearchPops);
  reroutesAfter.assign(1, 0);
  if (trace) {
    std::cerr << "region stage: batched rounds stopped improving (best " << trajBest.back() << ", under "
              << 100 * rs.plateauGain << "% in " << rs.plateau << " rounds) after round " << r
              << "; sequential rounds from round " << r + 1 << ", " << budget - spent
              << " of the " << budget << "-round budget left\n";
  }
  return std::optional<bool>(false);
}
  return std::nullopt;
}

// regionNegotiateOncePart12Case: the body of a loop of regionNegotiateOncePart12.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36, class T37> bool regionNegotiateOncePart12Case(T0 &nets, T1 &rs, T2 &trace, T3 &cancel, T4 &g, T5 &rep, T6 &usage, T7 &bestAfter, T8 &popsAtStart, T9 &popsAfter, T10 &reroutesAfter, T11 &members, T12 &prices, T14 &lagH, T15 &lagV, T16 &lp, T17 &region, T18 &best, T19 &dump, T20 &haloH, T21 &haloV, T22 &haloUnit, T23 &incH, T24 &incV, T25 &incStamp, T26 &lastRerouted, T27 &wall, T28 &evCap, T29 &evMargin, T30 &pathA, T31 &batchEntry, T32 &adaptive, T33 &budget, T34 &switched, T35 &spent, T36 &trajBest, T37 &r) {
  if (cancel && cancel->load()) {
    rep.cancelled = true;
    return true;
  }
  int rerouted = 0;
  long long roundLimited = 0, roundGrew = 0;
  regionNegotiateOncePart12CasePart1(rs, g, rep, usage, dump, haloH, haloV, haloUnit, r);
  const bool wallOn = rs.wallB > 0 && r >= rs.wallFrom; // Part 150
  regionNegotiateOncePart12CasePart2(g, prices, wall, wallOn);
  const bool a1 = rs.dumpTag == "A" &&
                  std::find(gRegionA1Rounds.begin(), gRegionA1Rounds.end(), r) != gRegionA1Rounds.end();
  std::vector<int> a1Chain;     // per tile: the longest chain of nets whose writes reach it, this round
  std::vector<double> a1Weight; // per tile: the same, weighted by each net's search work
  int a1MaxChain = 0;
  double a1MaxWeight = 0, a1Seconds = 0;
  long long a1Nets = 0, a1Pops = 0;
  regionNegotiateOncePart12CasePart3(nets, rs, g, rep, usage, members, prices, lp, r, wallOn, a1, a1Chain, a1Weight);
  const bool a1Seq = !a1Chain.empty();
  const auto a1T0 = std::chrono::steady_clock::now();
  const bool batched = rs.batch > 0 && pathA && batchEntry &&  // Part 159: path A only; Part 165: entry gate
                       (rs.batchUntil == 0 || r < rs.batchUntil) && // Part 160
                       !switched;                                    // Part 161
  regionNegotiateOncePart12CasePart4(rs, wallOn, batched);
  const bool spec = !gRegionSpec.empty() && !batched && !a1Seq;
  std::vector<SpecWindow> specW;
  regionNegotiateOncePart12CasePart5(g, spec, specW);
  std::vector<int> specRead;
  auto specTiles = [&](const std::vector<ChargeRecord> &cs, const std::function<void(int)> &f) {
    for (const ChargeRecord &ch : cs) {
      for (int t = ch.a; t <= ch.b; ++t) {
        f((ch.horizontal ? ch.cross : t) * g.nx + (ch.horizontal ? t : ch.cross));
      }
    }
  };
  RegionBatchStats bstats;
  regionNegotiateOncePart12CasePart6(nets, rs, g, rep, usage, members, prices, lp, region, dump, haloH, haloV, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, a1Chain, a1Weight, a1MaxChain, a1MaxWeight, a1Nets, a1Pops, a1Seq, batched, spec, specW, specRead, specTiles, bstats);
  regionNegotiateOncePart12CasePart7(rs, rep, usage, prices, lagH, lagV, r, roundLimited, roundGrew, a1MaxChain, a1MaxWeight, a1Seconds, a1Nets, a1Pops, a1Seq, a1T0, spec, specW);
  long long total = totalOverflow(g, usage);
  regionNegotiateOncePart12CasePart8(rep, usage, dump, r, total);
  regionNegotiateOncePart12CasePart9(nets, rs, trace, rep, popsAtStart, popsAfter, members, best, wall, evMargin, r, rerouted, roundLimited, roundGrew, wallOn, batched, bstats, total);
  if (total == 0) {
    return true;
  }
  regionNegotiateOncePart12CasePart10(rs, rep, bestAfter, popsAfter, reroutesAfter, adaptive, spent, trajBest, rerouted, batched, total);
  if (auto optPart = regionNegotiateOncePart12CaseStep(rs, trace, rep, bestAfter, popsAfter, reroutesAfter, adaptive, budget, switched, spent, trajBest, r, batched)) {
    return std::move(*optPart);
  }
  const bool plateau = plateauReached(bestAfter, rs.plateau, rs.plateauGain, rs.plateauMin);
  const bool workStop =
      !plateau &&
      (workGatedPlateau(bestAfter, popsAfter, rs.costWindow, rs.costPops, rs.plateauGain) ||
       (rs.costReroutes > 0 && // Part 199
        workGatedPlateau(bestAfter, reroutesAfter, rs.costWindow, rs.costReroutes, rs.plateauGain)));
  if (plateau) {
    rep.plateaued = true;
    return true;
  }
  if (workStop) {
    rep.costStopped = true;
    return true;
  }
  if (rs.abortAbove > 0 && rep.before > rs.abortAbove && r + 1 >= rs.abortRounds && rep.after >= rep.before) {
    rep.aborted = true; // Part 146: no gain on a large start by now
    return true;
  }
  return false;
}

// regionNegotiateOnce, part 12: Part 157 (trace only): the A1 measurements, on path A's own stage, in rounds without per-net state
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34, class T35, class T36, class T37> void regionNegotiateOncePart12(T0 &nets, T1 &rs, T2 &trace, T3 &cancel, T4 &g, T5 &rep, T6 &usage, T7 &bestAfter, T8 &popsAtStart, T9 &popsAfter, T10 &reroutesAfter, T11 &members, T12 &prices, T14 &lagH, T15 &lagV, T16 &lp, T17 &region, T18 &best, T19 &dump, T20 &haloH, T21 &haloV, T22 &haloUnit, T23 &incH, T24 &incV, T25 &incStamp, T26 &lastRerouted, T27 &wall, T28 &evCap, T29 &evMargin, T30 &pathA, T31 &batchEntry, T32 &adaptive, T33 &budget, T34 &roundCap, T35 &switched, T36 &spent, T37 &trajBest) {
  for (int r = 0; r < roundCap && spent < budget - 1e-9; ++r) {
    if (regionNegotiateOncePart12Case(nets, rs, trace, cancel, g, rep, usage, bestAfter, popsAtStart, popsAfter, reroutesAfter, members, prices, lagH, lagV, lp, region, best, dump, haloH, haloV, haloUnit, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, pathA, batchEntry, adaptive, budget, switched, spent, trajBest, r)) {
      break;
    }
  }
}

// regionNegotiateOnce, part 13: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void regionNegotiateOncePart13(T0 &nets, T1 &rs, T2 &rep, T3 &stageStart, T4 &popsAtStart, T5 &members, T6 &best, T7 &wall, T8 &savedWall, T9 &evMargin, T10 &switched, T11 &entryRoutes, T12 &trajBest) {
  gWall = savedWall; // Part 150
  rep.wallBuilds = wall.builds;
  rep.wallLowered = wall.lowered;
  for (size_t k = 0; k < members.size(); ++k) {
    nets[members[k]].charges = best[k].first;
    nets[members[k]].segs = best[k].second;
  }
  if (!entryRoutes.empty() && !switched && !rep.cancelled && rep.before - rep.after < rs.batchFallback) {
    for (size_t k = 0; k < members.size(); ++k) { // Part 167: back to the entry routes for the sequential rerun
      nets[members[k]] = std::move(entryRoutes[k]);
    }
    rep.fallbackDue = true;
    rep.fallbackBest = trajBest.empty() ? rep.before : trajBest.back();
  }
  if (!evMargin.empty()) {
    long long sum = 0;
    for (int m : evMargin) {
      sum += m;
    }
    rep.evMeanMargin = double(sum) / evMargin.size();
  }
  rep.pops = gSearchPops - popsAtStart;
  rep.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
}

RegionReport regionNegotiateOnce(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &rs,
                                 bool trace, const std::atomic<bool> *cancel) {
  const RoutingGrid &g = d.grid;
  RegionReport rep;
  auto stageStart = std::chrono::steady_clock::now();
  Usage usage = usageFromCharges(g, nets);
  regionNegotiateOncePart1(g, rep, usage);
  if (!overflowRegion(g, usage, rs.expand, rep.box)) {
    return rep;
  }
  std::vector<long long> bestAfter{rep.after};
  long long popsAtStart = gSearchPops;
  std::vector<long long> popsAfter{gSearchPops};
  std::vector<long long> reroutesAfter{0}; // Part 199: cumulative reroutes, alongside popsAfter
  std::vector<size_t> members;
  regionNegotiateOncePart2(nets, rep, members);
  Prices prices(g);
  CostSettings cs;
  regionNegotiateOncePart3(rs, usage, prices, cs);
  std::vector<int> vredH, vredV;
  regionNegotiateOncePart4(rs, trace, g, rep, usage, prices, vredH, vredV);
  std::vector<double> lagH, lagV;
  regionNegotiateOncePart5(rs, trace, usage, prices, lagH, lagV);
  LayerPlan lp(g);
  SearchRegion region;
  std::vector<std::pair<std::vector<ChargeRecord>, std::vector<Seg>>> best;
  regionNegotiateOncePart6(nets, members, best);
  std::unique_ptr<std::ofstream> dump;
  std::vector<int> haloH, haloV;
  const int haloUnit = 1 + g.minSpacing[0];
  regionNegotiateOncePart7(rs, g, rep, members, dump);
  std::vector<uint32_t> incH, incV;
  uint32_t incStamp = 0;
  regionNegotiateOncePart8(rs, usage, prices, incH, incV);
  std::vector<int> lastRerouted(rs.cooldown > 0 ? members.size() : 0, -1000000);
  WallBound wall;
  regionNegotiateOncePart9(rs, g, wall);
  WallBound *const savedWall = gWall;
  const int evCap = rs.boxCap > 0 ? rs.boxCap : std::numeric_limits<int>::max();
  std::vector<int> evMargin(rs.evidenceStep > 0 ? members.size() : 0, std::min(rs.boxInit, evCap));
  const bool pathA = !rs.dumpTag.empty() && rs.dumpTag[0] == 'A';
  const bool batchEntry = rs.batchMax <= 0 || rep.before <= rs.batchMax; // Part 165
  regionNegotiateOncePart10(rs, trace, rep, pathA, batchEntry);
  const bool adaptive = rs.batch > 0 && rs.batchAdapt > 0 && pathA && batchEntry;
  const int budget = rs.batch > 0 && pathA && batchEntry && rs.batchRounds > 0 // Part 163
                         ? static_cast<int>(std::min<long long>(1000000, 1LL * rs.rounds * rs.batchRounds))
                         : rs.rounds;
  const int roundCap = adaptive ? static_cast<int>(std::min<long long>(1000000, 1LL * budget * rs.batchAdapt))
                                : budget;
  bool switched = false;
  std::vector<RoutedNet> entryRoutes;
  regionNegotiateOncePart11(nets, rs, members, pathA, batchEntry, entryRoutes);
  double spent = 0;                 // Part 161: the budget used, in sequential rounds
  std::vector<long long> trajBest; // Part 161: the best round total so far, per round -- the stage's own
  regionNegotiateOncePart12(nets, rs, trace, cancel, g, rep, usage, bestAfter, popsAtStart, popsAfter, reroutesAfter, members, prices, lagH, lagV, lp, region, best, dump, haloH, haloV, haloUnit, incH, incV, incStamp, lastRerouted, wall, evCap, evMargin, pathA, batchEntry, adaptive, budget, roundCap, switched, spent, trajBest);
  regionNegotiateOncePart13(nets, rs, rep, stageStart, popsAtStart, members, best, wall, savedWall, evMargin, switched, entryRoutes, trajBest);
  return rep;
}

RegionReport regionNegotiate(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &rs,
                             bool trace, const std::atomic<bool> *cancel = nullptr) {
  RegionReport first = regionNegotiateOnce(d, nets, rs, trace, cancel);
  if (!first.fallbackDue) {
    return first;
  }
  if (trace) {
    std::cerr << "region stage: " << first.roundsRun << " batched rounds improved on the entering " << first.before
              << " by less than PD39ROUTE_REGION_BATCH_FALLBACK " << rs.batchFallback << " (best "
              << first.fallbackBest << "); rerunning the stage with sequential rounds from its entry routes\n";
  }
  RegionSettings seq = rs;
  seq.batch = 0;
  RegionReport rep = regionNegotiateOnce(d, nets, seq, trace, cancel);
  rep.fallbackFrom = first.roundsRun;
  rep.fallbackBest = first.fallbackBest;
  rep.fallbackSeconds = first.seconds;
  rep.seconds += first.seconds;
  rep.pops += first.pops;
  rep.threadsMin = first.threadsMin;
  rep.threadsMax = first.threadsMax;
  return rep;
}

// Part 162: the forced-overflow report -- CLAUDE.md's "return to placement" exit, as information. When the final
// 2D routes still overflow, the overflowed edges are grouped into hotspots (tiles within 2 of each other), and
// around each of the largest (PD39ROUTE_FORCED_REPORT_HOTSPOTS, default 8) the cut condition (cut_bound.h, Part
// 91) is checked for every rectangle up to `maxSide` tiles a side inside the hotspot's box (2 tiles around it,
// at most 48 x 48 around its worst tile). Reported per hotspot: where, its overflow, the overflow its cuts
// certify as forced for any router, and its tightest cut (demand of the nets that must cross / boundary
// capacity) -- 100% or more: forced by pins inside (placement must change); 90-100%: pin-bound, nearly forced;
// below: through-traffic, not forced by any cut checked (routing could in principle detour). The certified total
// is a greedy pack of rectangles from all hotspots with disjoint boundaries. With a file path, the crossing nets
// of each hotspot's tightest cut are written there too. Routes are not changed.
struct ForcedHotspot {
  int x0 = 0, y0 = 0, x1 = -1, y1 = -1; // the overflowed tiles' box
  long long excess = 0, edges = 0;
  int wx = 0, wy = 0; // its worst tile
  long long worst = 0;
};

// forcedOverflowReport, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void forcedOverflowReportPart1(T0 &g, T1 &u, T2 &tileExcess, T3 &total, T4 &nEdges) {
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      const size_t e = g.hIndex(x, y, 0);
      if (u.h[e] > u.capH[e]) {
        const long long ex = u.h[e] - u.capH[e];
        total += ex;
        ++nEdges;
        tileExcess[static_cast<size_t>(y) * g.nx + x] += ex;
        tileExcess[static_cast<size_t>(y) * g.nx + x + 1] += ex;
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      const size_t e = g.vIndex(x, y, 0);
      if (u.v[e] > u.capV[e]) {
        const long long ex = u.v[e] - u.capV[e];
        total += ex;
        ++nEdges;
        tileExcess[static_cast<size_t>(y) * g.nx + x] += ex;
        tileExcess[static_cast<size_t>(y + 1) * g.nx + x] += ex;
      }
    }
  }
}

// forcedOverflowReport, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void forcedOverflowReportPart2(T0 &g, T1 &T, T2 &tileExcess, T3 &label, T4 &hs, T5 &queue) {
  for (size_t t0 = 0; t0 < T; ++t0) {
    if (tileExcess[t0] == 0 || label[t0] >= 0) {
      continue;
    }
    ForcedHotspot h;
    h.x0 = h.x1 = static_cast<int>(t0 % g.nx);
    h.y0 = h.y1 = static_cast<int>(t0 / g.nx);
    const int id = static_cast<int>(hs.size());
    queue.assign(1, t0);
    label[t0] = id;
    for (size_t q = 0; q < queue.size(); ++q) {
      const int x = static_cast<int>(queue[q] % g.nx), y = static_cast<int>(queue[q] / g.nx);
      const long long ex = tileExcess[queue[q]];
      h.excess += ex;
      if (ex > h.worst) {
        h.worst = ex;
        h.wx = x;
        h.wy = y;
      }
      h.x0 = std::min(h.x0, x);
      h.x1 = std::max(h.x1, x);
      h.y0 = std::min(h.y0, y);
      h.y1 = std::max(h.y1, y);
      for (int dy = -2; dy <= 2; ++dy) {
        for (int dx = -2; dx <= 2; ++dx) {
          const int nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= g.nx || ny >= g.ny) {
            continue;
          }
          const size_t t = static_cast<size_t>(ny) * g.nx + nx;
          if (tileExcess[t] > 0 && label[t] < 0) {
            label[t] = id;
            queue.push_back(t);
          }
        }
      }
    }
    h.excess /= 2; // each overflowed edge was counted at both of its tiles
    hs.push_back(h);
  }
  std::sort(hs.begin(), hs.end(), [](const ForcedHotspot &a, const ForcedHotspot &b) {
    return a.excess != b.excess ? a.excess > b.excess : (a.y0 != b.y0 ? a.y0 < b.y0 : a.x0 < b.x0);
  });
}

// forcedOverflowReport, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void forcedOverflowReportPart3(T0 &maxSide, T1 &maxHotspots, T2 &total, T3 &nEdges, T4 &hs) {
  std::cerr << "forced-overflow report: 2D overflow " << total << " on " << nEdges << " edges in " << hs.size()
            << " hotspots; the " << std::min<size_t>(hs.size(), static_cast<size_t>(maxHotspots))
            << " largest checked (cuts up to " << maxSide << " tiles a side):\n";
}

// forcedOverflowReport, part 4: the next statements of the test
template <class T0, class T1> void forcedOverflowReportPart4(T0 &path, T1 &f) {
  if (!path.empty()) {
    f = std::fopen(path.c_str(), "w");
    if (!f) {
      fail("PD39ROUTE_FORCED_REPORT: cannot write " + path);
    }
    std::fprintf(f, "# forced-overflow report (pd39route, Part 162): per hotspot, its tightest cut's crossing nets\n");
  }
}

// forcedOverflowReport, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void forcedOverflowReportPart5(T0 &d, T1 &maxSide, T2 &maxHotspots, T3 &g, T4 &hs, T5 &packedAll, T6 &f) {
  for (size_t k = 0; k < hs.size() && k < static_cast<size_t>(maxHotspots); ++k) {
    const ForcedHotspot &h = hs[k];
    int bx0 = std::max(0, h.x0 - 2), by0 = std::max(0, h.y0 - 2);
    int bx1 = std::min(g.nx - 1, h.x1 + 2), by1 = std::min(g.ny - 1, h.y1 + 2);
    if (bx1 - bx0 + 1 > 48) { // at most 48 tiles wide, around the worst tile
      bx0 = std::clamp(h.wx - 24, 0, std::max(0, g.nx - 48));
      bx1 = std::min(g.nx - 1, bx0 + 47);
    }
    if (by1 - by0 + 1 > 48) {
      by0 = std::clamp(h.wy - 24, 0, std::max(0, g.ny - 48));
      by1 = std::min(g.ny - 1, by0 + 47);
    }
    const cut::Result r = cut::analyze(d, bx0, by0, bx1, by1, maxSide);
    for (const cut::Rect &x : r.packedSet) {
      packedAll.push_back(x);
    }
    const cut::Rect *tight = r.tightest.empty() ? nullptr : &r.tightest.front();
    const double ratio = tight ? 100.0 * double(tight->demand) / double(std::max(1LL, tight->capacity)) : 0.0;
    const char *kind = r.packed > 0 ? "forced by pins inside -- placement must change"
                       : ratio >= 90 ? "pin-bound, nearly forced"
                                     : "through-traffic, not forced by any cut checked";
    std::cerr << "  hotspot " << k + 1 << ": x " << h.x0 << "-" << h.x1 << " y " << h.y0 << "-" << h.y1 << ", 2D overflow "
              << h.excess << "; certified forced >= " << r.packed;
    if (tight) {
      std::cerr << "; tightest cut x " << tight->x0 << "-" << tight->x1 << " y " << tight->y0 << "-" << tight->y1
                << ": " << tight->nets << " nets must cross, demand " << tight->demand << " / capacity "
                << tight->capacity << " = " << std::fixed << std::setprecision(1) << ratio << std::defaultfloat
                << std::setprecision(6) << "%";
    }
    std::cerr << " (" << kind << ")\n";
    if (f && tight) { // the nets with a pin inside the tightest cut and a pin outside it
      std::fprintf(f, "hotspot %zu x %d-%d y %d-%d overflow %lld forced %lld cut x %d-%d y %d-%d demand %lld capacity %lld\n",
                   k + 1, h.x0, h.x1, h.y0, h.y1, h.excess, r.packed, tight->x0, tight->x1, tight->y0, tight->y1,
                   tight->demand, tight->capacity);
      for (const Net &n : d.nets) {
        if (n.pins.size() > 1000 || n.pins.size() < 2) {
          continue;
        }
        bool in = false, out = false;
        for (const Pin &p : n.pins) {
          const bool inside = p.x >= tight->x0 && p.x <= tight->x1 && p.y >= tight->y0 && p.y <= tight->y1;
          in = in || inside;
          out = out || !inside;
        }
        if (in && out) {
          std::fprintf(f, "  %s\n", n.name.c_str());
        }
      }
    }
  }
}

// forcedOverflowReport, part 6: the certified total: rectangles from every hotspot, greedily, boundaries disjoint
template <class T0, class T1, class T2> void forcedOverflowReportPart6(T0 &path, T1 &packedAll, T2 &f) {
  if (f && std::fclose(f) != 0) {
    fail("PD39ROUTE_FORCED_REPORT: write failed: " + path);
  }
  // the certified total: rectangles from every hotspot, greedily, boundaries disjoint
  std::sort(packedAll.begin(), packedAll.end(), [](const cut::Rect &a, const cut::Rect &b) { return a.bound > b.bound; });
}

// forcedOverflowReport, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void forcedOverflowReportPart7(T0 &path, T1 &g, T2 &total, T3 &t0, T4 &packedAll, T5 &usedH, T6 &usedV, T7 &certified) {
  for (const cut::Rect &r : packedAll) {
    bool clash = false;
    cut::forBoundary(g, r, [&](bool hz, int x, int y) { clash = clash || (hz ? usedH : usedV)[static_cast<size_t>(y) * g.nx + x]; });
    if (clash) {
      continue;
    }
    cut::forBoundary(g, r, [&](bool hz, int x, int y) { (hz ? usedH : usedV)[static_cast<size_t>(y) * g.nx + x] = 1; });
    certified += r.bound;
  }
  std::cerr << "forced-overflow report: at least " << certified << " of the 2D overflow " << total
            << " is forced for any router (cuts checked); "
            << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s"
            << (path.empty() ? "" : "; crossing nets written to " + path) << "\n";
}

bool forcedOverflowReport(const Design &d, const std::vector<RoutedNet> &nets, int maxSide, int maxHotspots,
                          const std::string &path) {
  const RoutingGrid &g = d.grid;
  Usage u = usageFromCharges(g, nets);
  const size_t T = static_cast<size_t>(g.nx) * g.ny;
  std::vector<long long> tileExcess(T, 0);
  long long total = 0, nEdges = 0;
  forcedOverflowReportPart1(g, u, tileExcess, total, nEdges);
  if (total == 0) {
    return false;
  }
  std::vector<int> label(T, -1);
  std::vector<ForcedHotspot> hs;
  std::vector<size_t> queue;
  forcedOverflowReportPart2(g, T, tileExcess, label, hs, queue);
  const auto t0 = std::chrono::steady_clock::now();
  forcedOverflowReportPart3(maxSide, maxHotspots, total, nEdges, hs);
  std::vector<cut::Rect> packedAll;
  std::FILE *f = nullptr;
  forcedOverflowReportPart4(path, f);
  forcedOverflowReportPart5(d, maxSide, maxHotspots, g, hs, packedAll, f);
  forcedOverflowReportPart6(path, packedAll, f);
  std::vector<char> usedH(T, 0), usedV(T, 0);
  long long certified = 0;
  forcedOverflowReportPart7(path, g, total, t0, packedAll, usedH, usedV, certified);
  return true;
}

// pd38route (test hook, Part 122): when non-null, the slow tier appends one
// record per round -- its overflow, reroute counts and a hash of every net's
// route at the round's end -- so a test can compare the slow tier's own
// trajectory across thread counts and batch settings, whichever state the
// run finally keeps. Null in every real run: no cost, no effect on routes.
struct SlowRoundRecord {
  long long overflow = 0;
  int accepted = 0, rejected = 0;
  uint64_t routeHash = 0;
  bool operator==(const SlowRoundRecord &o) const {
    return overflow == o.overflow && accepted == o.accepted && rejected == o.rejected && routeHash == o.routeHash;
  }
  bool operator!=(const SlowRoundRecord &o) const { return !(*this == o); }
};
std::vector<SlowRoundRecord> *gSlowHistory = nullptr;

// FNV-1a over every net's segments, in net order.
template <class Nets> uint64_t routeHashOf(const Nets &nets) {
  uint64_t h = 1469598103934665603ULL;
  auto mix = [&](long long v) {
    for (int k = 0; k < 8; ++k) {
      h ^= static_cast<uint64_t>(v >> (8 * k)) & 0xffu;
      h *= 1099511628211ULL;
    }
  };
  for (const auto &rn : nets) {
    mix(static_cast<long long>(rn.segs.size()));
    for (const auto &sg : rn.segs) {
      mix(sg.x1);
      mix(sg.y1);
      mix(sg.l1);
      mix(sg.x2);
      mix(sg.y2);
      mix(sg.l2);
    }
  }
  return h;
}

struct RunReport {
  int slowReclaims = 0; // pd18route: reclaim passes run inside the slow tier
  std::vector<RoutedNet> nets;
  long long bestOverflow = std::numeric_limits<long long>::max();
  int bestRound = -1;
  int roundsRun = 0;
  int escalatedCount = 0;
  bool convergedToZero = false;
  bool stalled = false;
  bool slowPlateaued = false; // Part 148: stopped by PD39ROUTE_SLOW_PLATEAU
  int slowCutRound = -1;      // Part 173: the round PD39ROUTE_SLOW_CUT started after (-1: it did not)
  int slowOverRound = -1;     // Part 186: the first slow round PD39ROUTE_SLOW_OVER priced (-1: none)
};

// nproute's post-convergence cleanup pass, unmodified: one supervised sweep
// per net under a far more relaxed threshold than normal routing uses,
// reverting on the spot (checked locally via overflowOverUnion, not by
// rescanning the whole grid) if a net's change made things worse. Runs
// before phase B's escalation decision -- a net only gets marked overflowed
// for escalation once the fast tier's best effort, cleanup included, still
// couldn't legalize it.
void relaxedCleanup(const RoutingGrid &g, Prices &prices, Usage &usage, const LayerPlan &lp,
                     double epsilon, RunReport &rep) {
  double relaxedThreshold = [] {
    const char *t = settings::get("VROUTE_CLEANUP_THRESHOLD");
    return t ? settings::realValue("VROUTE_CLEANUP_THRESHOLD", t) : 0.5;
  }();
  int passes = [] {
    const char *p = settings::get("VROUTE_CLEANUP_PASSES");
    return p ? settings::intValue("VROUTE_CLEANUP_PASSES", p) : 30;
  }();
  bool trace = settings::get("VROUTE_TRACE") != nullptr;
  long long before = rep.bestOverflow;

  for (int pass = 0; pass < passes; ++pass) {
    for (RoutedNet &rn : rep.nets) {
      if (rn.giant) {
        continue;
      }
      std::vector<ChargeRecord> oldCharges = rn.charges;
      std::vector<Seg> oldSegs = rn.segs;
      long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);

      routeNetFast(g, prices, usage, lp, epsilon, relaxedThreshold, rn);

      long long localAfter = overflowOverUnion(g, usage, oldCharges, rn.charges);
      if (localAfter > localBefore) {
        for (const ChargeRecord &c : rn.charges) {
          undoCharge(g, usage, c);
        }
        rn.charges = oldCharges;
        rn.segs = oldSegs;
        for (const ChargeRecord &c : rn.charges) {
          if (c.horizontal) {
            for (int x = c.a; x < c.b; ++x) {
              usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
            }
          } else {
            for (int y = c.a; y < c.b; ++y) {
              usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
            }
          }
        }
      }
    }
  }

  rep.bestOverflow = totalOverflow(g, usage);
  if (trace) {
    std::cerr << "cleanup pass: overflow " << before << " -> " << rep.bestOverflow << "\n";
  }
}

constexpr int kFastPatience = 20;
constexpr int kSlowPatience = 5;

// ---------------------------------------------------------------------------
// pd11route's own mechanism: the batched pattern-routing stage (roadmap step
// 1; GPU_BACKEND_PLAN.md phase A). Replaces phase A's 60 whole-net L/Z fast
// rounds and the cleanup pass when PD11ROUTE_PATTERN=1.
//
// Each non-giant net's topology edges (rn.mst over rn.pts) are its 2-pin
// pieces. A round routes a set of pieces in color batches: pieces whose
// bounding boxes are disjoint on a coarse grid (PD11ROUTE_PATTERN_CELL
// tiles per cell, default 8) share a batch and are solved together against
// one frozen, fixed-point cost snapshot -- so no two pieces of a batch can
// see each other's stale prices on a shared edge, and each batch is exactly
// one IPatternBackend::solve call (CPU reference here; Metal/CUDA when built
// with GR_PATTERN_SELECT). Per batch: take its pieces off the grid, snapshot
// the present-demand edge costs (quantizeCost of wireCost, at the typical
// per-net amount width 1 + spacing), solve, commit the chosen shapes. Round
// 0 routes every piece; later rounds reroute only pieces crossing an
// overflowed edge, with present-demand history advancing each round (as
// pd2route's rounds do). At the end each net's wiring is the union of its
// pieces' tile edges.
// ---------------------------------------------------------------------------

// pd15route: wire vs pin-tile MST over the non-giant nets (the detour
// trace). Wire counts the tile edges of a net's charge records.
struct DetourStats {
  long long wire = 0, mst = 0;
  long long excessHigh = 0; // excess carried by nets with wire > 1.5 * MST
  long long netsHigh = 0, nets = 0;
};

long long pinTileMst(const std::vector<Point> &pts) {
  std::vector<Point> p;
  for (const Point &q : pts) {
    if (std::none_of(p.begin(), p.end(), [&](const Point &r) { return r.x == q.x && r.y == q.y; })) {
      p.push_back(q);
    }
  }
  size_t k = p.size();
  if (k < 2) {
    return 0;
  }
  std::vector<long long> best(k, std::numeric_limits<long long>::max());
  std::vector<char> in(k, 0);
  best[0] = 0;
  long long total = 0;
  for (size_t it = 0; it < k; ++it) {
    size_t u = k;
    for (size_t i = 0; i < k; ++i) {
      if (!in[i] && (u == k || best[i] < best[u])) {
        u = i;
      }
    }
    in[u] = 1;
    total += best[u];
    for (size_t i = 0; i < k; ++i) {
      if (!in[i]) {
        best[i] = std::min(best[i], static_cast<long long>(std::abs(p[i].x - p[u].x) + std::abs(p[i].y - p[u].y)));
      }
    }
  }
  return total;
}

DetourStats detourStats(const std::vector<RoutedNet> &nets) {
  DetourStats st;
  for (const RoutedNet &rn : nets) {
    if (rn.giant || rn.pts.size() < 2) {
      continue;
    }
    long long w = 0;
    for (const ChargeRecord &c : rn.charges) {
      w += c.b - c.a;
    }
    long long m = pinTileMst(rn.pts);
    ++st.nets;
    st.wire += w;
    st.mst += m;
    if (2 * w > 3 * m) {
      ++st.netsHigh;
      st.excessHigh += w - m;
    }
  }
  return st;
}

bool detourTraceOn() {
  const char *v = settings::get("PD15ROUTE_DETOUR_TRACE");
  return v && std::string(v) == "1";
}

// pd35route (memory): PD35ROUTE_MEMTRACE=1 prints the process's memory
// footprint (the figure /usr/bin/time reports as "peak memory footprint",
// read live) and the heap bytes held by the routed nets at each stage
// boundary. Diagnostic only; no routing decision reads it.
bool memTraceOn() {
  static const bool on = [] {
    const char *v = settings::get("PD35ROUTE_MEMTRACE");
    return v && std::string(v) == "1";
  }();
  return on;
}
long long footprintBytes() {
#ifdef __APPLE__
  task_vm_info_data_t info;
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
    return static_cast<long long>(info.phys_footprint);
  }
#endif
  return -1;
}
// pd35route (memory, Part 113): hands memory just freed back to the OS.
// macOS's allocator otherwise keeps freed pages, still counted in the
// footprint -- after the fallback freed one 15 GB state and read another,
// mempool_cluster_ranking's footprint went 23.5 -> 30.7 GB. No routing
// decision depends on it.
void releaseFreedMemory() {
#ifdef __APPLE__
  malloc_zone_pressure_relief(nullptr, 0);
#endif
}

long long netsBytes(const std::vector<RoutedNet> &nets) {
  long long b = static_cast<long long>(nets.capacity() * sizeof(RoutedNet));
  for (const RoutedNet &rn : nets) {
    b += static_cast<long long>(rn.pts.capacity() * sizeof(Point) + rn.mst.capacity() * sizeof(std::pair<int, int>) +
                                rn.segs.capacity() * sizeof(Seg) + rn.charges.capacity() * sizeof(ChargeRecord));
  }
  return b;
}
void memTrace(const char *stage, const std::vector<RoutedNet> *nets = nullptr) {
  if (!memTraceOn()) {
    return;
  }
  std::cerr << "mem after " << stage << ": footprint " << footprintBytes() / (1 << 20) << " MB";
  if (nets) {
    std::cerr << ", routed nets " << netsBytes(*nets) / (1 << 20) << " MB (" << nets->size() << ")";
  }
  std::cerr << "\n";
}

// pd36route: the stage report (HISTORY_COST_SWEEP.md Part 115). Every run
// records, at each stage boundary, the stage's wall time, the footprint,
// its objective -- 2D overflow for the 2D stages, the router's own score
// (ISPD 2024) or real wire overflow (2008) for the 3D ones -- the wire and
// via totals of the nets' segments, and a line of work counts; main prints
// the table at the end. Measuring is excluded from the stage times.
// Diagnostics only: nothing routes differently.
struct StageRow {
  std::string name;
  double secs = 0;
  long long footprintMB = -1;
  long long overflow2D = -1;
  long long wire = -1, vias = -1;
  double objective = std::numeric_limits<double>::quiet_NaN();
  std::string work;
};
struct StageLog {
  bool on = false;
  std::string objectiveName = "score";
  std::chrono::steady_clock::time_point last;
  std::vector<StageRow> rows;
  void begin(const std::string &objName) {
    on = true;
    objectiveName = objName;
    rows.clear();
    last = std::chrono::steady_clock::now();
    grprof::stageBegin(); // Part 126: Instruments marker (GR_SIGNPOSTS=1)
  }
  void mark(const std::string &name, const std::vector<RoutedNet> *nets, long long overflow2D = -1,
            double objective = std::numeric_limits<double>::quiet_NaN(), const std::string &work = "") {
    if (!on) {
      return;
    }
    grprof::stageEnd(name.c_str()); // Part 126
    auto now = std::chrono::steady_clock::now();
    StageRow r;
    r.name = name;
    r.secs = std::chrono::duration<double>(now - last).count();
    r.footprintMB = footprintBytes() / (1 << 20);
    r.overflow2D = overflow2D;
    r.objective = objective;
    r.work = work;
    if (nets) {
      r.wire = 0;
      r.vias = 0;
      for (const RoutedNet &rn : *nets) {
        for (const Seg &sg : rn.segs) {
          if (sg.l1 != sg.l2) {
            r.vias += std::abs(sg.l2 - sg.l1);
          } else {
            r.wire += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
          }
        }
      }
    }
    rows.push_back(r);
    last = std::chrono::steady_clock::now();
    grprof::stageBegin(); // Part 126: the next stage's interval
  }
  void print(std::ostream &out) const {
    if (!on || rows.empty()) {
      return;
    }
    double total = 0;
    for (const StageRow &r : rows) {
      total += r.secs;
    }
    out << "stage report: stage | wall s | share | footprint MB | 2D overflow | wire | vias | " << objectiveName
        << " | change | work\n";
    double prev = std::numeric_limits<double>::quiet_NaN();
    char buf[512];
    for (const StageRow &r : rows) {
      std::string ov = r.overflow2D >= 0 ? std::to_string(r.overflow2D) : "-";
      std::string wi = r.wire >= 0 ? std::to_string(r.wire) : "-";
      std::string vi = r.vias >= 0 ? std::to_string(r.vias) : "-";
      std::string ob = "-", ch = "-";
      if (!std::isnan(r.objective)) {
        std::snprintf(buf, sizeof buf, "%.0f", r.objective);
        ob = buf;
        if (!std::isnan(prev)) {
          std::snprintf(buf, sizeof buf, "%+.0f (%+.3f%%)", r.objective - prev,
                        prev != 0 ? 100.0 * (r.objective - prev) / prev : 0.0);
          ch = buf;
        }
        prev = r.objective;
      }
      std::snprintf(buf, sizeof buf, "stage report: %s | %.1f | %.1f%% | %lld | %s | %s | %s | %s | %s | %s\n",
                    r.name.c_str(), r.secs, total > 0 ? 100.0 * r.secs / total : 0.0, r.footprintMB, ov.c_str(),
                    wi.c_str(), vi.c_str(), ob.c_str(), ch.c_str(), r.work.c_str());
      out << buf;
    }
    std::snprintf(buf, sizeof buf, "stage report: total | %.1f s\n", total);
    out << buf;
  }
};
StageLog gStages;

void detourTrace(const char *stage, const std::vector<RoutedNet> &nets) {
  memTrace(stage, &nets);
  if (!detourTraceOn()) {
    return;
  }
  DetourStats st = detourStats(nets);
  std::cerr << "detour after " << stage << ": wire " << st.wire << ", pin MST " << st.mst << ", excess "
            << (st.wire - st.mst) << " (" << (st.mst ? 100.0 * (st.wire - st.mst) / st.mst : 0.0) << "%); nets > 1.5x MST "
            << st.netsHigh << " of " << st.nets << " carry " << st.excessHigh << "\n";
}

// ---------------------------------------------------------------------------
// pd16route's own mechanism: the detour reclaim pass (see the header).
// ---------------------------------------------------------------------------

struct ReclaimSettings {
  bool enabled = false;   // PD16ROUTE_RECLAIM
  double ratio = 1.5;     // PD16ROUTE_RECLAIM_RATIO: wire > ratio * pin MST
  int minExcess = 4;      // PD16ROUTE_RECLAIM_MIN_EXCESS: and wire - MST >= this
  double mu = 8.0;        // PD16ROUTE_RECLAIM_MU: keep iff saved wire > mu * added overflow
  int margin = 16;        // PD16ROUTE_RECLAIM_MARGIN: MSMV box margin
  int passes = 1;         // PD16ROUTE_RECLAIM_PASSES
  int avoid = -1;         // pd17route: PD17ROUTE_RECLAIM_AVOID (-1 = off)
};

// pd18route: the slow tier's reclaim (set once in main()).
struct SlowReclaim {
  bool atStop = false; // PD18ROUTE_RECLAIM_AT_STOP
  int every = 0;       // PD18ROUTE_RECLAIM_EVERY
  ReclaimSettings settings;
};
SlowReclaim gSlowReclaim;

// Part 148: the slow tier's plateau stop (PD39ROUTE_SLOW_PLATEAU=window,gain%,floor; window 0 = off): stop
// once the best overflow has fallen by less than gain% (at least 1 unit) over the last `window` slow rounds
// while it is still >= floor (plateauReached, as the region and refinement stages use). The slow tier returns
// its best round either way, so where the best would not have moved again the routes are the same; where it
// would have (Part 148: newblue3, bigblue3 0.95), the stop trades some of that for time -- a speed setting.
struct SlowPlateau {
  int window = 0;
  double gain = 0;
  long long floor = 0;
};
SlowPlateau gSlowPlateau;

// Part 173: the slow tier's capacity cut (PD39ROUTE_SLOW_CUT=tracks,radius,below,every,full; tracks 0 = off). The
// region stage's virtual capacity, moved up to the slow tier, whose late rounds are flat (bigblue4: 440 from round
// 80 to round 135 of 150). Once a round ends at real 2D overflow <= below, every 2D edge within `radius` tiles of
// the real overflow loses `tracks` tracks (virtualCap's floor applies); every > 0 rebuilds that zone around the
// overflow of that round every `every` rounds, 0 keeps the first zone.
//   full 0: the cost only, as in the region stage. Only nets already overflowed move, so only they see it.
//   full 1: Usage's own capacities, so a full-but-legal edge in the zone counts as overflowed everywhere the slow
//     tier asks: its nets are ripped up (netOverflowed), its pieces rerouted, and its history grows.
// Overflow is always judged against real capacity: the best round, the stop checks and the routes returned.
struct SlowCutSettings {
  int tracks = 0;
  int radius = 5;
  long long below = 0;
  int every = 0;
  bool full = false;
};
SlowCutSettings gSlowCut;

// Part 186 (BEST_RESULTS_PLAN.md B1): the over-capacity cost (Part 179, overClampDemand) in the slow tier
// (PD39ROUTE_SLOW_OVER=slack[,below]). The region stage alone took newblue3 41778 -> 33702 with it, but the slow
// tier before it still priced over-full edges with cong^5's full gradient, and that is where newblue3's overflow
// takes its shape. With slack >= 0 the slow tier's searches read demand capped at capacity + floor(slack x
// capacity), from the first slow round that starts at or below `below` units of real 2D overflow (omitted: from
// round 0) to the end of the tier. Only the cost changes: escalation, the best round and every stop are judged on
// real demand, and the later stages build their own prices (the region stage's own over= is separate).
struct SlowOverSettings {
  double slack = -1; // < 0: off
  long long below = LLONG_MAX;
};
SlowOverSettings gSlowOver;

class SlowCut {
public:
  bool on() const { return on_; }
  int startRound() const { return start_; }
  long long edges() const { return edges_; }
  // The round boundary: start the cut, or rebuild its zone, as the settings say. `overflow` is the real 2D overflow.
  void step(const RoutingGrid &g, Usage &u, Prices &pr, int round, long long overflow, bool trace) {
    if (gSlowCut.tracks <= 0) {
      return;
    }
    if (on_ ? (gSlowCut.every <= 0 || (round - start_) % gSlowCut.every != 0) : overflow > gSlowCut.below) {
      return;
    }
    if (!on_) {
      on_ = true;
      start_ = round;
      realH_ = u.capH;
      realV_ = u.capV;
      if (!gSlowCut.full) {
        pr.vredH = &redH_;
        pr.vredV = &redV_;
      }
    }
    u.capH = realH_;
    u.capV = realV_;
    const int reduction = gSlowCut.tracks * (1 + g.minSpacing[0]);
    edges_ = virtualCapZone(g, u, reduction, gSlowCut.radius, redH_, redV_);
    reapply(u);
    if (trace) {
      std::cerr << "slow tier capacity cut: after round " << round << ", real 2D overflow " << overflow << ", "
                << edges_ << " edges within " << gSlowCut.radius << " tiles of it " << reduction
                << " capacity units lower (" << gSlowCut.tracks << " tracks, "
                << (gSlowCut.full ? "full" : "price only") << ")\n";
    }
  }
  // The cut on a Usage rebuilt from the charges (real capacities).
  void reapply(Usage &u) const {
    if (!on_ || !gSlowCut.full) {
      return;
    }
    for (size_t i = 0; i < u.capH.size(); ++i) {
      u.capH[i] = virtualCap(realH_[i], redH_[i]);
    }
    for (size_t i = 0; i < u.capV.size(); ++i) {
      u.capV[i] = virtualCap(realV_[i], redV_[i]);
    }
  }
  long long realOverflow(const RoutingGrid &g, const Usage &u) const {
    if (!on_ || !gSlowCut.full) {
      return totalOverflow(g, u);
    }
    long long total = 0;
    for (size_t i = 0; i < u.h.size(); ++i) {
      total += std::max(0, u.h[i] - realH_[i]);
    }
    for (size_t i = 0; i < u.v.size(); ++i) {
      total += std::max(0, u.v[i] - realV_[i]);
    }
    return total;
  }

private:
  bool on_ = false;
  int start_ = -1;
  long long edges_ = 0;
  std::vector<int> realH_, realV_, redH_, redV_;
};

struct ReclaimReport {
  long long candidates = 0, kept = 0;
  long long avoided = 0; // pd17route: nets over the ratio skipped for being near overflow
  long long wireBefore = 0, wireAfter = 0, overflowBefore = 0, overflowAfter = 0;
  double seconds = 0;
};

long long netWire(const RoutedNet &rn) {
  long long w = 0;
  for (const ChargeRecord &c : rn.charges) {
    w += c.b - c.a;
  }
  return w;
}

// reclaimDetours, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimDetoursPart1(T0 &nets, T1 &g, T2 &rep, T3 &usage) {
  rep.overflowBefore = totalOverflow(g, usage);
  for (const RoutedNet &rn : nets) {
    if (!rn.giant && rn.pts.size() >= 2) {
      rep.wireBefore += netWire(rn);
    }
  }
}

// reclaimDetours, part 2: the next statements of the test
template <class T0, class T1, class T2> void reclaimDetoursPart2(T0 &usage, T1 &prices, T2 &cs) {
  cs.model = CostModel::kPresentDemand;
  configureCostModel(prices, usage, cs);
}

// reclaimDetours, part 3: the next statements of the test
template <class T0, class T1> void reclaimDetoursPart3(T0 &nets, T1 &mst) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant && nets[i].pts.size() >= 2) {
      mst[i] = pinTileMst(nets[i].pts);
    }
  }
}

// reclaimDetours, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimDetoursPart4(T0 &rs, T1 &g, T2 &usage, T3 &nearOverflow) {
  if (rs.avoid >= 0) {
    nearOverflow.assign(static_cast<size_t>(g.nx) * g.ny, 0);
    auto markAround = [&](int x0, int y0, int x1, int y1) {
      for (int y = std::max(0, y0 - rs.avoid); y <= std::min(g.ny - 1, y1 + rs.avoid); ++y) {
        for (int x = std::max(0, x0 - rs.avoid); x <= std::min(g.nx - 1, x1 + rs.avoid); ++x) {
          nearOverflow[static_cast<size_t>(y) * g.nx + x] = 1;
        }
      }
    };
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x + 1 < g.nx; ++x) {
        size_t i = g.hIndex(x, y, 0);
        if (usage.h[i] > usage.capH[i]) {
          markAround(x, y, x + 1, y);
        }
      }
    }
    for (int y = 0; y + 1 < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        size_t i = g.vIndex(x, y, 0);
        if (usage.v[i] > usage.capV[i]) {
          markAround(x, y, x, y + 1);
        }
      }
    }
  }
}

// reclaimDetoursLambdaNearAnyOverflow: the body of the helper nearAnyOverflow of reclaimDetours.
template <class T0, class T1> auto reclaimDetoursLambdaNearAnyOverflow(T0 &g, T1 &nearOverflow, const RoutedNet &rn) {
  if (nearOverflow.empty()) {
    return false;
  }
  for (const ChargeRecord &c : rn.charges) {
    for (int k = c.a; k <= c.b; ++k) {
      int x = c.horizontal ? k : c.cross, y = c.horizontal ? c.cross : k;
      if (nearOverflow[static_cast<size_t>(y) * g.nx + x]) {
        return true;
      }
    }
  }
  return false;
}

// reclaimDetours, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void reclaimDetoursPart5(T0 &nets, T1 &rs, T2 &g, T3 &rep, T4 &usage, T5 &prices, T6 &lp, T7 &region, T8 &mst, T9 &nearAnyOverflow) {
  for (int pass = 0; pass < rs.passes; ++pass) {
    std::vector<std::pair<long long, size_t>> cand; // (excess, net)
    for (size_t i = 0; i < nets.size(); ++i) {
      const RoutedNet &rn = nets[i];
      if (rn.giant || rn.pts.size() < 2) {
        continue;
      }
      long long w = netWire(rn);
      if (static_cast<double>(w) > rs.ratio * static_cast<double>(mst[i]) && w - mst[i] >= rs.minExcess) {
        if (nearAnyOverflow(rn)) {
          ++rep.avoided;
          continue;
        }
        cand.push_back({w - mst[i], i});
      }
    }
    std::sort(cand.begin(), cand.end(), [](const auto &a, const auto &b) {
      return a.first != b.first ? a.first > b.first : a.second < b.second;
    });
    rep.candidates += static_cast<long long>(cand.size());
    for (const auto &[excess, i] : cand) {
      (void)excess;
      RoutedNet &rn = nets[i];
      std::vector<ChargeRecord> oldCharges = rn.charges;
      std::vector<Seg> oldSegs = rn.segs;
      long long wireBefore = netWire(rn);
      long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
      int oldMargin = rn.boxMargin;
      rn.boxMargin = rs.margin;
      routeNetSlowMSMV(g, prices, usage, lp, region, 0.0, rn);
      rn.boxMargin = oldMargin;
      long long saved = wireBefore - netWire(rn);
      long long added = overflowOverUnion(g, usage, oldCharges, rn.charges) - localBefore;
      if (static_cast<double>(saved) > rs.mu * static_cast<double>(std::max(0LL, added)) && saved > 0) {
        ++rep.kept;
        continue;
      }
      for (const ChargeRecord &c : rn.charges) {
        undoCharge(g, usage, c);
      }
      rn.charges = oldCharges;
      rn.segs = oldSegs;
      for (const ChargeRecord &c : rn.charges) {
        if (c.horizontal) {
          for (int x = c.a; x < c.b; ++x) {
            usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
          }
        } else {
          for (int y = c.a; y < c.b; ++y) {
            usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
          }
        }
      }
    }
  }
}

// reclaimDetours, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void reclaimDetoursPart6(T0 &nets, T1 &g, T2 &rep, T3 &stageStart, T4 &usage) {
  rep.overflowAfter = totalOverflow(g, usage);
  for (const RoutedNet &rn : nets) {
    if (!rn.giant && rn.pts.size() >= 2) {
      rep.wireAfter += netWire(rn);
    }
  }
  rep.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - stageStart).count();
}

ReclaimReport reclaimDetours(const Design &d, std::vector<RoutedNet> &nets, const ReclaimSettings &rs) {
  const RoutingGrid &g = d.grid;
  ReclaimReport rep;
  auto stageStart = std::chrono::steady_clock::now();
  Usage usage = usageFromCharges(g, nets);
  reclaimDetoursPart1(nets, g, rep, usage);
  Prices prices(g);
  CostSettings cs;
  reclaimDetoursPart2(usage, prices, cs);
  LayerPlan lp(g);
  SearchRegion region;
  std::vector<long long> mst(nets.size(), 0);
  reclaimDetoursPart3(nets, mst);
  std::vector<char> nearOverflow;
  reclaimDetoursPart4(rs, g, usage, nearOverflow);
  auto nearAnyOverflow = [&](const RoutedNet &rn) { return reclaimDetoursLambdaNearAnyOverflow(g, nearOverflow, rn); };
  reclaimDetoursPart5(nets, rs, g, rep, usage, prices, lp, region, mst, nearAnyOverflow);
  reclaimDetoursPart6(nets, g, rep, stageStart, usage);
  return rep;
}

// PD16ROUTE_RECLAIM (0/1), _RATIO (> 1), _MIN_EXCESS (>= 0), _MU (>= 0),
// _MARGIN (>= 1), _PASSES (>= 1). Unset leaves a value as it is.
bool parseReclaimSettings(const char *on, const char *ratio, const char *minExcess, const char *mu, const char *margin,
                          const char *passes, ReclaimSettings &out, std::string &err) {
  ReclaimSettings r = out;
  if (on) {
    std::string v(on);
    if (v != "0" && v != "1") {
      err = "PD16ROUTE_RECLAIM must be 0 or 1 (got '" + v + "')";
      return false;
    }
    r.enabled = v == "1";
  }
  auto num = [&](const char *v, const char *name, double lo, bool strict, double &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    double x = std::strtod(v, &end);
    if (end == v || *end != '\0' || !std::isfinite(x) || (strict ? !(x > lo) : !(x >= lo))) {
      err = std::string(name) + " must be a number " + (strict ? "> " : ">= ") + std::to_string(lo) + " (got '" + v +
            "')";
      return false;
    }
    dst = x;
    return true;
  };
  double rat = r.ratio, mx = r.minExcess, m = r.mu, mg = r.margin, ps = r.passes;
  if (!num(ratio, "PD16ROUTE_RECLAIM_RATIO", 1.0, true, rat) ||
      !num(minExcess, "PD16ROUTE_RECLAIM_MIN_EXCESS", 0.0, false, mx) ||
      !num(mu, "PD16ROUTE_RECLAIM_MU", 0.0, false, m) || !num(margin, "PD16ROUTE_RECLAIM_MARGIN", 1.0, false, mg) ||
      !num(passes, "PD16ROUTE_RECLAIM_PASSES", 1.0, false, ps)) {
    return false;
  }
  r.ratio = rat;
  r.minExcess = static_cast<int>(mx);
  r.mu = m;
  r.margin = static_cast<int>(mg);
  r.passes = static_cast<int>(ps);
  out = r;
  return true;
}

// pd17route: PD17ROUTE_RECLAIM_AVOID, an integer >= -1 (-1 = off).
bool parseReclaimAvoid(const char *v, ReclaimSettings &out, std::string &err) {
  if (!v) {
    return true;
  }
  char *end = nullptr;
  long x = std::strtol(v, &end, 10);
  if (end == v || *end != '\0' || x < -1 || x > 100000) {
    err = std::string("PD17ROUTE_RECLAIM_AVOID must be an integer >= -1 (got '") + v + "')";
    return false;
  }
  out.avoid = static_cast<int>(x);
  return true;
}

// pd18route: PD18ROUTE_RECLAIM_AT_STOP (0/1) and PD18ROUTE_RECLAIM_EVERY
// (integer >= 0, 0 = off). Unset leaves a value as it is.
bool parseSlowReclaim(const char *atStop, const char *every, SlowReclaim &out, std::string &err) {
  if (atStop) {
    std::string v(atStop);
    if (v != "0" && v != "1") {
      err = "PD18ROUTE_RECLAIM_AT_STOP must be 0 or 1 (got '" + v + "')";
      return false;
    }
    out.atStop = v == "1";
  }
  if (every) {
    char *end = nullptr;
    long x = std::strtol(every, &end, 10);
    if (end == every || *end != '\0' || x < 0 || x > 1000000) {
      err = std::string("PD18ROUTE_RECLAIM_EVERY must be an integer >= 0 (got '") + every + "')";
      return false;
    }
    out.every = static_cast<int>(x);
  }
  return true;
}

// pd19route: B (the reclaim path) is kept only if it is no worse on
// overflow and, when tied, shorter.
bool fallbackPrefersB(long long overflowA, long long wireA, long long overflowB, long long wireB) {
  return overflowB < overflowA || (overflowB == overflowA && wireB < wireA);
}

long long totalWire2D(const std::vector<RoutedNet> &nets) {
  long long w = 0;
  for (const RoutedNet &rn : nets) {
    w += netWire(rn);
  }
  return w;
}

// pd39route (Part 135): the late-stage portfolio (PD39ROUTE_PORTFOLIO). A 2008 run keeps ~1-2 of 14
// cores busy in its region stage, so path A (region stage + refinement) runs as several variants at once,
// each on its own thread and its own copy of the routes, and the best is kept: least overflow, then least
// 2D wire, then the earliest listed (variant 0 is the run's own settings) -- deterministic whatever the
// threads' timing. A variant is a comma-separated list of key=value overrides of the region settings:
// vcap (tracks), vcapr (radius), boxinit, boxgrow, boxcap, rounds, expand, lagr (the Lagrangian step), over
// (Part 179: the over-capacity cost's slack); variants are separated by ';'.
bool applyRegionVariant(const std::string &spec, RegionSettings &rs, std::string &err) {
  std::stringstream ss(spec);
  std::string kv;
  while (std::getline(ss, kv, ',')) {
    if (kv.empty()) {
      continue;
    }
    const size_t eq = kv.find('=');
    if (eq == std::string::npos) {
      err = "portfolio variant '" + spec + "': expected key=value, got '" + kv + "'";
      return false;
    }
    const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
    char *end = nullptr;
    const double x = std::strtod(v.c_str(), &end);
    if (v.empty() || *end != '\0' || !std::isfinite(x) || x < 0) {
      err = "portfolio variant '" + spec + "': " + k + " needs a number >= 0 (got '" + v + "')";
      return false;
    }
    auto asInt = [&](int &dst, int lo, int hi) {
      if (x != std::floor(x) || x < lo || x > hi) {
        err = "portfolio variant '" + spec + "': " + k + " must be an integer " + std::to_string(lo) + "-" +
              std::to_string(hi);
        return false;
      }
      dst = static_cast<int>(x);
      return true;
    };
    bool ok = true;
    if (k == "vcap") {
      ok = asInt(rs.vcapTracks, 0, 1000);
    } else if (k == "vcapr") {
      ok = asInt(rs.vcapRadius, 0, 1000);
    } else if (k == "boxinit") {
      ok = asInt(rs.boxInit, 1, 100000);
    } else if (k == "boxgrow") {
      ok = asInt(rs.boxGrow, 0, 100000);
    } else if (k == "boxcap") {
      ok = asInt(rs.boxCap, 0, 100000);
    } else if (k == "rounds") {
      ok = asInt(rs.rounds, 1, 1000000);
    } else if (k == "evidence") { // Part 138
      ok = asInt(rs.evidenceStep, 0, 100000);
    } else if (k == "wlfloor") { // Part 138
      rs.wlFloor = x;
    } else if (k == "damp") { // Part 144
      if (x > 1) {
        err = "portfolio variant '" + spec + "': damp must be 0-1";
        return false;
      }
      rs.damp = x;
    } else if (k == "cool") { // Part 144
      ok = asInt(rs.cooldown, 0, 1000);
    } else if (k == "wall") { // Part 150
      ok = asInt(rs.wallB, 0, 100000);
    } else if (k == "expand") {
      ok = asInt(rs.expand, 0, 100000);
    } else if (k == "lagr") {
      rs.lagrange = x;
    } else if (k == "over") { // Part 179
      rs.overSlack = x;
    } else {
      err = "portfolio variant '" + spec + "': unknown key '" + k + "'";
      return false;
    }
    if (!ok) {
      return false;
    }
  }
  return true;
}

std::vector<std::string> gPortfolio; // PD39ROUTE_PORTFOLIO's variants (empty = off)
// PD39ROUTE_PORTFOLIO_WHEN: after (default) = the variants run only once path A ends above the fallback's
// threshold, from path A's saved start state; always = alongside path A from the start (Part 135's runs).
bool gPortfolioAfter = true;
// Part 168: PD39ROUTE_PORTFOLIO_WHEN=speculative -- the gated rule (variants count only if path A ends above the
// threshold), but the variants start beside path A from the same start state and are cancelled if it does not:
// the same results as after, without waiting for path A first.
bool gPortfolioSpec = false;
// Part 170 (PD39ROUTE_PORTFOLIO_DELAY, seconds; 0 = at once): the speculative variants' copies are made and the
// variants started only once path A has run this long without ending -- a design whose path A ends sooner never
// holds them. The variants start from the same saved state whenever they start, so only the memory and the time
// change, never a route.
double gPortfolioDelay = 0.0;

struct PortfolioResult {
  std::string spec;
  long long overflow = 0, wire = 0;
  RegionReport region;
  RefineReport refine;
};

// Index of the best result: least overflow, then least wire, then the earliest.
size_t pickPortfolio(const std::vector<PortfolioResult> &res) {
  size_t best = 0;
  for (size_t i = 1; i < res.size(); ++i) {
    if (res[i].overflow < res[best].overflow ||
        (res[i].overflow == res[best].overflow && res[i].wire < res[best].wire)) {
      best = i;
    }
  }
  return best;
}

struct FallbackReport {
  long long overflowA = 0, wireA = 0, overflowB = 0, wireB = 0;
  bool tookB = false;
  bool ranA = true; // pd20route: false when B reached zero first and A was skipped
  bool ranB = true; // pd21route: false when A ended above the threshold and B was skipped
  bool parallel = false; // pd22route: B ran on a second thread alongside A
  ReclaimReport reclaim;
  RegionReport regionA, regionB;
  RefineReport refineA, refineB;
  std::vector<PortfolioResult> portfolio; // Part 135: path A's variants (empty = off)
  size_t portfolioPick = 0;
  bool portfolioSkipped = false; // gated portfolio: path A ended at or below the threshold, no variants run
  bool portfolioCancelled = false; // Part 168: speculative variants were running and were cancelled
  size_t portfolioRunning = 0;     // Part 168: speculative variants still running when path A ended
  bool portfolioNotStarted = false; // Part 170: path A ended within PD39ROUTE_PORTFOLIO_DELAY; no copies made
  double portfolioStartedAt = -1.0; // Part 170: seconds into path A when the variants started (-1: after it)
};

// Part 135: the portfolio's region settings (variant 0 = the run's own) and result slots.
std::vector<RegionSettings> portfolioSettings(const RegionSettings &region, std::vector<PortfolioResult> &res) {
  const size_t k = gPortfolio.size() + 1;
  res.assign(k, PortfolioResult());
  std::vector<RegionSettings> rs(k, region);
  res[0].spec = "(own settings)";
  for (size_t i = 0; i < k; ++i) {
    rs[i].dumpTag = "A" + std::to_string(i); // Part 140 (trace): one dump file per variant
  }
  for (size_t i = 1; i < k; ++i) {
    res[i].spec = gPortfolio[i - 1];
    std::string err;
    if (!applyRegionVariant(gPortfolio[i - 1], rs[i], err)) { // parsed in main already; defensive
      fail(err);
    }
  }
  return rs;
}

void runPortfolioVariant(const Design &d, std::vector<RoutedNet> &mine, const RegionSettings &rs,
                         const RefineSettings &refine, bool tr, PortfolioResult &r,
                         const std::atomic<bool> *cancel = nullptr) {
  if (rs.enabled) {
    r.region = regionNegotiate(d, mine, rs, tr, cancel);
  }
  if (cancel && cancel->load()) {
    return; // Part 168: cancelled; the result is discarded
  }
  if (refine.enabled) {
    r.refine = refine2D(d, mine, refine, tr, cancel);
  }
  r.overflow = totalOverflow(d.grid, usageFromCharges(d.grid, mine));
  r.wire = totalWire2D(mine);
}

// Variants 1.. on `copies` (one start state each), each on its own thread; the caller joins them. `share`
// counts every variant running (these, and ungated variant 0 on the calling thread, which the caller adds);
// each variant leaves it when it finishes (Part 165).
std::vector<std::thread> startPortfolioVariants(const Design &d, std::vector<std::vector<RoutedNet>> &copies,
                                                const std::vector<RegionSettings> &rs, const RefineSettings &refine,
                                                std::vector<PortfolioResult> &res, ThreadShare &share,
                                                const std::atomic<bool> *cancel = nullptr,
                                                std::atomic<int> *done = nullptr) {
  std::vector<std::thread> th;
  share.running.fetch_add(static_cast<int>(res.size()) - 1);
  for (size_t i = 1; i < res.size(); ++i) {
    th.emplace_back([&d, &copies, &rs, &refine, &res, &share, cancel, done, i]() {
      tShare = &share;
      runPortfolioVariant(d, copies[i - 1], rs[i], refine, false, res[i], cancel);
      if (done) {
        done->fetch_add(1);
      }
      share.running.fetch_sub(1);
    });
  }
  return th;
}

// Leaves the best of all the variants (variant 0's routes in `nets`, the others' in `copies`) in `nets`.
void keepBestVariant(std::vector<RoutedNet> &nets, std::vector<std::vector<RoutedNet>> &copies,
                     std::vector<PortfolioResult> &res, FallbackReport &fr) {
  const size_t pick = pickPortfolio(res);
  if (pick > 0) {
    nets = std::move(copies[pick - 1]);
  }
  fr.regionA = res[pick].region;
  fr.refineA = res[pick].refine;
  fr.portfolioPick = pick;
  fr.portfolio = std::move(res);
}

// Part 135: path A as a portfolio -- variant 0 (the run's own region settings) on `nets` in this thread,
// the rest on copies, each on its own thread; the best is left in `nets`. Without variants, path A as before.
void runPathA(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &region,
              const RefineSettings &refine, bool trace, FallbackReport &fr) {
  if (gPortfolio.empty()) {
    if (region.enabled) {
      fr.regionA = regionNegotiate(d, nets, region, trace);
    }
    if (refine.enabled) {
      fr.refineA = refine2D(d, nets, refine, trace);
    }
    return;
  }
  std::vector<PortfolioResult> res;
  const std::vector<RegionSettings> rs = portfolioSettings(region, res);
  std::vector<std::vector<RoutedNet>> copies(res.size() - 1, nets);
  ThreadShare share; // Part 165: variant 0 here and the rest on their threads
  share.running.store(1);
  std::vector<std::thread> th = startPortfolioVariants(d, copies, rs, refine, res, share);
  ThreadShare *const saved = tShare;
  tShare = &share;
  runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
  share.running.fetch_sub(1);
  tShare = saved;
  for (std::thread &t : th) {
    t.join();
  }
  keepBestVariant(nets, copies, res, fr);
}

struct NetSpill {
  FILE *f = nullptr;
  NetSpill() = default;
  NetSpill(const NetSpill &) = delete;
  NetSpill &operator=(const NetSpill &) = delete;
  ~NetSpill() {
    if (f) {
      std::fclose(f);
    }
  }
  template <class T> void putVec(const std::vector<T> &v) {
    uint64_t n = v.size();
    std::fwrite(&n, sizeof n, 1, f);
    if (n) {
      std::fwrite(v.data(), sizeof(T), n, f);
    }
  }
  template <class T> void getVec(std::vector<T> &v) {
    uint64_t n = 0;
    if (std::fread(&n, sizeof n, 1, f) != 1) {
      fail("net spill: short read");
    }
    v.resize(n);
    if (n && std::fread(v.data(), sizeof(T), n, f) != n) {
      fail("net spill: short read");
    }
  }
  void write(const std::vector<RoutedNet> &nets, const Net *base) {
    if (f) {
      std::fclose(f);
    }
    f = std::tmpfile();
    if (!f) {
      fail("net spill: cannot create a temporary file");
    }
    uint64_t n = nets.size();
    std::fwrite(&n, sizeof n, 1, f);
    for (const RoutedNet &rn : nets) {
      int64_t idx = rn.net ? static_cast<int64_t>(rn.net - base) : -1;
      int8_t flags = static_cast<int8_t>((rn.giant ? 1 : 0) | (rn.escalated ? 2 : 0));
      int32_t margin = rn.boxMargin;
      std::fwrite(&idx, sizeof idx, 1, f);
      std::fwrite(&flags, sizeof flags, 1, f);
      std::fwrite(&margin, sizeof margin, 1, f);
      putVec(rn.pts);
      putVec(rn.mst);
      putVec(rn.segs);
      putVec(rn.charges);
    }
    if (std::fflush(f) != 0 || std::ferror(f)) {
      fail("net spill: write failed (disk full?)");
    }
  }
  void read(std::vector<RoutedNet> &nets, const Net *base) {
    if (std::fseek(f, 0, SEEK_SET) != 0) { // Part 215 (review F5): rewind cannot report a failure
      fail("net spill: seek failed");
    }
    uint64_t n = 0;
    if (std::fread(&n, sizeof n, 1, f) != 1) {
      fail("net spill: short read");
    }
    nets.assign(n, RoutedNet());
    for (RoutedNet &rn : nets) {
      int64_t idx = 0;
      int8_t flags = 0;
      int32_t margin = 0;
      if (std::fread(&idx, sizeof idx, 1, f) != 1 || std::fread(&flags, sizeof flags, 1, f) != 1 ||
          std::fread(&margin, sizeof margin, 1, f) != 1) {
        fail("net spill: short read");
      }
      rn.net = idx >= 0 ? base + idx : nullptr;
      rn.giant = flags & 1;
      rn.escalated = flags & 2;
      rn.boxMargin = margin;
      getVec(rn.pts);
      getVec(rn.mst);
      getVec(rn.segs);
      getVec(rn.charges);
    }
  }
};

// Part 135 (PD39ROUTE_PORTFOLIO_WHEN=after): path A with the run's own settings first; only if it ends above
// the fallback's threshold (where the reclaim path is skipped anyway) do the other variants run, from path
// A's start state saved in `start`, each on its own thread. The same variants from the same start as the
// always-on portfolio, so the same pick and routes; a design that ends at or below the threshold gets
// exactly the routes it gets without a portfolio, at no extra cost.
// runPathAGatedEarly, part 1: the next statements of the test
template <class T0> void runPathAGatedEarlyPart1(T0 &share) {
  share.running.store(1);
  share.primary.store(1);
}

// runPathAGatedEarly, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void runPathAGatedEarlyPart2(T0 &fr, T1 &t0, T2 &launch, T3 &mu, T4 &cv, T5 &aDone, T6 &launcher) {
  if (gPortfolioDelay > 0.0) {
    launcher = std::thread([&]() {
      std::unique_lock<std::mutex> lk(mu);
      if (cv.wait_for(lk, std::chrono::duration<double>(gPortfolioDelay), [&]() { return aDone; })) {
        return;
      }
      lk.unlock();
      fr.portfolioStartedAt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      launch();
    });
  } else {
    fr.portfolioStartedAt = 0.0;
    launch();
  }
}

// runPathAGatedEarly, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void runPathAGatedEarlyPart3(T0 &d, T1 &nets, T2 &refine, T3 &trace, T4 &res, T5 &rs, T6 &share, T7 &mu, T8 &cv, T9 &aDone, T10 &launcher, T11 &saved) {
  tShare = &share;
  tPrimary = true;
  runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
  tPrimary = false;
  tShare = saved;
  if (launcher.joinable()) {
    {
      std::lock_guard<std::mutex> lk(mu);
      aDone = true;
    }
    cv.notify_all();
    launcher.join();
  }
  share.primary.store(0);
  share.running.fetch_sub(1);
}

// runPathAGatedEarly, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runPathAGatedEarlyPart4(T0 &fr, T1 &onAbove, T2 &res, T3 &cancel, T4 &done, T5 &th, T6 &started, T7 &launch, T8 &above) {
  fr.portfolioRunning = started ? res.size() - 1 - static_cast<size_t>(done.load()) : res.size() - 1;
  if (!above) {
    cancel.store(true);
  } else if (onAbove) {
    onAbove();
  }
  if (!started) {
    launch(); // path A ended above the threshold before the delay: the gated portfolio from here
  }
  for (std::thread &t : th) {
    t.join();
  }
}

// runPathAGatedEarly, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void runPathAGatedEarlyPart5(T0 &nets, T1 &fr, T2 &res, T3 &copies) {
  keepBestVariant(nets, copies, res, fr);
}

// runPathAGatedEarly: the early branch of runPathAGated, which ends its run.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void runPathAGatedEarly(T0 &d, T1 &nets, T2 &refine, T3 &trace, T4 &fr, T5 &aMax, T6 &start, T7 &onAbove, T8 &res, T9 &rs) {
  std::vector<std::vector<RoutedNet>> copies(res.size() - 1);
  ThreadShare share;
  runPathAGatedEarlyPart1(share);
  std::atomic<bool> cancel{false};
  std::atomic<int> done{0};
  std::vector<std::thread> th;
  bool started = false;
  const auto t0 = std::chrono::steady_clock::now();
  auto launch = [&]() {
    start.read(copies[0], d.nets.data());
    for (size_t i = 1; i < copies.size(); ++i) {
      copies[i] = copies[0];
    }
    th = startPortfolioVariants(d, copies, rs, refine, res, share, &cancel, &done);
    started = true;
  };
  std::mutex mu;
  std::condition_variable cv;
  bool aDone = false;
  std::thread launcher;
  runPathAGatedEarlyPart2(fr, t0, launch, mu, cv, aDone, launcher);
  ThreadShare *const saved = tShare;
  runPathAGatedEarlyPart3(d, nets, refine, trace, res, rs, share, mu, cv, aDone, launcher, saved);
  const bool above = !(res[0].overflow <= aMax || res[0].region.aborted);
  if (!started && !above) {
    fr.regionA = res[0].region;
    fr.refineA = res[0].refine;
    fr.portfolioSkipped = true;
    fr.portfolioNotStarted = true;
    return;
  }
  runPathAGatedEarlyPart4(fr, onAbove, res, cancel, done, th, started, launch, above);
  if (!above) {
    fr.regionA = res[0].region;
    fr.refineA = res[0].refine;
    fr.portfolioSkipped = true;
    fr.portfolioCancelled = true;
    return;
  }
  runPathAGatedEarlyPart5(nets, fr, res, copies);
  return;
}

// runPathAGated, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void runPathAGatedPart1(T0 &d, T1 &nets, T2 &refine, T3 &trace, T4 &res, T5 &rs) {
  runPortfolioVariant(d, nets, rs[0], refine, trace, res[0]);
}

// runPathAGated, part 2: the next statements of the test
template <class T0> void runPathAGatedPart2(T0 &onAbove) {
  if (onAbove) {
    onAbove(); // e.g. stop the reclaim path running alongside: its result will not be used
  }
}

// runPathAGated, part 3: the next statements of the test
template <class T0, class T1, class T2> void runPathAGatedPart3(T0 &d, T1 &start, T2 &copies) {
  start.read(copies[0], d.nets.data());
  for (size_t i = 1; i < copies.size(); ++i) {
    copies[i] = copies[0];
  }
}

// runPathAGated, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runPathAGatedPart4(T0 &nets, T1 &fr, T2 &res, T3 &copies, T4 &th) {
  for (std::thread &t : th) {
    t.join();
  }
  keepBestVariant(nets, copies, res, fr);
}

void runPathAGated(const Design &d, std::vector<RoutedNet> &nets, const RegionSettings &region,
                   const RefineSettings &refine, bool trace, FallbackReport &fr, long long aMax, NetSpill &start,
                   const std::function<void()> &onAbove = {}) {
  std::vector<PortfolioResult> res;
  const std::vector<RegionSettings> rs = portfolioSettings(region, res);
  if (gPortfolioSpec) {
    runPathAGatedEarly(d, nets, refine, trace, fr, aMax, start, onAbove, res, rs);
    return;
  }
  runPathAGatedPart1(d, nets, refine, trace, res, rs);
  if (res[0].overflow <= aMax || res[0].region.aborted) { // Part 146: an aborted stage gave its start back
    fr.regionA = res[0].region;
    fr.refineA = res[0].refine;
    fr.portfolioSkipped = true;
    return;
  }
  runPathAGatedPart2(onAbove);
  std::vector<std::vector<RoutedNet>> copies(res.size() - 1);
  runPathAGatedPart3(d, start, copies);
  ThreadShare share; // Part 165
  std::vector<std::thread> th = startPortfolioVariants(d, copies, rs, refine, res, share);
  runPathAGatedPart4(nets, fr, res, copies, th);
}

// pd35route (memory): low-memory mode (PD35ROUTE_LOWMEM = auto (default:
// on above kLowMemNets nets) | 0 | 1). The reclaim fallback then runs its
// paths in sequence (A, then B only at or below the threshold -- the same
// routes as the parallel order, Part 89) and keeps the states it is not
// working on in a temporary file instead of in memory.
constexpr size_t kLowMemNets = 2000000;
bool gLowMem = false;

// reclaimWithFallbackEarly: the early branch of reclaimWithFallback, which ends its run.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> FallbackReport reclaimWithFallbackEarly(T0 &d, T1 &nets, T2 &reclaim, T3 &region, T4 &refine, T5 &trace, T6 &aMax, T7 &vcapB, T8 &fr, T9 &g) {
  // pd35route (memory): A in place; B's start state and, while B runs,
  // A's result live in temporary files -- one state in memory at a time.
  const Net *base = d.nets.data();
  NetSpill start, aFinal;
  start.write(nets, base);
  if (!gPortfolio.empty() && gPortfolioAfter) { // Part 135: the portfolio's copies too, if set
    runPathAGated(d, nets, region, refine, trace, fr, aMax, start);
  } else {
    runPathA(d, nets, region, refine, trace, fr);
  }
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.wireA = totalWire2D(nets);
  if (fr.overflowA > aMax) {
    fr.ranB = false;
    fr.tookB = false;
    return fr;
  }
  aFinal.write(nets, base);
  std::vector<RoutedNet>().swap(nets);
  releaseFreedMemory();
  std::vector<RoutedNet> b;
  start.read(b, base);
  RegionSettings regionB = region;
  regionB.dumpTag = "B"; // Part 140 (trace)
  if (region.boxCapB >= 0) { // Part 141
    regionB.boxCap = region.boxCapB;
  }
  if (!vcapB) {
    regionB.vcapTracks = 0;
  }
  ReclaimSettings rs = reclaim;
  rs.enabled = true;
  fr.reclaim = reclaimDetours(d, b, rs);
  if (region.enabled) {
    fr.regionB = regionNegotiate(d, b, regionB, trace);
  }
  if (refine.enabled) {
    fr.refineB = refine2D(d, b, refine, trace);
  }
  fr.overflowB = totalOverflow(g, usageFromCharges(g, b));
  fr.wireB = totalWire2D(b);
  fr.tookB = fallbackPrefersB(fr.overflowA, fr.wireA, fr.overflowB, fr.wireB);
  if (fr.tookB) {
    nets = std::move(b);
  } else {
    std::vector<RoutedNet>().swap(b);
    releaseFreedMemory();
    aFinal.read(nets, base);
  }
  return fr;
}

// reclaimWithFallback, part 1: the next statements of the test
template <class T0, class T1, class T2> void reclaimWithFallbackPart1(T0 &region, T1 &vcapB, T2 &regionB) {
  regionB.dumpTag = "B"; // Part 140 (trace)
  if (region.boxCapB >= 0) { // Part 141
    regionB.boxCap = region.boxCapB;
  }
  if (!vcapB) {
    regionB.vcapTracks = 0;
  }
}

// reclaimWithFallback, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimWithFallbackPart2(T0 &d, T1 &nets, T2 &gateA, T3 &startA) {
  if (gateA) {
    startA.write(nets, d.nets.data());
  }
}

// reclaimWithFallbackStep: one statement of reclaimWithFallback that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> std::optional<FallbackReport> reclaimWithFallbackStep(T0 &d, T1 &nets, T2 &reclaim, T3 &region, T4 &refine, T5 &bFirst, T6 &aMax, T7 &parallel, T8 &fr, T9 &g, T10 &b, T11 &regionB, T12 &cancelB, T13 &runA, T14 &runB) {
if (aMax >= 0 && parallel) {
  // pd22route: B on a second thread from the start; cancelled (and
  // discarded) if A ends above the threshold. `nets` belongs to this
  // thread, `b` to B's; `d` is read-only; each writes its own fields of fr.
  std::thread tb([&]() {
    ReclaimSettings rs = reclaim;
    rs.enabled = true;
    fr.reclaim = reclaimDetours(d, b, rs);
    if (region.enabled) {
      fr.regionB = regionNegotiate(d, b, regionB, false, &cancelB);
    }
    if (refine.enabled && !cancelB.load()) {
      fr.refineB = refine2D(d, b, refine, false);
    }
  });
  runA();
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.wireA = totalWire2D(nets);
  if (fr.overflowA > aMax) {
    cancelB.store(true);
  }
  tb.join();
  fr.parallel = true;
  if (fr.overflowA > aMax) {
    fr.ranB = false;
    fr.tookB = false;
    fr.reclaim = ReclaimReport{};
    fr.regionB = RegionReport{};
    fr.refineB = RefineReport{};
    return std::optional<FallbackReport>(fr);
  }
} else if (aMax >= 0) {
  // pd21route: A first; B only when A is at or below the threshold.
  runA();
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.wireA = totalWire2D(nets);
  if (fr.overflowA > aMax) {
    fr.ranB = false;
    fr.tookB = false;
    return std::optional<FallbackReport>(fr);
  }
  runB();
} else if (bFirst) {
  // pd20route: B first; at zero overflow A cannot do better on overflow.
  runB();
  fr.overflowB = totalOverflow(g, usageFromCharges(g, b));
  fr.wireB = totalWire2D(b);
  if (fr.overflowB == 0) {
    fr.ranA = false;
    fr.tookB = true;
    nets = std::move(b);
    return std::optional<FallbackReport>(fr);
  }
  runA();
} else {
  runA();
  runB();
}
  return std::nullopt;
}

// reclaimWithFallback, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void reclaimWithFallbackPart3(T0 &nets, T1 &fr, T2 &g, T3 &b) {
  fr.overflowA = totalOverflow(g, usageFromCharges(g, nets));
  fr.overflowB = totalOverflow(g, usageFromCharges(g, b));
  fr.wireA = totalWire2D(nets);
  fr.wireB = totalWire2D(b);
  fr.tookB = fallbackPrefersB(fr.overflowA, fr.wireA, fr.overflowB, fr.wireB);
  if (fr.tookB) {
    nets = std::move(b);
  }
}

FallbackReport reclaimWithFallback(const Design &d, std::vector<RoutedNet> &nets, const ReclaimSettings &reclaim,
                                   const RegionSettings &region, const RefineSettings &refine, bool trace,
                                   bool bFirst = false, long long aMax = -1, bool parallel = false,
                                   bool vcapB = true) {
  FallbackReport fr;
  const RoutingGrid &g = d.grid;
  if (gLowMem && aMax >= 0) {
    return reclaimWithFallbackEarly(d, nets, reclaim, region, refine, trace, aMax, vcapB, fr, g);
  }
  std::vector<RoutedNet> b = nets;
  RegionSettings regionB = region;
  reclaimWithFallbackPart1(region, vcapB, regionB);
  const bool gateA = !gPortfolio.empty() && gPortfolioAfter && aMax >= 0;
  NetSpill startA;
  reclaimWithFallbackPart2(d, nets, gateA, startA);
  std::atomic<bool> cancelB{false};
  auto runA = [&]() {
    if (gateA) {
      runPathAGated(d, nets, region, refine, trace, fr, aMax, startA, [&]() { cancelB.store(true); });
    } else {
      runPathA(d, nets, region, refine, trace, fr);
    }
  };
  auto runB = [&]() {
    ReclaimSettings rs = reclaim;
    rs.enabled = true;
    fr.reclaim = reclaimDetours(d, b, rs);
    if (region.enabled) {
      fr.regionB = regionNegotiate(d, b, regionB, trace);
    }
    if (refine.enabled) {
      fr.refineB = refine2D(d, b, refine, trace);
    }
  };
  if (auto optPart = reclaimWithFallbackStep(d, nets, reclaim, region, refine, bFirst, aMax, parallel, fr, g, b, regionB, cancelB, runA, runB)) {
    return std::move(*optPart);
  }
  reclaimWithFallbackPart3(nets, fr, g, b);
  return fr;
}

struct PatternStageSettings {
  bool enabled = true; // PD11ROUTE_PATTERN
  int rounds = 30;     // PD11ROUTE_PATTERN_ROUNDS
  int cell = 8;        // PD11ROUTE_PATTERN_CELL
};

struct PatternStageReport {
  int rounds = 0;
  long long overflow = 0;
  size_t pieces = 0;
  std::string backend;
};

// pd38route: PD38ROUTE_SLOW_DAG (see the file header).
bool gSlowDag = false;
int gSlowBatch = 0;              // PD38ROUTE_SLOW_BATCH
bool gSlowBatchCheck = false;    // self-test: replicas checked against the live state after every batch
long long gSlowBatchCarried = 0; // self-test: carried nets, run-wide
bool gSlowBatchLpt = true;       // PD38ROUTE_SLOW_LPT (1): biggest searches first within a batch
int gSlowSpread = 0;             // PD38ROUTE_SLOW_SPREAD: tile size for spreading batches (0 = net order)
bool gSlowConflict = true;       // PD38ROUTE_SLOW_CONFLICT (1): the "fresh" conflict rule; 0 commits every net as searched
// Part 193: PD39ROUTE_SLOW_SEARCHES=K -- a slow-tier batch also holds at least K nets that need a search (it closes when
// it has >= PD38ROUTE_SLOW_BATCH nets *and* >= K of them need one). Part 192b: late in a round most of a 256-net batch's
// nets are no longer overflowed and return at once, leaving 9-14 searches for 8 workers, so each batch waits on its
// last one. A net needs a search if the task's own early return would not fire -- judged against the live usage at
// batch formation, which every replica equals when the batch's searches start. 0 = off (batches as before).
int gSlowBatchSearches = 0;
// Part 195: PD39ROUTE_SLOW_SEARCHES=K,below -- the quota starts with the first slow round entered at <= `below` units of
// 2D overflow and stays on (as Part 186's over-capacity cost). Part 194: on newblue3 (slow tier never below ~42000) fuller
// batches collide 2-19x as often and the slow tier ran 23% longer; the designs that gained ran their late rounds at a
// few hundred to a few thousand units. Without `below`, on from round 0 (Part 193's setting, unchanged).
long long gSlowBatchSearchesBelow = std::numeric_limits<long long>::max();
long long gSlowBatchesRun = 0; // self-test: slow batches run, run-wide
// Part 192 (trace only): PD39ROUTE_SLOW_TASKS=file[,every] -- for every `every`-th slow round, one line per batch:
// "B round batch n searchWall" then each task in the order the workers took them, "dur_us:pops:outcome" (outcome c
// committed, u unchanged, x carried). Lets a simulator replay the batches under other scheduling rules. Routes
// unchanged.
FILE *gSlowTaskDump = nullptr;
int gSlowTaskEvery = 1;
int gSlowTaskRound = -1; // set by the slow tier around its runSlowBatched call; -1 elsewhere (region stage)


// pd38route: PD38ROUTE_SLOW_BATCH -- pd27route's batched executor (carry +
// "fresh" conflicts), adapted: replicas copy usage only (prices are shared
// and read through gLiveOverride), the per-net task writes its own result
// record, and `save(i)` runs on the main thread before net i changes (the
// best-snapshot delta). `task(u, region, rn, out)` may change only `rn` and
// `u` (by charging and undoing rn's routes).
struct SlowBatchReport {
  long long batches = 0, committed = 0, unchanged = 0, carried = 0;
  double searchS = 0, commitS = 0, syncS = 0; // trace
  double taskS = 0, longestS = 0, topS = 0;      // trace: all tasks, each batch's longest, the run's longest
  long long popsAll = 0;                         // trace: search pops of every task, carried ones included
  std::vector<size_t> carriedNets;               // video trace (gRecordCarried): nets carried, in commit order
};
bool gRecordCarried = false; // pd38route: set when PD38ROUTE_FRAMES is on

void addCharge2D(const RoutingGrid &g, Usage &u, const ChargeRecord &c) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      u.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      u.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
    }
  }
}

bool sameCharges2D(const std::vector<ChargeRecord> &a, const std::vector<ChargeRecord> &b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].horizontal != b[i].horizontal || a[i].cross != b[i].cross || a[i].a != b[i].a || a[i].b != b[i].b ||
        a[i].layer != b[i].layer || a[i].amount != b[i].amount) {
      return false;
    }
  }
  return true;
}

// Within a batch, every net is searched against the same batch-start state
// and commits in net order, so the order workers take them in changes
// nothing; `weight[pos]` (the caller's work estimate) puts the biggest
// first, so a long search does not start last and hold the batch.
void runOnThreads(int T, const std::function<void(size_t)> &f); // pd39route (Part 127), defined below

// Part 160: `readBox` (per position in `order`, optional): the box conflict rule -- a net is carried when an
// earlier commit in its batch touched any tile of its box (tiles of the old and new routes of every changed net).
struct RunSlowBatchedDelta {
  std::vector<ChargeRecord> oldC, newC;
};

// runSlowBatched, part 1: the next statements of the test
template <class Out, class Task, class Save, class T0, class T1> void runSlowBatchedPart1(T0 &order, T1 &outs) {
  outs.assign(order.size(), Out{});
}

// runSlowBatched, part 2: the next statements of the test
template <class T0> void runSlowBatchedPart2(T0 &B) {
  B = std::max<size_t>(1, B);
}

// runSlowBatched, part 3: the next statements of the test
template <class T0, class T1, class T2> void runSlowBatchedPart3(T0 &live, T1 &T, T2 &rep) {
  for (int t = 0; t < T; ++t) {
    rep.push_back(std::make_unique<Usage>(live));
  }
}

// runSlowBatchedPart4Case, part 1: the next statements of the test
template <class T0> void runSlowBatchedPart4CasePart1(T0 &carried) {
  carried.clear();
}

// runSlowBatchedPart4Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart2(T0 &order, T1 &B, T2 &needs, T3 &needK, T4 &br, T5 &stamp, T6 &nextFresh, T7 &pending, T8 &searches) {
  if (needK > 0) {
    for (size_t pos : pending) {
      searches += (*needs)(order[pos]) ? 1 : 0;
    }
  }
  while (nextFresh < order.size() && (pending.size() < B || (needK > 0 && searches < needK))) {
    if (needK > 0) {
      searches += (*needs)(order[nextFresh]) ? 1 : 0;
    }
    pending.push_back(nextFresh++);
  }
  ++br.batches;
  ++stamp;
}

// runSlowBatchedPart4Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void runSlowBatchedPart4CasePart3(T0 &weight, T1 &pending, T2 &n, T3 &take) {
  for (size_t k = 0; k < n; ++k) {
    take[k] = k;
  }
  if (weight) {
    std::stable_sort(take.begin(), take.end(),
                     [&](size_t a, size_t b) { return (*weight)[pending[a]] > (*weight)[pending[b]]; });
  }
}

// runSlowBatchedPart4CaseLambdaWork: the body of the helper work of runSlowBatchedPart4Case.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> auto runSlowBatchedPart4CaseLambdaWork(T0 &g, T1 &nets, T2 &order, T3 &task, T4 &rep, T5 &regs, T6 &pendingSync, T7 &applySync, T8 &pending, T9 &n, T10 &res, T11 &o, T12 &pops, T13 &dur, T14 &take, T15 &next, int t) {
  Usage &u = *rep[t];
  applySync(t, pendingSync); // Part 164
  for (;;) {
    size_t kk = next.fetch_add(1);
    if (kk >= n) {
      break;
    }
    size_t k = take[kk];
    size_t i = order[pending[k]];
    const auto tT0 = std::chrono::steady_clock::now();
    RoutedNet tmp = nets[i];
    long long p0 = gSearchPops;
    gLiveOverride = &u;
    task(u, regs[t], tmp, o[k]);
    gLiveOverride = nullptr;
    pops[k] = gSearchPops - p0;
    gSearchPops = p0;
    for (const ChargeRecord &c : tmp.charges) {
      undoCharge(g, u, c);
    }
    for (const ChargeRecord &c : nets[i].charges) {
      addCharge2D(g, u, c);
    }
    res[k] = std::move(tmp);
    dur[k] = std::chrono::duration<double>(std::chrono::steady_clock::now() - tT0).count();
  }
}

// runSlowBatchedPart4Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void runSlowBatchedPart4CasePart4(T0 &T, T1 &pendingSync, T2 &work) {
  runOnThreads(T, [&](size_t t) { work(static_cast<int>(t)); }); // pd39route: the pool, not new threads
  pendingSync.clear();
}

// runSlowBatchedPart4Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runSlowBatchedPart4CasePart5(T0 &br, T1 &pops, T2 &dur, T3 &tS0, T4 &tC0) {
  br.searchS += std::chrono::duration<double>(tC0 - tS0).count();
  {
    double mx = 0;
    for (long long pp : pops) {
      br.popsAll += pp;
    }
    for (double d : dur) {
      br.taskS += d;
      mx = std::max(mx, d);
    }
    br.longestS += mx;
    br.topS = std::max(br.topS, mx);
  }
}

// runSlowBatchedPart4CasePart6CaseStep: one statement of runSlowBatchedPart4CasePart6Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> bool runSlowBatchedPart4CasePart6CaseStep(T0 &g, T1 &readBox, T2 &br, T3 &dirtyTile, T4 &stamp, T5 &carried, T6 &outcome, T7 &k, T8 &pos, T9 &i) {
if (readBox) { // Part 160: the box rule, before anything is kept (an unchanged result is stale too)
  const NetBox &b = (*readBox)[pos];
  bool touched = false;
  for (int y = b.y0; y <= b.y1 && !touched; ++y) {
    for (int x = b.x0; x <= b.x1 && !touched; ++x) {
      touched = dirtyTile[static_cast<size_t>(y) * g.nx + x] == stamp;
    }
  }
  if (touched) {
    outcome[k] = 'x';
    carried.push_back(pos);
    ++br.carried;
    if (gRecordCarried) {
      br.carriedNets.push_back(i);
    }
    return true;
  }
}
  return false;
}

// runSlowBatchedPart4CasePart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2> void runSlowBatchedPart4CasePart6CasePart1(T0 &g, T1 &live, T2 &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, live, c);
  }
}

// runSlowBatchedPart4CasePart6Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart6CasePart2(T0 &g, T1 &live, T2 &dirtyH, T3 &dirtyV, T4 &stamp, T5 &res, T6 &passD, T7 &k, T8 &conflict) {
  for (const ChargeRecord &c : res[k].charges) {
    if (!gSlowConflict) {
      break;
    }
    if (c.horizontal) {
      for (int x = c.a; x < c.b && !conflict; ++x) {
        size_t e = g.hIndex(x, c.cross, c.layer);
        conflict = dirtyH[e] == stamp && live.h[e] + c.amount > live.capH[e] &&
                   live.h[e] - passD(true, e) + c.amount <= live.capH[e];
      }
    } else {
      for (int y = c.a; y < c.b && !conflict; ++y) {
        size_t e = g.vIndex(c.cross, y, c.layer);
        conflict = dirtyV[e] == stamp && live.v[e] + c.amount > live.capV[e] &&
                   live.v[e] - passD(false, e) + c.amount <= live.capV[e];
      }
    }
    if (conflict) {
      break;
    }
  }
}

// runSlowBatchedPart4CasePart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void runSlowBatchedPart4CasePart6CasePart3(T0 &g, T1 &live, T2 &outs, T3 &save, T4 &br, T5 &res, T6 &o, T7 &pops, T8 &k, T9 &pos, T10 &i, T11 &rn, T12 &dl) {
  dl.oldC = rn.charges;
  for (const ChargeRecord &c : res[k].charges) {
    addCharge2D(g, live, c);
  }
  save(i);
  rn = std::move(res[k]);
  outs[pos] = o[k];
  gSearchPops += pops[k];
  ++br.committed;
  dl.newC = rn.charges;
}

// runSlowBatchedPart4CasePart6CaseLambdaBump: the body of the helper bump of runSlowBatchedPart4CasePart6Case.
template <class T0, class T1, class T2, class T3, class T4, class T5> auto runSlowBatchedPart4CasePart6CaseLambdaBump(T0 &g, T1 &dStampH, T2 &dStampV, T3 &passDH, T4 &passDV, T5 &stamp, const ChargeRecord &c, int sign) {
  if (c.horizontal) {
    for (int x = c.a; x < c.b; ++x) {
      size_t e = g.hIndex(x, c.cross, c.layer);
      if (dStampH[e] != stamp) {
        dStampH[e] = stamp;
        passDH[e] = 0;
      }
      passDH[e] += sign * c.amount;
    }
  } else {
    for (int y = c.a; y < c.b; ++y) {
      size_t e = g.vIndex(c.cross, y, c.layer);
      if (dStampV[e] != stamp) {
        dStampV[e] = stamp;
        passDV[e] = 0;
      }
      passDV[e] += sign * c.amount;
    }
  }
}

// runSlowBatchedPart4CasePart6Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart6CasePart4(T0 &g, T1 &readBox, T2 &dirtyTile, T3 &dirtyH, T4 &dirtyV, T5 &stamp, T6 &deltas, T7 &dl, T8 &bump) {
  if (readBox) { // Part 160: every tile of the old and the new route
    for (const std::vector<ChargeRecord> *cs : {&dl.oldC, &dl.newC}) {
      for (const ChargeRecord &c : *cs) {
        for (int t = c.a; t <= c.b; ++t) {
          dirtyTile[static_cast<size_t>(c.horizontal ? c.cross : t) * g.nx + (c.horizontal ? t : c.cross)] = stamp;
        }
      }
    }
  }
  for (const ChargeRecord &c : dl.oldC) {
    bump(c, -1);
  }
  for (const ChargeRecord &c : dl.newC) {
    bump(c, +1);
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        dirtyH[g.hIndex(x, c.cross, c.layer)] = stamp;
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        dirtyV[g.vIndex(c.cross, y, c.layer)] = stamp;
      }
    }
  }
  deltas.push_back(std::move(dl));
}

// runSlowBatchedPart4CasePart6Case: the body of a loop of runSlowBatchedPart4CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void runSlowBatchedPart4CasePart6Case(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &outs, T5 &save, T6 &readBox, T7 &br, T8 &dirtyTile, T9 &dirtyH, T10 &dirtyV, T11 &dStampH, T12 &dStampV, T13 &passDH, T14 &passDV, T15 &stamp, T16 &carried, T17 &pending, T18 &res, T19 &o, T20 &pops, T21 &deltas, T22 &outcome, T23 &passD, T24 &k) {
  size_t pos = pending[k], i = order[pos];
  RoutedNet &rn = nets[i];
  if (runSlowBatchedPart4CasePart6CaseStep(g, readBox, br, dirtyTile, stamp, carried, outcome, k, pos, i)) {
    return;
  }
  if (sameCharges2D(rn.charges, res[k].charges)) {
    save(i);
    rn = std::move(res[k]);
    outs[pos] = o[k];
    gSearchPops += pops[k];
    ++br.unchanged;
    outcome[k] = 'u';
    return;
  }
  runSlowBatchedPart4CasePart6CasePart1(g, live, rn);
  bool conflict = false;
  runSlowBatchedPart4CasePart6CasePart2(g, live, dirtyH, dirtyV, stamp, res, passD, k, conflict);
  if (conflict) {
    for (const ChargeRecord &c : rn.charges) {
      addCharge2D(g, live, c);
    }
    outcome[k] = 'x';
    carried.push_back(pos);
    ++br.carried;
    if (gRecordCarried) {
      br.carriedNets.push_back(i);
    }
    return;
  }
  RunSlowBatchedDelta dl;
  runSlowBatchedPart4CasePart6CasePart3(g, live, outs, save, br, res, o, pops, k, pos, i, rn, dl);
  auto bump = [&](const ChargeRecord &c, int sign) { return runSlowBatchedPart4CasePart6CaseLambdaBump(g, dStampH, dStampV, passDH, passDV, stamp, c, sign); };
  runSlowBatchedPart4CasePart6CasePart4(g, readBox, dirtyTile, dirtyH, dirtyV, stamp, deltas, dl, bump);
}

// runSlowBatchedPart4Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void runSlowBatchedPart4CasePart6(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &outs, T5 &save, T6 &readBox, T7 &br, T8 &dirtyTile, T9 &dirtyH, T10 &dirtyV, T11 &dStampH, T12 &dStampV, T13 &passDH, T14 &passDV, T15 &stamp, T16 &carried, T17 &pending, T18 &n, T19 &res, T20 &o, T21 &pops, T22 &deltas, T23 &outcome, T24 &passD) {
  for (size_t k = 0; k < n; ++k) {
    runSlowBatchedPart4CasePart6Case(g, nets, order, live, outs, save, readBox, br, dirtyTile, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, carried, pending, res, o, pops, deltas, outcome, passD, k);
  }
}

// runSlowBatchedPart4Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart7(T0 &br, T1 &carried, T2 &n, T3 &pops, T4 &dur, T5 &take, T6 &tS0, T7 &tC0, T8 &outcome) {
  if (!carried.empty() && carried.size() == n) {
    fail("pd38route: a slow batch committed nothing (its first changed net cannot conflict)");
  }
  if (gSlowTaskDump && gSlowTaskRound >= 0 && gSlowTaskRound % gSlowTaskEvery == 0) { // Part 192 trace
    std::fprintf(gSlowTaskDump, "B %d %lld %zu %.6f", gSlowTaskRound, br.batches - 1, n,
                 std::chrono::duration<double>(tC0 - tS0).count());
    for (size_t kk = 0; kk < n; ++kk) {
      const size_t k = take[kk];
      std::fprintf(gSlowTaskDump, " %.0f:%lld:%c", dur[k] * 1e6, pops[k], outcome[k]);
    }
    std::fputc('\n', gSlowTaskDump);
  }
}

// runSlowBatchedPart4Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void runSlowBatchedPart4CasePart8(T0 &live, T1 &br, T2 &T, T3 &rep, T4 &pendingSync, T5 &applySync, T6 &tC0, T7 &deltas, T8 &tY0) {
  br.commitS += std::chrono::duration<double>(tY0 - tC0).count();
  if (gSlowBatchCheck) { // self-test: sync now and check every replica against the live state
    for (int t = 0; t < T; ++t) {
      applySync(t, deltas);
    }
    for (int t = 0; t < T; ++t) {
      if (rep[t]->h != live.h || rep[t]->v != live.v) {
        fail("pd38route: a slow-tier usage replica diverged from the live state after a batch");
      }
    }
  } else {
    pendingSync = std::move(deltas); // Part 164: applied at the start of the next batch's searches
  }
  br.syncS += std::chrono::duration<double>(std::chrono::steady_clock::now() - tY0).count();
}

// runSlowBatchedPart4Case: the body of a loop of runSlowBatchedPart4.
template <class Out, class Task, class Save, class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27> void runSlowBatchedPart4Case(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &B, T5 &outs, T6 &task, T7 &save, T8 &weight, T9 &readBox, T10 &needs, T11 &needK, T12 &br, T13 &dirtyTile, T14 &T, T15 &rep, T16 &regs, T17 &dirtyH, T18 &dirtyV, T19 &dStampH, T20 &dStampV, T21 &passDH, T22 &passDV, T23 &stamp, T24 &nextFresh, T25 &carried, T26 &pendingSync, T27 &applySync) {
  std::vector<size_t> pending = std::move(carried);
  runSlowBatchedPart4CasePart1(carried);
  size_t searches = 0; // Part 193
  runSlowBatchedPart4CasePart2(order, B, needs, needK, br, stamp, nextFresh, pending, searches);
  const size_t n = pending.size();
  std::vector<RoutedNet> res(n);
  std::vector<Out> o(n);
  std::vector<long long> pops(n, 0);
  std::vector<double> dur(n, 0.0);
  std::vector<size_t> take(n);
  runSlowBatchedPart4CasePart3(weight, pending, n, take);
  std::atomic<size_t> next{0};
  const auto tS0 = std::chrono::steady_clock::now();
  auto work = [&](int t) { return runSlowBatchedPart4CaseLambdaWork(g, nets, order, task, rep, regs, pendingSync, applySync, pending, n, res, o, pops, dur, take, next, t); };
  runSlowBatchedPart4CasePart4(T, pendingSync, work);
  const auto tC0 = std::chrono::steady_clock::now();
  runSlowBatchedPart4CasePart5(br, pops, dur, tS0, tC0);
  std::vector<RunSlowBatchedDelta> deltas;
  std::vector<char> outcome(n, 'c'); // Part 192 trace
  auto passD = [&](bool hz, size_t e) {
    return hz ? (dStampH[e] == stamp ? passDH[e] : 0) : (dStampV[e] == stamp ? passDV[e] : 0);
  };
  runSlowBatchedPart4CasePart6(g, nets, order, live, outs, save, readBox, br, dirtyTile, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, carried, pending, n, res, o, pops, deltas, outcome, passD);
  runSlowBatchedPart4CasePart7(br, carried, n, pops, dur, take, tS0, tC0, outcome);
  const auto tY0 = std::chrono::steady_clock::now();
  runSlowBatchedPart4CasePart8(live, br, T, rep, pendingSync, applySync, tC0, deltas, tY0);
}

// runSlowBatched, part 4: commit in net order
template <class Out, class Task, class Save, class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27> void runSlowBatchedPart4(T0 &g, T1 &nets, T2 &order, T3 &live, T4 &B, T5 &outs, T6 &task, T7 &save, T8 &weight, T9 &readBox, T10 &needs, T11 &needK, T12 &br, T13 &dirtyTile, T14 &T, T15 &rep, T16 &regs, T17 &dirtyH, T18 &dirtyV, T19 &dStampH, T20 &dStampV, T21 &passDH, T22 &passDV, T23 &stamp, T24 &nextFresh, T25 &carried, T26 &pendingSync, T27 &applySync) {
  while (nextFresh < order.size() || !carried.empty()) {
    runSlowBatchedPart4Case<Out, Task, Save>(g, nets, order, live, B, outs, task, save, weight, readBox, needs, needK, br, dirtyTile, T, rep, regs, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, nextFresh, carried, pendingSync, applySync);
  }
}

// runSlowBatched, part 5: the next statements of the test
template <class T0> void runSlowBatchedPart5(T0 &br) {
  gSlowBatchCarried += br.carried;
  gSlowBatchesRun += br.batches;
}

template <class Out, class Task, class Save>
SlowBatchReport runSlowBatched(const RoutingGrid &g, std::vector<RoutedNet> &nets, const std::vector<size_t> &order,
                               Usage &live, int threads, size_t B, std::vector<Out> &outs, Task task, Save save,
                               const std::vector<double> *weight = nullptr,
                               const std::vector<NetBox> *readBox = nullptr,
                               const std::function<bool(size_t)> *needs = nullptr) { // Part 193: net i needs a search
  const size_t needK = needs ? static_cast<size_t>(std::max(0, gSlowBatchSearches)) : 0;
  SlowBatchReport br;
  std::vector<int> dirtyTile(readBox ? static_cast<size_t>(g.nx) * g.ny : 0, -1); // Part 160
  runSlowBatchedPart1<Out, Task, Save>(order, outs);
  if (order.empty()) {
    return br;
  }
  const int T = std::max(1, threads);
  runSlowBatchedPart2(B);
  std::vector<std::unique_ptr<Usage>> rep;
  runSlowBatchedPart3(live, T, rep);
  std::vector<SearchRegion> regs(T);
  std::vector<int> dirtyH(live.h.size(), -1), dirtyV(live.v.size(), -1);
  std::vector<int> dStampH(live.h.size(), -1), dStampV(live.v.size(), -1);
  std::vector<int> passDH(live.h.size(), 0), passDV(live.v.size(), 0);
  int stamp = 0;
  size_t nextFresh = 0;
  std::vector<size_t> carried; // positions in `order`
  std::vector<RunSlowBatchedDelta> pendingSync;
  auto applySync = [&](int t, const std::vector<RunSlowBatchedDelta> &ds) {
    for (const RunSlowBatchedDelta &dl : ds) {
      for (const ChargeRecord &c : dl.oldC) {
        undoCharge(g, *rep[t], c);
      }
      for (const ChargeRecord &c : dl.newC) {
        addCharge2D(g, *rep[t], c);
      }
    }
  };
  runSlowBatchedPart4<Out, Task, Save>(g, nets, order, live, B, outs, task, save, weight, readBox, needs, needK, br, dirtyTile, T, rep, regs, dirtyH, dirtyV, dStampH, dStampV, passDH, passDV, stamp, nextFresh, carried, pendingSync, applySync);
  runSlowBatchedPart5(br);
  return br;
}

// pd37route: the thread count (PD37ROUTE_THREADS) and a fixed pool of
// workers. run(n, f) calls f(i) for every i in [0, n), on the pool and the
// calling thread, and returns when all calls have returned; f must not
// depend on which thread runs it or in what order.
int gThreads = 1;

class WorkerPool {
public:
  explicit WorkerPool(int n) : n_(std::max(1, n)) {
    for (int t = 1; t < n_; ++t) {
      workers_.emplace_back([this] { loop(); });
    }
  }
  ~WorkerPool() {
    {
      std::lock_guard<std::mutex> lk(m_);
      stop_ = true;
      ++gen_;
    }
    cv_.notify_all();
    for (std::thread &w : workers_) {
      w.join();
    }
  }
  int size() const { return n_; }
  // pd39route (Part 127): one caller at a time. A second caller (another
  // thread, or a task already running on the pool) runs its calls inline
  // instead -- results never depend on which thread runs what.
  void run(size_t n, const std::function<void(size_t)> &f) {
    if (!tryRun(n, f, kChunk)) {
      for (size_t i = 0; i < n; ++i) {
        f(i);
      }
    }
  }
  // Calls f(i) for every i in [0, n), handing out `chunk` indices at a
  // time; false (nothing run) if the pool is already in use.
  bool tryRun(size_t n, const std::function<void(size_t)> &f, size_t chunk) {
    bool idle = false;
    if (!busy_.compare_exchange_strong(idle, true)) {
      return false;
    }
    if (n_ <= 1 || n < 2) {
      for (size_t i = 0; i < n; ++i) {
        f(i);
      }
      busy_.store(false);
      return true;
    }
    {
      std::lock_guard<std::mutex> lk(m_);
      f_ = &f;
      total_ = n;
      chunk_ = std::max<size_t>(1, chunk);
      next_.store(0);
      active_ = n_ - 1;
      ++gen_;
    }
    cv_.notify_all();
    work();
    {
      std::unique_lock<std::mutex> lk(m_);
      done_.wait(lk, [&] { return active_ == 0; });
      f_ = nullptr;
    }
    busy_.store(false);
    return true;
  }

private:
  static constexpr size_t kChunk = 8;
  void work() {
    const size_t chunk = chunk_;
    while (true) {
      size_t b = next_.fetch_add(chunk);
      if (b >= total_) {
        return;
      }
      size_t e = std::min(total_, b + chunk);
      for (size_t i = b; i < e; ++i) {
        (*f_)(i);
      }
    }
  }
  void loop() {
    unsigned long seen = 0;
    while (true) {
      {
        std::unique_lock<std::mutex> lk(m_);
        cv_.wait(lk, [&] { return gen_ != seen; });
        seen = gen_;
        if (stop_) {
          return;
        }
      }
      work();
      {
        std::lock_guard<std::mutex> lk(m_);
        if (--active_ == 0) {
          done_.notify_one();
        }
      }
    }
  }
  int n_;
  std::vector<std::thread> workers_;
  std::mutex m_;
  std::condition_variable cv_, done_;
  const std::function<void(size_t)> *f_ = nullptr;
  size_t total_ = 0;
  size_t chunk_ = kChunk;
  std::atomic<bool> busy_{false};
  std::atomic<size_t> next_{0};
  int active_ = 0;
  unsigned long gen_ = 0;
  bool stop_ = false;
};

WorkerPool &workerPool() {
  static std::unique_ptr<WorkerPool> pool;
  if (!pool || pool->size() != std::max(1, gThreads)) {
    pool = std::make_unique<WorkerPool>(gThreads);
  }
  return *pool;
}

// pd39route (Part 127): f(t) for t in [0, T), all T at once -- on the
// persistent pool when it has T workers and is free (every production call:
// T = PD37ROUTE_THREADS), else on T fresh threads as before (self-tests that
// choose their own count; a pool already busy on another thread). Instruments
// (Part 126) counted 1147 thread creations in 20 s of a fast08 run when every
// batch started its own.
void runOnThreads(int T, const std::function<void(size_t)> &f) {
  if (T <= 1) {
    if (T == 1) {
      f(0);
    }
    return;
  }
  if (gThreads == T && workerPool().tryRun(static_cast<size_t>(T), f, 1)) {
    return;
  }
  std::vector<std::thread> th;
  for (int t = 1; t < T; ++t) {
    th.emplace_back(f, static_cast<size_t>(t));
  }
  f(0);
  for (std::thread &x : th) {
    x.join();
  }
}

// pd37route, self-tests only: every net in one batch, run sequentially in
// reverse -- an order that ignores overlap, to prove a fixture depends on it.
bool gCommuteTestIgnoreOverlap = false;

// pd37route: a net's box, in tiles (inclusive), and the commuting batches.
// gCommuteCell: the coarse cell, in tiles, overlap is tested on.
int gCommuteCell = 4; // PD37ROUTE_CELL
// pd39route (Part 132): PD39ROUTE_LA_CRIT (below) -- critical path first.
// pd39route (Part 129): PD39ROUTE_LA_CELL, the cell (tiles) of layer
// assignment's round-0 dependency graph only; 0 = PD37ROUTE_CELL. A pure
// schedule setting -- a coarser cell only adds dependencies, and the routes
// are the same under any graph that orders every overlapping pair.
int gLaCell = 0;
// pd39route (Part 132): PD39ROUTE_LA_CRIT=1 runs layer assignment's round-0
// graph critical path first, each net's work estimated as 1 + its pins +
// its 2D route's tile edges. 0 (default) = lowest position first. A pure
// schedule setting, like PD39ROUTE_LA_CELL.
int gLaCrit = 0;

// pd38route: PD38ROUTE_SLOW_SPREAD. The escalated nets, reordered so that
// consecutive positions come from different tiles of `tile` x `tile`
// GCells (by route-box center): round-robin over the non-empty tiles, in
// order of each tile's first net, each tile's nets in their own order.
// Consecutive nets tend to sit together; a batch of them lands on one
// hotspot, every member sees the same overflow at the batch start and
// reroutes, and most collide. Spread out, a batch's members rarely
// overlap, and a hotspot's nets fall in successive batches, each seeing
// the clearing the earlier ones did.
std::vector<size_t> spreadByTile(const RoutingGrid &g, const std::vector<RoutedNet> &nets,
                                 const std::vector<size_t> &cand, int tile) {
  if (tile <= 0 || cand.size() < 2) {
    return cand;
  }
  const int tx = (g.nx + tile - 1) / tile;
  std::vector<int> slotOf(static_cast<size_t>(tx) * ((g.ny + tile - 1) / tile), -1);
  std::vector<std::vector<size_t>> lists;
  for (size_t i : cand) {
    NetBox b = netBoxOf(g, nets[i]);
    size_t key = static_cast<size_t>((b.y0 + b.y1) / 2 / tile) * tx + (b.x0 + b.x1) / 2 / tile;
    if (slotOf[key] < 0) {
      slotOf[key] = static_cast<int>(lists.size());
      lists.emplace_back();
    }
    lists[slotOf[key]].push_back(i);
  }
  std::vector<size_t> out;
  out.reserve(cand.size());
  for (size_t r = 0; out.size() < cand.size(); ++r) {
    for (const auto &l : lists) {
      if (r < l.size()) {
        out.push_back(l[r]);
      }
    }
  }
  return out;
}

// Part 157 (trace only): one region round replayed through runSlowBatched on copies of the round's start (the
// round's nets and the usage), for batches of 64 and 256 in net order and spread over 64 x 64 tiles (the
// slow tier's fast08 settings). Reports the share carried as conflicts, the search work thrown away on them, the
// replay's wall time on gThreads threads, and the overflow the batched round would end at -- against which the
// sequential round's own line (printed after it) compares. The calling thread's search counters and trace are
// restored, so the stage's work-gated stops see exactly the sequential work.
void regionA1Replay(const RoutingGrid &g, const std::vector<RoutedNet> &nets, const std::vector<size_t> &list,
                    const Usage &usage, Prices &prices, const LayerPlan &lp, int margin, const TileBox *box,
                    bool pieces, int round) {
  if (list.empty()) {
    return;
  }
  std::vector<RoutedNet> sub;
  sub.reserve(list.size());
  for (size_t i : list) {
    sub.push_back(nets[i]);
  }
  std::vector<size_t> netOrder(sub.size());
  for (size_t k = 0; k < sub.size(); ++k) {
    netOrder[k] = k;
  }
  const std::vector<size_t> spread = spreadByTile(g, sub, netOrder, 64);
  const long long popsSaved = gSearchPops;
  const SearchTraceStats traceSaved = gSearchTrace;
  const long long before = totalOverflow(g, usage);
  struct A1Out {
    int ok = 0;
  };
  for (size_t B : {size_t(64), size_t(256)}) {
    for (int sp = 0; sp < 2; ++sp) {
      std::vector<RoutedNet> work = sub;
      Usage live = usage;
      std::vector<A1Out> outs;
      const auto t0 = std::chrono::steady_clock::now();
      SlowBatchReport br = runSlowBatched(
          g, work, sp ? spread : netOrder, live, gThreads, B, outs,
          [&](Usage &u, SearchRegion &reg, RoutedNet &rn, A1Out &o) {
            gA1Dry = true;
            bool done = false;
            if (pieces) {
              done = rerouteNetPieces(g, u, prices, lp, reg, rn, margin, AcceptMode::kKeep, box).ok;
            }
            if (!done) {
              rn.boxMargin = margin;
              routeNetSlowMSMV(g, prices, u, lp, reg, 0.0, rn);
            }
            gA1Dry = false;
            o.ok = 1;
          },
          [](size_t) {});
      const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      const long long wasted = br.popsAll - (gSearchPops - popsSaved);
      gSearchPops = popsSaved;
      std::cerr << "region A1 round " << round << " batched B " << B << (sp ? " spread 64" : " net order") << ": "
                << sub.size() << " nets, " << br.batches << " batches, committed " << br.committed << ", unchanged "
                << br.unchanged << ", carried " << br.carried << " ("
                << 100.0 * double(br.carried) / double(sub.size()) << "% of nets), search pops " << br.popsAll
                << " (thrown away on carried searches " << 100.0 * double(wasted) / double(std::max(1LL, br.popsAll))
                << "%), " << secs << " s on " << gThreads << " threads, overflow " << before << " -> "
                << totalOverflow(g, live) << "\n";
    }
  }
  gSearchPops = popsSaved;
  gSearchTrace = traceSaved;
}

RegionBatchStats regionBatchedRound(const RoutingGrid &g, std::vector<RoutedNet> &nets, const std::vector<size_t> &list,
                                    Usage &usage, Prices &prices, const LayerPlan &lp, int margin, const TileBox *box,
                                    bool pieces, int round, int B, int spread, bool boxRule) {
  RegionBatchStats st;
  if (list.empty()) {
    return st;
  }
  const std::vector<size_t> order = spread > 0 ? spreadByTile(g, nets, list, spread) : list;
  std::vector<NetBox> readBox; // Part 160: what each net's reroute can read -- its box plus the search margin
  std::vector<double> weight;  // Part 164: its area, the work estimate that starts the biggest searches first
  for (size_t i : order) {
    NetBox b = netBoxOf(g, nets[i]);
    b.x0 = std::max(0, b.x0 - margin);
    b.y0 = std::max(0, b.y0 - margin);
    b.x1 = std::min(g.nx - 1, b.x1 + margin);
    b.y1 = std::min(g.ny - 1, b.y1 + margin);
    weight.push_back(static_cast<double>(b.x1 - b.x0 + 1) * (b.y1 - b.y0 + 1));
    if (boxRule) {
      readBox.push_back(b);
    }
  }
  struct Out {
    int rerouted = 0;
  };
  std::vector<Out> outs;
  st.threads = batchThreads();
  SlowBatchReport br = runSlowBatched(
      g, nets, order, usage, st.threads, static_cast<size_t>(B), outs,
      [&](Usage &u, SearchRegion &reg, RoutedNet &rn, Out &o) {
        if (round > 0 && !netOverflowed(g, u, rn)) { // as the sequential loop: no longer overflowed, left alone
          return;
        }
        bool done = false;
        struct Mark { // Part 197 (trace)
          Mark() { gRegionTaskHere = true; }
          ~Mark() { gRegionTaskHere = false; }
        } mark;
        if (pieces) {
          const PieceStats ps = rerouteNetPieces(g, u, prices, lp, reg, rn, margin, AcceptMode::kKeep, box);
          if (ps.ok) {
            o.rerouted = ps.pieces;
            done = true;
          }
        }
        if (!done) {
          rn.boxMargin = margin;
          routeNetSlowMSMV(g, prices, u, lp, reg, 0.0, rn);
          o.rerouted = 1;
        }
      },
      [](size_t) {}, gSlowBatchLpt ? &weight : nullptr, boxRule ? &readBox : nullptr);
  for (const Out &o : outs) {
    st.rerouted += o.rerouted;
  }
  st.batches = br.batches;
  st.committed = br.committed;
  st.unchanged = br.unchanged;
  st.carried = br.carried;
  st.searchS = br.searchS;
  st.commitS = br.commitS;
  st.syncS = br.syncS;
  st.taskS = br.taskS;
  st.longestS = br.longestS;
  return st;
}

// Batches of positions 0..boxes.size()-1, taken in order: each position goes
// in the first batch after the last batch holding an earlier position whose
// box shares a coarse cell (cell x cell tiles) with its own. Positions in
// one batch have disjoint boxes; overlapping positions keep their order.
std::vector<std::vector<size_t>> commutingBatches(const std::vector<NetBox> &boxes, int nx, int ny, int cell) {
  const int cw = (nx + cell - 1) / cell, ch = (ny + cell - 1) / cell;
  std::vector<int> last(static_cast<size_t>(cw) * ch, -1);
  std::vector<std::vector<size_t>> batches;
  for (size_t k = 0; k < boxes.size(); ++k) {
    const NetBox &bx = boxes[k];
    int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(nx - 1, bx.x1) / cell;
    int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(ny - 1, bx.y1) / cell;
    int b = 0;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        b = std::max(b, last[static_cast<size_t>(cy) * cw + cx] + 1);
      }
    }
    if (static_cast<size_t>(b) == batches.size()) {
      batches.emplace_back();
    }
    batches[b].push_back(k);
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        last[static_cast<size_t>(cy) * cw + cx] = b;
      }
    }
  }
  return batches;
}

// pd37route: the commuting order as a dependency graph instead of batch
// barriers. Position k depends on the last earlier position to cover each
// coarse cell of its box (so, transitively, on every earlier overlapping
// position); f(k) runs once all of those have finished, on any of the
// pool's threads, so a long net holds back only the nets that overlap it.
// Every position sees exactly what it would have in sequential order.
// Returns the number of dependency edges.
// pd37route: position k's coarse cells come from cellsOf(k, out) -- called
// once per position, in order, while the graph is built, so no position's
// list is kept (a die-spanning box covers tens of thousands of cells).
using CellsOfFn = std::function<void(size_t, std::vector<uint32_t> &)>;
size_t runCommutingDagFn(size_t n, size_t nCells, const CellsOfFn &cellsOf, int threads,
                         const std::function<void(size_t)> &f,
                         const std::function<double(size_t)> *weight = nullptr);
// pd38route: the graph built once and run any number of times (the 3D
// passes run the same positions; a box only shrinks when its net is
// rerouted, so the first pass's graph orders every pair that can overlap
// later -- more edges than needed, never fewer).
struct CommutingDagPlan {
  size_t n = 0, edges = 0;
  std::vector<uint32_t> succStart, succ, indeg;
  // pd39route (Part 132): when set, each position's bottom level -- its own
  // estimated work plus the longest estimated chain of work after it -- and
  // the scheduler runs the ready position with the largest first (critical
  // path first), not the lowest. Order only: the routes are the same.
  std::vector<float> prio;
};
CommutingDagPlan buildCommutingDag(size_t n, size_t nCells, const CellsOfFn &cellsOf);
void setCriticalPathPriority(CommutingDagPlan &plan, const std::function<double(size_t)> &weight);
void runCommutingDagPlan(const CommutingDagPlan &plan, int threads, const std::function<void(size_t)> &f);

size_t runCommutingDag(const std::vector<NetBox> &boxes, int nx, int ny, int cell, int threads,
                       const std::function<void(size_t)> &f) {
  const int cw = (nx + cell - 1) / cell, ch = (ny + cell - 1) / cell;
  return runCommutingDagFn(
      boxes.size(), static_cast<size_t>(cw) * ch,
      [&](size_t k, std::vector<uint32_t> &out) {
        const NetBox &bx = boxes[k];
        int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(nx - 1, bx.x1) / cell;
        int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(ny - 1, bx.y1) / cell;
        for (int cy = cy0; cy <= cy1; ++cy) {
          for (int cx = cx0; cx <= cx1; ++cx) {
            out.push_back(static_cast<uint32_t>(cy * cw + cx));
          }
        }
      },
      threads, f);
}

// The graph: position k depends on the last earlier position listing each
// of its cells (duplicates in a list are harmless).
size_t runCommutingDagFn(size_t n, size_t nCells, const CellsOfFn &cellsOf, int threads,
                         const std::function<void(size_t)> &f, const std::function<double(size_t)> *weight) {
  CommutingDagPlan plan = buildCommutingDag(n, nCells, cellsOf);
  if (weight) {
    setCriticalPathPriority(plan, *weight);
  }
  runCommutingDagPlan(plan, threads, f);
  return plan.edges;
}

// pd39route (Part 132): bottom levels, latest position first (every edge
// runs from a lower position to a higher one).
void setCriticalPathPriority(CommutingDagPlan &plan, const std::function<double(size_t)> &weight) {
  const size_t n = plan.n;
  std::vector<double> bl(n, 0.0);
  for (size_t k = n; k-- > 0;) {
    double after = 0;
    for (uint32_t e = plan.succStart[k]; e < plan.succStart[k + 1]; ++e) {
      after = std::max(after, bl[plan.succ[e]]);
    }
    bl[k] = std::max(0.0, weight(k)) + after;
  }
  plan.prio.assign(bl.begin(), bl.end());
}

// pd39route (Part 132): the scheduler's ready order. With priorities, the
// largest bottom level first, ties to the lower position; without, the
// lowest position first (pd37route's order).
struct DagReadyOrder {
  const float *prio = nullptr;
  bool operator()(uint32_t a, uint32_t b) const { // true: a runs after b
    if (prio && prio[a] != prio[b]) {
      return prio[a] < prio[b];
    }
    return a > b;
  }
};

// pd39route (Part 132), PD37ROUTE_BATCH_TRACE only: list scheduling replayed
// on measured task times -- `threads` workers, each idle one taking the best
// ready position under `order` -- so schedules can be compared free of the
// machine's other load. Returns the simulated finish time.
double simulateDagSchedule(const CommutingDagPlan &plan, const std::vector<float> &taskTime, int threads,
                           const DagReadyOrder &order, std::vector<double> *busyTime = nullptr) {
  const size_t n = plan.n;
  std::vector<uint32_t> waiting(plan.indeg.begin(), plan.indeg.end());
  std::priority_queue<uint32_t, std::vector<uint32_t>, DagReadyOrder> ready(order);
  for (size_t k = 0; k < n; ++k) {
    if (waiting[k] == 0) {
      ready.push(static_cast<uint32_t>(k));
    }
  }
  using Ev = std::pair<double, uint32_t>; // (finish time, position)
  std::priority_queue<Ev, std::vector<Ev>, std::greater<Ev>> running;
  double now = 0;
  int idle = std::max(1, threads);
  size_t done = 0;
  while (done < n) {
    while (idle > 0 && !ready.empty()) {
      uint32_t k = ready.top();
      ready.pop();
      running.push({now + taskTime[k], k});
      --idle;
    }
    if (running.empty()) {
      break; // unreachable for a valid graph
    }
    Ev ev = running.top();
    running.pop();
    if (busyTime) { // time spent with each number of busy workers
      busyTime->resize(static_cast<size_t>(std::max(1, threads)) + 1, 0.0);
      (*busyTime)[running.size() + 1] += ev.first - now;
    }
    now = ev.first;
    ++idle;
    ++done;
    for (uint32_t e = plan.succStart[ev.second]; e < plan.succStart[ev.second + 1]; ++e) {
      if (--waiting[plan.succ[e]] == 0) {
        ready.push(plan.succ[e]);
      }
    }
  }
  return now;
}

CommutingDagPlan buildCommutingDag(size_t n, size_t nCells, const CellsOfFn &cellsOf) {
  const auto tBuild0 = std::chrono::steady_clock::now(); // pd38route: PD37ROUTE_BATCH_TRACE timing
  std::vector<int64_t> last(nCells, -1);
  std::vector<uint32_t> predStart(n + 1, 0);
  std::vector<uint32_t> pred;
  std::vector<uint32_t> mine, cellsK;
  for (size_t k = 0; k < n; ++k) {
    mine.clear();
    cellsK.clear();
    cellsOf(k, cellsK);
    for (uint32_t c : cellsK) {
      int64_t &l = last[c];
      if (l >= 0 && static_cast<size_t>(l) != k) {
        mine.push_back(static_cast<uint32_t>(l));
      }
      l = static_cast<int64_t>(k);
    }
    std::sort(mine.begin(), mine.end());
    mine.erase(std::unique(mine.begin(), mine.end()), mine.end());
    pred.insert(pred.end(), mine.begin(), mine.end());
    predStart[k + 1] = static_cast<uint32_t>(pred.size());
  }
  std::vector<int64_t>().swap(last);
  // PD37ROUTE_BATCH_TRACE=1: the longest dependency chain (positions) --
  // the speedup's ceiling is n / chain at equal work. Diagnostics only.
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::vector<uint32_t> depth(n, 1);
    uint32_t longest = n ? 1 : 0;
    for (size_t k = 0; k < n; ++k) {
      for (uint32_t e = predStart[k]; e < predStart[k + 1]; ++e) {
        depth[k] = std::max(depth[k], depth[pred[e]] + 1);
      }
      longest = std::max(longest, depth[k]);
    }
    std::cerr << "dependency graph: " << n << " positions, " << pred.size() << " edges, longest chain " << longest
              << " (n / chain " << (longest ? static_cast<double>(n) / longest : 0.0) << ")\n";
  }
  // successors (CSR) and remaining-dependency counts
  std::vector<uint32_t> succStart(n + 1, 0), succ(pred.size());
  for (uint32_t p : pred) {
    ++succStart[p + 1];
  }
  for (size_t k = 0; k < n; ++k) {
    succStart[k + 1] += succStart[k];
  }
  {
    std::vector<uint32_t> fill(succStart.begin(), succStart.end() - 1);
    for (size_t k = 0; k < n; ++k) {
      for (uint32_t e = predStart[k]; e < predStart[k + 1]; ++e) {
        succ[fill[pred[e]]++] = static_cast<uint32_t>(k);
      }
    }
  }
  CommutingDagPlan plan;
  plan.n = n;
  plan.edges = pred.size();
  plan.indeg.resize(n);
  for (size_t k = 0; k < n; ++k) {
    plan.indeg[k] = predStart[k + 1] - predStart[k];
  }
  plan.succStart = std::move(succStart);
  plan.succ = std::move(succ);
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::cerr << "dependency graph: build "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - tBuild0).count() << " s\n";
  }
  return plan;
}

// runCommutingDagPlan, part 1: the next statements of the test
template <class T0, class T1, class T2> void runCommutingDagPlanPart1(T0 &plan, T1 &n, T2 &waiting) {
  for (size_t k = 0; k < n; ++k) {
    waiting[k].store(plan.indeg[k], std::memory_order_relaxed);
  }
}

// runCommutingDagPlan, part 2: the next statements of the test
template <class T0, class T1, class T2> void runCommutingDagPlanPart2(T0 &n, T1 &waiting, T2 &ready) {
  for (size_t k = 0; k < n; ++k) {
    if (waiting[k].load(std::memory_order_relaxed) == 0) {
      ready.push(static_cast<uint32_t>(k));
    }
  }
}

/// A worker with no task in hand waits for one: spins briefly, then sleeps on the condition variable until a position is ready
/// or the plan is done. Takes the most urgent ready position into k; false when the plan is done and nothing is ready.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10,
          class T11, class T12, class T13, class T14, class T15>
static bool runCommutingDagPlanAwait(T0 &dagTrace, T1 &statNow, T2 &readyN, T3 &finished, T4 &m, T5 &ready, T6 &done, T7 &n,
                                     T8 &sleepers, T9 &cv, T10 &nSleeps, T11 &tWait, T12 &k, T13 &topPrio, T14 &topOf,
                                     T15 &nQueued) {
  const auto w0 = statNow();
  for (int spin = 0;
       spin < 4000 && readyN.load(std::memory_order_acquire) == 0 && !finished.load(std::memory_order_acquire); ++spin) {
    std::this_thread::yield();
  }
  std::unique_lock<std::mutex> lk(m);
  while (ready.empty() && done.load(std::memory_order_acquire) < n) {
    ++sleepers;
    if (dagTrace) {
      ++nSleeps;
    }
    cv.wait(lk);
    --sleepers;
  }
  if (dagTrace) {
    tWait += std::chrono::duration<double>(std::chrono::steady_clock::now() - w0).count();
  }
  if (ready.empty()) {
    return false;
  }
  k = ready.top();
  ready.pop();
  topPrio.store(topOf(), std::memory_order_relaxed);
  readyN.fetch_sub(1, std::memory_order_release);
  if (dagTrace) {
    ++nQueued;
  }
  return true;
}

/// Removes and returns the best of the positions this task freed (the lowest, or with priorities the most urgent); the rest stay.
template <class T0, class T1>
static uint32_t runCommutingDagPlanTakeBest(T0 &freed, T1 &better) {
  size_t lo = 0;
  for (size_t j = 1; j < freed.size(); ++j) {
    if (better(freed[lo], freed[j])) {
      lo = j;
    }
  }
  const uint32_t best = freed[lo];
  freed[lo] = freed.back();
  freed.pop_back();
  return best;
}

/// Under the lock: queues the positions this task freed (the kept one first swaps with a more urgent queued one when swapTop),
/// refreshes the top priority and the ready count, marks the plan finished after the last task, and says how many sleepers
/// to wake (asleep = the sleepers, read under the lock; wake = how many of them there is work for).
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10,
          class T11, class T12, class T13, class T14>
static void runCommutingDagPlanPublish(T0 &m, T1 &freed, T2 &swapTop, T3 &last, T4 &ready, T5 &better, T6 &k, T7 &prio,
                                       T8 &topPrio, T9 &topOf, T10 &readyN, T11 &finished, T12 &sleepers, T13 &asleep,
                                       T14 &wake) {
  std::lock_guard<std::mutex> lk(m);
  for (uint32_t s2 : freed) {
    ready.push(s2);
  }
  if (swapTop && !ready.empty() && better(k, ready.top())) {
    ready.push(k);
    k = ready.top();
    ready.pop();
  }
  if (prio) {
    topPrio.store(topOf(), std::memory_order_relaxed);
  }
  readyN.fetch_add(freed.size(), std::memory_order_release);
  if (last) {
    finished.store(true, std::memory_order_release);
  }
  asleep = sleepers; // pd39route (Part 127): read under the lock (ThreadSanitizer: it was read after)
  wake = std::min<int>(asleep, static_cast<int>(freed.size()));
  if (last) {
    wake = asleep;
  }
}

// runCommutingDagPlanLambdaWorker: the body of the helper worker of runCommutingDagPlan.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23> auto runCommutingDagPlanLambdaWorker(T0 &f, T1 &n, T2 &succStart, T3 &succ, T4 &waiting, T5 &prio, T6 &better, T7 &ready, T8 &topOf, T9 &topPrio, T10 &m, T11 &cv, T12 &done, T13 &sleepers, T14 &readyN, T15 &finished, T16 &dagTrace, T17 &statM, T18 &taskTime, T19 &sWork, T20 &sWait, T21 &sQueued, T22 &sDirect, T23 &sSleeps) {
  bool have = false;
  uint32_t k = 0;
  std::vector<uint32_t> freed;
  double tWork = 0, tWait = 0;
  size_t nQueued = 0, nDirect = 0, nSleeps = 0;
  auto statNow = [&]() { return dagTrace ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point(); };
  struct Flush { std::function<void()> f; ~Flush() { guardedFlush(f, "a slow-tier worker's counters"); }
  } flush{[&]() {
    if (!dagTrace) {
      return;
    }
    std::lock_guard<std::mutex> lk(statM);
    sWork += tWork;
    sWait += tWait;
    sQueued += nQueued;
    sDirect += nDirect;
    sSleeps += nSleeps;
  }};
  while (true) {
    if (have && dagTrace) {
      ++nDirect;
    }
    if (!have) {
      if (!runCommutingDagPlanAwait(dagTrace, statNow, readyN, finished, m, ready, done, n, sleepers, cv, nSleeps, tWait,
                                    k, topPrio, topOf, nQueued)) {
        return; // done == n
      }
      have = true;
    }
    const auto f0 = statNow();
    f(k);
    if (dagTrace) {
      double d = std::chrono::duration<double>(std::chrono::steady_clock::now() - f0).count();
      tWork += d;
      taskTime[k] = static_cast<float>(d);
    }
    have = false;
    freed.clear();
    for (uint32_t e = succStart[k]; e < succStart[k + 1]; ++e) {
      if (waiting[succ[e]].fetch_sub(1, std::memory_order_acq_rel) == 1) {
        freed.push_back(succ[e]);
      }
    }
    // keep the best freed position for this thread (the lowest, or with
    // priorities the most urgent); queue the rest
    if (!freed.empty()) {
      k = runCommutingDagPlanTakeBest(freed, better);
      have = true;
    }
    // Part 132: a queued position more urgent than the kept one runs
    // first; the kept one goes to the queue.
    const bool swapTop = prio && have && prio[k] < topPrio.load(std::memory_order_relaxed);
    int wake = 0, asleep = 0;
    // pd38route: a task that frees nothing beyond the one this thread
    // keeps needs no lock (most do); sleepers recheck `done` under the
    // lock, and the last task takes it to wake them.
    const bool last = done.fetch_add(1, std::memory_order_acq_rel) + 1 == n;
    if (!freed.empty() || last || swapTop) {
      runCommutingDagPlanPublish(m, freed, swapTop, last, ready, better, k, prio, topPrio, topOf, readyN, finished,
                                 sleepers, asleep, wake);
    }
    if (wake >= asleep && wake > 0) {
      cv.notify_all();
    } else {
      for (int w = 0; w < wake; ++w) {
        cv.notify_one();
      }
    }
  }
}

// runCommutingDagPlan, part 3: the next statements of the test
template <class T0, class T1> void runCommutingDagPlanPart3(T0 &threads, T1 &worker) {
  runOnThreads(std::max(1, threads), [&](size_t) { worker(); }); // pd39route (Part 127): the pool
}

// runCommutingDagPlanPart4Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runCommutingDagPlanPart4CasePart1(T0 &sWork, T1 &sWait, T2 &sQueued, T3 &sDirect, T4 &sSleeps) {
  std::cerr << "dependency graph: workers' task time " << sWork << " s, waiting " << sWait << " s ("
            << sSleeps << " sleeps); tasks from the queue " << sQueued << ", handed on directly " << sDirect << "\n";
}

// runCommutingDagPlanPart4Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void runCommutingDagPlanPart4CasePart2(T0 &threads, T1 &n, T2 &succStart, T3 &succ, T4 &taskTime, T5 &sWork, T6 &start, T7 &from, T8 &cp, T9 &cpEnd) {
  for (size_t k = 0; k < n; ++k) {
    double fin = start[k] + taskTime[k];
    if (fin > cp) {
      cp = fin;
      cpEnd = k;
    }
    for (uint32_t e = succStart[k]; e < succStart[k + 1]; ++e) {
      if (fin > start[succ[e]]) {
        start[succ[e]] = fin;
        from[succ[e]] = static_cast<int64_t>(k);
      }
    }
  }
  { // Part 132: what the critical path is made of
    std::vector<float> onPath;
    for (int64_t k = static_cast<int64_t>(cpEnd); k >= 0 && n; k = from[static_cast<size_t>(k)]) {
      onPath.push_back(taskTime[static_cast<size_t>(k)]);
    }
    std::sort(onPath.begin(), onPath.end(), std::greater<float>());
    double big[3] = {0, 0, 0}; // time in path tasks >= 1 ms, 10 ms, 100 ms
    size_t bigN[3] = {0, 0, 0};
    for (float t : onPath) {
      for (int b = 0; b < 3; ++b) {
        if (t >= (b == 0 ? 1e-3f : b == 1 ? 1e-2f : 1e-1f)) {
          big[b] += t, ++bigN[b];
        }
      }
    }
    std::cerr << "dependency graph: critical path " << onPath.size() << " positions; in tasks >= 1 ms " << big[0]
              << " s (" << bigN[0] << "), >= 10 ms " << big[1] << " s (" << bigN[1] << "), >= 100 ms " << big[2]
              << " s (" << bigN[2] << "); longest";
    for (size_t j = 0; j < std::min<size_t>(5, onPath.size()); ++j) {
      std::cerr << " " << onPath[j];
    }
    std::cerr << " s\n";
    std::vector<float> all(taskTime);
    std::sort(all.begin(), all.end(), std::greater<float>());
    double top = 0;
    for (size_t j = 0; j < std::min<size_t>(100, all.size()); ++j) {
      top += all[j];
    }
    std::cerr << "dependency graph: longest 100 tasks " << top << " s of " << sWork << " s; longest";
    for (size_t j = 0; j < std::min<size_t>(5, all.size()); ++j) {
      std::cerr << " " << all[j];
    }
    std::cerr << " s\n";
  }
  std::cerr << "dependency graph: time-weighted critical path " << cp << " s (ends at position " << cpEnd << " of " << n
            << "); work / threads " << sWork / std::max(1, threads) << " s\n";
}

// runCommutingDagPlanPart4Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void runCommutingDagPlanPart4CasePart3(T0 &plan, T1 &threads, T2 &n, T3 &prio, T4 &taskTime) {
  {
    CommutingDagPlan oracle;
    oracle.n = n;
    oracle.succStart = plan.succStart;
    oracle.succ = plan.succ;
    oracle.indeg = plan.indeg;
    setCriticalPathPriority(oracle, [&](size_t k) { return static_cast<double>(taskTime[k]); });
    const int T = std::max(1, threads);
    std::cerr << "dependency graph: simulated schedule on " << T << " threads -- lowest position first "
              << simulateDagSchedule(plan, taskTime, T, DagReadyOrder{nullptr}) << " s";
    if (prio) {
      std::cerr << ", estimated critical path first " << simulateDagSchedule(plan, taskTime, T, DagReadyOrder{prio})
                << " s";
    }
    std::vector<double> busy;
    std::cerr << ", measured critical path first "
              << simulateDagSchedule(oracle, taskTime, T, DagReadyOrder{oracle.prio.data()}, &busy) << " s\n";
    std::cerr << "dependency graph: that schedule's time with 1.." << T << " workers busy:";
    for (size_t b = 1; b < busy.size(); ++b) {
      std::cerr << " " << busy[b];
    }
    std::cerr << " s\n";
    if (prio) { // Pearson correlation of log bottom levels, estimated vs measured
      double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
      size_t m2 = 0;
      for (size_t k = 0; k < n; ++k) {
        if (prio[k] > 0 && oracle.prio[k] > 0) {
          double x = std::log(prio[k]), y = std::log(oracle.prio[k]);
          sx += x, sy += y, sxx += x * x, syy += y * y, sxy += x * y, ++m2;
        }
      }
      double cov = sxy - sx * sy / std::max<size_t>(1, m2), vx = sxx - sx * sx / std::max<size_t>(1, m2),
             vy = syy - sy * sy / std::max<size_t>(1, m2);
      std::cerr << "dependency graph: log bottom level, estimated vs measured: correlation "
                << (vx > 0 && vy > 0 ? cov / std::sqrt(vx * vy) : 0.0) << " over " << m2 << " positions\n";
    }
  }
}

// runCommutingDagPlanPart4Case: the body of a branch of runCommutingDagPlanPart4.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void runCommutingDagPlanPart4Case(T0 &plan, T1 &threads, T2 &n, T3 &succStart, T4 &succ, T5 &prio, T6 &taskTime, T7 &sWork, T8 &sWait, T9 &sQueued, T10 &sDirect, T11 &sSleeps) {
  runCommutingDagPlanPart4CasePart1(sWork, sWait, sQueued, sDirect, sSleeps);
  std::vector<double> start(n, 0.0);
  std::vector<int64_t> from(n, -1); // Part 132: the path's previous position
  double cp = 0;
  size_t cpEnd = 0;
  runCommutingDagPlanPart4CasePart2(threads, n, succStart, succ, taskTime, sWork, start, from, cp, cpEnd);
  runCommutingDagPlanPart4CasePart3(plan, threads, n, prio, taskTime);
}

// runCommutingDagPlan, part 4: The time-weighted longest path: no schedule on any number of threads
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void runCommutingDagPlanPart4(T0 &plan, T1 &threads, T2 &n, T3 &succStart, T4 &succ, T5 &prio, T6 &dagTrace, T7 &taskTime, T8 &sWork, T9 &sWait, T10 &sQueued, T11 &sDirect, T12 &sSleeps) {
  if (dagTrace) {
    runCommutingDagPlanPart4Case(plan, threads, n, succStart, succ, prio, taskTime, sWork, sWait, sQueued, sDirect, sSleeps);
  }
}

// runCommutingDagPlan, part 5: the next statements of the test
template <class T0> void runCommutingDagPlanPart5(T0 &tRun0) {
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::cerr << "dependency graph: run " << std::chrono::duration<double>(std::chrono::steady_clock::now() - tRun0).count()
              << " s\n";
  }
}

void runCommutingDagPlan(const CommutingDagPlan &plan, int threads, const std::function<void(size_t)> &f) {
  const size_t n = plan.n;
  const std::vector<uint32_t> &succStart = plan.succStart, &succ = plan.succ;
  std::vector<std::atomic<uint32_t>> waiting(n);
  runCommutingDagPlanPart1(plan, n, waiting);
  const float *prio = plan.prio.size() == n && n ? plan.prio.data() : nullptr;
  const DagReadyOrder better{prio};
  std::priority_queue<uint32_t, std::vector<uint32_t>, DagReadyOrder> ready(better);
  runCommutingDagPlanPart2(n, waiting, ready);
  auto topOf = [&]() { return prio && !ready.empty() ? prio[ready.top()] : -1.0f; };
  std::atomic<float> topPrio{topOf()};
  std::mutex m;
  std::condition_variable cv;
  std::atomic<size_t> done{0}; // pd38route: atomic; the lock is taken only to queue or to finish
  int sleepers = 0;          // under m
  std::atomic<size_t> readyN{ready.size()};
  std::atomic<bool> finished{n == 0};
  const bool dagTrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  std::mutex statM;
  std::vector<float> taskTime(dagTrace ? n : 0); // per position, for the critical path
  double sWork = 0, sWait = 0;
  size_t sQueued = 0, sDirect = 0, sSleeps = 0;
  auto worker = [&]() { return runCommutingDagPlanLambdaWorker(f, n, succStart, succ, waiting, prio, better, ready, topOf, topPrio, m, cv, done, sleepers, readyN, finished, dagTrace, statM, taskTime, sWork, sWait, sQueued, sDirect, sSleeps); };
  const auto tRun0 = std::chrono::steady_clock::now();
  runCommutingDagPlanPart3(threads, worker);
  runCommutingDagPlanPart4(plan, threads, n, succStart, succ, prio, dagTrace, taskTime, sWork, sWait, sQueued, sDirect, sSleeps);
  runCommutingDagPlanPart5(tRun0);
}

// pd37route: the pattern stage's batch coloring. Pieces (by coarse-cell
// box, in order) go to the first batch none of whose pieces shares a cell
// with them. patternColorFirstFit is pd36route's scan (every batch's
// occupancy grid, first free); patternColorBatches gets the same answer
// from a bitset of occupied batches per cell -- the first zero bit of the
// OR over the piece's cells -- without a grid per batch.
struct PatternCellBox {
  int cx0, cy0, cx1, cy1;
};
std::vector<std::vector<int>> patternColorFirstFit(const std::vector<PatternCellBox> &bx, int cw, int ch) {
  std::vector<std::vector<int>> batches;
  std::vector<std::vector<char>> occ;
  for (size_t j = 0; j < bx.size(); ++j) {
    const PatternCellBox &b = bx[j];
    size_t chosen = batches.size();
    for (size_t bi = 0; bi < batches.size() && chosen == batches.size(); ++bi) {
      bool free = true;
      for (int cy = b.cy0; cy <= b.cy1 && free; ++cy) {
        for (int cx = b.cx0; cx <= b.cx1 && free; ++cx) {
          free = !occ[bi][static_cast<size_t>(cy) * cw + cx];
        }
      }
      if (free) {
        chosen = bi;
      }
    }
    if (chosen == batches.size()) {
      batches.emplace_back();
      occ.emplace_back(static_cast<size_t>(cw) * ch, 0);
    }
    batches[chosen].push_back(static_cast<int>(j));
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        occ[chosen][static_cast<size_t>(cy) * cw + cx] = 1;
      }
    }
  }
  return batches;
}
std::vector<std::vector<int>> patternColorBatches(const std::vector<PatternCellBox> &bx, int cw, int ch) {
  const size_t cells = static_cast<size_t>(cw) * ch;
  size_t W = 4; // words per cell (capacity 64 W batches); doubled as needed
  std::vector<uint64_t> bits(cells * W, 0);
  std::vector<std::vector<int>> batches;
  std::vector<uint64_t> u;
  for (size_t j = 0; j < bx.size(); ++j) {
    const PatternCellBox &b = bx[j];
    const size_t nb = batches.size(), words = nb / 64 + 1;
    u.assign(words, 0);
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        const uint64_t *row = &bits[(static_cast<size_t>(cy) * cw + cx) * W];
        for (size_t w = 0; w < words && w < W; ++w) {
          u[w] |= row[w];
        }
      }
    }
    size_t chosen = nb;
    for (size_t w = 0; w < words; ++w) {
      if (~u[w]) {
        size_t bit = static_cast<size_t>(__builtin_ctzll(~u[w]));
        chosen = std::min(nb, w * 64 + bit);
        break;
      }
    }
    if (chosen == nb) {
      batches.emplace_back();
      if (nb + 1 > W * 64) { // grow every cell's bitset, keeping its bits
        size_t W2 = W * 2;
        std::vector<uint64_t> nbits(cells * W2, 0);
        for (size_t c = 0; c < cells; ++c) {
          std::copy(&bits[c * W], &bits[c * W] + W, &nbits[c * W2]);
        }
        bits.swap(nbits);
        W = W2;
      }
    }
    batches[chosen].push_back(static_cast<int>(j));
    for (int cy = b.cy0; cy <= b.cy1; ++cy) {
      for (int cx = b.cx0; cx <= b.cx1; ++cx) {
        bits[(static_cast<size_t>(cy) * cw + cx) * W + chosen / 64] |= uint64_t(1) << (chosen % 64);
      }
    }
  }
  return batches;
}

// pd38route: PD38ROUTE_FRAMES=<dir> -- frames for a video trace of the run
// (read only: routes are unchanged). Each frame is the 2D congestion map,
// the router's own 2D view: per GCell, the worst of its four 2D edges by
// usage / capacity (layers summed), mean-pooled into blocks so the longer
// side has at most PD38ROUTE_FRAME_SIDE (640) tiles, and the share of each
// block's GCells whose usage changed since the previous frame. File:
// "GRMAP2\0\0", int32 nx, ny, nx*ny float ratio, nx*ny uint8 class (grmap's
// classes), nx*ny float activity in [0, 1]. frames.tsv lists each frame:
// index, file, stage, label, seconds since the start, 2D overflow, changed
// GCells. PD38ROUTE_FRAME_SPLIT (12): pieces of the pattern stage's first
// round per frame (its dependency graph runs in that many consecutive
// slices: a prefix of the order holds every dependency of its positions,
// so the routes are the same).
struct FrameDumper {
  bool on = false;
  std::string dir;
  int side = 640, split = 12, idx = 0;
  int bs = 1, pnx = 0, pny = 0;
  std::chrono::steady_clock::time_point t0;
  std::vector<int64_t> prevSum;
  std::ofstream index;
  // tier 2 channels, per pooled tile (fNNNN.ch beside each frame): vias per GCell, the
  // usage-weighted mean metal layer (1-based), how far that mean moved since the last
  // 3D frame, maze searches covering the tile this round, nets carried (conflicts) here.
  std::vector<float> chVia, chLayer, chShift, chSearch, chConflict;
  std::vector<float> prevLayer; // per GCell
  void ensureCh() {
    if (chVia.empty()) {
      const size_t pn = static_cast<size_t>(pnx) * pny;
      chVia.assign(pn, 0);
      chLayer.assign(pn, 0);
      chShift.assign(pn, 0);
      chSearch.assign(pn, 0);
      chConflict.assign(pn, 0);
    }
  }
  void paint(std::vector<float> &ch, const RoutingGrid &g, int x0, int y0, int x1, int y1) {
    if (!on) {
      return;
    }
    init(g);
    ensureCh();
    x0 = std::max(0, x0) / bs;
    y0 = std::max(0, y0) / bs;
    x1 = std::min(g.nx - 1, x1) / bs;
    y1 = std::min(g.ny - 1, y1) / bs;
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        ch[static_cast<size_t>(y) * pnx + x] += 1.0f;
      }
    }
  }
  // per GCell: vias through it, and the mean layer of its wire (< 0: none)
  void setLayerInfo(const RoutingGrid &g, const std::vector<float> &via, const std::vector<float> &layer) {
    init(g);
    ensureCh();
    const size_t pn = static_cast<size_t>(pnx) * pny;
    std::vector<double> vs(pn, 0), ls(pn, 0), sh(pn, 0);
    std::vector<int> cells(pn, 0), lc(pn, 0), sc(pn, 0);
    const bool first = prevLayer.empty();
    if (first) {
      prevLayer.assign(layer.size(), -1.0f);
    }
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        const size_t gi = static_cast<size_t>(y) * g.nx + x, o = static_cast<size_t>(y / bs) * pnx + x / bs;
        vs[o] += via[gi];
        ++cells[o];
        if (layer[gi] >= 0) {
          ls[o] += layer[gi];
          ++lc[o];
          if (!first && prevLayer[gi] >= 0) {
            sh[o] += std::fabs(layer[gi] - prevLayer[gi]);
            ++sc[o];
          }
        }
        prevLayer[gi] = layer[gi];
      }
    }
    for (size_t o = 0; o < pn; ++o) {
      chVia[o] = cells[o] ? static_cast<float>(vs[o] / cells[o]) : 0;
      chLayer[o] = lc[o] ? static_cast<float>(ls[o] / lc[o]) : 0;
      chShift[o] = sc[o] ? static_cast<float>(sh[o] / sc[o]) : 0;
    }
  }
  void writeChannels(const std::string &name) {
    ensureCh();
    std::ofstream f(dir + "/" + name, std::ios::binary);
    if (!f) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/" + name);
    }
    const char magic[8] = {'G', 'R', 'C', 'H', '1', 0, 0, 0};
    f.write(magic, 8);
    int32_t dims[3] = {pnx, pny, 5};
    f.write(reinterpret_cast<const char *>(dims), sizeof dims);
    const char *names[5] = {"via", "layer", "shift", "search", "conflict"};
    for (const char *nm : names) {
      char buf[16] = {0};
      std::strncpy(buf, nm, 15);
      f.write(buf, 16);
    }
    for (const std::vector<float> *c : {&chVia, &chLayer, &chShift, &chSearch, &chConflict}) {
      f.write(reinterpret_cast<const char *>(c->data()), static_cast<std::streamsize>(c->size() * sizeof(float)));
    }
    std::fill(chShift.begin(), chShift.end(), 0.0f); // per-step channels start fresh
    std::fill(chSearch.begin(), chSearch.end(), 0.0f);
    std::fill(chConflict.begin(), chConflict.end(), 0.0f);
  }
  void init(const RoutingGrid &g) {
    if (!on || pnx) {
      return;
    }
    bs = std::max(1, (std::max(g.nx, g.ny) + side - 1) / side);
    pnx = (g.nx + bs - 1) / bs;
    pny = (g.ny + bs - 1) / bs;
    index.open(dir + "/frames.tsv");
    if (!index) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/frames.tsv");
    }
    index << "index\tfile\tstage\tlabel\tseconds\toverflow2d\tchanged\n";
  }
  // uh(i), ch(i): usage and capacity of 2D horizontal edge i (= hIndex(x, y, 0)); uv, cv likewise.
  template <class UH, class CH, class UV, class CV>
  void frame(const RoutingGrid &g, const std::string &stage, const std::string &label, UH uh, CH ch, UV uv, CV cv) {
    if (!on) {
      return;
    }
    init(g);
    const size_t n = static_cast<size_t>(g.nx) * g.ny, pn = static_cast<size_t>(pnx) * pny;
    std::vector<double> sum(pn, 0.0);
    std::vector<int> cnt(pn, 0), changed(pn, 0);
    long long overflow = 0, nChanged = 0;
    const bool first = prevSum.empty();
    if (first) {
      prevSum.assign(n, 0);
    }
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        double worst = 0;
        int64_t usum = 0;
        bool blocked = true;
        auto edge = [&](long long u, long long c) {
          usum += u;
          if (c > 0) {
            blocked = false;
            worst = std::max(worst, static_cast<double>(u) / static_cast<double>(c));
          } else if (u > 0) {
            blocked = false;
            worst = 3.0;
          }
        };
        if (x + 1 < g.nx) {
          size_t i = static_cast<size_t>(y) * (g.nx - 1) + x;
          edge(uh(i), ch(i));
          overflow += std::max(0LL, static_cast<long long>(uh(i)) - static_cast<long long>(ch(i)));
        }
        if (x > 0) {
          edge(uh(static_cast<size_t>(y) * (g.nx - 1) + x - 1), ch(static_cast<size_t>(y) * (g.nx - 1) + x - 1));
        }
        if (y + 1 < g.ny) {
          size_t i = static_cast<size_t>(y) * g.nx + x;
          edge(uv(i), cv(i));
          overflow += std::max(0LL, static_cast<long long>(uv(i)) - static_cast<long long>(cv(i)));
        }
        if (y > 0) {
          edge(uv(static_cast<size_t>(y - 1) * g.nx + x), cv(static_cast<size_t>(y - 1) * g.nx + x));
        }
        const size_t gi = static_cast<size_t>(y) * g.nx + x;
        const size_t o = static_cast<size_t>(y / bs) * pnx + x / bs;
        if (!blocked) {
          sum[o] += std::min(3.0, worst);
          ++cnt[o];
        }
        if (!first && usum != prevSum[gi]) {
          ++changed[o];
          ++nChanged;
        }
        prevSum[gi] = usum;
      }
    }
    std::vector<float> ratio(pn, 0.0f), act(pn, 0.0f);
    std::vector<uint8_t> cls(pn, 6);
    for (size_t o = 0; o < pn; ++o) {
      int bx = static_cast<int>(o % pnx), by = static_cast<int>(o / pnx);
      int gw = std::min(bs, g.nx - bx * bs), gh = std::min(bs, g.ny - by * bs);
      act[o] = static_cast<float>(changed[o]) / static_cast<float>(std::max(1, gw * gh));
      if (!cnt[o]) {
        continue;
      }
      double q = sum[o] / cnt[o];
      ratio[o] = static_cast<float>(q);
      cls[o] = q > 1 + 1e-9 ? 5 : q > 1 - 1e-9 ? 4 : q >= 0.9 ? 3 : q > 0.75 ? 2 : q > 0.5 ? 1 : 0;
    }
    char name[32];
    std::snprintf(name, sizeof name, "f%04d.grid", idx);
    std::ofstream f(dir + "/" + name, std::ios::binary);
    if (!f) {
      fail("PD38ROUTE_FRAMES: cannot write " + dir + "/" + name);
    }
    const char magic[8] = {'G', 'R', 'M', 'A', 'P', '2', 0, 0};
    f.write(magic, 8);
    int32_t dims[2] = {pnx, pny};
    f.write(reinterpret_cast<const char *>(dims), sizeof dims);
    f.write(reinterpret_cast<const char *>(ratio.data()), static_cast<std::streamsize>(pn * sizeof(float)));
    f.write(reinterpret_cast<const char *>(cls.data()), static_cast<std::streamsize>(pn));
    f.write(reinterpret_cast<const char *>(act.data()), static_cast<std::streamsize>(pn * sizeof(float)));
    {
      char cname[32];
      std::snprintf(cname, sizeof cname, "f%04d.ch", idx);
      writeChannels(cname);
    }
    index << idx << "\t" << name << "\t" << stage << "\t" << label << "\t"
          << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << "\t" << overflow << "\t"
          << nChanged << "\n";
    index.flush();
    ++idx;
  }
  void frame2D(const RoutingGrid &g, const Usage &u, const std::string &stage, const std::string &label) {
    frame(g, stage, label, [&](size_t i) { return static_cast<long long>(u.h[i]); },
          [&](size_t i) { return static_cast<long long>(u.capH[i]); },
          [&](size_t i) { return static_cast<long long>(u.v[i]); },
          [&](size_t i) { return static_cast<long long>(u.capV[i]); });
  }
};
FrameDumper gFrames;

// pd36route, self-tests only: 0 = the incremental refresh, 1 = a full
// refresh before every batch (pd35route), 2 = no refresh after the round's
// first batch (stale costs: proves the fixture depends on the refresh).
int gPatternRefreshTest = 0;
// pd38route: PD38ROUTE_PATTERN_DAG=1 runs each round's batches (in their
// order) on the commuting dependency graph instead of batch by batch.
bool gPatternDag = false;

struct PatternStage2DPiece {
  int net;
  Point a, b;
  std::vector<int> edges; // encoded tile edges: (h ? 0 : 1) + 2 * index
};

// patternStage2D, part 1: the next statements of the test
template <class T0, class T1> void patternStage2DPart1(T0 &rep, T1 &backend) {
  rep.backend = backend->name();
}

// patternStage2D, part 2: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart2(T0 &nets, T1 &rep, T2 &pieces) {
  for (int i = 0; i < static_cast<int>(nets.size()); ++i) {
    const RoutedNet &rn = nets[i];
    if (rn.giant) {
      continue;
    }
    for (auto &e : rn.mst) {
      if (!(rn.pts[e.first].x == rn.pts[e.second].x && rn.pts[e.first].y == rn.pts[e.second].y)) {
        pieces.push_back({i, rn.pts[e.first], rn.pts[e.second], {}});
      }
    }
  }
  rep.pieces = pieces.size();
}

// patternStage2D, part 3: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart3(T0 &g, T1 &usage, T2 &pieces) {
  gFrames.frame2D(g, usage, "start", "nets read, trees built: " + std::to_string(pieces.size()) + " pieces to route");
}

// patternStage2D, part 4: the next statements of the test
template <class T0, class T1> void patternStage2DPart4(T0 &g, T1 &pg) {
  pg.nx = g.nx;
  pg.ny = g.ny;
  pg.h.assign(static_cast<size_t>(g.nx - 1) * g.ny, 0);
  pg.v.assign(static_cast<size_t>(g.nx) * (g.ny - 1), 0);
}

// patternStage2D, part 5: the next statements of the test
template <class T0, class T1> void patternStage2DPart5(T0 &tPre0, T1 &ptrace) {
  if (ptrace) {
    std::cerr << "pattern stage trace: setup "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - tPre0).count() << " s\n";
  }
}

// patternStage2DPart6Case, part 1: pd37route: the overflow test reads usage only; flags on the pool,
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart1(T0 &pieces, T1 &overflowed, T2 &round, T3 &todo) {
  if (round == 0 || gThreads <= 1) {
    for (int k = 0; k < static_cast<int>(pieces.size()); ++k) {
      if (round == 0 || overflowed(pieces[k])) {
        todo.push_back(k);
      }
    }
  } else {
    // pd37route: the overflow test reads usage only; flags on the pool,
    // then collected in piece order.
    std::vector<char> over(pieces.size(), 0);
    workerPool().run(pieces.size(), [&](size_t k) { over[k] = overflowed(pieces[k]) ? 1 : 0; });
    for (int k = 0; k < static_cast<int>(pieces.size()); ++k) {
      if (over[k]) {
        todo.push_back(k);
      }
    }
  }
}

// patternStage2DPart6Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart2(T0 &tScan, T1 &secs, T2 &c0, T3 &c1) {
  tScan += secs(c0, c1);
}

// patternStage2DPart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart3(T0 &ps, T1 &pieces, T2 &todo, T3 &cellBoxes) {
  cellBoxes.reserve(todo.size());
  for (int k : todo) {
    const PatternStage2DPiece &p = pieces[k];
    cellBoxes.push_back({std::min(p.a.x, p.b.x) / ps.cell, std::min(p.a.y, p.b.y) / ps.cell,
                         std::max(p.a.x, p.b.x) / ps.cell, std::max(p.a.y, p.b.y) / ps.cell});
  }
}

// patternStage2DPart6Case, part 4: pd36route: a full refresh once per round (the round boundary moves
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void patternStage2DPart6CasePart4(T0 &tColor, T1 &now, T2 &secs, T3 &todo, T4 &c1, T5 &batches, T6 &pos) {
  {
    batches.resize(pos.size());
    for (size_t bi = 0; bi < pos.size(); ++bi) {
      batches[bi].reserve(pos[bi].size());
      for (int j : pos[bi]) {
        batches[bi].push_back(todo[static_cast<size_t>(j)]);
      }
    }
  }
  // pd36route: a full refresh once per round (the round boundary moves
  // every price), then only the edges whose usage changed -- the
  // previous batch's new routes and this batch's ripped-up ones. The
  // costs read nothing else that changes within a round, and on layer
  // 0 an edge's tile index is its index in pg, so pg holds exactly what
  // a full refresh would. Only when the prices read another usage than
  // this one (never, in route()) does every batch refresh in full.
  tColor += secs(c1, now());
}

// patternStage2DPart6CasePart5Case, part 1: the next statements of the test
template <class T0> void patternStage2DPart6CasePart5CasePart1(T0 &dagDone) {
  dagDone = true;
}

// patternStage2DPart6CasePart5Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void patternStage2DPart6CasePart5CasePart2(T0 &g, T1 &prices, T2 &amount, T3 &dirty, T4 &pg) {
  workerPool().run(static_cast<size_t>(g.ny), [&](size_t yy) {
    int y = static_cast<int>(yy);
    for (int x = 0; x + 1 < g.nx; ++x) {
      size_t i = static_cast<size_t>(y) * (g.nx - 1) + x;
      pg.h[i] = gpu::quantizeCost(wireCostH(prices, g.hIndex(x, y, 0), amount));
    }
    if (y + 1 < g.ny) {
      for (int x = 0; x < g.nx; ++x) {
        size_t i = static_cast<size_t>(y) * g.nx + x;
        pg.v[i] = gpu::quantizeCost(wireCostV(prices, g.vIndex(x, y, 0), amount));
      }
    }
  });
  dirty.clear();
}

// patternStage2DPart6CasePart5Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart5CasePart3(T0 &tRefresh, T1 &secs, T2 &d0, T3 &d1) {
  tRefresh += secs(d0, d1);
}

// patternStage2DPart6CasePart5Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart6CasePart5CasePart4(T0 &todo, T1 &pos, T2 &seq) {
  seq.reserve(todo.size());
  for (const std::vector<int> &bt : pos) {
    for (int j : bt) {
      seq.push_back(static_cast<uint32_t>(j));
    }
  }
}

// patternStage2DPart6CasePart5Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void patternStage2DPart6CasePart5CasePart5(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &pieces, T5 &amount, T6 &cw, T7 &ch, T8 &pg, T9 &changedSinceBest, T10 &todo, T11 &cellBoxes, T12 &seq, T13 &slices) {
  for (size_t sl = 0; sl < slices; ++sl) {
  const size_t lo = seq.size() * sl / slices, hi = seq.size() * (sl + 1) / slices;
  runCommutingDagFn(
      hi - lo, static_cast<size_t>(cw) * ch,
      [&](size_t kk, std::vector<uint32_t> &out) {
        const size_t k = lo + kk;
        const PatternCellBox &b = cellBoxes[seq[k]];
        for (int cy = b.cy0; cy <= b.cy1; ++cy) {
          for (int cx = b.cx0; cx <= b.cx1; ++cx) {
            out.push_back(static_cast<uint32_t>(cy * cw + cx));
          }
        }
      },
      gThreads, [&](size_t kk) {
        const size_t k = lo + kk;
        const int pk = todo[seq[k]];
        PatternStage2DPiece &p = pieces[pk];
        NetClock netClock(nets[static_cast<size_t>(p.net)].net, kNtPattern); // Part 131
        auto change = [&](int code, int sign) {
          size_t idx = static_cast<size_t>(code >> 1);
          if (code & 1) {
            usage.v[idx] += sign * amount;
            pg.v[idx] = gpu::quantizeCost(wireCostV(prices, idx, amount));
          } else {
            usage.h[idx] += sign * amount;
            pg.h[idx] = gpu::quantizeCost(wireCostH(prices, idx, amount));
          }
        };
        for (int code : p.edges) {
          change(code, -1);
        }
        p.edges.clear();
        static thread_local gpu::CpuLocalPatternBackend local;
        gpu::PatternBatch one;
        one.x1.push_back(p.a.x);
        one.y1.push_back(p.a.y);
        one.x2.push_back(p.b.x);
        one.y2.push_back(p.b.y);
        gpu::PatternResult r;
        local.solve(pg, one, r);
        gpu::forEachCandidateEdge(p.a.x, p.a.y, p.b.x, p.b.y, r.best[0], [&](bool h, int x, int y) {
          size_t idx = h ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
          p.edges.push_back(static_cast<int>(idx * 2 + (h ? 0 : 1)));
        });
        for (int code : p.edges) {
          change(code, +1);
        }
        changedSinceBest[pk] = 1;
      });
  if (slices > 1) {
    gFrames.frame2D(g, usage, "pattern stage",
                    "round 0: " + std::to_string(hi) + " of " + std::to_string(seq.size()) + " pieces");
  }
  }
}

// patternStage2DPart6CasePart5Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart5CasePart6(T0 &tSolve, T1 &now, T2 &secs, T3 &d1) {
  tSolve += secs(d1, now());
}

// patternStage2DPart6CasePart5Case: the body of a branch of patternStage2DPart6CasePart5.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void patternStage2DPart6CasePart5Case(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &pieces, T5 &amount, T6 &dirty, T7 &cw, T8 &ch, T9 &pg, T10 &changedSinceBest, T11 &tRefresh, T12 &tSolve, T13 &now, T14 &secs, T15 &round, T16 &todo, T17 &cellBoxes, T18 &pos, T19 &dagDone) {
  patternStage2DPart6CasePart5CasePart1(dagDone);
  auto d0 = now();
  patternStage2DPart6CasePart5CasePart2(g, prices, amount, dirty, pg);
  auto d1 = now();
  patternStage2DPart6CasePart5CasePart3(tRefresh, secs, d0, d1);
  std::vector<uint32_t> seq; // positions in todo, batch by batch
  patternStage2DPart6CasePart5CasePart4(todo, pos, seq);
  const size_t slices = (gFrames.on && round == 0) ? static_cast<size_t>(std::max(1, gFrames.split)) : 1;
  patternStage2DPart6CasePart5CasePart5(g, nets, usage, prices, pieces, amount, cw, ch, pg, changedSinceBest, todo, cellBoxes, seq, slices);
  patternStage2DPart6CasePart5CasePart6(tSolve, now, secs, d1);
}

// patternStage2DPart6Case, part 5: pd38route: with frames on, the first round runs in consecutive
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22> void patternStage2DPart6CasePart5(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &cpuBackend, T5 &backend, T6 &pieces, T7 &amount, T8 &dirty, T9 &cw, T10 &ch, T11 &pg, T12 &changedSinceBest, T13 &tRefresh, T14 &tSolve, T15 &now, T16 &secs, T17 &round, T18 &todo, T19 &cellBoxes, T20 &pos, T21 &incremental, T22 &dagDone) {
  if (gPatternDag && backend == &cpuBackend && incremental && gPatternRefreshTest == 0) {
    patternStage2DPart6CasePart5Case(g, nets, usage, prices, pieces, amount, dirty, cw, ch, pg, changedSinceBest, tRefresh, tSolve, now, secs, round, todo, cellBoxes, pos, dagDone);
  }
}

// patternStage2DPart6CasePart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart6CasePart6CasePart1(T0 &pieces, T1 &addEdges, T2 &batch) {
  for (int k : batch) {
    addEdges(pieces[k], -1);
    pieces[k].edges.clear();
  }
}

// patternStage2DPart6CasePart6Case, part 2: pd37route: every entry on its own, so in row blocks on the pool.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void patternStage2DPart6CasePart6CasePart2(T0 &g, T1 &prices, T2 &amount, T3 &dirty, T4 &pg, T5 &tRip, T6 &secs, T7 &fullRefresh, T8 &incremental, T9 &b0, T10 &b1) {
  tRip += secs(b0, b1);
  if (fullRefresh || !incremental || gPatternRefreshTest == 1) {
    // pd37route: every entry on its own, so in row blocks on the pool.
    workerPool().run(static_cast<size_t>(g.ny), [&](size_t yy) {
      int y = static_cast<int>(yy);
      for (int x = 0; x + 1 < g.nx; ++x) {
        size_t i = static_cast<size_t>(y) * (g.nx - 1) + x;
        pg.h[i] = gpu::quantizeCost(wireCostH(prices, g.hIndex(x, y, 0), amount));
      }
      if (y + 1 < g.ny) {
        for (int x = 0; x < g.nx; ++x) {
          size_t i = static_cast<size_t>(y) * g.nx + x;
          pg.v[i] = gpu::quantizeCost(wireCostV(prices, g.vIndex(x, y, 0), amount));
        }
      }
    });
    fullRefresh = false;
  } else if (gPatternRefreshTest != 2) {
    for (int code : dirty) {
      size_t idx = static_cast<size_t>(code >> 1);
      if (code & 1) {
        pg.v[idx] = gpu::quantizeCost(wireCostV(prices, idx, amount));
      } else {
        pg.h[idx] = gpu::quantizeCost(wireCostH(prices, idx, amount));
      }
    }
  }
  dirty.clear();
}

// patternStage2DPart6CasePart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void patternStage2DPart6CasePart6CasePart3(T0 &tRefresh, T1 &secs, T2 &b1, T3 &b2) {
  tRefresh += secs(b1, b2);
}

// patternStage2DPart6CasePart6Case, part 4: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart6CasePart6CasePart4(T0 &pieces, T1 &batch, T2 &pb) {
  for (int k : batch) {
    pb.x1.push_back(pieces[k].a.x);
    pb.y1.push_back(pieces[k].a.y);
    pb.x2.push_back(pieces[k].b.x);
    pb.y2.push_back(pieces[k].b.y);
  }
}

// patternStage2DPart6CasePart6Case, part 5: pd37route: each piece's choice reads only pg, so contiguous
template <class T0, class T1, class T2, class T5, class T6, class T7> void patternStage2DPart6CasePart6CasePart5(T0 &cpuBackend, T1 &backend, T2 &pg, T5 &pb, T6 &pr, T7 &nb) {
  if (gThreads > 1 && backend == &cpuBackend && nb >= 64) {
    // pd37route: each piece's choice reads only pg, so contiguous
    // chunks of the batch solve on the pool, each with its own
    // backend scratch; results land in their own slots.
    pr.best.assign(nb, -1);
    pr.cost.assign(nb, 0);
    size_t chunks = std::min<size_t>(static_cast<size_t>(gThreads) * 4, nb / 16);
    workerPool().run(chunks, [&](size_t c) {
      size_t b0 = c * nb / chunks, b1 = (c + 1) * nb / chunks;
      gpu::PatternBatch sub;
      sub.x1.assign(pb.x1.begin() + b0, pb.x1.begin() + b1);
      sub.y1.assign(pb.y1.begin() + b0, pb.y1.begin() + b1);
      sub.x2.assign(pb.x2.begin() + b0, pb.x2.begin() + b1);
      sub.y2.assign(pb.y2.begin() + b0, pb.y2.begin() + b1);
      static thread_local gpu::CpuLocalPatternBackend local;
      gpu::PatternResult r;
      local.solve(pg, sub, r);
      std::copy(r.best.begin(), r.best.end(), pr.best.begin() + b0);
      std::copy(r.cost.begin(), r.cost.end(), pr.cost.begin() + b0);
    });
  } else {
    backend->solve(pg, pb, pr);
  }
}

// patternStage2DPart6CasePart6Case, part 6: pd37route: each piece's new edge list on its own (the pool when
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void patternStage2DPart6CasePart6CasePart6(T0 &g, T1 &nets, T2 &pieces, T3 &addEdges, T4 &changedSinceBest, T5 &tSolve, T6 &tCommit, T7 &now, T8 &secs, T9 &batch, T10 &b2, T11 &pr, T12 &nb, T13 &b3) {
  tSolve += secs(b2, b3);
  if (!gNetTime.empty() && nb > 0) { // Part 131: the batch's solve, split evenly over its pieces
    const double share = secs(b2, b3) / static_cast<double>(nb);
    for (size_t j = 0; j < static_cast<size_t>(nb); ++j) {
      addNetTime(nets[static_cast<size_t>(pieces[batch[j]].net)].net, kNtPattern, share);
    }
  }
  // pd37route: each piece's new edge list on its own (the pool when
  // threaded), then its usage added in batch order as before.
  workerPool().run(nb, [&](size_t j) {
    PatternStage2DPiece &p = pieces[batch[j]];
    gpu::forEachCandidateEdge(p.a.x, p.a.y, p.b.x, p.b.y, pr.best[j], [&](bool h, int x, int y) {
      size_t idx = h ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
      p.edges.push_back(static_cast<int>(idx * 2 + (h ? 0 : 1)));
    });
  });
  for (size_t j = 0; j < nb; ++j) {
    addEdges(pieces[batch[j]], +1);
    changedSinceBest[batch[j]] = 1;
  }
  tCommit += secs(b3, now());
}

// patternStage2DPart6CasePart6Case: the body of a loop of patternStage2DPart6CasePart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void patternStage2DPart6CasePart6Case(T0 &g, T1 &nets, T2 &prices, T3 &cpuBackend, T4 &backend, T5 &pieces, T6 &amount, T7 &dirty, T8 &addEdges, T9 &pg, T10 &changedSinceBest, T11 &tRip, T12 &tRefresh, T13 &tSolve, T14 &tCommit, T15 &now, T16 &secs, T17 &fullRefresh, T18 &incremental, T19 &batch) {
  auto b0 = now();
  patternStage2DPart6CasePart6CasePart1(pieces, addEdges, batch);
  auto b1 = now();
  patternStage2DPart6CasePart6CasePart2(g, prices, amount, dirty, pg, tRip, secs, fullRefresh, incremental, b0, b1);
  auto b2 = now();
  patternStage2DPart6CasePart6CasePart3(tRefresh, secs, b1, b2);
  gpu::PatternBatch pb;
  patternStage2DPart6CasePart6CasePart4(pieces, batch, pb);
  gpu::PatternResult pr;
  const size_t nb = batch.size();
  patternStage2DPart6CasePart6CasePart5(cpuBackend, backend, pg, pb, pr, nb);
  auto b3 = now();
  patternStage2DPart6CasePart6CasePart6(g, nets, pieces, addEdges, changedSinceBest, tSolve, tCommit, now, secs, batch, b2, pr, nb, b3);
}

// patternStage2DPart6Case, part 6: pd37route: every entry on its own, so in row blocks on the pool.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void patternStage2DPart6CasePart6(T0 &g, T1 &nets, T2 &prices, T3 &cpuBackend, T4 &backend, T5 &pieces, T6 &amount, T7 &dirty, T8 &addEdges, T9 &pg, T10 &changedSinceBest, T11 &tRip, T12 &tRefresh, T13 &tSolve, T14 &tCommit, T15 &now, T16 &secs, T17 &batches, T18 &fullRefresh, T19 &incremental, T20 &dagDone, T21 &kNoBatches) {
  for (const std::vector<int> &batch : dagDone ? kNoBatches : batches) {
    patternStage2DPart6CasePart6Case(g, nets, prices, cpuBackend, backend, pieces, amount, dirty, addEdges, pg, changedSinceBest, tRip, tRefresh, tSolve, tCommit, now, secs, fullRefresh, incremental, batch);
  }
}

// patternStage2DPart6Case, part 7: the next statements of the test
template <class T0, class T1> void patternStage2DPart6CasePart7(T0 &usage, T1 &prices) {
  advancePresentDemand(prices, usage);
}

// patternStage2DPart6Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void patternStage2DPart6CasePart8(T0 &g, T1 &usage, T2 &trace, T3 &rep, T4 &round, T5 &todo, T6 &batches, T7 &dagDone, T8 &ov) {
  rep.rounds = round + 1;
  if (trace) {
    std::cerr << "pattern round " << round << ": " << todo.size() << " pieces in " << batches.size()
              << " batches, 2D overflow " << ov << " (per-piece count)\n";
  }
  if (round > 0 || !gFrames.on || !dagDone) {
    gFrames.frame2D(g, usage, "pattern stage",
                    "round " + std::to_string(round) + ": " + std::to_string(todo.size()) + " pieces rerouted");
  }
}

// patternStage2DPart6Case, part 9: pd37route: only the pieces rerouted since the last best are copied
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void patternStage2DPart6CasePart9(T0 &pieces, T1 &best, T2 &bestEdges, T3 &changedSinceBest, T4 &tRound, T5 &tBest, T6 &now, T7 &secs, T8 &r0, T9 &ov, T10 &r1) {
  tRound += secs(r0, r1);
  if (ov < best) {
    best = ov;
    // pd37route: only the pieces rerouted since the last best are copied
    // (the rest already hold it) -- the same snapshot.
    bestEdges.resize(pieces.size());
    for (size_t k = 0; k < pieces.size(); ++k) {
      if (changedSinceBest[k]) {
        bestEdges[k] = pieces[k].edges;
        changedSinceBest[k] = 0;
      }
    }
  }
  tBest += secs(r1, now());
}

// patternStage2DPart6Case: the body of a loop of patternStage2DPart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30> bool patternStage2DPart6Case(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &ps, T5 &trace, T6 &rep, T7 &cpuBackend, T8 &backend, T9 &pieces, T10 &amount, T11 &dirty, T12 &addEdges, T13 &overflowed, T14 &cw, T15 &ch, T16 &pg, T17 &best, T18 &bestEdges, T19 &changedSinceBest, T20 &tScan, T21 &tColor, T22 &tRip, T23 &tRefresh, T24 &tSolve, T25 &tCommit, T26 &tRound, T27 &tBest, T28 &now, T29 &secs, T30 &round) {
  auto c0 = now();
  std::vector<int> todo;
  patternStage2DPart6CasePart1(pieces, overflowed, round, todo);
  if (todo.empty()) {
    return true;
  }
  auto c1 = now();
  patternStage2DPart6CasePart2(tScan, secs, c0, c1);
  std::vector<PatternCellBox> cellBoxes;
  patternStage2DPart6CasePart3(ps, pieces, todo, cellBoxes);
  std::vector<std::vector<int>> batches;
  std::vector<std::vector<int>> pos = patternColorBatches(cellBoxes, cw, ch);
  patternStage2DPart6CasePart4(tColor, now, secs, todo, c1, batches, pos);
  bool fullRefresh = true;
  const bool incremental = prices.live == &usage || prices.model == CostModel::kLambda;
  bool dagDone = false;
  patternStage2DPart6CasePart5(g, nets, usage, prices, cpuBackend, backend, pieces, amount, dirty, cw, ch, pg, changedSinceBest, tRefresh, tSolve, now, secs, round, todo, cellBoxes, pos, incremental, dagDone);
  static const std::vector<std::vector<int>> kNoBatches;
  patternStage2DPart6CasePart6(g, nets, prices, cpuBackend, backend, pieces, amount, dirty, addEdges, pg, changedSinceBest, tRip, tRefresh, tSolve, tCommit, now, secs, batches, fullRefresh, incremental, dagDone, kNoBatches);
  auto r0 = now();
  patternStage2DPart6CasePart7(usage, prices);
  long long ov = totalOverflow(g, usage);
  patternStage2DPart6CasePart8(g, usage, trace, rep, round, todo, batches, dagDone, ov);
  auto r1 = now();
  patternStage2DPart6CasePart9(pieces, best, bestEdges, changedSinceBest, tRound, tBest, now, secs, r0, ov, r1);
  if (ov == 0) {
    return true;
  }
  return false;
}

// patternStage2D, part 6: pd37route: the overflow test reads usage only; flags on the pool,
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29> void patternStage2DPart6(T0 &g, T1 &nets, T2 &usage, T3 &prices, T4 &ps, T5 &trace, T6 &rep, T7 &cpuBackend, T8 &backend, T9 &pieces, T10 &amount, T11 &dirty, T12 &addEdges, T13 &overflowed, T14 &cw, T15 &ch, T16 &pg, T17 &best, T18 &bestEdges, T19 &changedSinceBest, T20 &tScan, T21 &tColor, T22 &tRip, T23 &tRefresh, T24 &tSolve, T25 &tCommit, T26 &tRound, T27 &tBest, T28 &now, T29 &secs) {
  for (int round = 0; round < ps.rounds; ++round) {
    if (patternStage2DPart6Case(g, nets, usage, prices, ps, trace, rep, cpuBackend, backend, pieces, amount, dirty, addEdges, overflowed, cw, ch, pg, best, bestEdges, changedSinceBest, tScan, tColor, tRip, tRefresh, tSolve, tCommit, tRound, tBest, now, secs, round)) {
      break;
    }
  }
}

// patternStage2D, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void patternStage2DPart7(T0 &ptrace, T1 &tScan, T2 &tColor, T3 &tRip, T4 &tRefresh, T5 &tSolve, T6 &tCommit, T7 &tRound, T8 &tBest) {
  if (ptrace) {
    std::cerr << "pattern stage trace: scan " << tScan << " s, coloring " << tColor << " s, rip-up " << tRip
              << " s, refresh " << tRefresh << " s, solve " << tSolve << " s, commit " << tCommit << " s, round end "
              << tRound << " s, best copy " << tBest << " s\n";
  }
}

// patternStage2D, part 8: the next statements of the test
template <class T0, class T1, class T2> void patternStage2DPart8(T0 &pieces, T1 &pg, T2 &pieceNet) {
  for (size_t k = 0; k < pieces.size(); ++k) {
    pieceNet[k] = pieces[k].net;
  }
  std::vector<PatternStage2DPiece>().swap(pieces);
  std::vector<int64_t>().swap(pg.h);
  std::vector<int64_t>().swap(pg.v);
  releaseFreedMemory();
}

// patternStage2D, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void patternStage2DPart9(T0 &g, T1 &nets, T2 &usage, T3 &rep, T4 &bestEdges, T5 &ptrace, T6 &now, T7 &secs, T8 &tPost0, T9 &pieceNet, T10 &netCodes, T11 &nextPiece) {
  for (size_t i = 0; i < nets.size(); ++i) {
    netCodes.clear();
    while (nextPiece < pieceNet.size() && pieceNet[nextPiece] == static_cast<int>(i)) {
      netCodes.insert(netCodes.end(), bestEdges[nextPiece].begin(), bestEdges[nextPiece].end());
      std::vector<int>().swap(bestEdges[nextPiece]);
      ++nextPiece;
    }
    std::sort(netCodes.begin(), netCodes.end());
    netCodes.erase(std::unique(netCodes.begin(), netCodes.end()), netCodes.end());
    RoutedNet &rn = nets[i];
    if (rn.giant) {
      continue;
    }
    rn.segs.clear();
    rn.charges.clear();
    rn.segs.reserve(netCodes.size());
    rn.charges.reserve(netCodes.size());
    int netAmount = rn.net->minWidth + g.minSpacing[0];
    for (int code : netCodes) {
      size_t idx = static_cast<size_t>(code >> 1);
      if (code & 1) {
        int x = static_cast<int>(idx % g.nx), y = static_cast<int>(idx / g.nx);
        rn.charges.push_back({false, x, y, y + 1, 0, netAmount});
        rn.segs.push_back({x, y, 0, x, y + 1, 0});
      } else {
        int x = static_cast<int>(idx % (g.nx - 1)), y = static_cast<int>(idx / (g.nx - 1));
        rn.charges.push_back({true, y, x, x + 1, 0, netAmount});
        rn.segs.push_back({x, y, 0, x + 1, y, 0});
      }
    }
  }
  usage = usageFromCharges(g, nets);
  rep.overflow = totalOverflow(g, usage);
  if (ptrace) {
    std::cerr << "pattern stage trace: wiring per net " << secs(tPost0, now()) << " s\n";
  }
}

PatternStageReport patternStage2D(const RoutingGrid &g, std::vector<RoutedNet> &nets, Usage &usage,
                                  Prices &prices, const PatternStageSettings &ps, bool trace) {
  PatternStageReport rep;
  auto tPre0 = std::chrono::steady_clock::now(); // pd37route: PD37ROUTE_BATCH_TRACE
  static gpu::CpuLocalPatternBackend cpuBackend; // pd36route: per-piece box sums, same results
  gpu::IPatternBackend *backend = &cpuBackend;
#ifdef GR_PATTERN_SELECT
  {
    std::string chosen, err;
    backend = gpu::selectPatternBackend(chosen, err);
    if (!backend)
      fail("pd11route: " + err);
  }
#endif
  patternStage2DPart1(rep, backend);
  std::vector<PatternStage2DPiece> pieces;
  patternStage2DPart2(nets, rep, pieces);
  const int amount = 1 + g.minSpacing[0];
  patternStage2DPart3(g, usage, pieces);
  std::vector<int> dirty;
  auto addEdges = [&](const PatternStage2DPiece &p, int sign) {
    for (int code : p.edges) {
      size_t idx = static_cast<size_t>(code >> 1);
      if (code & 1) {
        usage.v[idx] += sign * amount;
      } else {
        usage.h[idx] += sign * amount;
      }
      dirty.push_back(code);
    }
  };
  auto overflowed = [&](const PatternStage2DPiece &p) {
    for (int code : p.edges) {
      size_t idx = static_cast<size_t>(code >> 1);
      if ((code & 1) ? usage.v[idx] > usage.capV[idx] : usage.h[idx] > usage.capH[idx]) {
        return true;
      }
    }
    return false;
  };
  int cw = (g.nx + ps.cell - 1) / ps.cell, ch = (g.ny + ps.cell - 1) / ps.cell;
  gpu::PatternGrid pg;
  patternStage2DPart4(g, pg);
  long long best = std::numeric_limits<long long>::max();
  std::vector<std::vector<int>> bestEdges;
  std::vector<char> changedSinceBest(pieces.size(), 1); // pd37route
  const bool ptrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  patternStage2DPart5(tPre0, ptrace);
  double tScan = 0, tColor = 0, tRip = 0, tRefresh = 0, tSolve = 0, tCommit = 0, tRound = 0, tBest = 0;
  auto now = [] { return std::chrono::steady_clock::now(); };
  auto secs = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double>(b - a).count();
  };
  patternStage2DPart6(g, nets, usage, prices, ps, trace, rep, cpuBackend, backend, pieces, amount, dirty, addEdges, overflowed, cw, ch, pg, best, bestEdges, changedSinceBest, tScan, tColor, tRip, tRefresh, tSolve, tCommit, tRound, tBest, now, secs);
  auto tPost0 = now();
  patternStage2DPart7(ptrace, tScan, tColor, tRip, tRefresh, tSolve, tCommit, tRound, tBest);
  std::vector<int> pieceNet(pieces.size());
  patternStage2DPart8(pieces, pg, pieceNet);
  std::vector<int> netCodes;
  size_t nextPiece = 0;
  patternStage2DPart9(g, nets, usage, rep, bestEdges, ptrace, now, secs, tPost0, pieceNet, netCodes, nextPiece);
  return rep;
}

// route, part 1: the next statements of the test
template <class T0, class T1, class T2> void routePart1(T0 &cost, T1 &prices, T2 &usage) {
  configureCostModel(prices, usage, cost);
}

// route, part 2: the next statements of the test
template <class T0, class T1> void routePart2(T0 &d, T1 &nets) {
  for (const Net &n : d.nets) {
    if (n.pins.size() < 2) {
      continue;
    }
    RoutedNet rn;
    rn.net = &n;
    for (const Pin &p : n.pins) {
      bool dup = false;
      for (const Point &q : rn.pts) {
        if (q.x == p.x && q.y == p.y) {
          dup = true;
          break;
        }
      }
      if (!dup) {
        rn.pts.push_back({p.x, p.y});
      }
    }
    if (rn.pts.size() < 2) {
      continue;
    }
    nets.push_back(std::move(rn));
  }
}

// route, part 3: This file's own new mechanism: exact-solve small nets via the
template <class T0, class T1, class T2, class T3, class T4> void routePart3(T0 &useSteinerize, T1 &useExactSteiner, T2 &maxExactPins, T3 &nets, T4 &t0trees) {
  workerPool().run(nets.size(), [&](size_t ni) {
    RoutedNet &rn = nets[ni];
    const Net &n = *rn.net;
    std::vector<std::pair<int, int>> plainMst = mstEdges(rn.pts);
    // This file's own new mechanism: exact-solve small nets via the
    // Dreyfus-Wagner Steiner-tree DP (FR4ROUTE_EXACT_STEINER=0 disables
    // it); nets above the degree cap, or with the exact solve disabled,
    // fall through to fr3route's own inherited cheap Steinerization
    // (FR3ROUTE_STEINERIZE=0 disables that too, reproducing fr1route's
    // exact plain-MST topology) -- the same layered "each switch
    // reproduces its parent" pattern every prior mechanism uses.
    if (useExactSteiner && rn.pts.size() >= 3 &&
        rn.pts.size() <= static_cast<size_t>(maxExactPins)) {
      SteinerResult sr = exactSteinerTree(rn.pts);
      rn.pts = std::move(sr.pts);
      rn.mst = std::move(sr.edges);
    } else if (useSteinerize) {
      SteinerResult sr = steinerizeTree(rn.pts, plainMst);
      rn.pts = std::move(sr.pts);
      rn.mst = std::move(sr.edges);
    } else {
      rn.mst = std::move(plainMst);
    }
    rn.giant = n.pins.size() > kGiantNetPins;
  });
  if (settings::get("PD37ROUTE_BATCH_TRACE")) {
    std::cerr << "route trace: net setup + trees "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0trees).count() << " s\n";
  }
}

// route, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart4(T0 &g, T1 &usage, T2 &lp, T3 &nets, T4 &rtrace, T5 &g0) {
  for (RoutedNet &rn : nets) {
    if (rn.giant) {
      routeGiantNet(g, usage, lp, rn);
    }
  }
  if (rtrace) {
    std::cerr << "route trace: giant nets "
              << std::chrono::duration<double>(std::chrono::steady_clock::now() - g0).count() << " s\n";
  }
}

// route, part 5: pd35route (memory): the best state is kept as a delta from here on
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void routePart5(T0 &maxFastRounds, T1 &pattern, T2 &g, T3 &rep, T4 &prices, T5 &usage, T6 &trace, T7 &nets, T8 &patternOn) {
  if (patternOn) {
    PatternStageReport psr = patternStage2D(g, nets, usage, prices, *pattern, trace);
    std::cerr << "pattern stage (" << psr.backend << "): " << psr.pieces << " pieces, " << psr.rounds
              << " rounds, 2D overflow " << psr.overflow << "\n";
    // pd35route (memory): the best state is kept as a delta from here on
    // (deltaBest below), not as a full copy in rep.nets.
    rep.bestOverflow = psr.overflow;
    rep.roundsRun = psr.rounds;
    maxFastRounds = 0;
    detourTrace("pattern stage", nets);
    gStages.mark("pattern stage", &nets, psr.overflow, std::numeric_limits<double>::quiet_NaN(),
                 std::to_string(psr.pieces) + " pieces, " + std::to_string(psr.rounds) + " rounds");
  }
}

// routeStep: one statement of route that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> std::optional<RunReport> routeStep(T0 &maxFastRounds, T1 &epsilon, T2 &histStep, T3 &histMode, T4 &histFactor, T5 &streakThreshold, T6 &scaleByOverflow, T7 &relaxEnabled, T8 &ratioExponent, T9 &exponentEscalation, T10 &g, T11 &rep, T12 &prices, T13 &usage, T14 &lp, T15 &trace, T16 &nets, T17 &giantFastTier, T18 &roundsSinceImprovement) {
for (int round = 0; round < maxFastRounds; ++round) {
  for (RoutedNet &rn : nets) {
    if (rn.giant && !giantFastTier) {
      continue;
    }
    if (round > 0 && !netOverflowed(g, usage, rn)) {
      continue;
    }
    routeNetFast(g, prices, usage, lp, epsilon, defaultThreshold(), rn);
  }
  // Round boundary: the settled, whole-grid usage snapshot for this round
  // is final now (every net that was going to move this round already
  // has). This is the one place per fast-tier round where updateHistory
  // may run -- never mid-round, never per-net, so "over capacity" always
  // means "over capacity in the fully negotiated state of this round,"
  // not a transient partial-round reading.
  updateHistory(g, prices, usage, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
  advancePresentDemand(prices, usage);
  long long overflow = totalOverflow(g, usage);
  rep.roundsRun = round + 1;
  if (trace)
  {
    std::cerr << "fast round " << round << " overflow " << overflow;
    if (prices.model == CostModel::kPresentDemand) {
      std::cerr << " (pd next iter " << prices.pdIter << ", wl " << pdWl(prices) << ")";
    }
    std::cerr << "\n";
  }
  if (overflow < rep.bestOverflow) {
    rep.bestOverflow = overflow;
    rep.bestRound = round;
    rep.nets = nets;
    roundsSinceImprovement = 0;
  } else {
    ++roundsSinceImprovement;
  }
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    return std::optional<RunReport>(rep);
  }
  if (roundsSinceImprovement >= kFastPatience) {
    break;
  }
}
  return std::nullopt;
}

// route, part 6: Rebuild usage/nets to match the fast tier's best snapshot before the
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> void routePart6(T0 &epsilon, T1 &histStep, T2 &histMode, T3 &histFactor, T4 &streakThreshold, T5 &scaleByOverflow, T6 &relaxEnabled, T7 &ratioExponent, T8 &exponentEscalation, T9 &g, T10 &rep, T11 &prices, T12 &usage, T13 &lp, T14 &nets, T15 &patternOn, T16 &deltaBest) {
  if (!deltaBest && rep.nets.empty()) {
    rep.nets = nets; // never improved on the initial max; still need output
  }

  // Rebuild usage/nets to match the fast tier's best snapshot before the
  // cleanup pass and escalation touch anything -- the loop may have ended
  // on a later, worse round than its best (see mroute.cpp's identical note).
  if (!deltaBest) {
    nets = rep.nets;
  }
  usage = Usage(g);
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
        }
      }
    }
  }

  if (!patternOn) {
    relaxedCleanup(g, prices, usage, lp, epsilon, rep);
  }
  if (!deltaBest) {
    nets = rep.nets;
  }
  usage = Usage(g);
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
        }
      }
    }
  }
  // The cleanup pass is its own round boundary -- it can move many nets
  // across its (default 30) internal supervised passes, and the usage
  // array above is its final settled state, so history advances once here
  // too rather than either 30 times (noisy, mid-cleanup) or not at all
  // (would let a net that the fast tier never resolved but cleanup also
  // couldn't fix sit at history 1.0 right up to escalation).
  updateHistory(g, prices, usage, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
  advancePresentDemand(prices, usage);
}

// route, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void routePart7(T0 &g, T1 &usage, T2 &nets, T3 &deltaBest, T4 &slowBest) {
  for (RoutedNet &rn : nets) {
    if (!rn.giant && netOverflowed(g, usage, rn)) {
      if (deltaBest) {
        slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
      }
      rn.escalated = true;
    }
  }
}

// route, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3> void routePart8(T0 &trace, T1 &nets, T2 &roundsSinceImprovement, T3 &initialEscalated) {
  for (const RoutedNet &rn : nets) {
    if (rn.escalated) {
      ++initialEscalated;
    }
  }
  if (trace) {
    std::cerr << "escalating " << initialEscalated << " of " << nets.size() << " nets\n";
  }
  memTrace("escalation (rep.nets is the best snapshot)", &nets);

  roundsSinceImprovement = 0;
}

// routeLambdaSlowOverStep: the body of the helper slowOverStep of route.
template <class T0, class T1, class T2> auto routeLambdaSlowOverStep(T0 &rep, T1 &prices, T2 &trace, int next, long long overflow) {
  if (gSlowOver.slack < 0 || rep.slowOverRound >= 0 || overflow > gSlowOver.below) {
    return;
  }
  prices.overSlack = gSlowOver.slack;
  rep.slowOverRound = next;
  if (trace) {
    std::cerr << "slow tier over-capacity cost: from round " << next << " (2D overflow " << overflow
              << "), demand priced at most capacity + " << gSlowOver.slack << " x capacity\n";
  }
}

// route, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3> void routePart9(T0 &g, T1 &usage, T2 &slowCut, T3 &slowOverStep) {
  slowOverStep(0, slowCut.realOverflow(g, usage));
}

// routeLambdaQuotaStep: the body of the helper quotaStep of route.
template <class T0, class T1> auto routeLambdaQuotaStep(T0 &trace, T1 &quotaOn, int next, long long overflow) {
  if (gSlowBatchSearches <= 0 || quotaOn || overflow > gSlowBatchSearchesBelow) {
    return;
  }
  quotaOn = true;
  if (trace && gSlowBatchSearchesBelow != std::numeric_limits<long long>::max()) {
    std::cerr << "slow tier search quota: from round " << next << " (2D overflow " << overflow << " <= "
              << gSlowBatchSearchesBelow << "), batches hold at least " << gSlowBatchSearches
              << " nets that need a search\n";
  }
}

// route, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3> void routePart10(T0 &g, T1 &usage, T2 &slowCut, T3 &quotaStep) {
  quotaStep(0, slowCut.realOverflow(g, usage));
}

// routePart11Case, part 1: the per-net body of pd37route's loop from its overflow check on,
struct RoutePart11CasePart1Part1CaseBatchOut {
  int accepted = 0, rejected = 0, keptWorse = 0, margin = -1;
  bool ran = false;
};

// routePart11CasePart1Part1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart1Part1CasePart1(T0 &g, T1 &prices, T2 &usage, T3 &nets, T4 &deltaBest, T5 &slowBest) {
  if (prices.model == CostModel::kLambda) {
    fail("PD38ROUTE_SLOW_BATCH needs a present-demand cost (lambda prices are not read through the live usage)");
  }
  for (RoutedNet &rn : nets) {
    if (rn.giant) {
      continue;
    }
    if (!rn.escalated && netOverflowed(g, usage, rn)) {
      if (deltaBest) {
        slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
      }
      rn.escalated = true;
    }
  }
}

// routePart11CasePart1Part1Case, part 2: the next statements of the test
template <class T0, class T1, class T2> void routePart11CasePart1Part1CasePart2(T0 &g, T1 &nets, T2 &cand) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant && nets[i].escalated) {
      cand.push_back(i);
    }
  }
  if (gSlowSpread > 0) {
    cand = spreadByTile(g, nets, cand, gSlowSpread);
  }
}

// routePart11CasePart1Part1Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart1Part1CasePart3(T0 &box, T1 &g, T2 &nets, T3 &round, T4 &cand, T5 &wt) {
  for (size_t k = 0; k < cand.size(); ++k) {
    const RoutedNet &rn = nets[cand[k]];
    int m = box.mode == BoxMode::Round    ? boxMarginForRound(box, round)
            : box.mode == BoxMode::PerNet ? (rn.boxMargin < 1 ? box.init : rn.boxMargin)
                                          : 6;
    NetBox b = netBoxOf(g, rn);
    wt[k] = static_cast<double>(b.x1 - b.x0 + 1 + 2 * m) * (b.y1 - b.y0 + 1 + 2 * m);
  }
}

// routePart11CasePart1Part1Case, part 4: the next statements of the test
template <class T0> void routePart11CasePart1Part1CasePart4(T0 &round) {
  gSlowTaskRound = round; // Part 192 trace
}

// routePart11CasePart1Part1Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> void routePart11CasePart1Part1CasePart5(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &nets, T10 &deltaBest, T11 &slowBest, T12 &quotaOn, T13 &round, T14 &sbr, T15 &cand, T16 &bouts, T17 &wt, T18 &needsSearch) {
  sbr = runSlowBatched(
      g, nets, cand, usage, gThreads, static_cast<size_t>(gSlowBatch), bouts,
      [&](Usage &u, SearchRegion &reg, RoutedNet &rn, RoutePart11CasePart1Part1CaseBatchOut &o) {
        if (round > 0 && !netOverflowed(g, u, rn)) {
          return;
        }
        struct Mark { // Part 197 (trace): this thread is in a slow-tier task until the task returns
          Mark(int r) { gSlowTaskRoundHere = r; }
          ~Mark() { gSlowTaskRoundHere = -1; }
        } mark(round);
        assignBoxMarginForSearch(box, round, rn);
        o.ran = true;
        o.margin = rn.boxMargin;
        if (slowPieces && useMSMV) {
          PieceStats ps = rerouteNetPieces(g, u, prices, lp, reg, rn, rn.boxMargin >= 1 ? rn.boxMargin : 6,
                                           accept, nullptr);
          if (ps.ok) {
            o.accepted += ps.pieces - ps.reverted;
            o.rejected += ps.reverted;
            if (box.mode == BoxMode::PerNet) {
              growBoxMarginIfStillOverflowed(box, netOverflowed(g, u, rn), rn);
            }
            return;
          }
        }
        std::vector<ChargeRecord> oldCharges = rn.charges;
        std::vector<Seg> oldSegs = rn.segs;
        long long localBefore = overflowOverUnion(g, u, oldCharges, oldCharges);
        if (useMSMV) {
          routeNetSlowMSMV(g, prices, u, lp, reg, epsilon, rn);
        } else {
          routeNetSlow(g, prices, u, lp, reg, epsilon, rn);
        }
        long long localAfter = overflowOverUnion(g, u, oldCharges, rn.charges);
        if (revertReroute(accept, localBefore, localAfter)) {
          for (const ChargeRecord &c : rn.charges) {
            undoCharge(g, u, c);
          }
          rn.charges = oldCharges;
          rn.segs = oldSegs;
          for (const ChargeRecord &c : rn.charges) {
            addCharge2D(g, u, c);
          }
          ++o.rejected;
        } else {
          ++o.accepted;
          if (localAfter > localBefore) {
            ++o.keptWorse;
          }
        }
        if (box.mode == BoxMode::PerNet) {
          growBoxMarginIfStillOverflowed(box, netOverflowed(g, u, rn), rn);
        }
      },
      [&](size_t i) {
        if (deltaBest) {
          slowBest.save(nets, i);
        }
      },
      gSlowBatchLpt ? &wt : nullptr, nullptr, quotaOn ? &needsSearch : nullptr);
}

// routePart11CasePart1Part1Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void routePart11CasePart1Part1CasePart6(T0 &box, T1 &g, T2 &nets, T3 &accepted, T4 &rejected, T5 &keptWorse, T6 &marginSum, T7 &marginCount, T8 &atCap, T9 &tDag, T10 &sbr, T11 &cand, T12 &bouts, T13 &tDag0) {
  gSlowTaskRound = -1; // Part 192 trace
  if (gSlowTaskDump) {
    std::fflush(gSlowTaskDump);
  }
  tDag = std::chrono::duration<double>(std::chrono::steady_clock::now() - tDag0).count();
  if (gFrames.on) { // pd38route: video trace -- search boxes and conflicts this round
    for (size_t k = 0; k < cand.size(); ++k) {
      if (bouts[k].ran) {
        NetBox b = netBoxOf(g, nets[cand[k]]);
        int m = std::max(0, bouts[k].margin);
        gFrames.paint(gFrames.chSearch, g, b.x0 - m, b.y0 - m, b.x1 + m, b.y1 + m);
      }
    }
    for (size_t i : sbr.carriedNets) {
      NetBox b = netBoxOf(g, nets[i]);
      gFrames.paint(gFrames.chConflict, g, b.x0, b.y0, b.x1, b.y1);
    }
  }
  for (const RoutePart11CasePart1Part1CaseBatchOut &o : bouts) {
    accepted += o.accepted;
    rejected += o.rejected;
    keptWorse += o.keptWorse;
    if (o.ran && o.margin >= 1) {
      marginSum += o.margin;
      ++marginCount;
      if (o.margin >= box.cap) {
        ++atCap;
      }
    }
  }
}

// routePart11CasePart1Part1Case: the body of a branch of routePart11CasePart1Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void routePart11CasePart1Part1Case(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &nets, T10 &deltaBest, T11 &slowBest, T12 &quotaOn, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap, T20 &tDag, T21 &sbr) {
  routePart11CasePart1Part1CasePart1(g, prices, usage, nets, deltaBest, slowBest);
  std::vector<size_t> cand;
  routePart11CasePart1Part1CasePart2(g, nets, cand);
  std::vector<RoutePart11CasePart1Part1CaseBatchOut> bouts;
  std::vector<double> wt(cand.size()); // work estimate: the search box's area
  routePart11CasePart1Part1CasePart3(box, g, nets, round, cand, wt);
  const auto tDag0 = std::chrono::steady_clock::now();
  const std::function<bool(size_t)> needsSearch = [&](size_t i) {
    return round == 0 || netOverflowed(g, usage, nets[i]);
  };
  routePart11CasePart1Part1CasePart4(round);
  routePart11CasePart1Part1CasePart5(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, nets, deltaBest, slowBest, quotaOn, round, sbr, cand, bouts, wt, needsSearch);
  routePart11CasePart1Part1CasePart6(box, g, nets, accepted, rejected, keptWorse, marginSum, marginCount, atCap, tDag, sbr, cand, bouts, tDag0);
}

struct RoutePart11CasePart1Part1Case2SlowOut {
  int accepted = 0, rejected = 0, keptWorse = 0, margin = -1;
  bool ran = false, deferred = false;
};

// routePart11CasePart1Part1Case2, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void routePart11CasePart1Part1Case2Part1(T0 &g, T1 &usage, T2 &nets, T3 &deltaBest, T4 &slowBest) {
  for (RoutedNet &rn : nets) {
    if (rn.giant) {
      continue;
    }
    if (!rn.escalated && netOverflowed(g, usage, rn)) {
      if (deltaBest) {
        slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
      }
      rn.escalated = true;
    }
  }
}

// routePart11CasePart1Part1Case2, part 2: the next statements of the test
template <class T0, class T1> void routePart11CasePart1Part1Case2Part2(T0 &nets, T1 &cand) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!nets[i].giant && nets[i].escalated) {
      cand.push_back(i);
    }
  }
}

// routePart11CasePart1Part1Case2LambdaSlowOne: the body of the helper slowOne of routePart11CasePart1Part1Case2.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> auto routePart11CasePart1Part1Case2LambdaSlowOne(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &nets, T10 &deltaBest, T11 &slowBest, T12 &round, T13 &saveM, size_t i, SearchRegion &reg, RoutePart11CasePart1Part1Case2SlowOut &o) {
  RoutedNet &rn = nets[i];
  if (round > 0 && !netOverflowed(g, usage, rn)) {
    return;
  }
  if (deltaBest) {
    std::lock_guard<std::mutex> lk(saveM);
    slowBest.save(nets, i);
  }
  assignBoxMarginForSearch(box, round, rn);
  o.ran = true;
  o.margin = rn.boxMargin;
  if (slowPieces && useMSMV) {
    PieceStats ps = rerouteNetPieces(g, usage, prices, lp, reg, rn, rn.boxMargin >= 1 ? rn.boxMargin : 6,
                                     accept, nullptr);
    if (ps.ok) {
      o.accepted += ps.pieces - ps.reverted;
      o.rejected += ps.reverted;
      if (box.mode == BoxMode::PerNet) {
        growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
      }
      return;
    }
  }
  std::vector<ChargeRecord> oldCharges = rn.charges;
  std::vector<Seg> oldSegs = rn.segs;
  long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
  if (useMSMV) {
    routeNetSlowMSMV(g, prices, usage, lp, reg, epsilon, rn);
  } else {
    routeNetSlow(g, prices, usage, lp, reg, epsilon, rn);
  }
  if (gSearchWantedOut) {
    return; // put back by the caller
  }
  long long localAfter = overflowOverUnion(g, usage, oldCharges, rn.charges);
  if (revertReroute(accept, localBefore, localAfter)) {
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    rn.charges = oldCharges;
    rn.segs = oldSegs;
    for (const ChargeRecord &c : rn.charges) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
        }
      }
    }
    ++o.rejected;
  } else {
    ++o.accepted;
    if (localAfter > localBefore) {
      ++o.keptWorse;
    }
  }
  if (box.mode == BoxMode::PerNet) {
    growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
  }
}

// routePart11CasePart1Part1Case2, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void routePart11CasePart1Part1Case2Part3(T0 &box, T1 &g, T2 &nets, T3 &round, T4 &cand, T5 &envMaxMargin, T6 &regionOf) {
  for (size_t k = 0; k < cand.size(); ++k) {
    const RoutedNet &rn = nets[cand[k]];
    int m = box.mode == BoxMode::Round    ? boxMarginForRound(box, round)
            : box.mode == BoxMode::PerNet ? (rn.boxMargin < 1 ? box.init : rn.boxMargin)
                                          : -1;
    int me = m >= 1 ? m : std::max(6, envMaxMargin);
    NetBox b = netBoxOf(g, rn);
    regionOf[k] = {std::max(0, b.x0 - me), std::max(0, b.y0 - me), std::min(g.nx - 1, b.x1 + me),
                   std::min(g.ny - 1, b.y1 + me)};
  }
}

// routePart11CasePart1Part1Case2, part 4: put the net back exactly as it was; it runs after the graph
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void routePart11CasePart1Part1Case2Part4(T0 &g, T1 &usage, T2 &nets, T3 &cand, T4 &outs, T5 &slowOne, T6 &regionOf) {
  runCommutingDag(regionOf, g.nx, g.ny, gCommuteCell, gThreads, [&](size_t k) {
    RoutedNet &rn = nets[cand[k]];
    static thread_local SearchRegion reg;
    RoutedNet snap = rn;
    const NetBox &rb = regionOf[k];
    gSearchLimitX0 = rb.x0;
    gSearchLimitY0 = rb.y0;
    gSearchLimitX1 = rb.x1;
    gSearchLimitY1 = rb.y1;
    gSearchLimitOn = true;
    gSearchWantedOut = false;
    RoutePart11CasePart1Part1Case2SlowOut o;
    slowOne(cand[k], reg, o);
    gSearchLimitOn = false;
    if (gSearchWantedOut) {
      // put the net back exactly as it was; it runs after the graph
      for (const ChargeRecord &c : rn.charges) {
        undoCharge(g, usage, c);
      }
      rn = std::move(snap);
      for (const ChargeRecord &c : rn.charges) {
        if (c.horizontal) {
          for (int x = c.a; x < c.b; ++x) {
            usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
          }
        } else {
          for (int y = c.a; y < c.b; ++y) {
            usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
          }
        }
      }
      gSearchWantedOut = false;
      o = RoutePart11CasePart1Part1Case2SlowOut{};
      o.deferred = true;
    }
    outs[k] = o;
  });
}

// routePart11CasePart1Part1Case2, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void routePart11CasePart1Part1Case2Part5(T0 &box, T1 &region, T2 &accepted, T3 &rejected, T4 &keptWorse, T5 &marginSum, T6 &marginCount, T7 &atCap, T8 &deferredCount, T9 &tDag, T10 &tDeferred, T11 &cand, T12 &outs, T13 &slowOne, T14 &tDag0, T15 &tDef0) {
  tDag = std::chrono::duration<double>(tDef0 - tDag0).count();
  for (size_t k = 0; k < cand.size(); ++k) {
    if (outs[k].deferred) {
      ++deferredCount;
      RoutePart11CasePart1Part1Case2SlowOut o;
      slowOne(cand[k], region, o); // no limit: the search may retry as before
      o.deferred = true;
      outs[k] = o;
    }
  }
  tDeferred = std::chrono::duration<double>(std::chrono::steady_clock::now() - tDef0).count();
  for (const RoutePart11CasePart1Part1Case2SlowOut &o : outs) {
    accepted += o.accepted;
    rejected += o.rejected;
    keptWorse += o.keptWorse;
    if (o.ran && o.margin >= 1) {
      marginSum += o.margin;
      ++marginCount;
      if (o.margin >= box.cap) {
        ++atCap;
      }
    }
  }
}

// routePart11CasePart1Part1Case2: the body of a branch of routePart11CasePart1Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22> void routePart11CasePart1Part1Case2(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap, T20 &deferredCount, T21 &tDag, T22 &tDeferred) {
  routePart11CasePart1Part1Case2Part1(g, usage, nets, deltaBest, slowBest);
  std::vector<size_t> cand;
  routePart11CasePart1Part1Case2Part2(nets, cand);
  std::vector<RoutePart11CasePart1Part1Case2SlowOut> outs(cand.size());
  std::mutex saveM;
  auto slowOne = [&](size_t i, SearchRegion &reg, RoutePart11CasePart1Part1Case2SlowOut &o) { return routePart11CasePart1Part1Case2LambdaSlowOne(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, nets, deltaBest, slowBest, round, saveM, i, reg, o); };
  static const int envMaxMargin = [] {
    const char *m = settings::get("VROUTE_MAX_MARGIN");
    return m ? settings::intValue("VROUTE_MAX_MARGIN", m) : 6;
  }();
  std::vector<NetBox> regionOf(cand.size());
  routePart11CasePart1Part1Case2Part3(box, g, nets, round, cand, envMaxMargin, regionOf);
  const auto tDag0 = std::chrono::steady_clock::now();
  routePart11CasePart1Part1Case2Part4(g, usage, nets, cand, outs, slowOne, regionOf);
  const auto tDef0 = std::chrono::steady_clock::now();
  routePart11CasePart1Part1Case2Part5(box, region, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, cand, outs, slowOne, tDag0, tDef0);
}

// routePart11CasePart1Part1Case3Part1Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart1Part1Case3Part1CasePart1(T0 &g, T1 &usage, T2 &nets, T3 &deltaBest, T4 &slowBest, T5 &rn) {
  if (!rn.escalated && netOverflowed(g, usage, rn)) {
    if (deltaBest) {
      slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
    }
    rn.escalated = true;
  }
}

// routePart11CasePart1Part1Case3Part1Case, part 2: This file's own mechanism: pick this search's box margin.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void routePart11CasePart1Part1Case3Part1CasePart2(T0 &box, T1 &nets, T2 &deltaBest, T3 &slowBest, T4 &round, T5 &marginSum, T6 &marginCount, T7 &atCap, T8 &rn) {
  if (deltaBest) { // before the margin, the route, anything
    slowBest.save(nets, static_cast<size_t>(&rn - nets.data()));
  }

  // This file's own mechanism: pick this search's box margin.
  assignBoxMarginForSearch(box, round, rn);
  if (rn.boxMargin >= 1) {
    marginSum += rn.boxMargin;
    ++marginCount;
    if (rn.boxMargin >= box.cap) {
      ++atCap;
    }
  }
}

// routePart11CasePart1Part1Case3Part1Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> void routePart11CasePart1Part1Case3Part1CasePart3(T0 &epsilon, T1 &useMSMV, T2 &g, T3 &prices, T4 &usage, T5 &lp, T6 &region, T7 &rn) {
  if (useMSMV) {
    routeNetSlowMSMV(g, prices, usage, lp, region, epsilon, rn);
  } else {
    routeNetSlow(g, prices, usage, lp, region, epsilon, rn);
  }
}

// routePart11CasePart1Part1Case3Part1Case, part 4: This file's own mechanism: a net still overflowed after this
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void routePart11CasePart1Part1Case3Part1CasePart4(T0 &box, T1 &accept, T2 &g, T3 &usage, T4 &accepted, T5 &rejected, T6 &keptWorse, T7 &rn, T8 &oldCharges, T9 &oldSegs, T10 &localBefore, T11 &localAfter) {
  if (revertReroute(accept, localBefore, localAfter)) {
    for (const ChargeRecord &c : rn.charges) {
      undoCharge(g, usage, c);
    }
    rn.charges = oldCharges;
    rn.segs = oldSegs;
    for (const ChargeRecord &c : rn.charges) {
      if (c.horizontal) {
        for (int x = c.a; x < c.b; ++x) {
          usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
        }
      } else {
        for (int y = c.a; y < c.b; ++y) {
          usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
        }
      }
    }
    ++rejected;
  } else {
    ++accepted;
    if (localAfter > localBefore) {
      ++keptWorse; // only possible under kKeep
    }
  }

  // This file's own mechanism: a net still overflowed after this
  // round's supervised reroute (whether its new route was kept or
  // reverted) gets a wider box next round, up to the cap. Judged
  // against the live usage at this point in the round, the same state
  // the accept/reject decision above just used.
  if (box.mode == BoxMode::PerNet) {
    growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
  }
}

// routePart11CasePart1Part1Case3Part1Case: the body of a loop of routePart11CasePart1Part1Case3Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20> void routePart11CasePart1Part1Case3Part1Case(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap, T20 &rn) {
  if (rn.giant) {
    return;
  }
  routePart11CasePart1Part1Case3Part1CasePart1(g, usage, nets, deltaBest, slowBest, rn);
  if (!rn.escalated) {
    return; // fast tier already has this net legal; leave it alone
  }
  if (round > 0 && !netOverflowed(g, usage, rn)) {
    return; // already resolved by an earlier round's accepted move
  }
  routePart11CasePart1Part1Case3Part1CasePart2(box, nets, deltaBest, slowBest, round, marginSum, marginCount, atCap, rn);
  if (slowPieces && useMSMV) {
    PieceStats ps =
        rerouteNetPieces(g, usage, prices, lp, region, rn, rn.boxMargin >= 1 ? rn.boxMargin : 6, accept, nullptr);
    if (ps.ok) {
      accepted += ps.pieces - ps.reverted;
      rejected += ps.reverted;
      if (box.mode == BoxMode::PerNet) {
        growBoxMarginIfStillOverflowed(box, netOverflowed(g, usage, rn), rn);
      }
      return;
    }
  }
  std::vector<ChargeRecord> oldCharges = rn.charges;
  std::vector<Seg> oldSegs = rn.segs;
  long long localBefore = overflowOverUnion(g, usage, oldCharges, oldCharges);
  routePart11CasePart1Part1Case3Part1CasePart3(epsilon, useMSMV, g, prices, usage, lp, region, rn);
  long long localAfter = overflowOverUnion(g, usage, oldCharges, rn.charges);
  routePart11CasePart1Part1Case3Part1CasePart4(box, accept, g, usage, accepted, rejected, keptWorse, rn, oldCharges, oldSegs, localBefore, localAfter);
}

// routePart11CasePart1Part1Case3, part 1: This file's own mechanism: pick this search's box margin.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void routePart11CasePart1Part1Case3Part1(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap) {
  for (RoutedNet &rn : nets) {
    routePart11CasePart1Part1Case3Part1Case(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, rn);
  }
}

// routePart11CasePart1Part1Case3: the body of a branch of routePart11CasePart1Part1.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19> void routePart11CasePart1Part1Case3(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &round, T14 &accepted, T15 &rejected, T16 &keptWorse, T17 &marginSum, T18 &marginCount, T19 &atCap) {
  routePart11CasePart1Part1Case3Part1(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap);
}

// routePart11CasePart1, part 1: the per-net body of pd37route's loop from its overflow check on,
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void routePart11CasePart1Part1(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &quotaOn, T14 &round, T15 &accepted, T16 &rejected, T17 &keptWorse, T18 &marginSum, T19 &marginCount, T20 &atCap, T21 &deferredCount, T22 &tDag, T23 &tDeferred, T24 &sbr) {
  if (gSlowBatch > 0) {
    routePart11CasePart1Part1Case(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, nets, deltaBest, slowBest, quotaOn, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, tDag, sbr);
  } else if (gSlowDag) {
    routePart11CasePart1Part1Case2(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred);
  } else {
    routePart11CasePart1Part1Case3(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap);
  }
}

template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24> void routePart11CasePart1(T0 &epsilon, T1 &useMSMV, T2 &box, T3 &accept, T4 &slowPieces, T5 &g, T6 &prices, T7 &usage, T8 &lp, T9 &region, T10 &nets, T11 &deltaBest, T12 &slowBest, T13 &quotaOn, T14 &round, T15 &accepted, T16 &rejected, T17 &keptWorse, T18 &marginSum, T19 &marginCount, T20 &atCap, T21 &deferredCount, T22 &tDag, T23 &tDeferred, T24 &sbr) {
  routePart11CasePart1Part1(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, quotaOn, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, sbr);
}

// routePart11Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void routePart11CasePart2(T0 &histStep, T1 &histMode, T2 &histFactor, T3 &streakThreshold, T4 &scaleByOverflow, T5 &relaxEnabled, T6 &ratioExponent, T7 &exponentEscalation, T8 &g, T9 &prices, T10 &usage) {
  updateHistory(g, prices, usage, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation);
  advancePresentDemand(prices, usage);
}

// routePart11Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21> void routePart11CasePart3(T0 &accept, T1 &g, T2 &rep, T3 &prices, T4 &usage, T5 &trace, T6 &nets, T7 &slowCut, T8 &round, T9 &accepted, T10 &rejected, T11 &keptWorse, T12 &popsRound0, T13 &marginSum, T14 &marginCount, T15 &atCap, T16 &deferredCount, T17 &tDag, T18 &tDeferred, T19 &tRound0, T20 &sbr, T21 &overflow) {
  rep.roundsRun += 1;
  grprof::event("slow round", round); // Part 126: Instruments marker
  if (gSlowHistory) {                 // pd38route: test hook (Part 122)
    gSlowHistory->push_back({overflow, accepted, rejected, routeHashOf(nets)});
  }
  gFrames.frame2D(g, usage, "slow tier", // pd38route: video trace
                  "round " + std::to_string(round) + ": " + std::to_string(accepted) + " reroutes kept");
  if (trace) {
    std::cerr << "slow round " << round << " overflow " << overflow << " (accepted "
              << accepted << ", rejected " << rejected;
    if (accept == AcceptMode::kKeep) {
      std::cerr << ", kept-worse " << keptWorse;
    }
    std::cerr << ")";
    if (marginCount > 0) {
      std::cerr << " box margin mean " << (marginSum / marginCount) << ", at cap "
                << atCap << " of " << marginCount;
    }
    std::cerr << ", pops " << gSearchPops - popsRound0 // pd38route: committed searches' expansions
              << ", round " << std::chrono::duration<double>(std::chrono::steady_clock::now() - tRound0).count()
              << " s";
    if (gSlowBatch > 0) { // pd38route
      std::cerr << ", pops incl. carried " << sbr.popsAll;
    }
    if (gSlowBatch > 0) { // pd38route
      std::cerr << ", batches " << sbr.batches << ": committed " << sbr.committed << ", unchanged "
                << sbr.unchanged << ", carried " << sbr.carried << "; " << tDag << " s (search " << sbr.searchS
                << ", commit " << sbr.commitS << ", sync " << sbr.syncS << "; task sum " << sbr.taskS
                << ", batches' longest tasks " << sbr.longestS << ", longest " << sbr.topS << ")";
    } else if (gSlowDag) { // pd38route
      std::cerr << ", " << deferredCount << " deferred; graph " << tDag << " s, deferred " << tDeferred
                << " s, round "
                << std::chrono::duration<double>(std::chrono::steady_clock::now() - tRound0).count() << " s";
    }
    if (prices.model == CostModel::kPresentDemand) {
      std::cerr << " (pd next iter " << prices.pdIter << ", wl " << pdWl(prices) << ")";
    }
    if (slowCut.on() && gSlowCut.full) { // Part 173
      std::cerr << " (against the cut " << totalOverflow(g, usage) << ")";
    }
    std::cerr << "\n";
  }
}

// routePart11Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart11CasePart4(T0 &rep, T1 &nets, T2 &deltaBest, T3 &slowBest, T4 &roundsSinceImprovement, T5 &overflow) {
  if (overflow < rep.bestOverflow) {
    rep.bestOverflow = overflow;
    if (deltaBest) {
      slowBest.mark();
    } else {
      rep.nets = nets;
    }
    roundsSinceImprovement = 0;
  } else {
    ++roundsSinceImprovement;
  }
}

// routePart11CaseStep: one statement of routePart11Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> std::optional<bool> routePart11CaseStep(T0 &d, T1 &g, T2 &rep, T3 &usage, T4 &trace, T5 &nets, T6 &deltaBest, T7 &slowBest, T8 &reclaimedAtStop, T9 &slowReclaims, T10 &slowCut, T11 &round, T12 &stopNow, T13 &reclaimNow) {
if (reclaimNow) {
  if (stopNow) {
    reclaimedAtStop = true;
  }
  if (deltaBest) {
    slowBest.saveAll(nets); // reclaim may change any net
  }
  ReclaimReport rr = reclaimDetours(d, nets, gSlowReclaim.settings);
  usage = usageFromCharges(g, nets);
  slowCut.reapply(usage); // Part 173
  rep.bestOverflow = std::numeric_limits<long long>::max(); // post-reclaim states are what counts
  ++slowReclaims;
  if (trace) {
    std::cerr << "slow-tier reclaim after round " << round << ": " << rr.kept << " of " << rr.candidates
              << " kept (" << rr.avoided << " skipped near overflow), 2D wire " << rr.wireBefore << " -> "
              << rr.wireAfter << ", 2D overflow " << rr.overflowBefore << " -> " << rr.overflowAfter << "\n";
  }
  return std::optional<bool>(false);
}
  return std::nullopt;
}

// routePart11Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void routePart11CasePart5(T0 &g, T1 &prices, T2 &usage, T3 &trace, T4 &slowCut, T5 &slowOverStep, T6 &quotaStep, T7 &round, T8 &overflow) {
  slowCut.step(g, usage, prices, round, overflow, trace); // Part 173
  slowOverStep(round + 1, overflow);                      // Part 186
  quotaStep(round + 1, overflow);                         // Part 195
}

// routePart11Case: the body of a loop of routePart11.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33, class T34> bool routePart11Case(T0 &d, T1 &maxSlowRounds, T2 &epsilon, T3 &histStep, T4 &histMode, T5 &histFactor, T6 &streakThreshold, T7 &scaleByOverflow, T8 &relaxEnabled, T9 &ratioExponent, T10 &exponentEscalation, T11 &useMSMV, T12 &box, T13 &accept, T14 &slowPieces, T15 &stopAt, T16 &g, T17 &rep, T18 &prices, T19 &usage, T20 &lp, T21 &region, T22 &trace, T23 &nets, T24 &deltaBest, T25 &slowBest, T26 &roundsSinceImprovement, T27 &reclaimedAtStop, T28 &slowReclaims, T29 &slowBestAfter, T30 &slowCut, T31 &slowOverStep, T32 &quotaOn, T33 &quotaStep, T34 &round) {
  int accepted = 0, rejected = 0, keptWorse = 0;
  const long long popsRound0 = gSearchPops; // pd38route: trace
  long long marginSum = 0;
  int marginCount = 0, atCap = 0;
  int deferredCount = 0;
  double tDag = 0, tDeferred = 0; // pd38route: trace only
  const auto tRound0 = std::chrono::steady_clock::now();
  SlowBatchReport sbr; // pd38route: PD38ROUTE_SLOW_BATCH
  routePart11CasePart1(epsilon, useMSMV, box, accept, slowPieces, g, prices, usage, lp, region, nets, deltaBest, slowBest, quotaOn, round, accepted, rejected, keptWorse, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, sbr);
  routePart11CasePart2(histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, g, prices, usage);
  long long overflow = slowCut.realOverflow(g, usage); // Part 173: real capacity, cut or not
  routePart11CasePart3(accept, g, rep, prices, usage, trace, nets, slowCut, round, accepted, rejected, keptWorse, popsRound0, marginSum, marginCount, atCap, deferredCount, tDag, tDeferred, tRound0, sbr, overflow);
  routePart11CasePart4(rep, nets, deltaBest, slowBest, roundsSinceImprovement, overflow);
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    return true;
  }
  if (accept == AcceptMode::kRevert && (accepted == 0 || roundsSinceImprovement >= kSlowPatience)) {
    rep.stalled = true;
    return true;
  }
  bool stopNow = stopAt >= 0 && overflow <= stopAt;
  bool reclaimNow = round + 1 < maxSlowRounds &&
                    ((stopNow && gSlowReclaim.atStop && !reclaimedAtStop) ||
                     (gSlowReclaim.every > 0 && (round + 1) % gSlowReclaim.every == 0 && !stopNow));
  if (auto optPart = routePart11CaseStep(d, g, rep, usage, trace, nets, deltaBest, slowBest, reclaimedAtStop, slowReclaims, slowCut, round, stopNow, reclaimNow)) {
    return std::move(*optPart);
  }
  if (stopNow) {
    if (trace) {
      std::cerr << "slow tier stopped: 2D overflow " << overflow << " <= PD9ROUTE_STOP_AT " << stopAt << "\n";
    }
    return true;
  }
  if (gSlowPlateau.window > 0) { // Part 148
    slowBestAfter.push_back(rep.bestOverflow);
    if (plateauReached(slowBestAfter, gSlowPlateau.window, gSlowPlateau.gain, gSlowPlateau.floor)) {
      rep.slowPlateaued = true;
      if (trace) {
        std::cerr << "slow tier stopped: best " << rep.bestOverflow << " fell less than " << 100 * gSlowPlateau.gain
                  << "% over the last " << gSlowPlateau.window << " rounds (PD39ROUTE_SLOW_PLATEAU), after round "
                  << round << "\n";
      }
      return true;
    }
  }
  routePart11CasePart5(g, prices, usage, trace, slowCut, slowOverStep, quotaStep, round, overflow);
  return false;
}

// route, part 11: This file's own mechanism: search-box margin bookkeeping for trace.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28, class T29, class T30, class T31, class T32, class T33> void routePart11(T0 &d, T1 &maxSlowRounds, T2 &epsilon, T3 &histStep, T4 &histMode, T5 &histFactor, T6 &streakThreshold, T7 &scaleByOverflow, T8 &relaxEnabled, T9 &ratioExponent, T10 &exponentEscalation, T11 &useMSMV, T12 &box, T13 &accept, T14 &slowPieces, T15 &stopAt, T16 &g, T17 &rep, T18 &prices, T19 &usage, T20 &lp, T21 &region, T22 &trace, T23 &nets, T24 &deltaBest, T25 &slowBest, T26 &roundsSinceImprovement, T27 &reclaimedAtStop, T28 &slowReclaims, T29 &slowBestAfter, T30 &slowCut, T31 &slowOverStep, T32 &quotaOn, T33 &quotaStep) {
  for (int round = 0; round < maxSlowRounds; ++round) {
    if (routePart11Case(d, maxSlowRounds, epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, useMSMV, box, accept, slowPieces, stopAt, g, rep, prices, usage, lp, region, trace, nets, deltaBest, slowBest, roundsSinceImprovement, reclaimedAtStop, slowReclaims, slowBestAfter, slowCut, slowOverStep, quotaOn, quotaStep, round)) {
      break;
    }
  }
}

// route, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void routePart12(T0 &rep, T1 &nets, T2 &deltaBest, T3 &slowBest, T4 &slowReclaims, T5 &slowCut) {
  rep.slowCutRound = slowCut.startRound();
  if (deltaBest) { // the best state, from the delta
    slowBest.restore(nets);
    rep.nets = std::move(nets);
  }
  rep.slowReclaims = slowReclaims;
  rep.escalatedCount = 0;
  for (const RoutedNet &rn : rep.nets) {
    if (rn.escalated) {
      ++rep.escalatedCount;
    }
  }
}

RunReport route(const Design &d, int maxFastRounds, int maxSlowRounds, double epsilon,
                 double histStep, HistMode histMode, double histFactor,
                 int streakThreshold = 1, bool scaleByOverflow = false,
                 bool relaxEnabled = true, double ratioExponent = 1.0,
                 double exponentEscalation = 0.0, bool useMSMV = true,
                 bool useSteinerize = true, bool useExactSteiner = true,
                 int maxExactPins = 8, BoxGrowth box = BoxGrowth{},
                 CostSettings cost = CostSettings{},
                 AcceptMode accept = AcceptMode::kRevert, bool slowPieces = false,
                 long long stopAt = -1, const PatternStageSettings *pattern = nullptr) {
  const RoutingGrid &g = d.grid;
  RunReport rep;
  Prices prices(g);
  Usage usage(g);
  routePart1(cost, prices, usage);
  LayerPlan lp(g);
  SearchRegion region;
  bool trace = settings::get("VROUTE_TRACE") != nullptr;
  std::vector<RoutedNet> nets;
  routePart2(d, nets);
  auto t0trees = std::chrono::steady_clock::now();
  routePart3(useSteinerize, useExactSteiner, maxExactPins, nets, t0trees);
  const bool rtrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr; // pd37route
  auto g0 = std::chrono::steady_clock::now();
  routePart4(g, usage, lp, nets, rtrace, g0);
  const char *giantFastTierV = settings::get("NV3ROUTE_GIANT_FAST_TIER"); // read once (Part 215, review F5)
  bool giantFastTier = giantFastTierV == nullptr || std::string(giantFastTierV) != "0";
  const bool patternOn = pattern && pattern->enabled;
  const bool deltaBest = patternOn;
  NetDelta slowBest;
  routePart5(maxFastRounds, pattern, g, rep, prices, usage, trace, nets, patternOn);
  int roundsSinceImprovement = 0;
  if (auto optPart = routeStep(maxFastRounds, epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, g, rep, prices, usage, lp, trace, nets, giantFastTier, roundsSinceImprovement)) {
    return std::move(*optPart);
  }
  routePart6(epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, g, rep, prices, usage, lp, nets, patternOn, deltaBest);
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    if (deltaBest) {
      rep.nets = std::move(nets);
    }
    return rep;
  }
  routePart7(g, usage, nets, deltaBest, slowBest);
  int initialEscalated = 0;
  routePart8(trace, nets, roundsSinceImprovement, initialEscalated);
  bool reclaimedAtStop = false; // pd18route
  int slowReclaims = 0;         // pd18route
  std::vector<long long> slowBestAfter; // Part 148: the best after each slow round
  SlowCut slowCut;                      // Part 173
  auto slowOverStep = [&](int next, long long overflow) { return routeLambdaSlowOverStep(rep, prices, trace, next, overflow); };
  routePart9(g, usage, slowCut, slowOverStep);
  bool quotaOn = false;
  auto quotaStep = [&](int next, long long overflow) { return routeLambdaQuotaStep(trace, quotaOn, next, overflow); };
  routePart10(g, usage, slowCut, quotaStep);
  routePart11(d, maxSlowRounds, epsilon, histStep, histMode, histFactor, streakThreshold, scaleByOverflow, relaxEnabled, ratioExponent, exponentEscalation, useMSMV, box, accept, slowPieces, stopAt, g, rep, prices, usage, lp, region, trace, nets, deltaBest, slowBest, roundsSinceImprovement, reclaimedAtStop, slowReclaims, slowBestAfter, slowCut, slowOverStep, quotaOn, quotaStep);
  routePart12(rep, nets, deltaBest, slowBest, slowReclaims, slowCut);
  return rep;
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: layer assignment. See the file header for
// the full derivation. Maps the already-converged 2D topology onto real
// layers (RealLayerPlan/RealUsage/assignSegmentLayer -- greedy, capacity-
// aware, via-cost-blind), then physically stitches any resulting layer
// mismatches together with real vias (a separate, unoptimized pass).
// ---------------------------------------------------------------------------

// The real per-layer analogue of this file's own (inherited) 2D-collapsed
// LayerPlan, which discards all real per-layer information. Built exactly
// the way the pre-collapse routers built theirs (vroute.cpp/mroute.cpp's
// own LayerPlan): a real layer is a horizontal candidate if hCapLayer[l]>0,
// a vertical candidate if vCapLayer[l]>0 -- CLAUDE.md's "preferred
// direction is expressed as zero capacity in the other direction" made
// concrete. The empty-fallback branches reproduce the same degenerate-case
// handling (route either direction on any layer) when a whole design
// declares zero capacity in one direction on every layer.
struct RealLayerPlan {
  std::vector<int> hLayers, vLayers;
  explicit RealLayerPlan(const RoutingGrid &g) {
    for (int l = 0; l < g.nLayers; ++l) {
      if (g.hCapLayer[l] > 0) {
        hLayers.push_back(l);
      }
      if (g.vCapLayer[l] > 0) {
        vLayers.push_back(l);
      }
    }
    if (hLayers.empty()) {
      for (int l = 0; l < g.nLayers; ++l) {
        hLayers.push_back(l);
      }
    }
    if (vLayers.empty()) {
      for (int l = 0; l < g.nLayers; ++l) {
        vLayers.push_back(l);
      }
    }
  }
};

// Fresh, independent per-real-layer usage tracking -- this file's own
// Usage/Prices are sized only for the synthetic 2D grid (h2dCount/
// v2dCount) and cannot represent real per-layer state at all.
// pd35route (memory): 4-byte counters (were 8): a layer edge's usage is a
// few thousand at most; checkIndexWidth guards the index range.
struct RealUsage {
  std::vector<int32_t> h, v;
  explicit RealUsage(const RoutingGrid &g) : h(g.hCount(), 0), v(g.vCount(), 0) {}
};

// ---------------------------------------------------------------------------
// This file's own new mechanism: a joint via-cost/capacity-aware tree DP,
// replacing fr5route's independent-per-segment-then-stitch approach. See
// the file header for the full derivation. Via capacity model adapted
// directly from mroute.cpp (mroute.cpp:173-202), the only existing
// via-capacity precedent in this project.
// ---------------------------------------------------------------------------

// Via sites, per adjacent real layer pair (l, l+1), indexed by the lower
// layer: nLayers-1 planes of nx*ny tiles each.
size_t viaIndex(const RoutingGrid &g, int x, int y, int lowerLayer) {
  return (static_cast<size_t>(lowerLayer) * g.ny + y) * g.nx + x;
}
size_t viaCount(const RoutingGrid &g) {
  return static_cast<size_t>(std::max(g.nLayers - 1, 0)) * g.ny * g.nx;
}

// The .gr format has no via capacity field -- derived from "via spacing"
// instead, the same 1D cross-section approximation the format already
// uses for wire capacity. Uniform across every (x,y) for a given layer
// pair (spacing and tile size are grid-wide constants), so one value per
// layer pair, not a dense per-tile array; only usage varies by tile.
std::vector<int> viaCapacityPerLayerPair(const RoutingGrid &g) {
  std::vector<int> cap;
  for (int l = 0; l + 1 < g.nLayers; ++l) {
    long long spacing = std::max(g.viaSpacing[l], g.viaSpacing[l + 1]);
    long long dim = std::min(g.tileW, g.tileH);
    cap.push_back(spacing > 0 ? static_cast<int>(std::max(1LL, dim / spacing))
                               : std::numeric_limits<int>::max() / 4);
  }
  return cap;
}

// Real per-via-site usage, count-based (a flat +1 per crossing, matching
// mroute.cpp's own convention -- via capacity is about physical site
// count, not net width, unlike wire capacity).
struct RealViaUsage {
  std::vector<int32_t> usage; // pd35route: 4-byte (was 8)
  explicit RealViaUsage(const RoutingGrid &g) : usage(viaCount(g), 0) {
    // Part 215 (review F5): charge logs keep via indices in 32 bits (rvuIdx); a grid with more via sites stops here
    if (usage.size() > std::numeric_limits<uint32_t>::max()) {
      fail("design too large: more than 2^32 via sites (charge logs keep via indices in 32 bits)");
    }
  }
};

// ---------------------------------------------------------------------------
// This file's own new mechanism: per-net charge logs, so a net's committed
// layer assignment (both the wire usage its chosen layers charged and the
// via usage its chosen stacks charged) can be undone and redone exactly,
// cheaply, without a geometry re-walk -- the missing piece every `fr`
// generation through fr7route lacked, since assignLayers wrote directly
// into ru.usage/rvu.usage with no record of which indices were touched.
// Mirrors kroute.cpp's own ChargeRecord/undoCharge (kroute.cpp:798-ish/
// 520-528), ported: kroute logs one record per charged wire-edge run,
// this logs one entry per charged array index (ru.h/ru.v index plus the
// exact amount added, since wire charges are width-dependent, not a flat
// +1; rvu.usage entries are always a flat +1 so a bare index suffices).
// ---------------------------------------------------------------------------
// pd35route (memory): 8-byte charge entries (were 16) and 4-byte via
// indices (were 8); every layer-edge and via-site index fits 32 bits on any
// grid checkIndexWidth accepts.
struct ChargeEntry {
  uint32_t idx;
  int32_t amount;
};
struct NetCharge {
  std::vector<ChargeEntry> ruH, ruV;
  std::vector<uint32_t> rvuIdx;
};

// Fails loudly on a grid whose layer-edge or via-site count does not fit
// the 32-bit indices above.
void checkIndexWidth(const RoutingGrid &g) {
  const size_t lim = std::numeric_limits<uint32_t>::max();
  if (g.hCount() >= lim || g.vCount() >= lim || viaCount(g) >= lim) {
    fail("grid too large for 32-bit layer-edge indices");
  }
}

// Part 264: layer assignment's and the 3D pattern pass's dynamic programs keep a via stack's covered layers as a
// 64-bit mask, so a design may have at most 64 layers (ISPD 2008 and 2024 designs have 6 to 10).
constexpr int kMaxLayers = 64;
void checkLayerCount(const RoutingGrid &g) {
  if (g.nLayers > kMaxLayers) {
    fail("the design has " + std::to_string(g.nLayers) + " layers; this router handles at most " +
         std::to_string(kMaxLayers));
  }
}

void undoCharge(RealUsage &ru, RealViaUsage &rvu, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    ru.h[e.idx] -= e.amount;
  }
  for (const ChargeEntry &e : c.ruV) {
    ru.v[e.idx] -= e.amount;
  }
  for (size_t idx : c.rvuIdx) {
    rvu.usage[idx] -= 1;
  }
}

// pd33route: ISPD 2024 via demand (PD33ROUTE_VIA_DEMAND=1, the 2024 path
// only; HISTORY_COST_SWEEP.md Part 103). The contest evaluator charges a
// via between layers z and z+1 at GCell (x, y), for z >= 1, half a track
// on each of the two layer-z GCells beside (x, y) along z's direction (a
// full track on the one inside at the grid edge) -- unless the net has a
// layer-z wire covering (x, y), endpoints included; each (x, y, z) at most
// once per net. In toDesign's units (half tracks; GCell (x, y) on a
// horizontal layer is edge (x,y)-(x+1,y)) that is 1 unit on each of the two
// layer-z edges at tile (x, y), 2 on the one at the grid edge. Charged into
// RealUsage with the net's wires, so layer assignment's overflow, its
// reroute choice and its best-round rule all see it.
struct ViaDemandModel {
  bool on = false;
  std::vector<int> dir; // per layer: 0 horizontal, 1 vertical, -1 none
};
ViaDemandModel gViaDemand;

// Calls f(isHorizontal, edgeIndex, amount) for each edge a via through
// layer z at (x, y) charges.
template <class F>
void forViaDemandEdges(const RoutingGrid &g, int x, int y, int z, F f) {
  if (z < 1 || z >= static_cast<int>(gViaDemand.dir.size())) {
    return;
  }
  if (gViaDemand.dir[z] == 0) {
    if (x > 0 && x < g.nx - 1) {
      f(true, g.hIndex(x - 1, y, z), 1);
      f(true, g.hIndex(x, y, z), 1);
    } else if (x > 0) {
      f(true, g.hIndex(x - 1, y, z), 2);
    } else if (x < g.nx - 1) {
      f(true, g.hIndex(x, y, z), 2);
    }
  } else if (gViaDemand.dir[z] == 1) {
    if (y > 0 && y < g.ny - 1) {
      f(false, g.vIndex(x, y - 1, z), 1);
      f(false, g.vIndex(x, y, z), 1);
    } else if (y > 0) {
      f(false, g.vIndex(x, y - 1, z), 2);
    } else if (y < g.ny - 1) {
      f(false, g.vIndex(x, y, z), 2);
    }
  }
}

// Charges a net's via demand (its final segments: wires, vias, pin access)
// into ru, logging every entry in `charge` for undo.
void chargeViaDemand(const RoutingGrid &g, RealUsage &ru, const std::vector<Seg> &segs, NetCharge *charge) {
  if (!gViaDemand.on) {
    return;
  }
  auto key = [&](int x, int y, int z) {
    return (static_cast<long long>(z) * g.ny + y) * static_cast<long long>(g.nx) + x;
  };
  std::unordered_set<long long> covered, charged;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      continue;
    }
    for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        covered.insert(key(x, y, s.l1));
      }
    }
  }
  for (const Seg &s : segs) {
    if (s.l1 == s.l2 || s.x1 != s.x2 || s.y1 != s.y2) {
      continue;
    }
    for (int z = std::min(s.l1, s.l2); z < std::max(s.l1, s.l2); ++z) {
      long long k = key(s.x1, s.y1, z);
      if (z < 1 || covered.count(k) || !charged.insert(k).second) {
        continue;
      }
      forViaDemandEdges(g, s.x1, s.y1, z, [&](bool h, size_t idx, int amount) {
        if (h) {
          ru.h[idx] += amount;
          if (charge) {
            charge->ruH.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
          }
        } else {
          ru.v[idx] += amount;
          if (charge) {
            charge->ruV.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
          }
        }
      });
    }
  }
}

// pd33route: layer assignment priced in the ISPD 2024 score's own terms
// (PD33ROUTE_LA_COST=score; needs PD33ROUTE_VIA_DEMAND=1; Part 103). The
// evaluator charges each routing-layer GCell w_z * loss(demand, capacity),
// loss = exp(0.5 * (d - c)) in tracks when c > 0.001, exp(0.75 * 2d) when c
// is 0 and d > 0 -- soft: one track over a full GCell costs 5 (e^0.5 - 1)
// = 3.2 at weight 5, less than one via (4). NTHU's cost (overflow as a hard
// constraint, then vias) buys vias to avoid any overflow; this one pays for
// each tile and each via-demand charge its exact marginal score,
// w_z (loss(d + a) - loss(d)), and unitVia per via. Wirelength does not
// depend on the layer, so it is left out. In negotiation rounds a net's new
// assignment is kept only if it lowers the score over the edges its old and
// new charges touch plus its own via cost -- the exact change in the total,
// since the score is a sum over GCells -- so the total never rises and the
// best-round restore (by overflow) is skipped.
struct ScoreModel {
  bool on = false;
  double roundGain = 0; // score removed by the current round's accepted nets
  std::vector<double> w;          // per layer
  double unitVia = 0;
  // Part 222 (2026-11-29): the evaluator's idle loss of the GCells no edge reaches -- the last column of every
  // horizontal layer and the last row of every vertical one (an edge belongs to its lower-left GCell). Constant: those
  // cells never carry demand. Zero on the 2024 designs (their boundary cells have no capacity), 7772 on visible ariane.
  double boundaryFloor = 0;
  std::vector<double> capH, capV; // tracks, per edge index (the GCell's)
  // pd35route (memory): when a design has at most 256 distinct capacity
  // values (mempool_cluster: 88), each edge keeps a 1-byte index into
  // capTable instead of a double -- the same doubles, an eighth of the
  // memory. capH / capV are then empty (tests fill them directly).
  std::vector<uint8_t> capIdxH, capIdxV;
  std::vector<double> capTable;
  // pd36route: lossTable[k * (kLossMaxDh + 1) + dh] = g24Loss(dh,
  // capTable[k]), filled by buildLossTable once capTable is final.
  static constexpr int kLossMaxDh = 511;
  std::vector<double> lossTable;
  double capOf(bool h, size_t i) const {
    if (h) {
      return capIdxH.empty() ? capH[i] : capTable[capIdxH[i]];
    }
    return capIdxV.empty() ? capV[i] : capTable[capIdxV[i]];
  }
  // pd35route: the pattern reroute's wirelength term.
  double unitLength = 0;
  std::vector<long long> xPitch, yPitch;
};
ScoreModel gScore;

// pd39route (Part 133): timing-driven layer choice, ISPD 2025 (off unless
// PD39ROUTE_TIMING_LAYERS is set). A 2025 .net gives every pin a slack
// (seconds); a net's is its lowest. Nets with negative slack fall in three
// classes by slack / the design's worst (>= 0.1, >= 0.4, >= 0.7 -- near-zero
// slack stays unclassed, CLAUDE.md "Net typing"), and a classed net's wire on
// layer l costs, per GCell step, its wirelength term times k[class] x
// R_l / max R in addition: delay-weighted wirelength, steering critical nets
// to the upper metal (NanGate45: metal9-10 have ~1/95 of metal2's resistance).
// Layer assignment's dynamic program and the 3D pattern passes both add it,
// for the net they are placing (tLayerBias).
struct TimingLayerModel {
  bool on = false;
  std::vector<float> slack;                 // per Design net (id order); NaN = no value
  std::vector<uint8_t> cls;                 // per net: 0 (unclassed) .. 3 (most critical)
  double k[4] = {0, 0, 0, 0};               // per class
  std::vector<double> relR;                 // per layer: R_l / max R
  // Part 133: PD39ROUTE_POWER_LAYERS -- every net's wire on layer l also
  // pays kp x C_l / max C (switching power grows with wire capacitance;
  // NanGate45's metal4-8 have the most, metal9-10 the least).
  double kp = 0;
  std::vector<double> relC;                 // per layer: C_l / max C (empty: no power term)
  // Part 133: PD39ROUTE_TIMING_REF -- the slack the classes are measured
  // against: < 0, the worst; else the refQ-quantile of the negative slacks
  // (one outlier net no longer leaves every other net unclassed).
  double refQ = -1;
  double worstSlack = 0; // the lowest net slack (classify sets it; the weight scaling's slack)
  // Part 133 calibration: PD39ROUTE_TIMING_KMIN -- after any scaling, the top
  // class's k is at least this (all three scaled together). On 8 designs a
  // weak bias made timing worse (it lifts parts of a critical net, adding
  // vias, without enough low-resistance wire); every timing win had k3 >= ~17.
  double kMin = 0;
  void applyFloor() {
    if (kMin > 0 && k[3] > 0 && k[3] < kMin) {
      const double f = kMin / k[3];
      for (int c = 1; c <= 3; ++c) {
        k[c] *= f;
      }
    }
  }
  std::vector<std::vector<double>> bias;    // [class][layer] = k[class] * relR[layer] + kp * relC[layer]
  bool rowOn[4] = {false, false, false, false};
  double rowMax[4] = {0, 0, 0, 0};
  size_t counts[4] = {0, 0, 0, 0};
  // PD39ROUTE_TIMING_GATE=1: a layer's lower resistance counts only on a
  // GCell edge with room for the net; on a full one the wire pays k[class]
  // (the highest resistance's term), so the bias never buys overflow.
  bool gate = false;
  // Part 205: PD39ROUTE_TIMING_BENEFIT=g[,M[,P]] -- the timing term of a classed net's bias times
  // (W / W_ref)^g within [1/M, M], W = (HPWL + P x sinks) x sinks in GCell steps (P: a sink pin's capacitance in
  // steps of wire), W_ref the median W of the classed nets. Part 204: the bias pulls every step of a classed net
  // alike, while a step's benefit from a low-R layer -- (C downstream) x (critical sinks downstream) -- varies by
  // orders of magnitude between nets; the same layers handed out by benefit inside 8 x 8-GCell blocks cut the
  // modelled critical delay by two thirds, re-ordering inside a net by 2-6%. So the weight is per net: a long net
  // with many sinks bids more for metal9-10 than a short two-pin one. The power term is not scaled. Off (g 0):
  // byte-identical.
  std::vector<float> hpwl, sinks; // per net, from the reader (pins' bounding box half-perimeter; pins - 1)
  std::vector<float> mult;        // per net: the timing term's multiplier (empty: off)
  // Part 245: PD39ROUTE_POWER_MULT=<file> -- a multiplier per net for the power term (kp x C_l / max C) of its class
  // row and of its path-aware tree rows (TimingTree::Entry::pm), first use the driver's switching activity relative to
  // the wire-weighted mean, so the term's total pull is unchanged and lands on wire that switches (Part 245 A0: on
  // visible mempool_group 47% of signal wire is on nets that never switch). A net with its own row
  // (PD39ROUTE_TIMING_ROWS) keeps the row as given: its power part is the rows file's. Empty: off, byte-identical.
  std::vector<float> pmult;       // per net (empty: off)
  // Part 215: PD39ROUTE_TIMING_ROWS=<file> -- a listed net's whole bias row (one value per layer, timing and power
  // together) given outright, in place of its class's row and any multiplier: a delay model computed outside the
  // router (first use: Elmore with the driver's resistance) is scored without a rebuild. Empty: off.
  std::vector<int32_t> rowOf;     // per net: index of its row in rowVals / rowL, or -1
  std::vector<double> rowVals;    // rows, rowL values each
  size_t rowL = 0;
  // benefitQ (the fourth field): the reference W. In [0, 1]: that quantile of the classed nets' W (0.5: the first
  // form, which only raised the pull -- the low tail of W is tight, no net fell below 0.78 -- and bought overflow:
  // ariane -4.054 -> -4.073, mempool_tile_wrap -0.926 -> -0.625, Part 205). -1 (default): the W_ref at which the
  // wire-weighted mean multiplier is 1, so the total pull is unchanged and only its distribution moves -- what
  // Part 204's ceiling measured.
  double benefitG = 0, benefitM = 8, benefitP = 7, benefitRef = 0, benefitQ = -1;
  size_t benefitHi = 0, benefitLo = 0; // trace: nets at the upper / lower bound
  void setBenefit() {
    mult.clear();
    benefitHi = benefitLo = 0;
    if (!(benefitG > 0) || hpwl.size() != cls.size() || sinks.size() != cls.size()) {
      return;
    }
    std::vector<double> w(cls.size(), 0.0), classed;
    for (size_t i = 0; i < cls.size(); ++i) {
      if (cls[i] > 0) {
        const double sk = std::max(1.0f, sinks[i]);
        w[i] = (static_cast<double>(hpwl[i]) + benefitP * sk) * sk;
        classed.push_back(w[i]);
      }
    }
    if (classed.empty()) {
      return;
    }
    auto multOf = [&](double wi, double ref) {
      return std::min(benefitM, std::max(1.0 / benefitM, std::pow(wi / ref, benefitG)));
    };
    if (benefitQ >= 0) {
      const size_t at = std::min(classed.size() - 1, static_cast<size_t>(benefitQ * static_cast<double>(classed.size())));
      std::nth_element(classed.begin(), classed.begin() + static_cast<std::ptrdiff_t>(at), classed.end());
      benefitRef = classed[at] > 0 ? classed[at] : 1.0;
    } else { // the mean multiplier, weighted by wire (HPWL + 1), is 1: bisection on log W_ref (the mean falls as it rises)
      double lo = std::log(*std::min_element(classed.begin(), classed.end()) / (benefitM * benefitM + 1.0) + 1e-300);
      double hi = std::log(*std::max_element(classed.begin(), classed.end()) * (benefitM * benefitM + 1.0) + 1e-300);
      double len = 0;
      for (size_t i = 0; i < cls.size(); ++i) {
        if (cls[i] > 0) {
          len += hpwl[i] + 1.0;
        }
      }
      for (int it = 0; it < 80; ++it) {
        const double mid = 0.5 * (lo + hi), ref = std::exp(mid);
        double sum = 0;
        for (size_t i = 0; i < cls.size(); ++i) {
          if (cls[i] > 0) {
            sum += multOf(w[i], ref) * (hpwl[i] + 1.0);
          }
        }
        (sum > len ? lo : hi) = mid;
      }
      benefitRef = std::exp(0.5 * (lo + hi));
    }
    mult.assign(cls.size(), 1.0f);
    for (size_t i = 0; i < cls.size(); ++i) {
      if (cls[i] > 0) {
        double m = std::pow(w[i] / benefitRef, benefitG);
        if (m >= benefitM) {
          m = benefitM;
          ++benefitHi;
        } else if (m <= 1.0 / benefitM) {
          m = 1.0 / benefitM;
          ++benefitLo;
        }
        mult[i] = static_cast<float>(m);
      }
    }
  }
  const double *biasFor(const Net *n) const {
    if (!on || !n || n->id < 0 || static_cast<size_t>(n->id) >= cls.size()) {
      return nullptr;
    }
    const uint8_t c = cls[static_cast<size_t>(n->id)];
    return rowOn[c] ? bias[c].data() : nullptr;
  }
  double biasMaxFor(const Net *n) const {
    if (!biasFor(n)) {
      return 0.0;
    }
    return rowMax[cls[static_cast<size_t>(n->id)]];
  }
  // classes from slack (the thresholds above); returns the reference slack
  // (the worst, or the refQ-quantile of the negative slacks)
  double classify() {
    double worst = 0;
    std::vector<float> neg;
    for (float v : slack) {
      if (v == v && v < 0) {
        worst = std::min(worst, static_cast<double>(v));
        neg.push_back(v);
      }
    }
    worstSlack = worst;
    if (refQ >= 0 && !neg.empty()) {
      const size_t at = std::min(neg.size() - 1, static_cast<size_t>(refQ * static_cast<double>(neg.size())));
      std::nth_element(neg.begin(), neg.begin() + static_cast<std::ptrdiff_t>(at), neg.end());
      worst = neg[at];
    }
    cls.assign(slack.size(), 0);
    for (size_t c = 0; c < 4; ++c) {
      counts[c] = 0;
    }
    for (size_t i = 0; i < slack.size(); ++i) {
      const float v = slack[i];
      uint8_t c = 0;
      if (worst < 0 && v == v && v < 0) {
        const double r = std::min(1.0, v / worst);
        c = r >= 0.7 ? 3 : r >= 0.4 ? 2 : r >= 0.1 ? 1 : 0;
      }
      cls[i] = c;
      ++counts[c];
    }
    const size_t L = std::max(relR.size(), relC.size());
    bias.assign(4, std::vector<double>(L, 0.0));
    for (int c = 0; c < 4; ++c) {
      rowOn[c] = false;
      rowMax[c] = 0;
      for (size_t l = 0; l < L; ++l) {
        if (c > 0 && l < relR.size()) {
          bias[c][l] += k[c] * relR[l];
        }
        if (l < relC.size()) {
          bias[c][l] += kp * relC[l];
        }
        rowOn[c] = rowOn[c] || bias[c][l] != 0.0;
        rowMax[c] = std::max(rowMax[c], bias[c][l]);
      }
    }
    return worst;
  }
};
TimingLayerModel gTiming;

// pd39route (Part 134): PD39ROUTE_TIMING_SLACK=<file> -- the nets' slack as OpenROAD measured it on a
// routed solution (gr/timing_loop.py writes it), in place of the input's pin slack. One line per net:
// "<net index in the .net's order> <slack, seconds>"; '#' lines are comments. Every net not listed
// gets no slack (unclassed). Fails on a malformed line, an index out of range or a non-finite slack.
bool loadSlackOverride(const std::string &path, size_t nNets, std::vector<float> &slack, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  slack.assign(nNets, std::numeric_limits<float>::quiet_NaN());
  std::string line;
  size_t lineNo = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    long long idx = -1;
    double v = 0;
    std::string extra;
    if (!(ls >> idx >> v) || (ls >> extra) || idx < 0 || static_cast<size_t>(idx) >= nNets || !std::isfinite(v)) {
      err = path + ":" + std::to_string(lineNo) + ": expected '<net index 0.." + std::to_string(nNets - 1) +
            "> <slack>', got '" + line + "'";
      return false;
    }
    slack[static_cast<size_t>(idx)] = static_cast<float>(v);
  }
  return true;
}
// pd39route (Part 215): PD39ROUTE_TIMING_ROWS=<file> -- one line per listed net: "<net index> <v_1> ... <v_L>",
// one value per layer, each finite and in [0, 1e6]; '#' lines are comments. Fails on a malformed line, a wrong
// number of values, an index out of range or listed twice.
bool loadTimingRows(const std::string &path, size_t nNets, size_t L, std::vector<int32_t> &rowOf,
                    std::vector<double> &vals, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  rowOf.assign(nNets, -1);
  vals.clear();
  std::string line;
  size_t lineNo = 0;
  int32_t rows = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    long long idx = -1;
    std::vector<double> v;
    std::string tok;
    bool ok = static_cast<bool>(ls >> idx) && idx >= 0 && static_cast<size_t>(idx) < nNets;
    while (ok && ls >> tok) {
      char *end = nullptr;
      const double x = std::strtod(tok.c_str(), &end);
      if (!end || *end || !std::isfinite(x) || x < 0 || x > 1e6) {
        ok = false;
      } else {
        v.push_back(x);
      }
    }
    if (!ok || v.size() != L || rowOf[static_cast<size_t>(idx)] >= 0) {
      err = path + ":" + std::to_string(lineNo) + ": expected '<net index 0.." + std::to_string(nNets - 1) + "> " +
            "followed by " + std::to_string(L) + " values in [0, 1e6]', each net once, got '" + line + "'";
      return false;
    }
    rowOf[static_cast<size_t>(idx)] = rows++;
    vals.insert(vals.end(), v.begin(), v.end());
  }
  return true;
}

// pd39route (Part 207): PD39ROUTE_TIMING_MULT=<file> -- a multiplier per net for the timing term of its bias
// (the power term is not scaled), in place of PD39ROUTE_TIMING_BENEFIT's own formula: any per-net weighting can
// then be scored without a rebuild (first use: the driver's resistance, from the DEF and the Liberty library).
// One line per net: "<net index in the .net's order> <multiplier>"; '#' lines are comments; a net not listed
// keeps 1. Fails on a malformed line, an index out of range, or a multiplier that is not in (0, 1e6].
// Part 245: PD39ROUTE_POWER_MULT reads the same format through allowZero (a net that never switches pays no power term).
bool loadTimingMult(const std::string &path, size_t nNets, std::vector<float> &mult, size_t &listed, std::string &err,
                    bool allowZero = false) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  mult.assign(nNets, 1.0f);
  listed = 0;
  std::string line;
  size_t lineNo = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    long long idx = -1;
    double v = 0;
    std::string extra;
    if (!(ls >> idx >> v) || (ls >> extra) || idx < 0 || static_cast<size_t>(idx) >= nNets || !std::isfinite(v) ||
        !(allowZero ? v >= 0 : v > 0) || v > 1e6) {
      err = path + ":" + std::to_string(lineNo) + ": expected '<net index 0.." + std::to_string(nNets - 1) +
            "> <multiplier in " + (allowZero ? "[0" : "(0") + ", 1e6]>', got '" + line + "'";
      return false;
    }
    mult[static_cast<size_t>(idx)] = static_cast<float>(v);
    ++listed;
  }
  return true;
}
// the net being placed: its per-layer multipliers, or nullptr (no bias)
thread_local const double *tLayerBias = nullptr;
thread_local double tLayerBiasMax = 0; // that net's k[class] (the gate's full-edge term)
struct LayerBiasScope {
  const double *prev;
  double prevMax;
  double row[16]; // Part 205: this net's own row when the benefit weighting scales its timing term
  explicit LayerBiasScope(const Net *n) : prev(tLayerBias), prevMax(tLayerBiasMax) {
    tLayerBias = gTiming.biasFor(n);
    tLayerBiasMax = gTiming.biasMaxFor(n);
    if (tLayerBias && !gTiming.mult.empty()) {
      const size_t i = static_cast<size_t>(n->id);
      const uint8_t c = gTiming.cls[i];
      const size_t L = gTiming.bias[c].size();
      const double m = gTiming.mult[i];
      if (c > 0 && m != 1.0 && L <= 16) {
        double mx = 0;
        for (size_t l = 0; l < L; ++l) {
          row[l] = gTiming.bias[c][l] + (m - 1.0) * (l < gTiming.relR.size() ? gTiming.k[c] * gTiming.relR[l] : 0.0);
          mx = std::max(mx, row[l]);
        }
        tLayerBias = row;
        tLayerBiasMax = mx;
      }
    }
    if (tLayerBias && !gTiming.pmult.empty() && gTiming.kp > 0) { // Part 245: the power term per net
      const size_t i = static_cast<size_t>(n->id);
      const size_t L = gTiming.bias[gTiming.cls[i]].size();
      const double m = gTiming.pmult[i];
      if (m != 1.0 && L <= 16) {
        const double *src = tLayerBias; // the class row, or this scope's own row (row[], updated in place)
        double mx = 0;
        for (size_t l = 0; l < L; ++l) {
          row[l] = src[l] + (m - 1.0) * (l < gTiming.relC.size() ? gTiming.kp * gTiming.relC[l] : 0.0);
          mx = std::max(mx, row[l]);
        }
        tLayerBias = row;
        tLayerBiasMax = mx;
      }
    }
    if (n && !gTiming.rowOf.empty() && n->id >= 0 && static_cast<size_t>(n->id) < gTiming.rowOf.size() &&
        gTiming.rowOf[static_cast<size_t>(n->id)] >= 0) { // Part 215: the net's own row, outright
      const double *r = gTiming.rowVals.data() + static_cast<size_t>(gTiming.rowOf[static_cast<size_t>(n->id)]) * gTiming.rowL;
      tLayerBias = r;
      tLayerBiasMax = *std::max_element(r, r + gTiming.rowL);
    }
  }
  ~LayerBiasScope() {
    tLayerBias = prev;
    tLayerBiasMax = prevMax;
  }
};
// The bias multiplier on one GCell edge of layer l, `demand` the edge's
// usage with the net on it (half tracks) and `cap` its capacity (tracks).
inline double layerBiasAt(int l, long long demand, double cap) {
  if (gTiming.gate && static_cast<double>(demand) > 2.0 * cap) {
    return tLayerBiasMax;
  }
  return tLayerBias[l];
}

// Part 227 (#1 of recaps/unexplored-2026-11-26.md): PD39ROUTE_TIMING_TREE=<file> -- path-aware Elmore weights. A
// listed net's wire is weighed per GCell step by where the step sits in its tree, rooted at the driver, instead of
// one row for the whole net (PD39ROUTE_TIMING_ROWS, Part 215). Putting a step of length 1 um on layer l changes the
// net's criticality-weighted Elmore delay sum_s crit_s x delay_s by
//     w(l) = C_l x A + R_l x B,
//     A = R_drv x crit_total + sum over the steps f above this one of r x crit_below(f) + r / 2 x crit_below(v)
//         (the resistance each critical sink shares with the step: the step's capacitance loads them through it),
//     B = crit_below(v) x C_down,  C_down = (steps below v + 1/2) x um x c + the sink pins' capacitance below v
// (v the step's far end; r, c: the mean R and C of metal2-L per GCell step and per um, standing in for the wire's
// unknown layers above and below). Its row on the step is knet x w(l) + kp x C_l / max C, the same form and units as
// elmore_rows.py's per-net row, which is the special case A = R_drv, B = one C_down for the whole net. With the
// sinks' crit summing to 1 the two agree in size at the driver; what changes is the order of the layers along the
// tree (Part 224's offline check: 9.6-22.9% of layer pairs ordered differently). A listed net whose driver or some
// sink is not on its tree keeps its row (counted). Off: nothing here runs, so the routes are byte-identical.
//
// The file: '#' lines are comments; first a line "tree <um> <kp>" (GCell width in microns, the power term's
// weight), then one line per net: "<net index> <knet> <R_drv kOhm> <m> m x (<pin> <cap fF> <crit>)", <pin> the
// sink's index in the net's pin list (1 .. pins - 1; pin 0 is the driver), so its tile is the router's own (the
// access point it chose); knet > 0, every value finite, cap and crit >= 0, crit summing to 1 (+-1e-3).
struct TimingTree {
  struct Sink {
    int pin;          // index in the net's pins (>= 1)
    double cap, crit;
  };
  struct Entry {
    double knet = 0, rdrv = 0;
    double pm = 1; // Part 245: the net's power multiplier (PD39ROUTE_POWER_MULT; 1 when off)
    uint32_t s0 = 0, s1 = 0; // its sinks, [s0, s1) in sinks
  };
  double um = 0, kp = 0;
  std::vector<int32_t> of;        // per net: its entry, or -1
  std::vector<Entry> entries;
  std::vector<Sink> sinks;
  std::vector<double> R, C;       // per layer, kOhm/um and fF/um (PD39ROUTE_LAYER_R / _C)
  double rstep = 0, cstepUm = 0;  // the mean R of metal2-L per GCell step; the mean C per um
  double cmax = 0;
  bool on() const { return !entries.empty(); }
  const Entry *entryFor(const Net *n) const {
    if (!n || n->id < 0 || static_cast<size_t>(n->id) >= of.size() || of[static_cast<size_t>(n->id)] < 0) {
      return nullptr;
    }
    return &entries[static_cast<size_t>(of[static_cast<size_t>(n->id)])];
  }
  // counters (trace): trees given path-aware rows, and fallbacks to the net's row (driver or a sink off its tree)
  std::atomic<size_t> used{0}, fellBack{0};
  void setLayers(const std::vector<double> &r, const std::vector<double> &c) {
    R = r;
    C = c;
    double rs = 0, cs = 0;
    for (size_t l = 1; l < R.size(); ++l) {
      rs += R[l];
      cs += C[l];
    }
    const double n = static_cast<double>(R.size() > 1 ? R.size() - 1 : 1);
    rstep = um * rs / n;
    cstepUm = cs / n;
    cmax = C.empty() ? 0 : *std::max_element(C.begin(), C.end());
  }
  // A and B (see above) of every edge of a rooted tree, averaged over the edge's steps. Nodes 0..N-1; `order` lists
  // them root first, every node after its parent; parent[v] (root: -1), len[v] the steps of the edge parent -> v,
  // cap[v] / crit[v] the sink pins at v. A[v], B[v] belong to the edge parent -> v (the root's are 0).
  void nodeAB(const Entry &e, const std::vector<int> &order, const std::vector<int> &parent,
              const std::vector<int> &len, const std::vector<double> &cap, const std::vector<double> &crit,
              std::vector<double> &A, std::vector<double> &B) const {
    const size_t N = parent.size();
    static thread_local std::vector<double> bSteps, bCap, bCrit, shared;
    bSteps.assign(N, 0.0);
    bCap.assign(cap.begin(), cap.end());
    bCrit.assign(crit.begin(), crit.end());
    for (size_t k = order.size(); k-- > 1;) {
      const size_t v = static_cast<size_t>(order[k]), u = static_cast<size_t>(parent[v]);
      bSteps[u] += bSteps[v] + len[v];
      bCap[u] += bCap[v];
      bCrit[u] += bCrit[v];
    }
    A.assign(N, 0.0);
    B.assign(N, 0.0);
    shared.assign(N, 0.0);
    shared[static_cast<size_t>(order[0])] = e.rdrv * bCrit[static_cast<size_t>(order[0])];
    for (size_t k = 1; k < order.size(); ++k) {
      const size_t v = static_cast<size_t>(order[k]), u = static_cast<size_t>(parent[v]);
      const double n = len[v], cb = bCrit[v];
      A[v] = shared[u] + rstep * cb * n / 2.0;
      B[v] = cb * ((bSteps[v] + n / 2.0) * um * cstepUm + bCap[v]);
      shared[v] = shared[u] + rstep * cb * n;
    }
  }
  // The row of one step from its A and B: knet x (C_l x A + R_l x B) + pm x kp x C_l / max C.
  double rowAt(const Entry &e, double A, double B, size_t l) const {
    return e.knet * (C[l] * A + R[l] * B) + (cmax > 0 ? e.pm * kp * C[l] / cmax : 0.0);
  }
  // rows[v * L + l] and rmax[v] for every edge parent -> v (nodeAB's inputs; the root's row is unused)
  void edgeRows(const Entry &e, const std::vector<int> &order, const std::vector<int> &parent,
                const std::vector<int> &len, const std::vector<double> &cap, const std::vector<double> &crit,
                std::vector<double> &rows, std::vector<double> &rmax) const {
    static thread_local std::vector<double> A, B;
    nodeAB(e, order, parent, len, cap, crit, A, B);
    const size_t N = parent.size(), L = R.size();
    rows.assign(N * L, 0.0);
    rmax.assign(N, 0.0);
    for (size_t k = 1; k < order.size(); ++k) {
      const size_t v = static_cast<size_t>(order[k]);
      for (size_t l = 0; l < L; ++l) {
        rows[v * L + l] = rowAt(e, A[v], B[v], l);
        rmax[v] = std::max(rmax[v], rows[v * L + l]);
      }
    }
  }
};
TimingTree gTimingTree;

// pinCount (optional): each net's pin count, to refuse a sink index past its pins at load time
// loadTimingTree, part 1: the next statements of the test
template <class T0, class T1> void loadTimingTreePart1(T0 &nNets, T1 &tt) {
  tt.of.assign(nNets, -1);
  tt.entries.clear();
  tt.sinks.clear();
}

/// Reads one finite number from a timing-tree line into x; false if the token is missing or not a number.
static bool timingTreeNumber(std::istringstream &ls, double &x) {
  std::string tok;
  if (!(ls >> tok)) {
    return false;
  }
  char *end = nullptr;
  x = std::strtod(tok.c_str(), &end);
  return end && !*end && std::isfinite(x);
}

/// Reads one plain non-negative decimal (at most 9 digits) from a timing-tree line into v; false if it is not one.
static bool timingTreeIndex(std::istringstream &ls, int &v) {
  std::string tok;
  if (!(ls >> tok) || tok.empty() || tok.size() > 9 || tok.find_first_not_of("0123456789") != std::string::npos) {
    return false;
  }
  v = std::stoi(tok);
  return true;
}

// loadTimingTree, part 1: the next statements of the test
template <class T0, class T1> void loadTimingTreeXPart1(T0 &nNets, T1 &tt) {
  loadTimingTreePart1(nNets, tt);
}

bool loadTimingTree(const std::string &path, size_t nNets, TimingTree &tt, std::string &err,
                    const std::vector<size_t> *pinCount = nullptr) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  loadTimingTreeXPart1(nNets, tt);
  std::string line;
  size_t lineNo = 0;
  bool header = false;
  auto bad = [&](const std::string &what) {
    err = path + ":" + std::to_string(lineNo) + ": " + what + ", got '" + line + "'";
    return false;
  };
  auto num = [](std::istringstream &ls, double &x) { return timingTreeNumber(ls, x); };
  auto index = [](std::istringstream &ls, int &v) { return timingTreeIndex(ls, v); };
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    std::string extra;
    if (!header) {
      std::string w;
      if (!(ls >> w) || w != "tree" || !num(ls, tt.um) || !num(ls, tt.kp) || (ls >> extra) || !(tt.um > 0) ||
          tt.kp < 0) {
        return bad("expected the header 'tree <GCell width in um, > 0> <kp >= 0>'");
      }
      header = true;
      continue;
    }
    long long idx = -1;
    TimingTree::Entry e;
    double m = -1;
    if (!(ls >> idx) || idx < 0 || static_cast<size_t>(idx) >= nNets || !num(ls, e.knet) || !(e.knet > 0) ||
        !num(ls, e.rdrv) || e.rdrv < 0 || !num(ls, m) || m < 1 || m != std::floor(m) || m > 1e6) {
      return bad("expected '<net index 0.." + std::to_string(nNets - 1) +
                 "> <knet > 0> <R_drv >= 0> <sinks >= 1>' and the sinks");
    }
    if (tt.of[static_cast<size_t>(idx)] >= 0) {
      return bad("net " + std::to_string(idx) + " listed twice");
    }
    e.s0 = static_cast<uint32_t>(tt.sinks.size());
    double critSum = 0;
    for (long long k = 0; k < static_cast<long long>(m); ++k) {
      TimingTree::Sink sk{};
      if (!index(ls, sk.pin) || sk.pin < 1 || !num(ls, sk.cap) || !num(ls, sk.crit) || sk.cap < 0 || sk.crit < 0) {
        return bad("sink " + std::to_string(k + 1) + " of " + std::to_string(static_cast<long long>(m)) +
                   ": expected '<pin >= 1> <cap >= 0> <crit >= 0>'");
      }
      if (pinCount && static_cast<size_t>(sk.pin) >= (*pinCount)[static_cast<size_t>(idx)]) {
        return bad("sink pin " + std::to_string(sk.pin) + " of net " + std::to_string(idx) + ", which has " +
                   std::to_string((*pinCount)[static_cast<size_t>(idx)]) + " pins");
      }
      critSum += sk.crit;
      tt.sinks.push_back(sk);
    }
    if (ls >> extra) {
      return bad("text after the last sink");
    }
    if (std::fabs(critSum - 1.0) > 1e-3) {
      return bad("the sinks' crit sums to " + std::to_string(critSum) + ", not 1");
    }
    e.s1 = static_cast<uint32_t>(tt.sinks.size());
    tt.of[static_cast<size_t>(idx)] = static_cast<int32_t>(tt.entries.size());
    tt.entries.push_back(e);
  }
  if (!header) {
    lineNo = 0;
    line = "";
    return bad("no 'tree <um> <kp>' header");
  }
  return true;
}

// Part 227: the rows of a layer-assignment tree's edges for the net being placed (set by TreeRowsScope around
// layerAssignDP; nullptr: the net's row, tLayerBias, as before). Indexed by the edge: rows[e * L + l], rmax[e].
thread_local const double *tEdgeRows = nullptr;
thread_local const double *tEdgeRowMax = nullptr;
inline double rowBiasAt(const double *row, double rowMax, int l, long long demand, double cap) {
  if (gTiming.gate && static_cast<double>(demand) > 2.0 * cap) {
    return rowMax;
  }
  return row[l];
}

// loss in half-track units (dh = demand in half tracks, c in tracks).
inline double g24Loss(long long dh, double c) {
  if (c > 0.001) {
    return detmath::exp(0.5 * ((static_cast<double>(dh) - 2.0 * c) / 2.0));
  }
  if (c >= 0 && dh > 0) {
    return detmath::exp(0.75 * static_cast<double>(dh));
  }
  return 0.0;
}

inline int edgeLayerOf(const RoutingGrid &g, bool h, size_t idx) {
  size_t plane = h ? static_cast<size_t>(g.ny) * static_cast<size_t>(g.nx - 1)
                   : static_cast<size_t>(g.ny - 1) * static_cast<size_t>(g.nx);
  return static_cast<int>(idx / plane);
}

// pd36route: fills gScore.lossTable from gScore.capTable (empty when there
// is no capacity table).
void buildLossTable() {
  gScore.lossTable.clear();
  if (gScore.capTable.empty()) {
    return;
  }
  const size_t row = ScoreModel::kLossMaxDh + 1;
  gScore.lossTable.resize(gScore.capTable.size() * row);
  for (size_t k = 0; k < gScore.capTable.size(); ++k) {
    for (int dh = 0; dh <= ScoreModel::kLossMaxDh; ++dh) {
      gScore.lossTable[k * row + static_cast<size_t>(dh)] = g24Loss(dh, gScore.capTable[k]);
    }
  }
}

// The score change of adding `amount` half tracks to an edge now at `cur`.
inline double scoreMarginal(const RoutingGrid &g, bool h, size_t idx, long long cur, int amount) {
  // pd36route: the same two losses from the table when both demands fit.
  const std::vector<uint8_t> &ci = h ? gScore.capIdxH : gScore.capIdxV;
  if (!gScore.lossTable.empty() && !ci.empty() && cur >= 0 && amount >= 0 &&
      cur + amount <= ScoreModel::kLossMaxDh) {
    const double *row = &gScore.lossTable[static_cast<size_t>(ci[idx]) * (ScoreModel::kLossMaxDh + 1)];
    return gScore.w[edgeLayerOf(g, h, idx)] * (row[cur + amount] - row[cur]);
  }
  double c = gScore.capOf(h, idx);
  return gScore.w[edgeLayerOf(g, h, idx)] * (g24Loss(cur + amount, c) - g24Loss(cur, c));
}

// pd36route: g24Loss(dh, capOf(h, idx)) from the loss table when it fits.
inline double edgeLoss(bool h, size_t idx, long long dh) {
  const std::vector<uint8_t> &ci = h ? gScore.capIdxH : gScore.capIdxV;
  if (!gScore.lossTable.empty() && !ci.empty() && dh >= 0 && dh <= ScoreModel::kLossMaxDh) {
    return gScore.lossTable[static_cast<size_t>(ci[idx]) * (ScoreModel::kLossMaxDh + 1) + static_cast<size_t>(dh)];
  }
  return g24Loss(dh, gScore.capOf(h, idx));
}

// The score over every edge either charge touches, at the current usage.
double localScore(const RoutingGrid &g, const RealUsage &ru, const NetCharge &a, const NetCharge &b) {
  // pd39route: the distinct edges in index order (sorted vectors, not hash
  // sets): a hash set's order differs between standard libraries, and
  // floating-point addition is not associative.
  std::vector<size_t> hs, vs;
  for (const NetCharge *c : {&a, &b}) {
    for (const ChargeEntry &e : c->ruH) {
      hs.push_back(e.idx);
    }
    for (const ChargeEntry &e : c->ruV) {
      vs.push_back(e.idx);
    }
  }
  for (std::vector<size_t> *v : {&hs, &vs}) {
    std::sort(v->begin(), v->end());
    v->erase(std::unique(v->begin(), v->end()), v->end());
  }
  double total = 0;
  for (size_t idx : hs) {
    total += gScore.w[edgeLayerOf(g, true, idx)] * edgeLoss(true, idx, ru.h[idx]);
  }
  for (size_t idx : vs) {
    total += gScore.w[edgeLayerOf(g, false, idx)] * edgeLoss(false, idx, ru.v[idx]);
  }
  return total;
}

// The exact inverse of undoCharge, replaying the same logged entries
// forward -- used both to redo a rejected reprocessing attempt's old
// charge and to restore a net to a best-known-round snapshot at the end
// of the negotiation loop.
void applyCharge(RealUsage &ru, RealViaUsage &rvu, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    ru.h[e.idx] += e.amount;
  }
  for (const ChargeEntry &e : c.ruV) {
    ru.v[e.idx] += e.amount;
  }
  for (size_t idx : c.rvuIdx) {
    rvu.usage[idx] += 1;
  }
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: LIFO-relaxable history cost on via sites,
// a direct port of kroute.cpp's own Prices::histH/streakH/histOpsH and
// updateHistory (kroute.cpp's own header has the full derivation) -- keyed
// by via-site index (viaIndex, one flat array) instead of separate H/V
// wire-edge arrays, since a via site is a single resource, not a
// direction-split pair. Reuses HistOp and kHistoryCap, already defined
// above for the 2D stage's own Prices/updateHistory, unchanged.
// ---------------------------------------------------------------------------
struct ViaPrices {
  std::vector<double> hist;
  std::vector<int> streak;
  OpStacks histOps;
  // pd35route: `alloc` false (layer assignment's NTHU mode, whose cost never
  // reads via-site history) keeps it empty.
  explicit ViaPrices(const RoutingGrid &g, bool alloc = true)
      : hist(alloc ? viaCount(g) : 0, 1.0), streak(alloc ? viaCount(g) : 0, 0) {}
};

// Called once per round boundary (never mid-round, never per-net -- same
// discipline updateHistory's own header requires: `rvu` must be the
// settled, whole-run usage snapshot at a round boundary). `viaCap` is
// indexed by layer (viaCapacityPerLayerPair's own convention); a via site's
// layer is recovered from its flat index via `idx / (g.nx*g.ny)`, the exact
// inverse of viaIndex's own `(lowerLayer*ny+y)*nx+x` formula.
void updateViaHistory(const RoutingGrid &g, ViaPrices &vp, const RealViaUsage &rvu,
                       const std::vector<int> &viaCap, double histStep, HistMode mode,
                       double histFactor, int streakThreshold = 1, bool scaleByOverflow = false,
                       bool relaxEnabled = true, double ratioExponent = 1.0,
                       double exponentEscalation = 0.0) {
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  for (size_t idx = 0; idx < rvu.usage.size(); ++idx) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    if (cap <= 0) {
      continue;
    }
    long long usage = rvu.usage[idx];
    if (usage > cap) {
      ++vp.streak[idx];
      if (vp.streak[idx] < streakThreshold) {
        continue;
      }
      double ratio = scaleByOverflow ? static_cast<double>(usage) / cap : 1.0;
      double before = vp.hist[idx];
      if (mode == HistMode::kAdditive) {
        vp.hist[idx] = std::min(kHistoryCap, vp.hist[idx] + histStep * ratio);
        if (relaxEnabled) {
          vp.histOps.push(idx, {vp.hist[idx] - before, false});
        }
      } else if (mode == HistMode::kMultiplicative) {
        vp.hist[idx] = std::min(kHistoryCap, vp.hist[idx] * (1.0 + (histFactor - 1.0) * ratio));
        if (relaxEnabled) {
          vp.histOps.push(idx, {vp.hist[idx] / before, true});
        }
      } else {
        double effExponent =
            ratioExponent + exponentEscalation * static_cast<double>(vp.histOps.size(idx));
        vp.hist[idx] =
            std::min(kHistoryCap, vp.hist[idx] * detmath::pow(static_cast<double>(usage) / cap, effExponent));
        if (relaxEnabled) {
          vp.histOps.push(idx, {vp.hist[idx] / before, true});
        }
      }
    } else {
      vp.streak[idx] = 0;
      if (relaxEnabled && !vp.histOps.empty(idx)) {
        HistOp op = vp.histOps.pop(idx);
        vp.hist[idx] = op.multiplicative ? std::max(1.0, vp.hist[idx] / op.amountOrFactor)
                                          : std::max(1.0, vp.hist[idx] - op.amountOrFactor);
      }
    }
  }
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: LIFO-relaxable history cost on real
// per-layer wire edges -- a direct port of ViaPrices/updateViaHistory
// above (itself ported from kroute.cpp), keyed by real wire-edge index
// (g.hIndex/g.vIndex) instead of via-site index. See the file header for
// why this specifically targets the 57.6% "distribution-only" share of
// the real overflow gap that historyVia alone cannot reach.
// ---------------------------------------------------------------------------
struct WirePrices {
  std::vector<double> histH, histV;
  // pd35route (memory): 1-byte saturating streaks (were int); identical for
  // any streak threshold <= 255 (updateWireHistory refuses more).
  std::vector<uint8_t> streakH, streakV;
  OpStacks histOpsH, histOpsV; // pd35route: sparse (see OpStacks)
  explicit WirePrices(const RoutingGrid &g, bool allocate = true)
      : histH(allocate ? g.hCount() : 0, 1.0), histV(allocate ? g.vCount() : 0, 1.0),
        streakH(allocate ? g.hCount() : 0, 0), streakV(allocate ? g.vCount() : 0, 0) {}
};

// Called once per round boundary, same discipline as updateViaHistory.
// Deliberately no std::max(1, ...) clamp on the `usage > cap` trigger --
// unlike viaCap (an internal heuristic that is never legitimately zero),
// a real per-layer wire edge's declared capacity CAN legitimately be zero
// (a preferred-direction zeroing, or a .gr adjustment), and any usage
// there is a real, full-magnitude overflow gr_verify would charge in
// full -- the same lesson this file's own predecessor's metric fix
// established for the overflow-computation functions. The clamp still
// applies, correctly, inside the scaleByOverflow ratio term below, where
// capacity is used as a divisor, not compared for overflow.
void updateWireHistory(const RoutingGrid &g, WirePrices &wp, const RealUsage &ru, double histStep,
                        HistMode mode, double histFactor, int streakThreshold = 1,
                        bool scaleByOverflow = false, bool relaxEnabled = true,
                        double ratioExponent = 1.0, double exponentEscalation = 0.0) {
  if (streakThreshold > 255) {
    fail("wire history streak threshold above 255 (1-byte streaks)");
  }
  auto update = [&](std::vector<double> &hist, std::vector<uint8_t> &streak,
                     OpStacks &histOps, const std::vector<int32_t> &usage,
                     const std::vector<int> &cap) {
    for (size_t idx = 0; idx < usage.size(); ++idx) {
      long long u = usage[idx];
      int c = cap[idx];
      if (u > c) {
        if (streak[idx] < 255) {
          ++streak[idx];
        }
        if (streak[idx] < streakThreshold) {
          continue;
        }
        double ratio = scaleByOverflow ? static_cast<double>(u) / std::max(1, c) : 1.0;
        double before = hist[idx];
        if (mode == HistMode::kAdditive) {
          hist[idx] = std::min(kHistoryCap, hist[idx] + histStep * ratio);
          if (relaxEnabled) {
            histOps.push(idx, {hist[idx] - before, false});
          }
        } else if (mode == HistMode::kMultiplicative) {
          hist[idx] = std::min(kHistoryCap, hist[idx] * (1.0 + (histFactor - 1.0) * ratio));
          if (relaxEnabled) {
            histOps.push(idx, {hist[idx] / before, true});
          }
        } else {
          double effExponent =
              ratioExponent + exponentEscalation * static_cast<double>(histOps.size(idx));
          hist[idx] = std::min(
              kHistoryCap,
              hist[idx] * detmath::pow(static_cast<double>(u) / std::max(1, c), effExponent));
          if (relaxEnabled) {
            histOps.push(idx, {hist[idx] / before, true});
          }
        }
      } else {
        streak[idx] = 0;
        if (relaxEnabled && !histOps.empty(idx)) {
          HistOp op = histOps.pop(idx);
          hist[idx] = op.multiplicative ? std::max(1.0, hist[idx] / op.amountOrFactor)
                                         : std::max(1.0, hist[idx] - op.amountOrFactor);
        }
      }
    }
  };
  update(wp.histH, wp.streakH, wp.histOpsH, ru.h, g.hcap);
  update(wp.histV, wp.streakV, wp.histOpsV, ru.v, g.vcap);
}

// A net's real topology, reconstructed from rn.segs geometry rather than
// read from rn.mst -- see the file header for why rn.mst cannot be
// trusted (escalated/MSMV nets never update it). Every wire leg gets
// split at every other leg's endpoint that lies strictly inside its own
// span (a mid-span MSMV attachment point), so no edge's endpoint is ever
// buried inside another edge's span -- the result is a genuine tree.
struct NetTree {
  std::vector<Point> nodes;
  struct Edge {
    int a, b; // node indices
    bool horizontal;
    int cross, lo, hi;
  };
  std::vector<Edge> edges;
  std::vector<std::vector<int>> adj; // node index -> incident edge indices
};

// Roots a layer-assignment NetTree at the driver and sets tEdgeRows for its edges, when PD39ROUTE_TIMING_TREE lists
// the net and it is biased (tLayerBias set). Fallback (driver or a sink not a node): leaves tEdgeRows null.
struct TreeRowsScope {
  const double *prevRows = tEdgeRows, *prevMax = tEdgeRowMax;
  TreeRowsScope(const Net *n, const NetTree &t, int L) {
    const TimingTree::Entry *e = gTimingTree.on() && tLayerBias ? gTimingTree.entryFor(n) : nullptr;
    if (!e || t.edges.empty() || static_cast<size_t>(L) != gTimingTree.R.size()) {
      return;
    }
    const size_t N = t.nodes.size();
    static thread_local std::vector<std::pair<long long, int>> byTile; // (tile, node), sorted
    byTile.resize(N);
    for (size_t v = 0; v < N; ++v) {
      byTile[v] = {(static_cast<long long>(t.nodes[v].y) << 32) | static_cast<unsigned>(t.nodes[v].x),
                   static_cast<int>(v)};
    }
    std::sort(byTile.begin(), byTile.end());
    auto nodeAt = [&](int x, int y) -> int {
      const long long k = (static_cast<long long>(y) << 32) | static_cast<unsigned>(x);
      auto it = std::lower_bound(byTile.begin(), byTile.end(), std::make_pair(k, INT_MIN));
      return it != byTile.end() && it->first == k ? it->second : -1;
    };
    static thread_local std::vector<int> order, parent, len, viaEdge;
    static thread_local std::vector<double> cap, crit, nodeRows, nodeMax, rows, rmax;
    const int root = n->pins.empty() ? -1 : nodeAt(n->pins[0].x, n->pins[0].y);
    cap.assign(N, 0.0);
    crit.assign(N, 0.0);
    bool ok = root >= 0;
    for (uint32_t k = e->s0; ok && k < e->s1; ++k) {
      const TimingTree::Sink &sk = gTimingTree.sinks[k];
      const int v = static_cast<size_t>(sk.pin) < n->pins.size()
                        ? nodeAt(n->pins[static_cast<size_t>(sk.pin)].x, n->pins[static_cast<size_t>(sk.pin)].y)
                        : -1;
      if (v < 0) {
        ok = false;
        break;
      }
      cap[static_cast<size_t>(v)] += sk.cap;
      crit[static_cast<size_t>(v)] += sk.crit;
    }
    if (!ok) {
      gTimingTree.fellBack.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    parent.assign(N, -2);
    len.assign(N, 0);
    viaEdge.assign(N, -1);
    order.assign(1, root);
    parent[static_cast<size_t>(root)] = -1;
    for (size_t k = 0; k < order.size(); ++k) {
      const int u = order[k];
      for (int ei : t.adj[static_cast<size_t>(u)]) {
        const NetTree::Edge &ed = t.edges[static_cast<size_t>(ei)];
        const int v = ed.a == u ? ed.b : ed.a;
        if (parent[static_cast<size_t>(v)] != -2) {
          continue;
        }
        parent[static_cast<size_t>(v)] = u;
        len[static_cast<size_t>(v)] = ed.hi - ed.lo;
        viaEdge[static_cast<size_t>(v)] = ei;
        order.push_back(v);
      }
    }
    if (order.size() != N) { // not one tree: keep the row
      gTimingTree.fellBack.fetch_add(1, std::memory_order_relaxed);
      return;
    }
    gTimingTree.edgeRows(*e, order, parent, len, cap, crit, nodeRows, nodeMax);
    rows.assign(t.edges.size() * static_cast<size_t>(L), 0.0);
    rmax.assign(t.edges.size(), 0.0);
    for (size_t v = 0; v < N; ++v) {
      if (viaEdge[v] >= 0) {
        const size_t ei = static_cast<size_t>(viaEdge[v]);
        std::copy(nodeRows.begin() + static_cast<long>(v * static_cast<size_t>(L)),
                  nodeRows.begin() + static_cast<long>((v + 1) * static_cast<size_t>(L)),
                  rows.begin() + static_cast<long>(ei * static_cast<size_t>(L)));
        rmax[ei] = nodeMax[v];
      }
    }
    tEdgeRows = rows.data();
    tEdgeRowMax = rmax.data();
    gTimingTree.used.fetch_add(1, std::memory_order_relaxed);
  }
  ~TreeRowsScope() {
    tEdgeRows = prevRows;
    tEdgeRowMax = prevMax;
  }
};

// Returns false if the raw segment geometry doesn't reduce to a clean
// tree (a redundant/overlapping leg produced a cycle, or some other
// unexpected disconnection) -- callers must fall back to the
// independent-greedy path on failure, never treat a failed
// reconstruction as safe to route around silently. This is the
// self-protecting escape hatch this generation's own known risks
// disclose: giant nets and other least-exercised shapes degrade to
// fr5route's own already-proven-correct behavior rather than risking a
// new correctness bug on unusual topology.
// pd3route: `dropCycles` (kNthu mode) skips a tile stretch that would
// close a cycle instead of failing the whole net -- a cycle-closing
// stretch is redundant wire (its ends are already connected), so dropping
// it keeps the net connected and only removes wire. Without it a net whose
// wires form a cycle (e.g. a giant net's fixed-pattern route) fell back to
// the old greedy per-segment layer choice, which put adaptec1's 2271-pin
// n7807 on zero-capacity layers (all 16 of its remaining overflow, Part
// 62). `pinTiles`: pins lying on a wire become nodes too, so every edge is
// split at pins and a dropped stretch can never contain one.
// pd39route (Part 133): the same tree as buildNetTreeReference (below; kept
// for the self-test), in O(n log n). The reference re-sorted its whole node
// index every 16 new nodes and tested every pin against every leg -- both
// quadratic, and 43% of layer assignment's time on the nets of 10 ms or
// more (mempool_cluster_ranking, Part 132). Here: every node is known before
// the first edge (leg endpoints, then pins lying on a leg, in that order),
// so the first-seen order comes from one sort; pins are tested against legs
// sorted by line with a running maximum of their far ends; a leg's interior
// nodes are one range of nodes sorted by (line, position).
struct BuildNetTreeCand {
  long long key;
  int seq, x, y;
};

struct BuildNetTreeScratch {
  std::vector<BuildNetTreeCand> cand;
  std::vector<std::pair<long long, int>> index; // (key, node), sorted by key
  std::vector<std::pair<long long, int>> fresh; // nodes made after the index (defensive)
  std::vector<std::pair<int, int>> first;       // (sequence, cand position) of each key's first sighting
  std::vector<const Seg *> legs;
  std::vector<std::array<int, 3>> hLegs, vLegs; // (line, lo, running max of hi within the line)
  std::vector<std::array<int, 3>> byRow, byCol; // (y, x, node), (x, y, node)
  std::vector<int> uf;
  std::vector<std::pair<int, int>> onLine;
};

// buildNetTree, part 1: the next statements of the test
template <class T0> void buildNetTreePart1(T0 &t) {
  t.nodes.clear();
  t.edges.clear();
}

// buildNetTree, part 2: the next statements of the test
template <class T0> void buildNetTreePart2(T0 &sc) {
  sc.index.clear();
  sc.fresh.clear();
}

// buildNetTreeLambdaLookup: the body of the helper lookup of buildNetTree.
template <class T0> auto buildNetTreeLambdaLookup(T0 &sc, long long k) -> int {
  auto it = std::lower_bound(sc.index.begin(), sc.index.end(), std::make_pair(k, INT_MIN));
  if (it != sc.index.end() && it->first == k) {
    return it->second;
  }
  for (const auto &f : sc.fresh) {
    if (f.first == k) {
      return f.second;
    }
  }
  return -1;
}

// buildNetTreeLambdaNodeFor: the body of the helper nodeFor of buildNetTree.
template <class T0, class T1, class T2, class T3> auto buildNetTreeLambdaNodeFor(T0 &t, T1 &sc, T2 &keyOf, T3 &lookup, int x, int y) -> int {
  long long k = keyOf(x, y);
  int found = lookup(k);
  if (found >= 0) {
    return found;
  }
  int idx = static_cast<int>(t.nodes.size());
  t.nodes.push_back({x, y});
  sc.fresh.push_back({k, idx});
  sc.uf.push_back(idx); // only a malformed (diagonal) leg gets here; the reference wrote past its end
  return idx;
}

// buildNetTree, part 3: the next statements of the test
template <class T0, class T1> void buildNetTreePart3(T0 &segs, T1 &legs) {
  legs.clear();
  for (const Seg &s : segs) {
    if (s.l1 == s.l2 && (s.x1 != s.x2 || s.y1 != s.y2)) {
      legs.push_back(&s);
    }
  }
}

// buildNetTree, part 4: the next statements of the test
template <class T0> void buildNetTreePart4(T0 &cand) {
  cand.clear();
}

// buildNetTree, part 5: a leg on `line` with lo <= c <= hi exists
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void buildNetTreePart5(T0 &t, T1 &pinTiles, T2 &sc, T3 &keyOf, T4 &legs, T5 &cand, T6 &seq) {
  for (const Seg *s : legs) {
    cand.push_back({keyOf(s->x1, s->y1), seq++, s->x1, s->y1});
    cand.push_back({keyOf(s->x2, s->y2), seq++, s->x2, s->y2});
  }
  if (pinTiles && !pinTiles->empty()) {
    sc.hLegs.clear();
    sc.vLegs.clear();
    for (const Seg *s : legs) {
      if (s->y1 == s->y2) {
        sc.hLegs.push_back({s->y1, std::min(s->x1, s->x2), std::max(s->x1, s->x2)});
      } else if (s->x1 == s->x2) {
        sc.vLegs.push_back({s->x1, std::min(s->y1, s->y2), std::max(s->y1, s->y2)});
      }
    }
    for (auto *list : {&sc.hLegs, &sc.vLegs}) {
      std::sort(list->begin(), list->end());
      for (size_t j = 1; j < list->size(); ++j) {
        if ((*list)[j][0] == (*list)[j - 1][0]) {
          (*list)[j][2] = std::max((*list)[j][2], (*list)[j - 1][2]);
        }
      }
    }
    // a leg on `line` with lo <= c <= hi exists
    auto covered = [](const std::vector<std::array<int, 3>> &list, int line, int c) {
      auto it = std::upper_bound(list.begin(), list.end(), std::array<int, 3>{line, c, INT_MAX});
      if (it == list.begin()) {
        return false;
      }
      --it;
      return (*it)[0] == line && (*it)[2] >= c;
    };
    for (const Point &p : *pinTiles) {
      if (covered(sc.hLegs, p.y, p.x) || covered(sc.vLegs, p.x, p.y)) {
        cand.push_back({keyOf(p.x, p.y), seq++, p.x, p.y});
      }
    }
  }
  std::sort(cand.begin(), cand.end(), [](const BuildNetTreeCand &a, const BuildNetTreeCand &b) {
    return a.key != b.key ? a.key < b.key : a.seq < b.seq;
  });
  sc.first.clear();
  for (size_t j = 0; j < cand.size(); ++j) {
    if (j == 0 || cand[j].key != cand[j - 1].key) {
      sc.first.push_back({cand[j].seq, static_cast<int>(j)});
    }
  }
  std::sort(sc.first.begin(), sc.first.end());
  sc.index.resize(sc.first.size());
  for (size_t nidx = 0; nidx < sc.first.size(); ++nidx) {
    const BuildNetTreeCand &c = cand[static_cast<size_t>(sc.first[nidx].second)];
    t.nodes.push_back({c.x, c.y});
    sc.index[nidx] = {c.key, static_cast<int>(nidx)};
  }
}

// buildNetTree, part 6: the next statements of the test
template <class T0, class T1> void buildNetTreePart6(T0 &t, T1 &sc) {
  std::sort(sc.index.begin(), sc.index.end());

  sc.byRow.clear();
  sc.byCol.clear();
  for (int i = 0; i < static_cast<int>(t.nodes.size()); ++i) {
    sc.byRow.push_back({t.nodes[i].y, t.nodes[i].x, i});
    sc.byCol.push_back({t.nodes[i].x, t.nodes[i].y, i});
  }
  std::sort(sc.byRow.begin(), sc.byRow.end());
  std::sort(sc.byCol.begin(), sc.byCol.end());
}

// buildNetTree, part 7: the next statements of the test
template <class T0, class T1> void buildNetTreePart7(T0 &t, T1 &uf) {
  uf.resize(t.nodes.size());
  for (size_t i = 0; i < uf.size(); ++i) {
    uf[i] = static_cast<int>(i);
  }
}

// buildNetTreeLambdaFind: the body of the helper find of buildNetTree.
template <class T0> auto buildNetTreeLambdaFind(T0 &uf, int a) {
  while (uf[a] != a) {
    uf[a] = uf[uf[a]];
    a = uf[a];
  }
  return a;
}

// buildNetTreeLambdaAddEdge: the body of the helper addEdge of buildNetTree.
template <class T0, class T1, class T2> auto buildNetTreeLambdaAddEdge(T0 &t, T1 &uf, T2 &find, int a, int b, bool horizontal, int cross, int lo, int hi) {
  int ra = find(a), rb = find(b);
  if (ra == rb) {
    return false; // a cycle -- two legs already connect these nodes
  }
  uf[ra] = rb;
  t.edges.push_back({a, b, horizontal, cross, lo, hi});
  return true;
}

// buildNetTreeStep: one statement of buildNetTree that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4> std::optional<bool> buildNetTreeStep(T0 &dropCycles, T1 &sc, T2 &nodeFor, T3 &legs, T4 &addEdge) {
for (const Seg *s : legs) {
  bool horizontal = s->y1 == s->y2;
  int lo = horizontal ? std::min(s->x1, s->x2) : std::min(s->y1, s->y2);
  int hi = horizontal ? std::max(s->x1, s->x2) : std::max(s->y1, s->y2);
  int cross = horizontal ? s->y1 : s->x1;

  // the nodes strictly inside the leg, by position (one node per tile)
  std::vector<std::pair<int, int>> &onLine = sc.onLine; // (coord along axis, node index)
  onLine.clear();
  const std::vector<std::array<int, 3>> &line = horizontal ? sc.byRow : sc.byCol;
  for (auto it = std::upper_bound(line.begin(), line.end(), std::array<int, 3>{cross, lo, INT_MAX});
       it != line.end() && (*it)[0] == cross && (*it)[1] < hi; ++it) {
    onLine.push_back({(*it)[1], (*it)[2]});
  }

  int prevNode = nodeFor(horizontal ? lo : cross, horizontal ? cross : lo);
  int prevCoord = lo;
  for (auto &pr : onLine) {
    if (!addEdge(prevNode, pr.second, horizontal, cross, prevCoord, pr.first) && !dropCycles) {
      return std::optional<bool>(false);
    }
    prevNode = pr.second;
    prevCoord = pr.first;
  }
  int lastNode = nodeFor(horizontal ? hi : cross, horizontal ? cross : hi);
  if (!addEdge(prevNode, lastNode, horizontal, cross, prevCoord, hi) && !dropCycles) {
    return std::optional<bool>(false);
  }
}
  return std::nullopt;
}

// buildNetTree, part 8: the next statements of the test
template <class T0> void buildNetTreePart8(T0 &t) {
  if (t.adj.size() > t.nodes.size()) {
    t.adj.resize(t.nodes.size());
  }
  for (std::vector<int> &a : t.adj) {
    a.clear();
  }
  t.adj.resize(t.nodes.size());
  for (int i = 0; i < static_cast<int>(t.edges.size()); ++i) {
    t.adj[t.edges[i].a].push_back(i);
    t.adj[t.edges[i].b].push_back(i);
  }
}

bool buildNetTree(const std::vector<Seg> &segs, NetTree &t, bool dropCycles = false,
                  const std::vector<Point> *pinTiles = nullptr) {
  buildNetTreePart1(t);
  static thread_local BuildNetTreeScratch sc;
  buildNetTreePart2(sc);
  auto keyOf = [](int x, int y) { return (static_cast<long long>(x) << 32) ^ static_cast<unsigned>(y); };
  auto lookup = [&](long long k) -> int { return buildNetTreeLambdaLookup(sc, k); };
  auto nodeFor = [&](int x, int y) -> int { return buildNetTreeLambdaNodeFor(t, sc, keyOf, lookup, x, y); };
  std::vector<const Seg *> &legs = sc.legs;
  buildNetTreePart3(segs, legs);
  if (legs.empty()) {
    if (!segs.empty()) {
      nodeFor(segs.front().x1, segs.front().y1);
    }
    t.adj.clear(); // as before: a single-tile tree has no adjacency
    return true; // a single-tile net -- nothing to split or assign
  }
  std::vector<BuildNetTreeCand> &cand = sc.cand;
  buildNetTreePart4(cand);
  int seq = 0;
  buildNetTreePart5(t, pinTiles, sc, keyOf, legs, cand, seq);
  buildNetTreePart6(t, sc);
  std::vector<int> &uf = sc.uf;
  buildNetTreePart7(t, uf);
  auto find = [&](int a) { return buildNetTreeLambdaFind(uf, a); };
  auto addEdge = [&](int a, int b, bool horizontal, int cross, int lo, int hi) { return buildNetTreeLambdaAddEdge(t, uf, find, a, b, horizontal, cross, lo, hi); };
  if (auto optPart = buildNetTreeStep(dropCycles, sc, nodeFor, legs, addEdge)) {
    return std::move(*optPart);
  }
  buildNetTreePart8(t);
  if (t.edges.size() != t.nodes.size() - 1) {
    return false;
  }
  int root = find(0);
  for (size_t i = 1; i < t.nodes.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      return false;
    }
  }
  return true;
}

// pd39route (Part 133): the pre-Part-133 tree builder, unchanged, kept only
// as the self-test's reference for buildNetTree above.
struct BuildNetTreeReferenceScratch {
  std::vector<std::pair<long long, int>> index; // (key, node), sorted by key
  std::vector<std::pair<long long, int>> fresh; // added since the last sort
  std::vector<const Seg *> legs;
  std::vector<std::pair<int, int>> byY, byX; // (coord, node), sorted
  std::vector<int> uf;
  std::vector<std::pair<int, int>> onLine;
};

// buildNetTreeReference, part 1: the next statements of the test
template <class T0> void buildNetTreeReferencePart1(T0 &t) {
  t.nodes.clear();
  t.edges.clear();
}

// buildNetTreeReference, part 2: the next statements of the test
template <class T0> void buildNetTreeReferencePart2(T0 &sc) {
  sc.index.clear();
  sc.fresh.clear();
}

// buildNetTreeReferenceLambdaNodeFor: the body of the helper nodeFor of buildNetTreeReference.
template <class T0, class T1, class T2, class T3> auto buildNetTreeReferenceLambdaNodeFor(T0 &t, T1 &sc, T2 &keyOf, T3 &lookup, int x, int y) -> int {
  long long k = keyOf(x, y);
  int found = lookup(k);
  if (found >= 0) {
    return found;
  }
  int idx = static_cast<int>(t.nodes.size());
  t.nodes.push_back({x, y});
  sc.fresh.push_back({k, idx});
  if (sc.fresh.size() >= 16) { // merge the recent ones into the sorted index
    sc.index.insert(sc.index.end(), sc.fresh.begin(), sc.fresh.end());
    std::sort(sc.index.begin(), sc.index.end());
    sc.fresh.clear();
  }
  return idx;
}

// buildNetTreeReference, part 3: the next statements of the test
template <class T0, class T1> void buildNetTreeReferencePart3(T0 &segs, T1 &legs) {
  legs.clear();
  for (const Seg &s : segs) {
    if (s.l1 == s.l2 && (s.x1 != s.x2 || s.y1 != s.y2)) {
      legs.push_back(&s);
    }
  }
}

// buildNetTreeReference, part 4: nodes by row and by column, in index order within each (as the
template <class T0, class T1, class T2, class T3, class T4> void buildNetTreeReferencePart4(T0 &t, T1 &pinTiles, T2 &sc, T3 &nodeFor, T4 &legs) {
  for (const Seg *s : legs) {
    nodeFor(s->x1, s->y1);
    nodeFor(s->x2, s->y2);
  }
  if (pinTiles) {
    for (const Point &p : *pinTiles) {
      for (const Seg *s : legs) {
        if ((s->y1 == s->y2 && p.y == s->y1 && p.x >= std::min(s->x1, s->x2) && p.x <= std::max(s->x1, s->x2)) ||
            (s->x1 == s->x2 && p.x == s->x1 && p.y >= std::min(s->y1, s->y2) && p.y <= std::max(s->y1, s->y2))) {
          nodeFor(p.x, p.y);
          break;
        }
      }
    }
  }

  // nodes by row and by column, in index order within each (as the
  // per-coordinate vectors of the std::map version held them)
  sc.byY.clear();
  sc.byX.clear();
  for (int i = 0; i < static_cast<int>(t.nodes.size()); ++i) {
    sc.byY.push_back({t.nodes[i].y, i});
    sc.byX.push_back({t.nodes[i].x, i});
  }
  std::sort(sc.byY.begin(), sc.byY.end());
  std::sort(sc.byX.begin(), sc.byX.end());
}

// buildNetTreeReference, part 5: the next statements of the test
template <class T0, class T1> void buildNetTreeReferencePart5(T0 &t, T1 &uf) {
  uf.resize(t.nodes.size());
  for (size_t i = 0; i < uf.size(); ++i) {
    uf[i] = static_cast<int>(i);
  }
}

// buildNetTreeReferenceStep: one statement of buildNetTreeReference that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5> std::optional<bool> buildNetTreeReferenceStep(T0 &t, T1 &dropCycles, T2 &sc, T3 &nodeFor, T4 &legs, T5 &addEdge) {
for (const Seg *s : legs) {
  bool horizontal = s->y1 == s->y2;
  int lo = horizontal ? std::min(s->x1, s->x2) : std::min(s->y1, s->y2);
  int hi = horizontal ? std::max(s->x1, s->x2) : std::max(s->y1, s->y2);
  int cross = horizontal ? s->y1 : s->x1;

  std::vector<std::pair<int, int>> &onLine = sc.onLine; // (coord along axis, node index)
  onLine.clear();
  const std::vector<std::pair<int, int>> &line = horizontal ? sc.byY : sc.byX;
  for (auto it = std::lower_bound(line.begin(), line.end(), std::make_pair(cross, INT_MIN));
       it != line.end() && it->first == cross; ++it) {
    int ni = it->second;
    int coord = horizontal ? t.nodes[ni].x : t.nodes[ni].y;
    if (coord > lo && coord < hi) {
      onLine.push_back({coord, ni});
    }
  }
  std::sort(onLine.begin(), onLine.end());

  int prevNode = nodeFor(horizontal ? lo : cross, horizontal ? cross : lo);
  int prevCoord = lo;
  for (auto &pr : onLine) {
    if (!addEdge(prevNode, pr.second, horizontal, cross, prevCoord, pr.first) && !dropCycles) {
      return std::optional<bool>(false);
    }
    prevNode = pr.second;
    prevCoord = pr.first;
  }
  int lastNode = nodeFor(horizontal ? hi : cross, horizontal ? cross : hi);
  if (!addEdge(prevNode, lastNode, horizontal, cross, prevCoord, hi) && !dropCycles) {
    return std::optional<bool>(false);
  }
}
  return std::nullopt;
}

// buildNetTreeReference, part 6: the next statements of the test
template <class T0> void buildNetTreeReferencePart6(T0 &t) {
  if (t.adj.size() > t.nodes.size()) {
    t.adj.resize(t.nodes.size());
  }
  for (std::vector<int> &a : t.adj) {
    a.clear();
  }
  t.adj.resize(t.nodes.size());
  for (int i = 0; i < static_cast<int>(t.edges.size()); ++i) {
    t.adj[t.edges[i].a].push_back(i);
    t.adj[t.edges[i].b].push_back(i);
  }
}

bool buildNetTreeReference(const std::vector<Seg> &segs, NetTree &t, bool dropCycles = false,
                           const std::vector<Point> *pinTiles = nullptr) {
  buildNetTreeReferencePart1(t);
  static thread_local BuildNetTreeReferenceScratch sc;
  buildNetTreeReferencePart2(sc);
  auto keyOf = [](int x, int y) { return (static_cast<long long>(x) << 32) ^ static_cast<unsigned>(y); };
  auto lookup = [&](long long k) -> int {
    auto it = std::lower_bound(sc.index.begin(), sc.index.end(), std::make_pair(k, INT_MIN));
    if (it != sc.index.end() && it->first == k) {
      return it->second;
    }
    for (const auto &f : sc.fresh) {
      if (f.first == k) {
        return f.second;
      }
    }
    return -1;
  };
  auto nodeFor = [&](int x, int y) -> int { return buildNetTreeReferenceLambdaNodeFor(t, sc, keyOf, lookup, x, y); };
  std::vector<const Seg *> &legs = sc.legs;
  buildNetTreeReferencePart3(segs, legs);
  if (legs.empty()) {
    if (!segs.empty()) {
      nodeFor(segs.front().x1, segs.front().y1);
    }
    t.adj.clear(); // as before: a single-tile tree has no adjacency
    return true; // a single-tile net -- nothing to split or assign
  }
  buildNetTreeReferencePart4(t, pinTiles, sc, nodeFor, legs);
  std::vector<int> &uf = sc.uf;
  buildNetTreeReferencePart5(t, uf);
  auto find = [&](int a) {
    while (uf[a] != a) {
      uf[a] = uf[uf[a]];
      a = uf[a];
    }
    return a;
  };
  auto addEdge = [&](int a, int b, bool horizontal, int cross, int lo, int hi) {
    int ra = find(a), rb = find(b);
    if (ra == rb) {
      return false; // a cycle -- two legs already connect these nodes
    }
    uf[ra] = rb;
    t.edges.push_back({a, b, horizontal, cross, lo, hi});
    return true;
  };
  if (auto optPart = buildNetTreeReferenceStep(t, dropCycles, sc, nodeFor, legs, addEdge)) {
    return std::move(*optPart);
  }
  buildNetTreeReferencePart6(t);
  if (t.edges.size() != t.nodes.size() - 1) {
    return false;
  }
  int root = find(0);
  for (size_t i = 1; i < t.nodes.size(); ++i) {
    if (find(static_cast<int>(i)) != root) {
      return false;
    }
  }
  return true;
}

// The tree DP itself, this generation's own fix (see the file header for
// the full derivation): rooted at node 0, for each edge e and each of
// its direction-matching candidate real layers l, dp[e][l] is the total
// cost of e's own wire on layer l plus the cheapest joint resolution of
// every child edge hanging off e's own far (child-side) node, resolved
// via `resolveNode` below -- one shared via-stack range per node, not a
// separate chain per child (fr6route's own overcounting bug). Computed
// bottom-up (leaves first); `childChoice[e][l]` and `edgeRangeTable[e][l]`
// record, respectively, which layer each child took and which stack
// range the node settled on to achieve that minimum, both read back
// during the top-down traceback into the `nodeStackRange` out-parameter
// (indexed by node, for `commitNetTree` to emit exactly one via chain
// per node from). The root itself has no parent edge to agree with, so
// its own direct children are resolved against every candidate "virtual
// reference layer" via the same `resolveNode` helper, and whichever is
// cheapest overall is kept (`rootLayer` out-parameter, plus
// `nodeStackRange[0]`).
// pd3route's layer-assignment cost constants (nthuCost mode). The penalty
// must exceed any via count one net can accumulate; nets here have at most
// ~1000 pins and a few thousand tree nodes, each stack at most 5 layers.
constexpr double kLaOverflowPenalty = 1e6;
constexpr double kLaBalance = 1e-4;

// Part 263 (trace only): PD39ROUTE_LA_DUMP=prefix,every writes every `every`-th layerAssignDP call that succeeds as
// a binary instance (prefix.<n>.bin): the tree, each node's pin layers, each edge's wire cost per layer and each
// node's via-demand terms as this call priced them, the answer, and the call's own time -- so a GPU version of the
// dynamic program can be timed offline on real problems (gr/gpu/la_metal_bench.mm). Never read by routing.
struct LaDump {
  std::string prefix;
  long long every = 0;
  std::atomic<long long> seen{0}, written{0};
};
LaDump gLaDump;

struct LayerAssignDPLaScratch {
  std::vector<int> parentEdge, q, childStart, childList, choiceOff, choiceFlat, choiceTmp, bestRootChoice, stack,
      rangeChoice, rangeOrder;
  std::vector<char> visited, rangeOk, vdReady, vdNonneg;
  std::vector<uint64_t> rangeCov;
  std::vector<double> runBest;
  std::vector<int> runLayer;
  std::vector<double> dp, rangeBase;
  std::vector<std::pair<int, int>> rangeTable;
  std::vector<std::array<std::pair<double, double>, 2>> vdTerm;
  std::vector<uint8_t> vdCount;
};

struct LayerAssignDPIntSpan {
  const int *p = nullptr;
  size_t n = 0;
  size_t size() const { return n; }
  int operator[](size_t i) const { return p[i]; }
  const int *begin() const { return p; }
  const int *end() const { return p + n; }
};

using Range = std::pair<int, int>;

// layerAssignDP, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void layerAssignDPPart1(T0 &t, T1 &edgeLayer, T2 &rootLayer, T3 &nodeStackRange, T4 &n) {
  edgeLayer.assign(t.edges.size(), 0);
  nodeStackRange.assign(n, {0, 0});
  rootLayer = 0;
}

// layerAssignDP, part 2: the next statements of the test
template <class T0, class T1> void layerAssignDPPart2(T0 &n, T1 &parentEdge) {
  parentEdge.assign(n, -1);
}

// layerAssignDP, part 3: the next statements of the test
template <class T0, class T1> void layerAssignDPPart3(T0 &n, T1 &visited) {
  visited.assign(n, 0);
}

// layerAssignDP, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart4(T0 &t, T1 &parentEdge, T2 &visited, T3 &q) {
  q.assign(1, 0);
  visited[0] = 1;
  for (size_t qi = 0; qi < q.size(); ++qi) {
    int u = q[qi];
    for (int ei : t.adj[u]) {
      int v = (t.edges[ei].a == u) ? t.edges[ei].b : t.edges[ei].a;
      if (visited[v]) {
        continue;
      }
      visited[v] = 1;
      parentEdge[v] = ei;
      q.push_back(v);
    }
  }
}

// layerAssignDP, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart5(T0 &t, T1 &n, T2 &sc, T3 &parentEdge) {
  sc.childStart.assign(n + 1, 0);
  sc.childList.clear();
  for (int v = 0; v < n; ++v) {
    for (int ei : t.adj[v]) {
      if (ei != parentEdge[v]) {
        sc.childList.push_back(ei);
      }
    }
    sc.childStart[v + 1] = static_cast<int>(sc.childList.size());
  }
}

// layerAssignDPLambdaWireCostForEdge: the body of the helper wireCostForEdge of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto layerAssignDPLambdaWireCostForEdge(T0 &g, T1 &ru, T2 &lp, T3 &width, T4 &t, T5 &historyWireH, T6 &historyWireV, T7 &nthuCost, T8 &L, T9 &kInf, int ei, int l) -> double {
  const NetTree::Edge &e = t.edges[static_cast<size_t>(ei)];
  const std::vector<int> &candidates = e.horizontal ? lp.hLayers : lp.vLayers;
  if (std::find(candidates.begin(), candidates.end(), l) == candidates.end()) {
    return kInf;
  }
  int amount = width + g.minSpacing[l];
  long long usage = 0, cap = 0;
  double hist = 1.0;
  const std::vector<double> *historyWire = e.horizontal ? historyWireH : historyWireV;
  if (nthuCost) {
    // pd3route: NTHU-Route 2.0's layer assignment treats wire capacity as
    // a hard constraint (Layerassignment.cpp's DP only descends into a
    // layer whose 3D edge still has room). Here: each tile edge that this
    // net would push over its real capacity costs kLaOverflowPenalty per
    // unit of overflow (times its wire history, so later negotiation
    // rounds still see memory), which dominates any via count a net can
    // have -- overflow first, vias second, lexicographically. A tile with
    // room costs only kLaBalance * fill, a tie-break toward emptier
    // layers too small to ever outweigh one via. Per tile, not averaged
    // over the leg: one full tile inside a long leg costs as much as a
    // full short leg.
    double total = 0.0;
    for (int c = e.lo; c < e.hi; ++c) {
      size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
      long long u = (e.horizontal ? ru.h[idx] : ru.v[idx]) + amount;
      long long capT = e.horizontal ? g.hcap[idx] : g.vcap[idx];
      double h = historyWire ? (*historyWire)[idx] : 1.0;
      if (gScore.on) {
        // pd33route: the exact marginal score (history still scales it).
        total += h * scoreMarginal(g, e.horizontal, idx, u - amount, amount);
        if (tLayerBias) { // Part 133: delay-weighted wirelength for a critical net
          // Part 227: the edge's own path-aware row when PD39ROUTE_TIMING_TREE gave the net one
          const double bias =
              tEdgeRows ? rowBiasAt(tEdgeRows + static_cast<size_t>(ei) * static_cast<size_t>(L), tEdgeRowMax[ei], l, u,
                                    gScore.capOf(e.horizontal, idx))
                        : layerBiasAt(l, u, gScore.capOf(e.horizontal, idx));
          total += bias * gScore.unitLength *
                   static_cast<double>(e.horizontal ? gScore.xPitch[c] : gScore.yPitch[c]);
        }
        continue;
      }
      if (u > capT) {
        total += kLaOverflowPenalty * h * static_cast<double>(u - capT);
      } else {
        total += kLaBalance * static_cast<double>(u) / static_cast<double>(std::max<long long>(1, capT));
      }
    }
    return total;
  }
  for (int c = e.lo; c < e.hi; ++c) {
    size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
    usage += (e.horizontal ? ru.h[idx] : ru.v[idx]) + amount;
    cap += std::max(1, e.horizontal ? g.hcap[idx] : g.vcap[idx]);
    if (historyWire) {
      hist = std::max(hist, (*historyWire)[idx]);
    }
  }
  return hist * static_cast<double>(usage) / static_cast<double>(cap);
}

// layerAssignDPLambdaSpanCost: the body of the helper spanCost of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5> auto layerAssignDPLambdaSpanCost(T0 &g, T1 &rvu, T2 &viaCap, T3 &viaWeight, T4 &historyVia, T5 &nthuCost, int x, int y, int lo, int hi) -> double {
  if (lo >= hi) {
    return 0.0;
  }
  // pd3route: ISPD 2008 scoring gives vias no capacity -- a via costs one
  // unit of wirelength per layer crossed, nothing more -- so NTHU's
  // objective is the via count. This project's via-site capacity model
  // is not scored and is left out of the cost entirely.
  if (nthuCost) {
    return gScore.on ? gScore.unitVia * static_cast<double>(hi - lo) : static_cast<double>(hi - lo);
  }
  double total = 0;
  for (int l = lo; l < hi; ++l) {
    size_t idx = viaIndex(g, x, y, l);
    double hist = historyVia ? (*historyVia)[idx] : 1.0;
    total +=
        hist * static_cast<double>(rvu.usage[idx] + 1) / static_cast<double>(std::max(1, viaCap[l]));
  }
  return total * viaWeight;
}

// layerAssignDP, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart6(T0 &t, T1 &L, T2 &kInf, T3 &dp_) {
  dp_.assign(t.edges.size() * static_cast<size_t>(L), kInf);
}

// layerAssignDP, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void layerAssignDPPart7(T0 &n, T1 &L, T2 &vdCache, T3 &vdTerm, T4 &vdCount, T5 &vdReady, T6 &vdNonneg) {
  if (vdCache) {
    vdTerm.resize(static_cast<size_t>(n) * L);
    vdCount.assign(static_cast<size_t>(n) * L, 0);
    vdReady.assign(n, 0);
    vdNonneg.assign(n, 1);
  }
}

// layerAssignDPLambdaVdFill: the body of the helper vdFill of layerAssignDP.
template <class T0, class T1, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto layerAssignDPLambdaVdFill(T0 &g, T1 &ru, T3 &historyWireH, T4 &historyWireV, T5 &L, T6 &vdTerm, T7 &vdCount, T8 &vdReady, T9 &vdNonneg, int u, int x, int y) {
  for (int z = 1; z < L; ++z) {
    size_t slot = static_cast<size_t>(u) * L + z;
    forViaDemandEdges(g, x, y, z, [&](bool h, size_t idx, int amount) {
      long long uu = (h ? ru.h[idx] : ru.v[idx]) + amount;
      long long capT = h ? g.hcap[idx] : g.vcap[idx];
      const std::vector<double> *hw = h ? historyWireH : historyWireV;
      double hh = hw ? (*hw)[idx] : 1.0;
      std::pair<double, double> t;
      if (gScore.on) {
        t = {hh, scoreMarginal(g, h, idx, uu - amount, amount)};
      } else if (uu > capT) {
        t = {kLaOverflowPenalty * hh, static_cast<double>(uu - capT)};
      } else {
        t = {kLaBalance * static_cast<double>(uu) / static_cast<double>(std::max<long long>(1, capT)), 1.0};
      }
      if (!(t.first * t.second >= 0)) {
        vdNonneg[u] = 0;
      }
      vdTerm[slot][vdCount[slot]++] = t;
    });
  }
  vdReady[u] = 1;
}

// layerAssignDPLambdaFillRanges: the body of the helper fillRanges of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> auto layerAssignDPLambdaFillRanges(T0 &L, T1 &kInf, T2 &spanCost, T3 &dpAt, T4 &rangeNode, T5 &rangeKids, T6 &rangeBase, T7 &rangeOk, T8 &rangeChoice, T9 &rangeCov, T10 &rangeOrder, T11 &runBest, T12 &runLayer, int u, int x, int y, const LayerAssignDPIntSpan &children) {
  rangeNode = u;
  rangeKids = children.size();
  const size_t LL = static_cast<size_t>(L) * L;
  rangeBase.assign(LL, 0.0);
  rangeOk.assign(LL, 0);
  rangeCov.assign(LL, 0);
  rangeChoice.assign(LL * rangeKids, 0);
  runBest.resize(rangeKids);
  runLayer.resize(rangeKids);
  for (int lo = 0; lo < L; ++lo) {
    for (size_t k = 0; k < rangeKids; ++k) {
      runBest[k] = kInf;
      runLayer[k] = 0;
    }
    for (int hi = lo; hi < L; ++hi) {
      size_t rs = static_cast<size_t>(lo) * L + hi;
      double total = spanCost(x, y, lo, hi);
      bool feasible = true;
      int *choice = rangeKids ? &rangeChoice[rs * rangeKids] : nullptr;
      uint64_t cov = 0;
      for (size_t k = 0; k < rangeKids; ++k) {
        const double d = dpAt(children[k], hi);
        if (d < kInf && d < runBest[k]) {
          runBest[k] = d;
          runLayer[k] = hi;
        }
      }
      for (size_t k = 0; k < rangeKids; ++k) {
        if (runBest[k] >= kInf) {
          feasible = false;
          break;
        }
        total += runBest[k];
        choice[k] = runLayer[k];
        cov |= uint64_t(1) << runLayer[k];
      }
      rangeBase[rs] = total;
      rangeOk[rs] = feasible;
      rangeCov[rs] = cov;
    }
  }
  rangeOrder.clear();
  for (int rs = 0; rs < static_cast<int>(LL); ++rs) {
    if (rangeOk[rs]) {
      rangeOrder.push_back(rs);
    }
  }
  // stable insertion sort by base (at most L (L + 1) / 2 ranges): std::stable_sort's order. Part 264 timed three
  // orderings on 38377 dumped instances (gr/gpu/la_metal_bench.mm, LA_ORDER): insertion 0.753 s, std::stable_sort
  // 0.770 s, a heap popped only as far as each parent layer reads 0.828 s.
  for (size_t i = 1; i < rangeOrder.size(); ++i) {
    const int v = rangeOrder[i];
    const double b = rangeBase[v];
    size_t j = i;
    for (; j > 0 && b < rangeBase[rangeOrder[j - 1]]; --j) {
      rangeOrder[j] = rangeOrder[j - 1];
    }
    rangeOrder[j] = v;
  }
}

// layerAssignDPLambdaResolveNode: the body of the helper resolveNode of layerAssignDP.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> auto layerAssignDPLambdaResolveNode(T0 &nodePinRange, T1 &L, T2 &kInf, T3 &vdCache, T4 &vdTerm, T5 &vdCount, T6 &vdReady, T7 &vdNonneg, T8 &vdFill, T9 &rangeNode, T10 &rangeKids, T11 &rangeBase, T12 &rangeChoice, T13 &rangeCov, T14 &rangeOrder, T15 &fillRanges, int u, int x, int y, int ref, const LayerAssignDPIntSpan &children, double &outTotal, Range &outRange, std::vector<int> &outChoice) -> bool {
  if (vdCache && !vdReady[u]) {
    vdFill(u, x, y);
  }
  if (rangeNode != u) {
    fillRanges(u, x, y, children);
  }
  outTotal = kInf;
  bool any = false;
  int bestRs = -1;
  int loMax = ref, hiMin = ref;
  if (nodePinRange && (*nodePinRange)[u].first >= 0) {
    loMax = std::min(loMax, (*nodePinRange)[u].first);
    hiMin = std::max(hiMin, (*nodePinRange)[u].second);
  }
  const bool stop = !vdCache || vdNonneg[u];
  for (int rs : rangeOrder) {
    const int lo = rs / L, hi = rs % L;
    if (lo > loMax || hi < hiMin) {
      continue;
    }
    any = true;
    if (stop && rangeBase[rs] > outTotal) {
      break;
    }
    double total = rangeBase[rs];
    // pd33route: the stack's via demand (PD33ROUTE_VIA_DEMAND), priced
    // like a wire tile (nthuCost): every layer z in [max(lo, 1), hi)
    // that no edge at this node covers -- the parent edge (ref, except
    // at the root, whose ref is virtual) or a child's chosen layer --
    // charges its two layer-z edges at (x, y). The children choose
    // first, independently; the term then prices that choice.
    if (vdCache) {
      for (int z = std::max(lo, 1); z < hi; ++z) {
        if ((u != 0 && z == ref) || ((rangeCov[rs] >> z) & 1u)) {
          continue;
        }
        size_t slot = static_cast<size_t>(u) * L + z;
        for (int k = 0; k < vdCount[slot]; ++k) {
          total += vdTerm[slot][k].first * vdTerm[slot][k].second;
        }
      }
    }
    if (total < outTotal || (bestRs >= 0 && total == outTotal && rs < bestRs)) {
      outTotal = total;
      bestRs = rs;
    }
  }
  if (bestRs >= 0) {
    outRange = {bestRs / L, bestRs % L};
    const int *choice = rangeKids ? &rangeChoice[static_cast<size_t>(bestRs) * rangeKids] : nullptr;
    outChoice.assign(choice, choice + rangeKids);
  }
  return any;
}

// layerAssignDP, part 8: the next statements of the test
template <class T0, class T1, class T2> void layerAssignDPPart8(T0 &t, T1 &sc, T2 &L) {
  sc.choiceOff.assign(t.edges.size(), 0);
  sc.choiceFlat.clear();
  sc.rangeTable.assign(t.edges.size() * static_cast<size_t>(L), Range{0, 0});
}

// layerAssignDP, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void layerAssignDPPart9(T0 &t, T1 &sc, T2 &parentEdge, T3 &order, T4 &childOfNode, T5 &L, T6 &kInf, T7 &wireCostForEdge, T8 &dpAt, T9 &resolveNode, T10 &choice) {
  for (auto it = order.rbegin(); it != order.rend(); ++it) {
    int u = *it;
    int pe = parentEdge[u];
    if (pe < 0) {
      continue; // root -- resolved after this loop
    }
    const LayerAssignDPIntSpan children = childOfNode(u);
    sc.choiceOff[pe] = static_cast<int>(sc.choiceFlat.size());
    sc.choiceFlat.resize(sc.choiceFlat.size() + static_cast<size_t>(L) * children.size(), 0);

    for (int l = 0; l < L; ++l) {
      double base = wireCostForEdge(pe, l);
      if (base >= kInf) {
        continue;
      }
      double nodeTotal;
      Range range;
      choice.clear();
      if (!resolveNode(u, t.nodes[u].x, t.nodes[u].y, l, children, nodeTotal, range, choice)) {
        continue; // no via-stack range covers every child at this parent layer
      }
      dpAt(pe, l) = base + nodeTotal;
      sc.rangeTable[static_cast<size_t>(pe) * L + l] = range;
      std::copy(choice.begin(), choice.end(), sc.choiceFlat.begin() + sc.choiceOff[pe] + l * children.size());
    }
  }
}

// layerAssignDP, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void layerAssignDPPart10(T0 &t, T1 &L, T2 &resolveNode, T3 &choice, T4 &rootChildren, T5 &bestRootCost, T6 &bestRootLayer, T7 &bestRootRange, T8 &bestRootChoice) {
  bestRootChoice.assign(rootChildren.size(), 0);
  for (int r = 0; r < L; ++r) {
    double total;
    Range range;
    choice.clear();
    if (!resolveNode(0, t.nodes[0].x, t.nodes[0].y, r, rootChildren, total, range, choice)) {
      continue;
    }
    if (total < bestRootCost) {
      bestRootCost = total;
      bestRootLayer = r;
      bestRootRange = range;
      bestRootChoice.assign(choice.begin(), choice.end());
    }
  }
}

// layerAssignDP, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3> void layerAssignDPPart11(T0 &rootLayer, T1 &nodeStackRange, T2 &bestRootLayer, T3 &bestRootRange) {
  rootLayer = bestRootLayer;
  nodeStackRange[0] = bestRootRange;
}

// layerAssignDP, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void layerAssignDPPart12(T0 &t, T1 &edgeLayer, T2 &nodeStackRange, T3 &sc, T4 &parentEdge, T5 &childOfNode, T6 &L, T7 &rootChildren, T8 &bestRootChoice, T9 &stack) {
  stack.clear();
  for (size_t k = 0; k < rootChildren.size(); ++k) {
    int ce = rootChildren[k];
    edgeLayer[ce] = bestRootChoice[k];
    stack.push_back(ce);
  }
  while (!stack.empty()) {
    int e = stack.back();
    stack.pop_back();
    int l = edgeLayer[e];
    int u = (parentEdge[t.edges[e].a] == e) ? t.edges[e].a : t.edges[e].b;
    nodeStackRange[u] = sc.rangeTable[static_cast<size_t>(e) * L + l];
    const LayerAssignDPIntSpan children = childOfNode(u);
    for (size_t k = 0; k < children.size(); ++k) {
      int ce = children[k];
      edgeLayer[ce] = sc.choiceFlat[sc.choiceOff[e] + l * children.size() + k];
      stack.push_back(ce);
    }
  }
}

// layerAssignDP, part 13: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void layerAssignDPPart13(T0 &t, T1 &edgeLayer, T2 &rootLayer, T3 &nodeStackRange, T4 &nthuCost, T5 &nodePinRange, T6 &n, T7 &laDumpThis, T8 &laDumpT0, T9 &L, T10 &kInf, T11 &wireCostForEdge, T12 &vdCache, T13 &vdTerm, T14 &vdCount, T15 &vdReady, T16 &vdFill, T17 &bestRootCost) {
  if (laDumpThis) { // Part 263 (trace only): the instance, priced again from the same (unchanged) usage
    const long long ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - laDumpT0).count();
    const int m = static_cast<int>(t.edges.size());
    const double viaUnit = nthuCost ? (gScore.on ? gScore.unitVia : 1.0) : -1.0; // -1: usage-priced vias (not dumped)
    std::vector<double> W(static_cast<size_t>(m) * L);
    for (int e = 0; e < m; ++e) {
      for (int l = 0; l < L; ++l) {
        W[static_cast<size_t>(e) * L + l] = wireCostForEdge(e, l);
      }
    }
    if (vdCache) {
      for (int u = 0; u < n; ++u) {
        if (!vdReady[u]) {
          vdFill(u, t.nodes[u].x, t.nodes[u].y);
        }
      }
    }
    const long long k = gLaDump.written.fetch_add(1, std::memory_order_relaxed);
    std::ofstream f(gLaDump.prefix + "." + std::to_string(k) + ".bin", std::ios::binary);
    auto i32 = [&](int32_t v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
    auto f64 = [&](double v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
    i32(0x3144414C); // "LAD1"
    i32(L);
    i32(n);
    i32(m);
    i32((vdCache ? 1 : 0) | (nodePinRange ? 2 : 0));
    f64(viaUnit);
    f64(kInf);
    for (int u = 0; u < n; ++u) {
      i32(t.nodes[u].x);
      i32(t.nodes[u].y);
      i32(nodePinRange ? (*nodePinRange)[u].first : -1);
      i32(nodePinRange ? (*nodePinRange)[u].second : -1);
    }
    for (int e = 0; e < m; ++e) {
      i32(t.edges[e].a);
      i32(t.edges[e].b);
      i32(t.edges[e].horizontal ? 1 : 0);
    }
    for (double w : W) {
      f64(w);
    }
    if (vdCache) {
      for (int u = 0; u < n; ++u) {
        for (int z = 0; z < L; ++z) {
          const size_t slot = static_cast<size_t>(u) * L + z;
          const int c = z == 0 ? 0 : vdCount[slot];
          i32(c);
          for (int j = 0; j < 2; ++j) {
            f64(j < c ? vdTerm[slot][j].first : 0.0);
            f64(j < c ? vdTerm[slot][j].second : 0.0);
          }
        }
      }
    }
    i32(rootLayer);
    f64(bestRootCost);
    for (int e = 0; e < m; ++e) {
      i32(edgeLayer[e]);
    }
    for (int u = 0; u < n; ++u) {
      i32(nodeStackRange[u].first);
      i32(nodeStackRange[u].second);
    }
    f.write(reinterpret_cast<const char *>(&ns), sizeof ns);
  }
}

bool layerAssignDP(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu,
                    const std::vector<int> &viaCap, const RealLayerPlan &lp, int width,
                    const NetTree &t, std::vector<int> &edgeLayer, int &rootLayer,
                    std::vector<std::pair<int, int>> &nodeStackRange, double viaWeight = 1.0,
                    const std::vector<double> *historyVia = nullptr,
                    const std::vector<double> *historyWireH = nullptr,
                    const std::vector<double> *historyWireV = nullptr, bool nthuCost = false,
                    const std::vector<std::pair<int, int>> *nodePinRange = nullptr) {
  int n = static_cast<int>(t.nodes.size());
  layerAssignDPPart1(t, edgeLayer, rootLayer, nodeStackRange, n);
  if (t.edges.empty()) {
    return true; // single-tile net -- nothing to assign
  }
  const bool laDumpThis = gLaDump.every > 0 && gLaDump.seen.fetch_add(1, std::memory_order_relaxed) % gLaDump.every == 0;
  const auto laDumpT0 = laDumpThis ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
  static thread_local LayerAssignDPLaScratch sc;
  std::vector<int> &parentEdge = sc.parentEdge;
  layerAssignDPPart2(n, parentEdge);
  std::vector<char> &visited = sc.visited;
  layerAssignDPPart3(n, visited);
  std::vector<int> &q = sc.q;
  layerAssignDPPart4(t, parentEdge, visited, q);
  if (static_cast<int>(q.size()) != n) {
    return false; // buildNetTree should already guarantee this never fires
  }
  const std::vector<int> &order = q; // the BFS order (what `order` collected)
  layerAssignDPPart5(t, n, sc, parentEdge);
  auto childOfNode = [&](int v) {
    return LayerAssignDPIntSpan{sc.childList.data() + sc.childStart[v], static_cast<size_t>(sc.childStart[v + 1] - sc.childStart[v])};
  };
  int L = g.nLayers;
  const double kInf = std::numeric_limits<double>::max() / 4;
  auto wireCostForEdge = [&](int ei, int l) -> double { return layerAssignDPLambdaWireCostForEdge(g, ru, lp, width, t, historyWireH, historyWireV, nthuCost, L, kInf, ei, l); };
  auto spanCost = [&](int x, int y, int lo, int hi) -> double { return layerAssignDPLambdaSpanCost(g, rvu, viaCap, viaWeight, historyVia, nthuCost, x, y, lo, hi); };
  std::vector<double> &dp_ = sc.dp;
  layerAssignDPPart6(t, L, kInf, dp_);
  auto dpAt = [&](int e, int l) -> double & { return dp_[static_cast<size_t>(e) * L + l]; };
  const bool vdCache = nthuCost && gViaDemand.on;
  std::vector<std::array<std::pair<double, double>, 2>> &vdTerm = sc.vdTerm;
  std::vector<uint8_t> &vdCount = sc.vdCount;
  std::vector<char> &vdReady = sc.vdReady;
  std::vector<char> &vdNonneg = sc.vdNonneg; // Part 264: every term's product at the node is >= 0
  layerAssignDPPart7(n, L, vdCache, vdTerm, vdCount, vdReady, vdNonneg);
  auto vdFill = [&](int u, int x, int y) { return layerAssignDPLambdaVdFill(g, ru, historyWireH, historyWireV, L, vdTerm, vdCount, vdReady, vdNonneg, u, x, y); };
  int rangeNode = -1;
  size_t rangeKids = 0;
  std::vector<double> &rangeBase = sc.rangeBase;
  std::vector<char> &rangeOk = sc.rangeOk;
  std::vector<int> &rangeChoice = sc.rangeChoice;
  std::vector<uint64_t> &rangeCov = sc.rangeCov;
  std::vector<int> &rangeOrder = sc.rangeOrder;
  std::vector<double> &runBest = sc.runBest;
  std::vector<int> &runLayer = sc.runLayer;
  auto fillRanges = [&](int u, int x, int y, const LayerAssignDPIntSpan &children) { return layerAssignDPLambdaFillRanges(L, kInf, spanCost, dpAt, rangeNode, rangeKids, rangeBase, rangeOk, rangeChoice, rangeCov, rangeOrder, runBest, runLayer, u, x, y, children); };
  auto resolveNode = [&](int u, int x, int y, int ref, const LayerAssignDPIntSpan &children, double &outTotal, Range &outRange, std::vector<int> &outChoice) -> bool { return layerAssignDPLambdaResolveNode(nodePinRange, L, kInf, vdCache, vdTerm, vdCount, vdReady, vdNonneg, vdFill, rangeNode, rangeKids, rangeBase, rangeChoice, rangeCov, rangeOrder, fillRanges, u, x, y, ref, children, outTotal, outRange, outChoice); };
  layerAssignDPPart8(t, sc, L);
  std::vector<int> &choice = sc.choiceTmp;
  layerAssignDPPart9(t, sc, parentEdge, order, childOfNode, L, kInf, wireCostForEdge, dpAt, resolveNode, choice);
  const LayerAssignDPIntSpan rootChildren = childOfNode(0);
  double bestRootCost = kInf;
  int bestRootLayer = 0;
  Range bestRootRange{0, 0};
  std::vector<int> &bestRootChoice = sc.bestRootChoice;
  layerAssignDPPart10(t, L, resolveNode, choice, rootChildren, bestRootCost, bestRootLayer, bestRootRange, bestRootChoice);
  if (bestRootCost >= kInf) {
    return false; // every real layer pair has finite via cost -- defensive only
  }
  layerAssignDPPart11(rootLayer, nodeStackRange, bestRootLayer, bestRootRange);
  std::vector<int> &stack = sc.stack;
  layerAssignDPPart12(t, edgeLayer, nodeStackRange, sc, parentEdge, childOfNode, L, rootChildren, bestRootChoice, stack);
  layerAssignDPPart13(t, edgeLayer, rootLayer, nodeStackRange, nthuCost, nodePinRange, n, laDumpThis, laDumpT0, L, kInf, wireCostForEdge, vdCache, vdTerm, vdCount, vdReady, vdFill, bestRootCost);
  return true;
}

// Commits the DP's own chosen layers: rebuilds rn.segs entirely from the
// reconstructed tree (replacing whatever it held going in), charges real
// wire usage for every edge, and emits + charges exactly one via chain
// per node, spanning that node's own resolved stack range
// (`nodeStackRange`, from `layerAssignDP` above) -- skipped entirely
// when a node's range is empty (every edge there already agrees).
// `charge`, this file's own new parameter (nullptr default preserves every
// pre-existing self-test call site's own behavior), logs every increment
// made here so the negotiation loop can undo/redo this exact commit later
// without a geometry re-walk -- see NetCharge's own comment above.
void commitNetTree(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, int width,
                    const NetTree &t, const std::vector<int> &edgeLayer,
                    const std::vector<std::pair<int, int>> &nodeStackRange, RoutedNet &rn,
                    NetCharge *charge = nullptr) {
  std::vector<Seg> segs;
  for (size_t ei = 0; ei < t.edges.size(); ++ei) {
    const NetTree::Edge &e = t.edges[ei];
    int l = edgeLayer[ei];
    int amount = width + g.minSpacing[l];
    for (int c = e.lo; c < e.hi; ++c) {
      size_t idx = e.horizontal ? g.hIndex(c, e.cross, l) : g.vIndex(e.cross, c, l);
      if (e.horizontal) {
        ru.h[idx] += amount;
        if (charge) {
          charge->ruH.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
        }
      } else {
        ru.v[idx] += amount;
        if (charge) {
          charge->ruV.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(amount)});
        }
      }
    }
    if (e.horizontal) {
      segs.push_back({e.lo, e.cross, l, e.hi, e.cross, l});
    } else {
      segs.push_back({e.cross, e.lo, l, e.cross, e.hi, l});
    }
  }

  for (size_t u = 0; u < t.nodes.size(); ++u) {
    int lo = nodeStackRange[u].first, hi = nodeStackRange[u].second;
    if (lo >= hi) {
      continue; // every edge at this node already agrees -- no stack needed
    }
    int x = t.nodes[u].x, y = t.nodes[u].y;
    for (int l = lo; l < hi; ++l) {
      size_t idx = viaIndex(g, x, y, l);
      rvu.usage[idx] += 1;
      if (charge) {
        charge->rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
      segs.push_back({x, y, l, x, y, l + 1});
    }
  }

  rn.segs = std::move(segs);
}

// Assigns one real layer to an already-merged straight-leg Seg (every wire
// Seg in this file's whole lineage already spans a full leg, not a unit
// tile-edge -- confirmed via commitPath's and commitCandidate's own merge-
// adjacent-same-direction-steps logic -- so this assigns one real layer
// per leg, matching the granularity every prior real-layer router in this
// project already uses). Picks, among the direction-matching real-layer
// candidates, the one with the lowest usage-over-capacity ratio summed
// over every unit tile-edge the leg covers -- then charges every one of
// those covered edges into `ru`, not just the first. Deliberately simpler
// than this file's own (permanently degenerate, single-candidate in this
// lineage) bestHLayer/bestVLayer: a plain usage/capacity ratio, no
// negotiated pricing, is the right amount of mechanism for a single-pass
// greedy fill -- see the file header for why a full parallel real-layer
// negotiation loop is out of scope for this generation.
void assignSegmentLayer(const RoutingGrid &g, RealUsage &ru, const RealLayerPlan &lp,
                         int width, Seg &s) {
  bool horizontal = s.y1 == s.y2;
  const std::vector<int> &candidates = horizontal ? lp.hLayers : lp.vLayers;
  int a = horizontal ? std::min(s.x1, s.x2) : std::min(s.y1, s.y2);
  int b = horizontal ? std::max(s.x1, s.x2) : std::max(s.y1, s.y2);
  int cross = horizontal ? s.y1 : s.x1;

  int best = candidates.front();
  double bestCost = std::numeric_limits<double>::max();
  for (int l : candidates) {
    int amount = width + g.minSpacing[l];
    long long usage = 0, cap = 0;
    for (int t = a; t < b; ++t) {
      size_t idx = horizontal ? g.hIndex(t, cross, l) : g.vIndex(cross, t, l);
      usage += (horizontal ? ru.h[idx] : ru.v[idx]) + amount;
      cap += std::max(1, horizontal ? g.hcap[idx] : g.vcap[idx]);
    }
    double cost = static_cast<double>(usage) / static_cast<double>(cap);
    if (cost < bestCost) {
      bestCost = cost;
      best = l;
    }
  }

  int amount = width + g.minSpacing[best];
  for (int t = a; t < b; ++t) {
    size_t idx = horizontal ? g.hIndex(t, cross, best) : g.vIndex(cross, t, best);
    if (horizontal) {
      ru.h[idx] += amount;
    } else {
      ru.v[idx] += amount;
    }
  }
  s.l1 = s.l2 = best;
}

// Bug found and fixed during this generation's own real-benchmark
// verification: the first version of stitchViasForNet only grouped by
// *segment endpoints*, but MSMV's whole defining mechanism (see
// fr1route.cpp's/vroute.cpp's header) is attaching a net's growing wire
// to any point on its own already-committed wire, mid-span, not just at
// the two ends of some other tree edge. Once a majority of nets escalate
// to the slow/MSMV tier (75993 of 176716 on adaptec1), a huge number of
// real layer mismatches happen exactly at these mid-span attachment
// points, which the endpoint-only version silently never saw -- gr_verify
// caught this as "route is in more than one piece" on thousands of real
// nets (5974 on adaptec1) even after the pin-access fix resolved the
// separate incomplete-nets bug. `coverageAt` below fixes this by
// recording every real layer present at *every unit tile* a Seg's full
// span covers, not just its two endpoints -- exactly matching how
// gr_verify's own connectivity check (and the real physical wire) treats
// two same-layer segments sharing any tile as already connected there,
// and two different-layer segments sharing a tile as needing a real via.
std::map<std::pair<int, int>, std::set<int>> coverageAt(const std::vector<Seg> &segs) {
  std::map<std::pair<int, int>, std::set<int>> cov;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      // A via: a single point, present at both layers it bridges.
      cov[{s.x1, s.y1}].insert(s.l1);
      cov[{s.x1, s.y1}].insert(s.l2);
      continue;
    }
    if (s.x1 == s.x2) {
      for (int y = std::min(s.y1, s.y2); y <= std::max(s.y1, s.y2); ++y) {
        cov[{s.x1, y}].insert(s.l1);
      }
    } else {
      for (int x = std::min(s.x1, s.x2); x <= std::max(s.x1, s.x2); ++x) {
        cov[{x, s.y1}].insert(s.l1);
      }
    }
  }
  return cov;
}

// After every Seg in a net has a real layer, physically stitch together
// any tile where two legs (or a leg and a mid-span MSMV attachment)
// occupy the same (x,y) on different real layers -- a separate,
// unoptimized connectivity pass (via cost/capacity is not charged or
// optimized in this generation, see the file header). For every tile
// with more than one distinct layer present, picks the minimum as the
// reference layer and appends a chain of unit via Segs stepping from the
// reference to every other distinct layer present, one real layer at a
// time -- transitively connecting everything at that tile through the
// reference layer.
void stitchViasForNet(RoutedNet &rn) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (auto &entry : cov) {
    if (entry.second.size() < 2) {
      continue; // every leg at this tile already agrees -- nothing to stitch
    }
    std::vector<int> layers(entry.second.begin(), entry.second.end()); // std::set: already sorted
    int ref = layers.front();
    int x = entry.first.first, y = entry.first.second;
    for (size_t i = 1; i < layers.size(); ++i) {
      for (int l = ref; l < layers[i]; ++l) {
        vias.push_back({x, y, l, x, y, l + 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// Bug found and fixed during this generation's own real-benchmark
// verification, not caught by any hand-built self-test until one was
// added specifically to catch it (see testPinAccessLayerIsAlwaysReached):
// gr_verify (matching eval2008.pl's own real scoring -- gr_verify.cpp's
// own comment: "The route must reach the pin's exact declared layer, not
// merely its tile on some other layer") requires a net's route to touch
// each pin's exact (x, y, layer) triple, not just its tile on any layer.
// fr1route through fr4route's uniform single-layer output happened to
// satisfy this by coincidence -- these benchmarks apparently declare
// most/all pins on layer index 0 -- masking the gap entirely; this file's
// own greedy layer choice, once wires genuinely spread across multiple
// real layers, broke it at massive scale (98% of adaptec1's routed nets
// came back "incomplete" before this fix). assignSegmentLayer/
// stitchViasForNet only ever reason about the *tree's own* internal
// layer choices -- neither one knows where a net's real pins declared
// they must be reached, because RoutedNet::pts never retained pin layers
// in the first place (route()'s own net-construction loop only ever kept
// {x, y}). This pass re-derives that requirement directly from
// `rn.net->pins` (untouched by anything upstream, including
// Steinerization, which only ever appends new points and never touches
// an original pin's own (x, y)) rather than threading pin layers through
// the whole Steinerization pipeline. Must run after stitchViasForNet (and
// re-derive coverage fresh, including its new vias), so a pin's own tile
// is checked against the single, fully-connected layer set
// stitchViasForNet already established there -- not a stale or partial
// view of it.
void stitchPinAccessForNet(RoutedNet &rn) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (const Pin &p : rn.net->pins) {
    auto it = cov.find({p.x, p.y});
    if (it == cov.end() || it->second.empty()) {
      continue; // the tree already spans every pin's (x,y) by construction
    }
    if (it->second.count(p.layer)) {
      continue; // already reached
    }
    int have = *it->second.begin(); // any layer already connected at this tile
    if (p.layer > have) {
      for (int l = have; l < p.layer; ++l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l + 1});
      }
    } else {
      for (int l = have; l > p.layer; --l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l - 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// Bug found (a third one) during this generation's own real-benchmark
// verification: eval2008.pl's own scorer treats any segment whose two
// endpoints match exactly, on the same layer -- (x,y,l)-(x,y,l) -- as a
// hard error ("null route"). route()'s own inherited candidate-commit
// code (commitCandidate, this file's own priceCandidate/commitCandidate,
// unchanged since vroute.cpp) emits exactly this whenever an L/Z-shape
// candidate's own leg happens to be zero-length (its two endpoints
// already share that axis coordinate) -- `segs.push_back({leg.a,
// leg.cross, l, leg.b, leg.cross, l})` with leg.a==leg.b. This has been
// present, silently, in every router in this whole lineage since it was
// first written -- confirmed byte-for-byte identical in fr4route's own
// earlier real adaptec1 output (net n7807 alone had over 200 of them).
// It was never caught because gr_verify doesn't flag it and eval2008.pl
// was never run against any 2D-collapsed generation's raw single-layer
// output before this one. A zero-length segment contributes nothing to
// real wirelength or overflow either way, so dropping it changes no
// measured behavior -- it only removes dead output eval2008.pl is
// stricter about than gr_verify. Rather than patch multiple frozen,
// inherited emission sites (commitCandidate, commitPath, routeGiantNet),
// this generation -- already doing substantial segment post-processing
// -- filters every one out before layer assignment even runs.
void dropDegenerateSegs(RoutedNet &rn) {
  rn.segs.erase(std::remove_if(rn.segs.begin(), rn.segs.end(),
                                [](const Seg &s) {
                                  return s.x1 == s.x2 && s.y1 == s.y2 && s.l1 == s.l2;
                                }),
                rn.segs.end());
}

// This file's own new mechanism: identical to the inherited
// stitchPinAccessForNet above (a pin's own required layer is a fixed
// constraint, not a DP variable -- see the file header), except it also
// charges the new RealViaUsage for every via step it inserts, previously
// entirely uncharged even though via capacity is now modeled everywhere
// else. Kept as a separate function, rather than a flag on the original,
// so NV2ROUTE_VIA_AWARE=0's fallback path stays a byte-for-byte
// reproduction of fr5route's own uncharged behavior. `charge` (nullptr
// default) logs every rvu increment here too -- easy to forget, since it's
// charged outside commitNetTree proper; testChargeLogRoundTripIsExact
// exists specifically to catch a miss here.
void stitchPinAccessForNetChargingVias(const RoutingGrid &g, RealViaUsage &rvu, RoutedNet &rn,
                                        NetCharge *charge = nullptr) {
  auto cov = coverageAt(rn.segs);
  std::vector<Seg> vias;
  for (const Pin &p : rn.net->pins) {
    auto it = cov.find({p.x, p.y});
    if (it == cov.end() || it->second.empty()) {
      continue;
    }
    if (it->second.count(p.layer)) {
      continue;
    }
    int have = *it->second.begin();
    int lo = std::min(have, p.layer), hi = std::max(have, p.layer);
    for (int l = lo; l < hi; ++l) {
      size_t idx = viaIndex(g, p.x, p.y, l);
      rvu.usage[idx] += 1;
      if (charge) {
        charge->rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
    }
    if (p.layer > have) {
      for (int l = have; l < p.layer; ++l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l + 1});
      }
    } else {
      for (int l = have; l > p.layer; --l) {
        vias.push_back({p.x, p.y, l, p.x, p.y, l - 1});
      }
    }
  }
  rn.segs.insert(rn.segs.end(), vias.begin(), vias.end());
}

// ---------------------------------------------------------------------------
// This file's own new mechanism: the negotiation loop itself. Three small
// helpers first, each a direct port of a kroute.cpp counterpart (named in
// each one's own comment), generalized from kroute's separate H/V wire-edge
// arrays to this file's own combined "wire index + via index" charge log.
// ---------------------------------------------------------------------------

// Overflow summed over the union of two charge logs' own touched indices --
// kroute.cpp's own overflowOverUnion, ported. Deduplicates first (a
// resource touched by both `a` and `b` is counted once), so the caller is
// free to pass the same charge for both arguments (as the negotiation loop
// does for its own "before" measurement) without double-counting.
//
// `includeVia` (default true, preserving every pre-existing call site's own
// behavior): whether via-site usage-over-viaCap counts toward the total.
// Confirmed by reading gr_verify.cpp's own totalOverflow computation
// (gr_verify.cpp's own `scan` calls, husage/g.hcap and vusage/g.vcap only)
// -- the real ISPD scoring charges overflow against wire edges only; via
// sites are never a capacitied resource in the actual metric. `viaCap`
// here has always been this project's own internal heuristic (inherited
// from mroute, unchanged since fr6route) for steering the DP's cost
// function away from busy via sites, not a real constraint. The
// negotiation loop's own accept/revert decision passes false, so it judges
// outcomes by the metric that is actually scored; this function's own
// general-purpose default stays true so it remains reusable wherever via
// congestion genuinely is the thing being measured (as in this file's own
// testSupervisedRevertPrimitivesDetectAndUndoAWorseningMove).
long long localOverflow(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                         const std::vector<int> &viaCap, const NetCharge &a, const NetCharge &b,
                         bool includeVia = true) {
  std::set<size_t> hSeen, vSeen, rvuSeen;
  auto addRu = [&](const NetCharge &c) {
    for (const ChargeEntry &e : c.ruH) {
      hSeen.insert(e.idx);
    }
    for (const ChargeEntry &e : c.ruV) {
      vSeen.insert(e.idx);
    }
  };
  addRu(a);
  addRu(b);
  if (includeVia) {
    for (size_t idx : a.rvuIdx) {
      rvuSeen.insert(idx);
    }
    for (size_t idx : b.rvuIdx) {
      rvuSeen.insert(idx);
    }
  }
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  long long total = 0;
  // No std::max(1, ...) clamp here, deliberately -- unlike wireCostForEdge's
  // own use of that clamp (protecting a cost *denominator* from division by
  // zero), gr_verify.cpp's own totalOverflow computation (its `scan` calls:
  // `ov = use[i] - cap[i]`) never clamps capacity, so a real declared-zero
  // edge (a preferred-direction zeroing, or a .gr adjustment that reduces
  // capacity to 0) legitimately contributes its full usage as overflow, not
  // usage-1. Clamping here would silently undercount by exactly 1 per such
  // edge relative to the real scored metric -- found via the small (~0.4%)
  // gap between this file's own internal "best round" number and gr_verify's
  // independently-computed real overflow on the same output.
  for (size_t idx : hSeen) {
    total += std::max(0LL, static_cast<long long>(ru.h[idx]) - g.hcap[idx]);
  }
  for (size_t idx : vSeen) {
    total += std::max(0LL, static_cast<long long>(ru.v[idx]) - g.vcap[idx]);
  }
  for (size_t idx : rvuSeen) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    total += std::max(0LL, static_cast<long long>(rvu.usage[idx]) - std::max(1, cap));
  }
  return total;
}

// Whether a net's own currently-charged resources are, right now, over
// capacity anywhere -- kroute.cpp's own netOverflowed, ported: O(that net's
// own charged cells), never a grid scan, so candidate selection stays cheap
// regardless of grid size. Deliberately keeps checking via sites against
// `viaCap` even though it is only a heuristic, not a real scored capacity
// (see localOverflow's own comment): this function only decides who is
// *eligible* for reprocessing, not whether a reprocessing attempt is kept,
// and a net sitting at a heavily-used via site is exactly the net whose own
// choice might change once historyVia (also driven by this same heuristic)
// has grown -- casting that wider net costs nothing but a cheap reprocessing
// attempt, which the real-overflow-only accept/revert step below will
// reject if it doesn't actually help.
bool netOverflowedVia(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                       const std::vector<int> &viaCap, const NetCharge &c) {
  // No std::max(1, ...) clamp on wire capacity here either -- same reason
  // as localOverflow's own comment: gr_verify's real definition never
  // clamps, and a genuinely zero-capacity edge with nonzero usage is a
  // real overflow, worth flagging as a reprocessing candidate.
  for (const ChargeEntry &e : c.ruH) {
    if (ru.h[e.idx] > g.hcap[e.idx]) {
      return true;
    }
  }
  for (const ChargeEntry &e : c.ruV) {
    if (ru.v[e.idx] > g.vcap[e.idx]) {
      return true;
    }
  }
  size_t plane = static_cast<size_t>(g.nx) * static_cast<size_t>(g.ny);
  for (size_t idx : c.rvuIdx) {
    int l = static_cast<int>(idx / plane);
    int cap = (l >= 0 && l < static_cast<int>(viaCap.size())) ? viaCap[l] : 1;
    if (rvu.usage[idx] > std::max(1, cap)) {
      return true;
    }
  }
  return false;
}

// pd3route: netOverflowedVia without the via-site check (kNthu mode).
bool netOverflowedWire(const RoutingGrid &g, const RealUsage &ru, const NetCharge &c) {
  for (const ChargeEntry &e : c.ruH) {
    if (ru.h[e.idx] > g.hcap[e.idx]) {
      return true;
    }
  }
  for (const ChargeEntry &e : c.ruV) {
    if (ru.v[e.idx] > g.vcap[e.idx]) {
      return true;
    }
  }
  return false;
}

// Whole-grid total overflow -- kroute.cpp's own totalOverflow, generalized
// with the same `includeVia` escape hatch as localOverflow above (default
// true for general-purpose reuse; the negotiation loop's own round-boundary
// bookkeeping passes false so bestRound/convergence/patience all track the
// real, wire-only scored metric gr_verify reports, not a combined metric
// inflated by via sites that were never a real capacity to begin with).
long long totalRealOverflow(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                             const std::vector<int> &viaCap, bool includeVia = true) {
  long long total = 0;
  // No clamp -- see localOverflow's own comment.
  for (size_t i = 0; i < ru.h.size(); ++i) {
    total += std::max(0LL, static_cast<long long>(ru.h[i]) - g.hcap[i]);
  }
  for (size_t i = 0; i < ru.v.size(); ++i) {
    total += std::max(0LL, static_cast<long long>(ru.v[i]) - g.vcap[i]);
  }
  if (includeVia) {
    for (int l = 0; l < static_cast<int>(viaCap.size()); ++l) {
      int cap = std::max(1, viaCap[l]);
      for (int y = 0; y < g.ny; ++y) {
        for (int x = 0; x < g.nx; ++x) {
          total += std::max(0LL, static_cast<long long>(rvu.usage[viaIndex(g, x, y, l)]) - cap);
        }
      }
    }
  }
  return total;
}

struct ViaNegotiationReport {
  long long bestOverflow = std::numeric_limits<long long>::max();
  int bestRound = -1;
  int roundsRun = 0;
  bool convergedToZero = false;
  bool stalled = false;
};

// This file's own new mechanism: bundles one history mechanism's own 8
// knobs into a single by-value struct, so negotiateViaAssignment's own
// signature (now configuring two independent history mechanisms, via and
// wire) doesn't grow past 20 raw parameters. Every field's default matches
// nv1route's own previous raw-parameter defaults exactly.
struct HistKnobs {
  double step = 0.05;
  HistMode mode = HistMode::kAdditive;
  double factor = 1.1;
  int streakThreshold = 1;
  bool scaleByOverflow = false;
  bool relaxEnabled = true;
  double ratioExponent = 1.0;
  double exponentEscalation = 0.0;
};

// The whole new stage, replacing fr7route's own one-shot assignLayers: drop
// any inherited degenerate zero-length segments, then either (default)
// reconstruct each net's real tree once and run round 0 of the joint
// via-cost/capacity-aware DP (see buildNetTree/layerAssignDP/commitNetTree
// above) exactly like fr7route's own single pass, then keep negotiating --
// or, if NV2ROUTE_VIA_AWARE=0 opts out globally, fall back to fr5route's
// own already-proven-correct independent-greedy-plus-stitching path (no
// negotiation loop makes sense without via-awareness). A net whose tree
// reconstruction or DP fails in round 0 (should be rare -- see
// buildNetTree's own comment) falls back to the same greedy path for that
// one net, still charged for consistency, and is never revisited again
// (there is no DP result to renegotiate). Mutates `nets` in place -- called
// once, after route() has fully converged, and before writeSolution.
// pd3route: which layer assignment runs. kInherited is nv2route's, byte
// for byte. kNthu is NTHU-Route 2.0's approach (Layerassignment.cpp): unit
// tile edges, hard wire capacity, via count as the objective, and NTHU's
// net order -- see the file header.
enum class LaMode { kInherited, kNthu };

bool parseLaMode(const char *v, LaMode &out, std::string &err) {
  if (!v) {
    out = LaMode::kNthu;
    return true;
  }
  std::string m(v);
  if (m == "nthu") {
    out = LaMode::kNthu;
  } else if (m == "inherited") {
    out = LaMode::kInherited;
  } else {
    err = "PD3ROUTE_LA must be nthu or inherited (got '" + m + "')";
    return false;
  }
  return true;
}

// Splits every multi-tile tree edge into unit (one-tile) edges, so the DP
// can change layer at any tile instead of holding a whole straight leg on
// one layer. Interior tiles get new nodes; they are never existing nodes
// (buildNetTree already splits a leg at every node lying on it), so the
// result is still a tree with the same tile coverage.
void splitToUnitEdges(const NetTree &in, NetTree &out) {
  // pd37route: cleared, not reassigned, so a reused `out` keeps its
  // capacity (the same contents).
  out.nodes.assign(in.nodes.begin(), in.nodes.end());
  out.edges.clear();
  for (const NetTree::Edge &e : in.edges) {
    int prev = e.a;
    Point pa = in.nodes[e.a];
    int startCoord = e.horizontal ? pa.x : pa.y;
    int endCoord = e.horizontal ? in.nodes[e.b].x : in.nodes[e.b].y;
    if (startCoord == endCoord) { // defensive: buildNetTree never emits one
      out.edges.push_back(e);
      continue;
    }
    int step = endCoord > startCoord ? 1 : -1;
    for (int c = startCoord + step; c != endCoord; c += step) {
      int nn = static_cast<int>(out.nodes.size());
      out.nodes.push_back(e.horizontal ? Point{c, e.cross} : Point{e.cross, c});
      int lo = std::min(c - step, c);
      out.edges.push_back({prev, nn, e.horizontal, e.cross, lo, lo + 1});
      prev = nn;
    }
    int lo = std::min(endCoord - step, endCoord);
    out.edges.push_back({prev, e.b, e.horizontal, e.cross, lo, lo + 1});
  }
  if (out.adj.size() > out.nodes.size()) {
    out.adj.resize(out.nodes.size());
  }
  for (std::vector<int> &a : out.adj) {
    a.clear();
  }
  out.adj.resize(out.nodes.size());
  for (int ei = 0; ei < static_cast<int>(out.edges.size()); ++ei) {
    out.adj[out.edges[ei].a].push_back(ei);
    out.adj[out.edges[ei].b].push_back(ei);
  }
}

// ---------------------------------------------------------------------------
// pd6route's own mechanism: 2-pin-piece reroutes (NTHU-Route's granularity).
//
// A net's 2D wiring is taken as a tree of unit tile edges (buildNetTree with
// dropCycles and pin nodes, split to unit edges). Its key tiles are its pin
// tiles and every tile whose degree is not 2; a piece is a maximal path
// between two key tiles. Rerouting a piece: take it out (the tree falls into
// two parts, A holding one end and B the other), then reconnect A to B with
// one MSMV search from every tile of A to any tile of B -- NTHU reconnects
// only the piece's two endpoints; attaching anywhere on either part is
// strictly more freedom. The rest of the net never moves. The result is
// still a tree: the path's interior tiles are neither A's (the search would
// have started there) nor B's (it stops at the first B tile).
//
// Which pieces: those with an overflowed tile edge, or (box != nullptr)
// those with a tile inside the box. Each is attempted once per call, in the
// net's current state; `accept` decides whether a locally worse piece
// reroute is kept (kKeep) or undone (kRevert). On return the net's segs and
// charges are its unit tile edges on layer 0, usage matches them, and a
// dropped redundant cycle stretch is no longer charged.
// ---------------------------------------------------------------------------

struct TileBox; // defined with the region stage; only its fields are read here
bool tileInBox(const TileBox *box, int x, int y);

struct RerouteNetPiecesUE {
  bool h;
  int x, y; // h: (x,y)-(x+1,y); v: (x,y)-(x,y+1)
};

// rerouteNetPieces, part 1: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart1(T0 &rn, T1 &pinTiles) {
  for (const Pin &p : rn.net->pins) {
    pinTiles.push_back({p.x, p.y});
  }
}

// rerouteNetPieces, part 2: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart2(T0 &legs, T1 &tree) {
  splitToUnitEdges(legs, tree);
}

// rerouteNetPieces, part 3: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart3(T0 &tree, T1 &ue) {
  for (const NetTree::Edge &e : tree.edges) {
    ue.push_back(e.horizontal ? RerouteNetPiecesUE{true, e.lo, e.cross} : RerouteNetPiecesUE{false, e.cross, e.lo});
  }
}

// rerouteNetPieces, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void rerouteNetPiecesPart4(T0 &g, T1 &usage, T2 &rn, T3 &ue, T4 &charge, T5 &apply) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  for (const RerouteNetPiecesUE &u : ue) {
    apply(charge(u), +1);
  }
}

// rerouteNetPieces, part 5: the next statements of the test
template <class T0, class T1, class T2> void rerouteNetPiecesPart5(T0 &pinTiles, T1 &key, T2 &pins) {
  for (const Point &p : pinTiles) {
    pins.insert(key(p.x, p.y));
  }
}

// rerouteNetPiecesPart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void rerouteNetPiecesPart6CasePart1(T0 &ue, T1 &key, T2 &ends, T3 &adj) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    auto [a, b] = ends(ue[i]);
    adj[key(a.x, a.y)].push_back(i);
    adj[key(b.x, b.y)].push_back(i);
  }
}

// rerouteNetPiecesPart6Case, part 2: Grow the maximal path through `start` in both directions.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void rerouteNetPiecesPart6CasePart2(T0 &box, T1 &ue, T2 &key, T3 &overflowed, T4 &ends, T5 &tried, T6 &adj, T7 &isKey, T8 &used, T9 &piece, T10 &endA, T11 &endB) {
  for (int start = 0; start < static_cast<int>(ue.size()) && piece.empty(); ++start) {
    if (used[start]) {
      continue;
    }
    // Grow the maximal path through `start` in both directions.
    std::vector<int> path = {start};
    used[start] = 1;
    long long tips[2];
    auto [a0, b0] = ends(ue[start]);
    long long from[2] = {key(a0.x, a0.y), key(b0.x, b0.y)};
    for (int side = 0; side < 2; ++side) {
      long long t = from[side];
      int prevEdge = start;
      while (!isKey(t)) {
        int nextEdge = adj[t][0] == prevEdge ? adj[t][1] : adj[t][0];
        if (used[nextEdge]) {
          break;
        }
        used[nextEdge] = 1;
        path.push_back(nextEdge);
        auto [na, nb] = ends(ue[nextEdge]);
        t = key(na.x, na.y) == t ? key(nb.x, nb.y) : key(na.x, na.y);
        prevEdge = nextEdge;
      }
      tips[side] = t;
    }
    auto pr = std::minmax(tips[0], tips[1]);
    if (tried.count(pr)) {
      continue;
    }
    bool want = false;
    for (int e : path) {
      if (box) {
        auto [a, b] = ends(ue[e]);
        want = want || tileInBox(box, a.x, a.y) || tileInBox(box, b.x, b.y);
      } else {
        want = want || overflowed(ue[e]);
      }
    }
    if (want) {
      piece = path;
      endA = tips[0];
      endB = tips[1];
    }
  }
}

// rerouteNetPiecesPart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2> void rerouteNetPiecesPart6CasePart3(T0 &tried, T1 &endA, T2 &endB) {
  tried.insert(std::minmax(endA, endB));
}

// rerouteNetPiecesPart6Case, part 4: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart6CasePart4(T0 &piece, T1 &inPiece) {
  for (int e : piece) {
    inPiece[e] = 1;
  }
}

// rerouteNetPiecesPart6Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void rerouteNetPiecesPart6CasePart5(T0 &ue, T1 &key, T2 &ends, T3 &inPiece, T4 &uf, T5 &find) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      long long ra = find(key(a.x, a.y)), rb = find(key(b.x, b.y));
      if (ra != rb) {
        uf[ra] = rb;
      }
    }
  }
}

// rerouteNetPiecesPart6Case, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void rerouteNetPiecesPart6CasePart6(T0 &ue, T1 &key, T2 &ends, T3 &endA, T4 &endB, T5 &inPiece, T6 &addTile) {
  addTile(endA);
  addTile(endB);
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      addTile(key(a.x, a.y));
      addTile(key(b.x, b.y));
    }
  }
}

// rerouteNetPiecesPart6Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3> void rerouteNetPiecesPart6CasePart7(T0 &ue, T1 &charge, T2 &piece, T3 &oldCh) {
  for (int e : piece) {
    oldCh.push_back(charge(ue[e]));
  }
}

// rerouteNetPiecesPart6Case, part 8: the next statements of the test
template <class T0, class T1> void rerouteNetPiecesPart6CasePart8(T0 &apply, T1 &oldCh) {
  for (const ChargeRecord &c : oldCh) {
    apply(c, -1);
  }
}

// rerouteNetPiecesPart6Case, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void rerouteNetPiecesPart6CasePart9(T0 &g, T1 &usage, T2 &prices, T3 &st, T4 &amount, T5 &key, T6 &ends, T7 &endA, T8 &endB, T9 &seenT, T10 &fresh, T11 &patterned) {
  if (patternFirst) {
    Point pa{static_cast<int>(endA >> 32), static_cast<int>(static_cast<unsigned>(endA & 0xffffffffLL))};
    Point pb{static_cast<int>(endB >> 32), static_cast<int>(static_cast<unsigned>(endB & 0xffffffffLL))};
    if (gReadTiles) { // Part 236: the L / Z candidates lie in the ends' bounding box
      for (int y = std::min(pa.y, pb.y); y <= std::max(pa.y, pb.y); ++y) {
        for (int x = std::min(pa.x, pb.x); x <= std::max(pa.x, pb.x); ++x) {
          gReadTiles->push_back(y * gReadNx + x);
        }
      }
    }
    double bestCost = std::numeric_limits<double>::infinity();
    std::vector<RerouteNetPiecesUE> best;
    for (const Candidate &cand : generateCandidates(pa, pb)) {
      std::vector<RerouteNetPiecesUE> edges;
      for (const Leg &leg : cand) {
        for (int c = leg.a; c < leg.b; ++c) {
          edges.push_back(leg.horizontal ? RerouteNetPiecesUE{true, c, leg.cross} : RerouteNetPiecesUE{false, leg.cross, c});
        }
      }
      bool fits = true;
      double cost = 0;
      for (const RerouteNetPiecesUE &u : edges) {
        size_t i = u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0);
        long long room = u.h ? usage.capH[i] - usage.h[i] : usage.capV[i] - usage.v[i];
        if (room < amount) {
          fits = false;
          break;
        }
        auto [ta, tb] = ends(u);
        for (const Point &t : {ta, tb}) {
          long long k = key(t.x, t.y);
          if (k != endA && k != endB && seenT.count(k)) {
            fits = false;
            break;
          }
        }
        if (!fits) {
          break;
        }
        cost += u.h ? wireCostH(prices, i, amount) : wireCostV(prices, i, amount);
      }
      if (fits && cost < bestCost) {
        bestCost = cost;
        best = std::move(edges);
      }
    }
    if (!best.empty()) {
      fresh = std::move(best);
      patterned = true;
      ++st.patterned;
      if (!gA1Dry) {
        ++patternedTotal;
      }
    }
  }
}

// rerouteNetPiecesPart6CaseStep: one statement of rerouteNetPiecesPart6Case that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> std::optional<bool> rerouteNetPiecesPart6CaseStep(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &rn, T6 &margin, T7 &amount, T8 &apply, T9 &endA, T10 &endB, T11 &sources, T12 &sinks, T13 &seenT, T14 &oldCh, T15 &fresh, T16 &patterned) {
if (!patterned) {
  const bool probe = detourProbeSample(std::min(endA, endB), std::max(endA, endB)); // Part 235, trace only
  const auto tm0 = std::chrono::steady_clock::now();
  MSMVResult r = routeStepMSMV(g, prices, lp, region, sources, sinks, rn.net->minWidth, margin, true);
  if (!r.found) {
    for (const ChargeRecord &c : oldCh) {
      apply(c, +1);
    }
    return std::optional<bool>(false);
  }
  for (size_t k = 1; k < r.path.size(); ++k) {
    const PathNode &p = r.path[k - 1], &q = r.path[k];
    fresh.push_back(p.y == q.y ? RerouteNetPiecesUE{true, std::min(p.x, q.x), p.y} : RerouteNetPiecesUE{false, p.x, std::min(p.y, q.y)});
  }
  if (probe) {
    const long long ns =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - tm0).count();
    std::vector<std::array<int, 3>> me;
    for (const RerouteNetPiecesUE &u : fresh) {
      me.push_back({u.h ? 1 : 0, u.x, u.y});
    }
    Point pa{static_cast<int>(endA >> 32), static_cast<int>(static_cast<unsigned>(endA & 0xffffffffLL))};
    Point pb{static_cast<int>(endB >> 32), static_cast<int>(static_cast<unsigned>(endB & 0xffffffffLL))};
    detourProbe(g, usage, prices, amount, pa, pb, margin, seenT, me, ns);
  }
}
  return std::nullopt;
}

// rerouteNetPiecesPart6Case, part 10: the next statements of the test
void rerouteNetPiecesPart6CasePart10() {
  if (!gA1Dry) {
    ++piecesTotal;
  }
}

// rerouteNetPiecesPart6Case, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void rerouteNetPiecesPart6CasePart11(T0 &st, T1 &charge, T2 &apply, T3 &fresh, T4 &newCh) {
  for (const RerouteNetPiecesUE &u : fresh) {
    newCh.push_back(charge(u));
    apply(newCh.back(), +1);
  }
  ++st.pieces;
}

// rerouteNetPiecesPart6Case, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3> void rerouteNetPiecesPart6CasePart12(T0 &ue, T1 &inPiece, T2 &fresh, T3 &next) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      next.push_back(ue[i]);
    }
  }
  next.insert(next.end(), fresh.begin(), fresh.end());
  ue = std::move(next);
}

// rerouteNetPiecesPart6Case: the body of a loop of rerouteNetPiecesPart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> bool rerouteNetPiecesPart6Case(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &rn, T6 &margin, T7 &accept, T8 &box, T9 &st, T10 &ue, T11 &amount, T12 &charge, T13 &apply, T14 &key, T15 &pins, T16 &overflowed, T17 &ends, T18 &tried) {
  std::map<long long, std::vector<int>> adj;
  rerouteNetPiecesPart6CasePart1(ue, key, ends, adj);
  auto isKey = [&](long long t) { return pins.count(t) || adj[t].size() != 2; };
  std::vector<char> used(ue.size(), 0);
  std::vector<int> piece;
  long long endA = 0, endB = 0;
  rerouteNetPiecesPart6CasePart2(box, ue, key, overflowed, ends, tried, adj, isKey, used, piece, endA, endB);
  if (piece.empty()) {
    return true;
  }
  rerouteNetPiecesPart6CasePart3(tried, endA, endB);
  std::vector<char> inPiece(ue.size(), 0);
  rerouteNetPiecesPart6CasePart4(piece, inPiece);
  std::map<long long, long long> uf;
  std::function<long long(long long)> find = [&](long long a) {
    auto it = uf.find(a);
    if (it == uf.end() || it->second == a) {
      return a;
    }
    return it->second = find(it->second);
  };
  rerouteNetPiecesPart6CasePart5(ue, key, ends, inPiece, uf, find);
  long long rootA = find(endA), rootB = find(endB);
  if (rootA == rootB) {
    return false; // not a tree after all -- leave this piece alone
  }
  std::vector<PathNode> sources;
  std::vector<Point> sinks;
  std::set<long long> seenT;
  auto addTile = [&](long long t) {
    if (!seenT.insert(t).second) {
      return;
    }
    int x = static_cast<int>(t >> 32), y = static_cast<int>(static_cast<unsigned>(t & 0xffffffffLL));
    long long r = find(t);
    if (r == rootA) {
      sources.push_back({x, y, 0});
    } else if (r == rootB) {
      sinks.push_back({x, y});
    }
  };
  rerouteNetPiecesPart6CasePart6(ue, key, ends, endA, endB, inPiece, addTile);
  std::vector<ChargeRecord> oldCh;
  rerouteNetPiecesPart6CasePart7(ue, charge, piece, oldCh);
  long long before = overflowOverUnion(g, usage, oldCh, oldCh);
  rerouteNetPiecesPart6CasePart8(apply, oldCh);
  std::vector<RerouteNetPiecesUE> fresh;
  bool patterned = false;
  rerouteNetPiecesPart6CasePart9(g, usage, prices, st, amount, key, ends, endA, endB, seenT, fresh, patterned);
  if (auto optPart = rerouteNetPiecesPart6CaseStep(g, usage, prices, lp, region, rn, margin, amount, apply, endA, endB, sources, sinks, seenT, oldCh, fresh, patterned)) {
    return std::move(*optPart);
  }
  rerouteNetPiecesPart6CasePart10();
  std::vector<ChargeRecord> newCh;
  rerouteNetPiecesPart6CasePart11(st, charge, apply, fresh, newCh);
  long long after = overflowOverUnion(g, usage, oldCh, newCh);
  if (revertReroute(accept, before, after)) {
    for (const ChargeRecord &c : newCh) {
      apply(c, -1);
    }
    for (const ChargeRecord &c : oldCh) {
      apply(c, +1);
    }
    ++st.reverted;
    return false;
  }
  std::vector<RerouteNetPiecesUE> next;
  rerouteNetPiecesPart6CasePart12(ue, inPiece, fresh, next);
  return false;
}

// rerouteNetPieces, part 6: Tile adjacency and degree in the net's current state.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18> void rerouteNetPiecesPart6(T0 &g, T1 &usage, T2 &prices, T3 &lp, T4 &region, T5 &rn, T6 &margin, T7 &accept, T8 &box, T9 &st, T10 &ue, T11 &amount, T12 &charge, T13 &apply, T14 &key, T15 &pins, T16 &overflowed, T17 &ends, T18 &tried) {
  for (int guard = 0; guard < 100000; ++guard) {
    if (rerouteNetPiecesPart6Case(g, usage, prices, lp, region, rn, margin, accept, box, st, ue, amount, charge, apply, key, pins, overflowed, ends, tried)) {
      break;
    }
  }
}

// rerouteNetPieces, part 7: the next statements of the test
template <class T0, class T1, class T2> void rerouteNetPiecesPart7(T0 &rn, T1 &ue, T2 &charge) {
  rn.segs.clear();
  rn.charges.clear();
  for (const RerouteNetPiecesUE &u : ue) {
    rn.charges.push_back(charge(u));
    rn.segs.push_back(u.h ? Seg{u.x, u.y, 0, u.x + 1, u.y, 0} : Seg{u.x, u.y, 0, u.x, u.y + 1, 0});
  }
}

PieceStats rerouteNetPieces(const RoutingGrid &g, Usage &usage, const Prices &prices, const LayerPlan &lp,
                            SearchRegion &region, RoutedNet &rn, int margin, AcceptMode accept,
                            const TileBox *box) {
  NetClock netClock(rn.net, kNtMaze); // Part 131
  PieceStats st;
  std::vector<Point> pinTiles;
  rerouteNetPiecesPart1(rn, pinTiles);
  NetTree legs, tree;
  if (!buildNetTree(rn.segs, legs, true, &pinTiles) || legs.edges.empty()) {
    st.ok = false;
    return st;
  }
  rerouteNetPiecesPart2(legs, tree);
  std::vector<RerouteNetPiecesUE> ue;
  rerouteNetPiecesPart3(tree, ue);
  const int amount = rn.net->minWidth + g.minSpacing[0];
  auto charge = [&](const RerouteNetPiecesUE &u) { return ChargeRecord{u.h, u.h ? u.y : u.x, u.h ? u.x : u.y, (u.h ? u.x : u.y) + 1, 0, amount}; };
  auto apply = [&](const ChargeRecord &c, int sign) {
    if (c.horizontal) {
      usage.h[g.hIndex(c.a, c.cross, 0)] += sign * c.amount;
    } else {
      usage.v[g.vIndex(c.cross, c.a, 0)] += sign * c.amount;
    }
  };
  rerouteNetPiecesPart4(g, usage, rn, ue, charge, apply);
  auto key = [](int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); };
  std::set<long long> pins;
  rerouteNetPiecesPart5(pinTiles, key, pins);
  auto overflowed = [&](const RerouteNetPiecesUE &u) {
    size_t i = u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0);
    return u.h ? usage.h[i] > usage.capH[i] : usage.v[i] > usage.capV[i];
  };
  auto ends = [](const RerouteNetPiecesUE &u) {
    return std::make_pair(Point{u.x, u.y}, u.h ? Point{u.x + 1, u.y} : Point{u.x, u.y + 1});
  };
  std::set<std::pair<long long, long long>> tried; // piece endpoint pairs attempted this call
  rerouteNetPiecesPart6(g, usage, prices, lp, region, rn, margin, accept, box, st, ue, amount, charge, apply, key, pins, overflowed, ends, tried);
  rerouteNetPiecesPart7(rn, ue, charge);
  return st;
}

// ---------------------------------------------------------------------------
// pd7route's own mechanism: overflow-safe wirelength and bend recovery.
//
// After the 2D stages, every piece of every net (pieces as in
// rerouteNetPieces) is taken out and the two parts of the net's tree are
// reconnected by a bend-aware search: 1 per tile edge plus `bend` per change
// of direction, and a tile edge is usable only if this piece fits in it
// (usage + amount <= capacity). The new piece is kept only if its cost is
// strictly lower than the old piece's (its length plus `bend` per interior
// corner). Since every tile edge the new piece uses has room for it, the
// local overflow never rises -- a zero-overflow solution stays zero.
//
// Why bends: every 2D corner forces at least one via (horizontal and
// vertical wires live on different layers), and on adaptec1 this project's
// vias outnumber NTHU-Route's by 2.2x (3.93M vs 1.77M) against 1.3x for wire
// (4.75M vs 3.59M). The negotiation stages price congestion only (the WL
// weight decays to ~1e-4) and never price a turn.
// ---------------------------------------------------------------------------

struct WlSettings {
  bool enabled = true; // PD7ROUTE_WL
  // Defaults from the adaptec1 sweep (HISTORY_COST_SWEEP.md Part 69): the
  // box margin mattered more than the corner cost (bend 3 / 4 passes:
  // margin 3 -> 6050170 scored WL, margin 8 -> 5991707).
  int passes = 4;      // PD7ROUTE_WL_PASSES
  double bend = 3.0;   // PD7ROUTE_WL_BEND: cost of a corner, in tile edges
  int margin = 8;      // PD7ROUTE_WL_MARGIN: box around the two parts
};

bool parseWlSettings(const char *enabled, const char *passes, const char *bend, const char *margin,
                     WlSettings &out, std::string &err) {
  WlSettings w;
  if (enabled) {
    std::string e(enabled);
    if (e != "0" && e != "1") {
      err = "PD7ROUTE_WL must be 0 or 1 (got '" + e + "')";
      return false;
    }
    w.enabled = e == "1";
  }
  auto parseInt = [&](const char *v, const char *name, int lo, int &dst) {
    if (!v) {
      return true;
    }
    char *end = nullptr;
    long x = std::strtol(v, &end, 10);
    if (end == v || *end != '\0' || x < lo || x > 1000000) {
      err = std::string(name) + " must be an integer >= " + std::to_string(lo) + " (got '" + v + "')";
      return false;
    }
    dst = static_cast<int>(x);
    return true;
  };
  if (!parseInt(passes, "PD7ROUTE_WL_PASSES", 0, w.passes) || !parseInt(margin, "PD7ROUTE_WL_MARGIN", 0, w.margin)) {
    return false;
  }
  if (bend) {
    char *end = nullptr;
    double b = std::strtod(bend, &end);
    if (end == bend || *end != '\0' || !std::isfinite(b) || b < 0.0) {
      err = std::string("PD7ROUTE_WL_BEND must be a finite number >= 0 (got '") + bend + "')";
      return false;
    }
    w.bend = b;
  }
  out = w;
  return true;
}

/// The tiles of the state chain that ends at `found`, source first (`par` links a state to its predecessor, -1 at a source).
/// Consecutive states on the same tile cannot occur (every move changes tile), so the path is a tile sequence.
static std::vector<Point> bendAwareTrace(int found, const std::vector<int> &par, int x0, int y0, int w) {
  std::vector<Point> path;
  for (int st = found; st != -1; st = par[st]) {
    path.push_back({x0 + (st / 2) % w, y0 + (st / 2) / w});
  }
  std::reverse(path.begin(), path.end());
  return path;
}

// Bend-aware multi-source multi-sink search over (tile, arrival direction)
// states. Sources start in both directions at cost 0 (the attachment is
// free to leave either way); reaching any sink tile ends the search.
// `usable(h, x, y)` says whether the tile edge (h: (x,y)-(x+1,y); else
// (x,y)-(x,y+1)) may be used. A* with Manhattan distance to the sinks'
// bounding box (every step costs >= 1): admissible and consistent.
// Returns the path's tiles, source first, and its cost; empty if none.
std::vector<Point> bendAwareSearch(int x0, int y0, int x1, int y1, const std::vector<Point> &sources,
                                   const std::vector<Point> &sinks, double bend,
                                   const std::function<bool(bool, int, int)> &usable, double &cost) {
  int w = x1 - x0 + 1, h = y1 - y0 + 1;
  auto id = [&](int x, int y, int d) { return ((y - y0) * w + (x - x0)) * 2 + d; };
  std::vector<double> dist(static_cast<size_t>(w) * h * 2, std::numeric_limits<double>::infinity());
  std::vector<int> par(dist.size(), -1);
  std::vector<char> isSink(static_cast<size_t>(w) * h, 0);
  int sx0 = sinks[0].x, sx1 = sinks[0].x, sy0 = sinks[0].y, sy1 = sinks[0].y;
  for (const Point &s : sinks) {
    if (s.x < x0 || s.x > x1 || s.y < y0 || s.y > y1) {
      continue;
    }
    isSink[(s.y - y0) * w + (s.x - x0)] = 1;
    sx0 = std::min(sx0, s.x);
    sx1 = std::max(sx1, s.x);
    sy0 = std::min(sy0, s.y);
    sy1 = std::max(sy1, s.y);
  }
  auto hval = [&](int x, int y) {
    return static_cast<double>(std::max({0, sx0 - x, x - sx1}) + std::max({0, sy0 - y, y - sy1}));
  };
  using QE = std::pair<double, int>;
  std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
  for (const Point &s : sources) {
    if (s.x < x0 || s.x > x1 || s.y < y0 || s.y > y1) {
      continue;
    }
    for (int d = 0; d < 2; ++d) {
      dist[id(s.x, s.y, d)] = 0;
      q.push({hval(s.x, s.y), id(s.x, s.y, d)});
    }
  }
  int found = -1;
  while (!q.empty()) {
    auto [f, st] = q.top();
    q.pop();
    int tile = st / 2, d = st % 2;
    int x = x0 + tile % w, y = y0 + tile / w;
    double dv = dist[st];
    if (f > dv + hval(x, y) + 1e-9) {
      continue;
    }
    if (isSink[tile]) {
      found = st;
      break;
    }
    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; ++k) {
      int nx = x + dx[k], ny = y + dy[k];
      if (nx < x0 || nx > x1 || ny < y0 || ny > y1) {
        continue;
      }
      bool hz = k < 2;
      if (!usable(hz, std::min(x, nx), std::min(y, ny))) {
        continue;
      }
      int nd = hz ? 0 : 1;
      double nc = dv + 1.0 + (nd != d ? bend : 0.0);
      int ns = id(nx, ny, nd);
      if (nc < dist[ns] - 1e-12) {
        dist[ns] = nc;
        par[ns] = st;
        q.push({nc + hval(nx, ny), ns});
      }
    }
  }
  if (found < 0) {
    return std::vector<Point>();
  }
  cost = dist[found];
  return bendAwareTrace(found, par, x0, y0, w);
}

struct WlReport {
  long long wireBefore = 0, wireAfter = 0;
  int piecesImproved = 0;
};

long long total2DWire(const std::vector<RoutedNet> &nets) {
  long long t = 0;
  for (const RoutedNet &rn : nets) {
    for (const ChargeRecord &c : rn.charges) {
      t += c.b - c.a;
    }
  }
  return t;
}

// One net: every piece once, in the net's current state.
struct WlRecoverNetUE {
  bool h;
  int x, y;
};

// wlRecoverNet, part 1: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart1(T0 &rn, T1 &pinTiles) {
  for (const Pin &p : rn.net->pins) {
    pinTiles.push_back({p.x, p.y});
  }
}

// wlRecoverNet, part 2: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart2(T0 &legs, T1 &tree) {
  splitToUnitEdges(legs, tree);
}

// wlRecoverNet, part 3: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart3(T0 &tree, T1 &ue) {
  for (const NetTree::Edge &e : tree.edges) {
    ue.push_back(e.horizontal ? WlRecoverNetUE{true, e.lo, e.cross} : WlRecoverNetUE{false, e.cross, e.lo});
  }
}

// wlRecoverNet, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void wlRecoverNetPart4(T0 &g, T1 &usage, T2 &rn, T3 &ue, T4 &add) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
  for (const WlRecoverNetUE &u : ue) {
    add(u, +1);
  }
}

// wlRecoverNet, part 5: the next statements of the test
template <class T0, class T1, class T2> void wlRecoverNetPart5(T0 &pinTiles, T1 &key, T2 &pins) {
  for (const Point &p : pinTiles) {
    pins.insert(key(p.x, p.y));
  }
}

// wlRecoverNetPart6Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void wlRecoverNetPart6CasePart1(T0 &ue, T1 &key, T2 &ends, T3 &adj) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    auto [a, b] = ends(ue[i]);
    adj[key(a.x, a.y)].push_back(i);
    adj[key(b.x, b.y)].push_back(i);
  }
}

// wlRecoverNetPart6Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void wlRecoverNetPart6CasePart2(T0 &ue, T1 &key, T2 &ends, T3 &tried, T4 &adj, T5 &isKey, T6 &used, T7 &piece, T8 &endA, T9 &endB) {
  for (int start = 0; start < static_cast<int>(ue.size()) && piece.empty(); ++start) {
    if (used[start]) {
      continue;
    }
    std::vector<int> path = {start};
    used[start] = 1;
    long long tips[2];
    auto [a0, b0] = ends(ue[start]);
    long long from[2] = {key(a0.x, a0.y), key(b0.x, b0.y)};
    for (int side = 0; side < 2; ++side) {
      long long t = from[side];
      int prevEdge = start;
      while (!isKey(t)) {
        int nextEdge = adj[t][0] == prevEdge ? adj[t][1] : adj[t][0];
        if (used[nextEdge]) {
          break;
        }
        used[nextEdge] = 1;
        path.push_back(nextEdge);
        auto [na, nb] = ends(ue[nextEdge]);
        t = key(na.x, na.y) == t ? key(nb.x, nb.y) : key(na.x, na.y);
        prevEdge = nextEdge;
      }
      tips[side] = t;
    }
    if (tried.count(std::minmax(tips[0], tips[1]))) {
      continue;
    }
    piece = path;
    endA = tips[0];
    endB = tips[1];
  }
}

// wlRecoverNetPart6Case, part 3: the next statements of the test
template <class T0, class T1, class T2> void wlRecoverNetPart6CasePart3(T0 &tried, T1 &endA, T2 &endB) {
  tried.insert(std::minmax(endA, endB));
}

// wlRecoverNetPart6Case, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void wlRecoverNetPart6CasePart4(T0 &ue, T1 &key, T2 &ends, T3 &piece, T4 &orient) {
  for (int e : piece) {
    auto [a, b] = ends(ue[e]);
    orient[key(a.x, a.y)] |= ue[e].h ? 1 : 2;
    orient[key(b.x, b.y)] |= ue[e].h ? 1 : 2;
  }
}

// wlRecoverNetPart6Case, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void wlRecoverNetPart6CasePart5(T0 &endA, T1 &endB, T2 &orient, T3 &corners) {
  for (auto &[t, o] : orient) {
    if (o == 3 && t != endA && t != endB) {
      ++corners;
    }
  }
}

// wlRecoverNetPart6Case, part 6: the next statements of the test
template <class T0, class T1> void wlRecoverNetPart6CasePart6(T0 &piece, T1 &inPiece) {
  for (int e : piece) {
    inPiece[e] = 1;
  }
}

// wlRecoverNetPart6Case, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void wlRecoverNetPart6CasePart7(T0 &ue, T1 &key, T2 &ends, T3 &inPiece, T4 &uf, T5 &find) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      long long ra = find(key(a.x, a.y)), rb = find(key(b.x, b.y));
      if (ra != rb) {
        uf[ra] = rb;
      }
    }
  }
}

// wlRecoverNetPart6CaseLambdaAddTile: the body of the helper addTile of wlRecoverNetPart6Case.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto wlRecoverNetPart6CaseLambdaAddTile(T0 &find, T1 &rootA, T2 &rootB, T3 &src, T4 &snk, T5 &seenT, T6 &bx0, T7 &by0, T8 &bx1, T9 &by1, long long t) {
  if (!seenT.insert(t).second) {
    return;
  }
  int x = static_cast<int>(t >> 32), y = static_cast<int>(static_cast<unsigned>(t & 0xffffffffLL));
  long long r = find(t);
  if (r != rootA && r != rootB) {
    return;
  }
  (r == rootA ? src : snk).push_back({x, y});
  bx0 = std::min(bx0, x);
  bx1 = std::max(bx1, x);
  by0 = std::min(by0, y);
  by1 = std::max(by1, y);
}

// wlRecoverNetPart6Case, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void wlRecoverNetPart6CasePart8(T0 &ue, T1 &add, T2 &key, T3 &ends, T4 &piece, T5 &endA, T6 &endB, T7 &inPiece, T8 &addTile) {
  addTile(endA);
  addTile(endB);
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      auto [a, b] = ends(ue[i]);
      addTile(key(a.x, a.y));
      addTile(key(b.x, b.y));
    }
  }
  for (int e : piece) {
    add(ue[e], -1);
  }
}

// wlRecoverNetPart6Case, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void wlRecoverNetPart6CasePart9(T0 &ue, T1 &add, T2 &improved, T3 &inPiece, T4 &p, T5 &next) {
  for (int i = 0; i < static_cast<int>(ue.size()); ++i) {
    if (!inPiece[i]) {
      next.push_back(ue[i]);
    }
  }
  for (size_t k = 1; k < p.size(); ++k) {
    WlRecoverNetUE u = p[k].y == p[k - 1].y ? WlRecoverNetUE{true, std::min(p[k].x, p[k - 1].x), p[k].y}
                                : WlRecoverNetUE{false, p[k].x, std::min(p[k].y, p[k - 1].y)};
    add(u, +1);
    next.push_back(u);
  }
  ue = std::move(next);
  ++improved;
}

// wlRecoverNetPart6Case: the body of a loop of wlRecoverNetPart6.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> bool wlRecoverNetPart6Case(T0 &g, T1 &usage, T2 &ws, T3 &ue, T4 &amount, T5 &add, T6 &key, T7 &ends, T8 &pins, T9 &tried, T10 &improved) {
  std::map<long long, std::vector<int>> adj;
  wlRecoverNetPart6CasePart1(ue, key, ends, adj);
  auto isKey = [&](long long t) { return pins.count(t) || adj[t].size() != 2; };
  std::vector<char> used(ue.size(), 0);
  std::vector<int> piece;
  long long endA = 0, endB = 0;
  wlRecoverNetPart6CasePart2(ue, key, ends, tried, adj, isKey, used, piece, endA, endB);
  if (piece.empty()) {
    return true;
  }
  wlRecoverNetPart6CasePart3(tried, endA, endB);
  std::map<long long, int> orient; // tile -> bit 1 = has H piece edge, bit 2 = has V
  wlRecoverNetPart6CasePart4(ue, key, ends, piece, orient);
  int corners = 0;
  wlRecoverNetPart6CasePart5(endA, endB, orient, corners);
  double oldCost = static_cast<double>(piece.size()) + ws.bend * corners;
  std::vector<char> inPiece(ue.size(), 0);
  wlRecoverNetPart6CasePart6(piece, inPiece);
  std::map<long long, long long> uf;
  std::function<long long(long long)> find = [&](long long a) {
    auto it = uf.find(a);
    if (it == uf.end() || it->second == a) {
      return a;
    }
    return it->second = find(it->second);
  };
  wlRecoverNetPart6CasePart7(ue, key, ends, inPiece, uf, find);
  long long rootA = find(endA), rootB = find(endB);
  if (rootA == rootB) {
    return false;
  }
  std::vector<Point> src, snk;
  std::set<long long> seenT;
  int bx0 = g.nx, by0 = g.ny, bx1 = -1, by1 = -1;
  auto addTile = [&](long long t) { return wlRecoverNetPart6CaseLambdaAddTile(find, rootA, rootB, src, snk, seenT, bx0, by0, bx1, by1, t); };
  wlRecoverNetPart6CasePart8(ue, add, key, ends, piece, endA, endB, inPiece, addTile);
  auto usable = [&](bool hz, int x, int y) {
    size_t i = hz ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
    return hz ? usage.h[i] + amount <= usage.capH[i] : usage.v[i] + amount <= usage.capV[i];
  };
  double newCost = 0;
  std::vector<Point> p = bendAwareSearch(std::max(0, bx0 - ws.margin), std::max(0, by0 - ws.margin),
                                         std::min(g.nx - 1, bx1 + ws.margin), std::min(g.ny - 1, by1 + ws.margin),
                                         src, snk, ws.bend, usable, newCost);
  if (p.empty() || newCost >= oldCost - 1e-9) {
    for (int e : piece) {
      add(ue[e], +1);
    }
    return false;
  }
  std::vector<WlRecoverNetUE> next;
  wlRecoverNetPart6CasePart9(ue, add, improved, inPiece, p, next);
  return false;
}

// wlRecoverNet, part 6: Old cost: length + bend per interior corner.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void wlRecoverNetPart6(T0 &g, T1 &usage, T2 &ws, T3 &ue, T4 &amount, T5 &add, T6 &key, T7 &ends, T8 &pins, T9 &tried, T10 &improved) {
  for (int guard = 0; guard < 100000; ++guard) {
    if (wlRecoverNetPart6Case(g, usage, ws, ue, amount, add, key, ends, pins, tried, improved)) {
      break;
    }
  }
}

// wlRecoverNet, part 7: the next statements of the test
template <class T0, class T1, class T2> void wlRecoverNetPart7(T0 &rn, T1 &ue, T2 &amount) {
  rn.segs.clear();
  rn.charges.clear();
  for (const WlRecoverNetUE &u : ue) {
    rn.charges.push_back({u.h, u.h ? u.y : u.x, u.h ? u.x : u.y, (u.h ? u.x : u.y) + 1, 0, amount});
    rn.segs.push_back(u.h ? Seg{u.x, u.y, 0, u.x + 1, u.y, 0} : Seg{u.x, u.y, 0, u.x, u.y + 1, 0});
  }
}

int wlRecoverNet(const RoutingGrid &g, Usage &usage, RoutedNet &rn, const WlSettings &ws) {
  std::vector<Point> pinTiles;
  wlRecoverNetPart1(rn, pinTiles);
  NetTree legs, tree;
  if (!buildNetTree(rn.segs, legs, true, &pinTiles) || legs.edges.empty()) {
    return 0;
  }
  wlRecoverNetPart2(legs, tree);
  std::vector<WlRecoverNetUE> ue;
  wlRecoverNetPart3(tree, ue);
  const int amount = rn.net->minWidth + g.minSpacing[0];
  auto idx = [&](const WlRecoverNetUE &u) { return u.h ? g.hIndex(u.x, u.y, 0) : g.vIndex(u.x, u.y, 0); };
  auto add = [&](const WlRecoverNetUE &u, int sign) {
    if (u.h) {
      usage.h[idx(u)] += sign * amount;
    } else {
      usage.v[idx(u)] += sign * amount;
    }
  };
  wlRecoverNetPart4(g, usage, rn, ue, add);
  auto key = [](int x, int y) { return (static_cast<long long>(x) << 32) | static_cast<unsigned>(y); };
  auto ends = [](const WlRecoverNetUE &u) {
    return std::make_pair(Point{u.x, u.y}, u.h ? Point{u.x + 1, u.y} : Point{u.x, u.y + 1});
  };
  std::set<long long> pins;
  wlRecoverNetPart5(pinTiles, key, pins);
  std::set<std::pair<long long, long long>> tried;
  int improved = 0;
  wlRecoverNetPart6(g, usage, ws, ue, amount, add, key, ends, pins, tried, improved);
  wlRecoverNetPart7(rn, ue, amount);
  return improved;
}

WlReport wlRecover2D(const Design &d, std::vector<RoutedNet> &nets, const WlSettings &ws, bool trace) {
  const RoutingGrid &g = d.grid;
  WlReport rep;
  Usage usage = usageFromCharges(g, nets);
  rep.wireBefore = total2DWire(nets);
  long long overflowBefore = totalOverflow(g, usage);
  for (int pass = 0; pass < ws.passes; ++pass) {
    int improved = 0;
    for (RoutedNet &rn : nets) {
      if (!rn.giant && rn.net->pins.size() >= 2) {
        improved += wlRecoverNet(g, usage, rn, ws);
      }
    }
    rep.piecesImproved += improved;
    if (trace) {
      std::cerr << "wl recovery pass " << pass << ": " << improved << " pieces improved, 2D wire "
                << total2DWire(nets) << ", 2D overflow " << totalOverflow(g, usage) << "\n";
    }
    if (improved == 0) {
      break;
    }
  }
  rep.wireAfter = total2DWire(nets);
  if (totalOverflow(g, usage) > overflowBefore) {
    fail("pd7route: wirelength recovery raised 2D overflow -- the capacity guard is broken");
  }
  return rep;
}

// ---------------------------------------------------------------------------
// pd8route's own mechanism: overflow-safe whole-net tree rebuild.
//
// Piece recovery (pd7route) improves each piece but never changes a net's
// topology; on adaptec1 the negotiated trees still carry 63% more 2D
// corners and 13% more wire than NTHU-Route's (Part 69). Here each net is
// taken out and regrown from its pin tiles alone, Prim-style: starting at
// one pin, the bend-aware search repeatedly connects the cheapest remaining
// pin to anywhere on the tree built so far, over only tile edges with room
// for this net. The new tree replaces the old one only if its shape cost --
// tile edges + bend * corner tiles (tiles where the net has both a
// horizontal and a vertical edge) -- is strictly lower; otherwise the old
// tree is restored exactly. Every tile edge the new tree uses has room, so
// overflow cannot rise.
// ---------------------------------------------------------------------------

struct RebuildSettings {
  bool enabled = true; // PD8ROUTE_REBUILD
  int margin = 16;     // PD8ROUTE_REBUILD_MARGIN: tiles around the pins' bbox (adaptec1: 8 -> 5991122, 16 -> 5958029)
  int maxPins = 32;    // PD8ROUTE_REBUILD_MAX_PINS: larger nets are left alone (cost)
};

struct UnitEdge {
  bool h;
  int x, y; // h: (x,y)-(x+1,y); else (x,y)-(x,y+1)
  bool operator<(const UnitEdge &o) const { return std::tie(h, x, y) < std::tie(o.h, o.x, o.y); }
};

std::set<UnitEdge> unitEdgesOf(const std::vector<Seg> &segs) {
  std::set<UnitEdge> out;
  for (const Seg &s : segs) {
    if (s.l1 != s.l2) {
      continue;
    }
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        out.insert({true, x, s.y1});
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        out.insert({false, s.x1, y});
      }
    }
  }
  return out;
}

double shapeCost(const std::set<UnitEdge> &ue, double bend) {
  std::map<std::pair<int, int>, int> o;
  for (const UnitEdge &u : ue) {
    int b = u.h ? 1 : 2;
    o[{u.x, u.y}] |= b;
    o[u.h ? std::make_pair(u.x + 1, u.y) : std::make_pair(u.x, u.y + 1)] |= b;
  }
  int corners = 0;
  for (auto &[t, b] : o) {
    corners += b == 3;
  }
  return static_cast<double>(ue.size()) + bend * corners;
}

// Returns true if the net was replaced by a cheaper tree.
// rebuildNet, part 1: the next statements of the test
template <class T0, class T1, class T2> void rebuildNetPart1(T0 &rn, T1 &pins, T2 &seenPin) {
  for (const Pin &p : rn.net->pins) {
    if (seenPin.insert({p.x, p.y}).second) {
      pins.push_back({p.x, p.y});
    }
  }
}

// rebuildNet, part 2: the next statements of the test
template <class T0, class T1, class T2> void rebuildNetPart2(T0 &g, T1 &usage, T2 &rn) {
  for (const ChargeRecord &c : rn.charges) {
    undoCharge(g, usage, c);
  }
}

// rebuildNet, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void rebuildNetPart3(T0 &g, T1 &rs, T2 &pins, T3 &x0, T4 &x1, T5 &y0, T6 &y1) {
  for (const Point &p : pins) {
    x0 = std::min(x0, p.x);
    x1 = std::max(x1, p.x);
    y0 = std::min(y0, p.y);
    y1 = std::max(y1, p.y);
  }
  x0 = std::max(0, x0 - rs.margin);
  y0 = std::max(0, y0 - rs.margin);
  x1 = std::min(g.nx - 1, x1 + rs.margin);
  y1 = std::min(g.ny - 1, y1 + rs.margin);
}

// rebuildNet, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void rebuildNetPart4(T0 &bend, T1 &add, T2 &x0, T3 &x1, T4 &y0, T5 &y1, T6 &usable, T7 &fresh, T8 &treeTiles, T9 &remaining, T10 &ok) {
  while (!remaining.empty()) {
    std::vector<Point> src;
    for (auto &t : treeTiles) {
      src.push_back({t.first, t.second});
    }
    double c = 0;
    std::vector<Point> p = bendAwareSearch(x0, y0, x1, y1, src, remaining, bend, usable, c);
    if (p.empty()) {
      ok = false;
      break;
    }
    for (size_t k = 1; k < p.size(); ++k) {
      UnitEdge u = p[k].y == p[k - 1].y ? UnitEdge{true, std::min(p[k].x, p[k - 1].x), p[k].y}
                                        : UnitEdge{false, p[k].x, std::min(p[k].y, p[k - 1].y)};
      if (fresh.insert(u).second) {
        add(u, +1);
      }
    }
    for (const Point &q : p) {
      treeTiles.insert({q.x, q.y});
    }
    std::vector<Point> still;
    for (const Point &r : remaining) {
      if (!treeTiles.count({r.x, r.y})) {
        still.push_back(r);
      }
    }
    remaining = std::move(still);
  }
}

// rebuildNet, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void rebuildNetPart5(T0 &g, T1 &usage, T2 &rn, T3 &add, T4 &fresh) {
  for (const UnitEdge &u : fresh) {
    add(u, -1);
  }
  for (const ChargeRecord &c : rn.charges) {
    if (c.horizontal) {
      for (int x = c.a; x < c.b; ++x) {
        usage.h[g.hIndex(x, c.cross, c.layer)] += c.amount;
      }
    } else {
      for (int y = c.a; y < c.b; ++y) {
        usage.v[g.vIndex(c.cross, y, c.layer)] += c.amount;
      }
    }
  }
}

bool rebuildNet(const RoutingGrid &g, Usage &usage, RoutedNet &rn, double bend, const RebuildSettings &rs) {
  std::vector<Point> pins;
  std::set<std::pair<int, int>> seenPin;
  rebuildNetPart1(rn, pins, seenPin);
  if (pins.size() < 2 || static_cast<int>(pins.size()) > rs.maxPins) {
    return false;
  }
  std::set<UnitEdge> old = unitEdgesOf(rn.segs);
  if (old.empty()) {
    return false;
  }
  const int amount = rn.net->minWidth + g.minSpacing[0];
  auto add = [&](const UnitEdge &u, int sign) {
    if (u.h) {
      usage.h[g.hIndex(u.x, u.y, 0)] += sign * amount;
    } else {
      usage.v[g.vIndex(u.x, u.y, 0)] += sign * amount;
    }
  };
  rebuildNetPart2(g, usage, rn);
  int x0 = pins[0].x, x1 = x0, y0 = pins[0].y, y1 = y0;
  rebuildNetPart3(g, rs, pins, x0, x1, y0, y1);
  auto usable = [&](bool hz, int x, int y) {
    size_t i = hz ? g.hIndex(x, y, 0) : g.vIndex(x, y, 0);
    return hz ? usage.h[i] + amount <= usage.capH[i] : usage.v[i] + amount <= usage.capV[i];
  };
  std::set<UnitEdge> fresh;
  std::set<std::pair<int, int>> treeTiles = {{pins[0].x, pins[0].y}};
  std::vector<Point> remaining(pins.begin() + 1, pins.end());
  bool ok = true;
  rebuildNetPart4(bend, add, x0, x1, y0, y1, usable, fresh, treeTiles, remaining, ok);
  if (ok && shapeCost(fresh, bend) < shapeCost(old, bend) - 1e-9) {
    rn.segs.clear();
    rn.charges.clear();
    for (const UnitEdge &u : fresh) {
      rn.charges.push_back({u.h, u.h ? u.y : u.x, u.h ? u.x : u.y, (u.h ? u.x : u.y) + 1, 0, amount});
      rn.segs.push_back(u.h ? Seg{u.x, u.y, 0, u.x + 1, u.y, 0} : Seg{u.x, u.y, 0, u.x, u.y + 1, 0});
    }
    return true;
  }
  rebuildNetPart5(g, usage, rn, add, fresh);
  return false;
}

struct RebuildReport {
  long long wireBefore = 0, wireAfter = 0;
  int rebuilt = 0;
};

RebuildReport rebuild2D(const Design &d, std::vector<RoutedNet> &nets, double bend, const RebuildSettings &rs,
                        bool trace) {
  const RoutingGrid &g = d.grid;
  RebuildReport rep;
  Usage usage = usageFromCharges(g, nets);
  long long overflowBefore = totalOverflow(g, usage);
  rep.wireBefore = total2DWire(nets);
  for (RoutedNet &rn : nets) {
    if (!rn.giant && rebuildNet(g, usage, rn, bend, rs)) {
      ++rep.rebuilt;
    }
  }
  rep.wireAfter = total2DWire(nets);
  if (trace) {
    std::cerr << "tree rebuild: " << rep.rebuilt << " nets rebuilt, 2D wire " << rep.wireBefore << " -> "
              << rep.wireAfter << ", 2D overflow " << totalOverflow(g, usage) << "\n";
  }
  if (totalOverflow(g, usage) > overflowBefore) {
    fail("pd8route: tree rebuild raised 2D overflow -- the capacity guard is broken");
  }
  return rep;
}

// NTHU's layer-assignment net order (Layerassignment.cpp, find_group /
// comp_temp_net_order): nets with the most pins per 2D tile edge used go
// first; ties go to the net with fewer pins. `tileEdges[i]` is net i's 2D
// wirelength in tile edges; a net with none is placed first (nothing to
// assign, no contention). Stable, so equal keys keep input order.
std::vector<size_t> laNetOrder(const std::vector<size_t> &pins, const std::vector<long long> &tileEdges) {
  std::vector<size_t> order(pins.size());
  for (size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  auto avg = [&](size_t i) {
    return tileEdges[i] <= 0 ? std::numeric_limits<double>::infinity()
                             : static_cast<double>(pins[i]) / static_cast<double>(tileEdges[i]);
  };
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
    double fa = avg(a), fb = avg(b);
    if (fa != fb) {
      return fa > fb;
    }
    return pins[a] < pins[b];
  });
  return order;
}

// pd39route (Part 279): PD39ROUTE_LA_FIRST=<file> -- the nets listed go first in layer assignment's order (round 0
// and the 3D passes share it), in the file's own order; every other net follows in NTHU's order. One net index (the
// .net's order) per line; '#' lines are comments. Empty: off, byte-identical.
std::vector<int32_t> gLaFirstRank; // per net id: its line's rank, or -1; empty: off
bool loadLaFirst(const std::string &path, size_t nNets, std::vector<int32_t> &rank, size_t &listed, std::string &err) {
  std::ifstream in(path);
  if (!in) {
    err = "cannot open " + path;
    return false;
  }
  rank.assign(nNets, -1);
  listed = 0;
  std::string line;
  size_t lineNo = 0;
  while (std::getline(in, line)) {
    ++lineNo;
    if (line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ls(line);
    long long idx = -1;
    std::string rest;
    if (!(ls >> idx) || (ls >> rest) || idx < 0 || static_cast<size_t>(idx) >= nNets ||
        rank[static_cast<size_t>(idx)] >= 0) {
      err = path + ":" + std::to_string(lineNo) + ": expected one net index 0.." +
            std::to_string(static_cast<long long>(nNets) - 1) + ", each net once, got '" + line + "'";
      return false;
    }
    rank[static_cast<size_t>(idx)] = static_cast<int32_t>(listed++);
  }
  return true;
}
// `order` holds positions, ids[position] the net's id. Listed nets move to the front by rank, the rest keep their
// order. Returns how many moved to the front.
size_t laApplyFirst(std::vector<size_t> &order, const std::vector<long long> &ids, const std::vector<int32_t> &rank) {
  auto rankOf = [&](size_t i) {
    const long long id = ids[i];
    const int32_t r = id >= 0 && static_cast<size_t>(id) < rank.size() ? rank[static_cast<size_t>(id)] : -1;
    return r < 0 ? std::numeric_limits<int32_t>::max() : r;
  };
  std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return rankOf(a) < rankOf(b); });
  size_t n = 0;
  while (n < order.size() && rankOf(order[n]) != std::numeric_limits<int32_t>::max()) {
    ++n;
  }
  return n;
}

// pd35route: the joint 3D pattern reroute (PD35ROUTE_PATTERN3D=k passes;
// ISPD 2024 score path only; see the file header). Per net: the route's
// 2D wires form a tree (cycle edges dropped, non-pin leaves pruned); its
// key nodes are pin GCells and branch/leaf GCells; a piece is the chain
// between two key nodes. Each piece may keep its shape or take either L
// (one straight run if its ends are aligned); its runs and every node's
// via stack choose layers in one tree DP, everything priced at the exact
// marginal score with the net ripped up: unitLength x pitch + w (loss(d+a)
// - loss(d)) per wire GCell, unitVia per via, and the via-demand marginal
// of every stack layer no wire at that GCell covers. The new route is kept
// only if score (over every GCell either version touches) + wirelength +
// vias is lower -- the exact change in the total.
struct Pattern3DSettings {
  int passes = 0; // PD35ROUTE_PATTERN3D
  bool trace = false;
  // The ISPD 2008 cost (set on the .gr path): a wire GCell costs 1, plus
  // kLaOverflowPenalty per unit it pushes over capacity; a via 1 per layer
  // crossed; no via demand. A reroute is kept only if kLaOverflowPenalty x
  // (overflow over the touched edges) + tiles + vias falls -- overflow
  // first, then the scored wirelength, as the 2008 ranking orders them.
  bool mode2008 = false;
};
Pattern3DSettings gPattern3D;

struct Pattern3DStats {
  long long nets = 0, accepted = 0;
  double gain = 0;
  long long skipped = 0; // pd38route: PD38ROUTE_P3D_SKIP (counted in nets too)
};

// pd38route: PD38ROUTE_P3D_SKIP=1. A net is reexamined only if something in
// its box changed since it was last examined. Its choice depends only on
// the usage inside its box (plus one GCell, already in netBoxOf) and on its
// own route, so with neither changed it would keep its route again. Each
// coarse cell holds the stamp of the last net accepted with that cell in its
// box (2 * sequence + 1; an examination is 2 * sequence), so a net is
// reexamined when one of its cells carries a stamp above its last
// examination, its own acceptance included. Nets sharing a cell are ordered
// by the dependency graph, so the stamps a net reads do not depend on the
// thread count.
struct Pattern3DMemo {
  int pass = 0;
  std::vector<int64_t> cellStamp, lastExam;
  CommutingDagPlan plan; // PD38ROUTE_P3D_REUSE: the first pass's graph
};
bool gP3dSkip = false;
bool gP3dReuse = false; // PD38ROUTE_P3D_REUSE
long long gP3dSkippedTotal = 0; // self-test
bool gP3dSkipTestAll = false;    // self-test control: skip every net after the first pass (wrong on purpose)

namespace p3d {

struct Alt {
  std::vector<Point> corners; // u, bends..., v
};

inline long long key2(int x, int y) { return (static_cast<long long>(y) << 32) | static_cast<unsigned>(x); }

inline bool mode2008() { return gPattern3D.mode2008; }
inline double viaUnit() { return mode2008() ? 1.0 : gScore.unitVia; }

double wlEdge(bool h, int x, int y) {
  if (mode2008()) {
    return 1.0;
  }
  return gScore.unitLength * static_cast<double>(h ? gScore.xPitch[x] : gScore.yPitch[y]);
}

// The 2008 marginal: kLaOverflowPenalty per unit newly over capacity.
inline double overflowMarginal(long long cur, int amount, long long cap) {
  return kLaOverflowPenalty * static_cast<double>(std::max(0LL, cur + amount - cap) - std::max(0LL, cur - cap));
}

// Wire cost of a straight run a->b on layer l (one more net, of `width`,
// on each GCell).
double runCost(const RoutingGrid &g, const RealUsage &ru, Point a, Point b, int l, int width) {
  const int amount = width + g.minSpacing[l];
  double c = 0;
  if (a.y == b.y) {
    for (int x = std::min(a.x, b.x); x < std::max(a.x, b.x); ++x) {
      size_t idx = g.hIndex(x, a.y, l);
      c += wlEdge(true, x, a.y) + (mode2008() ? overflowMarginal(ru.h[idx], amount, g.hcap[idx])
                                              : scoreMarginal(g, true, idx, ru.h[idx], amount));
      if (tLayerBias && !mode2008()) { // Part 133
        c += layerBiasAt(l, ru.h[idx] + amount, gScore.capOf(true, idx)) * wlEdge(true, x, a.y);
      }
    }
  } else {
    for (int y = std::min(a.y, b.y); y < std::max(a.y, b.y); ++y) {
      size_t idx = g.vIndex(a.x, y, l);
      c += wlEdge(false, a.x, y) + (mode2008() ? overflowMarginal(ru.v[idx], amount, g.vcap[idx])
                                               : scoreMarginal(g, false, idx, ru.v[idx], amount));
      if (tLayerBias && !mode2008()) { // Part 133
        c += layerBiasAt(l, ru.v[idx] + amount, gScore.capOf(false, idx)) * wlEdge(false, a.x, y);
      }
    }
  }
  return c;
}

// The 2008 comparison term: kLaOverflowPenalty x overflow over every edge
// either charge touches, at the current usage.
double localOverflow2008(const RoutingGrid &g, const RealUsage &ru, const NetCharge &a, const NetCharge &b) {
  std::unordered_set<size_t> hs, vs;
  for (const NetCharge *c : {&a, &b}) {
    for (const ChargeEntry &e : c->ruH) {
      hs.insert(e.idx);
    }
    for (const ChargeEntry &e : c->ruV) {
      vs.insert(e.idx);
    }
  }
  long long over = 0;
  for (size_t idx : hs) {
    over += std::max(0LL, static_cast<long long>(ru.h[idx]) - g.hcap[idx]);
  }
  for (size_t idx : vs) {
    over += std::max(0LL, static_cast<long long>(ru.v[idx]) - g.vcap[idx]);
  }
  return kLaOverflowPenalty * static_cast<double>(over);
}

// Via-demand marginal of a via through layer z at (x, y).
double viaDemandCost(const RoutingGrid &g, const RealUsage &ru, int x, int y, int z) {
  if (mode2008()) {
    return 0.0;
  }
  double c = 0;
  forViaDemandEdges(g, x, y, z, [&](bool h, size_t idx, int amount) {
    c += scoreMarginal(g, h, idx, h ? ru.h[idx] : ru.v[idx], amount);
  });
  return c;
}

} using namespace p3d; // namespace p3d; the file-scope using: pattern3DNet's generated parts (Part 286)

// Part 264 (trace only): PD39ROUTE_P3D_DUMP=prefix,every writes every `every`-th pattern3DNet call that reaches its
// dynamic program as a binary instance (prefix.<n>.bin): the key nodes, pieces and alternative shapes, every run's
// wire cost per layer and every corner's and key node's via-demand costs as this call priced them, the program's
// result (the root's cost, each piece's best cost per first layer and the choice behind it), and the call's time in
// three parts (tree build, dynamic program with its pricing, the rest) -- so a GPU version can be timed offline on
// real problems (gr/gpu/p3d_metal_bench.mm). Never read by routing.
struct P3dDump {
  std::string prefix;
  long long every = 0;
  std::atomic<long long> seen{0}, written{0};
};
P3dDump gP3dDump;

// Reroutes one net; returns true (and the new charge) if the score fell.
using DumpClock = std::chrono::steady_clock; // Part 264 (trace only)

struct Pattern3DNetScratch {
  std::vector<std::tuple<int, int, int>> unit;
  std::vector<long long> nodeKey;
  std::vector<int> la, lb;                 // links, in link order
  std::vector<int> adjStart, adjFill, adj; // CSR, neighbours in link order
  std::vector<int> parent, bfs, kidStart, kidFill, kid, nkids, keyIdx, keyNode, pinLo, pinHi;
  std::vector<char> dead;
  std::vector<long long> keys;
  std::vector<int> pieceBegin, pieceEnd;     // per key: its child pieces
  std::vector<int> pieceParent, pieceChild;  // per piece: key indices
  std::vector<int> altBegin;                 // per piece: first alt (size pieces + 1)
  std::vector<int> cornerBegin;              // per alt: first corner (size alts + 1)
  std::vector<Point> corners, path, cur;
  std::vector<int> parentPiece;
  std::vector<double> G, nodeCost, keyVd, cornerVd, rc, curD, nxtD, altH;
  std::vector<int> gAlt, gLast, nodeLo, nodeHi, childOff, childLayer, ch, bestCh, from, layOff, altLay;
  std::vector<char> keyVdReady;
  std::vector<std::pair<int, int>> todo;
};

struct Pattern3DNetP3dDumpWriter {
  std::function<void()> f;
  ~Pattern3DNetP3dDumpWriter() {
    if (f) {
      guardedFlush(f, "a 3D pattern dump file");
    }
  }
};

// pattern3DNet, part 1: the next statements of the test
template <class T0, class T1> void pattern3DNetPart1(T0 &rn, T1 &sc) {
  using namespace p3d;
  sc.unit.clear();
  for (const Seg &s : rn.segs) {
    if (s.l1 != s.l2) {
      continue;
    }
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        sc.unit.emplace_back(1, x, s.y1);
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        sc.unit.emplace_back(0, s.x1, y);
      }
    }
  }
  std::sort(sc.unit.begin(), sc.unit.end());
  sc.unit.erase(std::unique(sc.unit.begin(), sc.unit.end()), sc.unit.end());
}

// pattern3DNet, part 2: the next statements of the test
template <class T0> void pattern3DNetPart2(T0 &sc) {
  using namespace p3d;
  sc.nodeKey.clear();
  for (const auto &e : sc.unit) {
    int x = std::get<1>(e), y = std::get<2>(e);
    sc.nodeKey.push_back(key2(x, y));
    sc.nodeKey.push_back(std::get<0>(e) ? key2(x + 1, y) : key2(x, y + 1));
  }
  std::sort(sc.nodeKey.begin(), sc.nodeKey.end());
  sc.nodeKey.erase(std::unique(sc.nodeKey.begin(), sc.nodeKey.end()), sc.nodeKey.end());
}

// pattern3DNet, part 3: pin layer ranges per node; a pin off the wire tree: leave this net alone
template <class T0, class T1, class T2> void pattern3DNetPart3(T0 &sc, T1 &N, T2 &nodeOf) {
  using namespace p3d;
  sc.la.clear();
  sc.lb.clear();
  for (const auto &e : sc.unit) {
    int x = std::get<1>(e), y = std::get<2>(e);
    sc.la.push_back(nodeOf(key2(x, y)));
    sc.lb.push_back(nodeOf(std::get<0>(e) ? key2(x + 1, y) : key2(x, y + 1)));
  }
  sc.adjStart.assign(N + 1, 0);
  for (size_t i = 0; i < sc.la.size(); ++i) {
    ++sc.adjStart[sc.la[i] + 1];
    ++sc.adjStart[sc.lb[i] + 1];
  }
  for (int v = 0; v < N; ++v) {
    sc.adjStart[v + 1] += sc.adjStart[v];
  }
  sc.adjFill.assign(sc.adjStart.begin(), sc.adjStart.end() - 1);
  sc.adj.resize(sc.adjStart[N]);
  for (size_t i = 0; i < sc.la.size(); ++i) { // link(a, b): adj[a] gets b, then adj[b] gets a
    sc.adj[sc.adjFill[sc.la[i]]++] = sc.lb[i];
    sc.adj[sc.adjFill[sc.lb[i]]++] = sc.la[i];
  }
  // pin layer ranges per node; a pin off the wire tree: leave this net alone
  sc.pinLo.assign(N, -1);
  sc.pinHi.assign(N, -1);
}

// pattern3DNet, part 4: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart4(T0 &sc, T1 &N, T2 &root) {
  using namespace p3d;
  sc.parent.assign(N, -1);
  sc.bfs.assign(1, root);
  sc.parent[root] = root;
  for (size_t i = 0; i < sc.bfs.size(); ++i) {
    for (int a = sc.adjStart[sc.bfs[i]]; a < sc.adjStart[sc.bfs[i] + 1]; ++a) {
      int nb = sc.adj[a];
      if (sc.parent[nb] < 0) {
        sc.parent[nb] = sc.bfs[i];
        sc.bfs.push_back(nb);
      }
    }
  }
}

// pattern3DNet, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart5(T0 &sc, T1 &N, T2 &isPin, T3 &root) {
  using namespace p3d;
  sc.kidStart.assign(N + 1, 0);
  for (int v : sc.bfs) {
    if (v != root) {
      ++sc.kidStart[sc.parent[v] + 1];
    }
  }
  for (int v = 0; v < N; ++v) {
    sc.kidStart[v + 1] += sc.kidStart[v];
  }
  sc.kidFill.assign(sc.kidStart.begin(), sc.kidStart.end() - 1);
  sc.kid.resize(sc.kidStart[N]);
  for (int v : sc.bfs) {
    if (v != root) {
      sc.kid[sc.kidFill[sc.parent[v]]++] = v;
    }
  }
  sc.nkids.assign(N, 0);
  for (int v : sc.bfs) {
    sc.nkids[v] = sc.kidStart[v + 1] - sc.kidStart[v];
  }
  sc.dead.assign(N, 0);
  for (auto it = sc.bfs.rbegin(); it != sc.bfs.rend(); ++it) {
    int v = *it;
    if (v != root && sc.nkids[v] == 0 && !isPin(v)) {
      sc.dead[v] = 1;
      --sc.nkids[sc.parent[v]];
    }
  }
}

// pattern3DNet, part 6: the next statements of the test
template <class T0, class T1> void pattern3DNetPart6(T0 &sc, T1 &root) {
  using namespace p3d;
  sc.keys.assign(1, sc.nodeKey[root]);
}

// pattern3DNet, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart7(T0 &sc, T1 &N, T2 &root, T3 &keyNode) {
  using namespace p3d;
  keyNode.assign(1, root);
  sc.keyIdx.assign(N, -1);
  sc.keyIdx[root] = 0;
  sc.pieceBegin.clear();
  sc.pieceEnd.clear();
  sc.pieceParent.clear();
  sc.pieceChild.clear();
}

// pattern3DNet, part 8: the next statements of the test
template <class T0, class T1> void pattern3DNetPart8(T0 &sc, T1 &pieceLen) {
  using namespace p3d;
  pieceLen.clear();
  sc.altBegin.assign(1, 0);
  sc.cornerBegin.assign(1, 0);
  sc.corners.clear();
}

// pattern3DNet, part 9: current shape: corners of the path
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void pattern3DNetPart9(T0 &sc, T1 &xOf, T2 &yOf, T3 &isKey, T4 &keyNode, T5 &pieceLen, T6 &pushAlt) {
  using namespace p3d;
  for (size_t ki = 0; ki < sc.keys.size(); ++ki) {
    sc.pieceBegin.push_back(static_cast<int>(sc.pieceParent.size()));
    int u = keyNode[ki];
    for (int a = sc.kidStart[u]; a < sc.kidStart[u + 1]; ++a) {
      int c = sc.kid[a];
      if (sc.dead[c]) {
        continue;
      }
      sc.path.assign(1, Point{xOf(sc.nodeKey[u]), yOf(sc.nodeKey[u])});
      int w = c;
      while (true) {
        sc.path.push_back({xOf(sc.nodeKey[w]), yOf(sc.nodeKey[w])});
        if (isKey(w)) {
          break;
        }
        int nxt = -1;
        for (int b = sc.kidStart[w]; b < sc.kidStart[w + 1]; ++b) {
          if (!sc.dead[sc.kid[b]]) {
            nxt = sc.kid[b];
          }
        }
        w = nxt;
      }
      int vi;
      if (sc.keyIdx[w] < 0) {
        vi = static_cast<int>(sc.keys.size());
        sc.keyIdx[w] = vi;
        sc.keys.push_back(sc.nodeKey[w]);
        keyNode.push_back(w);
      } else {
        vi = sc.keyIdx[w];
      }
      sc.pieceParent.push_back(static_cast<int>(ki));
      sc.pieceChild.push_back(vi);
      pieceLen.push_back(static_cast<int>(sc.path.size()) - 1);
      // current shape: corners of the path
      sc.cur.assign(1, sc.path.front());
      for (size_t i = 1; i + 1 < sc.path.size(); ++i) {
        bool hPrev = sc.path[i].y == sc.path[i - 1].y, hNext = sc.path[i + 1].y == sc.path[i].y;
        if (hPrev != hNext) {
          sc.cur.push_back(sc.path[i]);
        }
      }
      sc.cur.push_back(sc.path.back());
      pushAlt(sc.cur.data(), sc.cur.size());
      Point pa = sc.path.front(), pb = sc.path.back();
      if ((pa.x == pb.x || pa.y == pb.y) && sc.cur.size() > 2) {
        Point st[2] = {pa, pb}; // aligned ends, a bent route: the straight run
        pushAlt(st, 2);
      } else if (pa.x != pb.x && pa.y != pb.y) {
        Point l1[3] = {pa, {pb.x, pa.y}, pb}; // horizontal first
        Point l2[3] = {pa, {pa.x, pb.y}, pb}; // vertical first
        for (const Point *al : {l1, l2}) {
          bool same = sc.cur.size() == 3;
          for (size_t i = 0; same && i < 3; ++i) {
            same = al[i].x == sc.cur[i].x && al[i].y == sc.cur[i].y;
          }
          if (!same) {
            pushAlt(al, 3);
          }
        }
      }
      sc.altBegin.push_back(static_cast<int>(sc.cornerBegin.size()) - 1);
    }
    sc.pieceEnd.push_back(static_cast<int>(sc.pieceParent.size()));
  }
}

// pattern3DNet, part 10: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart10(T0 &sc, T1 &P, T2 &K) {
  using namespace p3d;
  sc.parentPiece.assign(K, -1);
  for (size_t p = 0; p < P; ++p) {
    sc.parentPiece[sc.pieceChild[p]] = static_cast<int>(p);
  }
}

// pattern3DNet, part 11: the next statements of the test
template <class T0> void pattern3DNetPart11(T0 &keyRows) {
  using namespace p3d;
  keyRows.clear();
}

// pattern3DNet, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetPart12(T0 &rn, T1 &L, T2 &sc, T3 &nodeOf, T4 &pieceLen, T5 &K, T6 &keyRows, T7 &keyMax, T8 &tte) {
  using namespace p3d;
  if (tte && static_cast<size_t>(L) == gTimingTree.R.size()) {
    static thread_local std::vector<int> kOrder, kParent, kLen;
    static thread_local std::vector<double> kCap, kCrit;
    bool ok = true; // the key tree's root is pin 0's node, the driver
    kCap.assign(K, 0.0);
    kCrit.assign(K, 0.0);
    const std::vector<Pin> &pns = rn.net->pins;
    for (uint32_t q = tte->s0; ok && q < tte->s1; ++q) {
      const TimingTree::Sink &sk = gTimingTree.sinks[q];
      const int v = static_cast<size_t>(sk.pin) < pns.size()
                        ? nodeOf(key2(pns[static_cast<size_t>(sk.pin)].x, pns[static_cast<size_t>(sk.pin)].y))
                        : -1;
      const int ki = v < 0 ? -1 : sc.keyIdx[v];
      if (ki < 0) {
        ok = false;
        break;
      }
      kCap[static_cast<size_t>(ki)] += sk.cap;
      kCrit[static_cast<size_t>(ki)] += sk.crit;
    }
    if (ok) {
      kOrder.resize(K);
      kParent.assign(K, -1);
      kLen.assign(K, 0);
      for (int k = 0; k < K; ++k) {
        kOrder[k] = k; // keys are discovered parent first
        if (k > 0) {
          const int pp = sc.parentPiece[k];
          kParent[k] = sc.pieceParent[pp];
          kLen[k] = pieceLen[pp];
        }
      }
      gTimingTree.edgeRows(*tte, kOrder, kParent, kLen, kCap, kCrit, keyRows, keyMax);
      gTimingTree.used.fetch_add(1, std::memory_order_relaxed);
    } else {
      gTimingTree.fellBack.fetch_add(1, std::memory_order_relaxed);
    }
  }
}

// pattern3DNet, part 13: 2. Rip the net up, then the DP (children before parents: reverse key order).
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetPart13(T0 &ru, T1 &rvu, T2 &charge, T3 &L, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd) {
  using namespace p3d;
  if (p3dDumpThis) {
    const int na = static_cast<int>(sc.cornerBegin.size()) - 1;
    dumpOff.assign(na + 1, 0);
    for (int a = 0; a < na; ++a) {
      dumpOff[a + 1] = dumpOff[a] + (sc.cornerBegin[a + 1] - sc.cornerBegin[a] - 1) * L;
    }
    dumpRc.assign(dumpOff[na], 0.0);
    dumpVd.assign(dumpOff[na], 0.0);
  }
  // 2. Rip the net up, then the DP (children before parents: reverse key order).
  undoCharge(ru, rvu, charge);
}

// pattern3DNet, part 14: node resolution: node[k][ref] (ref = L means root/virtual), flat
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetPart14(T0 &L, T1 &kInf, T2 &sc, T3 &P, T4 &K, T5 &nAlts) {
  using namespace p3d;
  sc.altH.assign(static_cast<size_t>(nAlts) * L * L, kInf);
  sc.layOff.assign(nAlts + 1, 0);
  for (int a = 0; a < nAlts; ++a) {
    sc.layOff[a + 1] = sc.layOff[a] + (sc.cornerBegin[a + 1] - sc.cornerBegin[a] - 1) * L * L;
  }
  sc.altLay.assign(sc.layOff[nAlts], 0);
  sc.G.assign(P * L, kInf);
  sc.gAlt.assign(P * L, -1);
  sc.gLast.assign(P * L, -1);
  // node resolution: node[k][ref] (ref = L means root/virtual), flat
  sc.nodeCost.assign(static_cast<size_t>(K) * (L + 1), 0.0);
  sc.nodeLo.assign(static_cast<size_t>(K) * (L + 1), 0);
  sc.nodeHi.assign(static_cast<size_t>(K) * (L + 1), 0);
  sc.childOff.assign(K + 1, 0);
  for (int k = 0; k < K; ++k) {
    sc.childOff[k + 1] = sc.childOff[k] + (L + 1) * (sc.pieceEnd[k] - sc.pieceBegin[k]);
  }
  sc.childLayer.assign(sc.childOff[K], 0);
}

// pattern3DNet, part 15: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart15(T0 &L, T1 &sc, T2 &K) {
  using namespace p3d;
  sc.keyVd.assign(static_cast<size_t>(K) * L, 0.0);
  sc.keyVdReady.assign(K, 0);
}

// pattern3DNetLambdaPrepareNode: the body of the helper prepareNode of pattern3DNet.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> auto pattern3DNetLambdaPrepareNode(T0 &L, T1 &kInf, T2 &sc, T3 &xOf, T4 &yOf, T5 &viaDemandRow, T6 &rBase, T7 &runBest, T8 &rCov, T9 &rOk, T10 &rOrder, T11 &rChoice, T12 &runLayer, T13 &keyNonneg, int k) {
  using namespace p3d;
  long long kv = sc.keys[k];
  if (!sc.keyVdReady[k]) {
    viaDemandRow(xOf(kv), yOf(kv), &sc.keyVd[static_cast<size_t>(k) * L]);
    sc.keyVdReady[k] = 1;
  }
  const double *vd = &sc.keyVd[static_cast<size_t>(k) * L];
  keyNonneg = true;
  for (int z = 1; z < L; ++z) {
    keyNonneg = keyNonneg && vd[z] >= 0;
  }
  const int pb = sc.pieceBegin[k], nc = sc.pieceEnd[k] - pb;
  const size_t LL = static_cast<size_t>(L) * L;
  rBase.resize(LL);
  rCov.resize(LL);
  rOk.assign(LL, 0);
  rChoice.resize(LL * static_cast<size_t>(nc));
  runBest.resize(nc);
  runLayer.resize(nc);
  for (int lo = 0; lo < L; ++lo) {
    for (int j = 0; j < nc; ++j) {
      runBest[j] = kInf;
      runLayer[j] = -1;
    }
    for (int hi = lo; hi < L; ++hi) {
      const size_t rs = static_cast<size_t>(lo) * L + hi;
      for (int j = 0; j < nc; ++j) {
        const double gv = sc.G[static_cast<size_t>(pb + j) * L + hi];
        if (gv < runBest[j]) {
          runBest[j] = gv;
          runLayer[j] = hi;
        }
      }
      double c = viaUnit() * (hi - lo);
      uint64_t cov = 0;
      bool ok = true;
      for (int j = 0; j < nc; ++j) {
        if (runBest[j] >= kInf) {
          ok = false;
          break;
        }
        c += runBest[j];
        cov |= uint64_t(1) << runLayer[j];
        rChoice[rs * nc + j] = runLayer[j];
      }
      rBase[rs] = c;
      rCov[rs] = cov;
      rOk[rs] = ok;
    }
  }
  rOrder.clear();
  for (int rs = 0; rs < static_cast<int>(LL); ++rs) {
    if (rOk[rs]) {
      rOrder.push_back(rs);
    }
  }
  for (size_t a = 1; a < rOrder.size(); ++a) { // stable insertion sort by base
    const int v = rOrder[a];
    const double b = rBase[v];
    size_t j = a;
    for (; j > 0 && b < rBase[rOrder[j - 1]]; --j) {
      rOrder[j] = rOrder[j - 1];
    }
    rOrder[j] = v;
  }
}

// pattern3DNetLambdaResolveNode: the body of the helper resolveNode of pattern3DNet.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto pattern3DNetLambdaResolveNode(T0 &L, T1 &kInf, T2 &sc, T3 &isPin, T4 &keyNode, T5 &rBase, T6 &rCov, T7 &rOrder, T8 &rChoice, T9 &keyNonneg, int k, int ref) {
  using namespace p3d;
  const double *vd = &sc.keyVd[static_cast<size_t>(k) * L];
  int loMax = ref < L ? ref : L - 1, hiMin = ref < L ? ref : 0;
  int kn = keyNode[k];
  if (isPin(kn)) {
    loMax = std::min(loMax, sc.pinLo[kn]);
    hiMin = std::max(hiMin, sc.pinHi[kn]);
  }
  double bestCost = kInf;
  int bestRs = -1;
  const uint64_t refBit = ref < L ? uint64_t(1) << ref : 0;
  for (int rs : rOrder) {
    const int lo = rs / L, hi = rs % L;
    if (lo > loMax || hi < hiMin) {
      continue;
    }
    if (keyNonneg && rBase[rs] > bestCost) {
      break;
    }
    double c = rBase[rs];
    const uint64_t cov = rCov[rs] | refBit;
    for (int z = std::max(lo, 1); z < hi; ++z) {
      if (!(cov & (uint64_t(1) << z))) {
        c += vd[z];
      }
    }
    if (c < bestCost || (bestRs >= 0 && c == bestCost && rs < bestRs)) {
      bestCost = c;
      bestRs = rs;
    }
  }
  const int pb = sc.pieceBegin[k], nc = sc.pieceEnd[k] - pb;
  size_t slot = static_cast<size_t>(k) * (L + 1) + ref;
  sc.nodeCost[slot] = bestCost;
  sc.nodeLo[slot] = bestRs >= 0 ? bestRs / L : 0;
  sc.nodeHi[slot] = bestRs >= 0 ? bestRs % L : 0;
  // a never-improved resolution keeps an empty choice, as NodeSol did
  int *out = &sc.childLayer[sc.childOff[k] + ref * nc];
  for (int j = 0; j < nc; ++j) {
    out[j] = bestRs < 0 ? 0 : rChoice[static_cast<size_t>(bestRs) * nc + j];
  }
}

struct Pattern3DNetPart16CasePieceBias {
  const double *b = tLayerBias;
  double m = tLayerBiasMax;
  ~Pattern3DNetPart16CasePieceBias() {
    tLayerBias = b;
    tLayerBiasMax = m;
  }
};

// pattern3DNetPart16Case, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart16CasePart1(T0 &L, T1 &prepareNode, T2 &resolveNode, T3 &k) {
  using namespace p3d;
  prepareNode(k);
  if (k != 0) {
    for (int ref = 0; ref < L; ++ref) {
      resolveNode(k, ref);
    }
  } else {
    resolveNode(0, L);
  }
}

// pattern3DNetPart16Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart16CasePart2(T0 &L, T1 &keyRows, T2 &keyMax, T3 &k) {
  using namespace p3d;
  if (!keyRows.empty()) {
    tLayerBias = keyRows.data() + static_cast<size_t>(k) * static_cast<size_t>(L);
    tLayerBiasMax = keyMax[static_cast<size_t>(k)];
  }
}

// pattern3DNetPart16CasePart3Case, part 1: pd36route: each inner corner's via-demand row, once per alt.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void pattern3DNetPart16CasePart3CasePart1(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd, T9 &width, T10 &candidates, T11 &viaDemandRow, T12 &a, T13 &al, T14 &R) {
  using namespace p3d;
  sc.rc.assign(R * L, kInf);
  for (size_t r = 0; r < R; ++r) {
    bool hr = al[r].y == al[r + 1].y;
    for (int l : candidates(hr)) {
      sc.rc[r * L + l] = runCost(g, ru, al[r], al[r + 1], l, width);
    }
  }
  // pd36route: each inner corner's via-demand row, once per alt.
  sc.cornerVd.assign(R * L, 0.0);
  for (size_t r = 1; r < R; ++r) {
    viaDemandRow(al[r].x, al[r].y, &sc.cornerVd[r * L]);
  }
  if (p3dDumpThis) { // Part 264 (trace only)
    std::copy(sc.rc.begin(), sc.rc.end(), dumpRc.begin() + dumpOff[a]);
    std::copy(sc.cornerVd.begin(), sc.cornerVd.end(), dumpVd.begin() + dumpOff[a]);
  }
}

// pattern3DNetPart16CasePart3Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetPart16CasePart3CasePart2(T0 &L, T1 &kInf, T2 &sc, T3 &R, T4 &ah, T5 &alay) {
  using namespace p3d;
  for (int lf = 0; lf < L; ++lf) {
    if (sc.rc[lf] >= kInf) {
      continue;
    }
    sc.curD.assign(L, kInf);
    sc.from.assign(R * L, -1);
    sc.curD[lf] = sc.rc[lf];
    for (size_t r = 1; r < R; ++r) {
      sc.nxtD.assign(L, kInf);
      for (int la = 0; la < L; ++la) {
        if (sc.curD[la] >= kInf) {
          continue;
        }
        for (int lb = 0; lb < L; ++lb) {
          if (sc.rc[r * L + lb] >= kInf) {
            continue;
          }
          double c = sc.curD[la] + sc.rc[r * L + lb] + viaUnit() * std::abs(la - lb);
          for (int z = std::max(std::min(la, lb) + 1, 1); z < std::max(la, lb); ++z) {
            c += sc.cornerVd[r * L + z];
          }
          if (c < sc.nxtD[lb]) {
            sc.nxtD[lb] = c;
            sc.from[r * L + lb] = la;
          }
        }
      }
      sc.curD.swap(sc.nxtD);
    }
    for (int ll = 0; ll < L; ++ll) {
      if (sc.curD[ll] >= kInf) {
        continue;
      }
      ah[lf * L + ll] = sc.curD[ll];
      int *lay = &alay[static_cast<size_t>(lf * L + ll) * R];
      lay[R - 1] = ll;
      for (size_t r = R - 1; r > 0; --r) {
        lay[r - 1] = sc.from[r * L + lay[r]];
      }
    }
  }
}

// pattern3DNetPart16CasePart3Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void pattern3DNetPart16CasePart3CasePart3(T0 &L, T1 &kInf, T2 &sc, T3 &k, T4 &p, T5 &ah, T6 &ai) {
  using namespace p3d;
  for (int lf = 0; lf < L; ++lf) {
    for (int ll = 0; ll < L; ++ll) {
      double nk = sc.nodeCost[static_cast<size_t>(k) * (L + 1) + ll];
      if (ah[lf * L + ll] >= kInf || nk >= kInf) {
        continue;
      }
      double c = ah[lf * L + ll] + nk;
      if (c < sc.G[p * L + lf]) {
        sc.G[p * L + lf] = c;
        sc.gAlt[p * L + lf] = ai;
        sc.gLast[p * L + lf] = ll;
      }
    }
  }
}

// pattern3DNetPart16CasePart3Case: the body of a loop of pattern3DNetPart16CasePart3.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void pattern3DNetPart16CasePart3Case(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd, T9 &width, T10 &candidates, T11 &viaDemandRow, T12 &k, T13 &p, T14 &a) {
  using namespace p3d;
  const Point *al = &sc.corners[sc.cornerBegin[a]];
  const size_t R = static_cast<size_t>(sc.cornerBegin[a + 1] - sc.cornerBegin[a]) - 1;
  pattern3DNetPart16CasePart3CasePart1(g, ru, L, kInf, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, a, al, R);
  double *ah = &sc.altH[static_cast<size_t>(a) * L * L];
  int *alay = &sc.altLay[sc.layOff[a]];
  pattern3DNetPart16CasePart3CasePart2(L, kInf, sc, R, ah, alay);
  const int ai = a - sc.altBegin[p];
  pattern3DNetPart16CasePart3CasePart3(L, kInf, sc, k, p, ah, ai);
}

// pattern3DNetPart16Case, part 3: pd36route: each inner corner's via-demand row, once per alt.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13> void pattern3DNetPart16CasePart3(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd, T9 &width, T10 &candidates, T11 &viaDemandRow, T12 &k, T13 &p) {
  using namespace p3d;
  for (int a = sc.altBegin[p]; a < sc.altBegin[p + 1]; ++a) {
    pattern3DNetPart16CasePart3Case(g, ru, L, kInf, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, k, p, a);
  }
}

// pattern3DNetPart16Case: the body of a loop of pattern3DNetPart16.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> bool pattern3DNetPart16Case(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &keyRows, T6 &keyMax, T7 &p3dDumpThis, T8 &dumpOff, T9 &dumpRc, T10 &dumpVd, T11 &width, T12 &candidates, T13 &viaDemandRow, T14 &prepareNode, T15 &resolveNode, T16 &k) {
  using namespace p3d;
  Pattern3DNetPart16CasePieceBias pieceBias; // Part 227: its runs priced with the piece's own row (restored after the piece)
  pattern3DNetPart16CasePart1(L, prepareNode, resolveNode, k);
  if (k == 0) {
    return true;
  }
  const size_t p = static_cast<size_t>(sc.parentPiece[k]);
  pattern3DNetPart16CasePart2(L, keyRows, keyMax, k);
  pattern3DNetPart16CasePart3(g, ru, L, kInf, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, k, p);
  return false;
}

// pattern3DNet, part 16: the piece ending at k: compute G
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> void pattern3DNetPart16(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &K, T6 &keyRows, T7 &keyMax, T8 &p3dDumpThis, T9 &dumpOff, T10 &dumpRc, T11 &dumpVd, T12 &width, T13 &candidates, T14 &viaDemandRow, T15 &prepareNode, T16 &resolveNode) {
  using namespace p3d;
  for (int k = K - 1; k >= 0; --k) {
    if (pattern3DNetPart16Case(g, ru, L, kInf, sc, keyRows, keyMax, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, prepareNode, resolveNode, k)) {
      break;
    }
  }
}

// pattern3DNet, part 17: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15> void pattern3DNetPart17(T0 &dumpT0, T1 &L, T2 &kInf, T3 &sc, T4 &isPin, T5 &xOf, T6 &yOf, T7 &keyNode, T8 &P, T9 &K, T10 &p3dDumpThis, T11 &dumpT1, T12 &dumpRc, T13 &dumpVd, T14 &dumpT2, T15 &p3dDumpWriter) {
  using namespace p3d;
  if (p3dDumpThis) {
    p3dDumpWriter.f = [&]() {
      const DumpClock::time_point t3 = DumpClock::now();
      auto ns = [](DumpClock::duration d) {
        return static_cast<long long>(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
      };
      const long long k = gP3dDump.written.fetch_add(1, std::memory_order_relaxed);
      std::ofstream f(gP3dDump.prefix + "." + std::to_string(k) + ".bin", std::ios::binary);
      auto i32 = [&](int32_t v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
      auto f64 = [&](double v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
      auto i64 = [&](long long v) { f.write(reinterpret_cast<const char *>(&v), sizeof v); };
      const int na = static_cast<int>(sc.cornerBegin.size()) - 1;
      i32(0x31443350); // "P3D1"
      i32(L);
      i32(K);
      i32(static_cast<int32_t>(P));
      i32(na);
      i32(mode2008() ? 1 : 0);
      f64(viaUnit());
      f64(kInf);
      for (int k2 = 0; k2 < K; ++k2) {
        const int kn = keyNode[k2];
        i32(xOf(sc.keys[k2]));
        i32(yOf(sc.keys[k2]));
        i32(isPin(kn) ? sc.pinLo[kn] : -1);
        i32(isPin(kn) ? sc.pinHi[kn] : -1);
        i32(sc.pieceBegin[k2]);
        i32(sc.pieceEnd[k2]);
      }
      for (size_t p = 0; p < P; ++p) {
        i32(sc.pieceChild[p]);
        i32(sc.altBegin[p]);
      }
      i32(sc.altBegin[P]);
      for (int a = 0; a <= na; ++a) {
        i32(sc.cornerBegin[a]);
      }
      for (int c = 0; c < sc.cornerBegin[na]; ++c) {
        i32(sc.corners[c].x);
        i32(sc.corners[c].y);
      }
      for (double v : dumpRc) {
        f64(v);
      }
      for (double v : dumpVd) {
        f64(v);
      }
      for (int k2 = 0; k2 < K; ++k2) {
        for (int z = 0; z < L; ++z) {
          f64(sc.keyVd[static_cast<size_t>(k2) * L + z]);
        }
      }
      f64(sc.nodeCost[static_cast<size_t>(L)]);
      for (size_t q = 0; q < P * L; ++q) {
        f64(sc.G[q]);
      }
      for (size_t q = 0; q < P * L; ++q) {
        i32(sc.gAlt[q]);
      }
      for (size_t q = 0; q < P * L; ++q) {
        i32(sc.gLast[q]);
      }
      i64(ns(dumpT1 - dumpT0));
      i64(ns(dumpT2 - dumpT1));
      i64(ns(t3 - dumpT2));
    };
  }
}

// pattern3DNet, part 18: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetPart18(T0 &L, T1 &sc, T2 &xOf, T3 &yOf, T4 &segs, T5 &emitStack) {
  using namespace p3d;
  sc.todo.assign(1, {0, L}); // (key, ref)
  while (!sc.todo.empty()) {
    auto [k, ref] = sc.todo.back();
    sc.todo.pop_back();
    size_t slot = static_cast<size_t>(k) * (L + 1) + ref;
    emitStack(xOf(sc.keys[k]), yOf(sc.keys[k]), sc.nodeLo[slot], sc.nodeHi[slot]);
    const int pb = sc.pieceBegin[k], nc = sc.pieceEnd[k] - pb;
    const int *chosen = &sc.childLayer[sc.childOff[k] + ref * nc];
    for (int j = 0; j < nc; ++j) {
      int p = pb + j, lf = chosen[j];
      int ai = sc.gAlt[static_cast<size_t>(p) * L + lf], ll = sc.gLast[static_cast<size_t>(p) * L + lf];
      int a = sc.altBegin[p] + ai;
      const Point *al = &sc.corners[sc.cornerBegin[a]];
      const size_t R = static_cast<size_t>(sc.cornerBegin[a + 1] - sc.cornerBegin[a]) - 1;
      const int *lay = &sc.altLay[sc.layOff[a] + static_cast<size_t>(lf * L + ll) * R];
      for (size_t r = 0; r < R; ++r) {
        Point pa = al[r], pq = al[r + 1];
        segs.push_back({std::min(pa.x, pq.x), std::min(pa.y, pq.y), lay[r], std::max(pa.x, pq.x), std::max(pa.y, pq.y), lay[r]});
        if (r > 0 && lay[r - 1] != lay[r]) {
          emitStack(pa.x, pa.y, std::min(lay[r - 1], lay[r]), std::max(lay[r - 1], lay[r]));
        }
      }
      sc.todo.push_back({sc.pieceChild[p], ll});
    }
  }
}

// pattern3DNetLambdaChargeSegs: the body of the helper chargeSegs of pattern3DNet.
template <class T0, class T1, class T2, class T3> auto pattern3DNetLambdaChargeSegs(T0 &g, T1 &ru, T2 &rvu, T3 &rn, const std::vector<Seg> &ss, NetCharge &c) {
  using namespace p3d;
  for (const Seg &s : ss) {
    if (s.l1 == s.l2) {
      int am = rn.net->minWidth + g.minSpacing[s.l1];
      if (s.y1 == s.y2) {
        for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
          size_t idx = g.hIndex(x, s.y1, s.l1);
          ru.h[idx] += am;
          c.ruH.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(am)});
        }
      } else {
        for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
          size_t idx = g.vIndex(s.x1, y, s.l1);
          ru.v[idx] += am;
          c.ruV.push_back({static_cast<uint32_t>(idx), static_cast<int32_t>(am)});
        }
      }
    } else {
      for (int l = std::min(s.l1, s.l2); l < std::max(s.l1, s.l2); ++l) {
        size_t idx = viaIndex(g, s.x1, s.y1, l);
        rvu.usage[idx] += 1;
        c.rvuIdx.push_back(static_cast<uint32_t>(idx)); // < 2^32: RealViaUsage checks
      }
    }
  }
  chargeViaDemand(g, ru, ss, &c);
}

// pattern3DNetLambdaBuildStepAB: the body of the helper buildStepAB of pattern3DNet.
// pattern3DNetLambdaBuildStepAB, part 1: the next statements of the test
template <class T0> void pattern3DNetLambdaBuildStepABPart1(T0 &stepAB) {
  using namespace p3d;
  stepAB.clear();
}

// pattern3DNetLambdaBuildStepAB, part 2: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetLambdaBuildStepABPart2(T0 &id, T1 &at, T2 &nb) {
  id.clear();
  at.clear();
  nb.clear();
}

// pattern3DNetLambdaBuildStepAB, part 3: the next statements of the test
template <class T0> void pattern3DNetLambdaBuildStepABPart3(T0 &seen) {
  seen.clear();
}

// pattern3DNetLambdaBuildStepAB, part 4: the next statements of the test
template <class T0, class T1> void pattern3DNetLambdaBuildStepABPart4(T0 &ss, T1 &link) {
  for (const Seg &sg : ss) {
    if (sg.l1 != sg.l2) {
      continue;
    }
    if (sg.y1 == sg.y2) {
      for (int x = std::min(sg.x1, sg.x2); x < std::max(sg.x1, sg.x2); ++x) {
        link(x, sg.y1, x + 1, sg.y1, true);
      }
    } else {
      for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
        link(sg.x1, y, sg.x1, y + 1, false);
      }
    }
  }
}

// pattern3DNetLambdaBuildStepAB, part 5: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetLambdaBuildStepABPart5(T0 &N, T1 &cap, T2 &crit) {
  cap.assign(N, 0.0);
  crit.assign(N, 0.0);
}

// pattern3DNetLambdaBuildStepAB, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetLambdaBuildStepABPart6(T0 &nb, T1 &it, T2 &N, T3 &order, T4 &parent, T5 &len) {
  parent.assign(N, -2);
  len.assign(N, 1);
  order.assign(1, it->second);
  parent[static_cast<size_t>(it->second)] = -1;
  for (size_t q = 0; q < order.size(); ++q) {
    for (int v : nb[static_cast<size_t>(order[q])]) {
      if (parent[static_cast<size_t>(v)] == -2) {
        parent[static_cast<size_t>(v)] = order[q];
        order.push_back(v);
      }
    }
  }
}

// pattern3DNetLambdaBuildStepAB, part 7: a cycle's closing step is not a tree edge: it is weighed like the tree step into its far end
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> void pattern3DNetLambdaBuildStepABPart7(T0 &tte, T1 &stepAB, T2 &stepKey, T3 &at, T4 &nb, T5 &N, T6 &order, T7 &parent, T8 &len, T9 &cap, T10 &crit, T11 &A, T12 &B) {
  gTimingTree.nodeAB(*tte, order, parent, len, cap, crit, A, B);
  for (size_t q = 1; q < order.size(); ++q) {
    const size_t v = static_cast<size_t>(order[q]), u = static_cast<size_t>(parent[v]);
    const bool h = at[u].y == at[v].y;
    stepAB[stepKey(std::min(at[u].x, at[v].x), std::min(at[u].y, at[v].y), h)] = {A[v], B[v]};
  }
  // a cycle's closing step is not a tree edge: it is weighed like the tree step into its far end
  for (size_t a = 0; a < N; ++a) {
    for (int v : nb[a]) {
      const size_t b = static_cast<size_t>(v);
      const bool h = at[a].y == at[b].y;
      const long long sk = stepKey(std::min(at[a].x, at[b].x), std::min(at[a].y, at[b].y), h);
      if (!stepAB.count(sk)) {
        stepAB[sk] = {A[b], B[b]};
      }
    }
  }
}

template <class T0, class T1, class T2, class T3> auto pattern3DNetLambdaBuildStepAB(T0 &rn, T1 &tte, T2 &stepAB, T3 &stepKey, const std::vector<Seg> &ss) -> bool {
  pattern3DNetLambdaBuildStepABPart1(stepAB);
  if (!tte) {
    return false;
  }
  static thread_local std::unordered_map<long long, int> id;
  static thread_local std::vector<Point> at;
  static thread_local std::vector<std::vector<int>> nb;
  pattern3DNetLambdaBuildStepABPart2(id, at, nb);
  auto node = [&](int x, int y) {
    auto ins = id.emplace(key2(x, y), static_cast<int>(at.size()));
    if (ins.second) {
      at.push_back({x, y});
      nb.emplace_back();
    }
    return ins.first->second;
  };
  static thread_local std::unordered_set<long long> seen;
  pattern3DNetLambdaBuildStepABPart3(seen);
  auto link = [&](int x1, int y1, int x2, int y2, bool h) {
    if (!seen.insert(stepKey(std::min(x1, x2), std::min(y1, y2), h)).second) {
      return; // the same step on another layer
    }
    const int a = node(x1, y1), b = node(x2, y2);
    nb[static_cast<size_t>(a)].push_back(b);
    nb[static_cast<size_t>(b)].push_back(a);
  };
  pattern3DNetLambdaBuildStepABPart4(ss, link);
  const std::vector<Pin> &pns = rn.net->pins;
  auto it = id.find(key2(pns[0].x, pns[0].y));
  if (it == id.end()) {
    return false;
  }
  const size_t N = at.size();
  static thread_local std::vector<int> order, parent, len;
  static thread_local std::vector<double> cap, crit;
  pattern3DNetLambdaBuildStepABPart5(N, cap, crit);
  for (uint32_t q = tte->s0; q < tte->s1; ++q) {
    const TimingTree::Sink &sk = gTimingTree.sinks[q];
    if (static_cast<size_t>(sk.pin) >= pns.size()) {
      return false;
    }
    auto jt = id.find(key2(pns[static_cast<size_t>(sk.pin)].x, pns[static_cast<size_t>(sk.pin)].y));
    if (jt == id.end()) {
      return false;
    }
    cap[static_cast<size_t>(jt->second)] += sk.cap;
    crit[static_cast<size_t>(jt->second)] += sk.crit;
  }
  pattern3DNetLambdaBuildStepABPart6(nb, it, N, order, parent, len);
  for (size_t v = 0; v < N; ++v) {
    if (parent[v] == -2) { // wire not connected to the driver: judge with the net's row
      return false;
    }
  }
  static thread_local std::vector<double> A, B;
  pattern3DNetLambdaBuildStepABPart7(tte, stepAB, stepKey, at, nb, N, order, parent, len, cap, crit, A, B);
  return true;
}

// pattern3DNetLambdaStepBias: the body of the helper stepBias of pattern3DNet.
template <class T0, class T1, class T2> auto pattern3DNetLambdaStepBias(T0 &tte, T1 &stepAB, T2 &stepKey, bool useAB, int x, int y, bool h, int l, long long demand, double capT) -> double {
  using namespace p3d;
  if (useAB) {
    auto it = stepAB.find(stepKey(x, y, h));
    if (it != stepAB.end()) {
      const TimingTree &tt = gTimingTree;
      auto w = [&](size_t z) { return tt.rowAt(*tte, it->second.first, it->second.second, z); };
      if (gTiming.gate && static_cast<double>(demand) > 2.0 * capT) {
        double mx = 0;
        for (size_t z = 0; z < tt.R.size(); ++z) {
          mx = std::max(mx, w(z));
        }
        return mx;
      }
      return w(static_cast<size_t>(l));
    }
  }
  return layerBiasAt(l, demand, capT);
}

// pattern3DNetLambdaWlAndVias: the body of the helper wlAndVias of pattern3DNet.
template <class T0, class T1, class T2, class T3, class T4> auto pattern3DNetLambdaWlAndVias(T0 &g, T1 &ru, T2 &tte, T3 &buildStepAB, T4 &stepBias, const std::vector<Seg> &ss) {
  using namespace p3d;
  const bool useAB = tte && tLayerBias && !mode2008() && buildStepAB(ss);
  double t = 0;
  for (const Seg &s : ss) {
    if (s.l1 != s.l2) {
      t += viaUnit() * std::abs(s.l2 - s.l1);
      continue;
    }
    // Part 133: a critical net's wire is weighed as the DP weighed it
    // (usage here already holds the net being judged)
    const bool biased = tLayerBias && !mode2008();
    if (s.y1 == s.y2) {
      for (int x = std::min(s.x1, s.x2); x < std::max(s.x1, s.x2); ++x) {
        const size_t idx = g.hIndex(x, s.y1, s.l1);
        const double mult = biased ? 1.0 + stepBias(useAB, x, s.y1, true, s.l1, ru.h[idx], gScore.capOf(true, idx)) : 1.0;
        t += mult * wlEdge(true, x, s.y1);
      }
    } else {
      for (int y = std::min(s.y1, s.y2); y < std::max(s.y1, s.y2); ++y) {
        const size_t idx = g.vIndex(s.x1, y, s.l1);
        const double mult = biased ? 1.0 + stepBias(useAB, s.x1, y, false, s.l1, ru.v[idx], gScore.capOf(false, idx)) : 1.0;
        t += mult * wlEdge(false, s.x1, y);
      }
    }
  }
  return t;
}

// pattern3DNet, part 19: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetPart19(T0 &segs, T1 &chargeSegs, T2 &fresh) {
  using namespace p3d;
  chargeSegs(segs, fresh);
}

// pattern3DNet, part 20: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetPart20(T0 &ru, T1 &rvu, T2 &charge, T3 &fresh) {
  using namespace p3d;
  undoCharge(ru, rvu, fresh);
  applyCharge(ru, rvu, charge);
}

// pattern3DNet, part 21: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetPart21(T0 &ru, T1 &rvu, T2 &rn, T3 &charge, T4 &gainOut, T5 &segs, T6 &fresh, T7 &sNew, T8 &sOld) {
  using namespace p3d;
  undoCharge(ru, rvu, charge);
  applyCharge(ru, rvu, fresh);
  charge = std::move(fresh);
  rn.segs = std::move(segs);
  gainOut += sOld - sNew;
}

// pattern3DNet, part 1: the next statements of the test
template <class T0, class T1> void pattern3DNetXPart1(T0 &rn, T1 &sc) {
  pattern3DNetPart1(rn, sc);
}

// pattern3DNet, part 2: the next statements of the test
template <class T0> void pattern3DNetXPart2(T0 &sc) {
  pattern3DNetPart2(sc);
}

// pattern3DNet, part 3: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetXPart3(T0 &sc, T1 &N, T2 &nodeOf) {
  pattern3DNetPart3(sc, N, nodeOf);
}

// pattern3DNet, part 4: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetXPart4(T0 &sc, T1 &N, T2 &root) {
  pattern3DNetPart4(sc, N, root);
}

// pattern3DNet, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetXPart5(T0 &sc, T1 &N, T2 &isPin, T3 &root) {
  pattern3DNetPart5(sc, N, isPin, root);
}

// pattern3DNet, part 6: the next statements of the test
template <class T0, class T1> void pattern3DNetXPart6(T0 &sc, T1 &root) {
  pattern3DNetPart6(sc, root);
}

// pattern3DNet, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetXPart7(T0 &sc, T1 &N, T2 &root, T3 &keyNode) {
  pattern3DNetPart7(sc, N, root, keyNode);
}

// pattern3DNet, part 8: the next statements of the test
template <class T0, class T1> void pattern3DNetXPart8(T0 &sc, T1 &pieceLen) {
  pattern3DNetPart8(sc, pieceLen);
}

// pattern3DNet, part 9: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void pattern3DNetXPart9(T0 &sc, T1 &xOf, T2 &yOf, T3 &isKey, T4 &keyNode, T5 &pieceLen, T6 &pushAlt) {
  pattern3DNetPart9(sc, xOf, yOf, isKey, keyNode, pieceLen, pushAlt);
}

// pattern3DNet, part 10: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetXPart10(T0 &sc, T1 &P, T2 &K) {
  pattern3DNetPart10(sc, P, K);
}

// pattern3DNet, part 11: the next statements of the test
template <class T0> void pattern3DNetXPart11(T0 &keyRows) {
  pattern3DNetPart11(keyRows);
}

// pattern3DNet, part 12: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetXPart12(T0 &rn, T1 &L, T2 &sc, T3 &nodeOf, T4 &pieceLen, T5 &K, T6 &keyRows, T7 &keyMax, T8 &tte) {
  pattern3DNetPart12(rn, L, sc, nodeOf, pieceLen, K, keyRows, keyMax, tte);
}

// pattern3DNet, part 13: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetXPart13(T0 &ru, T1 &rvu, T2 &charge, T3 &L, T4 &sc, T5 &p3dDumpThis, T6 &dumpOff, T7 &dumpRc, T8 &dumpVd) {
  pattern3DNetPart13(ru, rvu, charge, L, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd);
}

// pattern3DNet, part 14: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetXPart14(T0 &L, T1 &kInf, T2 &sc, T3 &P, T4 &K, T5 &nAlts) {
  pattern3DNetPart14(L, kInf, sc, P, K, nAlts);
}

// pattern3DNet, part 15: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetXPart15(T0 &L, T1 &sc, T2 &K) {
  pattern3DNetPart15(L, sc, K);
}

// pattern3DNet, part 16: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16> void pattern3DNetXPart16(T0 &g, T1 &ru, T2 &L, T3 &kInf, T4 &sc, T5 &K, T6 &keyRows, T7 &keyMax, T8 &p3dDumpThis, T9 &dumpOff, T10 &dumpRc, T11 &dumpVd, T12 &width, T13 &candidates, T14 &viaDemandRow, T15 &prepareNode, T16 &resolveNode) {
  pattern3DNetPart16(g, ru, L, kInf, sc, K, keyRows, keyMax, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, prepareNode, resolveNode);
}

// pattern3DNet, part 17: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14> void pattern3DNetXPart17(T0 &dumpT0, T1 &L, T2 &kInf, T3 &sc, T4 &isPin, T5 &xOf, T6 &yOf, T7 &keyNode, T8 &P, T9 &K, T10 &p3dDumpThis, T11 &dumpT1, T12 &dumpRc, T13 &dumpVd, T14 &dumpT2) {
  Pattern3DNetP3dDumpWriter p3dDumpWriter; // writes the instance when the call returns (Part 264)
  pattern3DNetPart17(dumpT0, L, kInf, sc, isPin, xOf, yOf, keyNode, P, K, p3dDumpThis, dumpT1, dumpRc, dumpVd, dumpT2, p3dDumpWriter);
}

// pattern3DNet, part 18: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5> void pattern3DNetXPart18(T0 &L, T1 &sc, T2 &xOf, T3 &yOf, T4 &segs, T5 &emitStack) {
  pattern3DNetPart18(L, sc, xOf, yOf, segs, emitStack);
}

// pattern3DNet, part 19: the next statements of the test
template <class T0, class T1, class T2> void pattern3DNetXPart19(T0 &segs, T1 &chargeSegs, T2 &fresh) {
  pattern3DNetPart19(segs, chargeSegs, fresh);
}

// pattern3DNet, part 20: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DNetXPart20(T0 &ru, T1 &rvu, T2 &charge, T3 &fresh) {
  pattern3DNetPart20(ru, rvu, charge, fresh);
}

// pattern3DNet, part 21: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8> void pattern3DNetXPart21(T0 &ru, T1 &rvu, T2 &rn, T3 &charge, T4 &gainOut, T5 &segs, T6 &fresh, T7 &sNew, T8 &sOld) {
  pattern3DNetPart21(ru, rvu, rn, charge, gainOut, segs, fresh, sNew, sOld);
}

bool pattern3DNet(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, const RealLayerPlan &lp, RoutedNet &rn,
                  NetCharge &charge, double &gainOut) {
  NetClock netClock(rn.net, kNt3D); // Part 131
  LayerBiasScope layerBias(rn.net); // Part 133
  const DumpClock::time_point dumpT0 = gP3dDump.every > 0 ? DumpClock::now() : DumpClock::time_point();
  const int L = g.nLayers;
  const double kInf = std::numeric_limits<double>::max() / 4;
  static thread_local Pattern3DNetScratch sc;
  pattern3DNetXPart1(rn, sc);
  if (sc.unit.empty()) {
    return false;
  }
  pattern3DNetXPart2(sc);
  const int N = static_cast<int>(sc.nodeKey.size());
  auto nodeOf = [&](long long k) {
    auto it = std::lower_bound(sc.nodeKey.begin(), sc.nodeKey.end(), k);
    return it != sc.nodeKey.end() && *it == k ? static_cast<int>(it - sc.nodeKey.begin()) : -1;
  };
  pattern3DNetXPart3(sc, N, nodeOf);
  for (const Pin &p : rn.net->pins) {
    int v = nodeOf(key2(p.x, p.y));
    if (v < 0) {
      return false;
    }
    if (sc.pinLo[v] < 0) {
      sc.pinLo[v] = p.layer;
      sc.pinHi[v] = p.layer;
    } else {
      sc.pinLo[v] = std::min(sc.pinLo[v], p.layer);
      sc.pinHi[v] = std::max(sc.pinHi[v], p.layer);
    }
  }
  auto isPin = [&](int v) { return sc.pinLo[v] >= 0; };
  const int root = nodeOf(key2(rn.net->pins[0].x, rn.net->pins[0].y));
  pattern3DNetXPart4(sc, N, root);
  for (int v = 0; v < N; ++v) {
    if (isPin(v) && sc.parent[v] < 0) {
      return false; // disconnected: leave it
    }
  }
  pattern3DNetXPart5(sc, N, isPin, root);
  auto xOf = [](long long k) { return static_cast<int>(static_cast<unsigned>(k & 0xffffffffLL)); };
  auto yOf = [](long long k) { return static_cast<int>(k >> 32); };
  auto isKey = [&](int v) { return v == root || isPin(v) || sc.nkids[v] != 1; };
  pattern3DNetXPart6(sc, root);
  std::vector<int> &keyNode = sc.keyNode; // key index -> node
  pattern3DNetXPart7(sc, N, root, keyNode);
  static thread_local std::vector<int> pieceLen; // Part 227: each piece's steps (its current shape)
  pattern3DNetXPart8(sc, pieceLen);
  auto pushAlt = [&](const Point *c, size_t n) {
    sc.corners.insert(sc.corners.end(), c, c + n);
    sc.cornerBegin.push_back(static_cast<int>(sc.corners.size()));
  };
  pattern3DNetXPart9(sc, xOf, yOf, isKey, keyNode, pieceLen, pushAlt);
  const size_t P = sc.pieceParent.size();
  if (P > 2000) {
    return false;
  }
  const int K = static_cast<int>(sc.keys.size());
  pattern3DNetXPart10(sc, P, K);
  static thread_local std::vector<double> keyRows, keyMax;
  pattern3DNetXPart11(keyRows);
  const TimingTree::Entry *tte =
      gTimingTree.on() && tLayerBias && !mode2008() ? gTimingTree.entryFor(rn.net) : nullptr;
  pattern3DNetXPart12(rn, L, sc, nodeOf, pieceLen, K, keyRows, keyMax, tte);
  const bool p3dDumpThis =
      gP3dDump.every > 0 && gP3dDump.seen.fetch_add(1, std::memory_order_relaxed) % gP3dDump.every == 0;
  const DumpClock::time_point dumpT1 = p3dDumpThis ? DumpClock::now() : DumpClock::time_point();
  static thread_local std::vector<int> dumpOff; // per alt: offset of its R x L rows
  static thread_local std::vector<double> dumpRc, dumpVd;
  pattern3DNetXPart13(ru, rvu, charge, L, sc, p3dDumpThis, dumpOff, dumpRc, dumpVd);
  const int width = rn.net->minWidth;
  const int nAlts = static_cast<int>(sc.cornerBegin.size()) - 1;
  pattern3DNetXPart14(L, kInf, sc, P, K, nAlts);
  auto candidates = [&](bool h) -> const std::vector<int> & { return h ? lp.hLayers : lp.vLayers; };
  auto viaDemandRow = [&](int x, int y, double *row) {
    row[0] = 0.0;
    for (int z = 1; z < L; ++z) {
      row[z] = viaDemandCost(g, ru, x, y, z);
    }
  };
  pattern3DNetXPart15(L, sc, K);
  static thread_local std::vector<double> rBase, runBest;
  static thread_local std::vector<uint64_t> rCov;
  static thread_local std::vector<char> rOk;
  static thread_local std::vector<int> rOrder, rChoice, runLayer;
  bool keyNonneg = true;
  auto prepareNode = [&](int k) { return pattern3DNetLambdaPrepareNode(L, kInf, sc, xOf, yOf, viaDemandRow, rBase, runBest, rCov, rOk, rOrder, rChoice, runLayer, keyNonneg, k); };
  auto resolveNode = [&](int k, int ref) { return pattern3DNetLambdaResolveNode(L, kInf, sc, isPin, keyNode, rBase, rCov, rOrder, rChoice, keyNonneg, k, ref); };
  pattern3DNetXPart16(g, ru, L, kInf, sc, K, keyRows, keyMax, p3dDumpThis, dumpOff, dumpRc, dumpVd, width, candidates, viaDemandRow, prepareNode, resolveNode);
  const DumpClock::time_point dumpT2 = p3dDumpThis ? DumpClock::now() : DumpClock::time_point();
  pattern3DNetXPart17(dumpT0, L, kInf, sc, isPin, xOf, yOf, keyNode, P, K, p3dDumpThis, dumpT1, dumpRc, dumpVd, dumpT2);
  if (sc.nodeCost[static_cast<size_t>(0) * (L + 1) + L] >= kInf) {
    applyCharge(ru, rvu, charge);
    return false;
  }
  std::vector<Seg> segs;
  auto emitStack = [&](int x, int y, int lo, int hi) {
    for (int l = lo; l < hi; ++l) {
      segs.push_back({x, y, l, x, y, l + 1});
    }
  };
  pattern3DNetXPart18(L, sc, xOf, yOf, segs, emitStack);
  auto chargeSegs = [&](const std::vector<Seg> &ss, NetCharge &c) { return pattern3DNetLambdaChargeSegs(g, ru, rvu, rn, ss, c); };
  static thread_local std::unordered_map<long long, std::pair<double, double>> stepAB;
  auto stepKey = [](int x, int y, bool h) { return (key2(x, y) << 1) | (h ? 1 : 0); };
  auto buildStepAB = [&](const std::vector<Seg> &ss) -> bool { return pattern3DNetLambdaBuildStepAB(rn, tte, stepAB, stepKey, ss); };
  auto stepBias = [&](bool useAB, int x, int y, bool h, int l, long long demand, double capT) -> double { return pattern3DNetLambdaStepBias(tte, stepAB, stepKey, useAB, x, y, h, l, demand, capT); };
  auto wlAndVias = [&](const std::vector<Seg> &ss) { return pattern3DNetLambdaWlAndVias(g, ru, tte, buildStepAB, stepBias, ss); };
  NetCharge fresh;
  pattern3DNetXPart19(segs, chargeSegs, fresh);
  auto local = [&]() {
    return mode2008() ? localOverflow2008(g, ru, charge, fresh) : localScore(g, ru, charge, fresh);
  };
  double sNew = local() + wlAndVias(segs);
  pattern3DNetXPart20(ru, rvu, charge, fresh);
  double sOld = local() + wlAndVias(rn.segs);
  if (!(sNew < sOld - 1e-9)) {
    return false;
  }
  pattern3DNetXPart21(ru, rvu, rn, charge, gainOut, segs, fresh, sNew, sOld);
  return true;
}

// One pass over the nets in `order` (each net's charge applied on entry
// and on exit; pattern3DNet rips it up for its DP and puts back whichever
// version wins).
// pattern3DPass, part 1: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DPassPart1(T0 &nets, T1 &cw, T2 &ch, T3 &sk) {
  if (sk && sk->cellStamp.empty()) {
    sk->cellStamp.assign(static_cast<size_t>(cw) * ch, -1);
    sk->lastExam.assign(nets.size(), -1);
  }
}

// pattern3DPassLambdaExamine: the body of the helper examine of pattern3DPass.
template <class T0, class T1, class T2> auto pattern3DPassLambdaExamine(T0 &sk, T1 &base, T2 &forCells, size_t i, size_t k, const NetBox &bx) {
  if (!sk) {
    return true;
  }
  const int64_t seq = base + static_cast<int64_t>(k);
  if (sk->pass > 0 && gP3dSkipTestAll) {
    return false;
  }
  if (sk->pass > 0) {
    int64_t mx = -1;
    forCells(bx, [&](size_t c) { mx = std::max(mx, sk->cellStamp[c]); });
    if (mx <= sk->lastExam[i]) {
      return false;
    }
  }
  sk->lastExam[i] = 2 * seq;
  return true;
}

// pattern3DPassLambdaAccepted: the body of the helper accepted of pattern3DPass.
template <class T0, class T1, class T2, class T3, class T4> auto pattern3DPassLambdaAccepted(T0 &g, T1 &cell, T2 &cw, T3 &sk, T4 &base, size_t k, const std::vector<Seg> &oldSegs, const std::vector<Seg> &newSegs) {
  if (!sk) {
    return;
  }
  const int64_t stamp = 2 * (base + static_cast<int64_t>(k)) + 1;
  auto tile = [&](int x, int y) {
    int cx0 = std::max(0, x - 1) / cell, cx1 = std::min(g.nx - 1, x + 1) / cell;
    int cy0 = std::max(0, y - 1) / cell, cy1 = std::min(g.ny - 1, y + 1) / cell;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        sk->cellStamp[static_cast<size_t>(cy) * cw + cx] = stamp;
      }
    }
  };
  for (const std::vector<Seg> *ss : {&oldSegs, &newSegs}) {
    for (const Seg &sg : *ss) {
      if (sg.x1 == sg.x2 && sg.y1 == sg.y2) {
        tile(sg.x1, sg.y1);
      } else if (sg.y1 == sg.y2) {
        for (int x = std::min(sg.x1, sg.x2); x <= std::max(sg.x1, sg.x2); ++x) {
          tile(x, sg.y1);
        }
      } else {
        for (int y = std::min(sg.y1, sg.y2); y <= std::max(sg.y1, sg.y2); ++y) {
          tile(sg.x1, y);
        }
      }
    }
  }
}

// pattern3DPassStep: one statement of pattern3DPass that may end its run; true (or a value) when it did.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> std::optional<Pattern3DStats> pattern3DPassStep(T0 &g, T1 &ru, T2 &rvu, T3 &nets, T4 &charges, T5 &eligible, T6 &order, T7 &memo, T8 &st, T9 &lp, T10 &sk, T11 &examine, T12 &accepted) {
if (gThreads <= 1) {
  size_t k = 0;
  for (size_t i : order) {
    if (!eligible[i] || nets[i].net->pins.size() < 2) {
      continue;
    }
    ++st.nets;
    const NetBox bx = sk ? netBoxOf(g, nets[i]) : NetBox{};
    if (!examine(i, k, bx)) {
      ++st.skipped;
    } else {
      std::vector<Seg> oldSegs;
      if (sk) {
        oldSegs = nets[i].segs;
      }
      if (pattern3DNet(g, ru, rvu, lp, nets[i], charges[i], st.gain)) {
        ++st.accepted;
        accepted(k, oldSegs, nets[i].segs);
      }
    }
    ++k;
  }
  if (memo) {
    ++memo->pass;
  }
  gP3dSkippedTotal += st.skipped;
  return std::optional<Pattern3DStats>(st);
}
  return std::nullopt;
}

// pattern3DPass, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DPassPart2(T0 &nets, T1 &eligible, T2 &order, T3 &run) {
  for (size_t i : order) {
    if (eligible[i] && nets[i].net->pins.size() >= 2) {
      run.push_back(i);
    }
  }
}

// pattern3DPass, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3> void pattern3DPassPart3(T0 &g, T1 &nets, T2 &run, T3 &boxes) {
  for (size_t k = 0; k < run.size(); ++k) {
    boxes[k] = netBoxOf(g, nets[run[k]]);
  }
}

// pattern3DPassLambdaTask: the body of the helper task of pattern3DPass.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12> auto pattern3DPassLambdaTask(T0 &g, T1 &ru, T2 &rvu, T3 &nets, T4 &charges, T5 &lp, T6 &sk, T7 &examine, T8 &accepted, T9 &run, T10 &boxes, T11 &gain, T12 &kept, size_t k) {
  if (!examine(run[k], k, boxes[k])) {
    kept[k] = 2; // skipped
    return;
  }
  double gk = 0;
  std::vector<Seg> oldSegs;
  if (sk) {
    oldSegs = nets[run[k]].segs;
  }
  kept[k] = pattern3DNet(g, ru, rvu, lp, nets[run[k]], charges[run[k]], gk) ? 1 : 0;
  gain[k] = gk;
  if (kept[k]) {
    accepted(k, oldSegs, nets[run[k]].segs);
  }
}

// pattern3DPass, part 4: pd38route: PD38ROUTE_P3D_REUSE -- the first pass's graph for every pass
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10> void pattern3DPassPart4(T0 &g, T1 &memo, T2 &st, T3 &cw, T4 &ch, T5 &forCells, T6 &run, T7 &boxes, T8 &gain, T9 &kept, T10 &task) {
  if (memo && gP3dReuse) {
    // pd38route: PD38ROUTE_P3D_REUSE -- the first pass's graph for every pass
    if (memo->plan.n != run.size() || memo->pass == 0) {
      memo->plan = buildCommutingDag(run.size(), static_cast<size_t>(cw) * ch, [&](size_t k, std::vector<uint32_t> &out) {
        forCells(boxes[k], [&](size_t c) { out.push_back(static_cast<uint32_t>(c)); });
      });
    }
    runCommutingDagPlan(memo->plan, gThreads, task);
  } else {
    runCommutingDag(boxes, g.nx, g.ny, gCommuteCell, gThreads, task);
  }
  for (size_t k = 0; k < run.size(); ++k) {
    ++st.nets;
    if (kept[k] == 1) {
      ++st.accepted;
      st.gain += gain[k];
    } else if (kept[k] == 2) {
      ++st.skipped;
    }
  }
  if (memo) {
    ++memo->pass;
  }
  gP3dSkippedTotal += st.skipped;
}

Pattern3DStats pattern3DPass(const RoutingGrid &g, RealUsage &ru, RealViaUsage &rvu, std::vector<RoutedNet> &nets,
                             std::vector<NetCharge> &charges, const std::vector<char> &eligible,
                             const std::vector<size_t> &order, Pattern3DMemo *memo = nullptr) {
  Pattern3DStats st;
  RealLayerPlan lp(g);
  const int cell = gCommuteCell;
  const int cw = (g.nx + cell - 1) / cell, ch = (g.ny + cell - 1) / cell;
  Pattern3DMemo *sk = gP3dSkip ? memo : nullptr;
  pattern3DPassPart1(nets, cw, ch, sk);
  const int64_t base = memo ? static_cast<int64_t>(memo->pass) * static_cast<int64_t>(nets.size() + 1) : 0;
  auto forCells = [&](const NetBox &bx, auto fn) {
    int cx0 = std::max(0, bx.x0) / cell, cx1 = std::min(g.nx - 1, bx.x1) / cell;
    int cy0 = std::max(0, bx.y0) / cell, cy1 = std::min(g.ny - 1, bx.y1) / cell;
    for (int cy = cy0; cy <= cy1; ++cy) {
      for (int cx = cx0; cx <= cx1; ++cx) {
        fn(static_cast<size_t>(cy) * cw + cx);
      }
    }
  };
  auto examine = [&](size_t i, size_t k, const NetBox &bx) { return pattern3DPassLambdaExamine(sk, base, forCells, i, k, bx); };
  auto accepted = [&](size_t k, const std::vector<Seg> &oldSegs, const std::vector<Seg> &newSegs) { return pattern3DPassLambdaAccepted(g, cell, cw, sk, base, k, oldSegs, newSegs); };
  if (auto optPart = pattern3DPassStep(g, ru, rvu, nets, charges, eligible, order, memo, st, lp, sk, examine, accepted)) {
    return std::move(*optPart);
  }
  std::vector<size_t> run;
  pattern3DPassPart2(nets, eligible, order, run);
  std::vector<NetBox> boxes(run.size());
  pattern3DPassPart3(g, nets, run, boxes);
  std::vector<double> gain(run.size(), 0.0);
  std::vector<char> kept(run.size(), 0);
  auto task = [&](size_t k) { return pattern3DPassLambdaTask(g, ru, rvu, nets, charges, lp, sk, examine, accepted, run, boxes, gain, kept, k); };
  pattern3DPassPart4(g, memo, st, cw, ch, forCells, run, boxes, gain, kept, task);
  return st;
}

// pd36route: the router's own ISPD 2024 score for the stage report --
// every edge's w_z loss(usage, capacity) over the live 3D usage (via demand
// included), plus unitLength x pitch per wire GCell and unitVia per via of
// the nets' segments. The evaluator also counts the solution writer's pin
// fixes, so the final row sits slightly below g24_verify's total.
// Part 214: one plane per layer -- the layer's own direction (gViaDemand.dir). The reader gives a layer's capacity to
// both its edge planes, and the plane against the direction never carries demand (wires and via demand go to the
// layer's own direction), so summing it added a second idle-GCell floor exp(-c/2) per GCell: the report read 32.2M on
// ariane133_51 against the evaluator's 22.4M. Routing decisions never read this function (stage report only).
double routerScore(const RoutingGrid &g, const RealUsage &ru, const std::vector<RoutedNet> &nets) {
  double total = 0;
  const size_t planeH = static_cast<size_t>(g.ny) * static_cast<size_t>(g.nx - 1);
  const size_t planeV = static_cast<size_t>(g.ny - 1) * static_cast<size_t>(g.nx);
  for (int l = 0; l < g.nLayers; ++l) {
    double layerSum = 0;
    const int dir = l < static_cast<int>(gViaDemand.dir.size()) ? gViaDemand.dir[l] : -1;
    if (dir != 1) {
      for (size_t i = l * planeH; i < (l + 1) * planeH; ++i) {
        layerSum += edgeLoss(true, i, ru.h[i]);
      }
    }
    if (dir != 0) {
      for (size_t i = l * planeV; i < (l + 1) * planeV; ++i) {
        layerSum += edgeLoss(false, i, ru.v[i]);
      }
    }
    total += gScore.w[l] * layerSum;
  }
  long long vias = 0;
  for (const RoutedNet &rn : nets) {
    for (const Seg &sg : rn.segs) {
      if (sg.l1 != sg.l2) {
        vias += std::abs(sg.l2 - sg.l1);
      } else if (sg.y1 == sg.y2) {
        for (int x = std::min(sg.x1, sg.x2); x < std::max(sg.x1, sg.x2); ++x) {
          total += p3d::wlEdge(true, x, sg.y1);
        }
      } else {
        for (int y = std::min(sg.y1, sg.y2); y < std::max(sg.y1, sg.y2); ++y) {
          total += p3d::wlEdge(false, sg.x1, y);
        }
      }
    }
  }
  return total + gScore.boundaryFloor + gScore.unitVia * static_cast<double>(vias);
}

struct NegotiateViaAssignmentSeg16 {
  int16_t x1, y1, x2, y2;
  int8_t l1, l2;
};

// negotiateViaAssignmentLambdaLaLap: the body of the helper laLap of negotiateViaAssignment.
template <class T0, class T1> auto negotiateViaAssignmentLambdaLaLap(T0 &laTrace, T1 &laT, const char *what) {
  if (!laTrace) {
    return;
  }
  auto now = std::chrono::steady_clock::now();
  std::cerr << "layer assignment timing: " << what << " " << std::chrono::duration<double>(now - laT).count() << " s\n";
  laT = now;
}

// negotiateViaAssignment, part 1: the next statements of the test
template <class T0, class T1> void negotiateViaAssignmentPart1(T0 &laTrace, T1 &laT) {
  if (laTrace && gStages.on) {
    std::cerr << "layer assignment timing: from the last stage mark to entry "
              << std::chrono::duration<double>(laT - gStages.last).count() << " s\n";
  }
}

// negotiateViaAssignment, part 2: the next statements of the test
template <class T0> void negotiateViaAssignmentPart2(T0 &viaAware) {
  if (const char *r = settings::get("NV2ROUTE_VIA_AWARE"); r) {
    viaAware = std::string(r) != "0";
  }
}

// negotiateViaAssignment, part 3: the next statements of the test
template <class T0> void negotiateViaAssignmentPart3(T0 &wireAware) {
  if (const char *r = settings::get("NV2ROUTE_WIRE_AWARE"); r) {
    wireAware = std::string(r) != "0";
  }
}

// negotiateViaAssignmentLambdaKeepSegs2D: the body of the helper keepSegs2D of negotiateViaAssignment.
template <class T0, class T1, class T2, class T3> auto negotiateViaAssignmentLambdaKeepSegs2D(T0 &nets, T1 &pack16, T2 &segs2D16, T3 &segs2D, size_t i) {
  if (!pack16) {
    segs2D[i] = nets[i].segs;
    return;
  }
  std::vector<NegotiateViaAssignmentSeg16> &v = segs2D16[i];
  v.reserve(nets[i].segs.size());
  for (const Seg &sg : nets[i].segs) {
    v.push_back({static_cast<int16_t>(sg.x1), static_cast<int16_t>(sg.y1), static_cast<int16_t>(sg.x2),
                 static_cast<int16_t>(sg.y2), static_cast<int8_t>(sg.l1), static_cast<int8_t>(sg.l2)});
  }
}

// negotiateViaAssignmentLambdaBuildLaTree: the body of the helper buildLaTree of negotiateViaAssignment.
template <class T0, class T1, class T2> auto negotiateViaAssignmentLambdaBuildLaTree(T0 &nets, T1 &laPins, T2 &segs2DOf, size_t i, NetTree &t, std::vector<std::pair<int, int>> &pr) -> bool {
  // pd37route: per-thread scratch, reused across nets (t is rebuilt in
  // full by splitToUnitEdges; on failure the caller does not read it);
  // pin layer ranges from a sorted list instead of a std::map.
  pr.clear();
  static thread_local NetTree legs;
  static thread_local std::vector<Point> pinTiles;
  pinTiles.clear();
  for (const Pin &pn : nets[i].net->pins) {
    pinTiles.push_back({pn.x, pn.y});
  }
  if (!buildNetTree(segs2DOf(i), legs, /*dropCycles=*/true, &pinTiles)) {
    return false;
  }
  splitToUnitEdges(legs, t);
  if (laPins) {
    static thread_local std::vector<std::array<int, 4>> at; // (x, y, lowest, highest)
    at.clear();
    for (const Pin &pn : nets[i].net->pins) {
      at.push_back({pn.x, pn.y, pn.layer, pn.layer});
    }
    std::sort(at.begin(), at.end());
    size_t w = 0;
    for (size_t r = 0; r < at.size(); ++r) {
      if (w > 0 && at[w - 1][0] == at[r][0] && at[w - 1][1] == at[r][1]) {
        at[w - 1][2] = std::min(at[w - 1][2], at[r][2]);
        at[w - 1][3] = std::max(at[w - 1][3], at[r][3]);
      } else {
        at[w++] = at[r];
      }
    }
    at.resize(w);
    pr.assign(t.nodes.size(), {-1, -1});
    for (size_t u = 0; u < t.nodes.size(); ++u) {
      std::array<int, 4> k{t.nodes[u].x, t.nodes[u].y, INT_MIN, INT_MIN};
      auto it = std::lower_bound(at.begin(), at.end(), k);
      if (it != at.end() && (*it)[0] == t.nodes[u].x && (*it)[1] == t.nodes[u].y) {
        pr[u] = {(*it)[2], (*it)[3]};
      }
    }
  }
  return true;
}

// negotiateViaAssignment, part 4: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void negotiateViaAssignmentPart4(T0 &nets, T1 &nthu, T2 &viaAware, T3 &keepSegs2D, T4 &order) {
  for (size_t i = 0; i < order.size(); ++i) {
    order[i] = i;
  }
  if (nthu && viaAware) {
    std::vector<size_t> pins(nets.size());
    std::vector<long long> tileEdges(nets.size(), 0);
    for (size_t i = 0; i < nets.size(); ++i) {
      dropDegenerateSegs(nets[i]);
      keepSegs2D(i);
      pins[i] = nets[i].net->pins.size();
      for (const Seg &sg : nets[i].segs) {
        if (sg.l1 == sg.l2) {
          tileEdges[i] += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
        }
      }
    }
    order = laNetOrder(pins, tileEdges);
    if (!gLaFirstRank.empty()) { // Part 279
      std::vector<long long> ids(nets.size());
      for (size_t i = 0; i < nets.size(); ++i) {
        ids[i] = nets[i].net->id;
      }
      const size_t n = laApplyFirst(order, ids, gLaFirstRank);
      std::cerr << "layer assignment: " << n << " listed nets first";
      if (n) {
        std::cerr << ", starting with net " << ids[order[0]];
      }
      std::cerr << "\n";
    }
  }
}

// negotiateViaAssignmentLambdaAssignRound0: the body of the helper assignRound0 of negotiateViaAssignment.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26> auto negotiateViaAssignmentLambdaAssignRound0(T0 &g, T1 &nets, T2 &maxRounds, T3 &viaWeight, T4 &laTrace, T5 &nthu, T6 &pinRange, T7 &lp, T8 &ru, T9 &rvu, T10 &viaCap, T11 &vp, T12 &viaAware, T13 &wireHistH, T14 &wireHistV, T15 &charges, T16 &trees, T17 &pack16, T18 &segs2D16, T19 &segs2D, T20 &usesTreeDP, T21 &laFailTree, T22 &laFailDp, T23 &laFailMu, T24 &laFailNames, T25 &buildLaTree, T26 &laPhase, size_t i) {
  NetClock netClock(nets[i].net, kNtLayer); // Part 131
  LayerBiasScope layerBias(nets[i].net);   // Part 133
  using PhClock = std::chrono::steady_clock;
  const PhClock::time_point ph0 = laTrace ? PhClock::now() : PhClock::time_point();
  PhClock::time_point ph1 = ph0, ph2 = ph0;
  struct PhaseRec {
    std::function<void()> f;
    ~PhaseRec() { guardedFlush(f, "a layer-assignment phase time"); }
  } phaseRec{[&]() {
    if (!laTrace) {
      return;
    }
    const PhClock::time_point ph3 = PhClock::now();
    if (ph1 == ph0) {
      ph1 = ph2 = ph3; // no tree DP: all of it counts as commit
    } else if (ph2 == ph0) {
      ph2 = ph3;
    }
    laPhase[i] = {static_cast<float>(std::chrono::duration<double>(ph1 - ph0).count()),
                  static_cast<float>(std::chrono::duration<double>(ph2 - ph1).count()),
                  static_cast<float>(std::chrono::duration<double>(ph3 - ph2).count())};
  }};
  RoutedNet &rn = nets[i];
  dropDegenerateSegs(rn);
  if (!viaAware) {
    for (Seg &s : rn.segs) {
      assignSegmentLayer(g, ru, lp, rn.net->minWidth, s);
    }
    stitchViasForNet(rn);
    stitchPinAccessForNet(rn);
    return;
  }
  // pd37route: per-thread scratch, reused across nets.
  static thread_local std::vector<int> edgeLayer;
  int rootLayer = 0;
  static thread_local std::vector<std::pair<int, int>> nodeStackRange;
  static thread_local NetTree laTree;
  static thread_local std::vector<std::pair<int, int>> laPr;
  bool built = nthu ? (viaAware && buildLaTree(i, laTree, laPr)) : buildNetTree(rn.segs, trees[i]);
  // pd37route (memory): with no negotiation rounds a net's packed 2D
  // route is read only by its own tree build just above; free it now
  // (its own entry, so safe on any thread).
  if (nthu && maxRounds <= 0) {
    negotiateViaAssignmentFreeSegs2D(pack16, segs2D16, segs2D, i);
  }
  NetTree &tree = nthu ? laTree : trees[i];
  const std::vector<std::pair<int, int>> &pr0 = nthu ? laPr : pinRange[i];
  if (laTrace) {
    ph1 = PhClock::now();
  }
  TreeRowsScope treeRows(rn.net, tree, g.nLayers); // Part 227 (does nothing without PD39ROUTE_TIMING_TREE)
  const bool dpOk = built && layerAssignDP(g, ru, rvu, viaCap, lp, rn.net->minWidth, tree, edgeLayer, rootLayer,
                                           nodeStackRange, viaWeight, &vp.hist, wireHistH, wireHistV, nthu,
                                           pr0.empty() ? nullptr : &pr0);
  if (laTrace) {
    ph2 = PhClock::now();
  }
  if (!dpOk) { // Part 213: which half failed (the tree, or the DP on a built tree), and a few names
    negotiateViaAssignmentNoteFailure(built, rn, laFailDp, laFailTree, laFailMu, laFailNames);
  }
  if (dpOk) {
    commitNetTree(g, ru, rvu, rn.net->minWidth, tree, edgeLayer, nodeStackRange, rn,
                  &charges[i]);
    stitchPinAccessForNetChargingVias(g, rvu, rn, &charges[i]);
    chargeViaDemand(g, ru, rn.segs, &charges[i]);
    usesTreeDP[i] = 1;
    return;
  }
  for (Seg &s : rn.segs) {
    assignSegmentLayer(g, ru, lp, rn.net->minWidth, s);
  }
  stitchViasForNet(rn);
  stitchPinAccessForNetChargingVias(g, rvu, rn, &charges[i]);
  // Greedy-fallback nets are never rerouted, so their charge (logged only
  // for the via demand) is never undone.
  chargeViaDemand(g, ru, rn.segs, &charges[i]);
}

// negotiateViaAssignment, part 5: pd37route: layer assignment touches only its 2D route's tiles (and
template <class T0, class T1, class T2, class T3, class T4, class T5> void negotiateViaAssignmentPart5(T0 &g, T1 &nets, T2 &laLap, T3 &order, T4 &assignRound0, T5 &round0Work) {
  laLap("setup (trees, order, tables)");
  if (gThreads <= 1) {
    for (size_t k = 0; k < nets.size(); ++k) {
      assignRound0(order[k]);
    }
  } else {
    // pd37route: layer assignment touches only its 2D route's tiles (and
    // pins, on the route) and one GCell around them -- so a net's cells
    // are those of each segment's 3-tile-wide strip, not its whole box.
    const int cell = gLaCell > 0 ? gLaCell : gCommuteCell; // pd39route (Part 129)
    const int cw = (g.nx + cell - 1) / cell, ch = (g.ny + cell - 1) / cell;
    CellsOfFn stripCells = [&](size_t k, std::vector<uint32_t> &out) {
      const RoutedNet &rn = nets[order[k]];
      auto addRect = [&](int x0, int y0, int x1, int y1) {
        x0 = std::max(0, x0 - 1) / cell;
        y0 = std::max(0, y0 - 1) / cell;
        x1 = std::min(g.nx - 1, x1 + 1) / cell;
        y1 = std::min(g.ny - 1, y1 + 1) / cell;
        for (int cy = y0; cy <= y1; ++cy) {
          for (int cx = x0; cx <= x1; ++cx) {
            out.push_back(static_cast<uint32_t>(cy * cw + cx));
          }
        }
      };
      for (const Seg &sg : rn.segs) {
        addRect(std::min(sg.x1, sg.x2), std::min(sg.y1, sg.y2), std::max(sg.x1, sg.x2), std::max(sg.y1, sg.y2));
      }
      for (const Pin &pn : rn.net->pins) {
        addRect(pn.x, pn.y, pn.x, pn.y);
      }
      if (out.empty()) {
        addRect(0, 0, g.nx - 1, g.ny - 1); // nothing to place: everything, conservatively
      }
    };
    if (gCommuteTestIgnoreOverlap) {
      for (size_t k = nets.size(); k-- > 0;) {
        assignRound0(order[k]);
      }
    } else {
      // Part 132: a net's estimated layer-assignment work, from its 2D route
      // (read before any position runs, so no thread has touched it yet).
      std::function<double(size_t)> laWork = [&](size_t k) {
        const RoutedNet &rn = nets[order[k]];
        double w = 1.0 + static_cast<double>(rn.net->pins.size());
        for (const Seg &sg : rn.segs) {
          if (sg.l1 == sg.l2) {
            w += std::abs(sg.x2 - sg.x1) + std::abs(sg.y2 - sg.y1);
          }
        }
        return w;
      };
      size_t edges = runCommutingDagFn(nets.size(), static_cast<size_t>(cw) * ch, stripCells, gThreads,
                                       [&](size_t k) { assignRound0(order[k]); }, gLaCrit ? &laWork : nullptr);
      round0Work = ", " + std::to_string(gThreads) + " threads, " + std::to_string(edges) + " dependencies";
    }
  }

  laLap("round 0 (graph build and run)");
}

// negotiateViaAssignment, part 6: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void negotiateViaAssignmentPart6(T0 &nets, T1 &laTrace, T2 &usesTreeDP, T3 &laFailTree, T4 &laFailDp, T5 &laFailNames, T6 &laPhase) {
  { // Part 213: nets whose tree or DP failed take the greedy per-segment path and are never revisited -- count them
    size_t greedy = 0, greedyWire = 0;
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!usesTreeDP[i] && nets[i].net && nets[i].net->pins.size() >= 2) {
        bool wire = false;
        for (const Seg &sg : nets[i].segs) {
          wire = wire || (sg.l1 == sg.l2 && (sg.x1 != sg.x2 || sg.y1 != sg.y2));
        }
        greedy += 1;
        greedyWire += wire;
      }
    }
    std::cerr << "layer assignment round 0: " << greedyWire << " nets with wire took the greedy per-segment path ("
              << greedy << " without a tree DP in all; tree build failed " << laFailTree.load() << ", DP failed "
              << laFailDp.load() << ")";
    for (const std::string &nm : laFailNames) {
      std::cerr << (&nm == &laFailNames.front() ? ": " : ", ") << nm;
    }
    std::cerr << "\n";
  }
  if (gTimingTree.on()) { // Part 227 (e2e_settings.py reads this line)
    std::cerr << "layer assignment round 0: path-aware timing rows on " << gTimingTree.used.load() << " net trees, "
              << gTimingTree.fellBack.load() << " fell back to the net's row (driver or a sink off the tree)\n";
  }
  if (laTrace) { // Part 132: where round 0's per-net time goes, all nets and nets >= 10 ms
    double all[3] = {0, 0, 0}, big[3] = {0, 0, 0};
    size_t nBig = 0;
    for (const auto &ph : laPhase) {
      const double tot = ph[0] + ph[1] + ph[2];
      for (int k = 0; k < 3; ++k) {
        all[k] += ph[k];
      }
      if (tot >= 1e-2) {
        ++nBig;
        for (int k = 0; k < 3; ++k) {
          big[k] += ph[k];
        }
      }
    }
    std::cerr << "layer assignment timing: round 0 per net -- tree " << all[0] << " s, dynamic program " << all[1]
              << " s, commit " << all[2] << " s; nets >= 10 ms (" << nBig << "): tree " << big[0] << " s, dynamic program "
              << big[1] << " s, commit " << big[2] << " s\n";
  }
}

// negotiateViaAssignment, part 7: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6> void negotiateViaAssignmentPart7(T0 &g, T1 &nets, T2 &rep, T3 &ru, T4 &rvu, T5 &viaCap, T6 &trace) {
  rep.bestOverflow = totalRealOverflow(g, ru, rvu, viaCap, /*includeVia=*/false);
  rep.bestRound = 0;
  rep.roundsRun = 1;
  if (trace) {
    std::cerr << "round 0: overflow " << rep.bestOverflow << "\n";
  }
  memTrace("layer assignment round 0", &nets);
}

// negotiateViaAssignment, part 8: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void negotiateViaAssignmentPart8(T0 &nets, T1 &laTrace, T2 &laLap, T3 &round0Work, T4 &stageObjective) {
  laLap("overflow count");
  if (gStages.on && laTrace) {
    double obj = stageObjective();
    laLap("stage objective (score)");
    (void)obj;
  }
  if (gStages.on) {
    gStages.mark("layer assignment, round 0", &nets, -1, stageObjective(),
                 std::to_string(nets.size()) + " nets" + round0Work);
  }
}

// negotiateViaAssignmentLambdaFrame3D: the body of the helper frame3D of negotiateViaAssignment.
template <class T0, class T1, class T2> auto negotiateViaAssignmentLambdaFrame3D(T0 &g, T1 &ru, T2 &rvu, const std::string &stage, const std::string &label) {
  if (!gFrames.on) {
    return;
  }
  const size_t planeH = static_cast<size_t>(g.ny) * (g.nx - 1), planeV = static_cast<size_t>(g.ny - 1) * g.nx;
  auto sumL = [&](const auto &arr, size_t i, size_t plane) {
    long long t = 0;
    for (int l = 0; l < g.nLayers; ++l) {
      t += arr[static_cast<size_t>(l) * plane + i];
    }
    return t;
  };
  { // tier 2: vias and the mean wire layer per GCell
    const size_t n = static_cast<size_t>(g.nx) * g.ny;
    std::vector<float> via(n, 0.0f), layer(n, -1.0f);
    for (int y = 0; y < g.ny; ++y) {
      for (int x = 0; x < g.nx; ++x) {
        const size_t gi = static_cast<size_t>(y) * g.nx + x;
        long long vsum = 0;
        for (int l = 0; l + 1 < g.nLayers; ++l) {
          vsum += rvu.usage[viaIndex(g, x, y, l)];
        }
        via[gi] = static_cast<float>(vsum);
        double w = 0, wl = 0;
        for (int l = 0; l < g.nLayers; ++l) {
          double u = 0;
          if (x + 1 < g.nx) {
            u += ru.h[g.hIndex(x, y, l)];
          }
          if (y + 1 < g.ny) {
            u += ru.v[g.vIndex(x, y, l)];
          }
          w += u;
          wl += u * (l + 1);
        }
        if (w > 0) {
          layer[gi] = static_cast<float>(wl / w);
        }
      }
    }
    gFrames.setLayerInfo(g, via, layer);
  }
  gFrames.frame(g, stage, label, [&](size_t i) { return sumL(ru.h, i, planeH); },
                [&](size_t i) { return sumL(g.hcap, i, planeH); }, [&](size_t i) { return sumL(ru.v, i, planeV); },
                [&](size_t i) { return sumL(g.vcap, i, planeV); });
}

// negotiateViaAssignment, part 9: the next statements of the test
template <class T0> void negotiateViaAssignmentPart9(T0 &frame3D) {
  gFrames.prevSum.clear(); // the 3D view counts usage differently: this frame is a new baseline, not a change
  frame3D("layer assignment", "every net on its layers (from here: all layers, via demand included)");
}

// negotiateViaAssignment, part 10: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4> void negotiateViaAssignmentPart10(T0 &nets, T1 &charges, T2 &keepBest, T3 &bestCharges, T4 &bestSegs) {
  if (keepBest) {
    bestCharges = charges;
    bestSegs.resize(nets.size());
    for (size_t i = 0; i < nets.size(); ++i) {
      bestSegs[i] = nets[i].segs;
    }
  }
}

// negotiateViaAssignmentLambdaRunPattern3D: the body of the helper runPattern3D of negotiateViaAssignment.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> auto negotiateViaAssignmentLambdaRunPattern3D(T0 &g, T1 &nets, T2 &ru, T3 &rvu, T4 &viaCap, T5 &charges, T6 &usesTreeDP, T7 &order, T8 &stageObjective, T9 &frame3D) {
  if (!gScore.on && !gPattern3D.mode2008) {
    return;
  }
  Pattern3DMemo memo; // pd38route: PD38ROUTE_P3D_SKIP
  for (int pass = 0; pass < gPattern3D.passes; ++pass) {
    Pattern3DStats st = pattern3DPass(g, ru, rvu, nets, charges, usesTreeDP, order, &memo);
    if (gP3dSkip && settings::get("PD37ROUTE_BATCH_TRACE")) {
      std::cerr << "pattern 3D pass " << pass << " trace: " << st.skipped << " nets skipped (nothing changed nearby)\n";
    }
    memTrace("a pattern 3D pass", &nets);
    if (gStages.on) {
      gStages.mark("3D pattern pass " + std::to_string(pass), &nets, -1, stageObjective(),
                   std::to_string(st.accepted) + " of " + std::to_string(st.nets) + " nets rerouted");
    }
    std::cerr << "pattern 3D pass " << pass << ": " << st.accepted << " of " << st.nets << " nets rerouted, score -"
              << st.gain << ", real overflow " << totalRealOverflow(g, ru, rvu, viaCap, false) << "\n";
    if (gTimingTree.on()) { // Part 227: cumulative, layer assignment's included
      std::cerr << "pattern 3D pass " << pass << ": path-aware timing rows on " << gTimingTree.used.load()
                << " trees so far, " << gTimingTree.fellBack.load() << " fallbacks\n";
    }
    frame3D("3D pass", "pass " + std::to_string(pass) + ": " + std::to_string(st.accepted) + " nets reshaped");
    if (st.accepted == 0) {
      break;
    }
  }
}

// negotiateViaAssignment, part 11: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void negotiateViaAssignmentPart11(T0 &g, T1 &viaKnobs, T2 &wireKnobs, T3 &nthu, T4 &ru, T5 &rvu, T6 &viaCap, T7 &vp, T8 &keepWireHist, T9 &wireHist) {
  if (!nthu) {
    updateViaHistory(g, vp, rvu, viaCap, viaKnobs.step, viaKnobs.mode, viaKnobs.factor,
                     viaKnobs.streakThreshold, viaKnobs.scaleByOverflow, viaKnobs.relaxEnabled,
                     viaKnobs.ratioExponent, viaKnobs.exponentEscalation);
  }
  if (keepWireHist) {
    updateWireHistory(g, wireHist, ru, wireKnobs.step, wireKnobs.mode, wireKnobs.factor,
                      wireKnobs.streakThreshold, wireKnobs.scaleByOverflow, wireKnobs.relaxEnabled,
                      wireKnobs.ratioExponent, wireKnobs.exponentEscalation);
  }
}

// negotiateViaAssignmentPart12Case, part 1: pd3route: under kNthu only real (scored) wire overflow earns a
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17> void negotiateViaAssignmentPart12CasePart1(T0 &g, T1 &nets, T2 &viaWeight, T3 &nthu, T4 &pinRange, T5 &lp, T6 &ru, T7 &rvu, T8 &viaCap, T9 &vp, T10 &wireHistH, T11 &wireHistV, T12 &charges, T13 &trees, T14 &usesTreeDP, T15 &buildLaTree, T16 &accepted, T17 &rejected) {
  for (size_t i = 0; i < nets.size(); ++i) {
    if (!usesTreeDP[i]) {
      continue;
    }
    // pd3route: under kNthu only real (scored) wire overflow earns a
    // reroute -- via-site capacity is not scored and not in the cost.
    if (nthu ? !netOverflowedWire(g, ru, charges[i]) : !netOverflowedVia(g, ru, rvu, viaCap, charges[i])) {
      continue;
    }

    NetCharge oldCharge = charges[i];
    std::vector<Seg> oldSegs = nets[i].segs;
    // "Before" is measured over the old charge's own indices, while it
    // is still live -- kroute's own idiom (overflowOverUnion(g, usage,
    // oldCharges, oldCharges)), computed before anything is undone.
    // includeVia=false: judge this net's outcome by real (wire-only)
    // overflow, the metric gr_verify actually scores -- see
    // localOverflow's own comment for why via sites don't belong here.
    long long localBefore = localOverflow(g, ru, rvu, viaCap, oldCharge, oldCharge, false);

    undoCharge(ru, rvu, oldCharge);
    std::vector<int> edgeLayer;
    int rootLayer = 0;
    std::vector<std::pair<int, int>> nodeStackRange;
    NetCharge newCharge;
    NetTree laTree;
    std::vector<std::pair<int, int>> laPr;
    if (nthu) {
      buildLaTree(i, laTree, laPr); // the same tree round 0 built (usesTreeDP[i] says it built)
    }
    NetTree &tree = nthu ? laTree : trees[i];
    const std::vector<std::pair<int, int>> &pr0 = nthu ? laPr : pinRange[i];
    LayerBiasScope layerBias(nets[i].net); // Part 133
    TreeRowsScope treeRows(nets[i].net, tree, g.nLayers); // Part 227
    bool ok = layerAssignDP(g, ru, rvu, viaCap, lp, nets[i].net->minWidth, tree, edgeLayer,
                            rootLayer, nodeStackRange, viaWeight, &vp.hist, wireHistH, wireHistV,
                            nthu, pr0.empty() ? nullptr : &pr0);
    if (ok) {
      commitNetTree(g, ru, rvu, nets[i].net->minWidth, tree, edgeLayer, nodeStackRange,
                    nets[i], &newCharge);
      stitchPinAccessForNetChargingVias(g, rvu, nets[i], &newCharge);
      chargeViaDemand(g, ru, nets[i].segs, &newCharge);
    } else {
      // Defensive only -- this exact tree already succeeded in round 0
      // with the same viaCap, so feasibility cannot have changed;
      // restore the old charge and leave this net untouched.
      applyCharge(ru, rvu, oldCharge);
      continue;
    }

    if (gScore.on) {
      // pd33route: keep the new assignment only if it lowers the score.
      double sNew = localScore(g, ru, oldCharge, newCharge) +
                    gScore.unitVia * static_cast<double>(newCharge.rvuIdx.size());
      undoCharge(ru, rvu, newCharge);
      applyCharge(ru, rvu, oldCharge);
      double sOld = localScore(g, ru, oldCharge, newCharge) +
                    gScore.unitVia * static_cast<double>(oldCharge.rvuIdx.size());
      if (sNew < sOld - 1e-9) {
        gScore.roundGain += sOld - sNew;
        undoCharge(ru, rvu, oldCharge);
        applyCharge(ru, rvu, newCharge);
        charges[i] = std::move(newCharge);
        ++accepted;
      } else {
        nets[i].segs = std::move(oldSegs);
        ++rejected;
      }
      continue;
    }
    long long localAfter = localOverflow(g, ru, rvu, viaCap, oldCharge, newCharge, false);
    if (localAfter > localBefore) {
      undoCharge(ru, rvu, newCharge);
      applyCharge(ru, rvu, oldCharge);
      nets[i].segs = std::move(oldSegs);
      ++rejected;
    } else {
      charges[i] = std::move(newCharge);
      ++accepted;
    }
  }
}

// negotiateViaAssignmentPart12Case, part 2: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void negotiateViaAssignmentPart12CasePart2(T0 &g, T1 &rep, T2 &ru, T3 &rvu, T4 &viaCap, T5 &trace, T6 &finalOverflow, T7 &round, T8 &accepted, T9 &rejected) {
  finalOverflow = totalRealOverflow(g, ru, rvu, viaCap, /*includeVia=*/false);
  rep.roundsRun = round + 1;
  if (trace) {
    std::cerr << "round " << round << ": overflow " << finalOverflow << " (accepted "
              << accepted << ", rejected " << rejected << ")"
              << (gScore.on ? ", score -" + std::to_string(gScore.roundGain) : std::string()) << "\n";
  }
}

// negotiateViaAssignmentPart12Case, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20> void negotiateViaAssignmentPart12CasePart3(T0 &g, T1 &nets, T2 &viaKnobs, T3 &wireKnobs, T4 &rep, T5 &nthu, T6 &ru, T7 &rvu, T8 &viaCap, T9 &vp, T10 &wireAware, T11 &wireHist, T12 &charges, T13 &usesTreeDP, T14 &keepBest, T15 &bestCharges, T16 &bestSegs, T17 &sinceImprovement, T18 &finalOverflow, T19 &round, T20 &scoreProgress) {
  gScore.roundGain = 0;
  if (scoreProgress) {
    sinceImprovement = -1; // reset below (the overflow branch may add 1)
  }
  if (finalOverflow < rep.bestOverflow) {
    rep.bestOverflow = finalOverflow;
    rep.bestRound = round;
    sinceImprovement = 0;
    if (keepBest) {
      for (size_t i = 0; i < nets.size(); ++i) {
        if (usesTreeDP[i]) {
          bestCharges[i] = charges[i];
          bestSegs[i] = nets[i].segs;
        }
      }
    }
  } else {
    ++sinceImprovement;
  }
  if (!nthu) {
    updateViaHistory(g, vp, rvu, viaCap, viaKnobs.step, viaKnobs.mode, viaKnobs.factor,
                     viaKnobs.streakThreshold, viaKnobs.scaleByOverflow, viaKnobs.relaxEnabled,
                     viaKnobs.ratioExponent, viaKnobs.exponentEscalation);
  }
  if (wireAware) {
    updateWireHistory(g, wireHist, ru, wireKnobs.step, wireKnobs.mode, wireKnobs.factor,
                      wireKnobs.streakThreshold, wireKnobs.scaleByOverflow,
                      wireKnobs.relaxEnabled, wireKnobs.ratioExponent,
                      wireKnobs.exponentEscalation);
  }
}

// negotiateViaAssignmentPart12Case: the body of a loop of negotiateViaAssignmentPart12.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28> bool negotiateViaAssignmentPart12Case(T0 &g, T1 &nets, T2 &patience, T3 &viaWeight, T4 &viaKnobs, T5 &wireKnobs, T6 &rep, T7 &nthu, T8 &pinRange, T9 &lp, T10 &ru, T11 &rvu, T12 &viaCap, T13 &vp, T14 &trace, T15 &wireAware, T16 &wireHist, T17 &wireHistH, T18 &wireHistV, T19 &charges, T20 &trees, T21 &usesTreeDP, T22 &buildLaTree, T23 &keepBest, T24 &bestCharges, T25 &bestSegs, T26 &sinceImprovement, T27 &finalOverflow, T28 &round) {
  int accepted = 0, rejected = 0;
  negotiateViaAssignmentPart12CasePart1(g, nets, viaWeight, nthu, pinRange, lp, ru, rvu, viaCap, vp, wireHistH, wireHistV, charges, trees, usesTreeDP, buildLaTree, accepted, rejected);
  negotiateViaAssignmentPart12CasePart2(g, rep, ru, rvu, viaCap, trace, finalOverflow, round, accepted, rejected);
  const bool scoreProgress = gScore.on && gScore.roundGain > 1e-6;
  negotiateViaAssignmentPart12CasePart3(g, nets, viaKnobs, wireKnobs, rep, nthu, ru, rvu, viaCap, vp, wireAware, wireHist, charges, usesTreeDP, keepBest, bestCharges, bestSegs, sinceImprovement, finalOverflow, round, scoreProgress);
  if (finalOverflow == 0) {
    rep.convergedToZero = true;
    return true;
  }
  if (accepted == 0) {
    rep.stalled = true;
    return true;
  }
  if (sinceImprovement >= patience) {
    rep.stalled = true;
    return true;
  }
  return false;
}

// negotiateViaAssignment, part 12: pd3route: under kNthu only real (scored) wire overflow earns a
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11, class T12, class T13, class T14, class T15, class T16, class T17, class T18, class T19, class T20, class T21, class T22, class T23, class T24, class T25, class T26, class T27, class T28> void negotiateViaAssignmentPart12(T0 &g, T1 &nets, T2 &maxRounds, T3 &patience, T4 &viaWeight, T5 &viaKnobs, T6 &wireKnobs, T7 &rep, T8 &nthu, T9 &pinRange, T10 &lp, T11 &ru, T12 &rvu, T13 &viaCap, T14 &vp, T15 &trace, T16 &wireAware, T17 &wireHist, T18 &wireHistH, T19 &wireHistV, T20 &charges, T21 &trees, T22 &usesTreeDP, T23 &buildLaTree, T24 &keepBest, T25 &bestCharges, T26 &bestSegs, T27 &sinceImprovement, T28 &finalOverflow) {
  for (int round = 1; round <= maxRounds; ++round) {
    if (negotiateViaAssignmentPart12Case(g, nets, patience, viaWeight, viaKnobs, wireKnobs, rep, nthu, pinRange, lp, ru, rvu, viaCap, vp, trace, wireAware, wireHist, wireHistH, wireHistV, charges, trees, usesTreeDP, buildLaTree, keepBest, bestCharges, bestSegs, sinceImprovement, finalOverflow, round)) {
      break;
    }
  }
}

// negotiateViaAssignment, part 13: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9, class T10, class T11> void negotiateViaAssignmentPart13(T0 &nets, T1 &rep, T2 &ru, T3 &rvu, T4 &charges, T5 &usesTreeDP, T6 &stageObjective, T7 &keepBest, T8 &bestCharges, T9 &bestSegs, T10 &runPattern3D, T11 &finalOverflow) {
  if (rep.bestRound >= 0 && rep.bestOverflow < finalOverflow && keepBest) {
    for (size_t i = 0; i < nets.size(); ++i) {
      if (!usesTreeDP[i]) {
        continue;
      }
      undoCharge(ru, rvu, charges[i]);
      applyCharge(ru, rvu, bestCharges[i]);
      nets[i].segs = bestSegs[i];
      charges[i] = bestCharges[i];
    }
  }

  if (gStages.on && rep.roundsRun > 1) {
    gStages.mark("layer assignment, rounds 1-" + std::to_string(rep.roundsRun - 1), &nets, -1, stageObjective(),
                 rep.stalled ? "stopped: no improvement" : "round cap");
  }
  runPattern3D();
}

/// Frees net i's packed or plain 2D route (its own entry, so safe on any thread).
static void negotiateViaAssignmentFreeSegs2D(bool pack16, std::vector<std::vector<NegotiateViaAssignmentSeg16>> &segs2D16,
                                             std::vector<std::vector<Seg>> &segs2D, size_t i) {
  if (pack16) {
    std::vector<NegotiateViaAssignmentSeg16>().swap(segs2D16[i]);
  } else {
    std::vector<Seg>().swap(segs2D[i]);
  }
}

/// Part 213: counts a failed layer assignment (the tree build, or the DP on a built tree) and keeps the first few net names.
static void negotiateViaAssignmentNoteFailure(bool built, const RoutedNet &rn, std::atomic<long long> &laFailDp,
                                              std::atomic<long long> &laFailTree, std::mutex &laFailMu,
                                              std::vector<std::string> &laFailNames) {
  (built ? laFailDp : laFailTree).fetch_add(1, std::memory_order_relaxed);
  std::lock_guard<std::mutex> lk(laFailMu);
  if (laFailNames.size() < 8) {
    laFailNames.push_back(rn.net->name + (built ? " (dp)" : " (tree)"));
  }
}

/// The 2D segments of net i: as stored, or unpacked from the 16-bit form into a per-thread buffer (valid until the thread's next call).
static const std::vector<Seg> &negotiateViaAssignmentSegs2DOf(bool pack16, const std::vector<std::vector<Seg>> &segs2D,
                                                              const std::vector<std::vector<NegotiateViaAssignmentSeg16>> &segs2D16,
                                                              size_t i) {
  if (!pack16) {
    return segs2D[i];
  }
  static thread_local std::vector<Seg> unpacked; // pd37route: one per thread
  unpacked.clear();
  for (const NegotiateViaAssignmentSeg16 &q : segs2D16[i]) {
    unpacked.push_back({q.x1, q.y1, q.l1, q.x2, q.y2, q.l2});
  }
  return unpacked;
}

/// The objective the via negotiation judges a state by: the contest score when it is on, else the real wire overflow.
static double negotiateViaAssignmentObjective(const RoutingGrid &g, const RealUsage &ru, const RealViaUsage &rvu,
                                              const std::vector<int> &viaCap, const std::vector<RoutedNet> &nets) {
  return gScore.on ? routerScore(g, ru, nets)
                   : static_cast<double>(totalRealOverflow(g, ru, rvu, viaCap, /*includeVia=*/false));
}

ViaNegotiationReport negotiateViaAssignment(const RoutingGrid &g, std::vector<RoutedNet> &nets,
                                             int maxRounds = 60, int patience = 20,
                                             double viaWeight = 1.0,
                                             HistKnobs viaKnobs = HistKnobs(),
                                             HistKnobs wireKnobs = HistKnobs(),
                                             LaMode laMode = LaMode::kInherited, bool laPins = false) {
  const bool laTrace = settings::get("PD37ROUTE_BATCH_TRACE") != nullptr;
  auto laT = std::chrono::steady_clock::now();
  auto laLap = [&](const char *what) { return negotiateViaAssignmentLambdaLaLap(laTrace, laT, what); };
  negotiateViaAssignmentPart1(laTrace, laT);
  ViaNegotiationReport rep;
  const bool nthu = laMode == LaMode::kNthu;
  std::vector<std::vector<std::pair<int, int>>> pinRange(laMode == LaMode::kNthu ? 0 : nets.size());
  RealLayerPlan lp(g);
  RealUsage ru(g);
  RealViaUsage rvu(g);
  std::vector<int> viaCap = viaCapacityPerLayerPair(g);
  ViaPrices vp(g, !nthu);
  bool trace = settings::get("NV2ROUTE_TRACE") != nullptr;
  bool viaAware = true;
  negotiateViaAssignmentPart2(viaAware);
  bool wireAware = true;
  negotiateViaAssignmentPart3(wireAware);
  const bool keepWireHist = wireAware && maxRounds > 0;
  WirePrices wireHist(g, keepWireHist);
  const std::vector<double> *wireHistH = keepWireHist ? &wireHist.histH : nullptr;
  const std::vector<double> *wireHistV = keepWireHist ? &wireHist.histV : nullptr;
  std::vector<NetCharge> charges(nets.size());
  std::vector<NetTree> trees(nthu ? 0 : nets.size());
  const bool pack16 = g.nx <= 32767 && g.ny <= 32767 && g.nLayers <= 127;
  std::vector<std::vector<NegotiateViaAssignmentSeg16>> segs2D16(nthu && pack16 ? nets.size() : 0);
  std::vector<std::vector<Seg>> segs2D(nthu && !pack16 ? nets.size() : 0);
  auto keepSegs2D = [&](size_t i) { return negotiateViaAssignmentLambdaKeepSegs2D(nets, pack16, segs2D16, segs2D, i); };
  auto segs2DOf = [&](size_t i) -> const std::vector<Seg> & {
    return negotiateViaAssignmentSegs2DOf(pack16, segs2D, segs2D16, i);
  };
  std::vector<char> usesTreeDP(nets.size(), 0);
  std::atomic<long long> laFailTree{0}, laFailDp{0}; // Part 213
  std::mutex laFailMu;
  std::vector<std::string> laFailNames;
  auto buildLaTree = [&](size_t i, NetTree &t, std::vector<std::pair<int, int>> &pr) -> bool { return negotiateViaAssignmentLambdaBuildLaTree(nets, laPins, segs2DOf, i, t, pr); };
  std::vector<size_t> order(nets.size());
  negotiateViaAssignmentPart4(nets, nthu, viaAware, keepSegs2D, order);
  std::vector<std::array<float, 3>> laPhase(laTrace ? nets.size() : 0);
  auto assignRound0 = [&](size_t i) { return negotiateViaAssignmentLambdaAssignRound0(g, nets, maxRounds, viaWeight, laTrace, nthu, pinRange, lp, ru, rvu, viaCap, vp, viaAware, wireHistH, wireHistV, charges, trees, pack16, segs2D16, segs2D, usesTreeDP, laFailTree, laFailDp, laFailMu, laFailNames, buildLaTree, laPhase, i); };
  std::string round0Work;
  negotiateViaAssignmentPart5(g, nets, laLap, order, assignRound0, round0Work);
  negotiateViaAssignmentPart6(nets, laTrace, usesTreeDP, laFailTree, laFailDp, laFailNames, laPhase);
  if (!viaAware) {
    rep.roundsRun = 1;
    return rep;
  }
  negotiateViaAssignmentPart7(g, nets, rep, ru, rvu, viaCap, trace);
  auto stageObjective = [&]() { return negotiateViaAssignmentObjective(g, ru, rvu, viaCap, nets); };
  negotiateViaAssignmentPart8(nets, laTrace, laLap, round0Work, stageObjective);
  auto frame3D = [&](const std::string &stage, const std::string &label) { return negotiateViaAssignmentLambdaFrame3D(g, ru, rvu, stage, label); };
  negotiateViaAssignmentPart9(frame3D);
  const bool keepBest = !gScore.on;
  std::vector<NetCharge> bestCharges;
  std::vector<std::vector<Seg>> bestSegs;
  negotiateViaAssignmentPart10(nets, charges, keepBest, bestCharges, bestSegs);
  auto runPattern3D = [&]() { return negotiateViaAssignmentLambdaRunPattern3D(g, nets, ru, rvu, viaCap, charges, usesTreeDP, order, stageObjective, frame3D); };
  if (rep.bestOverflow == 0) {
    rep.convergedToZero = true;
    runPattern3D();
    return rep;
  }
  negotiateViaAssignmentPart11(g, viaKnobs, wireKnobs, nthu, ru, rvu, viaCap, vp, keepWireHist, wireHist);
  int sinceImprovement = 0;
  long long finalOverflow = rep.bestOverflow;
  negotiateViaAssignmentPart12(g, nets, maxRounds, patience, viaWeight, viaKnobs, wireKnobs, rep, nthu, pinRange, lp, ru, rvu, viaCap, vp, trace, wireAware, wireHist, wireHistH, wireHistV, charges, trees, usesTreeDP, buildLaTree, keepBest, bestCharges, bestSegs, sinceImprovement, finalOverflow);
  negotiateViaAssignmentPart13(nets, rep, ru, rvu, charges, usesTreeDP, stageObjective, keepBest, bestCharges, bestSegs, runPattern3D, finalOverflow);
  return rep;
}

// ---------------------------------------------------------------------------
// Output
// ---------------------------------------------------------------------------

// pd33route: the .gr text written to any stream (the 2024 path converts it
// from memory); writeSolution(path, ...) is unchanged.
void writeSolutionTo(std::ostream &out, const RoutingGrid &g, const std::vector<RoutedNet> &nets) {
  auto realX = [&](int x) { return g.llx + static_cast<long long>(x) * g.tileW; };
  auto realY = [&](int y) { return g.lly + static_cast<long long>(y) * g.tileH; };
  for (const RoutedNet &rn : nets) {
    out << rn.net->name << " " << rn.net->id << "\n";
    for (const Seg &s : rn.segs) {
      out << "(" << realX(s.x1) << "," << realY(s.y1) << "," << (s.l1 + 1) << ")-("
          << realX(s.x2) << "," << realY(s.y2) << "," << (s.l2 + 1) << ")\n";
    }
    out << "!\n";
  }
}

void writeSolution(const std::string &path, const RoutingGrid &g,
                    const std::vector<RoutedNet> &nets) {
  std::ofstream out(path);
  if (!out) {
    fail("cannot write " + path);
  }
  writeSolutionTo(out, g, nets);
}

// pd33route: the ISPD 2024 input, kept beside the Design for the mechanisms
// that need what the Design cannot hold. Null on the 2008 path.
struct G24Input {
  g24::Resources res;
  // In memory (self tests), or -- pd35route, Part 111 -- empty, with the
  // netlist streamed from netPath: once into the Design, once more when the
  // solution is written. `align` re-applies the access-point choice then.
  std::vector<g24::Net> nets;
  std::string netPath;
  bool align = false;
  size_t nNets = 0;
};
const G24Input *g24Input = nullptr;

// pd35route (memory, Part 111): reads the resources, then streams the
// netlist into `d` (its grid already built) one net at a time -- no names
// and no spare access points are kept; each net's chosen access points
// (the first, or InstantGR's rule when `align`) become its Design pins.
void readG24Streaming(const std::string &capPath, const std::string &netPath, bool align, G24Input &in,
                      Design &d) {
  // pd37route (Part 117): FastText readers -- the same values as the
  // iostream ones (self-test testFastReadersMatchIostream).
  g24::FastText cf, nf;
  if (!cf.open(capPath)) {
    fail("cannot open " + capPath);
  }
  if (!nf.open(netPath)) {
    fail("cannot open " + netPath);
  }
  std::string err;
  if (!g24::readResourcesFast(cf, in.res, err)) {
    fail("ISPD 2024 input: " + err);
  }
  in.netPath = netPath;
  in.align = align;
  d = g24::designGrid(in.res);
  g24::FastNetStream ns(nf);
  g24::Net n;
  size_t i = 0;
  // Part 216 (2026-11-24): a net whose access points break the rules is noted and reading goes on, so every such net
  // is reported; a grammar error in the file stops reading there (reported after them)
  std::vector<std::string> noted;
  size_t nNoted = 0;
  auto all = [&](const std::string &last) {
    std::string msg;
    for (const std::string &m : noted) {
      msg += (msg.empty() ? "" : "\n") + m;
    }
    if (nNoted > noted.size()) {
      msg += "\n... and " + std::to_string(nNoted - noted.size()) + " more nets with access-point problems (not listed)";
    }
    return msg + (last.empty() ? "" : (msg.empty() ? "" : "\n") + last);
  };
  while (ns.next(n, err)) {
    if (!g24::checkAccessPointsNet(in.res, n, err)) {
      if (noted.size() < gr_io::kMaxNoted) {
        noted.push_back("ISPD 2024 input: " + err);
      }
      ++nNoted;
      err.clear();
      continue;
    }
    if (align) {
      g24::chooseAccessPointsNet(n);
    }
    if (gTiming.on) { // Part 133: the net's lowest pin slack
      float lo = std::numeric_limits<float>::quiet_NaN();
      for (float v : n.timing) {
        if (v == v && !(lo <= v)) {
          lo = v;
        }
      }
      gTiming.slack.push_back(lo);
    }
    g24::appendDesignNet(d, n, i++, /*keepName=*/false);
    if (gTiming.on) { // Part 205: what the benefit weight needs (8 bytes a net)
      const std::vector<Pin> &ps = d.nets.back().pins;
      int bx0 = 0, bx1 = 0, by0 = 0, by1 = 0;
      for (size_t q = 0; q < ps.size(); ++q) {
        bx0 = q ? std::min(bx0, ps[q].x) : ps[q].x;
        bx1 = q ? std::max(bx1, ps[q].x) : ps[q].x;
        by0 = q ? std::min(by0, ps[q].y) : ps[q].y;
        by1 = q ? std::max(by1, ps[q].y) : ps[q].y;
      }
      gTiming.hpwl.push_back(static_cast<float>((bx1 - bx0) + (by1 - by0)));
      gTiming.sinks.push_back(static_cast<float>(ps.empty() ? 0 : ps.size() - 1));
    }
  }
  if (!err.empty()) {
    fail(all("ISPD 2024 input: " + err + (nNoted ? " (reading stopped here: the rest of the file was not checked)" : "")));
  }
  if (nNoted) {
    fail(all(""));
  }
  d.nets.shrink_to_fit();
  in.nNets = i;
}

// pd34route: the score-aware 2D cost's per-edge data from the 2024 input.
void buildScore2D(const g24::Resources &res, const RoutingGrid &g) {
  Score2D &s = gScore2D;
  s.wlH.assign(h2dCount(g), 0.0);
  s.wlV.assign(v2dCount(g), 0.0);
  s.capH.assign(h2dCount(g), 0.0);
  s.capV.assign(v2dCount(g), 0.0);
  s.nH.assign(h2dCount(g), 0);
  s.nV.assign(v2dCount(g), 0);
  double wsum = 0;
  int wn = 0;
  for (int z = 1; z < res.nLayers; ++z) {
    wsum += res.overflowCost[z];
    ++wn;
  }
  s.w = wn > 0 ? wsum / wn : 5.0;
  s.minWl = std::numeric_limits<double>::max();
  for (int y = 0; y < g.ny; ++y) {
    for (int x = 0; x + 1 < g.nx; ++x) {
      size_t e = g.hIndex(x, y, 0);
      s.wlH[e] = res.unitLength * static_cast<double>(res.xPitch[x]);
      s.minWl = std::min(s.minWl, s.wlH[e]);
      for (int z = 1; z < res.nLayers; ++z) {
        if (res.layers[z].dir == 0 && res.capacity(z, x, y) > 0.001) {
          s.capH[e] += res.capacity(z, x, y);
          ++s.nH[e];
        }
      }
    }
  }
  for (int y = 0; y + 1 < g.ny; ++y) {
    for (int x = 0; x < g.nx; ++x) {
      size_t e = g.vIndex(x, y, 0);
      s.wlV[e] = res.unitLength * static_cast<double>(res.yPitch[y]);
      s.minWl = std::min(s.minWl, s.wlV[e]);
      for (int z = 1; z < res.nLayers; ++z) {
        if (res.layers[z].dir == 1 && res.capacity(z, x, y) > 0.001) {
          s.capV[e] += res.capacity(z, x, y);
          ++s.nV[e];
        }
      }
    }
  }
  if (!(s.minWl > 0) || s.minWl == std::numeric_limits<double>::max()) {
    s.minWl = 1e-9; // a zero pitch: keep A* admissible (degrades to Dijkstra)
  }
}

// The routed nets as an ISPD 2024 solution file.
// pd35route (Part 111): written directly, net by net, from each routed
// net's segments (tile coordinates) -- no text round trip -- with the
// netlist streamed again from in.netPath when it is not in memory. The same
// segments, in the same order, as the old text path (g24::convertSolution).
// writeG24Solution, part 1: the next statements of the test
template <class T0> void writeG24SolutionPart1(T0 &g) {
  (void)g;
}

// writeG24Solution, part 2: the next statements of the test
template <class T0, class T1, class T2> void writeG24SolutionPart2(T0 &nets, T1 &n, T2 &routedOf) {
  for (size_t k = 0; k < nets.size(); ++k) {
    long long id = nets[k].net->id;
    if (id < 0 || static_cast<size_t>(id) >= n || routedOf[static_cast<size_t>(id)] >= 0) {
      fail("solution writer: a routed net's id is out of range or repeated");
    }
    routedOf[static_cast<size_t>(id)] = static_cast<int>(k);
  }
}

// writeG24Solution, part 3: the next statements of the test
template <class T0, class T1> void writeG24SolutionPart3(T0 &path, T1 &out) {
  if (!out) {
    fail("cannot write " + path);
  }
}

// writeG24Solution, part 4: the next statements of the test
template <class T0, class T1, class T2> void writeG24SolutionPart4(T0 &in, T1 &nf, T2 &ns) {
  if (in.nets.empty()) {
    if (!nf.open(in.netPath)) {
      fail("cannot open " + in.netPath);
    }
    ns = std::make_unique<g24::FastNetStream>(nf);
  }
}

// writeG24SolutionEarly: the early branch of writeG24Solution, which ends its run.
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7> g24::SolutionReport writeG24SolutionEarly(T0 &in, T1 &nets, T2 &n, T3 &routedOf, T4 &out, T5 &rep, T6 &ns, T7 &err) {
  // pd37route: chunks of nets read in order; access-point choice and the
  // text of each contiguous slice on the pool; slices written in order --
  // the same text. Report counters are sums.
  const size_t kChunkNets = 65536;
  std::vector<g24::Net> chunk;
  for (size_t base = 0; base < n; base += kChunkNets) {
    const size_t m = std::min(kChunkNets, n - base);
    if (ns) {
      chunk.resize(m);
      for (size_t j = 0; j < m; ++j) {
        if (!ns->next(chunk[j], err)) {
          fail("solution writer: the netlist ended early" + (err.empty() ? std::string() : ": " + err));
        }
      }
    }
    const size_t slices = std::min<size_t>(static_cast<size_t>(gThreads) * 4, m);
    std::vector<std::string> text(slices);
    std::vector<g24::SolutionReport> reps(slices);
    workerPool().run(slices, [&](size_t c) {
      size_t b0 = c * m / slices, b1 = (c + 1) * m / slices;
      std::string &o = text[c];
      std::vector<g24::Seg> sg;
      for (size_t j = b0; j < b1; ++j) {
        size_t i = base + j;
        const g24::Net *net;
        if (ns) {
          if (in.align) {
            g24::chooseAccessPointsNet(chunk[j]);
          }
          net = &chunk[j];
        } else {
          net = &in.nets[i];
        }
        sg.clear();
        if (routedOf[i] >= 0) {
          for (const Seg &q : nets[static_cast<size_t>(routedOf[i])].segs) {
            sg.push_back({std::min(q.x1, q.x2), std::min(q.y1, q.y2), std::min(q.l1, q.l2), std::max(q.x1, q.x2),
                          std::max(q.y1, q.y2), std::max(q.l1, q.l2)});
          }
        }
        g24::emitNetSolutionFast(in.res, *net, sg, o, reps[c]);
      }
    });
    for (size_t c = 0; c < slices; ++c) {
      out << text[c];
      rep.nets += reps[c].nets;
      rep.wires += reps[c].wires;
      rep.vias += reps[c].vias;
      rep.droppedZero += reps[c].droppedZero;
      rep.pinFixes += reps[c].pinFixes;
      rep.unroutedNets += reps[c].unroutedNets;
    }
  }
  out.flush();
  if (!out) {
    fail("solution writer: write failed (disk full?)");
  }
  return rep;
}

// writeG24Solution, part 5: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void writeG24SolutionPart5(T0 &in, T1 &nets, T2 &n, T3 &routedOf, T4 &out, T5 &rep, T6 &ns, T7 &streamed, T8 &err, T9 &segs) {
  for (size_t i = 0; i < n; ++i) {
    const g24::Net *net;
    if (ns) {
      if (!ns->next(streamed, err)) {
        fail("solution writer: the netlist ended early" + (err.empty() ? std::string() : ": " + err));
      }
      if (in.align) {
        g24::chooseAccessPointsNet(streamed);
      }
      net = &streamed;
    } else {
      net = &in.nets[i];
    }
    segs.clear();
    if (routedOf[i] >= 0) {
      for (const Seg &s : nets[static_cast<size_t>(routedOf[i])].segs) {
        segs.push_back({std::min(s.x1, s.x2), std::min(s.y1, s.y2), std::min(s.l1, s.l2), std::max(s.x1, s.x2),
                        std::max(s.y1, s.y2), std::max(s.l1, s.l2)});
      }
    }
    g24::emitNetSolution(in.res, *net, segs, out, rep);
  }
  out.flush();
  if (!out) {
    fail("solution writer: write failed (disk full?)");
  }
}

g24::SolutionReport writeG24Solution(const std::string &path, const G24Input &in, const RoutingGrid &g,
                                     const std::vector<RoutedNet> &nets) {
  writeG24SolutionPart1(g);
  const size_t n = in.nets.empty() ? in.nNets : in.nets.size();
  std::vector<int> routedOf(n, -1);
  writeG24SolutionPart2(nets, n, routedOf);
  std::ofstream out(path);
  writeG24SolutionPart3(path, out);
  g24::SolutionReport rep;
  g24::FastText nf; // pd37route: the fast reader (Part 117)
  std::unique_ptr<g24::FastNetStream> ns;
  writeG24SolutionPart4(in, nf, ns);
  g24::Net streamed;
  std::string err;
  std::vector<g24::Seg> segs;
  if (gThreads > 1) {
    return writeG24SolutionEarly(in, nets, n, routedOf, out, rep, ns, err);
  }
  writeG24SolutionPart5(in, nets, n, routedOf, out, rep, ns, streamed, err, segs);
  return rep;
}

// Part 213: split a net's 2D wire segments where an H and a V segment cross inside both (an "X"). buildNetTree joins
// legs only at their endpoints (and at nodes lying on a leg), so such a crossing reads as two pieces, the tree build
// fails, and the net takes layer assignment's greedy per-segment path, never revisited. Our router never writes an X;
// NTHU-Route 2.0 does (newblue3: 1679 nets, and 1324 units of real overflow on edges with room on another layer).
// A net without one is returned unchanged. Returns the number of crossings split.
size_t splitInteriorCrossings(std::vector<Seg> &segs) {
  std::vector<size_t> hs, vs;
  for (size_t i = 0; i < segs.size(); ++i) {
    const Seg &sg = segs[i];
    if (sg.l1 != sg.l2 || (sg.x1 == sg.x2 && sg.y1 == sg.y2)) {
      continue;
    }
    (sg.y1 == sg.y2 ? hs : vs).push_back(i);
  }
  if (hs.empty() || vs.empty()) {
    return 0;
  }
  std::vector<std::vector<int>> cut(segs.size()); // per segment, the interior coordinates to split at
  size_t crossings = 0;
  for (size_t a : hs) {
    const Seg &h = segs[a];
    const int hx0 = std::min(h.x1, h.x2), hx1 = std::max(h.x1, h.x2);
    for (size_t b : vs) {
      const Seg &v = segs[b];
      const int vy0 = std::min(v.y1, v.y2), vy1 = std::max(v.y1, v.y2);
      if (v.x1 > hx0 && v.x1 < hx1 && h.y1 > vy0 && h.y1 < vy1) {
        cut[a].push_back(v.x1);
        cut[b].push_back(h.y1);
        ++crossings;
      }
    }
  }
  if (!crossings) {
    return 0;
  }
  std::vector<Seg> out;
  out.reserve(segs.size() + 2 * crossings);
  for (size_t i = 0; i < segs.size(); ++i) {
    const Seg &sg = segs[i];
    if (cut[i].empty()) {
      out.push_back(sg);
      continue;
    }
    std::vector<int> &c = cut[i];
    std::sort(c.begin(), c.end());
    c.erase(std::unique(c.begin(), c.end()), c.end());
    const bool hz = sg.y1 == sg.y2;
    int lo = hz ? std::min(sg.x1, sg.x2) : std::min(sg.y1, sg.y2);
    const int hi = hz ? std::max(sg.x1, sg.x2) : std::max(sg.y1, sg.y2);
    for (int k : c) {
      out.push_back(hz ? Seg(lo, sg.y1, sg.l1, k, sg.y1, sg.l1) : Seg(sg.x1, lo, sg.l1, sg.x1, k, sg.l1));
      lo = k;
    }
    out.push_back(hz ? Seg(lo, sg.y1, sg.l1, hi, sg.y1, sg.l1) : Seg(sg.x1, lo, sg.l1, sg.x1, hi, sg.l1));
  }
  segs.swap(out);
  return crossings;
}

// pd3route: PD3ROUTE_LA_FROM=<route file> reruns layer assignment alone on
// an existing solution. Each net's segments are projected back to the 2D
// stage's form -- wire segments onto the one synthetic layer 0, vias
// dropped, real coordinates converted to tiles with the same
// floor((coord - ll) / tile) rule as the .gr reader -- which is exactly what
// the 2D stage handed layer assignment: layer assignment only ever adds a
// layer to each wire and via stacks between them. Nets are matched by id;
// an unknown id, a malformed line, or a diagonal wire fails loudly.
// readRouteAs2D, part 1: the next statements of the test
template <class T0, class T1> void readRouteAs2DPart1(T0 &path, T1 &in) {
  if (!in) {
    fail("cannot read " + path);
  }
}

// readRouteAs2D, part 2: the next statements of the test
template <class T0, class T1> void readRouteAs2DPart2(T0 &d, T1 &byId) {
  for (size_t i = 0; i < d.nets.size(); ++i) {
    byId[d.nets[i].id] = i;
  }
}

// readRouteAs2D, part 3: the next statements of the test
template <class T0, class T1, class T2, class T3, class T4, class T5, class T6, class T7, class T8, class T9> void readRouteAs2DPart3(T0 &d, T1 &in, T2 &byId, T3 &tileX, T4 &tileY, T5 &nets, T6 &line, T7 &cur, T8 &skipping, T9 &seen) {
  while (std::getline(in, line)) {
    if (line.empty()) {
      continue;
    }
    if (line[0] == '!') {
      cur = nullptr;
      skipping = false;
      continue;
    }
    if (line[0] == '(') {
      if (skipping) {
        continue;
      }
      if (!cur) {
        fail("route file: segment outside a net: " + line);
      }
      long long x1, y1, l1, x2, y2, l2;
      if (std::sscanf(line.c_str(), "(%lld,%lld,%lld)-(%lld,%lld,%lld)", &x1, &y1, &l1, &x2, &y2, &l2) != 6) {
        fail("route file: malformed segment: " + line);
      }
      if (l1 != l2) {
        continue; // a via: layer assignment rebuilds these
      }
      int a = tileX(x1), b = tileY(y1), c = tileX(x2), e = tileY(y2);
      if (a != c && b != e) {
        fail("route file: diagonal segment: " + line);
      }
      if (a == c && b == e) {
        continue;
      }
      auto key = std::make_tuple(std::min(a, c), std::min(b, e), std::max(a, c), std::max(b, e));
      if (!seen.insert(key).second) {
        continue; // the same 2D stretch on two layers -- once in 2D
      }
      cur->segs.push_back({std::get<0>(key), std::get<1>(key), 0, std::get<2>(key), std::get<3>(key), 0});
      continue;
    }
    std::istringstream hs(line);
    std::string name;
    long long id;
    if (!(hs >> name >> id)) {
      fail("route file: malformed net header: " + line);
    }
    auto it = byId.find(id);
    if (it == byId.end() && gSkippedIds.count(id)) {
      skipping = true; // Part 212: a net PD39ROUTE_SKIP_GIANT dropped
      continue;
    }
    if (it == byId.end()) {
      fail("route file: unknown net id " + std::to_string(id));
    }
    skipping = false;
    nets.emplace_back();
    cur = &nets.back();
    cur->net = &d.nets[it->second];
    seen.clear();
  }
}

// readRouteAs2D, part 4: the next statements of the test
template <class T0, class T1, class T2> void readRouteAs2DPart4(T0 &nets, T1 &crossings, T2 &netsSplit) {
  for (RoutedNet &rn : nets) {
    size_t c = splitInteriorCrossings(rn.segs);
    crossings += c;
    netsSplit += c > 0;
  }
  if (crossings) {
    std::cerr << "route file: " << crossings << " interior wire crossings split in " << netsSplit << " nets\n";
  }
}

std::vector<RoutedNet> readRouteAs2D(const Design &d, const std::string &path) {
  std::ifstream in(path);
  readRouteAs2DPart1(path, in);
  const RoutingGrid &g = d.grid;
  std::map<long long, size_t> byId;
  readRouteAs2DPart2(d, byId);
  auto tileX = [&](long long x) { return static_cast<int>((x - g.llx) / g.tileW); };
  auto tileY = [&](long long y) { return static_cast<int>((y - g.lly) / g.tileH); };
  std::vector<RoutedNet> nets;
  std::string line;
  RoutedNet *cur = nullptr;
  bool skipping = false;
  std::set<std::tuple<int, int, int, int>> seen;
  readRouteAs2DPart3(d, in, byId, tileX, tileY, nets, line, cur, skipping, seen);
  size_t crossings = 0, netsSplit = 0; // Part 213
  readRouteAs2DPart4(nets, crossings, netsSplit);
  return nets;
}

// The run (RouterRun: the command line, the settings, the inputs, the work) and the self-test, split out in R3 of the
// 2026-11-24 review (Part 216): one translation unit as before.
#include "pd39_run.h"
#include "pd39_selftest.h"

int main(int argc, char **argv) {
  std::ios::sync_with_stdio(false);

  if (argc == 2 && std::string(argv[1]) == "--selftest") {
    return selftest::run();
  }
  if (argc == 2 && std::string(argv[1]) == "--settings") { // Part 215 (2026-11-24): every setting, and what is set
    settings::print(std::cout);
    return 0;
  }
  // Part 216 (2026-11-24): the command line, every setting and the inputs are checked first, every problem reported
  RouterRun r;
  return r.run(argc, argv);
}
