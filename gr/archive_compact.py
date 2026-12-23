#!/usr/bin/env python3
"""archive_compact.py -- shrink the run archive (~/Code/GlobalRouterRuns) without losing a result.

1. Hash the uncompressed content of every solution file (*.route, *.g24sol, *.sol, and their .gz)
   anywhere in the archive (2026-10-15: the per-Part folders and instruments/ too, not only runs/ and
   la_from/), except the 2025 evaluation setup (ispd25eval/, whose scripts name their route files)
   and Instruments traces -- resumable: hashes go to ARCHIVE_HASHES.tsv as they are computed.
2. Duplicates (same content hash): keep the earliest file, delete the others. Every deletion is
   written to ARCHIVE_MANIFEST.tsv first (removed path, hash, kept path), so a summary's route can
   always be found.
3. Re-compress every kept file to .xz (xz -6): the new file is decompressed and re-hashed before the
   old one is removed. The manifest's kept paths are updated to the .xz names.

Files of runs still in progress (a .stderr.tmp beside them, or modified in the last 3 hours) are left
alone. Read archived routes with `xz -dc` (or `gunzip -c` for ones not yet converted).

  nice -n 19 python3 gr/archive_compact.py [--dry-run]
"""
import hashlib
import os
import subprocess
import sys
import time

ROOT = os.path.expanduser('~/Code/GlobalRouterRuns')
HASHES = os.path.join(ROOT, 'ARCHIVE_HASHES.tsv')
MANIFEST = os.path.join(ROOT, 'ARCHIVE_MANIFEST.tsv')
LOG = os.path.join(ROOT, 'ARCHIVE_COMPACT.log')
KINDS = '.route', '.g24sol', '.sol'
SUFFIXES = KINDS + tuple(k + '.gz' for k in KINDS)
SKIP_DIRS = ('ispd25eval',)  # top-level folders left alone
DRY = '--dry-run' in sys.argv


def log(msg):
    """Prints a message with the time and adds it to the log file."""
    line = time.strftime('%Y-%m-%d %H:%M:%S ') + msg
    print(line, flush=True)
    with open(LOG, 'a') as f:
        f.write(line + '\n')


def stem(path):
    """The path without its compression ending and its route kind's ending."""
    for s in ('.gz', '.xz'):
        path = path.removesuffix(s)
    for s in KINDS:
        if path.endswith(s):
            return path[:-len(s)]
    return path


def kind(path):
    """The route kind's ending of a path (one of KINDS)."""
    for s in ('.gz', '.xz'):
        path = path.removesuffix(s)
    for s in KINDS:
        if path.endswith(s):
            return s
    raise ValueError(path)


def in_progress(path):
    """Whether a run may still be writing this file: young, empty, open, or its stderr still temporary."""
    st = stem(path)
    if os.path.exists(st + '.stderr.tmp') or time.time() - os.path.getmtime(path) < 3 * 3600:
        return True
    # 2026-10-15: a run blocked before writing its solution left an empty output, hours old, still
    # open -- the age test passed it and it was compressed. Empty files and files any process has
    # open are in progress too.
    if os.path.getsize(path) == 0:
        return True
    return subprocess.run(['lsof', '-t', '--', path], capture_output=True).returncode == 0


def content_hash(path, xz=False):
    """md5 of the uncompressed content; xz=True reads `path` as xz whatever its name (the .xz.tmp)."""
    h = hashlib.md5(usedforsecurity=False)  # a content comparison, not security
    if path.endswith('.gz'):
        p = subprocess.Popen(['gunzip', '-c', path], stdout=subprocess.PIPE)
        src = p.stdout
    elif xz or path.endswith('.xz'):
        p = subprocess.Popen(['xz', '-dc', path], stdout=subprocess.PIPE)
        src = p.stdout
    else:
        p, src = None, open(path, 'rb')
    while True:
        b = src.read(1 << 22)
        if not b:
            break
        h.update(b)
    if p:
        if p.wait() != 0:
            raise RuntimeError('decompress failed: ' + path)
    else:
        src.close()
    return h.hexdigest()


def candidates():
    """Every route file under the archive that may be compacted, sorted."""
    out = []
    for top in sorted(os.listdir(ROOT)):
        if top in SKIP_DIRS or not os.path.isdir(os.path.join(ROOT, top)):
            continue
        for d, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [x for x in dirs if not x.endswith('.trace')]
            paths = [os.path.join(d, f) for f in files if f.endswith(SUFFIXES)]
            out += [p for p in paths if not os.path.islink(p) and not in_progress(p)]
    return sorted(out)


def hash_files(files, known):
    """Step 1: hashes every file not hashed since it last changed, into known and the hash list."""
    for i, p in enumerate(files):
        st = os.stat(p)
        k = known.get(p)
        if k and k[0] == st.st_size and k[1] == st.st_mtime:
            continue
        h = content_hash(p)
        known[p] = st.st_size, st.st_mtime, h
        with open(HASHES, 'a') as f:
            f.write(f'{p}\t{st.st_size}\t{st.st_mtime}\t{h}\n')
        if i % 25 == 0:
            log(f'hashed {i + 1}/{len(files)}')


def add_to_manifest(line):
    """Adds one line to the manifest."""
    with open(MANIFEST, 'a') as f:
        f.write(line + '\n')


def drop_duplicates(files, known):
    """Step 2: keeps the earliest file of each content (an archived .gz before a raw copy); returns the files kept."""
    groups = {}
    for p in files:
        groups.setdefault(known[p][2], []).append(p)
    freed = 0
    kept = []
    for h, ps in groups.items():
        ps.sort(key=lambda p: (not p.startswith(os.path.join(ROOT, 'runs')), not p.endswith('.gz'),
                               known[p][1], p))
        keep = ps[0]
        kept.append(keep)
        for p in ps[1:]:
            freed += known[p][0]
            if not DRY:
                add_to_manifest(f'{p}\t{h}\t{keep}')
                os.remove(p)
    log(f'duplicates: {sum(len(v) - 1 for v in groups.values())} files removed, {freed / 1e9:.1f} GB')
    return kept


def recompress(p, h):
    """Writes p as .xz and removes it once the copy's content hash is h: (size before, size after), or None."""
    dst = stem(p) + kind(p) + '.xz'
    tmp = dst + '.tmp'
    src = subprocess.Popen(['gunzip', '-c', p] if p.endswith('.gz') else ['cat', p], stdout=subprocess.PIPE)
    with open(tmp, 'wb') as out:
        subprocess.run(['xz', '-6', '-T4', '-c'], stdin=src.stdout, stdout=out, check=True)
    if src.wait() != 0 or content_hash(tmp, xz=True) != h:
        os.remove(tmp)
        log('VERIFY FAILED, kept the original: ' + p)
        return None
    os.replace(tmp, dst)
    sizes = os.path.getsize(p), os.path.getsize(dst)
    os.remove(p)
    add_to_manifest(f'{p}\t{h}\t{dst}\t(re-compressed)')
    return sizes


def recompress_all(kept, known):
    """Step 3: re-compresses the kept files to .xz, each verified."""
    before = after = 0
    for i, p in enumerate(sorted(kept)):
        if p.endswith('.xz'):
            continue
        sizes = recompress(p, known[p][2])
        if sizes is None:
            continue
        before += sizes[0]
        after += sizes[1]
        if i % 10 == 0:
            log(f'compressed {i + 1}/{len(kept)}: {before / 1e9:.1f} GB -> {after / 1e9:.1f} GB so far')
    log(f'done: re-compressed {before / 1e9:.1f} GB -> {after / 1e9:.1f} GB')


def main():
    """Hashes the files, removes duplicates and compresses the rest (see the top of the file)."""
    known = {}
    if os.path.exists(HASHES):
        for line in open(HASHES):
            p, size, mtime, h = line.rstrip('\n').split('\t')
            known[p] = int(size), float(mtime), h
    files = candidates()
    log(f'start{" (dry run)" if DRY else ""}: {len(files)} files, {len(known)} already hashed')
    hash_files(files, known)
    kept = drop_duplicates(files, known)
    if not DRY:
        recompress_all(kept, known)


if __name__ == '__main__':
    main()
