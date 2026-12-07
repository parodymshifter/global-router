#!/bin/bash
# aws_spot.sh -- run the ISPD 2025 mempool_cluster timing loop on an AWS EC2 spot machine with enough memory for the
# long-lived OpenROAD session (on a 24 GB Mac it was killed at ~155 GB of footprint, CLAUDE.md / Part 231).
#
# Run from the Mac, in this order:
#   cloud/aws_spot.sh launch [TYPE]          start a persistent spot instance (default r7i.8xlarge, 256 GB, 32 vCPU)
#   cloud/aws_spot.sh push                   copy the mempool_cluster designs, NanGate45 and the GPL OpenSTA patch
#   cloud/aws_spot.sh setup                  clone this repo at HEAD, build pd39route, both OpenROAD trees, the
#                                            evaluator (in the background on the instance; ~1-2 h; log: setup.log)
#   cloud/aws_spot.sh run visible|blind [timing_loop options]
#                                            start the loop (SLACK_BANDS=16, --lean; --resume once its work dir
#                                            exists). It restarts by itself after a spot interruption, and the
#                                            instance stops itself when the loop ends (AUTO_STOP=0 to keep it up)
#   cloud/aws_spot.sh status                 loop log tail, memory, disk
#   cloud/aws_spot.sh pull visible|blind DEST    copy the work dir to ~/Code/GlobalRouterRuns/DEST
#   cloud/aws_spot.sh stop | start | ssh | ip
#   cloud/aws_spot.sh terminate              cancel the spot request, terminate the instance, delete its disk
#
# Needs: the AWS command-line tool (`brew install awscli`) configured with your own credentials (`aws configure`;
# this script never reads, asks for or stores them), and an SSH key pair (SSH_PUBKEY, default ~/.ssh/id_ed25519.pub
# or ~/.ssh/id_rsa.pub). Settings: AWS_REGION (default us-east-2), DISK_GB (300), GR_SPOT_NAME (gr-spot).
# State (instance id) lives in ~/.gr-spot, outside the repository.
#
# Billing: a running instance is billed by the second at the spot price (at most the on-demand price, ~2.1 USD/h for
# r7i.8xlarge in us-east -- unverified, a third-party tracker's figure); a stopped one costs only its disk (~0.08
# USD per GB-month for gp3, ~24 USD/month at 300 GB -- unverified). `terminate` ends both.
# Plain bash 3.2 (macOS /bin/bash).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/.." && pwd)
NAME=${GR_SPOT_NAME:-gr-spot}
REGION=${AWS_REGION:-us-east-2}
DISK_GB=${DISK_GB:-300}
STATE=$HOME/.gr-spot
mkdir -p "$STATE"
AWS="aws --region $REGION --output text"
SSHO="-o StrictHostKeyChecking=accept-new -o UserKnownHostsFile=$STATE/known_hosts -o ServerAliveInterval=30"
BENCH="$REPO/gr/bench/ispd25/ISPD2025_benchmarks"
EVAL=$HOME/Code/GlobalRouterRuns/ispd25eval
GPL_PATCH=$HOME/Code/GlobalRouterRuns/p227/s2/sta_power_tns.gpl3.patch

die() { echo "aws_spot.sh: $*" >&2; exit 1; }
need_aws() { command -v aws >/dev/null || die "the AWS command-line tool is not installed (brew install awscli; then aws configure)"; }
iid() { [ -s "$STATE/instance" ] || die "no instance recorded in $STATE/instance (run launch first)"; cat "$STATE/instance"; }
ip() {
  local a
  a=$($AWS ec2 describe-instances --instance-ids "$(iid)" --query 'Reservations[0].Instances[0].PublicIpAddress')
  [ -n "$a" ] && [ "$a" != None ] || die "the instance has no public address (stopped? run: $0 start)"
  echo "$a"
}
rsh() { ssh $SSHO "ubuntu@$(ip)" "$@"; }

pubkey() {
  local k=${SSH_PUBKEY:-}
  if [ -z "$k" ]; then
    for c in "$HOME/.ssh/id_ed25519.pub" "$HOME/.ssh/id_rsa.pub"; do [ -f "$c" ] && { k=$c; break; }; done
  fi
  [ -n "$k" ] && [ -f "$k" ] || die "no SSH public key found; set SSH_PUBKEY"
  echo "$k"
}

cmd_launch() {
  need_aws
  local type=${1:-r7i.8xlarge}
  [ ! -s "$STATE/instance" ] || die "an instance is already recorded ($(cat "$STATE/instance")); terminate it first"
  local ami key sg myip vpc
  ami=$($AWS ssm get-parameter --name /aws/service/canonical/ubuntu/server/22.04/stable/current/amd64/hvm/ebs-gp2/ami-id \
        --query Parameter.Value)
  key=$(pubkey)
  if ! $AWS ec2 describe-key-pairs --key-names "$NAME" >/dev/null 2>&1; then
    $AWS ec2 import-key-pair --key-name "$NAME" --public-key-material "fileb://$key" >/dev/null
    echo "imported SSH public key $key as key pair $NAME"
  fi
  vpc=$($AWS ec2 describe-vpcs --filters Name=isDefault,Values=true --query 'Vpcs[0].VpcId')
  [ "$vpc" != None ] || die "no default VPC in $REGION"
  sg=$($AWS ec2 describe-security-groups --filters Name=group-name,Values="$NAME-ssh" Name=vpc-id,Values="$vpc" \
       --query 'SecurityGroups[0].GroupId')
  if [ "$sg" = None ]; then
    sg=$($AWS ec2 create-security-group --group-name "$NAME-ssh" --description "SSH for $NAME" --vpc-id "$vpc" \
         --query GroupId)
  fi
  myip=$(curl -fsS https://checkip.amazonaws.com | tr -d '[:space:]')
  $AWS ec2 authorize-security-group-ingress --group-id "$sg" --protocol tcp --port 22 --cidr "$myip/32" \
    >/dev/null 2>&1 || true   # already allowed
  local id
  id=$($AWS ec2 run-instances --image-id "$ami" --instance-type "$type" --key-name "$NAME" \
       --security-group-ids "$sg" \
       --instance-market-options 'MarketType=spot,SpotOptions={SpotInstanceType=persistent,InstanceInterruptionBehavior=stop}' \
       --instance-initiated-shutdown-behavior stop \
       --block-device-mappings "DeviceName=/dev/sda1,Ebs={VolumeSize=$DISK_GB,VolumeType=gp3,DeleteOnTermination=true}" \
       --tag-specifications "ResourceType=instance,Tags=[{Key=Name,Value=$NAME}]" \
       --query 'Instances[0].InstanceId')
  echo "$id" > "$STATE/instance"
  echo "launched $id ($type, $DISK_GB GB, $REGION); waiting until it runs"
  $AWS ec2 wait instance-running --instance-ids "$id"
  echo "running at $(ip); SSH allowed from $myip only. Next: $0 push"
}

cmd_push() {
  local d
  for d in "$BENCH/visible/mempool_cluster" "$BENCH/blind/mempool_cluster" "$BENCH/evaluation" "$EVAL/NanGate45"; do
    [ -d "$d" ] || die "missing $d"
  done
  [ -f "$GPL_PATCH" ] || die "missing $GPL_PATCH (the session build's OpenSTA patch)"
  rsh 'mkdir -p ~/stage/visible ~/stage/blind'
  local a
  a=$(ip)
  rsync -a -e "ssh $SSHO" "$BENCH/visible/mempool_cluster" "ubuntu@$a:stage/visible/"
  rsync -a -e "ssh $SSHO" "$BENCH/blind/mempool_cluster" "ubuntu@$a:stage/blind/"
  rsync -a -e "ssh $SSHO" "$BENCH/evaluation" "$EVAL/NanGate45" "$GPL_PATCH" "ubuntu@$a:stage/"
  echo "pushed. Next: $0 setup"
}

cmd_setup() {
  local url commit
  url=$(git -C "$REPO" remote get-url origin)
  commit=$(git -C "$REPO" rev-parse HEAD)
  git -C "$REPO" fetch -q origin 2>/dev/null || true
  git -C "$REPO" merge-base --is-ancestor "$commit" '@{u}' 2>/dev/null ||
    die "HEAD $commit is not pushed; the instance clones from $url"
  scp $SSHO "$HERE/remote_setup.sh" "ubuntu@$(ip):remote_setup.sh" >/dev/null
  rsh "chmod +x remote_setup.sh && nohup ./remote_setup.sh '$url' '$commit' > setup.log 2>&1 < /dev/null &"
  echo "setup started on the instance (log: ~/setup.log; '$0 status' shows its tail). It ends with 'SETUP OK'."
}

cmd_run() {
  local set=${1:-}
  [ "$set" = visible ] || [ "$set" = blind ] || die "usage: $0 run visible|blind [timing_loop options]"
  shift
  local extra="" a
  for a in "$@"; do extra="$extra '$a'"; done
  rsh "AUTO_STOP=${AUTO_STOP:-1} ~/gr-run.sh start $set $extra"
}

cmd_status() {
  rsh 'date; echo; for f in ~/setup.log ~/runs/*.log; do [ -f "$f" ] && { echo "== $f"; tail -n 8 "$f"; }; done;
       echo; free -g | head -2; df -h / | tail -1; pgrep -fa "timing_loop|openroad|pd39route" | cut -c1-150 || true'
}

cmd_pull() {
  local set=${1:-} dest=${2:-}
  [ -n "$set" ] && [ -n "$dest" ] || die "usage: $0 pull visible|blind DEST (under ~/Code/GlobalRouterRuns)"
  mkdir -p "$HOME/Code/GlobalRouterRuns/$dest"
  rsync -a -e "ssh $SSHO" "ubuntu@$(ip):runs/$set" "ubuntu@$(ip):runs/$set.log" "$HOME/Code/GlobalRouterRuns/$dest/"
  echo "copied to ~/Code/GlobalRouterRuns/$dest/"
}

cmd_terminate() {
  need_aws
  local id req
  id=$(iid)
  printf 'Terminate %s and delete its %s GB disk (every file on it, including unpulled runs)? Type yes: ' "$id" "$DISK_GB"
  read -r ans
  [ "$ans" = yes ] || die "not terminated"
  req=$($AWS ec2 describe-instances --instance-ids "$id" --query 'Reservations[0].Instances[0].SpotInstanceRequestId')
  [ "$req" = None ] || $AWS ec2 cancel-spot-instance-requests --spot-instance-request-ids "$req" >/dev/null
  $AWS ec2 terminate-instances --instance-ids "$id" >/dev/null
  rm -f "$STATE/instance"
  echo "terminated $id (spot request $req cancelled)"
}

case "${1:-}" in
  launch) shift; cmd_launch "$@" ;;
  push) cmd_push ;;
  setup) cmd_setup ;;
  run) shift; cmd_run "$@" ;;
  status) cmd_status ;;
  pull) shift; cmd_pull "$@" ;;
  stop) need_aws; $AWS ec2 stop-instances --instance-ids "$(iid)" >/dev/null; echo "stopping $(iid)" ;;
  start) need_aws; $AWS ec2 start-instances --instance-ids "$(iid)" >/dev/null
         $AWS ec2 wait instance-running --instance-ids "$(iid)"; echo "running at $(ip)" ;;
  ssh) shift; rsh "$@" ;;
  ip) ip ;;
  terminate) cmd_terminate ;;
  *) sed -n '2,30p' "$0"; exit 2 ;;
esac
