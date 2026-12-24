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
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <queue>
#include <random>
#include <set>
#include <sstream>
#include <tuple>
#include <utility>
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
#include "layer_lists.h"
#include "g24_io.h"
#include "cut_bound.h" // Part 162: the forced-overflow report
#include "gpu/pattern_kernel.h"
#include "prim_length.h" // Part 290
#include "signpost.h"
#include "pd39_settings.h" // Part 215 (2026-11-24): every setting, and the checks on them

#include "pd39_parse.h" // Part 290
#include "pd39_core01.h"
#include "pd39_expmult.h" // Part 289
#include "pd39_core02.h"
#include "pd39_core03.h"
#include "pd39_core04.h"
#include "pd39_core05.h"
#include "pd39_core06.h"
#include "pd39_core07.h"
#include "pd39_core08.h"
#include "pd39_core09.h"
#include "pd39_core10.h"
#include "pd39_core11.h"
#include "pd39_core12.h"
#include "pd39_core13.h"
#include "pd39_core14.h"
#include "pd39_core15.h"
#include "pd39_core16.h"
#include "pd39_core17.h"
#include "pd39_core18.h"
#include "pd39_core19.h"
#include "pd39_core20.h"
#include "pd39_core21.h"
#include "pd39_core22.h"

// The run (RouterRun: the command line, the settings, the inputs, the work) and the self-test, split out in R3 of the
// 2026-11-24 review (Part 216): one translation unit as before.
#include "pd39_run.h"
#include "pd39_selftest.h"

/// The main program: --selftest, --settings, or a routing run.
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
