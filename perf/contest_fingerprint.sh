#!/bin/bash
# contest_fingerprint.sh FOLDER -- builds pd39route, routes the three ISPD 2008 designs whose .gr.gz files are in FOLDER with the
# standard settings, and writes the routes' SHA-256 into fp/routes.sha256 and the router's traces beside it. Run from the top of the
# repository, on Linux by contest-routes.yml and by hand on the Mac (HISTORY_COST_SWEEP.md Part 320).
set -e
designs=$1
work=$(mktemp -d)
mkdir -p fp
c++ --version | head -1
uname -sm
c++ -std=c++17 -O2 -Wall -Wextra -ffp-contract=off -pthread -o "$work/pd39route" gr/pd39route.cpp
(cd "$designs" && echo "f6b01a2f28385d47c2cde90e19ad5329d96d80bdd0ddc35c97bd06d40356a2c9  adaptec1.capo70.3d.35.50.90.gr.gz
34bbe330a3f777f1047dadb1a5b7612bfae92b9ba160e7e3937ba9dd5fe2cd62  newblue1.ntup50.3d.30.50.90.gr.gz
de5be9c1aa2bec89af1715eb1fe7d72e88765d85aee1d252c740cb037c8fa9fd  bigblue1.capo60.3d.50.10.100.gr.gz" | shasum -a 256 -c)
: > fp/routes.sha256
for f in adaptec1.capo70.3d.35.50.90 newblue1.ntup50.3d.30.50.90 bigblue1.capo60.3d.50.10.100; do
  name=${f%%.*}
  gunzip -c "$designs/$f.gr.gz" > "$work/$name.gr"
  python3 gr/settings_env.py run @gr/standard.env @gr/fast08.env @gr/speed08.env -- \
    "$work/pd39route" "$work/$name.gr" "$work/$name.route" > "fp/$name.out" 2> "fp/$name.err"
  (cd "$work" && shasum -a 256 "$name.route") | tee -a fp/routes.sha256
done
