#!/usr/bin/env python3
"""Automated regression test for Montgomery (modexp + Mul256 + ECDSA-P256) firmware."""

from __future__ import annotations

import sys
from time import monotonic, sleep

from vp_harness import VpProcess, parse_test_args

PASS_MARKER = b"MONTGOMERY PASS\r\n"
FAIL_MARKER = b"MONTGOMERY FAIL\r\n"


def wait_for_result(vp: VpProcess, deadline: float) -> bytes:
    assert vp.proc is not None
    while monotonic() < deadline:
        if vp.uart1_log.is_file():
            content = vp.uart1_log.read_bytes()
            if FAIL_MARKER in content:
                raise AssertionError(
                    f"Montgomery self-test failed:\n{content.decode('utf-8', 'replace')}"
                )
            if PASS_MARKER in content:
                return content
        if vp.proc.poll() is not None:
            actual = vp.uart1_log.read_bytes() if vp.uart1_log.is_file() else b""
            raise AssertionError(
                f"VP exited early with code {vp.proc.returncode}:\n"
                f"{actual.decode('utf-8', 'replace')}"
            )
        sleep(0.05)
    actual = vp.uart1_log.read_bytes() if vp.uart1_log.is_file() else b""
    raise AssertionError(
        f"Timed out waiting for Montgomery self-test:\n{actual.decode('utf-8', 'replace')}"
    )


def main(argv: list[str] | None = None) -> int:
    vp_bin, fw_bin, _ = parse_test_args(
        "montgomery", "Montgomery self-test on cccd-vp", argv
    )

    with VpProcess(vp_bin, fw_bin, prefix="cccd-mont-") as vp:
        content = wait_for_result(vp, monotonic() + 720.0)
        sys.stdout.buffer.write(content)
        _, errors = vp.stop(expect_ok=True)
        if errors:
            sys.stderr.buffer.write(errors)
    return 0


if __name__ == "__main__":
    sys.exit(main())
