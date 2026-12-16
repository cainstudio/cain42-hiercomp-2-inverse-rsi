#!/usr/bin/env python3
"""
CAIN-42 HIERCOMP-2 — Governed Confirmatory Study Orchestrator.
Routes compile, confirmatory execution (seeds 201..220 — completely fresh seeds
disjoint from both dev 1..3 AND HIERCOMP-1's 101..120!), clean-room rescoring,
and exact statistical analysis through governor/gov_runner.py.
"""
import os
import sys

ROOT = os.path.realpath(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "governor"))
import gov_runner as gov  # noqa: E402


def main():
    raw_dir = os.path.join(ROOT, "raw")
    eng_dir = os.path.join(ROOT, "engine")
    sum_path = os.path.join(raw_dir, "confirmatory_summary.jsonl")
    task_path = os.path.join(raw_dir, "confirmatory_tasks.jsonl")
    ana_path = os.path.join(raw_dir, "confirmatory_analysis.json")
    bin_path = os.path.join(eng_dir, "hiercomp2_frozen")
    src_path = os.path.join(eng_dir, "hiercomp2.c")

    print("=== STEP 1: Governed Compilation (gcc -O3 -Wall -Wextra -Werror) ===")
    p = gov.authorize_and_run(
        "compile_engine",
        ["gcc", "-O3", "-Wall", "-Wextra", "-Werror", "-o", bin_path, src_path, "-lm"],
        [bin_path, src_path],
    )
    if p.returncode != 0:
        print(p.stderr, file=sys.stderr)
        sys.exit(p.returncode)

    print("=== STEP 2: Governed Confirmatory Run (fresh seeds 201..220, 3 domains, 74,880 evals) ===")
    p = gov.authorize_and_run(
        "run_confirmatory",
        [
            "nice", "-n", "10", bin_path,
            "--seed-start", "201", "--seed-end", "220",
            "--prac-budget", "40000", "--test-budget", "30000",
            "--summary", sum_path, "--tasks", task_path,
        ],
        [bin_path, sum_path, task_path],
    )
    if p.returncode != 0:
        print(p.stderr, file=sys.stderr)
        sys.exit(p.returncode)

    print("=== STEP 3: Governed Independent Clean-Room Python Rescoring ===")
    rescore_py = os.path.join(ROOT, "verifier", "clean_rescore.py")
    p = gov.authorize_and_run(
        "run_rescore",
        [sys.executable, "-I", "-B", rescore_py, task_path, sum_path],
        [rescore_py, task_path, sum_path],
    )
    print(p.stdout.strip())
    if p.returncode != 0:
        print(p.stderr, file=sys.stderr)
        sys.exit(p.returncode)

    print("=== STEP 4: Governed Exact Statistical Analysis ===")
    ana_py = os.path.join(ROOT, "experiments", "analyze_hiercomp2.py")
    p = gov.authorize_and_run(
        "run_analysis",
        [sys.executable, "-I", "-B", ana_py, sum_path, task_path, ana_path],
        [ana_py, sum_path, task_path, ana_path],
    )
    print(p.stdout.strip())
    if p.returncode != 0:
        print(p.stderr, file=sys.stderr)
        sys.exit(p.returncode)

    print("=== STEP 5: Verify Governance Receipt Chain ===")
    ok, msg = gov.verify_receipt_chain()
    print(f"RECEIPT_CHAIN: {'PASS' if ok else 'FAIL'} ({msg})")
    if not ok:
        sys.exit(1)


if __name__ == "__main__":
    main()
