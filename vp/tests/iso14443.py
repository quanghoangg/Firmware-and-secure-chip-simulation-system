#!/usr/bin/env python3
"""Automated regression test for ISO 14443A contactless firmware on cccd-vp."""

from __future__ import annotations

import re
import sys

from vp_harness import parse_test_args, run_batch

EXPECTED_UART1_MARKER = "ISO 14443A contactless card ready."

EXPECTED_READER_MARKERS = [
    "ISO14443 REQA -> ATQA 04 00",
    "ISO14443 ANTICOLL CL1 (NVB=0x25)",
    "ISO14443 ANTICOLL CL1 (NVB=0x20) -> 43 43 43 44 07",
    "ISO14443 SELECT CL1 -> SAK 20",
    "ISO14443 RATS -> ATS",
    "ISO14443 PPS -> D0",
    "ISO14443 SELECT AID -> 90 00",
    "ISO14443 CRC_ERROR -> PICC stayed silent",
    "ISO14443 R(NAK) retry -> 01 90 00",
    "ISO14443 GET CHALLENGE ->",
    "ISO14443 ECHO_CHAIN -> 64 bytes echoed + 90 00",
    "ISO14443 WTX_TEST -> 4F 4B 90 00",
    "ISO14443 SWITCH_UID7 -> 90 00",
    "ISO14443 S(DESELECT) -> C2",
    "ISO14443 HALT REQA -> PICC stayed silent in HALT",
    "ISO14443 WUPA (7B UID) -> ATQA 44 00",
    "ISO14443 ANTICOLL CL1 (7B) -> 88 04 11 22 BF",
    "ISO14443 SELECT CL1 (7B) -> SAK 04",
    "ISO14443 ANTICOLL CL2 (7B) -> 33 44 55 66 44",
    "ISO14443 SELECT CL2 (7B) -> SAK 20",
    "ISO14443 HLTA REQA -> PICC stayed silent in HALT",
    "ISO14443 PASS",
]

# Layer 3 frames must meet ISO/IEC 14443-3 exact FDT: 1172 (last bit 0) or 1236 (last bit 1).
LAYER3_EXACT_FDT_CHECKS = [
    ("REQA", re.compile(r"ISO14443 REQA -> ATQA 04 00 \(FDT=(\d+) cycles"), 1172),
    ("ANTICOLL CL1 (NVB=0x20)", re.compile(r"ISO14443 ANTICOLL CL1 \(NVB=0x20\) -> .* \(FDT=(\d+) cycles\)"), 1172),
    ("SELECT CL1", re.compile(r"ISO14443 SELECT CL1 -> SAK 20 \(FDT=(\d+) cycles\)"), 1172),
    ("WUPA (7B UID)", re.compile(r"ISO14443 WUPA \(7B UID\) -> ATQA 44 00 \(FDT=(\d+) cycles\)"), 1236),
]
FDT_TOLERANCE_CYCLES = 2


def _verify_layer3_fdt(stdout: str) -> None:
    for label, pattern, expected_fdt in LAYER3_EXACT_FDT_CHECKS:
        match = pattern.search(stdout)
        if not match:
            raise AssertionError(f"Missing FDT measurement for {label} in stdout:\n{stdout}")
        actual_fdt = int(match.group(1))
        if abs(actual_fdt - expected_fdt) > FDT_TOLERANCE_CYCLES:
            raise AssertionError(
                f"{label} FDT out of spec: got {actual_fdt} cycles, "
                f"expected {expected_fdt} +/- {FDT_TOLERANCE_CYCLES}"
            )


def main(argv: list[str] | None = None) -> int:
    vp_bin, fw_bin, is_secure = parse_test_args(
        "iso14443_contactless", "ISO 14443A contactless test on cccd-vp", argv
    )
    result = run_batch(
        vp_bin, fw_bin, extra_args=("--nfc",), timeout=300.0, prefix="cccd-iso14443-"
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
    _verify_layer3_fdt(result.stdout)
    return 0


if __name__ == "__main__":
    sys.exit(main())
