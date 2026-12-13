#!/bin/bash
# run_batch.sh -- runs a list of router jobs through run_checked.sh, at most
# MAX_JOBS (default 3, CLAUDE.md's concurrency cap) at a time, and collects
# every job's one-line summary into <jobfile>.summary as each finishes. One
# background launch of this script replaces one launch (and one check-in)
# per run.
#
# Usage (from gr/):  ./run_batch.sh <jobfile> <out_dir>
#
# Job file: one job per line, blank lines and # comments ignored:
#   <name> <benchmark.gr> <router_binary> [VAR=value ...]
# e.g.
#   pd1_S1_adaptec1 bench/adaptec1.capo70.3d.35.50.90.gr ./pd1route VROUTE_TRACE=1 NV11ROUTE_BOX_MODE=round
#
# Each job's files land under <out_dir>/<name>.*; the VAR=value pairs are
# given to that job only. A token "@file" gives every line of that settings
# file (a relative path is tried as given, then next to this script) -- e.g.
# "@standard.env", the standard configuration. Pairs apply left to right, so
# a VAR=value after @file overrides the file.
#
# Part 258 (the user, 2026-12-12: no leaked settings): a job's environment is
# built from nothing by gr/settings_env.py -- system variables (PATH, HOME, the
# locale, ...), the job's settings, sealed (GR_SETTINGS_SEAL: pd39route stops
# if it sees any other setting), and KEEP_ROUTE if this script was given it.
# Nothing else from the launching shell reaches the router; a setting-shaped
# variable there is named as ignored in <out_dir>/<name>.settings.log, beside
# every value a later layer replaces. A settings file that sets a value an
# earlier file set, on a line not marked "override NAME=value", stops the job
# (status=SETTINGS). <out_dir>/<name>.env is the environment the job got.
#
# The cap is machine-wide, not per batch: the throttle counts every router
# running under run_tracked.sh (each is a `/usr/bin/time -l <router>`
# process), including runs started outside this batch, so a batch launched
# while other tracked runs are still going never pushes the total past
# MAX_JOBS. Plain bash 3.2 (macOS /bin/bash): no wait -n, so it polls every
# 20s, and waits 5s after each launch so the new job's process is visible
# before the next count.
#
# Jobs run at the lowest CPU priority (nice 20; GR_NICE=<n> to change, 0 for
# none, added 2026-10-29) so the Mac's own apps stay responsive while three
# routers run. It changes nothing on an otherwise idle machine; real_s from a
# run that shared the machine with busy apps is not a clean timing either way.

if [ "$#" -ne 2 ]; then
  echo "usage: $0 <jobfile> <out_dir>" >&2
  exit 2
fi

jobfile="$1"
outdir="$2"
max_jobs="${MAX_JOBS:-3}"
nice_level="${GR_NICE:-20}"
here=$(cd "$(dirname "$0")" && pwd)
summary="${jobfile}.summary"
mkdir -p "$outdir"
: > "$summary"
# Part 133: hold off idle sleep while the batch runs (a sleeping Mac pauses
# every run and spoils real_s; a closed lid still sleeps). macOS only.
# In a subshell, so the final `wait` does not wait on it.
command -v caffeinate > /dev/null && (caffeinate -i -w $$ > /dev/null 2>&1 &)

run_one() { # name bench router [VAR=value ...]
  local name="$1" bench="$2" router="$3"
  shift 3
  (
    envf="$outdir/$name.env"
    slog="$outdir/$name.settings.log"
    : > "$slog"
    rpath="$router"; [ -f "$rpath" ] || rpath="$here/$router"
    # the record line (router build, source, configuration) goes to $slog: quote it when documenting a result
    if ! python3 "$here/settings_env.py" env --log "$slog" --router "$rpath" "$@" > "$envf" 2>> "$slog"; then
      echo "run_batch: $name: the settings do not load (see $slog)" >&2
      echo "$name status=SETTINGS $(tail -1 "$slog")" > "$outdir/$name.summary"
      exit 2
    fi
    vars=()
    while IFS= read -r l || [ -n "$l" ]; do vars[${#vars[@]}]="$l"; done < "$envf"
    [ -n "${KEEP_ROUTE+x}" ] && vars[${#vars[@]}]="KEEP_ROUTE=$KEEP_ROUTE"
    env -i "${vars[@]}" nice -n "$nice_level" "$here/run_checked.sh" "$outdir/$name" "$bench" "$router"
  )
  cat "$outdir/$name.summary" >> "$summary"
}

while read -r line; do
  case "$line" in ''|'#'*) continue ;; esac
  while [ "$(pgrep -f '^/usr/bin/time -l ' | wc -l)" -ge "$max_jobs" ]; do sleep 20; done
  # shellcheck disable=SC2086
  run_one $line < /dev/null &
  sleep 5
done < "$jobfile"
wait

echo "batch done: $(grep -c . "$summary") jobs, $(grep -vc 'status=OK' "$summary") not OK" >> "$summary"
cat "$summary"
