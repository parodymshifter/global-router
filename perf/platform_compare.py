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


def mac_job(conclusion: str, runner: int, steps: int) -> list[dict[str, Any]]:
    """A finished macOS job's record, shaped like the ones GitHub gave on 2026-12-23."""
    return [{'name': MAC_JOB, 'status': 'completed', 'conclusion': conclusion, 'runner_id': runner, 'steps': [{}] * steps}]


def write_files(folder: str, text: str) -> str:
    """A platform's folder of results, every file holding `text`."""
    os.mkdir(folder)
    for name in FILES:
        with open(os.path.join(folder, name), 'w') as f:
            f.write(text)
    return folder


def check(what: str, ok: bool, got: object) -> int:
    """Prints one test's outcome; 1 when it failed."""
    print(f'ok: {what}' if ok else f'FAILED: {what} -- got {got}')
    return 0 if ok else 1


def test_verdicts(top: str) -> int:
    """Every verdict, on files under `top`; how many were wrong."""
    linux, same, other = (write_files(os.path.join(top, d), text) for d, text in (('a', 'x'), ('b', 'x'), ('c', 'y')))
    none = os.path.join(top, 'none')
    cases = [
        ('no machine', mac_job('cancelled', 0, 0), none, 0, 'No Mac available'),
        ('no machine, recorded as a failure', mac_job('failure', 0, 0), none, 0, 'No Mac available'),
        ('same files', mac_job('success', 7, 6), same, 0, 'identical'),
        ('different files', mac_job('success', 7, 6), other, 1, 'DIFFERENT: short.route'),
        ('files missing', mac_job('success', 7, 6), none, 1, 'missing'),
        ('the macOS job failed', mac_job('failure', 7, 6), none, 1, 'ran and ended as "failure"'),
        ('the macOS job timed out', mac_job('cancelled', 7, 3), none, 1, 'ran and ended as "cancelled"'),
        ('no such job', [], none, 1, '0 jobs'),
    ]
    bad = 0
    for what, jobs, mac, status, words in cases:
        got = judge(jobs, linux, mac)
        bad += check(what, got[0] == status and words in got[1], got)
    return bad


def test_states() -> int:
    """Every state of the macOS job; how many were wrong."""
    bad = 0
    for want, status, runner in (('waiting', 'queued', 0), ('running', 'in_progress', 7), ('completed', 'completed', 0)):
        got = state([{'name': MAC_JOB, 'status': status, 'runner_id': runner}])
        bad += check('state ' + want, got == want, got)
    return bad


def selftest() -> int:
    """The exit status of all the tests."""
    with tempfile.TemporaryDirectory() as top:
        return 1 if test_verdicts(top) + test_states() else 0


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
