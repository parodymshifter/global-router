# Cloud GPU runner setup (phase D of GPU_BACKEND_PLAN.md) -- DRAFT

Draft written 2026-11-30 for review. Nothing here is set up, no account is
created, and no money is spent until the user approves it.

## Where this sits

`GPU_BACKEND_PLAN.md` phase D: "Cloud GPU runner + `gpu.yml` -- CUDA
bit-identical to CPU on the cloud GPU; ISPD 2024 benchmark timings
recorded."

**Prerequisite not yet met: phase C.** `gr/gpu/` has the CPU reference and
the Metal backend but no `pattern_cuda.cu`, and `gr/gpu/CMakeLists.txt`
has no `GR_WITH_CUDA` option (checked 2026-11-30). Phase C (CUDA backend +
a compile-only job in an `nvidia/cuda:*-devel` container on a GitHub-hosted
runner, no GPU needed, free for a public repo) comes first. Renting a GPU
before the CUDA code compiles would buy nothing.

## Sizing (measured from the run archive)

Peak memory and wall time of this project's CPU routers on the ISPD 2024
designs, from the `.time` files in `~/Code/GlobalRouterRuns/runs`
(median wall time across all recorded runs, worst-case peak resident set):

| design | runs | median wall | peak memory |
|---|---|---|---|
| mempool_cluster | 78 | 10.7 min | 14.6 GB |
| mempool_group | 30 | 1.2 min | 11.0 GB |
| bsg_chip | 44 | 1.0 min | 8.8 GB |
| nvdla | 43 | 0.4 min | 4.4 GB |
| ariane133_51 / _68 | 16 / 16 | < 0.1 min | 2.2 GB |
| mempool_tile | 53 | 0.6 min | 1.3 GB |

So the VM needs **at least 32 GB of RAM** (14.6 GB peak plus the build
and the OS); the common 16 GB single-L4 shapes (GCP `g2-standard-4`,
AWS `g6.xlarge`) are too small. The benchmark files are 6.8 GB
(`gr/bench/ispd24`). A full ISPD 2024 batch, including the `_rank`
variants, is roughly 30 min of CPU-router time; the GPU stage should only
shorten it.

GPU: an **NVIDIA L4** (24 GB) is enough for bit-identity tests and
pattern-stage timings at this scale. Contest-style runtime comparisons
(phase E) should use whatever GPU the contest's published machine had --
check that before phase E rather than assuming.

## Recommended setup

**Provider: Google Cloud, `g2-standard-8` (8 vCPU, 32 GB, 1x L4),
on-demand, us-central1.** Why: per-second billing, a scriptable CLI
(`gcloud`), images with the NVIDIA driver and CUDA preinstalled (the Deep
Learning VM images: `gcloud compute images list --project
deeplearning-platform-release`, pick the current CUDA family), and a
built-in kill switch (`--max-run-duration`). On-demand rather than spot:
a spot VM can be reclaimed mid-run, which would spoil timing records.

Cheaper alternative: a RunPod L4 pod (~$0.49/hr, but confirm the pod's RAM
is >= 32 GB). Pods are containers, so the runner installs the same way, but
start/stop goes through RunPod's API instead of `gcloud`.

### Flow (one script on the Mac, e.g. `gr/gpu_run.sh`)

1. `gh api -X POST repos/parodymshifter/global-router/actions/runners/registration-token`
   -> a short-lived (1 h) runner registration token.
2. `gcloud compute instances create gr-gpu-$(date +%s) --machine-type
   g2-standard-8 --accelerator type=nvidia-l4,count=1 --image-family <CUDA
   DLVM family> --image-project deeplearning-platform-release
   --boot-disk-size 100GB --max-run-duration 3h
   --instance-termination-action DELETE --metadata-from-file
   startup-script=<runner setup>` -- the startup script downloads the
   GitHub Actions runner, registers it with `--ephemeral --labels
   self-hosted,linux,gpu`, copies the benchmarks from a Cloud Storage
   bucket, and starts it.
3. `gh workflow run gpu.yml`, then `gh run watch` and `gh run download`
   (results go into `~/Code/GlobalRouterRuns/` like every other run).
4. `gcloud compute instances delete` in a `trap` so the VM goes away even
   if the script fails. `--max-run-duration 3h` deletes it anyway if the
   Mac goes to sleep or the script dies.

### `gpu.yml` (draft; add to `.github/workflows/` only after phase C)

```yaml
name: gpu
on:
  workflow_dispatch:        # manual only: never on push or pull request
permissions:
  contents: read
jobs:
  cuda:
    runs-on: [self-hosted, linux, gpu]
    timeout-minutes: 150
    steps:
      - uses: actions/checkout@v4
      - name: Build CPU + CUDA
        run: |
          cmake -S gr/gpu -B build -G Ninja -DGR_WITH_CUDA=ON -DCMAKE_BUILD_TYPE=Release
          cmake --build build
      - name: Bit-identity self-tests (CUDA vs CPU)
        run: GR_GPU=cuda build/pattern_selftest
      - name: ISPD 2024 batch
        run: gr/run_batch.sh <gpu jobs file> results/
      - uses: actions/upload-artifact@v4
        with: { name: gpu-results, path: results/ }
```

### Security (the repo is public)

GitHub advises against self-hosted runners on public repositories,
because a workflow triggered from a fork could run code on the machine.
Mitigations, all required:

- `gpu.yml` triggers on `workflow_dispatch` only (only people with write
  access can start it); no other workflow names the `gpu` label.
- The runner is `--ephemeral` (takes one job, then unregisters), and the
  VM is deleted after every run, so nothing persists between jobs.
- No secrets on the VM beyond the one-hour registration token. The
  benchmark bucket is read-only to the VM's service account.
- Repository setting: "Require approval for all outside collaborators"
  for workflow runs.

**Simpler alternative (worth considering):** skip the GitHub runner and
have `gr/gpu_run.sh` copy the tree over SSH (`gcloud compute ssh`/`scp`),
build and run there, and copy results back. Same cost, fewer moving
parts, and no self-hosted runner attached to a public repo. The loss is
that logs live in the run archive instead of the Actions tab.

## Cost estimates

Prices are third-party snapshots from 2026 (sources below), not official
quotes; check the provider's pricing page before committing.

| item | rate |
|---|---|
| GCP `g2-standard-8` (1x L4, 32 GB), on-demand, us-central1 | ~$0.85/hr |
| GCP `g2-standard-8`, spot (can be reclaimed) | ~$0.71/hr |
| AWS `g6.2xlarge` (1x L4, 32 GB), on-demand, us-east-1 | ~$0.98/hr |
| RunPod L4 (check RAM) | ~$0.49/hr |
| H100 (only if phase E needs it), RunPod / Lambda | ~$2.90-4.30/hr |
| 100 GB boot disk, while the VM exists | ~$0.01/hr |
| Cloud Storage for the 6.8 GB of benchmarks | ~$0.15/month |
| GitHub Actions minutes | $0 (public repo) |

Per run (boot + runner registration ~5 min, CUDA build ~5 min, self-tests
~5 min, ISPD 2024 batch ~30 min, slack ~15 min = ~1 hr):
**~$0.85 per full run on GCP, ~$0.50 on RunPod.** A self-tests-only run
(~20 min) is ~$0.30.

| usage | GPU-hours/month | GCP on-demand | RunPod L4 |
|---|---|---|---|
| Phase D bring-up (a few days of debugging) | ~15 | ~$13 | ~$7 |
| Steady state, ~10 full runs/month | ~10 | ~$9 | ~$5 |
| Phase E tuning, heavy | ~60 | ~$51 | ~$29 |

The worst realistic surprise is a VM left running: $0.85/hr is ~$20/day.
`--max-run-duration 3h` plus a $25/month budget alert in the GCP console
caps that.

## What the user needs to do (decisions and accounts)

1. Choose GCP (recommended) or RunPod, and create the account with
   billing; set the budget alert.
2. Choose GitHub runner (`gpu.yml`, as the plan says) or the SSH
   alternative.
3. Approve phase C first (the CUDA backend and its compile-only CI job).

## Sources (prices, retrieved 2026-11-30)

- GCP g2-standard-8: https://calculator.holori.com/gcp/vm/g2-standard-8/us-central1
- AWS g6.2xlarge: https://calculator.holori.com/aws/ec2/g6.2xlarge/us-east-1
- GCP g2-standard-4 / AWS g6.xlarge: https://fastgpu.co/blog/gcp-gpu-pricing-2026, https://www.doit.com/compute/compute/aws/us-east-1/g6.xlarge
- RunPod L4 / L40S: https://northflank.com/blog/cheapest-cloud-gpu-providers, https://www.hostinger.com/my/tutorials/cloud-gpu-pricing/
- H100 ranges: https://www.hostinger.com/my/tutorials/cloud-gpu-pricing/, https://neurohive.io/en/guides/cloud-gpu-pricing/
