# CAIN-42 HIERCOMP-2 — Independent Replication Guide

**Mandatory Scientific Status:**  
`AGI: NOT ESTABLISHED · RSI: EXPERIMENTAL · LEVEL E: NOT ESTABLISHED · Independent external replications: 0`

Zero CAIN-42 infrastructure, zero external datasets, zero API keys, and zero third-party Python packages are required. Dependencies: `gcc` (C99) and Python 3.8+ standard library.

## Epistemic Standards (Strictly Separated)
1. **Internal Verification (Completed):** Offline verifier (`8/8`), independent Python clean-room rescorer (`74,880` rows), `28/28` adversarial governance checks, and `8/8` tamper detection vectors run by the originating team.
2. **External Attestation (`0`):** Third-party hash witnessing / timestamping.
3. **Independent Reproduction (`0`):** Unaffiliated researcher running `./rerun.sh` on independent hardware.
4. **Independent Scientific Replication (`0`):** Unaffiliated re-implementation from `PREREGISTRATION.md` on fresh benchmarks.

## Offline Verification (~20 seconds)
```bash
git clone https://github.com/cainstudio/cain42-hiercomp-2-inverse-rsi.git
cd cain42-hiercomp-2-inverse-rsi
python3 -I -B verifier/verify_hiercomp2_offline.py
```

## Full Clean-Room Compilation & 20-Seed Reproduction (~3–7 minutes, <16 MB C RSS)
```bash
./rerun.sh
```
