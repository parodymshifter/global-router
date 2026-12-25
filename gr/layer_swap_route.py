"""layer_swap_route.py -- writes the route gr/layer_swap_count.py's swaps make (HISTORY_COST_SWEEP.md Part 306). Nets no
swap moved keep their lines; a moved net is written afresh from its runs: its wires, and at every GCell where the net
touches more than one layer (its wires, its pins) one via stack from the lowest to the highest. A wire is written in
pieces that end wherever the net has a via or a pin: OpenROAD joins segments only at their ends, and silently drops the
capacitance of what hangs from the middle of one (Part 308: this voided the gains of Parts 306-307). Standard library
only."""
import tree_depth


def net_points(runs, pins):
    """{GCell: the layers the net touches there} at the ends of its runs, where its runs cross, and at its pins."""
    at = {}
    for z, v, c, lo, hi in runs:
        for s in range(lo, hi + 1):
            at.setdefault((c, s) if v else (s, c), set()).add(z)
    for point, layers in pins.items():
        at.setdefault(point, set()).update(layers)
    return at


def net_lines(runs, pins, g):
    """A net's segment lines from its runs and pins."""
    def xy(x, y):
        """A GCell's centre in DEF units."""
        return f'{x * g + g // 2} {y * g + g // 2}'
    out, points = [], net_points(runs, pins)
    for z, v, c, lo, hi in sorted(runs):
        inner = [s for s in range(lo + 1, hi) if len(points[(c, s) if v else (s, c)]) > 1 or
                 ((c, s) if v else (s, c)) in pins]
        for s, e in zip([lo] + inner, inner + [hi]):
            a, b = (xy(c, s), xy(c, e)) if v else (xy(s, c), xy(e, c))
            out.append(f'{a} metal{z + 1} {b} metal{z + 1}')
    for (x, y), layers in sorted(points.items()):
        p = xy(x, y)
        out += [f'{p} metal{z + 1} {p} metal{z + 2}' for z in range(min(layers), max(layers))]
    return out


def write(w, route, design_dir, out):
    """Copies the route file, with the moved nets of w (layer_swap_count.Wires) written afresh."""
    g = tree_depth.gcell_size(design_dir)
    names = tree_depth.net_names(tree_depth.design_file(design_dir, '.net'))
    new = {names[i]: net_lines([w.runs[k][1:] for k in w.by_net[i]], w.pins[i], g) for i in w.changed}
    name, inside = None, False
    with open(route) as f, open(out, 'w') as h:
        for line in f:
            s = line.strip()
            if s == '(':
                inside = True
                h.write(line)
                h.writelines(x + '\n' for x in new.get(name, ()))
            elif s == ')':
                name, inside = None, False
                h.write(line)
            elif not inside:
                name = s or name
                h.write(line)
            elif name not in new:
                h.write(line)
    print(f'{out}: {len(new)} nets rewritten')
