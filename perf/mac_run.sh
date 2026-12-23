#!/bin/bash
# mac_run.sh SHA GROUP TAG ROUTER -- starts mac-routes.yml on commit SHA, waits for it, and leaves its jobs in jobs.json and its files in
# portable-macos-latest/. When no machine has taken the job after MAC_WAIT seconds (780; GitHub gives up after 900) it stops that run:
# perf/platform_compare.py then reads "no Mac available" from jobs.json. GROUP: a later run of the same group replaces this one.
# (HISTORY_COST_SWEEP.md Part 293.)
set -u
sha=$1 group=$2 tag=$3 router=$4
wait_s=${MAC_WAIT:-780} poll=${MAC_POLL:-20}

gh workflow run mac-routes.yml --ref main -f sha="$sha" -f group="$group" -f tag="$tag" -f router="$router" || exit 1
id=""
for _ in $(seq 1 30); do # the new run takes a few seconds to appear in the list
  id=$(gh run list --workflow mac-routes.yml --limit 20 --json databaseId,displayTitle \
    --jq ".[] | select(.displayTitle == \"macOS routes $tag\") | .databaseId" | head -1)
  [ -n "$id" ] && break
  sleep "$poll"
done
if [ -z "$id" ]; then
  echo "the macOS run $tag never appeared"
  exit 1
fi
echo "macOS run: $GITHUB_SERVER_URL/$GITHUB_REPOSITORY/actions/runs/$id"

began=$SECONDS stopped=0
while [ $((SECONDS - began)) -lt 3000 ]; do
  if gh api "repos/$GITHUB_REPOSITORY/actions/runs/$id/jobs?per_page=100" > jobs.new; then # a failed read is tried again
    mv jobs.new jobs.json
    state=$(python3 perf/platform_compare.py --state jobs.json)
    if [ "$state" = completed ]; then
      break
    fi
    if [ "$state" = waiting ] && [ $stopped = 0 ] && [ $((SECONDS - began)) -ge "$wait_s" ]; then
      echo "no machine after $wait_s s: stopping the macOS run"
      gh run cancel "$id" && stopped=1
    fi
  fi
  sleep "$poll"
done
gh run download "$id" -n portable-macos-latest -D portable-macos-latest || echo "no files from the macOS run"
