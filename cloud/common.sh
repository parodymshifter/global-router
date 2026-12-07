# common.sh -- the steps cloud/aws_spot.sh and cloud/oci_launch.sh share once an Ubuntu 22.04 instance (user ubuntu)
# is up: push the inputs, run cloud/remote_setup.sh, start / watch / copy back the mempool_cluster loop. Sourced, not
# run. The caller sets PROG, STATE and REPO and defines host_ip (prints the instance's public address).
# Plain bash 3.2 (macOS /bin/bash).
mkdir -p "$STATE"
SSHO="-o StrictHostKeyChecking=accept-new -o UserKnownHostsFile=$STATE/known_hosts -o ServerAliveInterval=30"
BENCH="$REPO/gr/bench/ispd25/ISPD2025_benchmarks"
EVAL=$HOME/Code/GlobalRouterRuns/ispd25eval
GPL_PATCH=$HOME/Code/GlobalRouterRuns/p227/s2/sta_power_tns.gpl3.patch

die() { echo "$PROG: $*" >&2; exit 1; }
rsh() { ssh $SSHO "ubuntu@$(host_ip)" "$@"; }

pubkey() {
  local k=${SSH_PUBKEY:-} c
  if [ -z "$k" ]; then
    for c in "$HOME/.ssh/id_ed25519.pub" "$HOME/.ssh/id_rsa.pub"; do [ -f "$c" ] && { k=$c; break; }; done
  fi
  [ -n "$k" ] && [ -f "$k" ] || die "no SSH public key found; set SSH_PUBKEY"
  echo "$k"
}

my_ip() { curl -fsS https://checkip.amazonaws.com | tr -d '[:space:]'; }

cmd_push() {
  local d a
  for d in "$BENCH/visible/mempool_cluster" "$BENCH/blind/mempool_cluster" "$BENCH/evaluation" "$EVAL/NanGate45"; do
    [ -d "$d" ] || die "missing $d"
  done
  [ -f "$GPL_PATCH" ] || die "missing $GPL_PATCH (the session build's OpenSTA patch)"
  rsh 'mkdir -p ~/stage/visible ~/stage/blind'
  a=$(host_ip)
  rsync -a -e "ssh $SSHO" "$BENCH/visible/mempool_cluster" "ubuntu@$a:stage/visible/"
  rsync -a -e "ssh $SSHO" "$BENCH/blind/mempool_cluster" "ubuntu@$a:stage/blind/"
  rsync -a -e "ssh $SSHO" "$BENCH/evaluation" "$EVAL/NanGate45" "$GPL_PATCH" "ubuntu@$a:stage/"
  echo "pushed. Next: $PROG setup"
}

cmd_setup() {
  local url commit
  url=$(git -C "$REPO" remote get-url origin)
  commit=$(git -C "$REPO" rev-parse HEAD)
  git -C "$REPO" fetch -q origin 2>/dev/null || true
  git -C "$REPO" merge-base --is-ancestor "$commit" '@{u}' 2>/dev/null ||
    die "HEAD $commit is not pushed; the instance clones from $url"
  scp $SSHO "$REPO/cloud/remote_setup.sh" "ubuntu@$(host_ip):remote_setup.sh" >/dev/null
  rsh "chmod +x remote_setup.sh && nohup ./remote_setup.sh '$url' '$commit' > setup.log 2>&1 < /dev/null &"
  echo "setup started on the instance (log: ~/setup.log; '$PROG status' shows its tail). It ends with 'SETUP OK'."
}

cmd_run() {
  local set=${1:-} extra="" a
  [ "$set" = visible ] || [ "$set" = blind ] || die "usage: $PROG run visible|blind [timing_loop options]"
  shift
  for a in "$@"; do extra="$extra '$a'"; done
  rsh "AUTO_STOP=${AUTO_STOP:-1} ~/gr-run.sh start $set $extra"
}

cmd_status() {
  rsh 'date; echo; for f in ~/setup.log ~/runs/*.log; do [ -f "$f" ] && { echo "== $f"; tail -n 8 "$f"; }; done;
       echo; free -g | head -2; df -h / | tail -1; pgrep -fa "timing_loop|openroad|pd39route" | cut -c1-150 || true'
}

cmd_pull() {
  local set=${1:-} dest=${2:-} a
  [ -n "$set" ] && [ -n "$dest" ] || die "usage: $PROG pull visible|blind DEST (under ~/Code/GlobalRouterRuns)"
  mkdir -p "$HOME/Code/GlobalRouterRuns/$dest"
  a=$(host_ip)
  rsync -a -e "ssh $SSHO" "ubuntu@$a:runs/$set" "ubuntu@$a:runs/$set.log" "$HOME/Code/GlobalRouterRuns/$dest/"
  echo "copied to ~/Code/GlobalRouterRuns/$dest/"
}

# the subcommands every launcher has: runs $1 and exits with its status; returns only if $1 is not one of them
common_dispatch() {
  case "${1:-}" in
    push | setup | status) "cmd_$1"; exit $? ;;
    run | pull) local c=$1; shift; "cmd_$c" "$@"; exit $? ;;
    ssh) shift; rsh "$@"; exit $? ;;
    ip) host_ip; exit $? ;;
  esac
}
