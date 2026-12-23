"""hotspot_cg_columns.py -- the column generation half of gr/hotspot_cg.py: the exact 2D cost of an edge, the candidate
routes a price makes (the growth rule and the key-path exchange) and the prices.

Split out of hotspot_cg.py (HISTORY_COST_SWEEP.md Part 286) so no file passes 750 source lines; its methods are
mixed into class Hotspot, which owns the state they read."""

import heapq
import sys
import os
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hotspot_mix as hm

EPS = 1e-5  # wirelength tie-break per edge (overflow units)



def ends(e):
    """The two tiles a 2D edge joins."""
    d, x, y = e
    return ((x, y), (x + 1, y)) if d == 0 else ((x, y), (x, y + 1))


def adjacency(es):
    """Maps each node to the (neighbour, edge) pairs of an edge set."""
    adj = defaultdict(list)
    for e in es:
        u, v = ends(e)
        adj[u].append((v, e))
        adj[v].append((u, e))
    return adj


def prune(es, owner):
    """The edge set without its dangling branches: leaves that are not part nodes are cut until none is left."""
    while True:
        adj = adjacency(es)
        leaves = [e for e in es for u in ends(e) if len(adj[u]) == 1 and u not in owner]
        if not leaves:
            return es
        es = es - set(leaves)


def follow_path(adj, key, v, e, seen_e):
    """The edges of the key path that starts with edge e towards node v; each is added to seen_e."""
    path = [e]
    seen_e.add(e)
    cur = v
    while cur not in key:
        nxt = [(w, f) for w, f in adj[cur] if f not in seen_e]
        if not nxt:
            break
        cur, f = nxt[0]
        path.append(f)
        seen_e.add(f)
    return path


def key_paths(es, owner):
    """The key paths of a tree as (key node, edges): a key node is a part node or a node of degree other than 2."""
    adj = adjacency(es)
    key = {u for u in adj if u in owner or len(adj[u]) != 2}
    seen_e = set()
    paths = []
    for k in key:
        for v, e in adj[k]:
            if e not in seen_e:
                paths.append((k, follow_path(adj, key, v, e, seen_e)))
    return paths


def split_sides(ps, rest, pth, k0, owner):
    """The two pieces a tree falls into when a key path is removed: the nodes on k0's side, and the others."""
    par = {}

    def find(x):
        """The root of a node's set (path halving)."""
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x

    def union(x, y):
        """Joins the sets of two nodes."""
        rx, ry = find(x), find(y)
        if rx != ry:
            par[rx] = ry

    for p in ps:
        for n in p:
            par.setdefault(n, n)
        for n in p[1:]:
            union(p[0], n)
    for e in rest:
        u, v = ends(e)
        par.setdefault(u, u)
        par.setdefault(v, v)
        union(u, v)
    for e in pth:
        for u in ends(e):
            par.setdefault(u, u)
    side = find(k0)
    nodes = [n for n in par if n in owner] + [u for e in rest for u in ends(e)]
    return {n for n in nodes if find(n) == side}, {n for n in nodes if find(n) != side}


def steps_from(n):
    """The four steps from tile n: (the tile reached, the edge crossed)."""
    x, y = n
    return (((x + 1, y), (0, x, y)), ((x - 1, y), (0, x - 1, y)), ((x, y + 1), (1, x, y)), ((x, y - 1), (1, x, y - 1)))


def trace_back(prev, n, stop):
    """The path a search found, from n back to a tile of stop: [(tile, the edge it was reached by)]."""
    path = []
    while n not in stop:
        before, e = prev[n]
        path.append((n, e))
        n = before
    return path


def cheaper_path(price, src, dst, old, box, win):
    """The cheapest path from src to dst under price, inside the box and the window, if it costs less than old."""
    bx0, bx1, by0, by1 = box
    dist = {n: 0.0 for n in src}
    prev = {}
    heap = [(0.0, n) for n in src]
    heapq.heapify(heap)
    hit = None
    while heap:
        d, n = heapq.heappop(heap)
        if d >= old - 1e-9:
            break  # nothing cheaper than the path removed
        if d > dist.get(n, 1e30):
            continue
        if n in dst:
            hit = n
            break
        for q, e in steps_from(n):
            if not (bx0 <= q[0] <= bx1 and by0 <= q[1] <= by1) or (win is not None and q not in win):
                continue
            nd = d + price(e)
            if nd < dist.get(q, 1e30):
                dist[q] = nd
                prev[q] = n, e
                heapq.heappush(heap, (nd, q))
    if hit is None or dist[hit] >= old - 1e-9:
        return None
    return [e for _, e in trace_back(prev, hit, src)]


def exchange_once(es, ps, owner, price, box, win):
    """One key-path exchange: the first path (dearest first) whose removal leaves two pieces that a cheaper path joins,
    or whose removal leaves the parts joined anyway. Returns the new edge set, or None if no path gains."""
    paths = key_paths(es, owner)
    paths.sort(key=lambda kp: -sum(price(e) for e in kp[1]))
    for k0, pth in paths:
        if not set(pth) <= es:
            continue
        rest = es - set(pth)
        src, dst = split_sides(ps, rest, pth, k0, owner)
        if not dst:  # the parts stay joined without it (a part's outside wire closes a loop): drop it
            return prune(rest, owner)
        if not src:
            continue
        newp = cheaper_path(price, src, dst, sum(price(e) for e in pth), box, win)
        if newp is not None:
            return prune(rest | set(newp), owner)
    return None


def still_joined(ps, es):
    """Whether the edges still join every part (the safety check after the exchange)."""
    par = {}

    def find(x):
        """The root of a node's set (path halving)."""
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x

    for p in ps:
        for n in p:
            par.setdefault(n, n)
        for n in p[1:]:
            par[find(n)] = find(p[0])
    for e in es:
        u, v = ends(e)
        par.setdefault(u, u)
        par.setdefault(v, v)
        if find(u) != find(v):
            par[find(u)] = find(v)
    return len({find(p[0]) for p in ps}) == 1

class Columns:
    """Candidate routes and prices; the state (cols, parts, window, options) is Hotspot's."""

    def edge_info(self, e):
        """The cached (T, M, C) of a 2D edge (see cost_setup)."""
        v = self.info.get(e)
        if v is None:
            T = M = C = 0
            for ln in range(self.nl):
                c = hm.cap_of(self.g, e + (ln,))
                u = self.fix3.get(e + (ln,), 0)
                if c <= 0 and u <= 0:
                    continue
                r = c - u
                if r < 0:
                    C -= r
                else:
                    T += self.A * (r // self.A)
                    M += 1 if r % self.A else 0
            v = self.info[e] = (T, M, C)
        return v

    def cost_e(self, e, u):
        """The overflow of u units of movable demand on an edge, not counting the overflow C of the wire that stays."""
        T, M, _ = self.edge_info(e)
        d = u - T
        return 0 if d <= 0 else max((d + 1) // 2, d - M)

    def unit_price(self, pi, e):
        """The price of one unit of demand on an edge (see price_arrays); 0 outside the window."""
        if not self.inside(e):
            return 0.0
        v = pi.get(e)
        if v is None:
            T, M, _ = self.edge_info(e)
            v = 0.0 if T > 0 else 0.5 if M > 0 else 1.0
        return v

    def price_arrays(self, pi):
        """Per window edge, the price of one unit of demand: the master's dual where the edge is in it; elsewhere 1
        on an edge with no room left, 0.5 where only odd remainders are left, else 0."""
        ph, pv = ([[self.unit_price(pi, (d, x + self.x0, y + self.y0)) for y in range(self.H)] for x in range(self.W)]
                  for d in (0, 1))
        return ph, pv

    def col_cost(self, c, ph, pv):
        """The price of a candidate route: its demand on each edge times the edge's price."""
        s = 0.0
        for e, dem in c[0].items():
            s += (ph if e[0] == 0 else pv)[e[1] - self.x0][e[2] - self.y0] * dem
        return s

    def nearest_part(self, name, tree, targets, ph, pv):
        """The cheapest path under the prices from the tree to a tile of targets, as trace_back gives it, or None."""
        a, win, x0, y0 = self.unit[name], self.win, self.x0, self.y0
        bx0, bx1, by0, by1 = self.box_of(name)
        dist = {n: 0.0 for n in tree}
        prev = {}
        heap = [(0.0, n) for n in tree]
        heapq.heapify(heap)
        while heap:
            d, n = heapq.heappop(heap)
            if d > dist.get(n, 1e30):
                continue
            if n in targets:
                return trace_back(prev, n, tree)
            for q, e in steps_from(n):
                if not (bx0 <= q[0] <= bx1 and by0 <= q[1] <= by1) or (win is not None and q not in win):
                    continue
                nd = d + EPS + a * (pv if e[0] else ph)[e[1] - x0][e[2] - y0]
                if nd < dist.get(q, 1e30):
                    dist[q] = nd
                    prev[q] = n, e
                    heapq.heappush(heap, (nd, q))
        return None

    def regrow(self, name, ph, pv, first=0):
        """The net's parts joined again by cheapest paths under the prices: grow from the first part to the nearest
        other, add it and the path, repeat. Returns the set of inside edges, or None if a part cannot be reached."""
        ps = self.parts[name]
        owner = {n: i for i, p in enumerate(ps) for n in p}
        tree = set(ps[first])
        targets = {n for n, i in owner.items() if i != first}
        edges = set()
        while targets:
            path = self.nearest_part(name, tree, targets, ph, pv)
            if path is None:
                return None
            for n, e in path:
                edges.add(e)
                tree.add(n)
            part = owner[path[0][0]]
            tree.update(ps[part])
            targets = {n for n in targets if owner[n] != part}
        return edges

    def tree_cost(self, es, a, ph, pv):
        """The price of a tree's edges for a net that uses `a` units, with the wirelength tie-break."""
        return sum(EPS + a * (ph if e[0] == 0 else pv)[e[1] - self.x0][e[2] - self.y0] for e in es)

    def cheapest_tree(self, n, ph, pv):
        """The cheapest tree the growth rule finds for net n under the prices: (its edges or None, its cost)."""
        a, many = self.unit[n], len(self.parts[n]) > 2
        es, cost = None, 1e30
        for first in range(min(self.starts, len(self.parts[n])) if many else 1):
            # --starts K: the growth begun from each of the first K parts, the cheapest tree kept (the tree a
            # growth rule finds depends on where it starts; two parts have one answer)
            t_ = self.regrow(n, ph, pv, first)
            if t_ is None:
                continue
            c_ = self.tree_cost(t_, a, ph, pv)
            if c_ < cost - 1e-12:
                es, cost = t_, c_
        if es is not None and self.kpe and many:
            es = self.improve(n, es, ph, pv)
            cost = self.tree_cost(es, a, ph, pv)
        return es, cost

    def add_column(self, n, es, free):
        """Makes the tree a candidate of net n, allowed in free[n] if free is given; False if it was one already."""
        cs = self.cols[n]
        d = {e: self.unit[n] for e in es}
        same = next((k for k, c in enumerate(cs) if c[0] == d), None)
        if same is None:
            cs.append((d, len(d)))
            same = len(cs) - 1
        elif free is None or same in free[n]:
            return False
        if free is not None:
            free[n].append(same)
        return True

    def price_round(self, pi, which, free):
        """One new candidate per net of `which` under the prices, where it beats the net's best (among the columns
        `free` allows it, if given). Returns (nets priced, routes added); a new column's index joins free[net]."""
        ph, pv = self.price_arrays(pi)
        added = tried = 0
        for n in which:
            cs = self.cols[n]
            ks = free[n] if free is not None else range(len(cs))
            pay = [self.col_cost(cs[k], ph, pv) for k in ks]
            if self.wl is None and min(pay) <= 1e-9:
                continue  # it already has a route that pays nothing
            sigma = min(v + EPS * cs[k][1] for v, k in zip(pay, ks))
            tried += 1
            es, cost = self.cheapest_tree(n, ph, pv)
            if es is not None and cost < sigma - 1e-7:
                added += self.add_column(n, es, free)
        return tried, added

    def box_of(self, name):
        """The bounding box of a net's parts grown by --box tiles and cut to the window: (x0, x1, y0, y1)."""
        ps = self.parts[name]
        b = self.opt['--box']
        return (max(self.x0, min(n[0] for p in ps for n in p) - b),
                min(self.x1, max(n[0] for p in ps for n in p) + b),
                max(self.y0, min(n[1] for p in ps for n in p) - b),
                min(self.y1, max(n[1] for p in ps for n in p) + b))

    def improve(self, name, es, ph, pv):
        """--kpe (Part 211): key-path exchange on a net's tree under the prices. A key path joins two key nodes (a
        part, or a tree node of degree >= 3) through degree-2 tree nodes; remove it, and if the two pieces left can
        be joined again more cheaply (one multi-source search, inside the same box as regrow), take the cheaper
        path. Repeat until a pass gains nothing; dangling branches are pruned after each change. The growth rule
        alone is a 2-approximation for many-part nets; on bigblue4's hot edges 43% of the nets have 9 or more parts."""
        ps = self.parts[name]
        a = self.unit[name]
        box = self.box_of(name)
        owner = {}
        for i, p in enumerate(ps):
            for n in p:
                owner[n] = i
        x0, y0 = self.x0, self.y0
        def price(e):
            """The price of an edge in the current region."""
            return EPS + a * (ph if e[0] == 0 else pv)[e[1] - x0][e[2] - y0]
        orig = set(es)
        es = prune(set(es), owner)
        for _ in range(200):  # one change per pass: the key paths are recomputed after every change (a new path that
            nxt = exchange_once(es, ps, owner, price, box, self.win)  # attaches inside another key path would make that
            if nxt is None:  # path's removal split the tree in three)
                break
            es = nxt
        if not still_joined(ps, es):
            self.kpe_broken[0] += 1
            return set(orig)
        return es

