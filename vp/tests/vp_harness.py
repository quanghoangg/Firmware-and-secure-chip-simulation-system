"""Shared harness for running cccd-vp regression tests."""

from __future__ import annotations

import argparse
from contextlib import contextmanager
from dataclasses import dataclass
import os
from pathlib import Path
import re
import select
import subprocess
from tempfile import TemporaryDirectory
from time import monotonic, sleep

REPO_ROOT = Path(__file__).resolve().parents[2]
_PTY_PATTERN = re.compile(rb"UART (uart\d+): (/dev/pts/\d+)\n")


@dataclass(frozen=True)
class BatchResult:
    returncode: int
    stdout: str
    stderr: str
    uart0_log: str
    uart1_log: str


def vp_binary(secure_boot: bool = False) -> Path:
    vp_dir = REPO_ROOT / "vp"
    if not secure_boot:
        return vp_dir / "build" / "cccd-vp"
    preset_bin = vp_dir / "build" / "secure-boot" / "cccd-vp"
    alt_bin = vp_dir / "build-secure-boot" / "cccd-vp"
    if not preset_bin.is_file() and alt_bin.is_file():
        return alt_bin
    return preset_bin


def firmware_binary(example: str, secure_boot: bool = False) -> Path:
    sub = Path("build/secure-boot/sw") if secure_boot else Path("build/sw")
    suffix = ".signed.bin" if secure_boot else ".bin"
    return REPO_ROOT / "sw" / "example" / example / sub / f"{example}{suffix}"


def _cmake_build(project_dir: Path, secure_boot: bool, target: str | None = None) -> None:
    cfg_preset = "ninja-secure-boot" if secure_boot else "ninja"
    bld_preset = "build-secure-boot" if secure_boot else "build"
    build_dir = project_dir / ("build/secure-boot" if secure_boot else "build")
    if not (build_dir / "CMakeCache.txt").is_file():
        subprocess.run(["cmake", "--preset", cfg_preset], cwd=project_dir, check=True)
    cmd = ["cmake", "--build", "--preset", bld_preset]
    if target is not None:
        cmd.extend(["--target", target])
    subprocess.run(cmd, cwd=project_dir, check=True)


def ensure_vp_built(secure_boot: bool = False, rebuild: bool = False) -> Path:
    binary = vp_binary(secure_boot)
    if rebuild or not binary.is_file():
        _cmake_build(REPO_ROOT / "vp", secure_boot, target="cccd-vp")
        binary = vp_binary(secure_boot)
    if not binary.is_file():
        raise FileNotFoundError(f"VP binary not found: {binary}")
    return binary


def ensure_firmware_built(example: str, secure_boot: bool = False, rebuild: bool = False) -> Path:
    binary = firmware_binary(example, secure_boot)
    if rebuild or not binary.is_file():
        _cmake_build(REPO_ROOT / "sw" / "example" / example, secure_boot)
    if not binary.is_file():
        raise FileNotFoundError(f"Firmware binary not found: {binary}")
    return binary


def parse_test_args(
    default_example: str, description: str, argv: list[str] | None = None
) -> tuple[Path, Path, bool]:
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("vp_pos", nargs="?", help="Optional path to cccd-vp binary")
    parser.add_argument("fw_pos", nargs="?", help="Optional path to firmware .bin/.signed.bin")
    parser.add_argument("--vp", dest="vp_opt", help="Path to cccd-vp binary")
    parser.add_argument("--firmware", dest="fw_opt", help="Path to firmware .bin/.signed.bin")
    parser.add_argument("--secure-boot", action="store_true", help="Use secure-boot presets/outputs")
    args = parser.parse_args(argv)

    vp_arg = args.vp_opt or args.vp_pos
    fw_arg = args.fw_opt or args.fw_pos
    vp_path = Path(vp_arg) if vp_arg else vp_binary(args.secure_boot)
    fw_path = Path(fw_arg) if fw_arg else firmware_binary(default_example, args.secure_boot)
    is_secure = args.secure_boot or fw_path.name.endswith(".signed.bin")

    if not vp_path.is_file():
        raise FileNotFoundError(f"VP binary not found: {vp_path}")
    if not fw_path.is_file():
        raise FileNotFoundError(f"Firmware binary not found: {fw_path}")
    return vp_path, fw_path, is_secure


def read_until(fd: int, pattern: re.Pattern[bytes], deadline: float) -> re.Match[bytes]:
    output = bytearray()
    while monotonic() < deadline:
        ready, _, _ = select.select([fd], [], [], max(0.0, deadline - monotonic()))
        if not ready:
            break
        chunk = os.read(fd, 4096)
        if not chunk:
            break
        output.extend(chunk)
        match = pattern.search(output)
        if match:
            return match
    raise AssertionError(f"Expected {pattern.pattern!r}, received {bytes(output)!r}")


def wait_for_log(path: Path, expected: bytes, deadline: float, exact: bool = False) -> bytes:
    while monotonic() < deadline:
        if path.is_file():
            content = path.read_bytes()
            if (content == expected) if exact else (expected in content):
                return content
        sleep(0.01)
    actual = path.read_bytes() if path.is_file() else b""
    raise AssertionError(f"Timed out waiting for {expected!r} in UART log: {actual!r}")


def _terminate_proc(proc: subprocess.Popen[bytes], timeout: float = 5.0) -> tuple[bytes, bytes]:
    if proc.poll() is None:
        proc.terminate()
    try:
        return proc.communicate(timeout=timeout)
    except subprocess.TimeoutExpired:
        proc.kill()
        return proc.communicate(timeout=5.0)


class VpProcess:
    """Managed cccd-vp child process with isolated UART logs and clean teardown."""

    def __init__(
        self,
        vp_bin: Path,
        fw_bin: Path,
        *,
        extra_args: tuple[str, ...] = (),
        interactive_stdin: bool = False,
        prefix: str = "cccd-vp-",
    ) -> None:
        self._vp_bin = vp_bin
        self._fw_bin = fw_bin
        self._extra_args = extra_args
        self._interactive_stdin = interactive_stdin
        self._prefix = prefix
        self._scratch: TemporaryDirectory[str] | None = None
        self.uart0_log = Path()
        self.uart1_log = Path()
        self.proc: subprocess.Popen[bytes] | None = None
        self.ptys: dict[str, bytes] = {}
        self._stdout_buf = bytearray()
        self._stopped = False

    def __enter__(self) -> VpProcess:
        self._scratch = TemporaryDirectory(prefix=self._prefix)
        scratch = Path(self._scratch.name)
        self.uart0_log = scratch / "uart0.log"
        self.uart1_log = scratch / "uart1.log"
        cmd = [
            str(self._vp_bin),
            "--run",
            "--flash",
            str(self._fw_bin),
            *self._extra_args,
            "--uart0-log",
            str(self.uart0_log),
            "--uart-log",
            str(self.uart1_log),
        ]
        self.proc = subprocess.Popen(
            cmd,
            stdin=subprocess.PIPE if self._interactive_stdin else subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        return self

    def wait_pty(self, uart: str = "uart1", timeout: float = 15.0) -> bytes:
        assert self.proc is not None and self.proc.stdout is not None
        deadline = monotonic() + timeout
        fd = self.proc.stdout.fileno()
        while uart not in self.ptys and monotonic() < deadline:
            ready, _, _ = select.select([fd], [], [], max(0.0, deadline - monotonic()))
            if not ready:
                break
            chunk = os.read(fd, 4096)
            if not chunk:
                break
            self._stdout_buf.extend(chunk)
            for match in _PTY_PATTERN.finditer(self._stdout_buf):
                self.ptys[match.group(1).decode("ascii")] = match.group(2)
        if uart not in self.ptys:
            raise AssertionError(
                f"Did not receive PTY for {uart}; stdout so far: {bytes(self._stdout_buf)!r}"
            )
        return self.ptys[uart]

    @contextmanager
    def open_pty(self, uart: str = "uart1", timeout: float = 15.0):
        pty_path = self.wait_pty(uart=uart, timeout=timeout)
        fd = os.open(pty_path, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            yield fd
        finally:
            os.close(fd)

    def stop(self, expect_ok: bool = True, timeout: float = 5.0) -> tuple[bytes, bytes]:
        if self._stopped or self.proc is None:
            return b"", b""
        self._stopped = True
        stdout, stderr = _terminate_proc(self.proc, timeout=timeout)
        if expect_ok and self.proc.returncode != 0:
            raise AssertionError(
                f"cccd-vp exited with code {self.proc.returncode}\n"
                f"stderr: {stderr.decode('utf-8', 'replace')}"
            )
        return stdout, stderr

    def __exit__(self, exc_type, exc, tb) -> None:
        try:
            if not self._stopped and self.proc is not None:
                _terminate_proc(self.proc)
                self._stopped = True
        finally:
            if self._scratch is not None:
                self._scratch.cleanup()


def run_batch(
    vp_bin: Path,
    fw_bin: Path,
    *,
    extra_args: tuple[str, ...] = (),
    timeout: float = 300.0,
    prefix: str = "cccd-vp-",
) -> BatchResult:
    with VpProcess(vp_bin, fw_bin, extra_args=extra_args, prefix=prefix) as vp:
        assert vp.proc is not None
        try:
            stdout_b, stderr_b = vp.proc.communicate(timeout=timeout)
            vp._stopped = True
        except subprocess.TimeoutExpired as err:
            out_tail, err_tail = _terminate_proc(vp.proc)
            vp._stopped = True
            uart1 = vp.uart1_log.read_text("utf-8", errors="replace") if vp.uart1_log.is_file() else ""
            raise AssertionError(
                f"cccd-vp timed out after {timeout:.0f}s\n"
                f"stdout:\n{(err.stdout or b'').decode('utf-8', 'replace')}{out_tail.decode('utf-8', 'replace')}\n"
                f"stderr:\n{(err.stderr or b'').decode('utf-8', 'replace')}{err_tail.decode('utf-8', 'replace')}\n"
                f"UART1 log:\n{uart1}"
            ) from err

        uart0 = vp.uart0_log.read_text("utf-8", errors="replace") if vp.uart0_log.is_file() else ""
        uart1 = vp.uart1_log.read_text("utf-8", errors="replace") if vp.uart1_log.is_file() else ""
        return BatchResult(
            returncode=vp.proc.returncode,
            stdout=stdout_b.decode("utf-8", errors="replace"),
            stderr=stderr_b.decode("utf-8", errors="replace"),
            uart0_log=uart0,
            uart1_log=uart1,
        )
