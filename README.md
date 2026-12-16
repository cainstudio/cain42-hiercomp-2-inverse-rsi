# CAIN-42 HIERCOMP-2: Autonomous Inverse-Guided Bidirectional Discovery & Causal Library Disentanglement

**Mandatory Scientific Status:**  
`AGI: NOT ESTABLISHED · RSI: EXPERIMENTAL · LEVEL E: NOT ESTABLISHED` · Internal study. External verification of CAIN-42: [Amanda](https://github.com/cainstudio/cain-42-external-review-ledger) (signed paid offline review, 165 checks across 100 repositories) · [Darla Brown](https://zenodo.org/records/25246277) (signed reproduction of the frozen KSR-81R engine; run output not public yet)

## Headline Result (20 Fresh Confirmatory Seeds `201..220`, `74,880` Held-Out Evaluations)
- **Preregistered Primary Hypotheses:** **`3/10` SUPPORTED (`H4`, `H5`, `H6`); `7/10` NOT SUPPORTED (`H1`–`H3`, `H7`–`H10`)** under fail-closed Holm-Bonferroni (`p < 0.05`), family-clustered bootstrap 95% CI `> 0`, SESOI, and strict full-ledger ops/CPU caps.
- **Replicated & Strengthened `BOOL4` Equal-Ledger Victory + Causal Disentanglement (`H4`, `H5`, `H6` PASS):**
  - `G4_INV_HIER` (`52.6%`, `30.3%` OOD, `56.9%` hand-authored) beat unconfounded OE-ON `OE_EQ_LEDGER` (`28.6%`, `0.0%` OOD) by **`+23.91pp`** (`20/20` seeds, Holm `p = 0.00001`, family CI `[+16.4, +42.9]`) at **`0.846×` actual spent ops and `0.927×` actual spent CPU**.
  - `G4_INV_HIER` beat **`G1_INV_EQ_LEDGER`** (inverse-guided search WITHOUT library discovery at full ledger) by **`+23.39pp`** (`20/20` seeds, Holm `p = 0.00001`) at **`0.985×` ops and `0.999×` CPU**, causally isolating library discovery's contribution.
  - Beat `RANDOM_LIB` by **`+25.47pp`** (`20/20` seeds) and frozen `HAND_BASELINE` by **`+4.79pp`** (`17+/3-`, `p = 0.00129`).
- **Cycle-1 → Cycle-2 Cross-Domain Recovery & Honest Remaining Bottlenecks (`H1`–`H3`, `H7`–`H10` FAIL):**
  - Autonomous G1 unary-inverse bidirectional expansion (`G1_INV`, zero domain hardcoding: discovers `NOT`, `BNOT`/`NEG`, `REV`/`NEG`/`ROTL↔ROTR`) beat `G0_OE` on **`19/20` `REG8` seeds (`+4.69pp`, Holm `p = 0.00001`, `0.835×` ops)** and **`20/20` `SEQ1D` seeds (`+4.11pp`, Holm `p = 0.00001`, `0.909×` ops, `0.927×` CPU, OOD `9.6%→15.8%`)**, missing the `+5.0pp` preregistered SESOI by `< 0.9pp`.
  - `G6_ZERO_SHOT` recovered **`+9.3pp` on `REG8`** (`15.4% → 24.7%`) and **`+4.4pp` on `SEQ1D`** (`33.6% → 38.0%`) vs `HIERCOMP-1`, and transferred `w*` beat negated `w*` on unseen `REG8` (`+1.35pp`, `15+/2-/3=`, `p = 0.00117`).
  - **Honest Failures:** Library discovery on 14-primitive `REG8`/`SEQ1D` still did NOT beat `G1_INV_EQ_LEDGER` alone (`H9`: `-5.89pp`), and Round-2 compounding remained flat (`H10`: `-0.21pp`).

## Verify Offline (Zero CAIN Infrastructure Required)
```bash
python3 -I -B verifier/verify_hiercomp2_offline.py
```
Full clean-room C99 compilation & bit-exact 20-seed reproduction:
```bash
./rerun.sh
```

## Key Artifacts
- [PREREGISTRATION.md](PREREGISTRATION.md) — Formal hypotheses frozen at `2026-12-16T03:09:47Z`
- [HIERCOMP2_REPORT.md](HIERCOMP2_REPORT.md) — Full scientific report, arm tables, and Cycle-3 bottleneck diagnosis
- [REPLICATION_GUIDE.md](REPLICATION_GUIDE.md) — Standalone reproduction instructions & epistemic tiers
- [engine/hiercomp2.c](engine/hiercomp2.c) — Zero-dependency C99 engine with autonomous inverse-guided target expansion
- [verifier/clean_rescore.py](verifier/clean_rescore.py) — Independent Python S-expression re-executor (`45,682/45,682` programs, `0` mismatches)
- [verifier/verify_hiercomp2_offline.py](verifier/verify_hiercomp2_offline.py) — 8-check offline verifier + 8-vector tamper suite
- [FROZEN.sha256](FROZEN.sha256) & [MANIFEST.sha256](MANIFEST.sha256) — Cryptographic integrity manifests
