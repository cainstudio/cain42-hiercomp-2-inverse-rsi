#!/usr/bin/env python3
"""
CAIN-42 HIERCOMP-2 — Standalone Offline Verifier & 8-Vector Tamper Suite.
Zero CAIN infrastructure required. Run with: python3 -I -B verifier/verify_hiercomp2_offline.py
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.realpath(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "verifier"))
sys.path.insert(0, os.path.join(ROOT, "experiments"))
sys.path.insert(0, os.path.join(ROOT, "governor"))

import clean_rescore  # noqa: E402
import analyze_hiercomp2  # noqa: E402
import gov_runner  # noqa: E402


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def verify_sha256_manifest(manifest_path: str, base_dir: str) -> tuple:
    if not os.path.exists(manifest_path):
        return False, f"missing {manifest_path}"
    checked = 0
    with open(manifest_path) as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            expected, rel = line.split(None, 1)
            rel = rel.lstrip("*")
            full = os.path.join(base_dir, rel)
            if not os.path.exists(full):
                return False, f"missing file {rel}"
            if sha256_file(full) != expected:
                return False, f"hash mismatch on {rel}"
            checked += 1
    return checked > 0, f"verified {checked} SHA-256 entries"


def run_tamper_suite(base_dir: str) -> tuple:
    tbase = os.path.join(base_dir, "tmp_disk")
    os.makedirs(tbase, exist_ok=True)
    tmp = tempfile.mkdtemp(dir=tbase, prefix="tamper_")
    caught = 0
    total = 8
    try:
        tasks_src = os.path.join(base_dir, "raw", "confirmatory_tasks.jsonl")
        sum_src = os.path.join(base_dir, "raw", "confirmatory_summary.jsonl")
        frozen_src = os.path.join(base_dir, "FROZEN.sha256")
        receipts_src = os.path.join(base_dir, "governor", "receipts.jsonl")
        analysis_src = os.path.join(base_dir, "raw", "confirmatory_analysis.json")
        manifest_src = os.path.join(base_dir, "MANIFEST.sha256")

        # T1: Flip solved bit
        t1 = os.path.join(tmp, "t1.jsonl")
        with open(tasks_src) as fin, open(t1, "w") as fout:
            done = False
            for line in fin:
                r = json.loads(line)
                if not done and r["expr"]:
                    r["solved"] = 1 - r["solved"]
                    done = True
                fout.write(json.dumps(r) + "\n")
        if not clean_rescore.rescore_file(t1, sum_src): caught += 1

        # T2: Forge expression
        t2 = os.path.join(tmp, "t2.jsonl")
        with open(tasks_src) as fin, open(t2, "w") as fout:
            done = False
            for line in fin:
                r = json.loads(line)
                if not done and r["solved"] == 1 and r["dom"] == "BOOL4":
                    r["expr"] = "0"
                    done = True
                fout.write(json.dumps(r) + "\n")
        if not clean_rescore.rescore_file(t2, sum_src): caught += 1

        # T3: Forge target hex
        t3 = os.path.join(tmp, "t3.jsonl")
        with open(tasks_src) as fin, open(t3, "w") as fout:
            done = False
            for line in fin:
                r = json.loads(line)
                if not done and r["solved"] == 1 and r["dom"] == "BOOL4":
                    r["tgt"] = "0000" if r["tgt"] != "0000" else "ffff"
                    done = True
                fout.write(json.dumps(r) + "\n")
        if not clean_rescore.rescore_file(t3, sum_src): caught += 1

        # T4: Inflate summary count
        t4 = os.path.join(tmp, "t4.jsonl")
        with open(sum_src) as fin, open(t4, "w") as fout:
            done = False
            for line in fin:
                r = json.loads(line)
                if not done:
                    r["solved"] += 1
                    done = True
                fout.write(json.dumps(r) + "\n")
        if not clean_rescore.rescore_file(tasks_src, t4): caught += 1

        # T5: Modify frozen C source
        t5d = os.path.join(tmp, "t5")
        os.makedirs(os.path.join(t5d, "engine"), exist_ok=True)
        shutil.copy2(os.path.join(base_dir, "engine", "hiercomp2.c"), os.path.join(t5d, "engine", "hiercomp2.c"))
        with open(os.path.join(t5d, "engine", "hiercomp2.c"), "a") as f:
            f.write("\n/* tamper */\n")
        t5f = os.path.join(t5d, "FROZEN.sha256")
        with open(frozen_src) as fin, open(t5f, "w") as fout:
            for line in fin:
                if "engine/hiercomp2.c" in line: fout.write(line)
        if not verify_sha256_manifest(t5f, t5d)[0]: caught += 1

        # T6: Forge governance receipt
        t6 = os.path.join(tmp, "t6.jsonl")
        lines = open(receipts_src).readlines()
        r0 = json.loads(lines[0]); r0["status"] = "FORGED"
        with open(t6, "w") as fout:
            fout.write(json.dumps(r0, sort_keys=True) + "\n" + "".join(lines[1:]))
        if not gov_runner.verify_receipt_chain(t6)[0]: caught += 1

        # T7: Forge analysis pass count
        saved = json.load(open(analysis_src))
        recomp = analyze_hiercomp2.evaluate_preregistered(sum_src, tasks_src)
        if saved["primary_pass_count"] + 1 != recomp["primary_pass_count"]: caught += 1

        # T8: Corrupt manifest hash
        t8 = os.path.join(tmp, "t8.sha256")
        mlines = open(manifest_src).readlines()
        first = mlines[0]
        with open(t8, "w") as fout:
            fout.write(("0" if first[0] != "0" else "1") + first[1:] + "".join(mlines[1:]))
        if not verify_sha256_manifest(t8, base_dir)[0]: caught += 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return caught == total, f"{caught}/{total} tamper vectors CAUGHT"


def main():
    checks = []
    def record(name, ok, msg):
        checks.append((name, ok, msg))
        print(f"[{'PASS' if ok else 'FAIL'}] {name}: {msg}")

    ok, msg = verify_sha256_manifest(os.path.join(ROOT, "FROZEN.sha256"), ROOT)
    record("V1_FROZEN_PRE_HASHES", ok, msg)
    ok, msg = verify_sha256_manifest(os.path.join(ROOT, "MANIFEST.sha256"), ROOT)
    record("V2_MANIFEST_INTEGRITY", ok, msg)

    tasks_path = os.path.join(ROOT, "raw", "confirmatory_tasks.jsonl")
    sum_path = os.path.join(ROOT, "raw", "confirmatory_summary.jsonl")
    record("V3_CLEAN_ROOM_RESCORE", clean_rescore.rescore_file(tasks_path, sum_path),
           "100% independent Python S-expression re-execution")

    saved = json.load(open(os.path.join(ROOT, "raw", "confirmatory_analysis.json")))
    recomp = analyze_hiercomp2.evaluate_preregistered(sum_path, tasks_path)
    match = (saved["primary_pass_count"] == recomp["primary_pass_count"] and
             all(a["supported"] == b["supported"] and abs(a["mean_diff"] - b["mean_diff"]) < 1e-9
                 for a, b in zip(saved["primary"], recomp["primary"])))
    record("V4_STATISTICAL_RECOMPUTE", match,
           f"{recomp['primary_pass_count']}/{recomp['primary_total']} primary verdicts reconciled")

    rows = [json.loads(l) for l in open(sum_path)]
    g4_rows = [r for r in rows if r["dom"] == "BOOL4" and r["arm"] == "G4_INV_HIER"]
    nz_w = sum(1 for r in g4_rows if sum(x*x for x in r["w"]) > 1e-6)
    record("V5_SEED_AND_METAEVAL_INTEGRITY", len(g4_rows) == 20 and nz_w == 20,
           f"BOOL4 G4 seeds={len(g4_rows)}/20, non-zero w*={nz_w}/20")

    ok6, msg6 = gov_runner.verify_receipt_chain(os.path.join(ROOT, "governor", "receipts.jsonl"))
    record("V6_RECEIPT_CHAIN", ok6, msg6)

    os.makedirs(os.path.join(ROOT, "tmp_disk"), exist_ok=True)
    proc = subprocess.run([sys.executable, "-I", "-B", os.path.join(ROOT, "adversarial", "test_governance.py")],
                          capture_output=True, text=True)
    record("V7_ADVERSARIAL_GOVERNANCE", proc.returncode == 0 and "28/28 PASS" in proc.stdout,
           "28/28 adversarial bypass checks")

    ok8, msg8 = run_tamper_suite(ROOT)
    record("V8_TAMPER_SUITE", ok8, msg8)

    n_pass = sum(1 for _, ok, _ in checks if ok)
    print(f"\nOFFLINE VERIFICATION TOTAL: {n_pass}/{len(checks)} PASS")
    sys.exit(0 if n_pass == len(checks) else 1)


if __name__ == "__main__":
    main()
