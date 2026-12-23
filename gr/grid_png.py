#!/usr/bin/env python3
"""grid_png.py -- top view of a grmap .grid file as a PNG, one pixel per tile (north up).

    python3 gr/grid_png.py <in.grid> <out.png> [--palette classic|amber] [--scale N]
    python3 gr/grid_png.py --selftest

An analysis picture, not a router tool. Colors are grview's (gr/gpu/grview.mm): "classic" is grmap's
classes (violet, blue, green, yellow, orange, red, grey); "amber" (2026-12-13, the user) runs violet
to deep amber with no green: deep violet <= 25%, violet 25-50%, blue 50-75%, yellow 75-90%, amber
90-99%, deep amber exactly full, red over capacity, grey blocked. Standard library only.
"""
import struct
import sys
import zlib

CLASSIC = [(128, 64, 200), (40, 100, 230), (40, 170, 70), (240, 210, 40), (245, 130, 30), (215, 30, 30),
           (60, 60, 60)]
AMBER = [(70, 25, 125), (140, 80, 205), (45, 95, 225), (245, 215, 45), (255, 170, 0), (185, 100, 0),
         (215, 30, 30), (60, 60, 60)]


def color(palette, cls, ratio):
    """The colour of a tile, from its class and ratio."""
    if palette != "amber":
        return CLASSIC[cls]
    if cls == 0:
        return AMBER[0 if ratio <= 0.25 else 1]
    return AMBER[cls + 1]


def read_grid(path):
    """Reads a grmap grid file: its size, ratios and classes."""
    with open(path, "rb") as f:
        data = f.read()
    magic = data[:8]
    if magic[:6] not in (b"GRMAP1", b"GRMAP2"):
        raise ValueError(path + ": not a grmap grid")
    nx, ny = struct.unpack_from("<ii", data, 8)
    n = nx * ny
    off = 16
    if nx <= 0 or ny <= 0 or len(data) < off + 5 * n:
        raise ValueError(path + ": truncated")
    ratio = struct.unpack_from("<%df" % n, data, off)
    cls = data[off + 4 * n: off + 5 * n]
    if max(cls) > 6:
        raise ValueError(path + ": class out of range")
    return nx, ny, ratio, cls


def png(width, height, rows):
    """A PNG image from rows of RGB bytes."""
    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(tag, body):
        """One PNG chunk: length, tag, body and checksum."""
        c = tag + body
        return struct.pack(">I", len(body)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def render(nx, ny, ratio, cls, palette="classic", scale=1):
    """The grid drawn as a PNG, `scale` pixels per tile, north up."""
    rows = []
    for y in range(ny - 1, -1, -1):  # row 0 is the bottom: north up
        line = bytearray()
        for x in range(nx):
            i = y * nx + x
            line += bytes(color(palette, cls[i], ratio[i])) * scale
        rows.extend([bytes(line)] * scale)
    return png(nx * scale, ny * scale, rows)


def selftest():
    """The self test: the colours and the image of a small grid."""
    ok = True

    def check(c, what):
        """Prints one check's result and notes a failure."""
        nonlocal ok
        print(("  ok   " if c else "  FAIL ") + what)
        ok = ok and c

    nx, ny = 3, 2
    ratio = [0.1, 0.4, 0.6, 0.8, 0.95, 1.0]
    cls = bytes([0, 0, 1, 2, 3, 4])
    cols = [color("amber", cls[i], ratio[i]) for i in range(6)]
    check(all(not (g > r and g > b) for r, g, b in cols), "amber: no tile has green as its strongest channel")
    check(cols[0] != cols[1], "amber: <= 25% and 25-50% are different violets")
    check(cols[5] == (185, 100, 0) and color("amber", 5, 1.2) == (215, 30, 30), "amber: full deep amber, over red")
    blob = render(nx, ny, ratio, cls, "amber", 2)
    check(blob[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", blob[16:24]) == (6, 4), "a 3 x 2 grid at scale 2 is 6 x 4")
    raw = zlib.decompress(blob[blob.index(b"IDAT") + 4:])
    check(raw[1:4] == bytes(cols[3]), "the top-left pixel is tile (0, 1): north up")
    print("SELF TEST " + ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


def main(argv):
    """The command line: the self test, or one grid to one PNG."""
    if argv[1:] == ["--selftest"]:
        return selftest()
    args, palette, scale = [], "classic", 1
    i = 1
    while i < len(argv):
        if argv[i] == "--palette" and i + 1 < len(argv):
            palette = argv[i + 1]
            i += 2
        elif argv[i] == "--scale" and i + 1 < len(argv):
            scale = int(argv[i + 1])
            i += 2
        else:
            args.append(argv[i])
            i += 1
    if len(args) != 2 or palette not in ("classic", "amber") or scale < 1:
        print(__doc__.strip(), file=sys.stderr)
        return 2
    nx, ny, ratio, cls = read_grid(args[0])
    with open(args[1], "wb") as f:
        f.write(render(nx, ny, ratio, cls, palette, scale))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
