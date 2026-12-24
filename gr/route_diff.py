#!/usr/bin/env python3
"""route_diff.py OLD.route NEW.route OUT.route -- write the nets of NEW whose segments differ from OLD's (or that OLD
lacks) as a route file: what replace_global_route_segments reads (HISTORY_COST_SWEEP.md Part 227, item 2; the patched
OpenROAD in openroad/grt_replace_segments.bsd3.patch). Prints "<changed> of <nets> nets differ". A net of OLD missing
from NEW is an error: replacing cannot remove a route.

  python3 gr/route_diff.py OLD.route NEW.route OUT.route
  python3 gr/route_diff.py --selftest
"""
import os
import sys
import tempfile


def nets(path):
    """Route file -> {net name: [segment lines]}, in file order."""
    out, name, segs = {}, None, None
    with open(path) as f:
        for ln, line in enumerate(f, 1):
            s = line.strip()
            if s == '(':
                _check_start(name, segs, f'{path}:{ln}')
                segs = []
            elif s == ')':
                _check_end(out, name, segs, f'{path}:{ln}')
                out[name] = segs
                name, segs = None, None
            elif s and segs is None:
                name = s
            elif s:
                segs.append(s)
    if segs is not None:
        raise ValueError(f'{path}: net {name} has no ")"')
    return out


def _check_start(name, segs, where):
    """Stops if a "(" at `where` does not follow a net's name."""
    if segs is not None or name is None:
        raise ValueError(f'{where}: "(" without a net name before it')


def _check_end(out, name, segs, where):
    """Stops if a ")" at `where` ends no net, or a net already read."""
    if segs is None:
        raise ValueError(f'{where}: ")" without "("')
    if name in out:
        raise ValueError(f'{where}: net {name} routed twice')


def diff(old_path, new_path, out_path):
    """Write NEW's changed nets to out_path; return (changed, total)."""
    old, new = nets(old_path), nets(new_path)
    missing = [n for n in old if n not in new]
    if missing:
        raise ValueError(f'{len(missing)} nets of {old_path} are not in {new_path} (e.g. {missing[0]})')
    n = 0
    with open(out_path, 'w') as f:
        for name, segs in new.items():
            if old.get(name) != segs:
                f.write(name + '\n(\n' + ''.join(s + '\n' for s in segs) + ')\n')
                n += 1
    return n, len(new)


def _refuses_broken_routes(w):
    """Whether nets() refuses each broken route file; w(name, text) writes one and returns its path."""
    ok = True
    for bad in ('n1\n(\n0 0 1 0 1 1\n', '(\n)\n', 'n1\n(\n)\nn1\n(\n)\n', 'n1\n)\n'):
        try:
            nets(w('bad', bad))
            print('FAIL: broken route accepted:', repr(bad))
            ok = False
        except ValueError:
            pass
    return ok


def selftest():
    """The self test: small routes whose difference is known."""
    ok = True
    with tempfile.TemporaryDirectory() as t:
        def w(name, text):
            """Writes a route file; returns its path."""
            p = os.path.join(t, name)
            open(p, 'w').write(text)
            return p
        a = w('a', 'n1\n(\n0 0 1 0 1 1\n)\nn2\n(\n0 0 1 1 0 1\n)\n')
        b = w('b', 'n1\n(\n0 0 1 0 1 1\n)\nn2\n(\n0 0 1 2 0 1\n)\nn3\n(\n5 5 1 5 6 1\n)\n')
        o = os.path.join(t, 'o')
        n, tot = diff(a, b, o)
        if (n, tot) != (2, 3) or set(nets(o)) != {'n2', 'n3'} or nets(o)['n2'] != ['0 0 1 2 0 1']:
            print('FAIL: changed and new nets', (n, tot), open(o).read())
            ok = False
        if diff(a, a, o) != (0, 2) or open(o).read() != '':
            print('FAIL: identical routes give a non-empty diff')
            ok = False
        try:  # a net of OLD missing from NEW
            diff(b, a, o)
            print('FAIL: a dropped net was accepted')
            ok = False
        except ValueError:
            pass
        ok = _refuses_broken_routes(w) and ok
    print('route_diff selftest: ' + ('pass' if ok else 'FAIL'))
    return ok


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    try:
        n, tot = diff(*sys.argv[1:])
    except (OSError, ValueError) as e:
        sys.exit(f'route_diff.py: {e}')
    print(f'{n} of {tot} nets differ')
