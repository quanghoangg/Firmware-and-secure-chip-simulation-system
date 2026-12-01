from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import monotonic, sleep


EXPECTED_LOG = b"honhon AES-256-ECB smoke test\r\nAES test: PASS\r\n"


def main():
    with TemporaryDirectory(prefix="honhon-aes-") as scratch:
        log = Path(scratch) / "uart0.log"
        with subprocess.Popen(
            [sys.argv[1], "--uart-log", str(log)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as vp:
            try:
                deadline = monotonic() + 10
                while monotonic() < deadline:
                    if log.is_file():
                        actual = log.read_bytes()
                        if actual == EXPECTED_LOG:
                            break
                        if actual.endswith(b"AES test: FAIL\r\n"):
                            raise AssertionError(f"AES smoke test failed: {actual!r}")
                    if vp.poll() is not None:
                        raise AssertionError(f"VP exited early with code {vp.returncode}")
                    sleep(0.01)
                else:
                    actual = log.read_bytes() if log.is_file() else b""
                    raise AssertionError(
                        f"Timed out waiting for AES pass message; UART log: {actual!r}"
                    )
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
