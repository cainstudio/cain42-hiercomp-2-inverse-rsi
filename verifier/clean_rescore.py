#!/usr/bin/env python3
"""
CAIN-42 HIERCOMP-1 — Independent Clean-Room Python Interpreter & Rescorer.
Independently parses and executes EVERY emitted expanded S-expression from the C engine
across all three disjoint domains (BOOL4, REG8, SEQ1D) without sharing any C runtime code.
"""
import json
import sys
from collections import defaultdict

REG8_A = [0, 1, 2, 3, 5, 7, 12, 15, 19, 27, 42, 64, 85, 127, 170, 240]
REG8_B = [0, 2, 1, 5, 3, 7, 20, 9,  4,  18, 99, 63, 170, 128, 85,  15]
SEQ1D_XS = [
    [ 3,  1,  4,  2], [-2,  5, -1,  3], [ 6,  2,  2, -4], [ 0, -3,  7,  1],
    [ 5,  4,  3,  2], [-5, -1,  2,  6], [ 4, -4,  2, -2], [ 1,  8, -3,  0],
    [-1,  0,  1,  2], [ 7, -2,  5, -6], [ 2,  2, -3,  4], [-3,  6, -5,  1],
]


def clamp_s8(x: int) -> int:
    return -64 if x < -64 else (63 if x > 63 else x)


def parse_sexpr(s: str):
    tokens = s.replace("(", " ( ").replace(")", " ) ").split()
    if not tokens:
        return None
    pos = 0

    def read_one():
        nonlocal pos
        tok = tokens[pos]
        pos += 1
        if tok == "(":
            lst = []
            while tokens[pos] != ")":
                lst.append(read_one())
            pos += 1
            return lst
        return tok

    ast = read_one()
    if pos != len(tokens):
        raise ValueError(f"Trailing tokens in {s}")
    return ast


def eval_bool4(ast) -> int:
    if isinstance(ast, str):
        return {
            "x0": 0xAAAA, "x1": 0xCCCC, "x2": 0xF0F0, "x3": 0xFF00,
            "0": 0x0000, "1": 0xFFFF,
        }[ast]
    op = ast[0]
    if op == "not":
        return (~eval_bool4(ast[1])) & 0xFFFF
    if op == "and":
        return eval_bool4(ast[1]) & eval_bool4(ast[2])
    if op == "or":
        return eval_bool4(ast[1]) | eval_bool4(ast[2])
    raise ValueError(f"Unknown BOOL4 op: {op}")


def eval_reg8(ast):
    if isinstance(ast, str):
        if ast == "a": return list(REG8_A)
        if ast == "b": return list(REG8_B)
        if ast == "0": return [0] * 16
        if ast == "1": return [1] * 16
        if ast == "2": return [2] * 16
        raise ValueError(f"Unknown REG8 term: {ast}")
    op = ast[0]
    if op in ("neg", "shl1", "shr1", "bnot"):
        c0 = eval_reg8(ast[1])
        if op == "neg":  return [(-x) & 0xFF for x in c0]
        if op == "shl1": return [(x << 1) & 0xFF for x in c0]
        if op == "shr1": return [x >> 1 for x in c0]
        if op == "bnot": return [(~x) & 0xFF for x in c0]
    c0 = eval_reg8(ast[1])
    c1 = eval_reg8(ast[2])
    if op == "add":  return [(x + y) & 0xFF for x, y in zip(c0, c1)]
    if op == "sub":  return [(x - y) & 0xFF for x, y in zip(c0, c1)]
    if op == "band": return [x & y for x, y in zip(c0, c1)]
    if op == "bxor": return [x ^ y for x, y in zip(c0, c1)]
    if op == "min":  return [x if x < y else y for x, y in zip(c0, c1)]
    raise ValueError(f"Unknown REG8 op: {op}")


def eval_seq1d(ast):
    if isinstance(ast, str):
        if ast == "xs":   return [list(r) for r in SEQ1D_XS]
        if ast == "idx":  return [[0, 1, 2, 3] for _ in range(12)]
        if ast == "ones": return [[1, 1, 1, 1] for _ in range(12)]
        raise ValueError(f"Unknown SEQ1D term: {ast}")
    op = ast[0]
    if op in ("rev", "rotl", "rotr", "sort", "psum", "diff", "neg", "abs"):
        c0 = eval_seq1d(ast[1])
        if op == "rev":  return [r[::-1] for r in c0]
        if op == "rotl": return [[r[1], r[2], r[3], r[0]] for r in c0]
        if op == "rotr": return [[r[3], r[0], r[1], r[2]] for r in c0]
        if op == "sort": return [sorted(r) for r in c0]
        if op == "psum":
            out = []
            for r in c0:
                s, row = 0, []
                for x in r:
                    s += x
                    row.append(clamp_s8(s))
                out.append(row)
            return out
        if op == "diff":
            return [[clamp_s8(r[1]-r[0]), clamp_s8(r[2]-r[1]),
                     clamp_s8(r[3]-r[2]), clamp_s8(r[0]-r[3])] for r in c0]
        if op == "neg": return [[clamp_s8(-x) for x in r] for r in c0]
        if op == "abs": return [[clamp_s8(abs(x)) for x in r] for r in c0]
    c0 = eval_seq1d(ast[1])
    c1 = eval_seq1d(ast[2])
    if op == "vadd": return [[clamp_s8(x + y) for x, y in zip(a, b)] for a, b in zip(c0, c1)]
    if op == "vsub": return [[clamp_s8(x - y) for x, y in zip(a, b)] for a, b in zip(c0, c1)]
    if op == "vmin": return [[x if x < y else y for x, y in zip(a, b)] for a, b in zip(c0, c1)]
    raise ValueError(f"Unknown SEQ1D op: {op}")


def encode_val(dom: str, val) -> str:
    if dom == "BOOL4":
        return f"{val:04x}"
    if dom == "REG8":
        return "".join(f"{x:02x}" for x in val)
    return "".join(f"{(x & 0xFF):02x}" for r in val for x in r)


def check_visible(dom: str, val, tgt_hex: str, vis_mask: int) -> bool:
    if dom == "BOOL4":
        tgt = int(tgt_hex, 16)
        return ((val ^ tgt) & vis_mask) == 0
    if dom == "REG8":
        tgt = [int(tgt_hex[2*i:2*i+2], 16) for i in range(16)]
        return all(val[i] == tgt[i] for i in range(16) if (vis_mask >> i) & 1)
    tgt = []
    for i in range(12):
        row = []
        for j in range(4):
            b = int(tgt_hex[2*(4*i+j):2*(4*i+j)+2], 16)
            row.append(b - 256 if b >= 128 else b)
        tgt.append(row)
    return all(val[i] == tgt[i] for i in range(12) if (vis_mask >> i) & 1)


def rescore_file(tasks_jsonl: str, summary_jsonl: str = None):
    total = 0
    checked_exprs = 0
    mismatches = 0
    vis_mismatches = 0
    per_key = defaultdict(lambda: [0, 0, 0])  # solved, vis, total

    with open(tasks_jsonl, "r") as f:
        for line in f:
            row = json.loads(line)
            total += 1
            dom = row["dom"]
            expr = row["expr"]
            tgt = row["tgt"]
            vis_mask = row["vis_mask"]
            claimed_solved = bool(row["solved"])
            claimed_vis = bool(row["found_vis"])

            if not expr:
                if claimed_solved or claimed_vis:
                    mismatches += 1
                per_key[(dom, row["seed"], row["arm"])][2] += 1
                continue

            checked_exprs += 1
            ast = parse_sexpr(expr)
            if dom == "BOOL4":
                val = eval_bool4(ast)
            elif dom == "REG8":
                val = eval_reg8(ast)
            else:
                val = eval_seq1d(ast)

            actual_hex = encode_val(dom, val)
            actual_full = (actual_hex == tgt)
            actual_vis = check_visible(dom, val, tgt, vis_mask)

            if actual_full != claimed_solved:
                mismatches += 1
                if mismatches <= 5:
                    print(f"[MISMATCH FULL] {dom} s={row['seed']} {row['arm']} {row['task']}: "
                          f"claimed={claimed_solved} actual={actual_full} expr={expr}")
            if actual_vis != claimed_vis:
                vis_mismatches += 1
                if vis_mismatches <= 5:
                    print(f"[MISMATCH VIS] {dom} s={row['seed']} {row['arm']} {row['task']}: "
                          f"claimed={claimed_vis} actual={actual_vis} expr={expr}")

            k = (dom, row["seed"], row["arm"])
            per_key[k][0] += int(actual_full)
            per_key[k][1] += int(actual_vis)
            per_key[k][2] += 1

    sum_mismatches = 0
    if summary_jsonl:
        with open(summary_jsonl, "r") as f:
            for line in f:
                r = json.loads(line)
                k = (r["dom"], r["seed"], r["arm"])
                if k not in per_key:
                    sum_mismatches += 1
                    continue
                s_sol, s_vis, s_tot = per_key[k]
                if s_sol != r["solved"] or s_vis != r["vis_hits"] or s_tot != r["n_test"]:
                    sum_mismatches += 1
                    if sum_mismatches <= 5:
                        print(f"[SUMMARY MISMATCH] {k}: tasks=({s_sol},{s_vis},{s_tot}) "
                              f"summary=({r['solved']},{r['vis_hits']},{r['n_test']})")

    print(f"CLEAN-ROOM RESCORE: total_rows={total} exprs_reexecuted={checked_exprs} "
          f"full_mismatches={mismatches} vis_mismatches={vis_mismatches} summary_mismatches={sum_mismatches}")
    return mismatches == 0 and vis_mismatches == 0 and sum_mismatches == 0


if __name__ == "__main__":
    ok = rescore_file(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
    sys.exit(0 if ok else 1)
