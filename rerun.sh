#!/usr/bin/env bash
# CAIN-42 HIERCOMP-2 — Standalone Clean-Room Reproduction Script
# Requires ONLY: gcc (C99) and Python 3 (stdlib only). Zero CAIN infrastructure.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"

echo "=== 1. Verifying pre-registration frozen hashes ==="
sha256sum -c FROZEN.sha256

echo "=== 2. Compiling C99 HIERCOMP-2 engine ==="
gcc -O3 -Wall -Wextra -Werror -o engine/hiercomp2_repro engine/hiercomp2.c -lm

echo "=== 3. Running confirmatory seeds 201..220 (74,880 held-out evals) ==="
mkdir -p repro_out
./engine/hiercomp2_repro \
  --seed-start 201 --seed-end 220 \
  --prac-budget 40000 --test-budget 30000 \
  --summary repro_out/repro_summary.jsonl \
  --tasks repro_out/repro_tasks.jsonl

echo "=== 4. Running independent Python clean-room rescorer ==="
python3 -I -B verifier/clean_rescore.py repro_out/repro_tasks.jsonl repro_out/repro_summary.jsonl

echo "=== 5. Recomputing exact statistics ==="
python3 -I -B experiments/analyze_hiercomp2.py repro_out/repro_summary.jsonl repro_out/repro_tasks.jsonl repro_out/repro_analysis.json

echo "=== 6. Checking bit-exact deterministic match against sealed summary ==="
python3 -I -B -c "
import json
a = [json.loads(l) for l in open('raw/confirmatory_summary.jsonl')]
b = [json.loads(l) for l in open('repro_out/repro_summary.jsonl')]
assert len(a) == len(b)
for i, (ra, rb) in enumerate(zip(a, b)):
    for k in ('dom','seed','arm','n_test','solved','solved_hand','solved_id','solved_ood','vis_hits','overfits','oracle_hits','train_ops','test_ops','total_ops','n_alg_laws','n_inv_pairs','n_macros','n_l1','n_l2','n_l3','meta_pools','meta_pairs'):
        assert ra[k] == rb[k], f'Mismatch at row {i} key {k}: {ra[k]} != {rb[k]}'
print(f'BIT-EXACT DETERMINISTIC REPRODUCTION VERIFIED: {len(a)}/{len(a)} rows identical!')
"
