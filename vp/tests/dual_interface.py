#!/usr/bin/env python3
"""Automated regression test for dual-interface (ISO 7816 + ISO 14443A) firmware."""

from __future__ import annotations

import sys

from vp_harness import parse_test_args, run_batch

EXPECTED_UART1_MARKER = "Dual-interface CCCD ready"

EXPECTED_READER_MARKERS = [
    "ISO7816 ATR -> 3B 00",
    "ISO7816 SELECT AID -> 90 00",
    "ISO7816 READ VERSION -> CA 01 90 00",
    "ISO7816 PASS",
    "ISO14443 REQA -> ATQA 04 00",
    "ISO14443 SELECT AID -> 90 00",
    "ISO14443 GET CHALLENGE ->",
    "ISO14443 ECHO_CHAIN -> 64 bytes echoed + 90 00",
    "ISO14443 WTX_TEST -> 4F 4B 90 00",
    "ISO14443 SELECT CL2 (7B) -> SAK 20",
    "ISO14443 PASS",
]


def main(argv: list[str] | None = None) -> int:
    vp_bin, fw_bin, is_secure = parse_test_args(
        "dual_interface", "Dual-interface ISO 7816 + ISO 14443A test on cccd-vp", argv
    )
    result = run_batch(
        vp_bin,
        fw_bin,
        extra_args=("--iso", "--nfc"),
        timeout=300.0,
        prefix="cccd-dual-if-",
    )

    if result.stdout:
        sys.stdout.write(result.stdout)
    if result.stderr:
        sys.stderr.write(result.stderr)

    if result.returncode != 0:
        raise AssertionError(
            f"cccd-vp exited with code {result.returncode}\nUART1 log:\n{result.uart1_log}"
        )
    if is_secure and "SECURE_BOOT_OK" not in result.uart1_log:
        raise AssertionError(
            f"Missing SECURE_BOOT_OK marker in UART1 log:\n{result.uart1_log}"
        )
    if EXPECTED_UART1_MARKER not in result.uart1_log:
        raise AssertionError(
            f"Missing UART1 banner {EXPECTED_UART1_MARKER!r}\nUART1 log:\n{result.uart1_log}"
        )
    for marker in EXPECTED_READER_MARKERS:
        if marker not in result.stdout:
            raise AssertionError(
                f"Missing expected reader log marker: {marker!r}\nReader stdout:\n{result.stdout}"
            )
    return 0


if __name__ == "__main__":
    sys.exit(main())
