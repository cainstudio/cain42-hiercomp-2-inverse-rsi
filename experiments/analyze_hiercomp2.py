#!/usr/bin/env python3
"""
CAIN-42 HIERCOMP-2 — Exact Statistical Analysis & Preregistered Hypothesis Evaluator.
Pure Python 3 stdlib. Exact integer binomial sign tests (math.comb), family-level
exact sign tests, 10,000-draw family-clustered bootstrap 95% CIs, Holm-Bonferroni
correction, and strict full-ledger ops & CPU ratios.
"""
import json
import math
import random
import sys
from collections import defaultdict


def exact_sign_p_greater(wins: int, losses: int) -> float:
    n = wins + losses
    if n == 0:
        return 1.0
    return sum(math.comb(n, k) for k in range(wins, n + 1)) / (1 << n)


def bootstrap_ci(vals, n_boot: int = 10000, seed: int = 20261216):
    if not vals:
        return (0.0, 0.0)
    rng = random.Random(seed)
    n = len(vals)
    means = [sum(vals[rng.randrange(n)] for _ in range(n)) / n for _ in range(n_boot)]
    means.sort()
    return (means[int(0.025 * n_boot)], means[int(0.975 * n_boot)])


def holm_adjust(pvals):
    m = len(pvals)
    indexed = sorted(enumerate(pvals), key=lambda x: x[1])
    adj = [0.0] * m
    running = 0.0
    for rank, (orig_i, p) in enumerate(indexed):
        val = min(1.0, (m - rank) * p)
        if val < running:
            val = running
        running = val
        adj[orig_i] = val
    return adj


def load_summary(path):
    rows = [json.loads(line) for line in open(path)]
    by_dom_arm = defaultdict(dict)
    for r in rows:
        by_dom_arm[(r["dom"], r["arm"])][r["seed"]] = r
    return rows, by_dom_arm


def load_task_diffs(task_path):
    by_key = defaultdict(list)
    with open(task_path) as f:
        for line in f:
            r = json.loads(line)
            by_key[(r["dom"], r["arm"], r["fam"])].append((r["seed"], r["task_idx"], r["solved"], r["found_vis"]))
    return by_key


def compare_arms(by_dom_arm, task_by_key, dom, arm_a, arm_b, sesoi=0.05,
                 require_cpu_cap=None, require_ops_cap=None):
    sa = by_dom_arm[(dom, arm_a)]
    sb = by_dom_arm[(dom, arm_b)]
    seeds = sorted(set(sa.keys()) & set(sb.keys()))
    diffs = []
    wins = losses = ties = 0
    ops_a = ops_b = 0
    cpu_a = cpu_b = 0.0
    for s in seeds:
        ra, rb = sa[s], sb[s]
        d = (ra["solved"] / ra["n_test"]) - (rb["solved"] / rb["n_test"])
        diffs.append(d)
        if d > 1e-12: wins += 1
        elif d < -1e-12: losses += 1
        else: ties += 1
        ops_a += ra["total_ops"]; ops_b += rb["total_ops"]
        cpu_a += ra["total_cpu"]; cpu_b += rb["total_cpu"]

    mean_diff = sum(diffs) / len(diffs) if diffs else 0.0
    p_seed = exact_sign_p_greater(wins, losses)
    ci_seed = bootstrap_ci(diffs, seed=1001)

    fams = sorted({f for (d0, a0, f) in task_by_key.keys() if d0 == dom and a0 == arm_a})
    fam_diffs = []
    fw = fl = ft = 0
    for f in fams:
        la = {(s, ti): sol for (s, ti, sol, _) in task_by_key[(dom, arm_a, f)]}
        lb = {(s, ti): sol for (s, ti, sol, _) in task_by_key[(dom, arm_b, f)]}
        keys = sorted(set(la.keys()) & set(lb.keys()))
        if not keys:
            continue
        fd = sum(la[k] - lb[k] for k in keys) / len(keys)
        fam_diffs.append(fd)
        if fd > 1e-12: fw += 1
        elif fd < -1e-12: fl += 1
        else: ft += 1

    ci_fam = bootstrap_ci(fam_diffs, seed=2002)
    p_fam = exact_sign_p_greater(fw, fl)
    ops_ratio = ops_a / ops_b if ops_b > 0 else float("inf")
    cpu_ratio = cpu_a / cpu_b if cpu_b > 0 else float("inf")

    return {
        "dom": dom, "arm_a": arm_a, "arm_b": arm_b,
        "n_seeds": len(seeds), "mean_diff": mean_diff,
        "mean_a": sum(sa[s]["solved"] / sa[s]["n_test"] for s in seeds) / len(seeds),
        "mean_b": sum(sb[s]["solved"] / sb[s]["n_test"] for s in seeds) / len(seeds),
        "seed_wlt": [wins, losses, ties], "p_seed": p_seed, "ci_seed": list(ci_seed),
        "n_fams": len(fam_diffs), "fam_wlt": [fw, fl, ft], "p_fam": p_fam, "ci_fam": list(ci_fam),
        "ops_ratio": ops_ratio, "cpu_ratio": cpu_ratio,
        "sesoi": sesoi, "require_cpu_cap": require_cpu_cap, "require_ops_cap": require_ops_cap,
    }


def evaluate_preregistered(summary_path, tasks_path, out_json=None):
    _, by_dom_arm = load_summary(summary_path)
    task_by_key = load_task_diffs(tasks_path)

    # 10 Preregistered Primary Hypotheses for HIERCOMP-2
    specs = [
        ("H1_BOOL_G1INV_VS_G0_OE",        "BOOL4", "G1_INV",       "G0_OE",            0.05, 1.00, 1.00),
        ("H2_REG8_G1INV_VS_G0_OE",        "REG8",  "G1_INV",       "G0_OE",            0.05, 1.05, 1.00),
        ("H3_SEQ1D_G1INV_VS_G0_OE",       "SEQ1D", "G1_INV",       "G0_OE",            0.05, 1.05, 1.00),
        ("H4_BOOL_G4_VS_OE_EQ_LEDGER",    "BOOL4", "G4_INV_HIER",  "OE_EQ_LEDGER",     0.05, 1.05, 1.00),
        ("H5_BOOL_G4_VS_G1INV_EQ_ABL",    "BOOL4", "G4_INV_HIER",  "G1_INV_EQ_LEDGER", 0.05, 1.05, 1.00),
        ("H6_BOOL_G4_VS_RANDOM_LIB",      "BOOL4", "G4_INV_HIER",  "RANDOM_LIB",       0.05, None, None),
        ("H7_REG8_G6_VS_OE_EQ_LEDGER",    "REG8",  "G6_ZERO_SHOT", "OE_EQ_LEDGER",     0.05, 1.05, 1.00),
        ("H8_SEQ1D_G6_VS_OE_EQ_LEDGER",   "SEQ1D", "G6_ZERO_SHOT", "OE_EQ_LEDGER",     0.05, 1.05, 1.00),
        ("H9_SEQ1D_G6_VS_G1INV_EQ_ABL",   "SEQ1D", "G6_ZERO_SHOT", "G1_INV_EQ_LEDGER", 0.05, 1.05, 1.00),
        ("H10_BOOL_G3R2_VS_G2R1_COMPOUND","BOOL4", "G3_R2_HIER",   "G2_R1",            0.03, None, None),
    ]

    results = []
    for hid, dom, a, b, sesoi, cpu_cap, ops_cap in specs:
        r = compare_arms(by_dom_arm, task_by_key, dom, a, b, sesoi, cpu_cap, ops_cap)
        r["id"] = hid
        results.append(r)

    p_seed_holm = holm_adjust([r["p_seed"] for r in results])
    p_fam_holm = holm_adjust([r["p_fam"] for r in results])
    for i, r in enumerate(results):
        r["p_seed_holm"] = p_seed_holm[i]
        r["p_fam_holm"] = p_fam_holm[i]
        cpu_ok = (r["require_cpu_cap"] is None) or (r["cpu_ratio"] <= r["require_cpu_cap"])
        ops_ok = (r["require_ops_cap"] is None) or (r["ops_ratio"] <= r["require_ops_cap"])
        stat_ok = (r["mean_diff"] >= r["sesoi"] and r["p_seed_holm"] < 0.05 and r["ci_fam"][0] > 0.0)
        r["cpu_ok"] = cpu_ok
        r["ops_ok"] = ops_ok
        r["supported"] = bool(stat_ok and cpu_ok and ops_ok)

    sec_specs = [
        ("S1_BOOL_G4_VS_HAND",           "BOOL4", "G4_INV_HIER",  "HAND_BASELINE"),
        ("S2_BOOL_G4_VS_SHUFFLED",       "BOOL4", "G4_INV_HIER",  "SHUFFLED_META_CTRL"),
        ("S3_BOOL_G3R3_VS_NO_REC",       "BOOL4", "G3_R3_HIER",   "G2_R1_NO_REC"),
        ("S4_REG8_G6_VS_G1INV_EQ",       "REG8",  "G6_ZERO_SHOT", "G1_INV_EQ_LEDGER"),
        ("S5_REG8_G6_VS_RANDOM",         "REG8",  "G6_ZERO_SHOT", "RANDOM_LIB"),
        ("S6_REG8_G6_VS_HAND",           "REG8",  "G6_ZERO_SHOT", "HAND_BASELINE"),
        ("S7_REG8_G3R2_VS_G2R1",         "REG8",  "G3_R2_HIER",   "G2_R1"),
        ("S8_SEQ1D_G6_VS_RANDOM",        "SEQ1D", "G6_ZERO_SHOT", "RANDOM_LIB"),
        ("S9_SEQ1D_G6_VS_HAND",          "SEQ1D", "G6_ZERO_SHOT", "HAND_BASELINE"),
        ("S10_SEQ1D_G3R2_VS_G2R1",       "SEQ1D", "G3_R2_HIER",   "G2_R1"),
        ("S11_SEQ1D_G3R3_VS_NO_REC",     "SEQ1D", "G3_R3_HIER",   "G2_R1_NO_REC"),
        ("S12_REG8_G6_VS_SHUFFLED",      "REG8",  "G6_ZERO_SHOT", "SHUFFLED_META_CTRL"),
    ]
    secondary = []
    for sid, dom, a, b in sec_specs:
        r = compare_arms(by_dom_arm, task_by_key, dom, a, b, 0.0, None, None)
        r["id"] = sid
        secondary.append(r)

    arm_table = {}
    for (dom, arm), sdict in sorted(by_dom_arm.items()):
        rs = list(sdict.values())
        n = len(rs)
        arm_table[f"{dom}::{arm}"] = {
            "n_seeds": n,
            "solved_pct": 100.0 * sum(r["solved"] / r["n_test"] for r in rs) / n,
            "hand_pct": 100.0 * sum(r["solved_hand"] / 24.0 for r in rs) / n,
            "id_pct": 100.0 * sum(r["solved_id"] / 36.0 for r in rs) / n,
            "ood_pct": 100.0 * sum(r["solved_ood"] / 36.0 for r in rs) / n,
            "overfit_pct": 100.0 * sum(r["overfits"] / r["n_test"] for r in rs) / n,
            "oracle_pct": 100.0 * sum(r["oracle_hits"] / r["n_test"] for r in rs) / n,
            "mean_train_ops": sum(r["train_ops"] for r in rs) / n,
            "mean_test_ops": sum(r["test_ops"] for r in rs) / n,
            "mean_total_ops": sum(r["total_ops"] for r in rs) / n,
            "mean_total_cpu": sum(r["total_cpu"] for r in rs) / n,
            "mean_inv_pairs": sum(r["n_inv_pairs"] for r in rs) / n,
            "mean_macros": sum(r["n_macros"] for r in rs) / n,
            "mean_l1": sum(r["n_l1"] for r in rs) / n,
            "mean_l2": sum(r["n_l2"] for r in rs) / n,
            "mean_l3": sum(r["n_l3"] for r in rs) / n,
            "nonzero_w_seeds": sum(1 for r in rs if sum(x * x for x in r["w"]) > 1e-6),
        }

    report = {
        "scientific_status": "AGI: NOT ESTABLISHED | RSI: EXPERIMENTAL | LEVEL E: NOT ESTABLISHED | Independent external replications: 0",
        "primary_pass_count": sum(1 for r in results if r["supported"]),
        "primary_total": len(results),
        "primary": results,
        "secondary": secondary,
        "arms": arm_table,
    }
    if out_json:
        with open(out_json, "w") as f:
            json.dump(report, f, indent=2)

    print(f"=== HIERCOMP-2 PRIMARY HYPOTHESES: {report['primary_pass_count']}/{report['primary_total']} SUPPORTED ===")
    for r in results:
        tag = "PASS" if r["supported"] else "FAIL"
        print(f"[{tag}] {r['id']:<32} diff={100*r['mean_diff']:+6.2f}pp "
              f"(A={100*r['mean_a']:5.1f}% vs B={100*r['mean_b']:5.1f}%) "
              f"seed={r['seed_wlt']} pH={r['p_seed_holm']:.5f} "
              f"famCI=[{100*r['ci_fam'][0]:+5.1f},{100*r['ci_fam'][1]:+5.1f}] "
              f"ops={r['ops_ratio']:.3f}x cpu={r['cpu_ratio']:.3f}x")
    print("\n=== SECONDARY DIAGNOSTICS & CONTROLS ===")
    for r in secondary:
        print(f"      {r['id']:<32} diff={100*r['mean_diff']:+6.2f}pp "
              f"(A={100*r['mean_a']:5.1f}% vs B={100*r['mean_b']:5.1f}%) "
              f"seed={r['seed_wlt']} p={r['p_seed']:.5f} "
              f"famCI=[{100*r['ci_fam'][0]:+5.1f},{100*r['ci_fam'][1]:+5.1f}] "
              f"ops={r['ops_ratio']:.3f}x cpu={r['cpu_ratio']:.3f}x")
    return report


if __name__ == "__main__":
    evaluate_preregistered(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None)
