# An introduction to the global router

This page explains, in plain language, what this project's router does, why anyone needs one, how real chips are
built, and what information the router is given to work from. It is written for a reader with no background in
electricity, chips or computer science. Words in *italics* have an entry in the
[Glossary](SETTINGS.md#glossary), which explains each one; on the web version of this page, each is a link.

## What the router does, in one paragraph

A computer *chip* holds millions of tiny parts that must be joined by wires. Before the chip can be made, someone has to
decide where every wire goes. There are so many wires, and so little room, that people cannot do it by hand: a
*program* has to. This project's router is the program that makes the first, rough plan. It divides the chip into a
checkerboard of small squares (*tiles*), and for every connection it decides which squares the wire passes through and
on which floor of wiring (*layer*). It tries to keep every wire short and never to squeeze more wires through a gap than
the gap can hold. A later program (*detailed routing*) then draws each wire exactly, following that plan.

## Why a router is needed

**There are too many wires to place by hand.** One of the test chips this project uses, `adaptec1`, has 219,794
connections (*nets*) to plan across a grid of 324 by 324 tiles on 6 layers. The largest test chips in the 2025 contest
have millions. A person checking one connection a second, without a break, would need about two and a half days for `adaptec1`
alone, and months for the largest.

**Space is tight.** Wires cannot overlap, and each one needs a little empty space beside it. Between any two
neighbouring tiles, only so many wires fit: that is the gap's *capacity*. If the plan sends more wires through a gap than
fit (*overflow*), the chip cannot be made as planned.

**Wires change how well the chip works.** A long wire carries a *signal* more slowly (*delay*) and uses more
electricity (*power*) every time its signal changes. If an important signal arrives late, the whole chip must run more
slowly. So the router tries to keep wires short, and to give the most important ones (*critical nets*) the shortest,
fastest paths.

**Planning first makes the exact drawing possible.** Drawing millions of exact wires at once is too big a problem to
solve directly. Splitting it in two works much better: first a rough plan of which squares and floors each wire uses
(*global routing*, this project), then the exact drawing inside each square. If the rough plan has no overflow, the
exact drawing usually succeeds. If it cannot avoid overflow, the people designing the chip find out early, while it is
still cheap to move parts around.

## How a chip is physically built

This section explains the real, physical things the router's numbers stand for.

**The bottom: switches in silicon.** A chip starts as a thin, polished disc of *silicon*, called a *wafer*, about the
size of a dinner plate; hundreds of chips are made side by side on one wafer and cut apart at the end. In the very
bottom layer of each chip, the factory builds millions or billions of *transistors*: tiny switches that turn a current
on or off, controlled by electricity instead of a finger. A few transistors joined together make a *logic gate*, which
makes a small decision about signals. Small, ready-made groups of transistors that do one job are called *standard
cells*, and they sit in neat rows across the bottom of the chip, like houses along streets.

**Above them: floors of metal wires.** On top of the transistors, the factory builds a stack of wiring floors: the
*metal layers*. Each floor is a sheet of very thin metal wires (usually copper) set in an *insulator*, a material that
does not let electricity through, so wires on one floor do not touch each other or the floors above and below. The
bottom floors have the thinnest, most tightly packed wires, for short, local connections. Higher floors have thicker,
more widely spaced wires, which carry signals further with less delay. On most floors, wires run in one direction only:
east-west on one floor, north-south on the next. To turn a corner, or to change floors, a wire goes up or down through a
*via*, a tiny metal plug between floors.

**The rules that limit space.** The factory prints wires using light shone through patterns, a process called
*lithography*. It can only print reliably if every wire is at least a certain width and at least a certain distance from
its neighbours. Wires drawn too close together could melt into each other, making a *short circuit*: a connection where
none should be. These minimum widths and spacings are why each gap between tiles has a fixed capacity: so many wires of
the allowed width, with the allowed space between them, and no more. Some areas have less room still, for example where
a large block of the chip (such as a big block of storage) already uses the floors above it. Vias take room too, and lower floors are
partly used up by the connections that bring each part's *pins* up to the wiring.

**Where the router fits in the making of a chip.** Making a chip goes through many steps. A simplified version:

1. **Describe what the chip should do**, in a special language for describing chips.
2. **Turn that description into logic gates** (*synthesis*). The result is a *netlist*: a list of every part, and of
   which pins must be joined (the *nets*).
3. **Place the parts** (*placement*): choose where each standard cell and each larger block sits on the chip.
4. **Global routing** (this project): plan which tiles and floors each net's wires use.
5. **Detailed routing**: draw every wire's exact shape, following the plan.
6. **Check everything**: that the rules are met, that every net is connected, and that signals arrive in time.
7. **Make the chip** in a factory, layer by layer on the wafer.

If step 4 or 5 cannot find room, the designers go back to step 3 and spread the parts out, which is slow and costly. A
good global router saves that trip.

## The information the router is given

The router never sees transistors, light or copper. It receives files that describe the chip as numbers. This project
works with the files from three contests (*ISPD contests*), in which teams from universities and companies route the
same test chips (*benchmarks*) and compare results.

**ISPD 2008: one file, ending in `.gr`.** It holds:

- **The grid:** how many tiles across and down, and how many layers. For `adaptec1`: 324 by 324 tiles, 6 layers.
- **The space on each layer:** how much room each gap between tiles has, for wires running each way. A layer that runs
  east-west has no room for north-south wires, so its north-south space is zero.
- **Wire size rules:** the minimum width of a wire and the minimum space between wires on each layer, so the router can
  work out how many wires fit in each gap.
- **Where the grid sits:** the position of the chip's corner and the size of one tile, in the chip's own units of
  length.
- **The nets:** for each net, its name, number, how many pins it has, and where each pin is (its position, and its
  layer).
- **Exceptions:** a list of particular gaps with less room than usual, for example over a large block.

The router writes back one file (`.route`): for each net, the list of straight wire pieces and vias it uses.

**ISPD 2024: two files, `.cap` and `.net`.** The tiles are called *GCells* here.

- **`.cap`** (the capacity file) gives the grid, the distance between neighbouring GCells (which can differ from place to
  place), each layer's name and direction, and the room on every layer in every GCell. It also gives the score's
  weights: how much one unit of wire costs, how much one via costs, and how much crowding costs on each layer.
- **`.net`** (the nets file) lists every net, and for every pin the places (*access points*) where a wire may touch it,
  each given as a layer and a GCell.

The router writes back, for each net, the wire pieces and vias it uses, in GCell positions.

**ISPD 2025: the same two files, plus timing.** Each pin in the `.net` file also carries its *slack*: how much spare
time (in seconds, usually tiny fractions of a *nanosecond*) the signal through that pin has, as estimated before routing.
A negative slack means the signal is already late. Two more files describe the chip for *OpenROAD*, the free set of chip
design programs the contest uses to measure the result: a `.def` file, the full layout of the placed parts, and an
`.sdc` file, the timing goals, such as how fast the *clock* beats. The contest's score then judges the routes on wire
length, vias, crowding, how late the latest signals arrive, and how much power the wires use. These files can be very
large: one 2025 test chip's `.net` file is about 1.9 *gigabytes*, and its `.def` file about 2.3.

## What the router gives back, and how it is judged

For every net, the router returns a list of wire pieces and vias that joins all its pins. Every contest has an official
checking program (an *evaluator*), and this project runs it on every result that counts, besides its own checker:

- every net must be fully connected (the 2024 and 2025 checkers also require every wire piece to run along its layer's
  direction);
- the score counts *overflow* first (2008), or combines wire length, vias and crowding into one number (2024), or adds
  timing and power to that (2025). Lower is better.

## How the router works, in brief

The router works in *stages*, each fixing what the one before could not:

1. **A quick first plan** (*pattern routing*): every connection tries a few simple shapes, an L or a Z.
2. **Careful searches for the hard cases** (*maze search*, the *slow tier*): connections still in crowded places search
   for any route, however twisty, that avoids the crowds.
3. **Clearing the traffic jams** (the *region stage* and *refinement*): every net through a crowded spot is taken out and
   routed again, over and over. Crowded gaps get more expensive each round (*negotiation*), so nets that can go elsewhere
   learn to.
4. **Choosing floors** (*layer assignment*): the flat plan is spread over the layers, using as few vias as possible.
5. **Tidying** (*wirelength recovery*): wires are shortened wherever that adds no crowding.
6. **For 2025, timing:** the router routes the chip several ways, has OpenROAD measure how late the signals are, and keeps
   the best (the *timing loop*).

Each stage, and how hard it tries, is controlled by *settings*: see the [settings reference](SETTINGS.md), and
[Using the router](USAGE.md) for how to run it.

## Why this project exists

The router is a research prototype. Its goal is to match or beat the best published routers on the contests' test chips,
with results that can be checked and repeated, and to try new ideas along the way. Every experiment is recorded, with
its numbers, in `HISTORY_COST_SWEEP.md`, so anyone can see what was tried, what helped, and what did not.
