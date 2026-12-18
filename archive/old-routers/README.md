# Retired router generations

Moved here from `gr/` on 2026-12-17 (git tag `pre-archive-2026-12-17` marks the repository just before the move).
They are the routers no script, build file, include or workflow step still used. Their sources are unchanged, and
`git mv` keeps their history (`git log --follow archive/old-routers/<name>.cpp`).

**Rebuilding a result.** Every result in `HISTORY_COST_SWEEP.md` quotes `gr/<name>.cpp`. For the names below, read
`archive/old-routers/<name>.cpp` instead. Build as before, from this folder, with the same flags the log gives, e.g.:

    cd archive/old-routers && g++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -pthread -o <name> <name>.cpp

Some include a header from `gr/` (`gr_io.h`, `g24_io.h`): add `-I ../../gr`. These programs are no longer built by
CI on every push, so a compiler change could break one without a warning; the tag's CI runs were their last checks.
A result from before 2026-12-17 can also be rebuilt exactly by checking out the tag.

The 57 programs:

- `ac1route`
- `ac2route`
- `aroute`
- `broute`
- `croute`
- `droute`
- `eroute`
- `fr1route`
- `fr2route`
- `fr5route`
- `fr6route`
- `fr7route`
- `froute`
- `fw1route`
- `g24_lroute`
- `groute`
- `hroute`
- `iroute`
- `jroute`
- `kr1route`
- `kroute`
- `lroute`
- `mroute`
- `mt1route`
- `mt2route`
- `nproute`
- `nroute`
- `nv10route`
- `nv12route`
- `nv1route`
- `nv4route`
- `nv5route`
- `nv6route`
- `nv7route`
- `nv8route`
- `nv9route`
- `oroute`
- `pd24route`
- `pd25route`
- `pd26route`
- `pd27route`
- `pd28route`
- `pd29route`
- `pd30route`
- `pd31route`
- `pd32route`
- `pd36route`
- `proute`
- `qroute`
- `rroute`
- `troute`
- `uroute`
- `vr1route`
- `wroute`
- `xroute`
- `yroute`
- `zroute`
