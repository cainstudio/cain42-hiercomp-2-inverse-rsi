# CAIN-42 HIERCOMP-2 — Full Scientific & Forensic Report

**Mandatory Scientific Status:**  
`AGI: NOT ESTABLISHED · RSI: EXPERIMENTAL · LEVEL E: NOT ESTABLISHED · Independent external replications: 0`

## 1. Executive Summary
`HIERCOMP-2` is Cycle 2 following [`HIERCOMP-1`](https://github.com/cainstudio/cain42-hiercomp-1-rsi-study) (`c6b87ac`), directly attacking `HIERCOMP-1`'s measured confirmatory failures (`H8` `REG8` `-9.01pp`, `H9` `SEQ1D` `-4.38pp`, and Round-2/3 non-compounding) through:
1. **Autonomous G1 Unary-Inverse Discovery → O(1) Bidirectional Target Expansion (`G1_INV`)**: zero-domain-hardcoding discovery of exact unary inverses (`NOT` on `BOOL4`; `NEG`/`BNOT` on `REG8`; `REV`/`NEG`/`ROTL↔ROTR` on `SEQ1D`) checked in O(1) at every forward node.
2. **Elimination of `prioritize_macros` negative transfer** across domains.
3. **Strict Out-of-Sample Pareto Gating (`support >= 2`, evaluated only on disjoint practice rounds)**.
4. **Causal Disentanglement Baseline (`G1_INV_EQ_LEDGER`)**: separates `G1_INV` inverse-guided search from G2/G3 hierarchical abstraction discovery at equal full-ledger ops & CPU.

All code, preregistration, analyzer, governance runner, and offline verifier were frozen in `FROZEN.sha256` at **`2026-12-16T03:09:47Z`** prior to running **20 completely fresh confirmatory seeds (`201..220`)** disjoint from both dev (`1..3`) and `HIERCOMP-1` (`101..120`). Total executed: **`74,880` held-out evaluations** (`45,682` emitted base-primitive S-expressions independently re-executed in pure Python with **`0` mismatches**; `176.6s` CPU, `620.3s` wall, `~8.2 MB` C engine RSS / `268.9 MB` Python analysis peak RSS, `$0.00` API cost).

**Headline Verdict (Fail-Closed):** **`3/10` Preregistered Primary Hypotheses SUPPORTED (`H4`, `H5`, `H6`); `7/10` NOT SUPPORTED (`H1`–`H3`, `H7`–`H10`).**

---

## 2. What Was Established (Measured Positives & Cycle-1→Cycle-2 Gains)
1. **Replicated & Strengthened Unconfounded Equal-Ledger Victory on `BOOL4` (`H4` PASS):**
   - `G4_INV_HIER` (`52.6%`, `56.9%` hand-authored, `71.9%` ID, `30.3%` OOD) crushed unconfounded OE-ON `OE_EQ_LEDGER` (`28.6%`, `0.0%` OOD) by **`+23.91pp`** (`20+/0-/0=`, Holm $p = 0.00001$, family CI `[+16.4pp, +42.9pp]`) at **`0.846×` actual total ops (`1.79M` vs `2.11M`) and `0.927×` actual total CPU (`0.056s` vs `0.060s`)** — widening `HIERCOMP-1`'s `+22.03pp` margin on fresh seeds `201..220`.
2. **Causal Disentanglement: Library Discovery Beats Inverse-Guided Search Alone (`H5` PASS):**
   - `G4_INV_HIER` (`52.6%`) beat `G1_INV_EQ_LEDGER` (`29.2%`, full-ledger `G1_INV` with NO library) by **`+23.39pp`** (`20+/0-/0=`, Holm $p = 0.00001$, family CI `[+16.1pp, +42.7pp]`) at **`0.985×` actual total ops and `0.999×` actual total CPU**.
3. **Causal Autonomy Over Random Libraries (`H6` PASS):**
   - `G4_INV_HIER` (`52.6%`) beat `RANDOM_LIB` (`27.1%`, with `G1_INV` ON) by **`+25.47pp`** (`20+/0-/0=`, Holm $p = 0.00001$, family CI `[+17.8pp, +43.9pp]`).
4. **Beats Frozen Human Baseline (`S1`) & First Positive Cross-Domain Meta-Evaluator Direction (`S2`, `S12`):**
   - `S1_BOOL_G4_VS_HAND`: **`+4.79pp`** (`52.6%` vs `47.8%`, `17+/3-`, $p = 0.00129$, family CI `[+2.9pp, +18.1pp]`).
   - `S2_BOOL_G4_VS_SHUFFLED`: **`+3.65pp`** (`52.6%` vs `48.9%`, `15+/2-/3=`, $p = 0.00117$, family CI `[+0.9pp, +6.0pp]`).
   - `S12_REG8_G6_VS_SHUFFLED`: Frozen `BOOL4`-evolved `w*` transferred zero-shot to unseen `REG8` beat negated `w*` by **`+1.35pp`** (`24.7%` vs `23.4%`, `15+/2-/3=`, $p = 0.00117$, family CI `[+1.4pp, +7.4pp]`).
5. **Large Cycle-1 → Cycle-2 Recovery on `REG8` & `SEQ1D` via `G1_INV`:**
   - `REG8`: `G6_ZERO_SHOT` recovered **`+9.3pp`** over `HIERCOMP-1` (`15.4% → 24.7%`); `G1_INV` beat `G0_OE` on **`19/20` seeds** (`+4.69pp`, Holm $p = 0.00001$, `0.835×` ops).
   - `SEQ1D`: `G6_ZERO_SHOT` recovered **`+4.4pp`** over `HIERCOMP-1` (`33.6% → 38.0%`); `G1_INV` beat `G0_OE` on **`20/20` seeds** (`+4.11pp`, Holm $p = 0.00001$, `0.909×` ops, `0.927×` CPU), lifting `OOD` from `9.6% → 15.8%`; `G1_INV_EQ_LEDGER` reached `43.9%` vs `OE_EQ_LEDGER`'s `39.5%` at `0.897×` ops and `0.847×` CPU.

---

## 3. Forensic Analysis of All 7 Failed / Null Hypotheses (`7/10 NOT SUPPORTED`)
1. **`H1` (`+0.62pp`, `7+/0-/13=`), `H2` (`+4.69pp`, `19+/0-/1=`, Holm $p = 0.00001$, `0.835×` ops), `H3` (`+4.11pp`, `20+/0-/0=`, Holm $p = 0.00001$, `0.909×` ops, `0.927×` CPU):**
   - `H2` and `H3` were strongly consistent across seeds (`19/20` and `20/20` wins with lower ops!) but fell slightly below the preregistered `+5.0pp` SESOI (`+4.69pp`, `+4.11pp`) and had family CIs crossing 0 (`[-0.7, +8.4]`, `[-1.2, +3.7]`) because `G1_INV` specifically accelerates inverse-outer-op families (`MAX`, `BOR`, `SORT_DESC`, `VMAX`, `REV_PSUM`) while leaving non-invertible families unchanged → fail-closed **FAIL**.
2. **`H7_REG8_G6_VS_OE_EQ_LEDGER` (`-0.31pp`), `H8_SEQ1D_G6_VS_OE_EQ_LEDGER` (`-1.56pp`), `H9_SEQ1D_G6_VS_G1INV_EQ_ABL` (`-5.89pp`, `0+/20-`):**
   - **Critical Causal Finding:** Eliminating `prioritize_macros` and adding `G1_INV` erased `HIERCOMP-1`'s catastrophic `-9.01pp` and `-4.38pp` regressions, bringing `G6_ZERO_SHOT` to near-parity with `OE_EQ_LEDGER`. **However, on 14-primitive domains (`REG8`, `SEQ1D`), `G1_INV_EQ_LEDGER` (inverse-guided search WITHOUT library discovery) still beat `G6_ZERO_SHOT` (`26.3%` vs `24.7%` on `REG8`; `43.9%` vs `38.0%` on `SEQ1D`)!**
   - **Root cause:** Strict OOS Pareto gating on only `6` tasks at `15,000` ops admitted only `0.3` macros on `REG8` and `1.8` macros on `SEQ1D`, failing to capture the 4 domain-canonical abstractions (`MAX`, `BOR`, `MUL3`, `ABSDIFF` / `SORT_DESC`, `VMAX`, `VABSDIFF`, `PAL_SUM`) that allow `HAND_BASELINE` to reach `29.8%` (`REG8`) and `51.9%` (`SEQ1D`).
3. **`H10_BOOL_G3R2_VS_G2R1_COMPOUND` (`-0.21pp`, `0+/2-/18=`):**
   - Multi-round hierarchical compounding (Round 2 above Round 1) remains **NOT ESTABLISHED** (`52.0%` vs `52.2%` on `BOOL4`; `24.7%` vs `24.7%` on `REG8`; `38.2%` vs `40.8%` on `SEQ1D`).

---

## 4. Complete 20-Seed Arm Performance Table (`seeds 201..220`, `N = 20`)
| Domain | Arm | Solved% | Hand% | ID% | OOD% | Overfit% | Oracle% | Total Ops | Total CPU | Inv | Macros |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `BOOL4` | `G0_OE` | 28.3% | 23.5% | 59.9% | 0.0% | 20.8% | 28.3% | 1.77M | 0.055s | 0 | 0.0 |
| `BOOL4` | `OE_EQ_LEDGER` | 28.6% | 23.5% | 60.7% | 0.0% | 22.3% | 28.6% | 2.11M | 0.060s | 0 | 0.0 |
| `BOOL4` | `G1_INV` | 29.0% | 23.5% | 61.5% | 0.0% | 27.3% | 29.0% | 1.53M | 0.050s | 1 | 0.0 |
| `BOOL4` | `G1_INV_EQ_LEDGER` | 29.2% | 23.5% | 62.1% | 0.0% | 28.9% | 29.2% | 1.82M | 0.056s | 1 | 0.0 |
| `BOOL4` | `RANDOM_LIB` | 27.1% | 22.5% | 57.2% | 0.0% | 20.5% | 27.1% | 1.73M | 0.049s | 1 | 1.6 |
| `BOOL4` | `G2_R1` | 52.2% | 56.7% | 70.7% | 30.7% | 29.9% | 52.2% | 1.10M | 0.032s | 1 | 1.4 |
| `BOOL4` | `G2_R1_NO_REC` | 52.6% | 57.3% | 71.0% | 31.0% | 30.0% | 52.6% | 1.59M | 0.048s | 1 | 1.4 |
| `BOOL4` | `G3_R2_HIER` | 52.0% | 56.7% | 70.7% | 30.1% | 29.9% | 52.0% | 1.21M | 0.036s | 1 | 1.6 |
| `BOOL4` | `G3_R3_HIER` | 51.9% | 56.7% | 70.6% | 30.1% | 29.7% | 51.9% | 1.46M | 0.045s | 1 | 1.6 |
| `BOOL4` | **`G4_INV_HIER`** | **52.6%** | **56.9%** | **71.9%** | **30.3%** | **29.1%** | **56.1%** | **1.79M** | **0.056s** | **1** | **1.6** |
| `BOOL4` | `SHUFFLED_META_CTRL` | 48.9% | 53.8% | 65.0% | 29.6% | 32.7% | 56.1% | 1.79M | 0.056s | 1 | 1.6 |
| `BOOL4` | `HAND_BASELINE` | 47.8% | 42.7% | 70.8% | 28.1% | 22.9% | 52.2% | 1.52M | 0.050s | 1 | 5.0 |
| `REG8` | `G0_OE` | 20.5% | 50.6% | 20.8% | 0.0% | 35.3% | 20.5% | 1.45M | 0.086s | 0 | 0.0 |
| `REG8` | `OE_EQ_LEDGER` | 25.1% | 57.5% | 28.5% | 0.0% | 47.3% | 25.1% | 2.43M | 0.181s | 0 | 0.0 |
| `REG8` | **`G1_INV`** | **25.2%** | **52.7%** | **31.9%** | **0.0%** | **44.2%** | **25.2%** | **1.21M** | **0.089s** | **2** | **0.0** |
| `REG8` | **`G1_INV_EQ_LEDGER`** | **26.3%** | **56.0%** | **32.8%** | **0.0%** | **48.4%** | **26.3%** | **1.97M** | **0.171s** | **2** | **0.0** |
| `REG8` | `G6_ZERO_SHOT` | 24.7% | 54.2% | 29.9% | 0.0% | 44.6% | 28.5% | 2.86M | 0.254s | 2 | 0.3 |
| `REG8` | `SHUFFLED_META_CTRL` | 23.4% | 48.1% | 30.3% | 0.0% | 46.0% | 28.5% | 2.86M | 0.253s | 2 | 0.3 |
| `REG8` | `RANDOM_LIB` | 24.4% | 51.9% | 30.6% | 0.0% | 44.2% | 24.4% | 1.22M | 0.085s | 2 | 0.3 |
| `REG8` | `HAND_BASELINE` | 29.8% | 68.1% | 32.6% | 1.4% | 39.5% | 35.7% | 1.31M | 0.078s | 2 | 4.0 |
| `SEQ1D` | `G0_OE` | 37.2% | 81.9% | 35.1% | 9.6% | 5.8% | 37.2% | 1.84M | 0.303s | 0 | 0.0 |
| `SEQ1D` | `OE_EQ_LEDGER` | 39.5% | 81.9% | 41.2% | 9.6% | 6.8% | 39.5% | 3.87M | 0.906s | 0 | 0.0 |
| `SEQ1D` | **`G1_INV`** | **41.4%** | **81.0%** | **40.4%** | **15.8%** | **7.8%** | **41.4%** | **1.67M** | **0.281s** | **4** | **0.0** |
| `SEQ1D` | **`G1_INV_EQ_LEDGER`** | **43.9%** | **82.5%** | **45.1%** | **16.8%** | **8.4%** | **43.9%** | **3.47M** | **0.767s** | **4** | **0.0** |
| `SEQ1D` | `G6_ZERO_SHOT` | 38.0% | 83.5% | 35.4% | 10.1% | 6.3% | 38.9% | 3.28M | 0.503s | 4 | 1.8 |
| `SEQ1D` | `RANDOM_LIB` | 37.8% | 81.9% | 36.1% | 10.1% | 7.4% | 37.8% | 1.69M | 0.280s | 4 | 1.8 |
| `SEQ1D` | `HAND_BASELINE` | 51.9% | 91.7% | 57.9% | 19.3% | 6.6% | 53.3% | 1.60M | 0.200s | 4 | 4.0 |

---

## 5. Next Highest-Value Experiment (`HIERCOMP-3`)
`HIERCOMP-2` cleanly separated two mechanisms:
- **G1 autonomous unary-inverse bidirectional expansion (`G1_INV`)** transferred zero-shot across ALL three disjoint domains (`19/20` wins on `REG8` at `0.835×` ops, `20/20` wins on `SEQ1D` at `0.909×` ops).
- **Library discovery (`G4`)** drove `+23.39pp` ABOVE `G1_INV_EQ_LEDGER` on `BOOL4` at `< 1.00×` ops & CPU, **but failed to beat `G1_INV_EQ_LEDGER` on 14-op `REG8`/`SEQ1D` and failed to compound from R1 → R2**.

Therefore, the highest-value next experiment (`HIERCOMP-3`) should attack **why library mining fails in 14-primitive domains and R2**: replace enumerative subtree frequency mining with **Exact Compression-Driven E-Graph / Anti-Unification Refactoring** over the solved corpus (jointly minimizing total corpus MDL description length with zero per-candidate search-gating overhead!), plus evaluation on an **outsider-authored benchmark** (SyGuS bitvector/Boolean or MIT DreamCoder tasks) under identical full-ledger accounting.
