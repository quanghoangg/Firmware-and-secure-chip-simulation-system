from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import monotonic, sleep

PASS_MARKER = b"MONTGOMERY PASS\r\n"
FAIL_MARKER = b"MONTGOMERY FAIL\r\n"


def wait_for_result(log_path: Path, vp: subprocess.Popen, deadline: float) -> bytes:
    while monotonic() < deadline:
        if log_path.is_file():
            content = log_path.read_bytes()
            if FAIL_MARKER in content:
                raise AssertionError(f"Montgomery self-test failed:\n{content.decode('utf-8', 'replace')}")
            if PASS_MARKER in content:
                return content
        if vp.poll() is not None:
            actual = log_path.read_bytes() if log_path.is_file() else b""
            raise AssertionError(
                f"VP exited early with code {vp.returncode}:\n{actual.decode('utf-8', 'replace')}"
            )
        sleep(0.05)
    actual = log_path.read_bytes() if log_path.is_file() else b""
    raise AssertionError(
        f"Timed out waiting for Montgomery self-test:\n{actual.decode('utf-8', 'replace')}"
    )


def main():
    with TemporaryDirectory(prefix="cccd-mont-") as scratch:
        log = Path(scratch) / "uart0.log"
        with subprocess.Popen(
            [sys.argv[1], "--uart-log", str(log)],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        ) as vp:
            try:
                content = wait_for_result(log, vp, monotonic() + 720)
                sys.stdout.buffer.write(content)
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
