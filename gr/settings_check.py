#!/usr/bin/env python3
"""settings_check.py -- the router's settings table against its source (HISTORY_COST_SWEEP.md Part 215, 2026-11-24).

  python3 gr/settings_check.py [ROUTER_STEM]     (default pd39route)

pd39_settings.h lists every setting pd39route reads (kTable); the router stops on an environment variable named like a
setting but not in the table, and on reading a name the table lacks. This check keeps the table honest without a run:
  - every setting name quoted in ROUTER.cpp, and every GR_ name its headers read, is in the table, and every table
    name is one of them (a stale entry would let a removed setting pass the guard silently);
  - the table is sorted in byte order with no repeats (its lookup is a binary search);
  - ROUTER.cpp reads nothing through std::getenv directly (every read goes through settings::get);
  - every name set in gr/*.env is in the table (a settings file the router would refuse is caught here, not mid-flow).
Standard library only; exits 1 on any failure.
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def source_files(stem):
    """The router's source: its .cpp and the parts split out of it (Parts 216 and 286: <stem without 'route'>_*.h); the
    settings table's own headers, <stem without 'route'>_settings*.h, are read apart."""
    prefix = stem.replace('route', '') + '_'
    return [stem + '.cpp'] + sorted(f for f in os.listdir(HERE) if f.startswith(prefix) and f.endswith('.h')
                                    and not f.startswith(prefix + 'settings'))


def names_read(parts):
    """Every setting name the router's source quotes, and every GR_ name its headers read."""
    src = '\n'.join(open(os.path.join(HERE, f)).read() for f in parts)
    # the registry's own self-test feeds made-up names (misspellings, other prefixes) on purpose
    # (Part 286: the test is a driver and its parts, every function named testSettingsRegistry...)
    src = re.sub(r'^(?:template <[^>\n]*> )?void testSettingsRegistry\w*\([^\n]*\{\n.*?^\}\n', '', src, flags=re.S | re.M)
    used = set(re.findall(r'"([A-Z][A-Z0-9]*ROUTE_[A-Z0-9_]+)"', src))
    used |= set(re.findall(r'settings::get\("(GR_[A-Z0-9_]+)"\)', src))  # Part 258: GR_SETTINGS_SEAL
    for f in glob.glob(os.path.join(HERE, '*.h')) + glob.glob(os.path.join(HERE, 'gpu', '*')):
        if os.path.isfile(f) and os.path.basename(f) != 'pd39_settings.h':
            used |= {n for n in re.findall(r'getenv\("([A-Z0-9_]+)"\)', open(f, errors='replace').read())
                     if n.startswith('GR_')}
    return used


def table_problems(stem, parts, names, used):
    """What is wrong with the table's names against those the source reads, and direct getenv calls."""
    bad = []
    if names != sorted(names, key=lambda s: s.encode()) or len(set(names)) != len(names):
        bad.append('the table is not sorted in byte order, or repeats a name')
    bad += [f'{n} is read by {stem} but not in the table' for n in sorted(used - set(names))]
    bad += [f'{n} is in the table but {stem} does not read it' for n in sorted(set(names) - used)]
    for f in parts:
        direct = [i + 1 for i, line in enumerate(open(os.path.join(HERE, f))) if 'std::getenv(' in line]
        if direct:
            bad.append(f'{f} reads std::getenv directly at lines {direct[:10]} (use settings::get)')
    return bad


def env_problems(stem, names):
    """Names set in the settings files that the table lacks, and files that cannot be read."""
    import settings_env  # Part 258: the one parser of settings files (it knows `override NAME=value` lines)
    bad = []
    for f in sorted(glob.glob(os.path.join(HERE, '*.env'))):
        try:
            bad += [f'{where}: {n} is not a setting {stem} knows' for n, _, _, where in settings_env.parse_file(f)
                    if n not in names]
        except settings_env.Clash as e:
            bad.append(str(e))
    return bad


def doc_problems(head, names):
    """2026-11-26: every setting's default (kDefaults, same names in the same order), and SETTINGS.md, the glossary and
    the HTML pages generated from the table."""
    import docs_html
    import settings_doc
    bad = []
    dnames = re.findall(r'^\s*\{"([A-Z][A-Z0-9_]*)", "(?:[^"\\]|\\.)*"\},\s*$', head, re.MULTILINE)
    if dnames != names:
        bad.append('kDefaults does not list the same names as kTable in the same order')
    cur = open(settings_doc.OUT).read() if os.path.exists(settings_doc.OUT) else ''
    if cur != settings_doc.render():
        bad.append('SETTINGS.md is out of date (python3 gr/settings_doc.py rewrites it)')
    bad += [f'gr/settings_glossary.md uses "{w}" but has no entry for it (give it its own plain-language entry)'
            for w in settings_doc.glossary_problems()]
    return bad + [f'{page} is out of date (python3 gr/docs_html.py rewrites it)' for page in docs_html.stale()]


def main():
    """Checks the settings table against the router's source and the settings files."""
    stem = sys.argv[1] if len(sys.argv) > 1 else 'pd39route'
    sys.path.insert(0, HERE)
    parts = source_files(stem)
    head = open(os.path.join(HERE, 'pd39_settings.h')).read()
    table = re.findall(r'^\s*\{"([A-Z][A-Z0-9_]*)", Kind::(\w+), "', head, re.MULTILINE)
    names = [n for n, _ in table]
    used = names_read(parts)
    bad = table_problems(stem, parts, names, used) + env_problems(stem, names) + doc_problems(head, names)
    for b in bad:
        print('FAIL', b)
    kinds = {}
    for _, k in table:
        kinds[k] = kinds.get(k, 0) + 1
    print(f'settings_check: {len(names)} settings in the table ({", ".join(f"{v} {k}" for k, v in sorted(kinds.items()))}), '
          f'{len(used)} read by {stem}: ' + ('FAIL' if bad else 'ok'))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
