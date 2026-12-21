#!/usr/bin/env python3
"""Automated regression test for UART1 echo firmware on cccd-vp."""

from __future__ import annotations

import os
import re
import sys
from time import monotonic

from vp_harness import VpProcess, parse_test_args, read_until, wait_for_log

BANNER = b"Hello from cccd\r\n"
PAYLOAD = b"UART echo on cccd!\r\x00\x80\xff"


def main(argv: list[str] | None = None) -> int:
    vp_bin, fw_bin, is_secure = parse_test_args(
        "uart_echo", "UART1 echo test on cccd-vp", argv
    )
    timeout = 60.0 if is_secure else 15.0

    with VpProcess(vp_bin, fw_bin, prefix="cccd-uart-") as vp:
        deadline = monotonic() + timeout
        vp.wait_pty("uart1", timeout=15.0)

        # UART1 output must reach the log before a terminal attaches.
        before = wait_for_log(vp.uart1_log, BANNER, deadline)
        if not before.endswith(BANNER):
            raise AssertionError(f"Expected UART1 log to end with {BANNER!r}, got {before!r}")

        with vp.open_pty("uart1") as terminal:
            read_until(terminal, re.compile(re.escape(BANNER)), deadline)
            if os.write(terminal, PAYLOAD) != len(PAYLOAD):
                raise AssertionError("Could not write the complete UART test payload")
            read_until(terminal, re.compile(re.escape(PAYLOAD)), deadline)
            wait_for_log(vp.uart1_log, before + PAYLOAD, deadline, exact=True)

        _, errors = vp.stop(expect_ok=True)
        if errors:
            sys.stderr.buffer.write(errors)
    return 0


if __name__ == "__main__":
    sys.exit(main())
