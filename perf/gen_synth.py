#!/usr/bin/env python3
"""Write a deterministic synthetic ISPD-2008-format .gr design to stdout.

The design is the same on every machine and every Python version (it uses
its own linear congruential generator, not the random module), so a timing
difference between two runs is a difference in the router, not the input.

usage: gen_synth.py [nx ny layers nets seed]
"""
import sys


class Lcg:
    """A linear congruential generator: the same numbers on every machine and every Python version."""

    def __init__(self, seed):
        """Starts from the seed."""
        self.state = seed & 0xFFFFFFFF

    def below(self, n):
        """The next pseudo-random number below n."""
        self.state = (self.state * 1103515245 + 12345) & 0xFFFFFFFF
        return (self.state >> 8) % n


def header(nx, ny, layers, nets, tile):
    """The lines before the first net."""
    cap = 8  # capacity per tile edge; a wire needs width 1 + spacing 1 = 2
    return ["grid %d %d %d" % (nx, ny, layers),
            # Odd layers (1, 3, ...) run horizontally, even layers vertically.
            "vertical capacity " + " ".join(str(0 if i % 2 == 0 else cap) for i in range(layers)),
            "horizontal capacity " + " ".join(str(cap if i % 2 == 0 else 0) for i in range(layers)),
            "minimum width " + " ".join("1" for _ in range(layers)),
            "minimum spacing " + " ".join("1" for _ in range(layers)),
            "via spacing " + " ".join("0" for _ in range(layers)),
            "0 0 %d %d" % (tile, tile),
            "num net %d" % nets]


def near_tile(rng, centre, spread, size, seen):
    """A random tile within `spread` of the centre, inside the grid; up to eight tries for one not seen yet."""
    for _ in range(8):
        tile = tuple(min(n - 1, max(0, c + rng.below(2 * spread + 1) - spread)) for c, n in zip(centre, size))
        if tile not in seen:
            break
    return tile


def net_lines(rng, i, size, tile):
    """Net i's lines: its header and its pins. Mostly short nets with a tail of long ones, like a real placement."""
    spread = 4 if rng.below(10) < 7 else (12 if rng.below(10) < 8 else 40)
    npins = 2 + rng.below(4)
    centre = rng.below(size[0]), rng.below(size[1])
    out = ["n%d %d %d 1" % (i, i, npins)]
    seen = set()
    for _ in range(npins):
        x, y = near_tile(rng, centre, spread, size, seen)
        seen.add((x, y))
        out.append("%d %d 1" % (x * tile + tile // 2, y * tile + tile // 2))
    return out


def main():
    """Writes a made-up benchmark of the size asked for."""
    given = [int(v) for v in sys.argv[1:6]]
    nx, ny, layers, nets, seed = given + [90, 90, 4, 3500, 20261011][len(given):]
    tile = 10
    rng = Lcg(seed)
    out = header(nx, ny, layers, nets, tile)
    for i in range(nets):
        out += net_lines(rng, i, (nx, ny), tile)
    out.append("0")
    sys.stdout.write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
