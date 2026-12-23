"""Says whether the router gives the same results on Linux and macOS, for the "Same routes on every platform" jobs.

    python3 perf/platform_compare.py --jobs jobs.json --linux DIR --mac DIR [--summary FILE]
    python3 perf/platform_compare.py --state jobs.json      (waiting: no machine yet; running; or completed)
    python3 perf/platform_compare.py --selftest

jobs.json is GitHub's list of the macOS run's jobs (GET /repos/OWNER/REPO/actions/runs/ID/jobs). GitHub sometimes has no macOS machine to
give: the job then ends without ever starting, which says nothing about the router (HISTORY_COST_SWEEP.md Part 293). That is
reported as a warning, "no Mac available", and passes; a macOS job that did start and failed, a missing file and a difference fail.
"""
import argparse
import json
import os
import sys
import tempfile
from typing import Any

FILES = ('selftest.txt', 'short.route', 'full.route')
MAC_JOB = 'macOS routes'  # mac-routes.yml's job
Verdict = tuple[int, str]  # the exit status, and what to say


def never_started(job: dict[str, Any]) -> bool:
    """Whether the job ended without a machine: GitHub then records no runner and no steps."""
    return job['status'] == 'completed' and not job.get('runner_id') and not job.get('steps')


def state(jobs: list[dict[str, Any]]) -> str:
    """How far the macOS job is: waiting (no machine yet), running or completed."""
    macs = [j for j in jobs if j['name'] == MAC_JOB]
    if macs and macs[0]['status'] == 'completed':
        return 'completed'
    return 'running' if macs and macs[0].get('runner_id') else 'waiting'


def compare(linux: str, mac: str) -> Verdict:
    """Compares the two platforms' files byte by byte."""
    bad = []
    for name in FILES:
        paths = [os.path.join(folder, name) for folder in (linux, mac)]
        missing = [p for p in paths if not os.path.isfile(p)]
        if missing:
            bad.append('missing: ' + ', '.join(missing))
            continue
        a, b = (open(p, 'rb').read() for p in paths)
        if a != b:
            bad.append('DIFFERENT: ' + name)
    if bad:
        return 1, 'Linux and macOS differ -- ' + '; '.join(bad)
    return 0, 'Linux and macOS: identical self-test output and synthetic-design routes.'


def judge(jobs: list[dict[str, Any]], linux: str, mac: str) -> Verdict:
    """The verdict on a run from its jobs and the two platforms' files."""
    macs = [j for j in jobs if j['name'] == MAC_JOB]
    if len(macs) != 1:
        return 1, f'the run has {len(macs)} jobs named "{MAC_JOB}", not 1'
    if never_started(macs[0]):
        return 0, 'No Mac available: GitHub had no macOS machine for this run, so Linux and macOS were NOT compared.'
    if macs[0]['conclusion'] != 'success':
        return 1, f'the macOS job ran and ended as "{macs[0]["conclusion"]}" -- see its log'
    return compare(linux, mac)


def selftest() -> int:
    """Every verdict, on job records shaped like the ones GitHub gave on 2026-12-23."""
    def job(conclusion: str, runner: int, steps: int) -> list[dict[str, Any]]:
        return [{'name': MAC_JOB, 'status': 'completed', 'conclusion': conclusion, 'runner_id': runner, 'steps': [{}] * steps}]

    with tempfile.TemporaryDirectory() as top:
        for folder, text in (('a', 'x'), ('b', 'x'), ('c', 'y')):
            os.mkdir(os.path.join(top, folder))
            for name in FILES:
                with open(os.path.join(top, folder, name), 'w') as f:
                    f.write(text)
        a, b, c, none = (os.path.join(top, d) for d in ('a', 'b', 'c', 'none'))
        cases = [
            ('no machine', job('cancelled', 0, 0), none, 0, 'No Mac available'),
            ('no machine, recorded as a failure', job('failure', 0, 0), none, 0, 'No Mac available'),
            ('same files', job('success', 7, 6), b, 0, 'identical'),
            ('different files', job('success', 7, 6), c, 1, 'DIFFERENT: short.route'),
            ('files missing', job('success', 7, 6), none, 1, 'missing'),
            ('the macOS job failed', job('failure', 7, 6), none, 1, 'ran and ended as "failure"'),
            ('the macOS job timed out', job('cancelled', 7, 3), none, 1, 'ran and ended as "cancelled"'),
            ('no such job', [], none, 1, '0 jobs'),
        ]
        bad = 0
        for what, jobs, mac, status, words in cases:
            got = judge(jobs, a, mac)
            ok = got[0] == status and words in got[1]
            bad += not ok
            print(('ok: ' if ok else 'FAILED: ') + what + ('' if ok else f' -- got {got}'))
    for want, status, runner in (('waiting', 'queued', 0), ('running', 'in_progress', 7), ('completed', 'completed', 0)):
        got_state = state([{'name': MAC_JOB, 'status': status, 'runner_id': runner}])
        bad += got_state != want
        print(('ok: ' if got_state == want else 'FAILED: ') + 'state ' + want)
    return 1 if bad else 0


def main() -> int:
    """Reads the command line, prints the verdict and adds it to the run's summary."""
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--selftest', action='store_true')
    for name in ('--jobs', '--linux', '--mac', '--summary', '--state'):
        parser.add_argument(name)
    args = parser.parse_args()
    if args.selftest:
        return selftest()
    if args.state:
        with open(args.state) as f:
            print(state(json.load(f)['jobs']))
        return 0
    if not (args.jobs and args.linux and args.mac):
        parser.error('--jobs, --linux and --mac are all needed')
    with open(args.jobs) as f:
        jobs = json.load(f)['jobs']
    status, words = judge(jobs, args.linux, args.mac)
    kind = 'error' if status else 'warning' if 'NOT compared' in words else 'notice'
    print(f'::{kind} title=Same routes on every platform::{words}')
    if args.summary:
        with open(args.summary, 'a') as f:
            f.write(f'### Same routes on every platform\n{words}\n')
    return status


if __name__ == '__main__':
    sys.exit(main())
