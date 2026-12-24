#!/usr/bin/env python3
"""settings_doc.py -- SETTINGS.md, the reference of every pd39route setting, generated from gr/pd39_settings.h
(2026-11-26, the user: "a full explanation of the run time options values and implications").

  python3 gr/settings_doc.py            write SETTINGS.md at the repository root
  python3 gr/settings_doc.py --check    exit 1 if SETTINGS.md differs from what the table generates (CI runs this
                                        through gr/settings_check.py, so the reference cannot drift from the router)

The Glossary at the end comes from gr/settings_glossary.md (plain language, for readers with no background).

For each setting: its kind (what values it takes), its default (kDefaults), its one-line meaning (kTable), the words a
Text setting allows, and the value each standard settings file gives it. Standard library only.

Part 258 (the user, 2026-12-13: "for each setting that has a direct interaction with any other setting ... a human
reading it will be able to grasp how combining settings will behave"): a section "How settings combine", one entry per
setting, generated from what the router enforces, never written by hand:
  - kNeeds (gr/pd39_settings.h): when a set setting is ignored (its parent unset, its stage off, the wrong contest);
  - every refusal in the router's source (`fail("...")` in gr/pd39_*.h but the self-tests and the settings table, gr/pd39route.cpp) that names two settings,
    or names one and a contest format -- the run stops with that message;
  - every `override` line in the standard settings files: which file replaces which value.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import settings_env  # Part 258: the one parser of settings files

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, 'SETTINGS.md')
STR = r'"((?:[^"\\]|\\.)*)"'
# the settings files of the three standard flows, in the order they are layered
ENV_FILES = ['standard.env', 'fast08.env', 'speed08.env', 'standard24.env', 'fast24.env', 'standard25.env']
KINDS = {
    'Flag': '0 or 1',
    'OnIfSet': 'on when set; the value must be 1',
    'Int': 'a whole number',
    'Real': 'a number',
    'Number': 'a number (its own parser checks its range)',
    'List': 'several values, comma-separated (format in the meaning)',
    'Text': 'a word from a set',
    'File': 'a file or folder path',
}
FAMILIES = [  # name prefix -> which mechanism (the router generation that introduced it)
    ('GR_', 'Build and backend'), ('VROUTE_', 'Negotiation loop: rounds, prices, history (vroute)'),
    ('FR', 'Topology: Steiner trees (fr3route, fr4route)'), ('NV2ROUTE_', 'Via and wire history (nv2route)'),
    ('NV3ROUTE_', 'Giant nets (nv3route)'), ('NV11ROUTE_', 'Slow-tier search boxes (nv11route)'),
    ('PD1ROUTE_', 'Cost model (pd1route)'), ('PD2ROUTE_', 'Slow-tier acceptance (pd2route)'),
    ('PD3ROUTE_', 'Layer assignment (pd3route)'), ('PD4ROUTE_', 'Refinement stage (pd4route)'),
    ('PD5ROUTE_', 'Region stage (pd5route)'), ('PD6ROUTE_', 'Rip-up granularity (pd6route)'),
    ('PD7ROUTE_', 'Pin-aware layer assignment, wirelength recovery (pd7route)'), ('PD8ROUTE_', 'Tree rebuild (pd8route)'),
    ('PD9ROUTE_', 'Slow-tier pieces, stop point (pd9route)'), ('PD10ROUTE_', 'Pattern-first reroutes (pd10route)'),
    ('PD11ROUTE_', 'Batched pattern stage (pd11route)'), ('PD12ROUTE_', 'Plateau stops (pd12route)'),
    ('PD13ROUTE_', 'Box caps (pd13route)'), ('PD14ROUTE_', 'Work-gated plateau stop (pd14route)'),
    ('PD15ROUTE_', 'Detour trace (pd15route)'), ('PD16ROUTE_', 'Detour reclaim (pd16route)'),
    ('PD17ROUTE_', 'Reclaim avoidance (pd17route)'), ('PD18ROUTE_', 'Reclaim timing (pd18route)'),
    ('PD19ROUTE_', 'Reclaim fallback (pd19route)'), ('PD20ROUTE_', 'Fallback order (pd20route)'),
    ('PD21ROUTE_', 'Fallback limit (pd21route)'), ('PD22ROUTE_', 'Virtual capacity, parallel fallback (pd22route)'),
    ('PD23ROUTE_', 'Virtual capacity on path B (pd23route)'),
    ('PD33ROUTE_', 'ISPD 2024 / 2025: access points, score-aware layer assignment (pd33route)'),
    ('PD34ROUTE_', 'ISPD 2024 / 2025: score-aware 2D cost (pd34route)'),
    ('PD35ROUTE_', 'Memory and 3D pattern passes (pd35route)'), ('PD37ROUTE_', 'Threads (pd37route)'),
    ('PD38ROUTE_', 'Parallel slow tier and pattern stage (pd38route)'), ('PD39ROUTE_', 'pd39route\'s own settings'),
]


def table():
    """The settings table's rows, read from pd39_settings.h."""
    head = open(os.path.join(HERE, 'pd39_settings.h')).read()
    rows = []
    for m in re.finditer(r'^\s*\{"([A-Z0-9_]+)", Kind::(\w+), ' + STR + r'(?:, ' + STR + r')?\},\s*$', head, re.MULTILINE):
        rows.append({'name': m.group(1), 'kind': m.group(2), 'meaning': m.group(3).replace('\\"', '"'),
                     'allowed': m.group(4)})
    defaults = dict(re.findall(r'^\s*\{"([A-Z0-9_]+)", ' + STR + r'\},\s*$', head, re.MULTILINE))
    for r in rows:
        r['default'] = defaults.get(r['name'], '?').replace('\\"', '"').replace("\\'", "'")
    return rows


def env_values():
    """Each setting's values in the settings files."""
    vals = {}
    for f in ENV_FILES:
        p = os.path.join(HERE, f)
        if not os.path.exists(p):
            continue
        for k, v, ovr, _ in settings_env.parse_file(p):
            vals.setdefault(k, []).append((f, v + (' (override)' if ovr else '')))
    return vals


def call_end(src, j):
    """The index after the ')' that closes the call whose arguments start at j; brackets in string literals are skipped."""
    depth = 1
    while depth and j < len(src):
        c = src[j]
        if c == '"':
            j = re.compile(r'(?:\\.|[^"\\])*', re.S).match(src, j + 1).end()
        elif c == '(':
            depth += 1
        elif c == ')':
            depth -= 1
        j += 1
    return j


def fail_messages():
    """The text of every fail(...) call in the router's source: its string literals joined (variables dropped)."""
    # Part 286: the run's parts and the routing's parts (pd39_core01.h ...) are several files; the self-test's are left out (it feeds made-up names)
    run_parts = sorted(f for f in os.listdir(HERE) if f.startswith('pd39_') and f.endswith('.h')
                       and not f.startswith(('pd39_selftest', 'pd39_settings')))
    src = ''.join(open(os.path.join(HERE, f)).read() for f in run_parts + ['pd39route.cpp'])
    out = []
    for m in re.finditer(r'\bfail\(', src):
        args = src[m.end():call_end(src, m.end()) - 1]
        text = ''.join(re.findall(STR, args)).replace('\\"', '"').replace("\\'", "'")
        out.append(re.sub(r"\s*\(got '?'?\)|\s*\(\)", '', text))
    return out


def full_name(short, last, names):
    """The setting a short form `_COOLDOWN` after the full name `last` stands for, or None."""
    parts = last.split('_')
    long_forms = ('_'.join(parts[:k]) + short for k in range(len(parts) - 1, 0, -1))
    return next((n for n in long_forms if n in names), None)


def names_in(text, names):
    """The settings a message names, a short form `_COOLDOWN` after a full name included (the same prefix)."""
    found, last = [], None
    for tok in re.findall(r'\b[A-Z][A-Z0-9_]*[A-Z0-9]\b|(?<![A-Z0-9])_[A-Z][A-Z0-9_]*', text):
        if tok in names:
            found.append(tok)
            last = tok
        elif tok.startswith('_') and last:
            found.append(full_name(tok, last, names))
    return list(dict.fromkeys(n for n in found if n))


class Entries:
    """The sentences collected for each setting."""

    def __init__(self):
        """Starts with none."""
        self.out = {}

    def add(self, n, line):
        """Adds a line to setting n, once."""
        lines = self.out.setdefault(n, [])
        if line not in lines:
            lines.append(line)


def need_entries(entries):
    """The entries of the settings that act only with another one (kNeeds), then those of the settings they need: one
    sentence per parent and reason."""
    head = open(os.path.join(HERE, 'pd39_settings.h')).read()
    body = head[head.index('kNeeds[] = {'):]
    body = body[:body.index('};')]
    offs, ons = {}, {}
    for m in re.finditer(r'\{"([A-Z0-9_]+)", (?:"([A-Z0-9_|]+)"|nullptr), (true|false), ' + STR + r'(?:, "([^"]*)")?\}', body):
        child, parents, g24, why, off = m.group(1), m.group(2), m.group(3) == 'true', m.group(4), m.group(5)
        ps = parents.split('|') if parents else []
        if g24:
            entries.add(child, f'**ISPD 2024 / 2025 designs only.** On an ISPD 2008 design it is ignored, and the log says so '
                               f'(`setting ignored:`) -- {why}.')
        if ps and off is not None:
            cond = ' and '.join(f'`{p}={off}`' for p in ps)
            entries.add(child, f'**No effect when {cond}** ({why}); the run goes on and logs `setting ignored:`.')
            for p in ps:
                offs.setdefault((p, tuple(q for q in ps if q != p), off, why), []).append(child)
        elif ps:
            cond = ' or '.join(f'`{p}`' for p in ps)
            entries.add(child, f'**Acts only when {cond} is set.** Without it, it is ignored, and the log says so '
                               f'(`setting ignored:`) -- {why}.')
            for p in ps:
                ons.setdefault((p, why), []).append(child)
    return offs, ons


def refusal_entries(entries, names):
    """The entries of the combinations the router refuses, from its fail(...) messages."""
    for text in fail_messages():
        found = names_in(text, names)
        fmt = re.search(r'ISPD 20(08|24)', text)
        if not found or (len(found) < 2 and not fmt):
            continue
        if not re.search(r'needs|cannot be combined|contradict|is for ISPD|not for the', text):
            continue
        for n in found:
            entries.add(n, f'**Refused combination** -- the run stops before any work with: "{text}"')


def parent_entries(entries, offs, ons):
    """The entries of the settings others depend on: what each one switches off or unlocks."""
    for (p, others, off, why), kids in offs.items():
        also = ''.join(f' together with `{q}={off}`' for q in others)
        entries.add(p, f'**`{p}={off}`{also} switches off what these settings control** ({why}): '
                    + ', '.join(f'`{c}`' for c in kids) + '. A set one then changes nothing and is logged as ignored.')
    for (p, why), kids in ons.items():
        entries.add(p, '**Unlocks** ' + ', '.join(f'`{c}`' for c in kids) + f' ({why}): they act only when this setting is '
                    'set, and are logged as ignored otherwise.')


def replacement_entries(entries):
    """The entries of the values a later settings file replaces in the standard stacks."""
    stacks = [['@standard.env', '@fast08.env', '@speed08.env'],
              ['@standard.env', '@standard24.env', '@fast24.env', '@standard25.env'],
              ['@standard.env', '@standard24.env', '@lean24.env'], ['@standard.env', '@standard24.env', '@lean24b.env']]
    reps = {}
    for st in stacks:
        _, _, replaced = settings_env.resolve(st)
        for k, old, osrc, new, nsrc in replaced:
            reps.setdefault((k, nsrc.split(':')[0], new, osrc.split(':')[0], old), []).append(' '.join(st))
    for (k, nf, new, of, old), sts in reps.items():
        entries.add(k, f'**Replaced by a later settings file:** `{nf}` sets `{new}` over `{of}`\'s `{old}` (an `override` '
                    'line), when the files are layered as ' + ' or '.join(f'`{x}`' for x in sts) + '.')


def interactions(names):
    """{setting: [plain sentences]} -- every direct interaction the router enforces (see the module docstring)."""
    entries = Entries()
    offs, ons = need_entries(entries)
    refusal_entries(entries, names)
    parent_entries(entries, offs, ons)
    replacement_entries(entries)
    return {k: entries.out[k] for k in sorted(entries.out) if k in names}


def family(name):
    """The family a setting belongs to, by its longest known prefix."""
    best = '', 'Other'
    for p, t in FAMILIES:
        if name.startswith(p) and len(p) > len(best[0]):
            best = p, t
    return best[1]


def cell(s):
    """Text made safe for a table cell."""
    return s.replace('|', '\\|')


def introduction(count):
    """The top of SETTINGS.md, up to the table of kinds; count is the number of settings."""
    return ['# pd39route settings reference', '',
            '<!-- Generated by gr/settings_doc.py from gr/pd39_settings.h. Do not edit by hand: change the table and '
            'rerun it (CI checks that this file is current). -->', '',
            f'Every setting `pd39route` reads: {count} in all. All are environment variables. A settings file '
            '(`gr/*.env`) is a list of them, one `NAME=value` per line. `USAGE.md` explains how the flows load them; '
            'load a file line by line, never by sourcing it in a shell (`fast08.env`\'s `PD39ROUTE_PORTFOLIO` holds `;`).', '',
            '- **Checked before any work.** A name with a known prefix that is not in this table, an `int` or `real` '
            'value that is not a number, a `flag` that is not 0 or 1, or a `text` word outside its set: each stops the '
            'run before it starts, with every problem listed (`gr/pd39_run.h`).',
            '- **Default** is the value used when the setting is unset. "unset (off)" means the mechanism runs only when '
            'the setting is given.',
            '- **Standard files** gives the value each standard flow\'s settings files set. The ISPD 2008 standard is '
            '`@standard.env @fast08.env`, and `@speed08.env` is layered after it. ISPD 2024 adds `@standard24.env '
            '@fast24.env` to `standard.env`; ISPD 2025 adds `@standard25.env` to those.',
            '- **Implications** of a value are in the Part named in each meaning: `HISTORY_COST_SWEEP.md` records what '
            'it was measured to do.',
            '- `./pd39route --settings` prints this table, with what the current environment sets.',
            '- New to chips or routing? The **Glossary** at the end explains every technical word in plain language.', '',
            '## Kinds', '', '| kind | value |', '|---|---|'] + [f'| {k.lower()} | {v} |' for k, v in KINDS.items()]


def family_tables(rows, env):
    """One table per family of settings."""
    groups = {}
    for r in rows:
        groups.setdefault(family(r['name']), []).append(r)
    out = []
    for g in [t for t in [t for _, t in FAMILIES] + ['Other'] if t in groups]:
        out += ['', f'## {g}', '', '| setting | kind | default | meaning | standard files |', '|---|---|---|---|---|']
        for r in groups[g]:
            meaning = r['meaning'] + (f" Words: `{r['allowed'].replace('|', ', ')}`." if r['allowed'] else '')
            std = '<br>'.join(f'`{f}`: `{v}`' for f, v in env.get(r['name'], []))
            out.append(f"| `{r['name']}` | {r['kind'].lower()} | {cell(r['default'])} | {cell(meaning)} | {cell(std)} |")
    return out


def combining(names):
    """The section "How settings combine"."""
    inter = interactions(names)
    out = ['', '## How settings combine', '',
           'Every setting below acts together with another one. Each entry says, in plain words, what happens when '
           'they are combined. The entries are generated from what the router itself enforces, so they cannot '
           'drift from it:', '',
           '- **Acts only when ... is set / No effect when ...**: the setting is read but changes nothing; the run '
           'goes on and its log names it (`setting ignored: NAME=value: <why>`). `./pd39route --settings` lists '
           'these as `ignored:` lines for the current environment.',
           '- **Refused combination**: the run stops before reading the design, quoting the message shown.',
           '- **Replaced by a later settings file**: a standard file deliberately changes an earlier file\'s '
           'value, on a line marked `override` (Part 258). Any other repeat of a setting in a later file stops '
           'loading.',
           '- A `NAME=value` given after the settings files (a job line, `--set`, the command line) replaces any '
           'file\'s value, and the log reports it.', '',
           f'{len(inter)} settings have direct interactions.']
    for n, lines in inter.items():
        out += ['', f'### `{n}`', ''] + [f'- {x}' for x in lines]
    return out


def render():
    """The whole text of SETTINGS.md."""
    rows, env = table(), env_values()
    names = {r['name'] for r in rows}
    out = introduction(len(rows)) + family_tables(rows, env) + combining(names)
    # 2026-12-13 (the user): a glossary of every technical term, for a reader with no background (10-11 years old),
    # kept in gr/settings_glossary.md and placed here, so the generated file always carries it
    out += [''] + open(os.path.join(HERE, 'settings_glossary.md')).read().rstrip('\n').split('\n')
    unknown = sorted(k for k in env if k not in names)
    if unknown:
        out += ['', 'Names set in the settings files that are not router settings: ' + ', '.join(unknown)]
    return '\n'.join(out) + '\n'


# Words from chip design, electricity, computing or maths that a reader with no background may not know (the user,
# 2026-12-13: the glossary must not lean on the field's jargon; a needed term gets its own entry). Any of these used
# anywhere in the glossary must also name (part of) an entry. Add a word here when an entry starts using it.
JARGON = ['signal', 'current', 'charge', 'circuit', 'logic', 'clock', 'register', 'design', 'benchmark', 'net', 'pin',
          'grid', 'tile', 'gcell', 'edge', 'track', 'capacity', 'demand', 'overflow', 'congestion', 'hotspot', 'layer',
          'via', 'layer assignment', 'access point', 'wirelength', 'detour', 'route', 'routing', 'router', 'cost',
          'price', 'pattern', 'maze', 'heuristic', 'margin', 'expansion', 'heap', 'tree', 'steiner', 'topology',
          'piece', 'stage', 'pass', 'round', 'iteration', 'run', 'flow', 'rip-up', 'negotiat', 'history', 'lifo',
          'epsilon', 'threshold', 'exponent', 'slack', 'lagrang', 'virtual capacity', 'tier', 'escalat', 'revert',
          'region stage', 'refinement', 'anneal', 'evict', 'cooldown', 'damping', 'reclaim', 'fallback', 'portfolio',
          'variant', 'plateau', 'program', 'source code', 'file', 'data', 'byte', 'processor', 'cpu', 'core', 'thread',
          'memory', 'graph', 'log', 'terminal', 'launcher', 'environment variable', 'hash', 'sha-256', 'profiler',
          'instruments', 'random', 'seed', 'shuffle', 'gpu', 'metal', 'cuda', 'batch', 'round-robin', 'dag', 'conflict',
          'deterministic', 'formula', 'estimate', 'additive', 'multiplicative', 'ratio', 'multiplier', 'percentile',
          'ispd', 'file format', 'evaluator', 'score', 'openroad', 'delay', 'timing path', 'endpoint', 'wns', 'tns',
          'critical', 'driver', 'sink', 'timing class', 'resistance', 'capacitance', 'elmore', 'gradient', 'arc',
          'power', 'switching activity', 'setting', 'override', 'seal', 'record line', 'silicon', 'wafer',
          'transistor', 'standard cell', 'insulator', 'lithography', 'short circuit', 'synthesis', 'netlist',
          'placement', 'nanosecond', 'gigabyte', 'detailed routing', 'global routing', 'via', 'access point']


def glossary_problems(text=None):
    """Jargon used in the glossary or in INTRODUCTION.md (which leans on the glossary, at the same reading level) without
    a glossary entry of its own; an empty list when every such word has one."""
    if text is None:
        text = open(os.path.join(HERE, 'settings_glossary.md')).read()
        intro = os.path.join(os.path.dirname(HERE), 'INTRODUCTION.md')
        body = text + '\n' + (open(intro).read() if os.path.exists(intro) else '')
    else:
        body = text
    names = ' | '.join(re.findall(r'^\*\*(.+?)\.\*\*', text, re.MULTILINE)).lower()
    body = re.sub(r'`[^`]*`', '', body).lower()  # file and setting names are not words to explain
    return [w for w in JARGON if re.search(r'(?<![a-z])' + re.escape(w), body) and w not in names]


def main():
    """The command line: writes SETTINGS.md, or checks that it is current."""
    text = render()
    if '--check' in sys.argv:
        cur = open(OUT).read() if os.path.exists(OUT) else ''
        if cur != text:
            print('settings_doc: SETTINGS.md is out of date; run python3 gr/settings_doc.py')
            return 1
        print('settings_doc: SETTINGS.md is current')
        return 0
    open(OUT, 'w').write(text)
    print(f'settings_doc: wrote {OUT}')
    import docs_html  # the HTML versions of USAGE.md and SETTINGS.md follow every rewrite (the user, 2026-12-13)
    print('docs_html: wrote ' + ', '.join(docs_html.write()))
    return 0


if __name__ == '__main__':
    sys.exit(main())
