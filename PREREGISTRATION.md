# CAIN-42 HIERCOMP-2 — Formal Preregistration

**Mandatory Scientific Status:**  
`AGI: NOT ESTABLISHED · RSI: EXPERIMENTAL · LEVEL E: NOT ESTABLISHED · Independent external replications: 0`

**Freeze Protocol:** Written and SHA-256 frozen into `FROZEN.sha256` BEFORE executing any confirmatory seed (`201..220`). Only development seeds `1..3` were used to validate compilation, memory safety, and out-of-sample Pareto gating.

---

## 1. Cycle-2 Scientific Motivation (Directly Informed by HIERCOMP-1 Failures)
In `HIERCOMP-1` (`cainstudio/cain42-hiercomp-1-rsi-study`, commit `c6b87ac`), autonomous discovery crushed an unconfounded `OE=ON` equal-total-ops/CPU baseline on `BOOL4` (`+22.03pp`, `20/20` seeds, `0.883×` ops, `0.864×` CPU), **but failed 8/10 preregistered hypotheses**, including severe zero-shot regressions on `REG8` (`-9.01pp`) and `SEQ1D` (`-4.38pp`) and a Round-2/3 plateau (`+0.00pp`).

`HIERCOMP-2` introduces three targeted, 100% domain-agnostic mechanisms directly attacking those measured bottlenecks:
1. **G1 Autonomous Unary-Inverse Discovery → O(1) Bidirectional Target-Side Expansion (`G1_INV`):** Autonomously discovers exact unary inverse pairs `(fwd, inv)` satisfying `fwd(inv(x)) == x` on canonical probes (zero domain hardcoding: `NOT` on `BOOL4`; `BNOT`/`NEG` on `REG8`; `REV`/`NEG`/`ROTL↔ROTR` on `SEQ1D`) and checks `inv(target)` in O(1) at every forward node, wrapping verified hits in `fwd(node)` with zero branching-factor growth.
2. **Elimination of `prioritize_macros` Negative Transfer:** Removes HIERCOMP-1's cross-domain macro-priority bias that starved base primitives on 14-op domains.
3. **Strict Out-of-Sample Pareto Gating (`support >= 2`, evaluated ONLY on separate practice rounds):** Eliminates in-sample macro memorization and cuts gating overhead.

**Critical Causal Disentanglement Control (`G1_INV_EQ_LEDGER`):** To prevent crediting hierarchical library discovery for gains that come solely from `G1_INV` inverse-guided search, `HIERCOMP-2` tests the full organism against **BOTH** unconfounded `OE_EQ_LEDGER` AND `G1_INV_EQ_LEDGER` (inverse-guided search WITHOUT library discovery at `>= 1.00×` full-ledger ops!).

---

## 2. Experimental Design
- **Confirmatory Fresh Seeds:** `201..220` (`N = 20`, completely disjoint from dev `1..3` AND `HIERCOMP-1`'s `101..120`).
- **Disjoint Domains:** `BOOL4` (12 vis / 4 hid), `REG8` (3 vis / 13 hid), `SEQ1D` (2 vis / 10 hid).
- **Tasks per Seed per Domain:** `36` practice (`EVEN` families only) + `96` strictly disjoint held-out test (`24 HAND + 36 ID + 36 OOD`).
- **Total Confirmatory Held-Out Evaluations:** `13 arms × 96 tasks × 3 domains × 20 seeds = 74,880` evaluations (every emitted S-expression independently re-executed in pure Python).

---

## 3. Ten Preregistered Primary Hypotheses & Fail-Closed Rules
Supported ONLY if ALL hold simultaneously: `mean_diff >= SESOI`, Holm-adjusted exact one-sided seed sign-test `p_seed_holm < 0.05`, task-family-clustered bootstrap 95% CI lower bound `> 0.0`, and full-ledger compute caps satisfied where specified.

| ID | Domain | Contrast (`A` vs `B`) | SESOI | Full-Ledger Caps (`ops`, `cpu`) | Honest Pre-Run Prediction |
|---|---|---|---:|---|---|
| `H1_BOOL_G1INV_VS_G0_OE` | `BOOL4` | `G1_INV` vs `G0_OE` | `+5.0pp` | `<=1.00x`, `<=1.00x` | Uncertain (saves ops strongly; solve jump may be < +5pp on BOOL4 alone) |
| `H2_REG8_G1INV_VS_G0_OE` | `REG8` | `G1_INV` vs `G0_OE` | `+5.0pp` | `<=1.00x`, `<=1.05x` | Uncertain/Promising (inverse `BNOT`/`NEG` cuts MAX/BOR depth by 1) |
| `H3_SEQ1D_G1INV_VS_G0_OE` | `SEQ1D` | `G1_INV` vs `G0_OE` | `+5.0pp` | `<=1.00x`, `<=1.05x` | Promising (`REV`/`NEG`/`ROTL↔ROTR` cut depth across sequence algebra) |
| `H4_BOOL_G4_VS_OE_EQ_LEDGER` | `BOOL4` | `G4_INV_HIER` vs `OE_EQ_LEDGER` | `+5.0pp` | `<=1.00x`, `<=1.05x` | **Expected PASS** (replicates & extends HIERCOMP-1's +22pp victory) |
| `H5_BOOL_G4_VS_G1INV_EQ_ABL` | `BOOL4` | `G4_INV_HIER` vs `G1_INV_EQ_LEDGER` | `+5.0pp` | `<=1.00x`, `<=1.05x` | **Expected PASS** (proves library discovery adds huge gain ABOVE `G1_INV`!) |
| `H6_BOOL_G4_VS_RANDOM_LIB` | `BOOL4` | `G4_INV_HIER` vs `RANDOM_LIB` | `+5.0pp` | none | **Expected PASS** (both arms have `G1_INV`; tests autonomous macro selection) |
| `H7_REG8_G6_VS_OE_EQ_LEDGER` | `REG8` | `G6_ZERO_SHOT` vs `OE_EQ_LEDGER` | `+5.0pp` | `<=1.00x`, `<=1.05x` | Uncertain (tough full-ledger bar; direct retest of HIERCOMP-1's -9.0pp fail) |
| `H8_SEQ1D_G6_VS_OE_EQ_LEDGER` | `SEQ1D` | `G6_ZERO_SHOT` vs `OE_EQ_LEDGER` | `+5.0pp` | `<=1.00x`, `<=1.05x` | Uncertain/Promising (direct retest of HIERCOMP-1's -4.4pp fail) |
| `H9_SEQ1D_G6_VS_G1INV_EQ_ABL` | `SEQ1D` | `G6_ZERO_SHOT` vs `G1_INV_EQ_LEDGER` | `+5.0pp` | `<=1.00x`, `<=1.05x` | **Expected HARD** (`G1_INV_EQ_LEDGER` is a very strong ablation competitor) |
| `H10_BOOL_G3R2_VS_G2R1_COMPOUND` | `BOOL4` | `G3_R2_HIER` vs `G2_R1` | `+3.0pp` | none | **Expected HARD** (tests whether Round-2 compounds above Round-1 on BOOL4) |
