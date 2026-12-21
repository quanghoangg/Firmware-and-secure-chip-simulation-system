#!/usr/bin/env python3
"""Automated regression test for interactive SHA-256 UART1 firmware on cccd-vp."""

from __future__ import annotations

import hashlib
import os
import re
import sys
from time import monotonic

from vp_harness import VpProcess, parse_test_args, read_until

PROMPT = b"sha256> "
BANNER = (
    b"SHA-256 UART terminal\r\n"
    b"Enter text (max 1024 bytes) and press Enter.\r\n" + PROMPT
)


def expect(terminal: int, expected: bytes, *, exact: bool = True, timeout: float = 30.0) -> None:
    match = read_until(terminal, re.compile(re.escape(expected)), monotonic() + timeout)
    if exact and match.string != expected:
        raise AssertionError(f"Expected {expected!r}, received {match.string!r}")


def send(terminal: int, data: bytes) -> None:
    if os.write(terminal, data) != len(data):
        raise AssertionError("Could not send the complete input")


def enter_line(terminal: int, text: bytes, newline: bytes = b"\r") -> None:
    # Wait for echo between chunks to model typing without overrunning UART RX.
    for offset in range(0, len(text), 32):
        chunk = text[offset : offset + 32]
        send(terminal, chunk)
        expect(terminal, chunk)
    send(terminal, newline)
    digest = hashlib.sha256(text).hexdigest().encode("ascii")
    expect(terminal, b"\r\nSHA-256 = " + digest + b"\r\n" + PROMPT)


def main(argv: list[str] | None = None) -> int:
    vp_bin, fw_bin, is_secure = parse_test_args(
        "sha256", "SHA-256 UART1 terminal test on cccd-vp", argv
    )
    banner_timeout = 90.0 if is_secure else 30.0

    with VpProcess(vp_bin, fw_bin, prefix="cccd-sha256-") as vp:
        with vp.open_pty("uart1", timeout=15.0) as terminal:
            # Boot ROM logs a status prefix before the application banner.
            expect(terminal, BANNER, exact=False, timeout=banner_timeout)
            enter_line(terminal, b"")
            enter_line(terminal, b"abc", b"\r\n")
            enter_line(terminal, b"  hello world  ", b"\n")
            enter_line(terminal, "Tiếng Việt".encode("utf-8"))
            for length in (55, 56, 63, 64, 65, 1024):
                enter_line(terminal, b"a" * length)

            send(terminal, b"abcX\x7f\b\x1b[A\r")
            digest = hashlib.sha256(b"ab").hexdigest().encode("ascii")
            expect(terminal, b"abcX\b \b\b \b\r\nSHA-256 = " + digest + b"\r\n" + PROMPT)

            text = "Tiếng Việt".encode("utf-8")
            send(terminal, text + b"\x7f\r")
            digest = hashlib.sha256("Tiếng Việ".encode("utf-8")).hexdigest().encode("ascii")
            expect(terminal, text + b"\b \b\r\nSHA-256 = " + digest + b"\r\n" + PROMPT)

            for _ in range(32):
                send(terminal, b"x" * 32)
                expect(terminal, b"x" * 32)
            send(terminal, b"too long\r\n")
            expect(terminal, b"\a\r\nERROR: line exceeds 1024 bytes. Try again.\r\n" + PROMPT)
            enter_line(terminal, b"abc")

        _, errors = vp.stop(expect_ok=True)
        if errors:
            sys.stderr.buffer.write(errors)
    return 0


if __name__ == "__main__":
    sys.exit(main())
