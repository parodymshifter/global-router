#!/usr/bin/env python3
"""activity_reseed.py -- seed a timing_loop.py work folder from a loop run before the activity term (Part 256).

  python3 gr/activity_reseed.py SRC_WORK_DIR NEW_WORK_DIR [--link]
  python3 gr/timing_loop.py DESIGN_DIR NEW_WORK_DIR --resume ...      -- today's standard, activity term on
      (add --accept-unrecorded when SRC is from before Part 257 and so has no run.json: the resume then logs every
      option it could not verify -- the router build, settings files and scripts SRC's routes were made with)
  python3 gr/activity_reseed.py --selftest

Why (Part 256, 2026-12-12): `timing_loop.py --reuse` takes its activity multipliers from the earlier loop's folder,
so reusing a loop made before Part 247 gives every power candidate the uniform term -- it cannot add the activity
term. `--resume` can, if the folder holds nothing measured with the uniform power term: the activity multipliers
only reach candidates with the power term on (kp > 0, `PD39ROUTE_POWER_MULT`), so every kp = 0 candidate's route,
scores and slack are the same with or without them and can be kept.

What it does: copies SRC to NEW (NEW must not exist), then removes every candidate with the power term on -- its
scores.jsonl entries and all of its `<tag>.*` files (route, packed route, .err, slack, Elmore rows) -- and any
activity files. A power candidate is one scored with kp > 0, or whose tag carries the power step (k<K3><r|i>p<KP>...,
for a route that was never scored). The resumed loop then routes the activity dump, the power ladder and whatever
follows from the (possibly new) best; every kp = 0 candidate it meets again is taken from the copy.
`--link` hard-links route files (*.route, *.route.xz) instead of copying them -- the loop never writes a kept
candidate's route in place (unpacking goes through a temporary file), so SRC stays as it was; everything else is
copied. Use it where the disk is tight (a mempool_cluster folder is 64 GB). Standard library only.
"""
import json
import os
import re
import shutil
import sys
import tempfile

POWER_TAG = re.compile(r'^k\d+[ri]p\d+')  # the power ladder's tag and everything derived from it
ACTIVITY_FILES = 'activity.mult', 'activity.mult.tmp', 'activity.log', 'activity_dump.tcl', 'act.tsv', 'act.tsv.xz'


def is_power(tag, kp_by_tag):
    """Whether a candidate has the power term on: by its recorded kp, else by its tag."""
    return kp_by_tag.get(tag, 0) > 0 or bool(POWER_TAG.match(tag))


def check_folders(src, dst):
    """Stops with every problem of the two folders before anything is copied."""
    from flowcheck import Problems
    p = Problems('activity_reseed.py')
    if p.need_dir(src, 'SRC_WORK_DIR') and not os.path.exists(os.path.join(src, 'scores.jsonl')):
        p.add(f'SRC_WORK_DIR {src} holds no scores.jsonl (not a timing_loop.py work folder)')
    if os.path.exists(dst):
        p.add(f'NEW_WORK_DIR {dst} exists already (it must be new: the copy is the resumed loop\'s folder)')
    elif not os.path.isdir(os.path.dirname(os.path.abspath(dst))):
        p.add(f'NEW_WORK_DIR {dst}: its parent folder does not exist')
    if os.path.exists(os.path.join(src, 'activity.mult')):
        p.add(f'SRC_WORK_DIR {src} has activity.mult already: resume it directly instead')
    p.stop_if_any(__doc__.split('\n\n')[0])


def copy_kept_files(src, dst, link, kp_by_tag):
    """Copies (or links) every file no power candidate made: (files dropped, number linked, number copied)."""
    dropped_files, linked, copied = [], 0, 0
    for f in sorted(os.listdir(src)):
        s = os.path.join(src, f)
        if not os.path.isfile(s) or f in ('scores.jsonl', 'run.json'):
            continue
        if f in ACTIVITY_FILES or is_power(f.split('.', 1)[0], kp_by_tag):
            dropped_files.append(f)
            continue
        d = os.path.join(dst, f)
        if link and (f.endswith('.route') or f.endswith('.route.xz')):
            os.link(s, d)
            linked += 1
        else:
            shutil.copy2(s, d)
            copied += 1
    return dropped_files, linked, copied


def write_manifest(src, dst, gone):
    """Part 257: the new folder's run.json, which the resumed loop checks its options against."""
    # From SRC's own run.json if it has one; a loop from before Part 257 has none, so every field is 'unrecorded' and
    # the resume needs --accept-unrecorded (and logs each field as not verified). power / rows_activity: None -- no
    # candidate they apply to is left, so the resumed run's own values apply cleanly.
    must = ('design', 'router', 'router_settings', 'openroad', 'evaluator', 'scripts', 'endpoints', 'power',
            'rows_activity', 'grad')  # timing_loop.MUST (kept in step by the self-test)
    srcm = os.path.join(src, 'run.json')
    if os.path.exists(srcm):
        m = json.load(open(srcm))
        m['history'] = m.get('history', []) + [{k: v for k, v in m.items() if k != 'history'}]
    else:
        m = {f: 'unrecorded' for f in must}
    m.update(power=None, rows_activity=None, reseeded_from=os.path.abspath(src), reseeded_dropped=gone)
    with open(os.path.join(dst, 'run.json'), 'w') as g:
        json.dump(m, g, indent=1, sort_keys=True)


def reseed(src, dst, link=False, log=print):
    """Copies the work folder src to dst without anything measured with the uniform power term."""
    check_folders(src, dst)
    rows = [json.loads(ln) for ln in open(os.path.join(src, 'scores.jsonl')) if ln.strip()]
    kp_by_tag = {}
    for r in rows:
        if 'tag' in r:
            kp_by_tag[r['tag']] = max(kp_by_tag.get(r['tag'], 0), int(r.get('kp', 0)))
    os.makedirs(dst)
    dropped_files, linked, copied = copy_kept_files(src, dst, link, kp_by_tag)
    kept = [r for r in rows if not ('tag' in r and is_power(r['tag'], kp_by_tag))]
    with open(os.path.join(dst, 'scores.jsonl'), 'w') as g:
        for r in kept:
            g.write(json.dumps(r) + '\n')
    gone = sorted({r['tag'] for r in rows if 'tag' in r and is_power(r['tag'], kp_by_tag)})
    write_manifest(src, dst, gone)
    log(f'activity_reseed: {src} -> {dst}: kept {len(kept)} of {len(rows)} scores entries; dropped {len(gone)} power '
        f'candidates ({", ".join(gone) or "none"}) and {len(dropped_files)} files; {copied} copied, {linked} linked')
    return gone, dropped_files


def make_work_folder(src):
    """The self test's made-up work folder; returns the names of its files."""
    os.makedirs(src)
    rows = [{'tag': 'base', 'kp': 0, 'of': 1.0}, {'tag': 'k20i', 'kp': 0, 'of': 2.0}, {'endpoints': 7},
            {'tag': 'k20ip1', 'kp': 1, 'of': 3.0}, {'tag': 'k20ip1', 'kp': 1, 'tns': -1.0},
            {'tag': 'k20ip1m1', 'kp': 1, 'of': 4.0}, {'tag': 'k20ip1m1e35t', 'kp': 1, 'of': 5.0},
            {'tag': 'k20im1', 'kp': 0, 'of': 6.0}]
    with open(os.path.join(src, 'scores.jsonl'), 'w') as g:
        g.write(''.join(json.dumps(r) + '\n' for r in rows))
    files = ['base.route.xz', 'base.slack', 'k20i.route', 'k20i.err', 'k20ip1.route.xz', 'k20ip1.err',
             'k20ip1m1.slack', 'k20ip1m1e35t.rows', 'k20ip4.route', 'k20im1.route.xz', 'merged1.slack', 'loop.tsv',
             'act.tsv.xz']  # no run.json: a loop from before Part 257
    for f in files:
        open(os.path.join(src, f), 'w').write(f)
    return files


def check_manifest(dst):
    """Part 257: the reseeded folder's run.json: every field unrecorded but the power ones, which no cached candidate
    needs any more; the field list matches timing_loop.py's."""
    m = json.load(open(os.path.join(dst, 'run.json')))
    import timing_loop
    ok = set(timing_loop.MUST) <= set(m) and m['power'] is None and m['rows_activity'] is None
    ok &= all(m[f] == 'unrecorded' for f in timing_loop.MUST if f not in ('power', 'rows_activity'))
    pr, _ = timing_loop.compare_manifest(m, {f: 'x' for f in timing_loop.MUST}, {'base': 0}, set())
    ok &= len(pr) == len(timing_loop.MUST) - 3  # refused until --accept-unrecorded (grad: nothing cached it applies to)
    pr, _ = timing_loop.compare_manifest(m, {f: 'x' for f in timing_loop.MUST}, {'base': 0}, set(), True)
    return ok and pr == []


def refuses(src, dst):
    """Whether reseed stops on these folders."""
    try:
        reseed(src, dst, log=lambda s: None)
    except SystemExit:
        return True
    return False


def selftest():
    """The self test: a small made-up work folder, reseeded and checked."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    t = tempfile.mkdtemp(prefix='activity_reseed.')
    src, dst = os.path.join(t, 'src'), os.path.join(t, 'dst')
    files = make_work_folder(src)
    gone, _ = reseed(src, dst, link=True, log=lambda s: None)
    left = sorted(os.listdir(dst))
    kept = [json.loads(ln) for ln in open(os.path.join(dst, 'scores.jsonl'))]
    ok = gone == ['k20ip1', 'k20ip1m1', 'k20ip1m1e35t']
    ok &= left == sorted(['base.route.xz', 'base.slack', 'k20i.route', 'k20i.err', 'k20im1.route.xz', 'merged1.slack',
                          'loop.tsv', 'scores.jsonl', 'run.json'])  # k20ip4 (never scored) goes by its tag
    ok &= [r.get('tag') for r in kept] == ['base', 'k20i', None, 'k20im1']
    ok &= os.stat(os.path.join(dst, 'k20i.route')).st_ino == os.stat(os.path.join(src, 'k20i.route')).st_ino
    ok &= os.stat(os.path.join(dst, 'loop.tsv')).st_ino != os.stat(os.path.join(src, 'loop.tsv')).st_ino
    ok &= sorted(os.listdir(src)) == sorted(files + ['scores.jsonl'])  # SRC untouched
    ok &= check_manifest(dst)
    ok &= refuses(src, dst)  # an existing NEW
    open(os.path.join(src, 'activity.mult'), 'w').write('#\n')
    ok &= refuses(src, os.path.join(t, 'dst2'))  # a SRC that has activity multipliers
    ok &= not os.path.exists(os.path.join(t, 'dst2'))
    shutil.rmtree(t)
    print('activity_reseed:', 'SELF TEST PASS' if ok else 'SELF TEST FAIL')
    return ok


def main(argv):
    """The command line: the self test, or one reseed."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    if argv == ['--selftest']:
        sys.exit(0 if selftest() else 1)
    args = [a for a in argv if a != '--link']
    unknown = [a for a in args if a.startswith('-')]
    if unknown or len(args) != 2:
        from flowcheck import Problems
        p = Problems('activity_reseed.py')
        for a in unknown:
            p.add(f'unknown option {a}')
        if len(args) - len(unknown) != 2:
            p.add('expected SRC_WORK_DIR and NEW_WORK_DIR')
        p.stop_if_any(__doc__.split('\n\n')[0])
    reseed(args[0], args[1], link='--link' in argv)


if __name__ == '__main__':
    main(sys.argv[1:])
