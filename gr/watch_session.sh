#!/bin/bash
# watch_session.sh -- start a token-free watcher (gr/watch_run.sh) on one long run, and a background Claude session
# (`claude --bg`) that follows its events and keeps a short report (HISTORY_COST_SWEEP.md Part 226).
#
#   gr/watch_session.sh NAME --pid PID --log FILE --done FILE --files TEXT [--pattern REGEX] [--every MINUTES]
#                       [--interval SECONDS] [--disk-min GB] [--out DIR] [--dry-run]
#   gr/watch_session.sh --selftest
#
#   NAME        a short name: the session is "watch-NAME"; events and report go to DIR/NAME.events, DIR/NAME.report.md
#   --pid       the process whose end is the run's end -- the wrapper (run_checked.sh, timing_loop.py), not the
#               router itself, since the result files are written after the router exits
#   --log       what the run appends to: scores.jsonl for timing_loop.py, the .stderr.tmp of a run_batch.sh job
#   --done      the file that marks a finished run (a run_batch.sh job's .summary; timing_loop.py's --out solution)
#   --files     one line telling the session where the run's own files are (its log, summary, work folder)
#   --pattern   which log lines count as progress (default: every line)
#   --every     report progress at most once every MINUTES (default 30)
#   --interval  watch_run.sh's poll, seconds (default 60)
#   --disk-min  disk warning threshold, GB (default 20)
#   --out       folder for the events and report (default ~/Code/GlobalRouterRuns/watch)
#   --dry-run   print the two commands and the filled prompt; start nothing
#
# The session runs with --permission-mode dontAsk: anything not on its allowlist is denied without a prompt (nobody
# answers prompts in the background). It may read, search, follow the events file with Monitor, run a few read-only
# commands, and edit only its report file. Model: Sonnet. Stop it with `claude stop <id>`; its conversation is kept.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"

selftest() {
  local t out ok=1
  t=$(mktemp -d)
  out=$(/bin/bash "$HERE/watch_session.sh" st --pid 1 --log "$t/run.log" --done "$t/run.summary" \
        --files "the run's files: $t/run.*" --pattern 'round' --every 7 --out "$t" --dry-run)
  echo "$out" | grep -q "watch_run.sh --pid 1 --log $t/run.log --events $t/st.events" || { echo "FAIL: watcher command"; ok=0; }
  echo "$out" | grep -q -- "--permission-mode dontAsk" || { echo "FAIL: not dontAsk"; ok=0; }
  echo "$out" | grep -q "Edit(/$t/st.report.md)" || { echo "FAIL: the report's Edit rule"; ok=0; }
  echo "$out" | grep -q "  7 minutes of run time" || { echo "FAIL: --every not filled in"; ok=0; }
  echo "$out" | grep -q "{{" && { echo "FAIL: a placeholder left unfilled"; ok=0; }
  /bin/bash "$HERE/watch_session.sh" st --pid x --log a --done b --files c --dry-run > /dev/null 2>&1 &&
    { echo "FAIL: a non-numeric --pid was accepted"; ok=0; }
  /bin/bash "$HERE/watch_session.sh" st --pid 1 --log a --done b --dry-run > /dev/null 2>&1 &&
    { echo "FAIL: a missing --files was accepted"; ok=0; }
  /bin/bash "$HERE/watch_session.sh" 'bad name' --pid 1 --log a --done b --files c --dry-run > /dev/null 2>&1 &&
    { echo "FAIL: a name with a space was accepted"; ok=0; }
  rm -rf "$t"
  [ $ok = 1 ] && echo "watch_session selftest: pass" || echo "watch_session selftest: FAIL"
  [ $ok = 1 ]
}
[ "${1:-}" = "--selftest" ] && { selftest; exit $?; }

name=${1:-}; shift || true
pid="" log="" done_file="" files="" pattern="" every=30 interval=60 disk_min=20 out=~/Code/GlobalRouterRuns/watch dry=0
while [ $# -gt 0 ]; do
  case "$1" in
    --dry-run) dry=1; shift; continue ;;
  esac
  [ $# -ge 2 ] || { echo "watch_session.sh: option $1 has no value" >&2; exit 2; }
  case "$1" in
    --pid) pid=$2 ;; --log) log=$2 ;; --done) done_file=$2 ;; --files) files=$2 ;; --pattern) pattern=$2 ;;
    --every) every=$2 ;; --interval) interval=$2 ;; --disk-min) disk_min=$2 ;; --out) out=$2 ;;
    *) echo "watch_session.sh: unknown option $1" >&2; exit 2 ;;
  esac
  shift 2
done
bad=""
case "$name" in ''|*[!A-Za-z0-9_.-]*) bad="$bad NAME must be letters, digits, '.', '_' or '-';" ;; esac
case "$pid" in ''|*[!0-9]*) bad="$bad --pid must be a process id;" ;; esac
[ -n "$log" ] || bad="$bad --log is required;"
[ -n "$done_file" ] || bad="$bad --done is required;"
[ -n "$files" ] || bad="$bad --files is required;"
case "$every" in ''|*[!0-9]*|0) bad="$bad --every must be a positive number of minutes;" ;; esac
case "$interval" in ''|*[!0-9]*|0) bad="$bad --interval must be a positive number of seconds;" ;; esac
case "$disk_min" in ''|*[!0-9]*) bad="$bad --disk-min must be whole GB;" ;; esac
[ $dry = 1 ] || kill -0 "$pid" 2>/dev/null || bad="$bad process $pid is not running;"
[ $dry = 1 ] || command -v claude > /dev/null || bad="$bad the claude command is not on PATH;"
[ -n "$bad" ] && { echo "watch_session.sh:$bad" >&2; exit 2; }

mkdir -p "$out"
out=$(cd "$out" && pwd)
events="$out/$name.events" report="$out/$name.report.md" promptf="$out/$name.prompt.md"
python3 - "$HERE/watch_prompt.tmpl" "$promptf" "$name" "$events" "$report" "$files" "$every" <<'EOF'
import sys
tmpl, outp, name, events, report, files, every = sys.argv[1:]
s = open(tmpl).read()
for k, v in (('NAME', name), ('EVENTS', events), ('REPORT', report), ('RUNFILES', files), ('EVERY', every)):
    s = s.replace('{{' + k + '}}', v)
open(outp, 'w').write(s)
EOF
watch_cmd=(/bin/bash "$HERE/watch_run.sh" --pid "$pid" --log "$log" --events "$events" --done "$done_file"
           --interval "$interval" --disk-min "$disk_min" --path "$out")
[ -n "$pattern" ] && watch_cmd+=(--pattern "$pattern")
dirs=("$out" "$(dirname "$log")" "$(dirname "$done_file")")
claude_cmd=(claude --bg -n "watch-$name" --model sonnet --permission-mode dontAsk)
for d in "${dirs[@]}"; do claude_cmd+=(--add-dir "$d"); done
claude_cmd+=(--allowedTools "Read" "Grep" "Glob" "Monitor" "Edit(/$report)"
             "Bash(tail *)" "Bash(cat *)" "Bash(grep *)" "Bash(date *)" "Bash(wc *)" "Bash(ls *)" "Bash(df *)")
if [ $dry = 1 ]; then
  echo "watcher: ${watch_cmd[*]}"
  echo "session: ${claude_cmd[*]} -- <prompt>"
  echo "prompt ($promptf):"
  cat "$promptf"
  exit 0
fi
[ -s "$report" ] || echo "# watch report: $name (started $(date '+%Y-%m-%d %H:%M:%S'))" > "$report"
nohup "${watch_cmd[@]}" > "$out/$name.watch_run.out" 2>&1 &
echo "watcher started (pid $!), events $events"
"${claude_cmd[@]}" -- "$(cat "$promptf")"
echo "report: $report"
