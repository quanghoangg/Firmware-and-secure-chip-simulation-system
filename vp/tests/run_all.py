#!/usr/bin/env python3
"""Full CCCD VP regression suite (config sync, normal & secure-boot tests)."""

from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import subprocess
import sys
from time import monotonic

from vp_harness import (
    REPO_ROOT,
    ensure_firmware_built,
    ensure_vp_built,
    firmware_binary,
    vp_binary,
)

TESTS_DIR = Path(__file__).resolve().parent


@dataclass(frozen=True)
class TestCase:
    name: str
    script: str
    example: str
    secure_boot: bool = False


TEST_SUITE: tuple[TestCase, ...] = (
    TestCase("iso14443", "iso14443.py", "iso14443_contactless"),
    TestCase("dual_interface", "dual_interface.py", "dual_interface"),
    TestCase("iso7816_contact", "iso7816_contact.py", "iso7816_contact"),
    TestCase("uart_echo", "uart_echo.py", "uart_echo"),
    TestCase("sha256", "sha256.py", "sha256"),
    TestCase("montgomery", "montgomery.py", "montgomery"),
    TestCase("iso14443 [secure-boot]", "iso14443.py", "iso14443_contactless", secure_boot=True),
    TestCase("dual_interface [secure-boot]", "dual_interface.py", "dual_interface", secure_boot=True),
    TestCase("iso7816_contact [secure-boot]", "iso7816_contact.py", "iso7816_contact", secure_boot=True),
    TestCase("secure_boot [cold/fast/neg]", "secure_boot.py", "uart_echo", secure_boot=True),
)


def _run_step(label: str, cmd: list[str]) -> bool:
    t0 = monotonic()
    proc = subprocess.run(
        cmd,
        cwd=REPO_ROOT,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    elapsed = monotonic() - t0
    if proc.returncode == 0:
        print(f"[PASS] {label} ({elapsed:.1f}s)", flush=True)
        return True

    print(f"[FAIL] {label} ({elapsed:.1f}s, exit={proc.returncode})", flush=True)
    if proc.stdout:
        print("--- stdout ---\n" + proc.stdout.rstrip(), flush=True)
    if proc.stderr:
        print("--- stderr ---\n" + proc.stderr.rstrip(), flush=True)
    return False


def _prepare_binaries(no_build: bool, rebuild: bool) -> None:
    for secure in (False, True):
        if no_build:
            vp_bin = vp_binary(secure)
            if not vp_bin.is_file():
                raise FileNotFoundError(f"VP binary missing (--no-build): {vp_bin}")
        else:
            ensure_vp_built(secure_boot=secure, rebuild=rebuild)

    seen: set[tuple[str, bool]] = set()
    for case in TEST_SUITE:
        key = (case.example, case.secure_boot)
        if key in seen:
            continue
        seen.add(key)
        if no_build:
            fw_bin = firmware_binary(case.example, case.secure_boot)
            if not fw_bin.is_file():
                raise FileNotFoundError(f"Firmware binary missing (--no-build): {fw_bin}")
        else:
            ensure_firmware_built(case.example, secure_boot=case.secure_boot, rebuild=rebuild)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run full CCCD VP regression test suite.")
    build_group = parser.add_mutually_exclusive_group()
    build_group.add_argument(
        "--no-build", action="store_true", help="Use existing VP/firmware binaries without building"
    )
    build_group.add_argument(
        "--rebuild", action="store_true", help="Invoke CMake build even if binaries already exist"
    )
    args = parser.parse_args(argv)

    t_start = monotonic()
    results: list[tuple[str, bool]] = []

    sync_ok = _run_step(
        "soc_config --check",
        [sys.executable, str(REPO_ROOT / "soc" / "sync_soc_config.py"), "--check"],
    )
    results.append(("soc_config --check", sync_ok))
    if not sync_ok:
        print("\nSUMMARY: 0/1 passed (aborted: SoC config out of sync)", flush=True)
        return 1

    print("Preparing VP and firmware binaries...", flush=True)
    _prepare_binaries(no_build=args.no_build, rebuild=args.rebuild)

    for case in TEST_SUITE:
        vp_bin = vp_binary(case.secure_boot)
        fw_bin = firmware_binary(case.example, case.secure_boot)
        cmd = [sys.executable, str(TESTS_DIR / case.script), str(vp_bin), str(fw_bin)]
        if case.secure_boot:
            cmd.append("--secure-boot")
        ok = _run_step(case.name, cmd)
        results.append((case.name, ok))

    passed = sum(1 for _, ok in results if ok)
    total = len(results)
    elapsed = monotonic() - t_start
    status = "ALL PASSED" if passed == total else "FAILED"
    print(f"\nSUMMARY: {passed}/{total} passed ({elapsed:.1f}s) - {status}", flush=True)
    return 0 if passed == total else 1


if __name__ == "__main__":
    sys.exit(main())
