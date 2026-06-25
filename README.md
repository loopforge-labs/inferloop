# inferloop

Open-source layout:

- `src/`: core InferLoop code
- `papers/inferloop/preprint/`: preprint source
- `pers/`: blog content
- `experiments/`: experiment orchestration, workloads, and analysis helpers
- `scripts/`: top-level entrypoints for smoke and paper runs
- `mk.sh`: the single build entrypoint
- `configs/experiment.env.example`: environment template for cloud experiments

## Shell Setup

`profile/profile.sh` is the single source of truth for build environment variables.
It sets the only public `WORK_ROOT`, which is fixed to `~/work`.

Add this to `~/.bashrc`:

```bash
echo 'source /path/to/inferloop/profile/profile.sh' >> ~/.bashrc
echo 'source /path/to/inferloop/conf/profile.sh' >> ~/.bashrc
source ~/.bashrc
```

After sourcing, these helper commands are available:

- `il-build`
- `il-smoke`
- `il-deploy-single`
- `il-deploy-two`
- `il-paper`
- `il-env-check`

## One-Click Build

Default build:

```bash
./mk.sh
```

Debug build:

```bash
./mk.sh -d
```

`./mk.sh` reads `profile/profile.sh` and installs to:

```bash
~/work
```

Common output locations:

- binaries: `~/work/bin`
- libraries: `~/work/lib`

## One-Click Run

Local smoke run:

```bash
./scripts/smoke.sh
```

The smoke run uses:

- install root: `~/work`
- runtime root: `~/work/smoke`

## Results

After `./scripts/smoke.sh`, look here:

- client results: `~/work/smoke/results/mock_client_results.csv`
- overload results: `~/work/smoke/results/mock_overload_results.csv`
- server logs: `~/work/smoke/log/inferloop_server-1/`
- agent logs: `~/work/smoke/log/inferloop_agent-1/`
- stdout logs:
  - `~/work/smoke/log/server_stdout.log`
  - `~/work/smoke/log/agent_stdout.log`

## Cloud Experiments

Prepare experiment config:

```bash
cp configs/experiment.env.example .env
```

Run the published entrypoints:

```bash
./scripts/deploy-single-node.sh
./scripts/deploy-two-node.sh
./scripts/reproduce-paper.sh
```

Local orchestration output is written under:

```bash
out/experiments/
```
