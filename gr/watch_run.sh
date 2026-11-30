#!/bin/bash
# watch_run.sh -- follow one long run and write an event line for each thing worth reporting (HISTORY_COST_SWEEP.md
# Part 226). Deterministic and token-free: a background Claude session (`claude --bg`) or a person reads the events
# file; this script does the watching. Plain bash 3.2 (macOS /bin/bash).
#
#   gr/watch_run.sh --pid PID --log FILE --events FILE [--pattern REGEX] [--done FILE] [--disk-min GB]
#                   [--interval SECONDS] [--path DIR]
#   gr/watch_run.sh --selftest
#
#   --pid       the run's process; when it is gone the run has ended (checked with ps, so a process of another user
#               counts as running)
#   --log       a file the run appends to: scores.jsonl for timing_loop.py, a router's stderr for a router run
#   --pattern   extended regex for the log lines that count as progress (default: every line). Each poll reports
#               only the newest matching line, so a chatty log gives at most one event per poll
#   --done      a file whose presence when the process is gone means the run finished (e.g. timing_loop.py's
#               --out solution, or run_batch.sh's .summary); absent: the end is reported as a failure. A .summary
#               without status=OK is a failure too
#   --disk-min  report when the volume of --path (default: the events file's folder) has fewer GB free (default 20),
#               again only after it has been back above the threshold
#   --interval  seconds between polls (default 60)
#
# Events, one per line, appended to --events: "<YYYY-MM-DD HH:MM:SS> <KIND> <text>", KIND one of START, PROGRESS,
# DISK, END, FAILURE. The script exits after END or FAILURE.

set -u

SELF="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"

selftest() {
  local t ok=1
  t=$(mktemp -d)
  # a run that writes two progress lines and a summary, then ends
  ( sleep 1; echo "noise"; echo "round 1 score -1.0"; sleep 1; echo "round 2 score -1.5"; sleep 1
    echo "job status=OK cost=1" > "$t/run.summary" ) > "$t/run.log" &
  local p=$!
  /bin/bash "$SELF" --pid "$p" --log "$t/run.log" --pattern 'round' --done "$t/run.summary" --events "$t/ev" --interval 1 \
    --disk-min 0
  grep -q ' START ' "$t/ev" || { echo "FAIL: no START"; ok=0; }
  grep -q ' PROGRESS round 2 score -1.5' "$t/ev" || { echo "FAIL: newest progress line not reported"; ok=0; }
  grep -q ' PROGRESS noise' "$t/ev" && { echo "FAIL: a line outside --pattern was reported"; ok=0; }
  grep -q ' END .*status=OK' "$t/ev" || { echo "FAIL: no END with the summary"; ok=0; }
  # a run that ends without its done file is a failure
  ( sleep 1 ) & p=$!
  /bin/bash "$SELF" --pid "$p" --log "$t/none.log" --done "$t/missing" --events "$t/ev2" --interval 1 --disk-min 0
  grep -q ' FAILURE ' "$t/ev2" || { echo "FAIL: a run without its done file was not a failure"; ok=0; }
  # a summary that is not OK is a failure
  echo "job status=FAIL" > "$t/bad.summary"
  ( sleep 1 ) & p=$!
  /bin/bash "$SELF" --pid "$p" --log "$t/none.log" --done "$t/bad.summary" --events "$t/ev3" --interval 1 --disk-min 0
  grep -q ' FAILURE .*status=FAIL' "$t/ev3" || { echo "FAIL: a non-OK summary was not a failure"; ok=0; }
  # the disk threshold: an impossible minimum reports once
  ( sleep 2 ) & p=$!
  /bin/bash "$SELF" --pid "$p" --log "$t/none.log" --events "$t/ev4" --interval 1 --disk-min 999999
  [ "$(grep -c ' DISK ' "$t/ev4")" = 1 ] || { echo "FAIL: the disk warning was not reported exactly once"; ok=0; }
  # a live process of another user (pid 1, launchd) is still running: no END after a few polls
  /bin/bash "$SELF" --pid 1 --log "$t/none.log" --events "$t/ev5" --interval 1 --disk-min 0 &
  p=$!
  sleep 3
  kill "$p" 2>/dev/null
  wait "$p" 2>/dev/null
  grep -q ' START ' "$t/ev5" || { echo "FAIL: no START for pid 1"; ok=0; }
  grep -qE ' (END|FAILURE) ' "$t/ev5" && { echo "FAIL: another user's live process was taken as ended"; ok=0; }
  # stopped while it waits between polls, it takes its sleep with it
  local kid i
  /bin/bash "$SELF" --pid 1 --log "$t/none.log" --events "$t/ev6" --interval 30 --disk-min 0 &
  p=$!
  sleep 2
  kid=$(pgrep -P "$p" sleep)
  [ -n "$kid" ] || { echo "FAIL: no sleep to check"; ok=0; }
  kill "$p"
  wait "$p" 2>/dev/null
  for i in 1 2 3 4 5 6 7 8 9 10; do { [ -n "$kid" ] && ps -p "$kid" > /dev/null 2>&1; } || break; sleep 0.2; done
  [ -n "$kid" ] && ps -p "$kid" > /dev/null 2>&1 && { echo "FAIL: its sleep outlived the watcher"; ok=0; kill "$kid"; }
  # bad options are refused
  /bin/bash "$SELF" --pid x --log a --events b 2>/dev/null && { echo "FAIL: a non-numeric --pid was accepted"; ok=0; }
  /bin/bash "$SELF" --pid 0 --log a --events b 2>/dev/null && { echo "FAIL: --pid 0 was accepted"; ok=0; }
  /bin/bash "$SELF" --pid 1 --log a --events b --interval 00 2>/dev/null &&
    { echo "FAIL: --interval 00 was accepted"; ok=0; }
  /bin/bash "$SELF" --pid 1 --log a --events b --disk-min 007 2>/dev/null &&
    { echo "FAIL: --disk-min 007 was accepted"; ok=0; }
  /bin/bash "$SELF" --log a --events b 2>/dev/null && { echo "FAIL: a missing --pid was accepted"; ok=0; }
  rm -rf "$t"
  [ $ok = 1 ] && echo "watch_run selftest: pass" || echo "watch_run selftest: FAIL"
  [ $ok = 1 ]
}

[ "${1:-}" = "--selftest" ] && { selftest; exit $?; }

pid="" log="" events="" pattern="" done_file="" disk_min=20 interval=60 path=""
while [ $# -gt 0 ]; do
  [ $# -ge 2 ] || { echo "watch_run.sh: option $1 has no value" >&2; exit 2; }
  case "$1" in
    --pid) pid=$2 ;; --log) log=$2 ;; --events) events=$2 ;; --pattern) pattern=$2 ;; --done) done_file=$2 ;;
    --disk-min) disk_min=$2 ;; --interval) interval=$2 ;; --path) path=$2 ;;
    *) echo "watch_run.sh: unknown option $1" >&2; exit 2 ;;
  esac
  shift 2
done
bad=""
# numbers are plain decimals without leading zeros: "00" would pass a digits-only check and mean 0
posint() { case "$1" in ''|0*|*[!0-9]*) return 1 ;; esac; }   # 1, 2, ...
natint() { [ "$1" = 0 ] || posint "$1"; }                       # 0, 1, 2, ...
posint "$pid" || bad="$bad --pid must be a process id;"
[ -n "$log" ] || bad="$bad --log is required;"
[ -n "$events" ] || bad="$bad --events is required;"
natint "$disk_min" || bad="$bad --disk-min must be whole GB;"
posint "$interval" || bad="$bad --interval must be a positive number of seconds;"
[ -n "$bad" ] && { echo "watch_run.sh:$bad" >&2; exit 2; }
[ -n "$path" ] || path=$(dirname "$events")

emit() { echo "$(date '+%Y-%m-%d %H:%M:%S') $1 $2" >> "$events"; }
alive() { ps -p "$1" > /dev/null 2>&1; }   # not kill -0: that fails (EPERM) for another user's live process
free_gb() { df -k "$path" 2>/dev/null | awk 'NR == 2 { printf "%d", $4 / 1048576 }'; }

sp=""
trap '[ -n "$sp" ] && kill "$sp" 2>/dev/null; exit 143' TERM INT
emit START "pid $pid, log $log${done_file:+, done $done_file}"
seen=0 low=0
while :; do
  if [ -f "$log" ]; then
    n=$(wc -l < "$log" | tr -d ' ')
    if [ "$n" -gt "$seen" ]; then
      line=$(tail -n +"$((seen + 1))" "$log" | { if [ -n "$pattern" ]; then grep -E -- "$pattern"; else cat; fi; } | tail -1)
      [ -n "$line" ] && emit PROGRESS "$line"
      seen=$n
    fi
  fi
  f=$(free_gb)
  if [ -n "$f" ] && [ "$f" -lt "$disk_min" ]; then
    [ $low = 0 ] && emit DISK "$f GB free on $path (threshold $disk_min GB)"
    low=1
  else
    low=0
  fi
  if ! alive "$pid"; then
    if [ -z "$done_file" ]; then
      emit END "process $pid ended"
    elif [ ! -e "$done_file" ]; then
      emit FAILURE "process $pid ended without $done_file"
    elif [ "${done_file%.summary}" != "$done_file" ] && ! grep -q 'status=OK' "$done_file"; then
      emit FAILURE "$(tail -1 "$done_file")"
    else
      emit END "$( [ "${done_file%.summary}" != "$done_file" ] && tail -1 "$done_file" || echo "$done_file written")"
    fi
    exit 0
  fi
  # sleep in the background and wait for it: a TERM or INT then stops the watcher at once, and the trap takes the
  # sleep with it (a foreground sleep would outlive a killed watcher by up to one interval)
  sleep "$interval" &
  sp=$!
  wait "$sp"
done
