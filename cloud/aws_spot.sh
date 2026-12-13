#!/bin/bash
# aws_spot.sh -- run the ISPD 2025 mempool_cluster timing loop on an AWS EC2 spot machine with enough memory for the
# long-lived OpenROAD session (on a 24 GB Mac it was killed at ~155 GB of footprint, CLAUDE.md / Part 231).
#
# Run from the Mac, in this order:
#   cloud/aws_spot.sh launch [TYPE]          start a persistent spot instance (default r7i.8xlarge, 256 GB, 32 vCPU)
#   cloud/aws_spot.sh push                   send the contest's ISPD2025_benchmarks.zip and the GPL OpenSTA patch with
#                                            the Mac's SHA-256 of both and of every input file the Mac has; the
#                                            instance checks the transfer (cloud/common.sh)
#   cloud/aws_spot.sh setup                  patch the instance fully (apt full-upgrade, reboot if an update needs
#                                            it, unattended security upgrades without automatic reboots), then build
#                                            in the background as the unit gr-setup: unzip and check the inputs,
#                                            clone this repo at HEAD, build pd39route, both OpenROAD trees, the
#                                            evaluator (~1-2 h; log: setup.log; ends with SETUP OK)
#   cloud/aws_spot.sh run visible|blind [timing_loop options]
#                                            patch again, then start the loop (--slack-bands 16, --lean; --resume once
#                                            its work dir exists; inputs checked against their manifest first). It
#                                            restarts by itself after a spot interruption, and the instance stops
#                                            itself when the loop ends (AUTO_STOP=0 to keep it up). PATCH=0 skips
#                                            patching in setup and run
#   cloud/aws_spot.sh la-threads             idea #10 (cloud/la_threads.sh): layer assignment on mempool_cluster_ranking
#                                            at 8 / 10 / 12 / 16 threads (THREADS=, those <= nproc), twice each
#                                            (REPEAT=), as the unit gr-la, never beside the loop; run it after setup
#                                            and before the first loop (~1.5 h). Results: pull la_threads DEST
#   cloud/aws_spot.sh status                 patch status, unit states, log tails, memory, disk
#   cloud/aws_spot.sh pull visible|blind DEST    copy runs/SET and the instance's logs to ~/Code/GlobalRouterRuns/DEST
#                                            (as DEST/runs/..., DEST/logs/...) and check every file's SHA-256
#   cloud/aws_spot.sh stop | start | ssh | ip
#   cloud/aws_spot.sh terminate              cancel the spot request, terminate the instance, delete its disk
#
# Needs: the AWS command-line tool (`brew install awscli`) configured with your own credentials (`aws configure`;
# this script never reads, asks for or stores them), and an SSH key pair (SSH_PUBKEY, default ~/.ssh/id_ed25519.pub
# or ~/.ssh/id_rsa.pub). Settings: AWS_REGION (default us-east-2), DISK_GB (300), GR_SPOT_NAME (gr-spot).
# State (instance id) and the local command log (commands.log) live in ~/.gr-spot, outside the repository. Every command
# run on the instance is logged there with time stamps, wall clock and CPU time (~/logs; cloud/remote_log.sh).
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
PROG=aws_spot.sh
AWS="aws --region $REGION --output text"
need_aws() { command -v aws >/dev/null || die "the AWS command-line tool is not installed (brew install awscli; then aws configure)"; }
iid() { [ -s "$STATE/instance" ] || die "no instance recorded in $STATE/instance (run launch first)"; cat "$STATE/instance"; }
host_ip() {
  local a
  a=$($AWS ec2 describe-instances --instance-ids "$(iid)" --query 'Reservations[0].Instances[0].PublicIpAddress')
  [ -n "$a" ] && [ "$a" != None ] || die "the instance has no public address (stopped? run: $0 start)"
  echo "$a"
}
. "$HERE/common.sh"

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
  myip=$(my_ip)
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
  echo "running at $(host_ip); SSH allowed from $myip only. Next: $0 push"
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

common_dispatch "$@"
case "${1:-}" in
  launch) shift; cmd_launch "$@" ;;
  stop) need_aws; $AWS ec2 stop-instances --instance-ids "$(iid)" >/dev/null; echo "stopping $(iid)" ;;
  start) need_aws; $AWS ec2 start-instances --instance-ids "$(iid)" >/dev/null
         $AWS ec2 wait instance-running --instance-ids "$(iid)"; echo "running at $(host_ip)" ;;
  terminate) cmd_terminate ;;
  *) sed -n '2,40p' "$0"; exit 2 ;;
esac
