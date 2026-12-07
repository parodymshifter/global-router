#!/bin/bash
# remote_setup.sh REPO_URL COMMIT -- runs on the EC2 instance (Ubuntu 22.04, user ubuntu), started by
# `cloud/aws_spot.sh setup` after `push` has put the designs, the evaluator source, NanGate45 and the GPL OpenSTA patch
# in ~/stage. It rebuilds the Mac's layout, which gr/timing_loop.py's paths assume:
#   ~/Code/Global Router                      this repository at COMMIT; gr/pd39route built and self-tested
#   ~/Code/GlobalRouterRuns/ispd25eval        NanGate45 and the contest's evaluator (built as its makefile builds it)
#   ~/Code/OpenROAD_ISPD25                    the contest's OpenROAD fork, openroad/setup.sh's commit and patches
#   ~/Code/OpenROAD_ISPD25_inc                the same plus the session patches (openroad/README.md)
# and installs ~/gr-run.sh with a systemd unit that restarts the loop after a spot interruption.
#
# Unverified (openroad/README.md: "a rebuild from these files on another machine" was never checked): the fork's own
# dependency installer (etc/DependencyInstaller.sh -base / -common -local) and build script (etc/Build.sh) are
# OpenROAD's documented Linux path, and the Mac patch (made against 2026 Homebrew) is assumed to apply and build on
# Ubuntu too. SKIP_FORK_PATCH=1 builds without it if it does not.
set -eu
URL=$1
COMMIT=$2
FORK_COMMIT=1a29dadda2c06e2cb2f5b09b8f7425778dd88b47
REPO="$HOME/Code/Global Router"
EVAL="$HOME/Code/GlobalRouterRuns/ispd25eval"
OR="$HOME/Code/OpenROAD_ISPD25"
ORI="$HOME/Code/OpenROAD_ISPD25_inc"
NPROC=$(nproc)
step() { echo; echo "== $* ($(date))"; }

step "packages"
sudo apt-get update -q
sudo DEBIAN_FRONTEND=noninteractive apt-get install -yq git build-essential python3 xz-utils rsync

step "repository at $COMMIT"
mkdir -p "$HOME/Code"
[ -d "$REPO/.git" ] || git clone -q "$URL" "$REPO"
git -C "$REPO" fetch -q origin
git -C "$REPO" checkout -q "$COMMIT"
B="$REPO/gr/bench/ispd25/ISPD2025_benchmarks"
mkdir -p "$B/visible" "$B/blind" "$EVAL"
[ -d "$HOME/stage/visible/mempool_cluster" ] && rm -rf "$B/visible/mempool_cluster" && mv "$HOME/stage/visible/mempool_cluster" "$B/visible/"
[ -d "$HOME/stage/blind/mempool_cluster" ] && rm -rf "$B/blind/mempool_cluster" && mv "$HOME/stage/blind/mempool_cluster" "$B/blind/"
[ -d "$HOME/stage/evaluation" ] && rm -rf "$B/evaluation" && mv "$HOME/stage/evaluation" "$B/"
[ -d "$HOME/stage/NanGate45" ] && rm -rf "$EVAL/NanGate45" && mv "$HOME/stage/NanGate45" "$EVAL/"

step "pd39route"
cd "$REPO/gr"
rm -f pd39route   # a fresh file, never copied over (CLAUDE.md)
g++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -pthread -o pd39route pd39route.cpp
./pd39route --selftest | tail -n 3

step "the contest's evaluator"
(cd "$B/evaluation" && rm -f evaluator && g++ -o evaluator evaluator.cpp)   # its makefile's line: assertions on
cp "$B/evaluation/evaluator" "$EVAL/evaluator"

step "OpenROAD fork: clone, pin, patch"
if [ ! -d "$OR/.git" ]; then
  git clone -q --recursive https://github.com/liangrj2014/OpenROAD_ISPD25.git "$OR"
  cd "$OR"
  git checkout -q "$FORK_COMMIT"
  git submodule update -q --init --recursive
  if [ "${SKIP_FORK_PATCH:-0}" != 1 ]; then
    git apply "$REPO/openroad/ispd25_fork_bsd3.patch"
  fi
  # OpenSTA is GPL v3: its one-line change is applied here, as openroad/setup.sh does (GNU sed on Linux).
  sed -i 's/try { \$function }/try { $action }/' src/sta/tcl/Exception.i
  grep -q 'try { \$action }' src/sta/tcl/Exception.i || { echo "the OpenSTA change did not apply"; exit 1; }
  # the session copy: two more patches (openroad/README.md); patch(1), since src/sta is a submodule
  rm -rf "$ORI"
  cp -a "$OR" "$ORI"
  (cd "$ORI" && patch -p1 < "$REPO/openroad/grt_replace_segments.bsd3.patch" &&
   patch -p1 < "$HOME/stage/sta_power_tns.gpl3.patch")
fi

step "OpenROAD dependencies"
cd "$OR"
sudo ./etc/DependencyInstaller.sh -base
./etc/DependencyInstaller.sh -common -local

for T in "$OR" "$ORI"; do
  step "OpenROAD build in $T"
  cd "$T"
  [ -x build/src/openroad ] || ./etc/Build.sh -no-gui -threads="$NPROC" -cmake="-DBUILD_PYTHON=OFF -DENABLE_TESTS=OFF"
  ls -la build/src/openroad
done

step "the loop runner and its restart unit"
cat > "$HOME/gr-run.sh" <<'EOF'
#!/bin/bash
# gr-run.sh start SET [timing_loop options] | loop -- the mempool_cluster loop under systemd (gr-loop.service).
# start records the run in ~/runs/current and starts the unit; the unit (also run at every boot, so a loop cut off by
# a spot interruption resumes) runs the recorded loop in the foreground, adding --resume once its work dir exists.
# When the loop ends, the instance shuts down if AUTO_STOP was 1 (disk kept; `aws_spot.sh start` brings it back).
set -u
R="$HOME/runs"
mkdir -p "$R"
case "${1:-}" in
  start)
    shift
    SET=$1; shift
    pgrep -f gr/timing_loop.py >/dev/null && { echo "a loop is already running"; exit 1; }
    { echo "SET=$SET"; echo "AUTO_STOP=${AUTO_STOP:-1}"; printf 'EXTRA=('; printf "%q " "$@"; echo ')'; } > "$R/current"
    rm -f "$R/$SET.done" "$R/$SET.failed"
    sudo systemctl start gr-loop.service
    echo "started the $SET loop (log ~/runs/$SET.log)" ;;
  loop)
    [ -f "$R/current" ] || exit 0
    . "$R/current"
    W="$R/$SET"
    RES=(); [ -d "$W" ] && RES=(--resume)
    cd "$HOME/Code/Global Router"
    echo "== $(date) loop start: $SET ${RES[*]:-} ${EXTRA[*]:-}" >> "$R/$SET.log"
    SLACK_BANDS=16 python3 gr/timing_loop.py "gr/bench/ispd25/ISPD2025_benchmarks/$SET/mempool_cluster" "$W" \
      --out "$W/mempool_cluster.route" --lean "${RES[@]}" "${EXTRA[@]}" >> "$R/$SET.log" 2>&1
    rc=$?
    echo "== $(date) loop end: exit $rc" >> "$R/$SET.log"
    if [ $rc -eq 0 ]; then touch "$R/$SET.done"; else touch "$R/$SET.failed"; fi
    rm -f "$R/current"
    [ "${AUTO_STOP:-1}" = 1 ] && sudo shutdown -h +1 "gr-run: loop ended (exit $rc)" ;;
  *) echo "usage: $0 start SET [options] | loop"; exit 2 ;;
esac
EOF
chmod +x "$HOME/gr-run.sh"
sudo tee /etc/systemd/system/gr-loop.service > /dev/null <<EOF
[Unit]
Description=mempool_cluster timing loop (resumes after a spot interruption)
After=network-online.target
Wants=network-online.target
[Service]
Type=simple
User=ubuntu
ExecStart=$HOME/gr-run.sh loop
[Install]
WantedBy=multi-user.target
EOF
sudo systemctl daemon-reload
sudo systemctl enable gr-loop.service

step "checks"
cd "$REPO"
python3 gr/timing_loop.py --selftest | tail -n 3
echo "SETUP OK"
