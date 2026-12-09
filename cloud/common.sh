# common.sh -- the steps cloud/aws_spot.sh and cloud/oci_launch.sh share once an Ubuntu 22.04 instance (user ubuntu)
# is up: push the inputs, run cloud/remote_setup.sh, start / watch / copy back the mempool_cluster loop. Sourced, not
# run. The caller sets PROG, STATE and REPO and defines host_ip (prints the instance's public address).
#
# Logging (Part 237):
#   here, $STATE/commands.log   every launcher invocation (INVOKE / EXIT with exit status and wall clock time), and
#                               every local command it runs (START / END, exit status, wall clock time; the local CPU
#                               shown is the ssh / rsync client's own, not the remote work's)
#   there, ~/logs/              every command run on the instance goes through ~/bin/gr-logged (cloud/remote_log.sh):
#                               START / END lines in commands.log, one line per command in runs.tsv (wall clock,
#                               user and system CPU, peak memory; for the build and the loop also their systemd
#                               unit's control-group CPU, memory peak and out-of-memory kills), and its output with
#                               every line time-stamped in out/. Interactive shells log each command typed to
#                               interactive.log and keep time-stamped history.
# Integrity: `push` sends the contest's ISPD2025_benchmarks.zip and the GPL OpenSTA patch with the Mac's SHA-256 of
# both (MANIFEST.sha256) and of every input file the Mac has (mac-inputs.sha256); the instance checks both (see
# remote_setup.sh). `pull` has the instance hash every result file first and checks the copies here against it.
# Patching: `setup` and `run` first bring the instance fully up to date (remote_setup.sh patch), rebooting it and
# patching again when an update needs a reboot; PATCH=0 skips this.
# Plain bash 3.2 (macOS /bin/bash).
mkdir -p "$STATE"
SSHO="-o StrictHostKeyChecking=accept-new -o UserKnownHostsFile=$STATE/known_hosts -o ServerAliveInterval=30"
BENCH="$REPO/gr/bench/ispd25/ISPD2025_benchmarks"
ZIP="$REPO/gr/bench/ispd25/ISPD2025_benchmarks.zip"
GPL_PATCH=$HOME/Code/GlobalRouterRuns/p227/s2/sta_power_tns.gpl3.patch
LA24="$REPO/gr/bench/ispd24"   # idea #10's design, mempool_cluster_ranking (cloud/la_threads.sh); PUSH_LA=0 skips it
LLOG="$STATE/commands.log"
ADDR=""
SUBCMD=${1:-}
T_INVOKE=$SECONDS

lnow() { date '+%Y-%m-%dT%H:%M:%S%z'; }
printf '%s INVOKE %s %s\n' "$(lnow)" "$PROG" "$*" >> "$LLOG"
trap 'rc=$?; printf "%s EXIT %s %s: exit %s, wall %s s\n" "$(lnow)" "$PROG" "$SUBCMD" "$rc" "$((SECONDS - T_INVOKE))" >> "$LLOG"' EXIT

die() { echo "$(lnow) $PROG: $*" >&2; printf '%s ERROR %s\n' "$(lnow)" "$*" >> "$LLOG"; exit 1; }
say() { echo "$(lnow) $*"; printf '%s NOTE %s\n' "$(lnow)" "$*" >> "$LLOG"; }
need_addr() { [ -n "$ADDR" ] || ADDR=$(host_ip); }
rsh() { need_addr; ssh $SSHO "ubuntu@$ADDR" "$@"; }

# run_local LABEL COMMAND...: START / END in $LLOG, wall clock and the local process's CPU from /usr/bin/time
run_local() {
  local label=$1 tf rc; shift
  tf=$(mktemp "$STATE/time.XXXXXX")
  printf '%s START %s: %s\n' "$(lnow)" "$label" "$*" >> "$LLOG"
  if /usr/bin/time -p -o "$tf" "$@"; then rc=0; else rc=$?; fi
  set -- $(awk '$1 == "real" {r = $2} $1 == "user" {u = $2} $1 == "sys" {s = $2} END {print r, u, s}' "$tf")
  printf '%s END %s: exit %s, wall %s s (local cpu: user %s s, sys %s s)\n' "$(lnow)" "$label" "$rc" "${1:-?}" "${2:-?}" "${3:-?}" >> "$LLOG"
  echo "$(lnow) $label: exit $rc, wall ${1:-?} s" >&2
  rm -f "$tf"
  return $rc
}

# log_fn LABEL FUNCTION ARGS...: the same for a shell function (wall clock only, 1 s resolution)
log_fn() {
  local label=$1 t0 rc; shift
  printf '%s START %s: %s\n' "$(lnow)" "$label" "$*" >> "$LLOG"
  t0=$SECONDS
  if "$@"; then rc=0; else rc=$?; fi
  printf '%s END %s: exit %s, wall %s s\n' "$(lnow)" "$label" "$rc" "$((SECONDS - t0))" >> "$LLOG"
  return $rc
}

# rsh_logged LABEL 'REMOTE COMMAND': run on the instance through gr-logged, logged on both sides
rsh_logged() {
  local label=$1 q; shift
  need_addr
  q=$(printf '%q' "$*")
  run_local "$label" ssh $SSHO "ubuntu@$ADDR" "GR_DESC=$q ~/bin/gr-logged $label bash -c $q"
}

pubkey() {
  local k=${SSH_PUBKEY:-} c
  if [ -z "$k" ]; then
    for c in "$HOME/.ssh/id_ed25519.pub" "$HOME/.ssh/id_rsa.pub"; do [ -f "$c" ] && { k=$c; break; }; done
  fi
  [ -n "$k" ] && [ -f "$k" ] || die "no SSH public key found; set SSH_PUBKEY"
  echo "$k"
}

my_ip() { curl -fsS https://checkip.amazonaws.com | tr -d '[:space:]'; }

# copy remote_setup.sh and the logger (as ~/bin/gr-logged) to the instance; every later remote command uses them
install_scripts() {
  need_addr
  run_local scripts-copy scp -q $SSHO "$REPO/cloud/remote_setup.sh" "$REPO/cloud/remote_log.sh" "$REPO/cloud/la_threads.sh" \
    "ubuntu@$ADDR:"
  run_local scripts-install ssh $SSHO "ubuntu@$ADDR" 'mkdir -p ~/bin ~/logs ~/runs && install -m 755 ~/remote_log.sh ~/bin/gr-logged &&
    chmod +x ~/remote_setup.sh ~/la_threads.sh &&
    printf "%(%Y-%m-%dT%H:%M:%S%z)T installed ~/bin/gr-logged, ~/remote_setup.sh and ~/la_threads.sh from the Mac\n" -1 >> ~/logs/commands.log'
}

loop_running() { rsh 'pgrep -f "gr/[t]iming_loop.py" > /dev/null'; }
# what is running that nothing else may run beside (mempool designs run alone); prints it, or nothing
instance_busy() {
  rsh 'pgrep -f "gr/[t]iming_loop.py" > /dev/null && echo "the mempool_cluster loop";
       systemctl is-active --quiet gr-la && echo "the layer assignment thread test (gr-la)";
       systemctl is-active --quiet gr-setup && echo "the build (gr-setup)"; true'
}

wait_ssh() {
  local i=0
  until ssh $SSHO -o ConnectTimeout=10 -o BatchMode=yes "ubuntu@$ADDR" true 2> /dev/null; do
    i=$((i + 1))
    [ $i -lt 60 ] || return 1
    sleep 10
  done
}

# patch the instance; reboot and patch again when an update needs a reboot. PATCH=0 skips.
# The user's rule (2026-12-07): patch the system and its resident packages each day before new work. Every start
# patches; PATCH=0 skips only when the last full patch on the instance is under 24 h old.
ensure_patched() {
  need_addr
  if [ "${PATCH:-1}" != 1 ]; then
    local last age
    last=$(rsh 'cat ~/logs/last-patch 2> /dev/null' 2> /dev/null || true)
    age=$(( $(date -u +%s) - ${last:-0} ))
    if [ -n "$last" ] && [ "$age" -lt 86400 ]; then say "PATCH=0: patching skipped (last patch $((age / 3600)) h ago)"; return 0; fi
    if [ -n "$last" ]; then say "PATCH=0 overridden: the last patch is $((age / 3600)) h old (the daily rule)"
    else say "PATCH=0 overridden: no patch recorded on the instance (the daily rule)"; fi
  fi
  rsh_logged patch '~/remote_setup.sh patch'
  if rsh 'test -f /var/run/reboot-required'; then
    say "an update needs a reboot ($(rsh 'tr "\n" " " < /var/run/reboot-required.pkgs 2> /dev/null')); rebooting"
    rsh_logged reboot 'sudo systemctl reboot' || true   # the connection drops as the instance goes down
    sleep 30
    log_fn reboot-wait wait_ssh || die "the instance did not come back within 10 minutes of the reboot"
    rsh_logged patch-after-reboot '~/remote_setup.sh patch'
    rsh 'test ! -f /var/run/reboot-required' || say "WARNING: a reboot is still reported as required after rebooting"
  fi
}

# the transfer manifest (zip, patch) and the Mac's own copies of the inputs, restricted to files the zip has
make_manifests() {
  local zl
  (cd "$(dirname "$ZIP")" && shasum -a 256 "$(basename "$ZIP")") > "$STATE/MANIFEST.sha256" || return 1
  (cd "$(dirname "$GPL_PATCH")" && shasum -a 256 "$(basename "$GPL_PATCH")") >> "$STATE/MANIFEST.sha256" || return 1
  zl=$(mktemp "$STATE/ziplist.XXXXXX")
  unzip -Z1 "$ZIP" | sed -n 's|^ISPD2025_benchmarks/||p' | sort > "$zl" || return 1
  # find -L follows links; a dangling one (a .def / .net once unpacked to GlobalRouterTemp and since removed) is not
  # a file, so it is left out and that file is checked by the zip's CRC-32 alone
  (cd "$BENCH" && find -L visible/mempool_cluster blind/mempool_cluster evaluation NanGate45 -type f | sort |
    comm -12 - "$zl" | tr '\n' '\0' | xargs -0 shasum -a 256) > "$STATE/mac-inputs.sha256" || return 1
  rm -f "$zl"
  if [ "${PUSH_LA:-1}" = 1 ]; then
    (cd "$LA24/.." && shasum -a 256 ispd24/mempool_cluster_ranking.cap ispd24/mempool_cluster_ranking.net) \
      >> "$STATE/MANIFEST.sha256" || return 1
  fi
  (cd "$BENCH" && find visible/mempool_cluster blind/mempool_cluster -type l) | while read -r l; do
    [ -e "$BENCH/$l" ] || say "note: $l is a dangling link on this Mac; the instance takes it from the zip alone"
  done
  say "manifests: $(wc -l < "$STATE/MANIFEST.sha256" | tr -d ' ') transfer files, $(wc -l < "$STATE/mac-inputs.sha256" | tr -d ' ') Mac input files"
}

cmd_push() {
  [ -f "$ZIP" ] || die "missing $ZIP (the contest's benchmark release, USAGE.md)"
  [ -f "$GPL_PATCH" ] || die "missing $GPL_PATCH (the session build's OpenSTA patch)"
  [ "${PUSH_LA:-1}" != 1 ] || [ -f "$LA24/mempool_cluster_ranking.net" ] || die "missing $LA24/mempool_cluster_ranking.* (PUSH_LA=0 skips it)"
  need_addr
  install_scripts
  log_fn push-manifests make_manifests || die "could not hash the inputs"
  rsh_logged push-mkdir 'mkdir -p ~/stage/ispd24'
  run_local push-zip rsync -aL --partial -e "ssh $SSHO" "$ZIP" "ubuntu@$ADDR:stage/"
  if [ "${PUSH_LA:-1}" = 1 ]; then   # 2.6 GB of text: compressed on the wire
    run_local push-la24 rsync -azL --partial -e "ssh $SSHO" "$LA24/mempool_cluster_ranking.cap" \
      "$LA24/mempool_cluster_ranking.net" "ubuntu@$ADDR:stage/ispd24/"
  fi
  run_local push-patch rsync -aL -e "ssh $SSHO" "$GPL_PATCH" "$STATE/MANIFEST.sha256" "$STATE/mac-inputs.sha256" "ubuntu@$ADDR:stage/"
  rsh_logged push-verify 'cd ~/stage && sha256sum --strict -c MANIFEST.sha256'
  say "pushed and verified. Next: $PROG setup"
}

cmd_setup() {
  local url commit b
  url=$(git -C "$REPO" remote get-url origin)
  commit=$(git -C "$REPO" rev-parse HEAD)
  git -C "$REPO" fetch -q origin 2> /dev/null || true
  git -C "$REPO" merge-base --is-ancestor "$commit" '@{u}' 2> /dev/null ||
    die "HEAD $commit is not pushed; the instance clones from $url"
  need_addr
  install_scripts
  b=$(instance_busy); [ -z "$b" ] || die "busy: $b; setup would patch (and maybe reboot) under it"
  ensure_patched
  rsh_logged setup-start "sudo systemd-run --unit=gr-setup --collect --uid=ubuntu --gid=ubuntu \
    -p WorkingDirectory=/home/ubuntu -p CPUAccounting=yes -p MemoryAccounting=yes \
    -p StandardOutput=append:/home/ubuntu/setup.log -p StandardError=append:/home/ubuntu/setup.log \
    --setenv=GR_CGROUP=1 --setenv=GR_SAMPLE=30 --setenv=SKIP_FORK_PATCH=${SKIP_FORK_PATCH:-0} \
    --setenv=REUNZIP=${REUNZIP:-0} /home/ubuntu/remote_setup.sh build '$url' '$commit'"
  say "setup started on the instance as the unit gr-setup (log: ~/setup.log; '$PROG status' shows its tail). It ends with 'SETUP OK'."
}

cmd_run() {
  local set=${1:-} extra="" a b
  [ "$set" = visible ] || [ "$set" = blind ] || die "usage: $PROG run visible|blind [timing_loop options]"
  shift
  for a in "$@"; do extra="$extra '$a'"; done
  need_addr
  b=$(instance_busy); [ -z "$b" ] || die "busy: $b (mempool designs run alone)"
  local url commit
  url=$(git -C "$REPO" remote get-url origin)
  commit=$(git -C "$REPO" rev-parse HEAD)
  git -C "$REPO" fetch -q origin 2> /dev/null || true
  git -C "$REPO" merge-base --is-ancestor "$commit" '@{u}' 2> /dev/null ||
    die "HEAD $commit is not pushed; the instance syncs to it from $url"
  install_scripts
  # nothing is running (instance_busy), so a ~/runs/current left by a stopped loop is stale: patching may reboot, and
  # the unit would resume that old run at boot, with its old options, before this run writes its own (2026-12-09: a
  # stopped loop restarted with --refine 16 came back at boot without it). `gr-run.sh start` below writes it afresh.
  rsh 'systemctl is-active --quiet gr-loop || rm -f ~/runs/current' || true
  ensure_patched
  rsh_logged "sync-$set" "~/remote_setup.sh sync '$url' '$commit'"   # the instance's repository to this HEAD
  rsh_logged "run-$set" "AUTO_STOP=${AUTO_STOP:-1} ~/gr-run.sh start $set $extra" || return $?
  if declare -F after_run > /dev/null; then after_run "$set"; fi
}

# idea #10 (cloud/la_threads.sh): layer assignment's thread counts on mempool_cluster_ranking, without paging
cmd_la_threads() {
  local b
  need_addr
  b=$(instance_busy); [ -z "$b" ] || die "busy: $b (mempool designs run alone)"
  install_scripts
  ensure_patched
  rsh_logged la-threads-start "sudo systemd-run --unit=gr-la --collect --uid=ubuntu --gid=ubuntu \
    -p WorkingDirectory=/home/ubuntu -p CPUAccounting=yes -p MemoryAccounting=yes \
    -p StandardOutput=append:/home/ubuntu/runs/la_threads.log -p StandardError=append:/home/ubuntu/runs/la_threads.log \
    --setenv=THREADS='${THREADS:-}' --setenv=REPEAT=${REPEAT:-2} /home/ubuntu/la_threads.sh"
  say "started the thread test as the unit gr-la (log ~/runs/la_threads.log; results ~/runs/la_threads/summary.tsv and verdict.txt; '$PROG pull la_threads DEST' copies them)"
}

cmd_status() {
  rsh_logged status 'date; ~/remote_setup.sh patch-status-quick; echo;
    for u in gr-setup gr-la gr-loop; do echo "$u: $(systemctl is-active $u 2> /dev/null)"; done;
    [ -f ~/runs/la_threads/summary.tsv ] && { echo "== ~/runs/la_threads/summary.tsv"; tail -n 4 ~/runs/la_threads/summary.tsv; };
    for f in ~/setup.log ~/runs/*.log; do [ -f "$f" ] && { echo "== $f"; tail -n 8 "$f"; }; done;
    echo "== ~/logs/commands.log"; tail -n 6 ~/logs/commands.log 2> /dev/null;
    echo; free -g | head -2; df -h / | tail -1; pgrep -fa "[t]iming_loop|[o]penroad|[p]d39route" | cut -c1-150 || true'
}

# run on the instance by `pull` (S = the set): hash every result file, leaving out the files the logging itself
# appends to while this runs, and list modification times and sizes (a side product)
PULL_MANIFEST=$(cat <<'EOF'
set -eo pipefail; cd ~
test -e "runs/$S" || { echo "no runs/$S on the instance"; exit 1; }
P=(); for p in "runs/$S" "runs/$S.log" "runs/$S.done" "runs/$S.failed" logs; do if [ -e "$p" ]; then P+=("$p"); fi; done
find "${P[@]}" -type f ! -path logs/commands.log ! -path logs/runs.tsv ! -path "logs/out/*pull-*" ! -name "pull-*" -print0 |
  sort -z | xargs -0 sha256sum > "logs/pull-$S.sha256"
{ find "${P[@]}" -type f -printf "%TY-%Tm-%TdT%TH:%TM:%TS%Tz\t%s\t%p\n" | sort -k3 > "logs/pull-$S.files.tsv"; } 2> /dev/null ||
  echo "warning: no modification-time list"
echo "$(wc -l < "logs/pull-$S.sha256") files hashed"
EOF
)

cmd_pull() {
  local set=${1:-} dest=${2:-} d p fails n
  [ -n "$set" ] && [ -n "$dest" ] || die "usage: $PROG pull visible|blind|la_threads DEST (under ~/Code/GlobalRouterRuns)"
  d="$HOME/Code/GlobalRouterRuns/$dest"
  mkdir -p "$d"
  need_addr
  loop_running && say "the loop is still running: files it writes after the manifest will not match it"
  rsh_logged "pull-manifest-$set" "S=$set; $PULL_MANIFEST" || die "the instance could not hash runs/$set"
  for p in "runs/$set" "runs/$set.log" "runs/$set.done" "runs/$set.failed" logs; do
    rsh "test -e $p" || continue
    run_local "pull-$(basename "$p")" rsync -aR -e "ssh $SSHO" "ubuntu@$ADDR:$p" "$d/"
  done
  [ -s "$d/logs/pull-$set.sha256" ] || die "no manifest came back (logs/pull-$set.sha256); nothing verified"
  n=$(wc -l < "$d/logs/pull-$set.sha256" | tr -d ' ')
  (cd "$d" && shasum -a 256 -c "logs/pull-$set.sha256") > "$d/logs/pull-$set.verify.txt" 2>&1 || true
  fails=$(command grep -c ': FAILED' "$d/logs/pull-$set.verify.txt" || true)
  if [ "$fails" = 0 ]; then
    say "copied to $d: all $n files match the instance's SHA-256 (logs/pull-$set.verify.txt; mtimes in logs/pull-$set.files.tsv)"
  else
    say "copied to $d: $fails of $n files do NOT match the instance's SHA-256 -- see $d/logs/pull-$set.verify.txt"
    return 1
  fi
}

# the subcommands every launcher has: runs $1 and exits with its status; returns only if $1 is not one of them
common_dispatch() {
  case "${1:-}" in
    push | setup | status) "cmd_$1"; exit $? ;;
    la-threads) cmd_la_threads; exit $? ;;
    run | pull) local c=$1; shift; "cmd_$c" "$@"; exit $? ;;
    ssh) shift
         if [ $# -eq 0 ]; then log_fn ssh-interactive rsh; else rsh_logged ssh "$*"; fi
         exit $? ;;
    ip) host_ip; exit $? ;;
  esac
}
