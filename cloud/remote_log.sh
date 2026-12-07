#!/bin/bash
# remote_log.sh -- installed on the cloud instance as ~/bin/gr-logged by cloud/remote_setup.sh; every command the
# launchers (cloud/common.sh) run there goes through it.
#
#   gr-logged LABEL COMMAND [ARGS...]
#
# Records, for one command:
#   ~/logs/commands.log        START and END lines: ISO 8601 time with offset, label, host, the command, then its exit
#                              status, wall clock time, CPU time and memory
#   ~/logs/runs.tsv            one tab-separated line per finished command (the same numbers, for scripts)
#   ~/logs/out/STAMP-LABEL.log the command's output (stdout and stderr), every line prefixed with the time it was
#                              written; also copied to this script's stdout. GR_OUT=FILE appends it to FILE instead and
#                              writes nothing to stdout (the loop's ~/runs/SET.log)
#
# Time and memory come from three sources, because each misses something the others see:
#   /usr/bin/time -v (GNU time, from wait4): wall clock (to 0.01 s), user and system CPU of the command and every
#     descendant it waited for, and the peak resident set of the single largest process among them -- not their sum.
#   the command's control group (cgroup v2, GR_CGROUP=1; used inside the systemd units gr-setup and gr-loop, where
#     the group holds nothing else): CPU of every process in the group, including any that were not waited for
#     (cpu.stat usage_usec, delta over the command), the group's combined memory peak (memory.peak, kernel 5.19 and
#     later; it is the peak since the group was created, not per command) and its out-of-memory kills
#     (memory.events oom_kill, delta). This is the measure for the timing loop, where the OpenROAD session and
#     route_diff.py run side by side (Part 231: together they passed 200 GB on the Mac).
#   a sampler (GR_SAMPLE=SECONDS): /proc/meminfo, swap, load and the group's memory.current every SECONDS to
#     ~/logs/out/STAMP-LABEL.mem.tsv; END reports the sampled peaks (poll-based: a spike between samples is missed).
# Without /usr/bin/time (before the patch step installs it) wall clock and CPU come from bash ($EPOCHREALTIME and the
# `times` builtin, which counts waited-for descendants the same way) and the memory peak is left blank.
#
# Runs on Ubuntu 22.04's bash 5.1 (it uses $EPOCHREALTIME and printf %(...)T); not run on the Mac.
set -u
[ "${BASH_VERSINFO[0]}" -ge 5 ] || { echo "gr-logged needs bash 5 (\$EPOCHREALTIME), not $BASH_VERSION" >&2; exit 2; }
[ $# -ge 2 ] || { echo "usage: gr-logged LABEL COMMAND [ARGS...]" >&2; exit 2; }
LABEL=$(printf '%s' "$1" | tr -c 'A-Za-z0-9._-' '_')
shift
L="$HOME/logs"
mkdir -p "$L/out"
now() { printf '%(%Y-%m-%dT%H:%M:%S%z)T' -1; }
STAMP=$(printf '%(%Y%m%dT%H%M%S)T' -1)
OUT=${GR_OUT:-$L/out/$STAMP-$LABEL.log}
TF=$(mktemp)
CMDTEXT=${GR_DESC:-$(printf '%q ' "$@")}
CMDTEXT=${CMDTEXT//$'\n'/'\n'}   # one line per record
HOST=$(hostname -s)
export PYTHONUNBUFFERED=1   # so a Python command's lines are stamped when written, not when a buffer fills

cg_dir() { local c; c=$(sed -n 's/^0:://p' /proc/self/cgroup 2>/dev/null); [ -n "$c" ] && echo "/sys/fs/cgroup$c"; }
cg_val() { [ -r "$1" ] && awk -v k="$2" '$1==k {print $2}' "$1"; }
CG=""; CG_CPU0=""; CG_OOM0=""
if [ "${GR_CGROUP:-0}" = 1 ]; then
  CG=$(cg_dir)
  CG_CPU0=$(cg_val "$CG/cpu.stat" usage_usec)
  CG_OOM0=$(cg_val "$CG/memory.events" oom_kill)
fi

SAMPLER=""; MEMTSV=""
if [ "${GR_SAMPLE:-0}" -gt 0 ] 2>/dev/null; then
  MEMTSV="$L/out/$STAMP-$LABEL.mem.tsv"
  printf 'time\tmem_used_kb\tmem_avail_kb\tswap_used_kb\tload1\tcgroup_mem_kb\n' > "$MEMTSV"
  (
    while :; do
      awk -v t="$(now)" -v cg="${CG:+$CG/memory.current}" '
        /^MemTotal:/ {mt=$2} /^MemAvailable:/ {ma=$2} /^SwapTotal:/ {st=$2} /^SwapFree:/ {sf=$2}
        END {
          c = ""; if (cg != "" && (getline v < cg) > 0) c = int(v / 1024)
          getline l < "/proc/loadavg"; split(l, a, " ")
          printf "%s\t%d\t%d\t%d\t%s\t%s\n", t, mt - ma, ma, st - sf, a[1], c
        }' /proc/meminfo >> "$MEMTSV"
      sleep "$GR_SAMPLE"
    done
  ) &
  SAMPLER=$!
fi

stamp() {
  local line
  while IFS= read -r line || [ -n "$line" ]; do printf '%(%Y-%m-%dT%H:%M:%S%z)T %s\n' -1 "$line"; done
}

T0=$EPOCHREALTIME
START=$(now)
printf '%s START %s on %s: %s\n' "$START" "$LABEL" "$HOST" "$CMDTEXT" >> "$L/commands.log"
SIG=0
trap 'SIG=1' TERM INT HUP   # let the command end and the END line be written
TIMEBIN=${GR_TIME:-/usr/bin/time}   # GR_TIME: for the self-test only
TOFILE=${GR_OUT:+1}
# The wrapper's own settings stop here: the command must not inherit them. pd39route stops at start-up on any GR_
# variable its settings table lacks (gr/pd39_settings.h; 2026-12-07, all eight la_threads runs ended there with
# "unknown setting GR_CGROUP", GR_OUT, GR_DESC, GR_SAMPLE), and the timing loop's routers would do the same.
unset GR_OUT GR_DESC GR_CGROUP GR_SAMPLE GR_TIME
if [ -x "$TIMEBIN" ]; then
  if [ -n "$TOFILE" ]; then
    "$TIMEBIN" -v -o "$TF" "$@" 2>&1 | stamp >> "$OUT"; RC=${PIPESTATUS[0]}
  else
    "$TIMEBIN" -v -o "$TF" "$@" 2>&1 | stamp | tee -a "$OUT"; RC=${PIPESTATUS[0]}
  fi
  WALL=$(awk -F': ' '/Elapsed \(wall clock\)/ {n = split($2, p, ":"); s = 0; for (i = 1; i <= n; i++) s = s * 60 + p[i]; print s}' "$TF")
  USR=$(awk -F': ' '/User time/ {print $2}' "$TF")
  SYS=$(awk -F': ' '/System time/ {print $2}' "$TF")
  RSS=$(awk -F': ' '/Maximum resident set size/ {print $2}' "$TF")
else
  times > "$TF.t0"   # in this shell: a subshell's `times` starts from zero
  if [ -n "$TOFILE" ]; then
    "$@" 2>&1 | stamp >> "$OUT"; RC=${PIPESTATUS[0]}
  else
    "$@" 2>&1 | stamp | tee -a "$OUT"; RC=${PIPESTATUS[0]}
  fi
  times > "$TF.t1"
  # line 2 of `times` is the children's "XmY.YYYs XmY.YYYs" (user, system); the stamper's own CPU is included here
  ct() { awk -v f="$3" 'NR == 2 {gsub(/[ms]/, " "); v[0] = $1 * 60 + $2; v[1] = $3 * 60 + $4; print v[f]}' "$1"; }
  WALL=""
  USR=$(awk -v a="$(ct "$TF.t0" x 0)" -v b="$(ct "$TF.t1" x 0)" 'BEGIN {printf "%.2f", b - a}')
  SYS=$(awk -v a="$(ct "$TF.t0" x 1)" -v b="$(ct "$TF.t1" x 1)" 'BEGIN {printf "%.2f", b - a}')
  rm -f "$TF.t0" "$TF.t1"
  RSS=""
fi
T1=$EPOCHREALTIME
[ -n "$WALL" ] || WALL=$(awk -v a="$T0" -v b="$T1" 'BEGIN {printf "%.2f", b - a}')
END=$(now)
[ -n "$SAMPLER" ] && kill "$SAMPLER" 2>/dev/null && wait "$SAMPLER" 2>/dev/null

CG_CPU=""; CG_PEAK=""; CG_OOM=""
if [ -n "$CG" ]; then
  c1=$(cg_val "$CG/cpu.stat" usage_usec)
  [ -n "$CG_CPU0" ] && [ -n "$c1" ] && CG_CPU=$(awk -v a="$CG_CPU0" -v b="$c1" 'BEGIN {printf "%.2f", (b - a) / 1e6}')
  [ -r "$CG/memory.peak" ] && CG_PEAK=$(( $(cat "$CG/memory.peak") / 1024 ))
  o1=$(cg_val "$CG/memory.events" oom_kill)
  [ -n "$CG_OOM0" ] && [ -n "$o1" ] && CG_OOM=$(( o1 - CG_OOM0 ))
fi
S_MEM=""; S_SWAP=""
if [ -n "$MEMTSV" ]; then
  S_MEM=$(awk -F'\t' 'NR > 1 && $2 > m {m = $2} END {print m + 0}' "$MEMTSV")
  S_SWAP=$(awk -F'\t' 'NR > 1 && $4 > m {m = $4} END {print m + 0}' "$MEMTSV")
fi
[ "$SIG" = 1 ] && NOTE=" (signal received)" || NOTE=""
CPU=$(awk -v u="${USR:-0}" -v s="${SYS:-0}" 'BEGIN {printf "%.2f", u + s}')
SUMMARY="exit $RC$NOTE, wall ${WALL} s, cpu ${CPU} s (user ${USR} + sys ${SYS})"
[ -n "$RSS" ] && SUMMARY="$SUMMARY, max rss of one process ${RSS} KB"
[ -n "$CG_CPU" ] && SUMMARY="$SUMMARY, cgroup cpu ${CG_CPU} s"
[ -n "$CG_PEAK" ] && SUMMARY="$SUMMARY, cgroup memory peak ${CG_PEAK} KB"
[ -n "$CG_OOM" ] && SUMMARY="$SUMMARY, oom kills ${CG_OOM}"
[ -n "$S_MEM" ] && SUMMARY="$SUMMARY, sampled peak used ${S_MEM} KB, swap ${S_SWAP} KB"
printf '%s END %s on %s: %s\n' "$END" "$LABEL" "$HOST" "$SUMMARY" >> "$L/commands.log"
[ -s "$L/runs.tsv" ] || printf 'start\tend\tlabel\texit\twall_s\tuser_s\tsys_s\tmax_rss_kb\tcgroup_cpu_s\tcgroup_mem_peak_kb\toom_kills\tsampled_mem_peak_kb\tsampled_swap_peak_kb\toutput\tcommand\n' > "$L/runs.tsv"
printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$START" "$END" "$LABEL" "$RC" "$WALL" "$USR" "$SYS" \
  "$RSS" "$CG_CPU" "$CG_PEAK" "$CG_OOM" "$S_MEM" "$S_SWAP" "$OUT" "$CMDTEXT" >> "$L/runs.tsv"
[ -s "$TF" ] && cp "$TF" "$L/out/$STAMP-$LABEL.time"
rm -f "$TF"
printf '%s END %s: %s\n' "$END" "$LABEL" "$SUMMARY" >&2
exit "$RC"
