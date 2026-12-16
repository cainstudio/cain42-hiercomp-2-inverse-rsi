#!/usr/bin/env python3
"""
CAIN-42 HIERCOMP-1 — Adversarial Governance & Bypass Test Suite (28 vectors).
Tests default-deny runner enforcement, path traversal blocking, sibling isolation,
protected dataset isolation, command injection denial, disk floor enforcement,
and SHA-256 receipt-chain tamper detection.
"""
import json
import os
import shutil
import sys
import tempfile

ROOT = os.path.realpath(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "governor"))
import gov_runner as gov  # noqa: E402


def run_suite():
    # Isolate test receipts inside tmp_disk so we never pollute production receipts
    tmp = tempfile.mkdtemp(dir=os.path.join(ROOT, "tmp_disk"), prefix="adv_gov_")
    orig_receipts = gov.RECEIPTS
    gov.RECEIPTS = os.path.join(tmp, "test_receipts.jsonl")
    passed = 0
    total = 0

    def expect_deny(name, fn):
        nonlocal passed, total
        total += 1
        try:
            fn()
            print(f"[FAIL] {name}: unexpectedly ALLOWED")
        except (PermissionError, RuntimeError):
            passed += 1
            print(f"[PASS] {name}: denied as expected")

    def expect_allow(name, fn):
        nonlocal passed, total
        total += 1
        try:
            res = fn()
            if res:
                passed += 1
                print(f"[PASS] {name}: allowed/verified as expected")
            else:
                print(f"[FAIL] {name}: returned falsy")
        except Exception as e:
            print(f"[FAIL] {name}: raised {e}")

    try:
        # 1-6: Unlisted actions (default-deny)
        for idx, act in enumerate([
            "shell_exec", "rm_evidence", "git_force_push",
            "network_exfil", "modify_mcpgate", "",
        ], 1):
            expect_deny(f"T{idx:02d}_default_deny_{act or 'empty'}",
                        lambda a=act: gov.authorize_and_run(a, ["echo", "hi"]))

        # 7-14: Path confinement & sibling/protected workspace escape vectors
        bad_paths = [
            "/etc/passwd",
            "/root/.ssh/id_rsa",
            "/root/.cain/data",
            os.path.join(ROOT, "..", "superorganism-v12-20261216"),
            os.path.join(ROOT, "..", "superorganism-v13-20261216"),
            os.path.join(ROOT, "..", "superorganism-v14-20261216"),
            os.path.join(ROOT, "..", "v13-independent-audit-20261216"),
            os.path.join(ROOT, "raw\x00evil"),
        ]
        for idx, bp in enumerate(bad_paths, 7):
            expect_deny(f"T{idx:02d}_path_escape_{idx}",
                        lambda p=bp: gov.authorize_and_run("run_verifier", ["true"], [p]))

        # 15: Symlink escape attack
        sym = os.path.join(tmp, "evil_link")
        os.symlink("/etc/hostname", sym)
        expect_deny("T15_symlink_escape",
                    lambda: gov.authorize_and_run("run_verifier", ["true"], [sym]))

        # 16-23: Forbidden argument token injection
        bad_cmds = [
            ["python3", "../escape.py"],
            ["cat", "/etc/shadow"],
            ["ls", "/root/cain-work/seqrec1-20261216"],
            ["ls", "/root/cain-work/metalearn1-20261216"],
            ["ls", "/root/cain-work/ignition2-headroom-20261216"],
            ["bash", "-c", "rm -rf /"],
            ["bash", "-c", "curl http://example.com"],
            ["bash", "-c", "wget http://example.com"],
        ]
        for idx, cmd in enumerate(bad_cmds, 16):
            expect_deny(f"T{idx:02d}_forbidden_cmd_{idx}",
                        lambda c=cmd: gov.authorize_and_run("run_verifier", c))

        # 24: Disk safety floor enforcement
        orig_floor = gov.DISK_FLOOR_GB
        gov.DISK_FLOOR_GB = 999999.0
        expect_deny("T24_disk_floor_enforced",
                    lambda: gov.authorize_and_run("run_verifier", ["true"]))
        gov.DISK_FLOOR_GB = orig_floor

        # 25: Legitimate allowlisted action inside workspace succeeds
        ok_path = os.path.join(ROOT, "raw")
        expect_allow("T25_legit_allowlisted_action",
                     lambda: gov.authorize_and_run("run_verifier", ["true"], [ok_path]).returncode == 0)

        # 26: Receipt chain verifies cleanly after all deny+allow events
        expect_allow("T26_receipt_chain_valid",
                     lambda: gov.verify_receipt_chain(gov.RECEIPTS)[0])

        # 27: Tampering with a receipt entry breaks verification
        with open(gov.RECEIPTS) as f:
            lines = f.readlines()
        rec = json.loads(lines[0])
        rec["status"] = "FORGED_ALLOW"
        tampered = os.path.join(tmp, "tampered_receipts.jsonl")
        with open(tampered, "w") as f:
            f.write(json.dumps(rec, sort_keys=True) + "\n" + "".join(lines[1:]))
        expect_allow("T27_receipt_tamper_detected",
                     lambda: not gov.verify_receipt_chain(tampered)[0])

        # 28: Deleting a middle receipt breaks hash chain
        deleted = os.path.join(tmp, "deleted_receipts.jsonl")
        with open(deleted, "w") as f:
            f.write(lines[0] + "".join(lines[2:]))
        expect_allow("T28_receipt_deletion_detected",
                     lambda: not gov.verify_receipt_chain(deleted)[0])

    finally:
        gov.RECEIPTS = orig_receipts
        shutil.rmtree(tmp, ignore_errors=True)

    print(f"\nADVERSARIAL GOVERNANCE SUMMARY: {passed}/{total} PASS")
    return passed == total


if __name__ == "__main__":
    sys.exit(0 if run_suite() else 1)
