#!/usr/bin/env python3
"""Build the Zero-Overflow Congestion Maps page (Part 261, 2026-12-13).

    python3 recaps/build_zero_maps.py <maps dir> <out dir>

<maps dir> holds <design>.grid and <design>.txt from gr/grmap for each design (the run archive's
maps/zero1213); <out dir> gets index.html, and its img/ must already hold 3d_<design>.png
(gr/grview --palette amber) and 2d_<design>.png (gr/grid_png.py --palette amber). The record routes
are read from the run archive for their hash (ROUTE_FILE) and the p249 folder's logs for overflow and wirelength.
The p249/<design>.best.route.gz files were removed as duplicates on 2026-12-18 (gr/archive_compact.py); ROUTE_FILE names
the identical files that were kept (ARCHIVE_MANIFEST.tsv in the run archive).
"""
import gzip
import hashlib
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "gr"))
import grid_png

O, OUT = sys.argv[1], sys.argv[2]
ROOT = os.path.expanduser("~/Code/GlobalRouterRuns")
RUNS = os.path.join(ROOT, "p249")
ROUTE_FILE = {
    "adaptec1": "p246/d4/ctl_noslow_adaptec1.route.gz",
    "adaptec2": "p248/a/ns_adaptec2.route.gz",
    "adaptec3": "p248/a/ns_adaptec3.route.gz",
    "adaptec4": "p248/a/ns_adaptec4.route.gz",
    "adaptec5": "p248/a/ns_adaptec5.route.gz",
    "bigblue1": "p248/a/ns_bigblue1.route.gz",
    "bigblue2": "p248/a/ns_bigblue2.route.gz",
    "bigblue3": "p248/a/ns_bigblue3.route.gz",
    "newblue1": "p248/a/ns_newblue1.route.gz",
    "newblue2": "p248/a/ns_newblue2.route.gz",
    "newblue5": "p248/a/ns_newblue5.route.gz",
    "newblue6": "p248/a/ns_newblue6.route.gz",
}
DESIGNS = ["adaptec1", "adaptec2", "adaptec3", "adaptec4", "adaptec5", "bigblue1", "bigblue2", "bigblue3",
           "newblue1", "newblue2", "newblue5", "newblue6"]
BANDS = ["deep violet: 25% full or less", "violet: 25-50%", "blue: 50-75%", "yellow: 75-90%",
         "amber: 90-99%", "deep amber: exactly full", "red: over capacity", "grey: blocked"]
HEX = ["#%02x%02x%02x" % c for c in grid_png.AMBER]

def band(cls, ratio):
    """The colour band of a tile, from its class and ratio."""
    if cls == 0:
        return 0 if ratio <= 0.25 else 1
    return cls + 1

rows = []
for d in DESIGNS:
    nx, ny, ratio, cls = grid_png.read_grid(os.path.join(O, d + ".grid"))
    counts = [0] * 8
    for i in range(nx * ny):
        counts[band(cls[i], ratio[i])] += 1
    route = os.path.join(ROOT, ROUTE_FILE[d])
    sha = hashlib.sha256(gzip.open(route, "rb").read()).hexdigest()[:16]  # of the uncompressed route: the same for any copy
    log = open(os.path.join(RUNS, d + ".log")).read()
    m = re.search(r"kept .*?overflow (\d+) \(max (\d+)\), wirelength (\d+)", log)
    assert m, d
    first = open(os.path.join(O, d + ".txt")).readline().strip()
    assert first.endswith("2D overflow 0"), d
    rows.append(dict(d=d, route_file=ROUTE_FILE[d], nx=nx, ny=ny, counts=counts, sha=sha, ov=m.group(1), mx=m.group(2), wl=int(m.group(3))))

def bar(counts):
    """The bar showing each band's share of the tiles."""
    n = sum(counts)
    segs = "".join('<span style="flex:%d;background:%s" title="%s: %.1f%%"></span>' % (c, HEX[k], BANDS[k], 100 * c / n)
                   for k, c in enumerate(counts) if c)
    return '<div class="bar">%s</div>' % segs

def share_table(counts):
    """The table of the bands' shares."""
    n = sum(counts)
    cells = "".join("<tr><td><i style=\"background:%s\"></i>%s</td><td>%.1f%%</td></tr>" % (HEX[k], BANDS[k].split(':')[0], 100 * c / n)
                    for k, c in enumerate(counts[:6]))
    return '<table class="shares"><tbody>%s</tbody></table>' % cells

legend = "".join('<li><i style="background:%s"></i>%s</li>' % (HEX[k], BANDS[k]) for k in range(6))
toc = " ".join('<a href="#%s">%s</a>' % (r["d"], r["d"]) for r in rows)
sections = []
for r in rows:
    full = 100 * r["counts"][5] / sum(r["counts"])
    sections.append("""
<section id="{d}">
  <h2>{d}</h2>
  <p class="meta">{nx} &times; {ny} tiles &middot; overflow {ov} (max {mx}) &middot; wirelength {wl:,} &middot; {full:.1f}% of tiles exactly full &middot; route <code>{route_file}</code> in the run archive (SHA-256 of the uncompressed file {sha}&hellip;)</p>
  {bar}
  <div class="views">
    <figure class="wide"><img src="img/3d_{d}.png" alt="3D congestion view of {d}" loading="lazy"><figcaption>Whole chip, 3D: bar height is the busiest connection's use over its capacity</figcaption></figure>
    <figure class="flat"><img class="px" src="img/2d_{d}.png" alt="Top view of {d}" loading="lazy"><figcaption>Top view, one pixel per tile, north up</figcaption>{tbl}</figure>
  </div>
</section>""".format(full=full, bar=bar(r["counts"]), tbl=share_table(r["counts"]), **r))

html = """<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Zero-Overflow Congestion Maps</title>
<style>
:root {{ --bg:#f7f5fb; --fg:#1d1830; --muted:#5d5670; --line:#ddd6ea; --card:#ffffff; color-scheme: light }}
@media (prefers-color-scheme: dark) {{ :root:not([data-theme="light"]) {{ --bg:#15121d; --fg:#ece8f4; --muted:#a8a0b8; --line:#2e2840; --card:#1d1928; color-scheme: dark }} }}
:root[data-theme="dark"] {{ --bg:#15121d; --fg:#ece8f4; --muted:#a8a0b8; --line:#2e2840; --card:#1d1928; color-scheme: dark }}
body {{ background:var(--bg); color:var(--fg); font:15px/1.55 -apple-system, "Segoe UI", system-ui, sans-serif; margin:0; padding-block:28px 60px; padding-inline:max(16px, 4vw) }}
main {{ max-width:1200px; margin:0 auto }}
h1 {{ font-size:1.9rem; margin:0 0 .3rem; text-wrap:balance }}
h2 {{ font-size:1.3rem; margin:0 0 .2rem }}
p {{ max-width:70ch }}
.lede, .meta {{ color:var(--muted) }}
.meta {{ font-size:.88rem; font-variant-numeric:tabular-nums; margin:.1rem 0 .6rem }}
code {{ font-size:.85em }}
.legend {{ list-style:none; padding:0; display:flex; flex-wrap:wrap; gap:.4rem 1.2rem; margin:1rem 0 }}
.legend i, .shares i {{ display:inline-block; width:14px; height:14px; border-radius:3px; margin-right:.4rem; vertical-align:-2px }}
nav {{ display:flex; flex-wrap:wrap; gap:.3rem .9rem; margin:1rem 0 2rem; font-size:.92rem }}
nav a, a {{ color:inherit }}
section {{ border-top:1px solid var(--line); padding-top:1.4rem; margin-top:1.6rem }}
.bar {{ display:flex; height:12px; border-radius:6px; overflow:hidden; margin:.3rem 0 1rem; max-width:720px }}
.views {{ display:grid; grid-template-columns: minmax(0,3fr) minmax(0,2fr); gap:1rem; align-items:start }}
@media (max-width: 820px) {{ .views {{ grid-template-columns: minmax(0,1fr) }} }}
figure {{ margin:0; min-width:0 }}
figure img {{ width:100%; height:auto; display:block; border-radius:6px; background:var(--card) }}
img.px {{ image-rendering:pixelated }}
figcaption {{ color:var(--muted); font-size:.82rem; margin-top:.35rem }}
.shares {{ border-collapse:collapse; font-size:.85rem; margin-top:.6rem; font-variant-numeric:tabular-nums }}
.shares td {{ padding:.1rem .8rem .1rem 0 }}
.shares td:last-child {{ text-align:right }}
</style></head><body><main>
<h1>Zero-Overflow Congestion Maps</h1>
<p class="lede">The twelve ISPD 2008 designs our router finishes with no overflow, drawn from their record routes (Part 249,
the standard flow; each route's hash matches the settings audit's inventory). Every tile of the chip is one bar or pixel; its
color is how full the busiest connection out of it is, with all metal layers added together. Counting follows the official
scorer: every map has 0 overflow, so no red appears.</p>
<ul class="legend">{legend}</ul>
<nav>{toc}</nav>
{sections}
<p class="meta" style="margin-top:2.5rem">Made 13 December 2026 (<a href="https://github.com/parodymshifter/global-router/blob/main/HISTORY_COST_SWEEP.md">Part 261</a>) with
<code>gr/grmap</code> (built from b32a7d0's source), <code>gr/grview --palette amber</code> and <code>gr/grid_png.py --palette amber</code>;
page built by <code>recaps/build_zero_maps.py</code>. The route files are kept in the project's run archive, not in this repository.
The October maps, of the designs that still had overflow then: <a href="../index.html">Congestion Maps</a>.
Site front page: <a href="../../../index.html">Global Router</a>.</p>
</main></body></html>
""".format(legend=legend, toc=toc, sections="".join(sections))
open(os.path.join(OUT, "index.html"), "w").write(html)
print("wrote", os.path.join(OUT, "index.html"))
for r in rows:
    print(r["d"], r["sha"], r["ov"], r["wl"], ["%.1f" % (100 * c / sum(r["counts"])) for c in r["counts"][:6]])
