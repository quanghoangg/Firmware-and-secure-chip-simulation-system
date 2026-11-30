import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import monotonic

from uart_echo import read_until


PROMPT = b"sha256> "
BANNER = (b"SHA-256 UART terminal\r\n"
          b"Enter text (max 1024 bytes) and press Enter.\r\n" + PROMPT)


def expect(terminal, expected):
    match = read_until(terminal, re.compile(re.escape(expected)), monotonic() + 30)
    if match.string != expected:
        raise AssertionError(f"Expected {expected!r}, received {match.string!r}")


def send(terminal, data):
    if os.write(terminal, data) != len(data):
        raise AssertionError("Could not send the complete input")


def enter_line(terminal, text, newline=b"\r"):
    # Wait for echo between chunks to model typing without overrunning UART RX.
    for offset in range(0, len(text), 32):
        chunk = text[offset:offset + 32]
        send(terminal, chunk)
        expect(terminal, chunk)
    send(terminal, newline)
    digest = hashlib.sha256(text).hexdigest().encode("ascii")
    expect(terminal, b"\r\nSHA-256 = " + digest + b"\r\n" + PROMPT)


def main():
    with TemporaryDirectory(prefix="honhon-sha256-") as scratch:
        log = Path(scratch) / "uart0.log"
        with subprocess.Popen(
            [sys.argv[1], "--uart-log", str(log)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as vp:
            try:
                path = read_until(
                    vp.stdout.fileno(), re.compile(rb"UART uart0: (/dev/pts/\d+)\n"),
                    monotonic() + 10,
                ).group(1)
                terminal = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
                try:
                    expect(terminal, BANNER)
                    enter_line(terminal, b"")
                    enter_line(terminal, b"abc", b"\r\n")
                    enter_line(terminal, b"  hello world  ", b"\n")
                    enter_line(terminal, "Tiếng Việt".encode("utf-8"))
                    for length in (55, 56, 63, 64, 65, 1024):
                        enter_line(terminal, b"a" * length)

                    send(terminal, b"abcX\x7f\b\x1b[A\r")
                    digest = hashlib.sha256(b"ab").hexdigest().encode("ascii")
                    expect(terminal, b"abcX\b \b\b \b\r\nSHA-256 = "
                           + digest + b"\r\n" + PROMPT)

                    text = "Tiếng Việt".encode("utf-8")
                    send(terminal, text + b"\x7f\r")
                    digest = hashlib.sha256("Tiếng Việ".encode("utf-8")).hexdigest().encode("ascii")
                    expect(terminal, text + b"\b \b\r\nSHA-256 = "
                           + digest + b"\r\n" + PROMPT)

                    for _ in range(32):
                        send(terminal, b"x" * 32)
                        expect(terminal, b"x" * 32)
                    send(terminal, b"too long\r\n")
                    expect(terminal, b"\a\r\nERROR: line exceeds 1024 bytes. Try again.\r\n" + PROMPT)
                    enter_line(terminal, b"abc")
                finally:
                    os.close(terminal)
            finally:
                if vp.poll() is None:
                    vp.terminate()
                _, errors = vp.communicate(timeout=5)
                if errors:
                    sys.stderr.buffer.write(errors)
            if vp.returncode != 0:
                raise AssertionError(f"VP exited with code {vp.returncode}")


if __name__ == "__main__":
    main()
