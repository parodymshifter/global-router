#!/bin/bash
# remote_setup.sh -- runs on the cloud instance (Ubuntu 22.04, user ubuntu), driven from the Mac by cloud/common.sh
# (`<launcher> setup`, `run`, `status`). Three entry points:
#
#   remote_setup.sh patch            bring the instance fully up to date and keep it there: wait for cloud-init, apt
#                                    full-upgrade (non-interactive, keeping changed config files), install the tools
#                                    the build needs, turn on unattended security upgrades with automatic reboots OFF
#                                    (the launcher reboots when the patch step reports one is needed, never mid-loop)
#                                    and keep needrestart from restarting the loop's units; ends with a PATCH STATUS line
#   remote_setup.sh patch-status     that line alone (patch-status-quick: without waiting for a busy apt): pending upgrades (security among them), reboot required and for
#                                    which packages, running vs newest installed kernel, unattended-upgrades state
#   remote_setup.sh build URL COMMIT the build, as steps (`step NAME`), each run by ~/bin/gr-logged, so each gets START /
#                                    END lines, wall clock and CPU time in ~/logs (cloud/remote_log.sh). The launcher
#                                    runs it as the transient systemd unit gr-setup, whose control group holds only
#                                    the build, so each step's cgroup CPU is exact.
#
# The build rebuilds the Mac's layout, which gr/timing_loop.py's paths assume:
#   ~/Code/Global Router                      this repository at COMMIT; gr/pd39route built and self-tested
#   ~/Code/GlobalRouterRuns/ispd25eval        the contest's evaluator, and NanGate45 (a link, as on the Mac)
#   ~/Code/OpenROAD_ISPD25                    the contest's OpenROAD fork, openroad/setup.sh's commit and patches
#   ~/Code/OpenROAD_ISPD25_inc                the same plus the session patches (openroad/README.md)
# and installs ~/gr-run.sh with the systemd unit gr-loop that restarts the loop after an interruption.
#
# Integrity (the launcher's `push` put these in ~/stage):
#   MANIFEST.sha256       the Mac's SHA-256 of ISPD2025_benchmarks.zip and the GPL OpenSTA patch, checked by `push`
#                         and again here before anything is used
#   mac-inputs.sha256     the Mac's SHA-256 of every mempool_cluster / NanGate45 / evaluation file the Mac has
#                         (paths inside the zip's ISPD2025_benchmarks/); checked against the files unzipped here, so
#                         the instance routes exactly the inputs the Mac does. Unzip itself checks each member's CRC-32.
#   ~/logs/inputs-MANIFEST.sha256   written here from the installed inputs; gr-run.sh checks it before every loop
#                         start and stops the loop on any mismatch
# The repository and the fork are checked out at full commit hashes and checked clean after checkout.
# ~/logs/provenance.txt records the OS, compilers, commits and the SHA-256 of every built binary.
#
# Unverified (openroad/README.md: "a rebuild from these files on another machine" was never checked): the fork's own
# dependency installer (etc/DependencyInstaller.sh -base / -common -local) and build script (etc/Build.sh) are
# OpenROAD's documented Linux path, and the Mac patch (made against 2026 Homebrew) is assumed to apply and build on
# Ubuntu too. SKIP_FORK_PATCH=1 builds without it if it does not.
set -eu
SELF=$(readlink -f "$0")
FORK_COMMIT=1a29dadda2c06e2cb2f5b09b8f7425778dd88b47
REPO="$HOME/Code/Global Router"
EVAL="$HOME/Code/GlobalRouterRuns/ispd25eval"
OR="$HOME/Code/OpenROAD_ISPD25"
ORI="$HOME/Code/OpenROAD_ISPD25_inc"
B="$REPO/gr/bench/ispd25/ISPD2025_benchmarks"
ST="$HOME/stage"
UNZ="$ST/unz/ISPD2025_benchmarks"
LOGD="$HOME/logs"
GL="$HOME/bin/gr-logged"
NPROC=$(nproc)
APT_ENV="DEBIAN_FRONTEND=noninteractive NEEDRESTART_MODE=l"   # l: needrestart lists, never restarts, during our apt
APT_OPT="-yq -o DPkg::Lock::Timeout=900 -o Dpkg::Options::=--force-confdef -o Dpkg::Options::=--force-confold"
mkdir -p "$LOGD"
die() { echo "remote_setup.sh: $*" >&2; exit 1; }
L() { local label=$1; shift; "$GL" "$label" "$@"; }
apt_() { sudo env $APT_ENV apt-get $APT_OPT "$@"; }

# ---- patching -------------------------------------------------------------------------------------------------------
# apt-get update, waiting up to $1 seconds (default 900) for a busy apt: DPkg::Lock::Timeout covers dpkg's lock but not
# the package lists' lock, so the boot-time apt run made the first patch after a start fail at once (2026-12-08, exit 100)
apt_update() {
  local w=${1:-900} t=0 out rc
  while :; do
    out=$(sudo apt-get update -q -o DPkg::Lock::Timeout="$w" 2>&1) && rc=0 || rc=$?   # (set -e: never a bare failing assignment)
    [ $rc -ne 0 ] && printf '%s\n' "$out" | grep -q 'Could not get lock' && [ $t -lt "$w" ] || { printf '%s\n' "$out"; return $rc; }
    echo "apt is busy (another apt holds its lock); retrying in 10 s"; sleep 10; t=$((t + 10))
  done
}
patch_status() {   # $1: seconds to wait for apt's lock (0: if apt is busy, count from the last package list update)
  local up sec rr kr kn uu last fresh=fresh
  apt_update "${1:-900}" > /dev/null 2>&1 || fresh="not refreshed (apt busy)"
  up=$(apt list --upgradable 2> /dev/null | grep -c '\[upgradable' || true)
  local sn
  # held snaps (oracle-cloud-agent: its own updater; the store may even offer an older revision) are not counted
  sn=$(sudo -n snap refresh --list 2> /dev/null | awk -v h=" $(snap list 2> /dev/null | awk '$NF ~ /held/ {printf "%s ", $1}')" \
       'NR > 1 && index(h, " " $1 " ") == 0' | wc -l || true)
  sec=$(apt list --upgradable 2> /dev/null | grep '\[upgradable' | grep -c -- '-security' || true)
  rr=no
  [ -f /var/run/reboot-required ] && rr="yes ($(tr '\n' ' ' < /var/run/reboot-required.pkgs 2> /dev/null | sed 's/ $//'))"
  kr=$(uname -r)
  kn=$(ls -1 /boot/vmlinuz-* 2> /dev/null | sed 's|^/boot/vmlinuz-||' | sort -V | tail -n 1)
  uu="$(systemctl is-active unattended-upgrades 2> /dev/null || true), timer $(systemctl is-active apt-daily-upgrade.timer 2> /dev/null || true)"
  last=$(sudo -n tail -n 1 /var/log/unattended-upgrades/unattended-upgrades.log 2> /dev/null | cut -c1-19 || true)
  printf '%(%Y-%m-%dT%H:%M:%S%z)T PATCH STATUS (package lists %s): %s upgradable (%s security), %s snaps to refresh, reboot required: %s, kernel running %s, newest installed %s, unattended-upgrades %s (last log line %s)\n' \
    -1 "$fresh" "$up" "$sec" "${sn:-?}" "$rr" "$kr" "${kn:-?}" "${uu:-?}" "${last:-none}" | tee -a "$LOGD/patch-status.log"
}

s_cloudinit() { command -v cloud-init > /dev/null && cloud-init status --wait > /dev/null || true; }
s_update() { apt_update 900; }
s_upgrade() { apt_ full-upgrade; }
s_tools() { apt_ install time unattended-upgrades git build-essential python3 xz-utils unzip rsync; }
s_autoremove() { apt_ autoremove --purge; }
# the resident snaps (2026-12-07, the user: patch system and resident packages daily before new work). A held snap
# is left to its own updater: oracle-cloud-agent is held by Oracle's image and updated by its agent-updater service
s_snaps() {
  command -v snap > /dev/null || { echo "no snapd; nothing to refresh"; return 0; }
  echo "pending before: $(sudo snap refresh --list 2>&1 | tr '\n' ';')"
  sudo snap refresh
  echo "pending after: $(sudo snap refresh --list 2>&1 | tr '\n' ';')"
}
s_unattended() {
  sudo tee /etc/apt/apt.conf.d/20auto-upgrades > /dev/null <<'EOF'
APT::Periodic::Update-Package-Lists "1";
APT::Periodic::Unattended-Upgrade "1";
EOF
  sudo tee /etc/apt/apt.conf.d/52gr-unattended > /dev/null <<'EOF'
// cloud/remote_setup.sh: security updates install by themselves, but the instance never reboots by itself (a reboot
// mid-loop costs the loop its current step); `<launcher> status` shows when one is pending and `run` applies it.
Unattended-Upgrade::Automatic-Reboot "false";
EOF
  sudo mkdir -p /etc/needrestart/conf.d
  sudo tee /etc/needrestart/conf.d/gr.conf > /dev/null <<'EOF'
# cloud/remote_setup.sh: never restart the timing loop or the build after an upgrade
$nrconf{override_rc}{qr(^gr-loop\.service$)} = 0;
$nrconf{override_rc}{qr(^gr-setup\.service$)} = 0;
EOF
  sudo systemctl enable --now unattended-upgrades
}

do_patch() {
  [ -x "$GL" ] || die "$GL is missing (the launcher installs it before calling patch)"
  local s
  for s in cloudinit update upgrade tools autoremove unattended snaps; do L "patch-$s" "$SELF" step "$s"; done
  date -u +%s > "$LOGD/last-patch"   # the launcher's daily rule reads this (ensure_patched)
  patch_status
}

# ---- build ----------------------------------------------------------------------------------------------------------
s_verify_stage() {
  [ -f "$ST/MANIFEST.sha256" ] || die "no $ST/MANIFEST.sha256: run the launcher's push first"
  (cd "$ST" && sha256sum --strict -c MANIFEST.sha256)
  cp "$ST/MANIFEST.sha256" "$LOGD/stage-MANIFEST.sha256"
  [ -f "$ST/mac-inputs.sha256" ] && cp "$ST/mac-inputs.sha256" "$LOGD/mac-inputs.sha256"
  echo "transfer verified: $(wc -l < "$ST/MANIFEST.sha256") files match the Mac's SHA-256"
}

s_inputs() {
  if [ -d "$B/visible/mempool_cluster" ] && [ -f "$LOGD/inputs-MANIFEST.sha256" ] && [ "${REUNZIP:-0}" != 1 ]; then
    echo "inputs already installed (REUNZIP=1 to unpack again); checking them"
    sha256sum --strict --quiet -c "$LOGD/inputs-MANIFEST.sha256"
    echo "installed inputs verified ($(wc -l < "$LOGD/inputs-MANIFEST.sha256") files)"
    return
  fi
  rm -rf "$ST/unz"
  mkdir -p "$ST/unz"
  # unzip checks every member's CRC-32 and exits non-zero on a mismatch
  unzip -q "$ST/ISPD2025_benchmarks.zip" 'ISPD2025_benchmarks/visible/mempool_cluster/*' \
    'ISPD2025_benchmarks/blind/mempool_cluster/*' 'ISPD2025_benchmarks/evaluation/*' \
    'ISPD2025_benchmarks/NanGate45/*' -d "$ST/unz"
  if [ -f "$ST/mac-inputs.sha256" ]; then
    (cd "$UNZ" && sha256sum --strict --quiet -c "$ST/mac-inputs.sha256")
    echo "unzipped inputs match the Mac's copies: $(wc -l < "$ST/mac-inputs.sha256") files"
  fi
  mkdir -p "$B/visible" "$B/blind" "$EVAL"
  rm -rf "$B/visible/mempool_cluster" "$B/blind/mempool_cluster" "$B/evaluation" "$B/NanGate45"
  mv "$UNZ/visible/mempool_cluster" "$B/visible/"
  mv "$UNZ/blind/mempool_cluster" "$B/blind/"
  mv "$UNZ/evaluation" "$UNZ/NanGate45" "$B/"
  rm -rf "$EVAL/NanGate45" "$ST/unz"
  ln -s "$B/NanGate45" "$EVAL/NanGate45"   # as on the Mac
  find "$B/visible/mempool_cluster" "$B/blind/mempool_cluster" "$B/evaluation" "$B/NanGate45" -type f -print0 |
    sort -z | xargs -0 sha256sum > "$LOGD/inputs-MANIFEST.sha256"
  echo "installed inputs: $(wc -l < "$LOGD/inputs-MANIFEST.sha256") files, manifest $LOGD/inputs-MANIFEST.sha256"
}

s_inputs24() {   # idea #10's design (cloud/la_threads.sh), when push sent it
  local f
  if ls "$ST"/ispd24/*.cap > /dev/null 2>&1; then
    mkdir -p "$REPO/gr/bench/ispd24"
    # linked, not moved: the stage manifest (checked on every setup) keeps finding them in ~/stage
    for f in "$ST"/ispd24/*; do ln -sfn "$f" "$REPO/gr/bench/ispd24/$(basename "$f")"; done
    grep ' ispd24/' "$ST/MANIFEST.sha256" | sed "s|  ispd24/|  $REPO/gr/bench/ispd24/|" > "$LOGD/inputs24-MANIFEST.sha256"
    sha256sum --strict --quiet -c "$LOGD/inputs24-MANIFEST.sha256"
    echo "installed the 2024 design (the Mac's SHA-256 checked again at its installed path)"
  else
    echo "no 2024 design staged (push with PUSH_LA=0 skips it)"
  fi
}

s_repo() {
  mkdir -p "$HOME/Code"
  [ -d "$REPO/.git" ] || git clone -q "$URL" "$REPO"
  git -C "$REPO" fetch -q origin
  git -C "$REPO" checkout -q "$COMMIT"
  [ "$(git -C "$REPO" rev-parse HEAD)" = "$COMMIT" ] || die "repository is not at $COMMIT"
  [ -z "$(git -C "$REPO" status --porcelain --untracked-files=no)" ] || die "repository has local changes"
  echo "repository at $COMMIT, clean"
}

s_pd39route() {
  cd "$REPO/gr"
  rm -f pd39route   # a fresh file, never copied over (CLAUDE.md)
  g++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -pthread -o pd39route pd39route.cpp
  ./pd39route --selftest | tail -n 3
}

s_evaluator() {
  (cd "$B/evaluation" && rm -f evaluator && g++ -o evaluator evaluator.cpp)   # its makefile's line: assertions on
  rm -f "$EVAL/evaluator"
  cp "$B/evaluation/evaluator" "$EVAL/evaluator"
}

s_fork() {
  if [ -d "$OR/.git" ]; then
    [ "$(git -C "$OR" rev-parse HEAD)" = "$FORK_COMMIT" ] || die "$OR is not at $FORK_COMMIT"
    echo "fork already cloned and patched at $FORK_COMMIT"
    return
  fi
  git clone -q --recursive https://github.com/liangrj2014/OpenROAD_ISPD25.git "$OR"
  cd "$OR"
  git checkout -q "$FORK_COMMIT"
  git submodule update -q --init --recursive
  [ "$(git rev-parse HEAD)" = "$FORK_COMMIT" ] || die "fork is not at $FORK_COMMIT"
  [ -z "$(git status --porcelain --untracked-files=no)" ] || die "fork checkout is not clean"
  if [ "${SKIP_FORK_PATCH:-0}" != 1 ]; then
    git apply "$REPO/openroad/ispd25_fork_bsd3.patch"
  fi
  # OpenSTA is GPL v3: its one-line change is applied here, as openroad/setup.sh does (GNU sed on Linux).
  sed -i 's/try { \$function }/try { $action }/' src/sta/tcl/Exception.i
  grep -q 'try { \$action }' src/sta/tcl/Exception.i || die "the OpenSTA change did not apply"
  # the session copy: two more patches (openroad/README.md); patch(1), since src/sta is a submodule
  rm -rf "$ORI"
  cp -a "$OR" "$ORI"
  (cd "$ORI" && patch -p1 < "$REPO/openroad/grt_replace_segments.bsd3.patch" &&
   patch -p1 < "$ST/sta_power_tns.gpl3.patch")
}

s_deps() {
  cd "$OR"
  sudo ./etc/DependencyInstaller.sh -base
  # the root pass writes etc/openroad_deps_prefixes.txt as root; the -local pass, run as this user, rewrites it with
  # the ~/.local package roots, so give it back (2026-12-07: the -local pass stopped on "Permission denied" there)
  [ ! -e etc/openroad_deps_prefixes.txt ] || sudo chown "$(id -u):$(id -g)" etc/openroad_deps_prefixes.txt
  ./etc/DependencyInstaller.sh -common -local
  [ -s etc/openroad_deps_prefixes.txt ] || die "the dependency installer wrote no etc/openroad_deps_prefixes.txt"
  # fmt: openroad/ispd25_fork_bsd3.patch adds #include <fmt/ranges.h> to src/gpl/src/mbff.cpp (fmt::join moved there in
  # fmt 11, Homebrew's on the Mac). On Ubuntu the installer provides fmt only as spdlog's bundled copy (7.0.3, where
  # ranges.h includes format.h, which has fmt::join), so expose that copy as ~/.local/include/fmt -- the same version
  # spdlog uses, never a second one (2026-12-07: "fatal error: fmt/ranges.h: No such file or directory")
  if [ ! -e "$HOME/.local/include/fmt" ]; then
    [ -f "$HOME/.local/include/spdlog/fmt/bundled/ranges.h" ] || die "no spdlog bundled fmt to expose as fmt/"
    ln -s spdlog/fmt/bundled "$HOME/.local/include/fmt"
  fi
  [ -f "$HOME/.local/include/fmt/ranges.h" ] || die "~/.local/include/fmt/ranges.h is missing"
  echo "fmt for <fmt/...>: $(readlink "$HOME/.local/include/fmt" || echo "$HOME/.local/include/fmt"), $(grep -m1 'define FMT_VERSION' "$HOME/.local/include/fmt/core.h")"
  echo "package roots for CMake: $(cat etc/openroad_deps_prefixes.txt)"
}

build_or() {
  cd "$1"
  # the dependency installer's -local pass puts cmake 3.24 and swig in ~/.local/bin, which a systemd unit's PATH
  # lacks (2026-12-07: Build.sh stopped on "cmake: command not found")
  export PATH="$HOME/.local/bin:$PATH"
  command -v cmake > /dev/null || die "no cmake on PATH, not even in ~/.local/bin (rerun the deps step)"
  echo "cmake: $(command -v cmake) ($(cmake --version | head -n 1))"
  # both trees take the package roots the dependency step wrote in $OR: the session copy ($ORI) was copied before
  # that step, and Build.sh otherwise looks only in its own etc/ (then /etc)
  [ -s "$OR/etc/openroad_deps_prefixes.txt" ] || die "no $OR/etc/openroad_deps_prefixes.txt (run the deps step first)"
  [ -x build/src/openroad ] || ./etc/Build.sh -no-gui -threads="$NPROC" -cmake="-DBUILD_PYTHON=OFF -DENABLE_TESTS=OFF" \
    -deps-prefixes-file="$OR/etc/openroad_deps_prefixes.txt"
  ls -la build/src/openroad
}
s_openroad() { build_or "$OR"; }
s_openroad_inc() { build_or "$ORI"; }

s_runner() {
  # bash reads a script as it runs it: rewriting ~/gr-run.sh under a running loop would corrupt that loop (2026-12-07)
  if systemctl is-active --quiet gr-loop.service 2> /dev/null; then
    echo "gr-loop is running; ~/gr-run.sh left as it is (reinstall it after the loop ends: remote_setup.sh step runner)"
    return 0
  fi
  cat > "$HOME/gr-run.sh" <<'EOF'
#!/bin/bash
# gr-run.sh start SET [timing_loop options] | loop -- the mempool_cluster loop under systemd (gr-loop.service).
# start records the run in ~/runs/current and starts the unit; the unit (also run at every boot, so a loop cut off by
# an interruption resumes) checks the installed inputs against ~/logs/inputs-MANIFEST.sha256, then runs the recorded
# loop through gr-logged (its output, every line time-stamped, appended to ~/runs/SET.log; START / END with wall
# clock, CPU and the unit's memory peak and out-of-memory kills in ~/logs/commands.log and ~/logs/runs.tsv; memory
# sampled every 30 s), adding --resume once its work dir exists.
# When the loop ends, the instance shuts down if AUTO_STOP was 1 (disk kept; the launcher's `start` brings it back).
set -u
R="$HOME/runs"
GL="$HOME/bin/gr-logged"
mkdir -p "$R"
ts() { printf '%(%Y-%m-%dT%H:%M:%S%z)T' -1; }
case "${1:-}" in
  start)
    shift
    SET=$1; shift
    pgrep -f "gr/[t]iming_loop.py" >/dev/null && { echo "a loop is already running"; exit 1; }
    { echo "SET=$SET"; echo "AUTO_STOP=${AUTO_STOP:-1}"; printf 'EXTRA=('; [ $# -eq 0 ] || printf "%q " "$@"; echo ')'; } > "$R/current"
    rm -f "$R/$SET.done" "$R/$SET.failed"
    # 2026-12-07: with no options, bash's printf %q wrote EXTRA=('' ), an empty argument timing_loop.py refuses
    sudo systemctl start gr-loop.service
    echo "$(ts) started the $SET loop (log ~/runs/$SET.log)" ;;
  loop)
    [ -f "$R/current" ] || exit 0
    . "$R/current"
    W="$R/$SET"
    # --resume needs the earlier run's scores, not just its folder; the folder is made here because --out lies in it
    # and timing_loop.py checks --out's folder before it makes WORK_DIR (2026-12-07: "its folder ... does not exist")
    RES=(); [ -f "$W/scores.jsonl" ] && RES=(--resume)
    # `run SET --resume` passes it too; timing_loop.py refuses an option given twice (2026-12-08), so add it only once
    for x in ${EXTRA[@]+"${EXTRA[@]}"}; do [ "$x" = --resume ] && RES=(); done
    mkdir -p "$W"
    # preflight: what the loop needs and cannot get mid-run; each problem is logged, all at once
    P=()
    fr=$(df -BG --output=avail "$R" | tail -n 1 | tr -dc 0-9)
    [ "${fr:-0}" -ge "${MIN_FREE_GB:-40}" ] || P+=("only ${fr:-?} GB free under $R (MIN_FREE_GB=${MIN_FREE_GB:-40}; --lean runs have needed ~8 GB on the Mac, Part 217)")
    [ -x "$HOME/Code/Global Router/gr/pd39route" ] || P+=("no gr/pd39route (rerun setup)")
    [ -x "$HOME/Code/OpenROAD_ISPD25/build/src/openroad" ] || P+=("no OpenROAD_ISPD25 build (rerun setup)")
    if [ ${#P[@]} -gt 0 ]; then
      { echo "$(ts) == preflight: loop not started:"; printf '  %s\n' "${P[@]}"; } >> "$R/$SET.log"
      touch "$R/$SET.failed"; rm -f "$R/current"; exit 1
    fi
    cd "$HOME/Code/Global Router"
    echo "$(ts) == loop start: $SET ${RES[*]:-} ${EXTRA[*]:-}" >> "$R/$SET.log"
    if ! GR_OUT="$R/$SET.log" "$GL" "verify-inputs-$SET" sha256sum --strict --quiet -c "$HOME/logs/inputs-MANIFEST.sha256"; then
      echo "$(ts) == the installed inputs do not match ~/logs/inputs-MANIFEST.sha256; loop not started" >> "$R/$SET.log"
      touch "$R/$SET.failed"; rm -f "$R/current"; exit 1
    fi
    # Part 243: a few minutes' smoke test, on visible ariane, of every OpenROAD measurement the loop makes (the session's
    # LOAD / REPLACE / SCORE / SLACK, the fresh sessions), with the loop's slack bands (the loop's --slack-bands 16, Part 258), before hours of mempool_cluster:
    # a crash or a session/fresh disagreement stops here, not hours in (2026-12-07: the session crashed after 2.5 h on a
    # bug ariane shows in 75 s). ariane is unpacked from the pushed zip (CRC-checked) the first time. SMOKE=0 skips it.
    if [ "${SMOKE:-1}" = 1 ]; then
      SB=gr/bench/ispd25/ISPD2025_benchmarks/visible
      if [ ! -f "$SB/ariane/ariane.net" ]; then
        rm -rf "$HOME/stage/unz-ariane"; mkdir -p "$SB"
        unzip -q "$HOME/stage/ISPD2025_benchmarks.zip" 'ISPD2025_benchmarks/visible/ariane/*' -d "$HOME/stage/unz-ariane" &&
          mv "$HOME/stage/unz-ariane/ISPD2025_benchmarks/visible/ariane" "$SB/" && rm -rf "$HOME/stage/unz-ariane"
      fi
      SM=(); for x in "${EXTRA[@]}"; do [ "$x" = --no-session ] && SM=(--no-session); done
      rm -rf "$R/smoke-$SET"
      if ! GR_OUT="$R/$SET.log" "$GL" "smoke-$SET" python3 gr/session_smoke.py "$SB/ariane" \
          "$R/smoke-$SET" --slack-bands 16 "${SM[@]}"; then
        echo "$(ts) == the OpenROAD smoke test failed (log above; work in ~/runs/smoke-$SET); loop not started" >> "$R/$SET.log"
        touch "$R/$SET.failed"; rm -f "$R/current"; exit 1
      fi
    fi
    GR_OUT="$R/$SET.log" GR_CGROUP=1 GR_SAMPLE=30 \
      GR_DESC="timing_loop.py $SET --slack-bands 16 --lean ${RES[*]:-} ${EXTRA[*]:-}" \
      "$GL" "loop-$SET" python3 gr/timing_loop.py \
      "gr/bench/ispd25/ISPD2025_benchmarks/$SET/mempool_cluster" "$W" \
      --out "$W/mempool_cluster.route" --slack-bands 16 --lean "${RES[@]}" "${EXTRA[@]}"
    rc=$?
    echo "$(ts) == loop end: exit $rc" >> "$R/$SET.log"
    if [ $rc -eq 0 ]; then touch "$R/$SET.done"; else touch "$R/$SET.failed"; fi
    rm -f "$R/current"
    # only a finished loop powers the machine off: a failed one stays up so its log can be read (2026-12-07). The power
    # off is the guest's own; Oracle went on listing the instance as RUNNING after it (see the launcher's stop)
    [ "${AUTO_STOP:-1}" = 1 ] && [ $rc -eq 0 ] && sudo shutdown -h +1 "gr-run: loop ended (exit $rc)" ;;
  *) echo "usage: $0 start SET [options] | loop"; exit 2 ;;
esac
EOF
  chmod +x "$HOME/gr-run.sh"
  sudo tee /etc/systemd/system/gr-loop.service > /dev/null <<EOF
[Unit]
Description=mempool_cluster timing loop (resumes after an interruption)
After=network-online.target
Wants=network-online.target
[Service]
Type=simple
User=ubuntu
ExecStart=$HOME/gr-run.sh loop
# a loop killed outright (the out-of-memory killer, a crash signal) ends the wrapper before it marks the run failed and
# removes ~/runs/current, so the watch waited on it and the next boot would resume it -- into the same kill (Part 243,
# 2026-12-08). A stop at shutdown is a clean SIGTERM (result "success") and keeps current, so an interrupted loop still
# resumes; the wrapper's own failures have removed current already. (\$\$ is systemd's escape for a literal \$.)
ExecStopPost=/bin/bash -c '[ "\$\$SERVICE_RESULT" = success ] || [ ! -f $HOME/runs/current ] || { . $HOME/runs/current; touch "$HOME/runs/\$\$SET.failed"; rm -f $HOME/runs/current; echo "\$\$(date +%%Y-%%m-%%dT%%H:%%M:%%S%%z) == loop killed (\$\$SERVICE_RESULT); marked failed" >> "$HOME/runs/\$\$SET.log"; }'
CPUAccounting=yes
MemoryAccounting=yes
[Install]
WantedBy=multi-user.target
EOF
  sudo systemctl daemon-reload
  sudo systemctl enable gr-loop.service
}

s_shell() {
  # interactive shells: time-stamped history, and every command typed appended to ~/logs/interactive.log
  grep -q '# gr: time-stamped history' "$HOME/.bashrc" 2> /dev/null && return
  cat >> "$HOME/.bashrc" <<'EOF'
# gr: time-stamped history and a log of interactive commands (cloud/remote_setup.sh)
export HISTTIMEFORMAT='%Y-%m-%dT%H:%M:%S%z '
HISTSIZE=100000; HISTFILESIZE=-1; shopt -s histappend
_gr_cmdlog() {
  local c; c=$(HISTTIMEFORMAT= history 1); c=${c#*[0-9]  }
  [ -n "$c" ] && [ "$c" != "${_gr_last:-}" ] && printf '%(%Y-%m-%dT%H:%M:%S%z)T %s\n' -1 "$c" >> ~/logs/interactive.log
  _gr_last=$c; history -a
}
PROMPT_COMMAND="_gr_cmdlog${PROMPT_COMMAND:+; $PROMPT_COMMAND}"
EOF
}

s_provenance() {
  {
    printf '== %(%Y-%m-%dT%H:%M:%S%z)T build of %s\n' -1 "$COMMIT"
    grep PRETTY_NAME /etc/os-release
    uname -a
    echo "cpus $(nproc); $(grep -m1 'model name' /proc/cpuinfo)"
    free -g | head -2
    g++ --version | head -n 1
    python3 --version
    cmake --version 2> /dev/null | head -n 1 || true
    echo "repository $(git -C "$REPO" rev-parse HEAD)"
    echo "fork $(git -C "$OR" rev-parse HEAD); $(git -C "$OR" diff --shortstat)"
    sha256sum "$REPO/gr/pd39route" "$EVAL/evaluator" "$OR/build/src/openroad" "$ORI/build/src/openroad" \
      "$ST/sta_power_tns.gpl3.patch" "$REPO/openroad/ispd25_fork_bsd3.patch" "$REPO/openroad/grt_replace_segments.bsd3.patch"
    echo "inputs manifest $(sha256sum "$LOGD/inputs-MANIFEST.sha256" | cut -c1-64) ($(wc -l < "$LOGD/inputs-MANIFEST.sha256") files)"
  } | tee -a "$LOGD/provenance.txt"
}

s_checks() {
  cd "$REPO"
  python3 gr/timing_loop.py --selftest | tail -n 3
}

do_build() {
  [ $# -eq 2 ] || die "usage: remote_setup.sh build REPO_URL COMMIT"
  export URL=$1 COMMIT=$2
  [ -x "$GL" ] || die "$GL is missing (the launcher installs it before calling build)"
  local s
  for s in verify_stage repo inputs inputs24 pd39route evaluator fork deps openroad openroad_inc runner shell provenance checks; do
    L "setup-$s" "$SELF" step "$s"
  done
  echo
  echo "step times (wall s, cpu s = user + sys of waited-for processes, cgroup cpu s):"
  awk -F'\t' 'NR > 1 && $3 ~ /^setup-/ {printf "  %-20s exit %s  wall %8s  cpu %9.1f  cgroup %9s\n", $3, $4, $5, $6 + $7, $9}' \
    "$LOGD/runs.tsv" | tail -n 14
  printf '%(%Y-%m-%dT%H:%M:%S%z)T SETUP OK\n' -1
}

# sync URL COMMIT: bring the built repository to the Mac's pushed HEAD before a run (2026-12-07: a flow-script fix
# pushed after setup never reached the instance); rebuild pd39route only when its sources changed, and the runner
do_sync() {
  [ $# -eq 2 ] || die "usage: remote_setup.sh sync REPO_URL COMMIT"
  export URL=$1 COMMIT=$2
  local old
  old=$(git -C "$REPO" rev-parse HEAD)
  if [ "$old" = "$COMMIT" ]; then echo "repository already at $COMMIT"; return 0; fi
  L sync-repo "$SELF" step repo
  if [ -n "$(git -C "$REPO" diff --name-only "$old" "$COMMIT" -- gr/pd39route.cpp 'gr/pd39_*.h' 'gr/*.h')" ]; then
    echo "router sources changed since $old; rebuilding pd39route"
    L sync-pd39route "$SELF" step pd39route
  else
    echo "router sources unchanged since $old; pd39route kept"
  fi
  L sync-runner "$SELF" step runner
}

case "${1:-}" in
  patch) do_patch ;;
  sync) shift; do_sync "$@" ;;
  patch-status) patch_status 900 ;;
  patch-status-quick) patch_status 0 ;;
  build) shift; do_build "$@" ;;
  step) "s_$2" ;;
  *) sed -n '2,20p' "$0"; exit 2 ;;
esac
