## Glossary

This glossary explains the words used in the settings above, in plain language. It assumes you have never studied
electricity, chips, routing or computer science. When an entry uses a word that has its own entry, that word is in
*italics*, so you can look it up too. Every special word an entry needs has an entry of its own.

### The big picture: a chip is a tiny city

A computer *chip* is a small flat square with millions of tiny parts on it. The parts must be joined by wires so they can
pass *signals* to each other. Think of the chip as a city: the parts are houses, and the wires are roads.

The router in this project is a planner. It is given a list that says "this house must be joined to these other
houses". It decides which streets each connection should use. Streets have room for only so many cars, so the planner
tries never to send more connections down a street than it can hold.

The router does this in *stages*, one after another. Each stage tries to fix what the stage before it could not. The
*settings* turn stages on or off and say how hard each one should try.

### Words about electricity and chips

**Electricity, current and charge.** Electricity is the energy that makes a chip work. It moves through wires a bit like
water through pipes. The flow of electricity is the *current*. *Charge* is the amount of electricity stored in a place,
like the amount of water in a bucket.

**Signal.** A message sent down a wire as a change in the electricity: "on" or "off", which a computer treats as 1 or 0.
Everything a chip does is done by passing signals from part to part.

**Chip and integrated circuit.** A chip is the small square that holds all the parts and wires. Its proper name is
*integrated circuit*: "circuit" because electricity runs around it in loops, and "integrated" because all the parts are
built together on one piece of material.

**Circuit.** A path that electricity can travel around. A chip is made of millions of tiny circuits.

**Logic and logic gates.** The tiny parts that make decisions. A *logic gate* looks at one or more signals and sends out a
new one, for example "on only if both of my inputs are on". Millions of gates, joined together, let a chip do
arithmetic and follow instructions. The *logic* of a chip is all its gates and how they are joined.

**Clock.** A signal that switches on and off at a steady beat, millions or billions of times a second. On each beat, the
parts of the chip take their next step together, like rowers pulling oars in time with a drum.

**Register.** A tiny storage spot on the chip that holds a signal's value (a 1 or a 0) from one *clock* beat to the next.

**Design.** One chip's plan: its list of parts, *pins* and *nets*, given to the router as *files*. The router's job is to
add the wires.

**Benchmark.** A *design* shared publicly so that everyone can test their router on the same problem and compare results.
The *ISPD contests* give sets of benchmarks.

### Words about how chips are made

**Silicon and wafer.** *Silicon* is the material chips are built on, made from purified sand. A *wafer* is a thin,
polished disc of silicon, about the size of a dinner plate. Hundreds of chips are built side by side on one wafer and cut
apart at the end.

**Transistor.** A tiny switch built into the silicon. It lets *current* through or stops it, and it is turned on or off
by electricity instead of a finger. Chips have millions or billions of them.

**Standard cell.** A small, ready-made group of *transistors* that does one simple job, such as a *logic gate* or a
*register*. Standard cells sit in neat rows across the bottom of the chip, like houses along streets.

**Insulator.** A material that does not let electricity through. The wires on each *layer* are set in an insulator, so
they touch only what they are meant to.

**Lithography.** The way a factory prints a chip's tiny shapes: light is shone through a pattern onto the wafer, a bit
like a stencil. It works only if every wire is wide enough and far enough from its neighbours, which is why each gap on
the chip can hold only so many wires.

**Short circuit.** A connection where none should be, for example two wires printed so close that they touch. It stops
the chip from working.

**Synthesis.** The step that turns a description of what a chip should do into a list of *logic gates* and other parts
that do it.

**Netlist.** The list that synthesis produces: every part of the chip, and which of their *pins* must be joined (the
*nets*).

**Placement.** The step before routing that decides where each part sits on the chip.

**Nanosecond.** A billionth of a second. A signal crossing a chip takes around a nanosecond or less.

**Gigabyte.** About a billion *bytes*: enough to hold roughly a thousand thick books of text.

### Words about the chip's wires

**Net.** One connection job: a group of *pins* that must all be joined by wire. A net with 2 pins is one wire. A net
with 10 pins is like a road network that must reach 10 houses.

**Pin.** A spot where a wire must touch a part, like the front door of a house.

**Grid, tile and GCell.** The router does not plan every tiny wire exactly. It divides the chip into a checkerboard of
small squares and plans which squares each wire passes through. The checkerboard is the *grid*. One square is a *tile*.
The ISPD 2024 and 2025 contests call a tile a *GCell* (short for "global cell").

**Edge.** The border between two tiles that sit next to each other. A wire crossing from one tile into the next uses
that edge.

**Track.** One lane on an edge. A wire uses one track, just as a car uses one lane.

**Capacity.** How many tracks an edge has: how many wires can cross it at once. Some edges have zero capacity, like a
wall with no door.

**Demand.** How many wires the plan currently sends across an edge.

**Overflow.** How far demand is over capacity: the cars that do not fit on the road. If an edge has 10 tracks and 13
wires want to cross it, its overflow is 3. *Total overflow* adds this up over the whole chip. *Max overflow* is the
worst single edge. Zero total overflow means every wire fits, which is the main goal.

**Congestion.** Crowding: places where many wires want to go at once. Overflow is the part of congestion that does not
fit.

**Hotspot.** A small area where much of the overflow sits, like a traffic jam at one busy crossroads.

**Layer and metal layer.** A chip has several floors of wiring stacked on top of each other, like a multi-storey car
park. Each floor is a *layer*, made of metal. On most layers, wires run mostly in one direction: east-west on one floor,
north-south on the next. That is the layer's *preferred direction*.

**Via.** A tiny up-and-down connection that takes a wire from one layer to the next, like a staircase between floors.
Vias cost something too: they take space and slow the signal down a little.

**Via stack.** Several vias on top of each other, taking a wire up or down more than one floor at the same spot.

**2D and 3D.** "2D" means two-dimensional (flat) and "3D" three-dimensional (with height). A *2D* plan is drawn as if the
chip had one flat floor: it says which tiles a wire passes through, not which layer. A *3D* plan also says which layer
each piece of wire uses. This router plans in 2D first, then chooses layers.

**Layer assignment.** The stage that takes the flat 2D plan and decides which floor each piece of wire goes on. It tries
to use as few vias as possible without putting more wires on a floor than that floor's tracks allow.

**Pin-aware layer assignment.** Layer assignment that also makes sure each wire's staircase (its *vias*) really reaches
the floor its pin sits on.

**Access point.** The exact spot where a wire touches a pin. In the ISPD 2024 and 2025 contests, the router must choose
one for each pin.

**Wirelength.** The total length of all the wires, counted in tiles. Shorter is better: shorter wires pass *signals*
faster and use less *power*. The ISPD 2008 contest also counts each via as one tile of wire.

**Detour.** A route longer than the shortest possible one, like driving around a traffic jam instead of straight through.

**Bend.** A place where a wire turns a corner. Fewer bends usually means a simpler wire.

**Giant net.** A net with more than 1000 pins. The ISPD 2008 contest does not require them to be routed, so this router
can leave them out (`PD39ROUTE_SKIP_GIANT`).

### Words about finding a route

**Route.** The path one net's wire takes across the tiles.

**Routing and router.** *Routing* is finding routes for all the nets. A *router* is a *program* that does it.

**Global routing.** Routing at the tile level: choosing which tiles and layers each wire passes through, but not its
exact position inside each tile. That is what this router does.

**Detailed routing.** The step after global routing, done by another program: it draws every wire's exact position
inside each tile.

**Cost.** A score the router gives a possible route: lower is better. Length adds cost. Crossing a crowded edge adds a
lot more. The router looks for the cheapest route, like a map app looking for the quickest way, not just the shortest.

**Price.** The extra cost an edge charges for being used. Crowded edges get expensive, so wires learn to go around them,
the way a toll road gets fewer cars when its toll goes up.

**Pattern routing.** A fast way to route a wire between two pins: only try a few simple shapes. An *L shape* has one
corner. A *Z shape* has two corners. It is quick, but it can miss good routes that wiggle more.

**Pattern stage, batched pattern stage.** The first stage. Every net gets a pattern route, over several *rounds*.
*Batched* means many nets are handled together in groups (*batches*) so the computer can work on several at once.

**3D pattern passes.** Extra rounds of pattern routing after layer assignment, done in 3D, which choose layers and shapes
together (ISPD 2024 and 2025).

**Maze search (maze routing).** A slower but much more careful way to route. Starting from one end, it spreads out tile
by tile, like water filling a maze, keeping track of the cheapest way to reach each tile, until it reaches the other end.
It can find any route, even a twisty one, that the simple shapes miss.

**A\* search ("A-star").** A smarter maze search. It also makes a guess of how far each tile still is from the goal, and
it explores the most promising tiles first, like walking towards a mountain you can see instead of wandering in every
direction. The guess is never too high, so A\* still finds the cheapest route; it just gets there with less work.

**Heuristic.** That guess: a quick, safe *estimate* that helps a search decide where to look first.

**Two-ended search.** A maze search that starts from both ends at once and stops when the two waves meet, like two
people digging a tunnel from opposite sides (`PD39ROUTE_SEARCH_BIDIR`).

**Search box and margin.** A search does not look at the whole chip, only inside a rectangle around the net's pins. The
*margin* is how many extra tiles the rectangle reaches past the pins. A bigger margin allows longer detours but takes
more work. *Box growth* makes the margin bigger, round after round, for nets that are still stuck.

**Expansions ("pops").** The tiles a search looks at, one by one. Counting them measures how much work a search did.

**Heap.** A sorted pile the search keeps, so it can always pick the next most promising tile quickly.

**Tree.** The shape of a net's wiring when it joins many pins: like a tree, it branches but never loops back on itself.

**Steiner tree.** The shortest way to join three or more pins with wire. It may add extra meeting points (*Steiner
points*), like a road junction in the middle of a field that makes all the roads shorter. Named after the mathematician
Jakob Steiner.

**Minimum spanning tree (MST).** A simpler way to join many pins: keep joining the two closest pieces that are not yet
joined, until everything is joined. It is easy to work out, but usually a little longer than a Steiner tree.

**Exact Steiner solve (Dreyfus-Wagner).** A method that finds the truly shortest Steiner tree, named after the two people
who published it in 1971, Stuart Dreyfus and Robert Wagner. It is very slow for big nets, so it is used only on small
ones (`FR4ROUTE_EXACT_MAX_PINS`).

**Topology.** The overall shape of a net's tree: which pins join to which, before the exact roads are drawn.

**MSMV maze growth ("multi-source, multi-target").** A way to route a net with many pins. Every tile the net's wire
already reaches becomes a starting point, and every pin not yet reached is a goal. One search then finds the cheapest
next connection, wherever it attaches. It is like a growing tree that can sprout a new branch from any part of itself.

**Piece (2-pin piece).** A net's tree is cut into simple pieces, each joining two points. Rerouting one piece is cheaper
than rerouting the whole net.

**Tree rebuild.** Throw away a net's whole tree and build a new, shorter one, keeping only changes that do not add
overflow.

### Words about how the router works through a design

**Stage.** One big step of the router's work, such as the pattern stage or layer assignment. Stages run one after
another.

**Pass.** One trip through a list of nets, doing the same job to each.

**Round and iteration.** One pass of a stage over the nets that need work. Stages repeat in rounds until things stop
getting better or a limit is reached. *Iteration* is another word for a round.

**Run.** One time the router is started on one design, from beginning to end.

**Flow.** The full recipe for routing a design: which programs run, in what order, with which settings. The project has
one *standard flow* for each contest.

**Standard configuration.** The settings files the standard flows use (`gr/standard.env` and the files added after it).
New experiments start from it.

### Words about sharing crowded space

**Rip-up and reroute.** Take a wire out ("rip it up") and find it a new route, now that the router knows where the crowds
are. Done over and over, it slowly untangles traffic jams.

**Negotiation (negotiated congestion).** Nets "negotiate" for crowded edges through prices. When too many nets want the
same edge, its price goes up, and the nets that can most easily go elsewhere move away first. Round after round, each net
ends up where it is needed most.

**History cost.** An extra price that remembers how long an edge has been crowded. An edge crowded for many rounds keeps
a higher price, even when it is briefly not crowded, so nets do not rush back and jam it again. Its modes (additive,
multiplicative or ratio, see *Additive, multiplicative and ratio growth*) are different ways the memory grows each round. An
*exponent* says how quickly it grows. A *streak* is how many crowded rounds in a row must happen before it grows.

**LIFO relaxation.** A way to let history cost shrink again. Each time history grows, the router writes it down on a pile.
When the edge has been clear for a while, it removes the most recent growth first ("last in, first out", LIFO), so a
street that recovered can slowly become cheap again.

**Present-demand cost.** A price set only by how crowded an edge is right now. It rises as an edge fills up and falls as
soon as nets leave. Combined with history cost, it is how the best routers in the ISPD contests negotiate.

**Price step (epsilon) and threshold.** In the older pricing, *epsilon* (a Greek letter, ε) says how fast prices rise each
round. The *threshold* says how crowded an edge must be before its price changes.

**Price curve exponent.** How steeply the price rises as an edge fills up. A higher *exponent* keeps edges cheap while
there is room, then makes them very expensive near full.

**Wirelength floor.** The smallest cost any step of a route may have. It stops the router from treating long detours as
free when prices are low.

**Over-capacity cost and its slack.** In some stages, how crowded an edge counts as: demand is capped a little above
capacity, so an edge that is already badly overfull does not look endlessly worse than one that is just overfull. Here
*slack* means how far above capacity the cap sits. (This is a different "slack" from the timing word, *Slack*, below.)

**Lagrangian multiplier.** A price that keeps growing on an edge, round after round, for as long as the edge stays over
capacity; the *step* says how fast. Named after the mathematician Joseph-Louis Lagrange. It works like a fine that grows
every day you park in the wrong place, until you move.

**Virtual capacity.** Pretending some edges have fewer tracks than they really do. Near a hotspot, the router acts as if
edges are a little more full, so nets stop crowding into spaces that are full but not yet over (`PD22ROUTE_VCAP`).

**Cheap tier, slow tier and escalation.** The router routes every net the quick way first (the cheap, or *fast*, tier). Only nets
still in trouble are sent to the careful, slower maze search (the *slow tier*). Moving a net up like this is called
*escalation*. Once a net is escalated, it stays in the slow tier.

**Acceptance rule: keep or revert.** After rerouting a net, should the router always keep the new route ("keep"), or put
the old one back if the new one made overflow worse ("revert")? Which works better depends on the pricing method.

**Region stage.** A late stage that works only on hotspots. It rips up every net passing through a hotspot and reroutes
them all, with growing search boxes, until the jam clears or the stage stops.

**Refinement.** A late stage that tidies up: it reroutes pieces that still overflow, one by one, with bigger and bigger
search boxes.

**Annealing.** In refinement, sometimes accepting a slightly worse route on purpose, so the router does not get stuck. It
accepts fewer bad moves as time goes on, the way hot metal settles as it cools (the name comes from metalworking).

**Eviction.** Before refinement starts, the nets blocking a stuck net's best route are moved somewhere else, to make room
for it, like asking parked cars to move so a fire engine can pass.

**Shift.** Before refinement starts, some nets that use a full lane right next to a jam are moved one or two lanes
sideways, where there is room, with a small U-shaped detour. Overflow does not change, but this frees space beside the
jam for refinement to use.

**Cooldown and damping.** Two ways to stop nets in the region stage from bouncing back and forth between two spots.
*Cooldown*: a net that was just rerouted sits out the next few rounds. *Damping*: a net's own current route is made a
little cheaper for it, so it moves only to a clearly better one.

**Wall bound.** A better *heuristic* for the region stage's searches. It can "see" a wall of crowded edges that every
route must cross, and adds its cost to the guess, so the search wastes less time exploring the wrong side. It still
finds the cheapest route.

**Box evidence.** A check that proves whether the edge of the search box actually stopped a search from finding a
cheaper route. The box grows only when that proof says a bigger box could help.

**Detour reclaim.** A pass that looks for nets with much longer routes than they need, and reroutes them under fresh
prices to win back wire length.

**Fallback (paths A and B).** Two ways of finishing a design. *Path A* is the usual way. *Path B* adds the detour
reclaim. The router keeps path B's result only if it is not worse on overflow.

**Late-stage portfolio and variants.** Run the last stages several ways at once, each with slightly different settings
(each way is a *variant*), and keep the best result. *Speculative* means the variants start beside path A and are
cancelled if path A already ends well. *Delay* means the variants wait a while first, so quick designs never start them.

**Wirelength recovery.** A final pass that makes wires shorter and removes bends, but only where that adds no overflow.

**Via negotiation.** Negotiation for vias: a staircase spot that many wires want gets more expensive.

**Forced overflow and cut bound.** A *cut* is a line across the chip. If the wires that must cross a line need more
tracks than the line has, some overflow is *forced*: no router could avoid it. Counting this shows how close a result is
to the best possible.

### Words about when to stop

**Plateau stop.** Stop a stage when it has not got better for a while. A *plateau* is flat ground: no more climbing. The
*window* is how many rounds to look back. The *gain* is how much better counts as "better". The *floor* is a level of
overflow below which the stop does not act.

**Work-gated stop.** Stop a stage when it has spent a lot of work (counted in *expansions* or reroutes) without getting
better.

**Early stop (abort).** Stop a region stage after a set number of rounds if it never beat where it started. Such a stage
would have returned its starting point anyway.

**Stop at.** Stop the slow tier as soon as overflow drops below a set number, because the later stages are better at
finishing the job (`PD9ROUTE_STOP_AT`).

### Words about computers and programs

**Program.** A list of instructions a computer follows, step by step. The router is a program.

**Source code.** The instructions of a program as people write them, in a language like C++ or Python, before they are
turned into the form the computer runs. *Building* a program means turning its source code into that form.

**File.** A named piece of saved information on a computer, like a document in a folder. Designs, routes and settings are
all kept in files.

**Data.** Information a program works with, such as the list of nets or the price of every edge.

**Byte.** The smallest amount of information a computer usually handles: enough to store one letter, like "a".

**Processor (CPU).** The part of a computer that follows a program's instructions. CPU means "central processing unit".

**Core.** One worker inside a processor. A processor with 8 cores can follow 8 lists of instructions at the same time.

**Thread.** One line of work a program gives to a core. A router using 8 threads can do 8 jobs at once, like 8 cooks in a
kitchen.

**Memory.** The computer's short-term space for the data a program is working with right now. A very big design needs a
lot of memory.

**Graph.** In computing, a drawing of dots joined by lines (or arrows), used to show how things are connected. It is not
the same as a chart of numbers.

**Log.** A file where a program writes down what it is doing as it runs, like a diary, so people can check it later.

**Terminal.** A window where a person types commands for the computer to run.

**Launcher.** A small program whose job is to start another program (here, the router) with the right files and
settings.

**Environment variable.** A name with a value, like `VROUTE_SLOW_ROUNDS=150`, that a program can read when it starts.
The router's settings are environment variables.

**Hash (SHA-256).** A long code worked out from a file's contents, like a fingerprint. If even one letter of the file
changes, the code changes completely. SHA-256 is the name of one way of working it out.

**Profiler (Instruments).** A tool that watches a program while it runs and reports where its time goes. *Instruments* is
the profiler that comes with Apple's Mac computers.

**Random, seed and shuffle.** *Random* means chosen by chance, like rolling dice. Computers use pretend-random numbers that
come from a starting number, the *seed*. The same seed always gives the same order, so a *shuffled* run can be repeated
exactly.

**Low-memory mode.** Saving computer memory on very big designs, by keeping some data in a more compact form.

**GPU, Metal and CUDA.** A GPU ("graphics processing unit") is the part of a computer that draws pictures on the screen.
It has thousands of small workers, good at doing the same simple job many times. A *graphics card* is a board that holds
a GPU. *Metal* (on Apple computers) and *CUDA* (on NVIDIA graphics cards) are ways to give a GPU instructions. This router
can run its pattern stage on a GPU, with results exactly the same as on the CPU.

**Batch.** A group of nets handled together, often by several threads at once.

**Spread (round-robin over tiles).** Nets next to each other often want the same streets. To avoid collisions, the router
deals nets into batches the way cards are dealt around a table ("round-robin"), taking them from different parts of the
chip in turn.

**Dependency graph (DAG).** A *graph* of which jobs must wait for which other jobs. Two batches that touch the same tiles
must not run at the same time. Jobs that touch different tiles can. *DAG* stands for "directed acyclic graph": a graph
whose arrows never lead in a loop back to where they started.

**Conflict.** Two nets searched at the same time that both want the same space. The router keeps the route of the one
that comes first in its list, and searches the other one again.

**Biggest first (LPT).** Start the biggest jobs first, so no one waits at the end for one huge job (LPT means "longest
processing time first").

**Deterministic and byte-identical.** *Deterministic* means the same input and settings always give the same result.
*Byte-identical* means two result files are exactly equal, down to every *byte*.

**Trace, dump, frames, signposts.** Settings that only write extra information about what the router is doing: lines of
text in its *log* (*trace*), raw numbers (*dump*), pictures of congestion (*frames*), or markers for the *profiler*
(*signposts*). They never change the routes.

### Words about numbers

**Formula.** A rule for working out a number from other numbers, like "area = length × width".

**Estimate.** A careful guess at a number that is hard to know exactly.

**Additive, multiplicative and ratio growth.** Three ways a number can grow each round. *Additive*: add the same amount each time
(2, 4, 6, 8). *Multiplicative* ("mult"): multiply by the same amount each time (2, 4, 8, 16), which grows much faster.
*Ratio*: grow by an amount that depends on how one number compares with another, such as demand compared with capacity.

**Exponent.** A small raised number saying how many times to multiply a number by itself: 2⁵ means 2 × 2 × 2 × 2 × 2 =
32. A bigger exponent makes a number grow much faster.

**Multiplier.** A number that another number is multiplied by, to make it bigger or smaller. A multiplier of 2 doubles;
0.5 halves.

**Percentile.** A way of ranking. The 99th percentile of a list of numbers is the value that 99 out of every 100 of them
are at or below.

### Words about timing and power (the ISPD 2025 contest)

**ISPD contests (2008, 2024, 2025).** Contests run by the International Symposium on Physical Design (a yearly meeting
where researchers share their work on building chips). Teams route the same benchmarks, and the results are scored the
same way for everyone. This router handles three of the contests' *file formats*. The 2008 contest scores overflow first,
then wirelength. The 2024 contest scores wirelength, vias and crowding together, with its own *formula*. The 2025 contest
adds timing and power to that.

**File format.** The agreed way information is laid out inside a file, so that different programs can read it.

**Score and evaluator.** The *score* is the contest's number for how good a result is; lower is better. The *evaluator*
is the contest's own program that works it out, so everyone is judged the same way.

**OpenROAD.** A free set of programs for designing chips. The 2025 contest uses it to measure timing and power.

**Timing and delay.** A *signal* takes a tiny amount of time to travel down a wire: its *delay*. Long wires are slower. A
chip works only if every signal arrives in time, before the next beat of the chip's *clock*.

**Timing path.** The trip a signal makes from one *register* (or an input of the chip), through *logic gates* and
wires, to the next register (or an output of the chip). It must finish within one clock beat.

**Endpoint.** The place where a *timing path* ends and its arrival time is checked: a *register*, or an output of the
chip.

**Slack.** How much spare time a signal has when it reaches its *endpoint*. Positive slack: it arrives early, all good.
Negative slack: it arrives too late, a problem.

**WNS and TNS.** *WNS* ("worst negative slack") is the latest any signal arrives: the biggest negative slack. *TNS*
("total negative slack") adds up the negative slack of every endpoint.

**Critical net.** A net on a timing path whose signals are late or nearly late. These nets most need short, fast routes.

**Driver and sink.** On a net, the *driver* is the pin that sends the signal. The *sinks* are the pins that receive it.

**Timing classes.** Nets sorted into a few groups by how late their signals are: very late, a bit late, nearly late.
Using a few groups instead of an exact number for every net keeps the router steady, because early *estimates* of
slack are rough.

**Timing strength (k1, k2, k3, K).** How much extra the router charges a critical net for each tile of wire, by class.
Higher strength pushes a critical net harder onto short, fast routes. *K* is the strength used in the Elmore stage.

**Resistance and capacitance.** Two electrical properties of a wire. *Resistance* is how hard it is for *current* to
flow, like a narrow pipe. *Capacitance* is how much *charge* the wire must fill up with before its signal changes, like a
bucket that must fill before the water reaches the top. Together they set a wire's delay. Upper metal layers are
thicker, so their wires have less resistance.

**Elmore delay.** A simple *formula*, named after William Elmore, who published it in 1948. It *estimates* a signal's
delay through a *tree* of wires: for each piece of wire, its resistance times all the capacitance beyond it (further
from the driver, which the current through that piece must fill), all added up. It is quick to work out and close enough
to guide the router.

**Elmore stage and timing rows.** A late step of the 2025 flow. It uses Elmore delay to work out, for each critical net,
how much each layer would slow it down, and gives the router a list of those prices: one *row* per net
(`PD39ROUTE_TIMING_ROWS`).

**Path-aware tree (timing tree).** A finer version of timing rows: a separate price for each branch of a net's tree,
depending on which sinks lie beyond that branch and how late they are (`PD39ROUTE_TIMING_TREE`).

**Gradient (arc gradient).** A measure of how much the contest score would improve if one net became a little faster.
The router works it out backwards from the late *endpoints*, through the chip's *logic*, and uses it to decide which
nets deserve the most help. An *arc* is one step of a timing path, from one pin to the next.

**Power and switching activity.** *Power* is how much electricity the chip uses each second. Every time a signal
changes, filling the wire with charge uses a little. *Switching activity* is how often a net's signal changes. Busy
nets use more power, so the router gives them more reason to stay short. Nets that never change cost almost no power.

**Power term (kp).** The part of the cost that charges each net for the power its wire would use. *kp* is its strength.
The *power multiplier* scales it per net, by switching activity (`PD39ROUTE_POWER_MULT`).

**Timing loop.** The 2025 flow (`gr/timing_loop.py`). It routes the design several ways, measures each result's timing
with OpenROAD, and keeps the best. *Refinement rounds* re-measure the best route and re-sort the nets into classes.

### Words about settings themselves

**Setting.** A named switch or dial that changes how the router works, such as `VROUTE_SLOW_ROUNDS=150`. Each one is an
*environment variable*.

**Settings file.** A text file (`gr/*.env`) with one setting per line. The standard flows stack several files, one after
another.

**Override.** A line in a later settings file, written `override NAME=value`, that deliberately changes a value an
earlier file set. Without the word `override`, changing an earlier value is an error, so values never change by accident.

**Seal.** A list of the settings a *launcher* meant to give the router. The router stops if it sees any other setting, so
a leftover setting in your *terminal* can never sneak into a run.

**Ignored setting.** A setting that is set but cannot do anything in this run, for example because the stage it belongs
to is switched off. The router writes `setting ignored:` in its *log*, so you know.

**Record line.** A line every launch writes (`record: router ...`), naming the exact router program (by its *hash*), the
*source code* it was built from, and every setting used, so any result can be traced back to exactly how it was made.

**Flag, int, real, list, text, file.** The kinds of values a setting takes (see "Kinds" above). For example, a *flag* is
0 (off) or 1 (on), an *int* is a whole number, and a *real* is a number that may have a decimal point, like 0.25.
