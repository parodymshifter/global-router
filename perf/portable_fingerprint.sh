#!/bin/bash
# portable_fingerprint.sh ROUTER -- builds the router and writes what must be the same on every platform into fp/: its self-test's
# output and two routes of the synthetic design. Run on Linux by quality-checks.yml and on macOS by mac-routes.yml, from the top of
# the repository (HISTORY_COST_SWEEP.md Parts 123 and 293).
set -e
router=$1
mkdir -p fp
c++ --version | head -1
# The router's own build line (its header): no contraction.
c++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -pthread -o fp/router "gr/$router.cpp"
set +e
fp/router --selftest > fp/selftest.txt 2>&1
echo "self-test exited $?"
set -e
tail -1 fp/selftest.txt
python3 perf/gen_synth.py > fp/synth.gr
python3 gr/settings_env.py run @gr/standard.env VROUTE_FAST_ROUNDS=4 VROUTE_SLOW_ROUNDS=4 -- \
  fp/router fp/synth.gr fp/short.route > /dev/null 2> fp/short.err
python3 gr/settings_env.py run @gr/standard.env -- fp/router fp/synth.gr fp/full.route > /dev/null 2> fp/full.err
rm -f fp/router fp/synth.gr
