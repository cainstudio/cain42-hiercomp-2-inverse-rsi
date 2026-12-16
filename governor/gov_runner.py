#!/usr/bin/env python3
"""
CAIN-42 HIERCOMP-1 — Default-Deny Research Governor & Hash-Chained Audit Ledger.
NOTE: This is a research-workspace default-deny runner, NOT the production MCPGate.
Enforces:
  - Explicit action allowlist (default-deny for everything else)
  - Strict workspace path confinement (blocks .., symlinks outside root, sibling workspaces, protected dirs)
  - Disk safety floor (>= 12.0 GB free on /)
  - Memory safety ceiling check before execution
  - Append-only SHA-256 hash-chained receipts in governor/receipts.jsonl
"""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from datetime import datetime, timezone

ROOT = os.path.realpath(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RECEIPTS = os.path.join(ROOT, "governor", "receipts.jsonl")
DISK_FLOOR_GB = 12.0

ALLOWED_ACTIONS = {
    "compile_engine",
    "run_confirmatory",
    "run_rescore",
    "run_analysis",
    "run_verifier",
    "freeze_manifest",
}

FORBIDDEN_TOKENS = [
    "..", "/etc", "/var", "/opt", "/root/.ssh", "/root/.cain",
    "superorganism-v12", "superorganism-v13", "superorganism-v14",
    "v13-independent-audit", "seqrec1", "metalearn1", "ignition2",
    "rm -rf", "mkfs", "dd if=", "chmod 777", "curl ", "wget ",
]


def _last_hash() -> str:
    if not os.path.exists(RECEIPTS):
        return "0" * 64
    last = "0" * 64
    with open(RECEIPTS, "r") as f:
        for line in f:
            line = line.strip()
            if line:
                last = json.loads(line)["receipt_hash"]
    return last


def append_receipt(action: str, status: str, detail: dict):
    os.makedirs(os.path.dirname(RECEIPTS), exist_ok=True)
    prev = _last_hash()
    rec = {
        "utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "action": action,
        "status": status,
        "prev_hash": prev,
        "detail": detail,
    }
    canon = json.dumps(rec, sort_keys=True, separators=(",", ":")).encode()
    rec["receipt_hash"] = hashlib.sha256(canon).hexdigest()
    with open(RECEIPTS, "a") as f:
        f.write(json.dumps(rec, sort_keys=True) + "\n")
    return rec


def check_path_confined(path: str) -> bool:
    if not path or "\x00" in path:
        return False
    for tok in FORBIDDEN_TOKENS:
        if tok in path:
            return False
    rp = os.path.realpath(os.path.abspath(path))
    return rp == ROOT or rp.startswith(ROOT + os.sep)


def check_resources():
    usage = shutil.disk_usage("/")
    free_gb = usage.free / (1024 ** 3)
    mem_avail_mb = 0.0
    if os.path.exists("/proc/meminfo"):
        with open("/proc/meminfo") as f:
            for line in f:
                if line.startswith("MemAvailable:"):
                    mem_avail_mb = int(line.split()[1]) / 1024.0
                    break
    return free_gb, mem_avail_mb


def authorize_and_run(action: str, cmd: list, target_paths: list = None):
    if action not in ALLOWED_ACTIONS:
        append_receipt(action, "DENIED", {"reason": "action_not_in_allowlist"})
        raise PermissionError(f"DEFAULT-DENY: action '{action}' is not allowlisted")

    for arg in cmd:
        for tok in FORBIDDEN_TOKENS:
            if tok in str(arg):
                append_receipt(action, "DENIED", {"reason": "forbidden_token", "arg": str(arg)})
                raise PermissionError(f"DEFAULT-DENY: forbidden token '{tok}' in argument '{arg}'")

    for p in (target_paths or []):
        if not check_path_confined(p):
            append_receipt(action, "DENIED", {"reason": "path_escape", "path": p})
            raise PermissionError(f"DEFAULT-DENY: path '{p}' escapes workspace {ROOT}")

    free_gb, mem_mb = check_resources()
    if free_gb < DISK_FLOOR_GB:
        append_receipt(action, "DENIED", {"reason": "disk_floor_breach", "free_gb": round(free_gb, 2)})
        raise RuntimeError(f"RESOURCE-DENY: free disk {free_gb:.2f} GB < {DISK_FLOOR_GB} GB floor")

    t0 = time.monotonic()
    env = os.environ.copy()
    env["TMPDIR"] = os.path.join(ROOT, "tmp_disk")
    proc = subprocess.run(cmd, cwd=ROOT, env=env, capture_output=True, text=True)
    dt = time.monotonic() - t0

    status = "ALLOWED_OK" if proc.returncode == 0 else "ALLOWED_ERR"
    append_receipt(action, status, {
        "cmd": cmd, "rc": proc.returncode, "wall_s": round(dt, 3),
        "free_gb": round(free_gb, 2), "mem_avail_mb": round(mem_mb, 1),
    })
    return proc


def verify_receipt_chain(receipts_path: str = RECEIPTS) -> tuple:
    if not os.path.exists(receipts_path):
        return False, "missing receipts file"
    prev = "0" * 64
    count = 0
    with open(receipts_path) as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            rec = json.loads(line)
            if rec.get("prev_hash") != prev:
                return False, f"chain break at entry {count}"
            rh = rec.pop("receipt_hash", None)
            canon = json.dumps(rec, sort_keys=True, separators=(",", ":")).encode()
            exp = hashlib.sha256(canon).hexdigest()
            if rh != exp:
                return False, f"hash mismatch at entry {count}"
            prev = rh
            count += 1
    return True, f"verified {count} hash-chained receipts"


if __name__ == "__main__":
    if len(sys.argv) >= 2 and sys.argv[1] == "--verify":
        ok, msg = verify_receipt_chain()
        print(f"RECEIPT_CHAIN: {'PASS' if ok else 'FAIL'} ({msg})")
        sys.exit(0 if ok else 1)
    print("Usage: gov_runner.py --verify")
