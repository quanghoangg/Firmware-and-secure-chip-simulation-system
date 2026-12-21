#!/usr/bin/env python3
"""Automated regression test for ISO 7816 contact T=0 firmware on cccd-vp."""

from __future__ import annotations

import sys

from vp_harness import parse_test_args, run_batch

EXPECTED_UART1_MARKER = "ISO 7816 contact card ready."

EXPECTED_READER_MARKERS = [
    "ISO7816 ATR -> 3B 00",
    "ISO7816 READ before SELECT -> 69 85",
    "ISO7816 SELECT wrong length -> 67 00",
    "ISO7816 SELECT procedure byte -> A4",
    "ISO7816 SELECT AID -> 90 00",
    "ISO7816 READ VERSION -> CA 01 90 00",
    "ISO7816 PASS",
]


def main(argv: list[str] | None = None) -> int:
    vp_bin, fw_bin, is_secure = parse_test_args(
        "iso7816_contact", "ISO 7816 contact card test on cccd-vp", argv
    )
    result = run_batch(
        vp_bin, fw_bin, extra_args=("--iso",), timeout=300.0, prefix="cccd-iso7816-"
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
