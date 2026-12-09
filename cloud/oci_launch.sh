#!/bin/bash
# oci_launch.sh -- run the ISPD 2025 mempool_cluster timing loop on an Oracle Cloud (OCI) machine with enough memory
# for the long-lived OpenROAD session (on a 24 GB Mac it was killed at ~155 GB of footprint, CLAUDE.md / Part 231).
# The OCI counterpart of cloud/aws_spot.sh; both share cloud/common.sh and cloud/remote_setup.sh.
#
# Run from the Mac, in this order:
#   cloud/oci_launch.sh network              once: a VCN, internet gateway, route rule, a security list that lets in
#                                            SSH from this Mac's current address only, and a public subnet
#   cloud/oci_launch.sh launch               an on-demand VM.Standard.E5.Flex, 8 OCPUs (16 vCPUs), 256 GB, 300 GB disk
#                                            (OCPUS=, MEM_GB=, DISK_GB= to change; PREEMPTIBLE=1 for the half-price
#                                            reclaimable kind -- see below)
#   cloud/oci_launch.sh push                 send the contest's ISPD2025_benchmarks.zip and the GPL OpenSTA patch with
#                                            the Mac's SHA-256 of both and of every input file the Mac has; the
#                                            instance checks the transfer (cloud/common.sh)
#   cloud/oci_launch.sh setup                patch the instance fully (apt full-upgrade, reboot if an update needs
#                                            it, unattended security upgrades without automatic reboots), then
#                                            clone this repo at HEAD and build everything as the unit gr-setup
#                                            (~1-2 h; log: setup.log; ends with SETUP OK)
#   cloud/oci_launch.sh run visible|blind [timing_loop options]
#                                            patch again, then start the loop (inputs checked against their manifest
#                                            first) and, on this Mac, `watch SET` in the background (WATCH=0 skips
#                                            it). It resumes by itself after a reboot. PATCH=0 skips patching only within 24 h of the last
#                                            full patch (apt packages, kernel, the resident snaps): the daily rule
#   cloud/oci_launch.sh watch visible|blind  stop the instance through Oracle's API when the loop ends, after copying
#                                            its log to ~/.gr-oci/watch-SET/. A power-off from inside the machine does
#                                            not stop billing: Oracle keeps it RUNNING (Stopping an Instance, Oracle's
#                                            docs; seen 2026-12-07), so the guest no longer powers itself off
#                                            (AUTO_STOP=1 brings that back). Recovers by itself: SSH retried, this
#                                            Mac's address re-allowed if it changed, idle sleep held off (caffeinate);
#                                            unreachable 30 min while Oracle says RUNNING: stopped (the loop resumes
#                                            on start). Log: ~/.gr-oci/watch-SET.log
#   cloud/oci_launch.sh la-threads           idea #10 (cloud/la_threads.sh): layer assignment on mempool_cluster_ranking
#                                            at 8 / 10 / 12 / 16 threads (THREADS=, those <= nproc), twice each
#                                            (REPEAT=), as the unit gr-la, never beside the loop; run it after setup
#                                            and before the first loop (~1.5 h). Results: pull la_threads DEST
#   cloud/oci_launch.sh status | ssh | ip    status: patch status, unit states, log tails, memory, disk
#   cloud/oci_launch.sh pull visible|blind DEST    copy runs/SET and the instance's logs to ~/Code/GlobalRouterRuns/DEST
#                                            (as DEST/runs/..., DEST/logs/...) and check every file's SHA-256
#   cloud/oci_launch.sh resize OCPUS MEM_GB  change the machine's size in place (Oracle reboots it; files stay); refused
#                                            while setup, la-threads or a loop runs
#   cloud/oci_launch.sh stop | start         a stopped E5 instance is billed for its disk only
#   cloud/oci_launch.sh terminate            terminate the instance and delete its boot volume (asks first)
#   cloud/oci_launch.sh allow-ssh            re-allow SSH after this Mac's public address changed
#
# Needs: the OCI command-line tool (`brew install oci-cli`) set up with your own API key (`oci setup config`; this
# script never reads, asks for or stores credentials -- it reads only the tenancy id from ~/.oci/config, as the default
# compartment; OCI_COMPARTMENT= to use another), and an SSH key pair (SSH_PUBKEY, default ~/.ssh/id_ed25519.pub or
# ~/.ssh/id_rsa.pub). OCI_PROFILE= picks a profile of the config. State (OCIDs) and the local command log (commands.log) live in ~/.gr-oci;
# every command run on the instance is logged there with time stamps, wall clock and CPU time (~/logs;
# cloud/remote_log.sh).
#
# Billing (unverified: third-party trackers, Dec 2026): E5 Flex ~0.03 USD per OCPU-hour + ~0.002 USD per GB-hour,
# so ~0.75 USD/h at 8 OCPUs and 256 GB; preemptible half that. Boot volumes are billed while they exist, running or not.
# A new account's service limits may allow fewer E5 OCPUs or less memory than this shape asks for; the launch error
# then names the limit (raise it in the console: Governance -> Limits, Quotas and Usage). Unverified: whether a free
# trial account's credit covers this shape.
#
# Checked against Oracle's CLI command reference (v3.97.0, 2026-12-07): every command and option used here exists;
# --boot-volume-size-in-gbs is passed only with --image-id (it cannot be combined with --source-details). Not checked
# (the reference pages show no output or JSON schemas; this script has not been run against OCI): the output keys read
# with --query ("public-ip", "lifecycle-state", "default-route-table-id", "boot-volume-id"), the JSON keys of
# --shape-config / --source-details / --preemptible-instance-config (`oci compute instance launch
# --generate-param-json-input <name>` prints them), the egress protocol value "all", and the image's operating system
# name "Canonical Ubuntu".
#
# PREEMPTIBLE=1: OCI reclaims such an instance by terminating it (not stopping it). This script keeps the boot volume
# (preserveBootVolume), and `relaunch` starts a new instance from it, after which `run` with the same set resumes the
# loop (--resume reads ~/runs/<set>/scores.jsonl). Untested.
# Plain bash 3.2 (macOS /bin/bash).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/.." && pwd)
NAME=${GR_OCI_NAME:-gr-oci}
OCPUS=${OCPUS:-8}
MEM_GB=${MEM_GB:-256}
DISK_GB=${DISK_GB:-300}
SHAPE=${SHAPE:-VM.Standard.E5.Flex}
STATE=$HOME/.gr-oci
PROG=oci_launch.sh
OCI="oci"
[ -n "${OCI_PROFILE:-}" ] && OCI="oci --profile $OCI_PROFILE"

need_oci() {
  command -v oci >/dev/null || die "the OCI command-line tool is not installed (brew install oci-cli; then oci setup config)"
}
compartment() {
  if [ -n "${OCI_COMPARTMENT:-}" ]; then echo "$OCI_COMPARTMENT"; return; fi
  local prof=${OCI_PROFILE:-DEFAULT} t
  t=$(awk -v p="[$prof]" '$0==p{on=1;next} /^\[/{on=0} on && /^tenancy[ ]*=/{sub(/^tenancy[ ]*=[ ]*/,"");print;exit}' \
      "$HOME/.oci/config" 2>/dev/null)
  [ -n "$t" ] || die "no tenancy in ~/.oci/config for profile $prof; set OCI_COMPARTMENT"
  echo "$t"
}
get() { [ -s "$STATE/$1" ] || die "no $1 recorded in $STATE (run ${2:-launch} first)"; cat "$STATE/$1"; }
host_ip() {
  local a
  need_oci
  a=$($OCI compute instance list-vnics --instance-id "$(get instance)" --query 'data[0]."public-ip"' --raw-output)
  [ -n "$a" ] && [ "$a" != null ] || die "the instance has no public address (stopped? run: $0 start)"
  echo "$a"
}
. "$HERE/common.sh"

sl_rules() { # ingress: SSH from one address; egress: everything
  echo "--ingress-security-rules"
  echo "[{\"source\":\"$1/32\",\"protocol\":\"6\",\"isStateless\":false,\"tcpOptions\":{\"destinationPortRange\":{\"min\":22,\"max\":22}}}]"
  echo "--egress-security-rules"
  echo '[{"destination":"0.0.0.0/0","protocol":"all","isStateless":false}]'
}

cmd_network() {
  need_oci
  [ ! -s "$STATE/subnet" ] || die "a network is already recorded (subnet $(cat "$STATE/subnet"))"
  local c vcn igw rt sl sub me
  c=$(compartment)
  me=$(my_ip)
  vcn=$($OCI network vcn create --compartment-id "$c" --cidr-blocks '["10.0.0.0/16"]' --display-name "$NAME-vcn" \
        --wait-for-state AVAILABLE --query 'data.id' --raw-output)
  echo "$vcn" > "$STATE/vcn"
  igw=$($OCI network internet-gateway create --compartment-id "$c" --vcn-id "$vcn" --is-enabled true \
        --display-name "$NAME-igw" --wait-for-state AVAILABLE --query 'data.id' --raw-output)
  echo "$igw" > "$STATE/igw"
  rt=$($OCI network vcn get --vcn-id "$vcn" --query 'data."default-route-table-id"' --raw-output)
  $OCI network route-table update --rt-id "$rt" --force \
    --route-rules "[{\"cidrBlock\":\"0.0.0.0/0\",\"networkEntityId\":\"$igw\"}]" >/dev/null
  sl=$($OCI network security-list create --compartment-id "$c" --vcn-id "$vcn" --display-name "$NAME-ssh" \
       $(sl_rules "$me") --wait-for-state AVAILABLE --query 'data.id' --raw-output)
  echo "$sl" > "$STATE/seclist"
  sub=$($OCI network subnet create --compartment-id "$c" --vcn-id "$vcn" --cidr-block 10.0.0.0/24 \
        --display-name "$NAME-subnet" --route-table-id "$rt" --security-list-ids "[\"$sl\"]" \
        --wait-for-state AVAILABLE --query 'data.id' --raw-output)
  echo "$sub" > "$STATE/subnet"
  echo "network ready (SSH allowed from $me only). Next: $0 launch"
}

cmd_allow_ssh() {
  need_oci
  local me
  me=$(my_ip)
  $OCI network security-list update --security-list-id "$(get seclist network)" --force $(sl_rules "$me") >/dev/null
  echo "SSH now allowed from $me only"
}

launch_from() { # $1: --image-id IMAGE, or --source-boot-volume BOOTVOL
  local c ad key pre="" id src
  c=$(compartment)
  ad=$($OCI iam availability-domain list --compartment-id "$c" --query 'data[0].name' --raw-output)
  key=$(pubkey)
  if [ "$1" = image ]; then
    src="--image-id $2"
  else
    src="--source-details {\"sourceType\":\"bootVolume\",\"bootVolumeId\":\"$2\"}"
  fi
  [ "${PREEMPTIBLE:-0}" = 1 ] &&
    pre='--preemptible-instance-config {"preemptionAction":{"type":"TERMINATE","preserveBootVolume":true}}'
  local boot=""
  [ "$1" = image ] && boot="--boot-volume-size-in-gbs $DISK_GB"
  id=$($OCI compute instance launch --compartment-id "$c" --availability-domain "$ad" --shape "$SHAPE" \
       --shape-config "{\"ocpus\":$OCPUS,\"memoryInGBs\":$MEM_GB}" $src $boot \
       --subnet-id "$(get subnet network)" --assign-public-ip true --ssh-authorized-keys-file "$key" \
       --display-name "$NAME" $pre --wait-for-state RUNNING --query 'data.id' --raw-output)
  echo "$id" > "$STATE/instance"
  $OCI compute boot-volume-attachment list --compartment-id "$c" --availability-domain "$ad" --instance-id "$id" \
    --query 'data[0]."boot-volume-id"' --raw-output > "$STATE/bootvol"
  echo "running: $id ($SHAPE, $OCPUS OCPUs, $MEM_GB GB$([ "${PREEMPTIBLE:-0}" = 1 ] && echo ', preemptible')) at $(host_ip)"
}

cmd_launch() {
  need_oci
  [ ! -s "$STATE/instance" ] || die "an instance is already recorded ($(cat "$STATE/instance")); terminate it first"
  local img
  img=$($OCI compute image list --compartment-id "$(compartment)" --operating-system "Canonical Ubuntu" \
        --operating-system-version "22.04" --shape "$SHAPE" --sort-by TIMECREATED --sort-order DESC \
        --query 'data[0].id' --raw-output)
  [ -n "$img" ] && [ "$img" != null ] || die "no Ubuntu 22.04 image for $SHAPE in this region"
  launch_from image "$img"
  echo "Next: $0 push"
}

cmd_relaunch() { # after a preemptible instance was reclaimed: a new instance on the kept boot volume
  need_oci
  local bv st
  bv=$(get bootvol)
  st=$($OCI compute instance get --instance-id "$(get instance)" --query 'data."lifecycle-state"' --raw-output 2>/dev/null || echo gone)
  [ "$st" = TERMINATED ] || [ "$st" = gone ] || die "the recorded instance is $st, not terminated"
  launch_from bootvol "$bv"
  echo "Next: $0 run <the same set>   (resumes from its scores)"
}

cmd_terminate() {
  need_oci
  local id
  id=$(get instance)
  printf 'Terminate %s and delete its boot volume (every file on it, including unpulled runs)? Type yes: ' "$id"
  read -r ans
  [ "$ans" = yes ] || die "not terminated"
  # terminate's --wait-for-state takes the work request's states (ACCEPTED, FAILED, IN_PROGRESS, SUCCEEDED), not
  # the instance's (Oracle CLI reference, compute/instance/terminate)
  $OCI compute instance terminate --instance-id "$id" --preserve-boot-volume false --force \
    --wait-for-state SUCCEEDED >/dev/null
  rm -f "$STATE/instance" "$STATE/bootvol"
  echo "terminated $id. The network (free) stays; its OCIDs are in $STATE."
}

cmd_resize() { # OCPUS MEM_GB: change the running machine's size in place (Oracle reboots it; disk and files stay)
  need_oci
  local o=${1:-} m=${2:-} id b
  case "$o" in '' | *[!0-9]*) o=x ;; esac
  case "$m" in '' | *[!0-9]*) o=x ;; esac
  case "$o" in x) die "usage: $0 resize OCPUS MEM_GB (whole numbers, e.g. resize 16 320)" ;; esac
  [ "$o" -ge 1 ] && [ "$m" -ge "$o" ] && [ "$m" -le $((o * 64)) ] || die "E5 Flex takes 1-64 GB per OCPU: $m GB on $o OCPUs is outside that"
  id=$(get instance)
  b=$(instance_busy); [ -z "$b" ] || die "busy: $b; resizing reboots the machine under it"
  say "resizing to $o OCPUs and $m GB; the machine reboots (oci compute instance update help: a running instance is rebooted when its shape changes)"
  $OCI compute instance update --instance-id "$id" --shape-config "{\"ocpus\":$o,\"memoryInGBs\":$m}" --force \
    --wait-for-state RUNNING >/dev/null
  need_addr
  wait_ssh || die "no SSH answer 10 min after the resize; check: $0 status"
  rsh 'echo "cpus $(nproc), memory $(free -g | awk '"'"'/^Mem:/ {print $2}'"'"') GB visible, kernel $(uname -r)"'
  say "resized; next steps are unchanged"
}

# watch SET: the loop's end, seen over SSH every POLL seconds (default 30: the guest of a loop started before
# 2026-12-07 powers off a minute after it ends, and the watcher cancels that first), then an API stop
stop_instance() {
  local id; id=$(get instance)
  if $OCI compute instance action --instance-id "$id" --action SOFTSTOP --wait-for-state STOPPED \
       --max-wait-seconds 900 > /dev/null 2>&1; then say "instance stopped (SOFTSTOP)"; return 0; fi
  say "SOFTSTOP did not reach STOPPED in 15 min; powering off (STOP)"
  $OCI compute instance action --instance-id "$id" --action STOP --wait-for-state STOPPED --max-wait-seconds 900 \
    > /dev/null && say "instance stopped (STOP)"
}
cmd_watch() {
  need_oci
  local set=${1:-} poll=${POLL:-30} out st miss=0 down=0 W mark
  [ "$set" = visible ] || [ "$set" = blind ] || die "usage: $0 watch visible|blind"
  W="$STATE/watch-$set"; mkdir -p "$W"
  caffeinate -i -w $$ 2> /dev/null &   # recovery: keep this Mac from idle-sleeping while the watch runs
  say "watching the $set loop every ${poll} s; when it ends: log to $W, then an API stop"
  while :; do
    ADDR=""; ADDR=$(host_ip 2> /dev/null) || ADDR=""
    out=""
    [ -z "$ADDR" ] || out=$(ssh $SSHO -o ConnectTimeout=20 -o BatchMode=yes "ubuntu@$ADDR" \
      "echo UNIT \$(systemctl is-active gr-loop); [ -f ~/runs/current ] && echo CURRENT; for m in done failed; do [ -f ~/runs/$set.\$m ] && echo MARK \$m; done; echo POLLOK" 2> /dev/null) || true
    if printf '%s\n' "$out" | grep -q '^POLLOK'; then
      miss=0; down=0
      # ended: the unit is failed (a kill such as the out-of-memory killer's ends the wrapper before it removes
      # ~/runs/current, Part 243: the watch waited 20 min on a dead loop), or it is not active and `current` is gone
      if printf '%s\n' "$out" | grep -q '^UNIT failed' \
         || { ! printf '%s\n' "$out" | grep -q '^UNIT active' && ! printf '%s\n' "$out" | grep -q '^CURRENT'; }; then
        mark=$(printf '%s\n' "$out" | sed -n 's/^MARK //p' | head -n 1)
        rsh 'sudo shutdown -c 2> /dev/null; true' > /dev/null 2>&1 || true
        scp -q $SSHO "ubuntu@$ADDR:runs/$set.log" "$W/$set.log" 2> /dev/null || say "could not copy ~/runs/$set.log"
        rsh "tail -n 60 ~/runs/$set.log; ls -la ~/runs/$set 2> /dev/null | tail -n 20" > "$W/tail.txt" 2>&1 || true
        # the evidence for a failure, before the stop makes it unreachable: the work folder's small files (error logs,
        # scores; never routes) and the kernel's out-of-memory lines
        rsh "cd ~/runs/$set 2> /dev/null && find . -maxdepth 1 -type f -size -2M \( -name '*.err' -o -name '*.score' -o -name '*.jsonl' -o -name '*.out' \) -print0 | tar -czf - --null -T -" \
          > "$W/small-files.tgz" 2> /dev/null || say "could not copy the work folder's small files"
        rsh "sudo dmesg -T 2> /dev/null | grep -iE 'out of memory|oom|killed process' | tail -n 20; free -g; df -h ~ | tail -n 1" \
          > "$W/system.txt" 2>&1 || true
        say "the $set loop ended (${mark:-no marker}); log in $W; stopping the instance"
        stop_instance; return 0
      fi
    else
      miss=$((miss + 1))
      st=$($OCI compute instance get --instance-id "$(get instance)" --query 'data."lifecycle-state"' --raw-output 2> /dev/null) || st=""
      case "$st" in
        STOPPED | TERMINATED) say "the instance is $st; nothing to stop"; return 0 ;;
        RUNNING) down=$((down + poll)) ;;
        *) down=0 ;;   # Oracle not answering, or the instance is starting / stopping
      esac
      # recovery: SSH is allowed from one address; if this Mac's changed, allow the new one (once per outage)
      [ $miss -ne 4 ] || { say "no SSH answer for 4 polls; re-allowing this Mac's address"; cmd_allow_ssh > /dev/null 2>&1 || say "re-allowing failed"; }
      if [ $down -ge "${DOWN_STOP_S:-1800}" ]; then
        say "RUNNING but unreachable for $((${DOWN_STOP_S:-1800} / 60)) min (the guest powered off, or SSH is broken); stopping through the API"
        stop_instance; return 0
      fi
    fi
    sleep "$poll"
  done
}
# after `run`: start the watch in the background unless one is running (WATCH=0 skips it)
after_run() {
  local set=$1
  [ "${WATCH:-1}" = 1 ] || { say "WATCH=0: no watch; stop the instance yourself when the loop ends"; return 0; }
  if pgrep -f "oci_launch.sh [w]atch $set" > /dev/null; then say "a watch of the $set loop is already running"; return 0; fi
  nohup "$0" watch "$set" >> "$STATE/watch-$set.log" 2>&1 < /dev/null &
  say "started the watch (pid $!, log $STATE/watch-$set.log): it stops the instance through the API when the loop ends"
}
AUTO_STOP=${AUTO_STOP:-0}   # a guest power-off does not stop Oracle's billing; the watch does

common_dispatch "$@"
case "${1:-}" in
  network) cmd_network ;;
  allow-ssh) cmd_allow_ssh ;;
  launch) cmd_launch ;;
  relaunch) cmd_relaunch ;;
  stop) need_oci; $OCI compute instance action --instance-id "$(get instance)" --action SOFTSTOP \
          --wait-for-state STOPPED >/dev/null; echo "stopped" ;;
  start) need_oci; $OCI compute instance action --instance-id "$(get instance)" --action START \
           --wait-for-state RUNNING >/dev/null; echo "running at $(host_ip)" ;;
  terminate) cmd_terminate ;;
  resize) shift; cmd_resize "$@" ;;
  watch) shift; cmd_watch "$@" ;;
  *) sed -n '2,69p' "$0"; exit 2 ;;
esac
