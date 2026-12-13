#!/bin/bash
# la_threads.sh -- idea #10 (recaps/unexplored-2026-11-26.md) on the cloud instance: does layer assignment get faster with
# more threads once paging is out of the picture? Part 224 could not tell on the 24 GB Mac: every run of
# mempool_cluster_ranking peaked at 22.9-27.4 GB, and swapping 8-77 GB per run moved wall time by +-15% at a fixed
# thread count, more than the thread count did (8 threads 543-641 s, 10 threads 495-619 s, 12 threads 596-640 s).
#
# Run by the launcher (`<launcher> la-threads`) as the transient systemd unit gr-la, never beside the mempool_cluster
# loop. For each thread count in THREADS (default: 8 10 12 16, those <= nproc), REPEAT times (default 2), interleaved
# (8 10 12 16 8 10 12 16, so slow drift does not favour one count): pd39route on mempool_cluster_ranking with the 2024
# standard (@standard.env @standard24.env @fast24.env, as Part 224) plus PD37ROUTE_THREADS=N PD37ROUTE_BATCH_TRACE=1,
# through gr-logged (wall clock, CPU, the unit's cgroup CPU and memory peak, memory sampled every 10 s).
#
# Per run, ~/runs/la_threads/:
#   tN_rI.log            the router's output, time-stamped (the stage report is at its end)
#   tN_rI.g24sol.gz      the first run's solution, compressed (the others are deleted once hashed: ~1 GB each)
# and one line in summary.tsv: threads, repeat, exit, wall, user + sys CPU, cgroup CPU, peak RSS, swap in / out during
# the run (pages, /proc/vmstat), layer assignment round 0 (s, from the stage report), the router's own score, the
# solution's SHA-256. Checks, written to verdict.txt at the end: every solution byte-identical (the routes must not
# depend on the thread count), no swapping in any run, and whether the hash equals the Mac's Part 224 route
# (REF_SHA256; a mismatch is reported, not fatal: the router source has moved on since 36ae00e).
set -u
REPO="$HOME/Code/Global Router"
D="$HOME/runs/la_threads"
GL="$HOME/bin/gr-logged"
CAP="$REPO/gr/bench/ispd24/mempool_cluster_ranking.cap"
NET="$REPO/gr/bench/ispd24/mempool_cluster_ranking.net"
REF_SHA256=${REF_SHA256:-45ba6ed31d0d8e4c6825c79f7a15d3ec623cc1fbdac8955af380c4eb33c47b6e}   # Part 224, b8b, uncompressed
NP=$(nproc)
THREADS=${THREADS:-$(for t in 8 10 12 16; do [ "$t" -le "$NP" ] && printf '%s ' "$t"; done)}
REPEAT=${REPEAT:-2}
# recovery (2026-12-07): an earlier attempt with a failed run would leave its .done markers and make a rerun skip every
# run; set it aside (kept, not deleted) and start fresh. Completed attempts with no failure resume as before.
if [ -s "$D/summary.tsv" ] && awk -F'\t' 'NR > 1 && $3 != 0 {f = 1} END {exit !f}' "$D/summary.tsv"; then
  A="$D.failed-$(date -u +%Y%m%dT%H%M%SZ)"
  mv "$D" "$A" && echo "an earlier attempt had failed runs; set aside as $A"
  [ -f "$HOME/runs/la_threads.log" ] && cp "$HOME/runs/la_threads.log" "$A/la_threads.log.before"
fi
[ -f "$CAP" ] && [ -f "$NET" ] || { echo "missing $CAP or $NET (push sends them; setup installs them)"; exit 1; }
[ -x "$REPO/gr/pd39route" ] || { echo "missing $REPO/gr/pd39route (run setup)"; exit 1; }
# Part 257 (the user, 2026-12-12: "any attempt to resume must verify that the selected options are compatible with the
# ones from the run being resumed"): what every run's result depends on -- the router build, the design, and every
# router setting the runs get (the settings files and this shell's environment, as the router itself lists them; the
# thread count is per run). An earlier attempt is resumed only if it recorded the same; otherwise it is set aside.
# Part 258: the settings come only from the files (gr/settings_env.py); nothing in this shell reaches the router.
config() {
  ( cd "$REPO/gr" &&
    echo "router $(sha256sum ./pd39route | cut -c1-64)"
    echo "design $(sha256sum "$CAP" | cut -c1-64) $(stat -c %s "$NET")"
    python3 settings_env.py settings @standard.env @standard24.env @fast24.env 2> /dev/null | sed 's/=/ /' )
}
CONF=$(config)
if [ -d "$D" ] && ls "$D"/*.done > /dev/null 2>&1; then
  if [ ! -f "$D/config.txt" ]; then
    A="$D.unrecorded-$(date -u +%Y%m%dT%H%M%SZ)"
    mv "$D" "$A" && echo "resume check: the earlier attempt recorded no config.txt, so it cannot be verified; set aside as $A"
  elif [ "$(cat "$D/config.txt")" != "$CONF" ]; then
    A="$D.different-$(date -u +%Y%m%dT%H%M%SZ)"
    echo "resume check: the earlier attempt ran with a different router, design or settings:"
    diff "$D/config.txt" <(printf '%s\n' "$CONF") | sed 's/^/  /'
    mv "$D" "$A" && echo "set aside as $A; starting fresh"
  else
    echo "resume check: compatible with $D/config.txt (same router build, design and settings)"
  fi
fi
mkdir -p "$D"
printf '%s\n' "$CONF" > "$D/config.txt"
"$GL" la-verify-inputs sha256sum --strict -c "$HOME/logs/inputs24-MANIFEST.sha256" ||
  { echo "the design does not match ~/logs/inputs24-MANIFEST.sha256; not run"; exit 1; }

# settings_env.py (above): the settings files, line by line, never sourced (fast08.env-style values can hold ';'; CLAUDE.md)
vm() { awk -v k="$1" '$1 == k {print $2}' /proc/vmstat; }

{
  printf '== %(%Y-%m-%dT%H:%M:%S%z)T la_threads: threads "%s", repeat %s, nproc %s, %s\n' -1 "$THREADS" "$REPEAT" "$NP" \
    "$(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
  lscpu | grep -E '^(Thread|Core|Socket|NUMA node\(s\))'
  free -g | head -2
  echo "router $(git -C "$REPO" rev-parse HEAD), binary $(sha256sum "$REPO/gr/pd39route" | cut -c1-64)"
} | tee -a "$D/plan.txt"
[ -s "$D/summary.tsv" ] || printf 'threads\trepeat\texit\twall_s\tcpu_s\tcgroup_cpu_s\tpeak_rss_kb\tswap_in_pages\tswap_out_pages\tla_round0_s\tscore\tsha256\n' > "$D/summary.tsv"

cd "$REPO/gr" || exit 1
for i in $(seq 1 "$REPEAT"); do
  for t in $THREADS; do
    n="t${t}_r$i"
    if [ -f "$D/$n.done" ]; then echo "$n done already; skipped"; continue; fi
    si0=$(vm pswpin); so0=$(vm pswpout)
    (
      # Part 258: an environment built from nothing and sealed (pd39route stops on any setting not listed)
      vars=()
      while IFS= read -r l; do vars[${#vars[@]}]="$l"; done < <(python3 settings_env.py env --log "$D/$n.settings.log" \
        --router ./pd39route @standard.env @standard24.env @fast24.env PD37ROUTE_THREADS="$t" PD37ROUTE_BATCH_TRACE=1 || echo SETTINGS_FAILED=1)
      case " ${vars[*]} " in *' SETTINGS_FAILED=1 '*) echo "$n: the settings do not load; see $D/$n.settings.log"; exit 2 ;; esac
      GR_OUT="$D/$n.log" GR_CGROUP=1 GR_SAMPLE=10 GR_DESC="pd39route @standard.env @standard24.env @fast24.env PD37ROUTE_THREADS=$t mempool_cluster_ranking" \
        "$GL" "la-$n" env -i "${vars[@]}" ./pd39route "$CAP" "$NET" "$D/$n.g24sol"
    )
    rc=$?
    si1=$(vm pswpin); so1=$(vm pswpout)
    row=$(awk -F'\t' -v l="la-$n" '$3 == l {r = $0} END {print r}' "$HOME/logs/runs.tsv")
    wall=$(printf '%s' "$row" | cut -f5); usr=$(printf '%s' "$row" | cut -f6); sys=$(printf '%s' "$row" | cut -f7)
    rss=$(printf '%s' "$row" | cut -f8); cgc=$(printf '%s' "$row" | cut -f9)
    la=$(grep -a 'stage report: layer assignment, round 0' "$D/$n.log" | tail -n 1 | awk -F'|' '{gsub(/ /, "", $2); print $2}')
    score=$(grep -a 'stage report: write solution' "$D/$n.log" | tail -n 1 | awk -F'|' '{gsub(/ /, "", $8); print $8}')
    sha=""
    if [ -s "$D/$n.g24sol" ]; then
      sha=$(sha256sum "$D/$n.g24sol" | cut -c1-64)
      if ls "$D"/*.g24sol.gz > /dev/null 2>&1; then rm -f "$D/$n.g24sol"; else gzip -f "$D/$n.g24sol"; fi
    fi
    [ "$rc" -ne 0 ] || touch "$D/$n.done"   # a failed run is retried by the next attempt, never marked done
    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$t" "$i" "$rc" "$wall" \
      "$(awk -v u="${usr:-0}" -v s="${sys:-0}" 'BEGIN {printf "%.1f", u + s}')" "$cgc" "$rss" \
      "$((si1 - si0))" "$((so1 - so0))" "$la" "$score" "$sha" | tee -a "$D/summary.tsv"
  done
done

{
  printf '== %(%Y-%m-%dT%H:%M:%S%z)T verdict\n' -1
  awk -F'\t' -v ref="$REF_SHA256" 'NR > 1 {
      n++; if ($3 != 0) bad++; h[$12]++; if ($8 + $9 > 0) sw++; if ($12 == ref) same++
      w[$1] = w[$1] " " $4; l[$1] = l[$1] " " $10 }
    END {
      printf "runs %d, failed %d, distinct solutions %d (%s), runs that swapped %d, equal to the Mac'"'"'s Part 224 route %d\n",
        n, bad + 0, length(h), (length(h) == 1 ? "byte-identical at every thread count" : "NOT identical"), sw + 0, same + 0
      for (t in w) printf "  threads %s: wall s%s; layer assignment round 0 s%s\n", t, w[t], l[t]
    }' "$D/summary.tsv"
} | tee -a "$D/verdict.txt"
