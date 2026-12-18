#!/usr/bin/env python3
"""Automated regression test for ISO 14443A contactless firmware on cccd-vp."""

from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory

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


def main() -> int:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <cccd-vp> <iso14443_contactless.bin>", file=sys.stderr)
        return 2

    vp_bin = sys.argv[1]
    fw_bin = sys.argv[2]

    with TemporaryDirectory(prefix="cccd-iso14443-") as scratch:
        uart0_log = Path(scratch) / "uart0.log"
        uart1_log = Path(scratch) / "uart1.log"
        proc = subprocess.run(
            [
                vp_bin,
                "--run",
                "--flash",
                fw_bin,
                "--nfc",
                "--uart0-log",
                str(uart0_log),
                "--uart-log",
                str(uart1_log),
            ],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            timeout=300,
        )

        if proc.stdout:
            sys.stdout.write(proc.stdout)
        if proc.stderr:
            sys.stderr.write(proc.stderr)

        uart1_text = uart1_log.read_text("utf-8", errors="replace") if uart1_log.is_file() else ""
        if proc.returncode != 0:
            raise AssertionError(
                f"cccd-vp exited with code {proc.returncode}\nUART1 log:\n{uart1_text}"
            )

        if EXPECTED_UART1_MARKER not in uart1_text:
            raise AssertionError(
                f"Missing UART1 banner {EXPECTED_UART1_MARKER!r}\nUART1 log:\n{uart1_text}"
            )

        for marker in EXPECTED_READER_MARKERS:
            if marker not in proc.stdout:
                raise AssertionError(
                    f"Missing expected reader log marker: {marker!r}\n"
                    f"Reader stdout:\n{proc.stdout}"
                )

    return 0


if __name__ == "__main__":
    sys.exit(main())
