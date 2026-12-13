# Settings provenance audit -- plan (2026-12-13)

**The ask** (the user, 2026-12-13 00:01): "scope out a strategy to verify that each of the best results achieved so
far actually ran as intended and did not have any outcomes from leaked or unintentionally combined settings that were
not understood to be active ... make certain that the documented results are in fact from the intended combination of
settings."

**What can go wrong.** Part 257's audit found four ways a run could differ from its documented command:
- **(a) Leaked environment.** A setting exported in the launching shell reached the router. Every launcher started
  routers from the shell's whole environment until Part 258.
- **(b) Silent last-one-wins.** A later layer replaced a value without a word. Examples: a settings file's value
  replaced by a job line or `--set`; `reorder_portfolio.py`'s two-ended pair replacing a file's
  `PD39ROUTE_SEARCH_BIDIR=0`.
- **(c) Inert settings believed active.** A child setting without its parent, a stage's setting with the stage off, or
  a 2024 / 2025 setting on a 2008 design.
- **(d) Reused state on resume.** Cached routes, scores, multipliers or gradients from a run with other options.

**What the records keep** (checked 2026-12-13 on samples; per-record coverage is step 0's job):
- 2008 batch runs (`GlobalRouterRuns/p249/adaptec1/`) keep the job line, the router's stderr, the route, and the
  `gr_verify` / `eval2008.pl` output.
- 2025 loops (`GlobalRouterTemp/p254/*/`) keep each candidate's stderr, its rows and tree files, `scores.jsonl` and the
  route (often `.xz`).
- Neither keeps the shell environment the run started in. So whether a leak happened cannot be read off the record; it
  can only be inferred, or ruled out by replay.
- The router binary is named in job lines (e.g. `./pd39route.p248`). Whether each record names a commit or hash, and
  whether the binary still exists, is **unverified**.

## The method: replay in a sealed environment

A route depends only on the router build, the inputs and the settings. pd39route gives the same routes at any thread
count and on Mac and Linux (Parts 118, 123), and the speculative portfolio is byte-identical by construction (Part 168).
So the strongest check is this: rebuild the documented router, run the **documented command in a sealed environment**
(Part 258: nothing from the shell, every setting listed and checked by the router), and compare with the recorded route
byte for byte.
- **Identical:** the documented settings fully explain the result. No leak, no unseen layer, and no inert setting that
  mattered. The replay's own `setting ignored:` lines then say which documented settings were inert. That is (c),
  settled exactly.
- **Different:** investigate before believing the number. Diff the stderr echo lines first: a mechanism line in the
  original that the replay lacks names the leaked setting.
- **Exact scores without identical bytes:** treat as a pass. The 2025 OpenROAD power reading moves ~4e-5 between
  sessions on the same route (Part 215), so 2025 compares routes first and scores to that tolerance.

Where a full replay is too long, replay the **last step that produced the recorded route** from its saved inputs. For
example:
- a 2025 loop's best candidate: one router run from its kept `.rows` / `.tree` / slack / multiplier files;
- the cg-LNS records: the late-stage restart from the merged route.

The earlier steps only chose which inputs to feed it, and their scores came from the independent evaluators.

## Steps

0. **Inventory (no runs; ~1 h).** List every best result the documentation claims (`CLAUDE.md`, the Part tables), each
   with:
   - its documented command;
   - its route file and, if kept, its stderr;
   - its router binary or commit;
   - whether those still exist.

   The set:
   - ISPD 2008 standard flow, sixteen designs (Part 249);
   - ISPD 2008 off-flow records: newblue3 30914 (Part 233), bigblue4 88 (Part 234);
   - ISPD 2024, thirteen designs (Parts 123 / 216);
   - ISPD 2025, twelve designs: the per-design bests behind the blind-six and twelve-design sums (Parts 189-254).

   Output: `GlobalRouterRuns/audit/inventory.tsv`.

1. **Static screen (no runs; ~1-2 h, a script).** For every kept stderr, check each mechanism echo line (e.g.
   `slow tier plateau stop: ...`, `region stage batched ...`, `skip giant nets ...`) against the documented settings
   (a table from echo line to setting). This catches any echo that the documented command cannot explain: (a) or (b)
   proven by the record itself. Run Part 257's `kNeeds` rules on each documented command for (c). For 2025 records,
   check each candidate's stderr lines (classes, rows, multipliers, `kp`) against its tag and the loop's options, and
   the loop log for resumes and reuses (d).
   - Limit: a setting with no echo line cannot be seen this way. A clean screen supports "no leak seen", not "no leak".

2. **Exact replays, cheap first.** Each takes minutes to a few hours, at most 3 at a time, mempool designs alone.
   - The eleven zero-overflow 2008 designs, from their no-slow-tier runs (Part 249: 3511 s for all twelve, newblue1
     included).
   - The 2024 thirteen (Part 123: mempool_cluster_ranking 461 s, the rest less).
   - Each 2025 record's final candidate, replayed from its saved inputs (one router run each).
   - The 2008 residues' kept runs (newblue4, bigblue4, newblue7, newblue3: hours each), one run each, not the portfolio.

3. **Long or unreproducible records, by final step.**
   - newblue3 30914 and bigblue4 88: replay the late-stage restart from their merged routes. The HiGHS steps before it
     produced the merged route itself, which is checked as an input.
   - mempool_cluster (visible and blind): replay the best candidate from its saved rows, not the 20-30 h loop. Visible
     mempool_cluster's folder is on the stopped cloud instance, so this needs the user's go-ahead.

4. **Report.** A table with one row per record: documented command, replay result (identical / scores equal / differs
   / not replayable and why), inert settings found, leak evidence. Each record that differs gets a correction in its
   Part, not a deletion. The rule from "Claims and evidence" applies: a record that cannot be replayed is marked
   **unverified**, with the reason.

## Preconditions

- Part 258 committed: the sealed launchers, and the router's seal check, which is the replay's guarantee that nothing
  else reaches it.
- Old router builds: rebuilt from their commits into fresh binary names, never over an existing binary.
- The ISPD 2008 evaluator fetched (`gr/fetch_eval2008.sh`). The contest's OpenROAD and evaluator for the 2025 scores.

## Cost (estimates, unverified until step 0)

- Steps 0-1: ~2-3 h of scripting, no routing.
- Step 2: ~10-20 h of Mac time in batches of 3.
- Step 3: ~5-10 h on the Mac.
- The visible mempool_cluster replay needs the cloud instance (the user's yes, after 2026-12-23 like option C).

## Results: steps 0 and 1 (2026-12-13 00:17-00:45 EST)

Scripts and outputs are in `~/Code/GlobalRouterRuns/audit/`: `inventory.py` writes `inventory.tsv`, and `screen.py`
writes `screen.tsv` and `screen.out`. No routing was run. The screen's start-up calibrations start a recorded build and
stop it at its first "pattern round" line.

**Step 0** found 43 records: 18 for ISPD 2008, 13 for 2024 and 12 for 2025.
- Routes are kept for 2008 and 2025. No 2024 route is kept: only its stderr and its score.
- Every record has a log.
- Per-candidate stderr is kept for every record but blind mempool_cluster (Part 227), whose work folder is gone.
- No record's log names its router build. Since 2026-12-13 every launcher writes a `record:` line (Part 258).

**Step 1** ran 144 checks: 0 flags, 3 gaps.

| check | what it compares | result |
|---|---|---|
| N, names | every setting the kept stderr names, and every `NAME=value` it prints, against the documented configuration (settings files as of the run's date, from git, or Part 216's frozen copies, plus the job line or the loop's timing settings) | all 43 records clean. The 14 two-step 2008 records' layers replace values only where documented (`speed08.env` over `standard.env` / `fast08.env`; the job line's `VROUTE_SLOW_ROUNDS=0` or spread) |
| S, start-up block | the recorded run's lines before its first pattern round, against the same build under the documented configuration in a clean environment | 29 of 29 identical: the sixteen Part 249 runs (`pd39route.p248`) and the thirteen 2024 runs (Part 216's frozen `pd39route`). 2 gaps: newblue3 30914 and bigblue4 88 ran `./pd39route` of 2026-12-06, which was not kept, and their last step has no pattern stage |
| K, inert settings | Part 257's rules on each documented configuration | the 14 two-step 2008 records carry four slow-tier settings that are inert at `VROUTE_SLOW_ROUNDS=0` (`PD38ROUTE_SLOW_BATCH`, `_SPREAD`, `PD39ROUTE_SLOW_PLATEAU`, `PD9ROUTE_SLOW_PIECES`), as documented in Part 249's design; none elsewhere |
| T, 2025 tags | each candidate's start-up lines against its tag (classes k3/4, k3/2, k3 and kp; rows, tree and gradient files its own; activity multipliers only where the loop used them and kp > 0); every line of a known kind; the 2024 standard's lines equal across candidates | 11 of 11 clean. 1 gap: blind mempool_cluster has no candidate stderr |
| L, 2025 loops | the claimed value in the loop's own log or scores; resumes, reuses and ignored options | 12 of 12 found. The resumes and reuses are those the Parts document |

**What this supports:** no record's kept logs show a setting outside its documented configuration. Every 2008 and 2024
record's start-up is exactly what its documented configuration gives on its own build.

**Limits:**
- A setting with no echo line cannot be seen by this screen, so it supports "no leak seen", not "no leak".
- Step 2's replays settle that.
- The 2025 records' build (the `gr/pd39route` of 2026-12-09) was removed in Part 258's rebuild. `pd39route.p248` is
  the stand-in (unverified).

## Results: step 2, cheap replays (2026-12-13 00:41-01:24 EST)

Every replay ran the record's own build in a clean, unsealed environment built from nothing but its documented settings
(the settings files as they stood in git just before the record's date, plus the command's explicit values), and was
compared with the record exactly. Scripts and outputs: `~/Code/GlobalRouterRuns/audit/replay.py`, `replay_*.out` /
`.tsv`; replay routes in `~/Code/GlobalRouterTemp/audit/replay/`.

| Set | Records | Build (SHA-256, first 16) | Compared | Result |
|---|---|---|---|---|
| ISPD 2008, zero overflow (Part 249, no-slow-tier runs) | 12 | `gr/pd39route.p248` (e36755d54630b5ea) | route file, byte for byte | **12 identical** (82-522 s each) |
| ISPD 2024 (Part 216) | 13 | `p216/frozen/pd39route` (90cbebf16607282b) | whole stderr trace (no route was kept), times removed | **13 trace-identical** (61-68 lines each: every stage's overflow, wire, vias and the final score) |
| ISPD 2025 (Parts 245, 253, 254) | 10 | `gr/pd39route.p248` | route file, byte for byte | **10 identical** (3-174 s each) |

Not replayed in this step:
- **visible mempool_cluster** (Part 243): its rows, tree and merged slack files (`/home/ubuntu/runs/visible/`) and its
  unzipped design are only on the stopped Oracle Cloud instance; a CI runner has neither them nor the memory. The user
  (2026-12-13 00:44): every Oracle Cloud run waits until 2026-12-24 or later. Step 3, on the user's yes then.
- **blind mempool_cluster** (Part 227): the answer candidate's stderr was not kept (step 0's gap), so its inputs cannot
  be rebuilt from the record. **Unverified**.
- **newblue3 30914 and bigblue4 88** (Parts 233-234): the build that made them was not kept (step 1's gap). Step 3:
  both identical (below).
- **The four 2008 residues** (newblue4 132, bigblue4 130, newblue7 56, newblue3 31384), the rest of step 2: replayed
  01:24-02:14 EST from the run each portfolio kept (newblue4 and newblue3 no slow tier; bigblue4 spread 80; newblue7
  spread 64), build `gr/pd39route.p248`: **4 routes byte-identical** (newblue4 636 s, newblue3 1518 s, bigblue4 1628 s,
  newblue7 2961 s; `replay_res08.out`). Step 2 is complete: **39 of 39 replayable records identical.**

A correction to how the 2024 replays were first judged: the first comparison kept the slow tier's per-round timing
breakdown (`(search ..., commit ..., ...)`, in seconds) and so reported all thirteen as differing at that line; every
routing number on it matched. The comparison now removes that breakdown like every other time, and all thirteen are
identical (`replay.py recheck g24`).

What this shows: for these 39 records, the documented build and documented configuration reproduce the record exactly.
Nothing that was not documented (a leaked variable, an unseen setting) changed any of them: had it done so, a replay
without it would differ.

## Results: step 3, the two hotspot records (2026-12-13 10:15-10:20 EST)

The user (2026-12-13 10:15): "Go ahead with step 3". newblue3 30914 (Part 233) and bigblue4 88 (Part 234) were each
finished by a late-stage restart from a merged route (the HiGHS window re-solve put back into the whole design). That
restart was replayed. `./pd39route` of that day had been rebuilt since, so the build was remade from git:

- **Source.** The router's four source files last changed in 00d9c88 (2026-11-30 02:02). The next change, 1abeb5a,
  came on 2026-12-07 at 01:37, after both restarts (15:10 and 20:47 on 2026-12-06). One build covers both records:
  `git archive 3d11b39` (the last commit before 15:10), built with USAGE.md's g++ line into a fresh binary,
  `gr/pd39route.p233r`. Keep this binary.
- **Settings.** `@standard.env @fast08.env @speed08.env`, plus the jobs' explicit `PD3ROUTE_LA_FROM=<merged route>
  PD19ROUTE_RECLAIM_FALLBACK=0 PD5ROUTE_REGION=0`. The files come from git at 3d11b39; they are unchanged at b8a3d18,
  bigblue4's commit.
- **Inputs.** The merged routes, decompressed from the kept `.xz` copies to the paths their jobs name
  (`~/Code/GlobalRouterTemp/p233/nb3_lns3_merged.route`, `.../p234/bb4_r2w60_merged.route`), then deleted again.

Record line (`settings_env.py` did not exist on 2026-12-06, so its fields were computed from the 2026-12-06 tree):

    record: router pd39route.p233r (gr/pd39route.p233r) sha256 a74f2d58c793a9f8 built 2026-12-13 10:16:32; source
    3d11b39 (router files as of 00d9c88) sha256 ca0d3d5f71e24f84; config @standard.env @fast08.env @speed08.env
    PD3ROUTE_LA_FROM=... PD19ROUTE_RECLAIM_FALLBACK=0 PD5ROUTE_REGION=0 -> 52 settings sha256 8e4af2230f2ca4fe
    (newblue3) / 14a83fac840ffbbc (bigblue4; they differ only in PD3ROUTE_LA_FROM)

| Record | Merged route (sha256, first 16) | Replay | Result |
|---|---|---|---|
| newblue3 30914, max 420, wirelength 10693492 (`p233/p233_lns3.route.gz`) | 80133fed8b0a93f0 | 146 s (recorded 144 s) | **byte-identical** |
| bigblue4 88, max 8, wirelength 24710892 (`p234/p234_r2w60.route.gz`) | 646382356dbe91e5 | 203 s (recorded 230 s) | **byte-identical** |

Scripts and outputs: `replay.py step3`, `replay_step3.out` and `.tsv`.

What this replay does not cover: the steps that produced the merged routes, which were not rerun. Those steps are the
column-generation master on HiGHS's interior-point solver, 6 threads, and the piecewise search with time limits
(3-6 h on newblue3, ~16 min on bigblue4). What is kept for them:
- the binary: `GlobalRouterTemp/p233/cgbound233l`, the same file as `p234/cgbound234` (sha256 5d36c922840dae04);
  `gr/cgbound.cpp` has not changed since e30b64b (2026-12-05 16:19);
- the scripts: `p233/lns3.sh`, `p234/bb4b.sh`;
- the logs: `nb3_lns3.out` / `.err`, `bb4_r2w60.out` / `.err`;
- each merged route, whose 2D overflow when merged (30914 / 88, in `lns3.log` / `r2w60.log`) is the restart's
  starting point.

Whether the chain would give the same merged route again is **unverified**. It uses time limits and threads, so an
identical rerun is not expected. A rerun would test whether the method reaches a similar score, not provenance.
The records themselves rest on the kept merged routes, which are now shown to give the recorded routes under the
documented build and settings.

**Steps 2 and 3 together: 41 of 41 replayable records identical.** Not replayed: visible mempool_cluster (Oracle
Cloud, waiting until 2026-12-24 or later) and blind mempool_cluster (**unverified**: the candidate's stderr was not
kept).

