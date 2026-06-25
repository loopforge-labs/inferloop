InferLoop Experiment Layout
===========================

Experiment code and entrypoints are published at the repository root:

- experiments/
- mk.sh
- scripts/smoke.sh
- scripts/deploy-single-node.sh
- scripts/deploy-two-node.sh
- scripts/reproduce-paper.sh
- configs/experiment.env.example

Recommended workflow
--------------------

1. Copy the environment template

  cp configs/experiment.env.example .env

2. Build the local smoke target

  bash mk.sh

3. Run the local smoke test

  bash scripts/smoke.sh

4. Run cloud experiments

  bash scripts/deploy-single-node.sh
  bash scripts/deploy-two-node.sh
  bash scripts/reproduce-paper.sh
