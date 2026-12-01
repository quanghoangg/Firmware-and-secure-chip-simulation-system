import os
from pathlib import Path
import re
import select
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import monotonic, sleep


PLAINTEXT = b"6bc1bee22e409f96e93d7e117393172a"
EXPECTED_CIPHERTEXT = b"Ciphertext: f3eed1bdb5d2a03c064b5a7e3db181f8\r\n"


def wait_for_pty(fd, deadline):
    output = bytearray()
    pattern = re.compile(rb"UART uart0: (/dev/pts/\d+)\n")
    while monotonic() < deadline:
        ready, _, _ = select.select([fd], [], [], max(0, deadline - monotonic()))
        if not ready:
            break
        chunk = os.read(fd, 4096)
        if not chunk:
            break
        output.extend(chunk)
        match = pattern.search(output)
        if match:
            return match.group(1).decode()
    raise AssertionError(f"VP did not report a UART PTY: {bytes(output)!r}")


def wait_for_log(path, expected, deadline):
    while monotonic() < deadline:
        if path.is_file() and expected in path.read_bytes():
            return
        sleep(0.01)
    actual = path.read_bytes() if path.is_file() else b""
    raise AssertionError(f"Did not find {expected!r} in UART log: {actual!r}")


def main():
    with TemporaryDirectory(prefix="honhon-aes-terminal-") as scratch:
        log = Path(scratch) / "uart0.log"
        with subprocess.Popen(
            [sys.argv[1], "--uart-log", str(log)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as vp:
            try:
                deadline = monotonic() + 75
                pty_path = wait_for_pty(vp.stdout.fileno(), deadline)
                wait_for_log(log, b"plaintext> ", deadline)
                terminal = os.open(
                    pty_path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK
                )
                try:
                    prompt = b"plaintext> "
                    for index, character in enumerate(PLAINTEXT, start=1):
                        if os.write(terminal, bytes([character])) != 1:
                            raise AssertionError("Could not send the plaintext block")
                        wait_for_log(log, prompt + PLAINTEXT[:index], deadline)
                    if os.write(terminal, b"\r") != 1:
                        raise AssertionError("Could not send the line terminator")
                    wait_for_log(log, EXPECTED_CIPHERTEXT, deadline)
                finally:
                    os.close(terminal)
            finally:
                if vp.poll() is None:
                    vp.terminate()
                _, errors = vp.communicate(timeout=3)
                if errors:
                    sys.stderr.buffer.write(errors)

            if vp.returncode != 0:
                raise AssertionError(f"VP exited with code {vp.returncode}")


if __name__ == "__main__":
    main()
