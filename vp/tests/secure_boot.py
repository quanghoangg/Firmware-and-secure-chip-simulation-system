#!/usr/bin/env python3
"""Automated Secure Boot regression tests (Cold/Fast Boot and negative cases)."""

from __future__ import annotations

import hashlib
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import zlib

from vp_harness import VpProcess, parse_test_args, run_batch, wait_for_log

MANIFEST_OFFSET = 0xF800
VERIFIED_RECORD_OFFSET = MANIFEST_OFFSET + 0x80
FLASH_SIZE = 0x10000
EXIT_BOOT_FATAL = 3

VERIFIED_MAGIC0 = 0x56455249  # "VERI" LE
VERIFIED_MAGIC1 = 0x46494544  # "FIED" LE
VERIFIED_INV_MAGIC0 = (~VERIFIED_MAGIC0) & 0xFFFFFFFF
VERIFIED_FORMAT = 1

FW_BANNER = b"Hello from cccd\r\n"


def _pad_flash_image(image: bytes) -> bytearray:
    if len(image) > FLASH_SIZE:
        raise ValueError(f"Signed image exceeds flash size: {len(image)} > {FLASH_SIZE}")
    buf = bytearray(b"\xff" * FLASH_SIZE)
    buf[: len(image)] = image
    return buf


def _build_verified_record(image: bytes) -> bytes:
    magic, fmt, image_bytes, _ = struct.unpack_from("<4I", image, MANIFEST_OFFSET)
    if magic != 0x44434343 or fmt != 1:
        raise ValueError("Input firmware does not contain a valid Manifest v1 header")

    header = image[MANIFEST_OFFSET : MANIFEST_OFFSET + 16]
    digest_be = hashlib.sha256(image[:image_bytes] + header).digest()
    # Boot ROM stores SHA-256 digest words in little-endian word order (LSW first).
    digest_words_be = struct.unpack(">8I", digest_be)
    digest_words_le = tuple(reversed(digest_words_be))

    body = struct.pack(
        "<4I8II",
        VERIFIED_MAGIC0,
        VERIFIED_MAGIC1,
        VERIFIED_FORMAT,
        image_bytes,
        *digest_words_le,
        VERIFIED_INV_MAGIC0,
    )
    crc = zlib.crc32(body) & 0xFFFFFFFF
    return body + struct.pack("<I", crc)


def _assert_boot_rejected(label: str, vp_bin: Path, image: bytes, scratch: Path) -> None:
    fw_path = scratch / f"{label}.bin"
    fw_path.write_bytes(image)
    result = run_batch(vp_bin, fw_path, timeout=300.0, prefix=f"cccd-sb-{label}-")

    if result.returncode != EXIT_BOOT_FATAL:
        raise AssertionError(
            f"[{label}] Expected exit code {EXIT_BOOT_FATAL} (BOOT_CTRL FATAL_FAULT), "
            f"got {result.returncode}\nstderr:\n{result.stderr}\nUART1:\n{result.uart1_log}"
        )
    if "BOOT_CTRL FATAL_FAULT" not in result.stderr:
        raise AssertionError(f"[{label}] Missing BOOT_CTRL FATAL_FAULT in stderr:\n{result.stderr}")
    if "SECURE_BOOT_FAIL" not in result.uart1_log:
        raise AssertionError(f"[{label}] Missing SECURE_BOOT_FAIL in UART1:\n{result.uart1_log}")
    if FW_BANNER.decode("ascii") in result.uart1_log:
        raise AssertionError(f"[{label}] Unverified firmware executed!\nUART1:\n{result.uart1_log}")
    print(f"  [OK] {label}: rejected with SECURE_BOOT_FAIL + FATAL_FAULT", flush=True)


def _test_cold_and_fast_boot(vp_bin: Path, fw_bin: Path) -> None:
    with VpProcess(vp_bin, fw_bin, interactive_stdin=True, prefix="cccd-sb-valid-") as vp:
        deadline = monotonic() + 300.0
        vp.wait_pty("uart1", timeout=15.0)

        cold_log = wait_for_log(vp.uart1_log, FW_BANNER, deadline)
        if b"SECURE_BOOT_OK" not in cold_log:
            raise AssertionError(f"Missing SECURE_BOOT_OK on cold boot:\n{cold_log!r}")

        # Trigger reset inside the same VP session so the written Verified Record persists.
        assert vp.proc is not None and vp.proc.stdin is not None
        vp.proc.stdin.write(b"reset\n")
        vp.proc.stdin.flush()

        fast_deadline = monotonic() + 30.0
        wait_for_log(vp.uart1_log, b"SECURE_BOOT_FAST_OK", fast_deadline)
        while monotonic() < fast_deadline:
            tail = vp.uart1_log.read_bytes()[len(cold_log) :]
            if FW_BANNER in tail:
                break
            sleep(0.01)
        else:
            tail = vp.uart1_log.read_bytes()[len(cold_log) :]
            raise AssertionError(f"Firmware did not start after fast boot:\n{tail!r}")

        vp.stop(expect_ok=True)
    print("  [OK] cold_and_fast_boot: SECURE_BOOT_OK -> reset -> SECURE_BOOT_FAST_OK", flush=True)


def _test_negative_cases(vp_bin: Path, signed_image: bytes) -> None:
    with TemporaryDirectory(prefix="cccd-sb-neg-") as tmp_dir:
        scratch = Path(tmp_dir)

        # TC-BOOT-03: Flip 1 bit in ECDSA signature r[0].
        bad_sig = _pad_flash_image(signed_image)
        bad_sig[MANIFEST_OFFSET + 0x10] ^= 0x01
        _assert_boot_rejected("bad_signature", vp_bin, bytes(bad_sig), scratch)

        # TC-BOOT-04: Valid Verified Record present, then flip 1 bit in firmware code.
        tampered = _pad_flash_image(signed_image)
        record = _build_verified_record(signed_image)
        tampered[VERIFIED_RECORD_OFFSET : VERIFIED_RECORD_OFFSET + len(record)] = record
        tampered[0x0080] ^= 0x01
        _assert_boot_rejected("tampered_flash_fast_boot", vp_bin, bytes(tampered), scratch)

        # TC-BOOT-05a: Corrupted Manifest magic word.
        bad_magic = _pad_flash_image(signed_image)
        bad_magic[MANIFEST_OFFSET] ^= 0xFF
        _assert_boot_rejected("bad_manifest_magic", vp_bin, bytes(bad_magic), scratch)

        # TC-BOOT-05b: Manifest image_bytes exceeds manifest page boundary.
        bad_size = _pad_flash_image(signed_image)
        struct.pack_into("<I", bad_size, MANIFEST_OFFSET + 0x08, MANIFEST_OFFSET + 0x400)
        _assert_boot_rejected("bad_manifest_size", vp_bin, bytes(bad_size), scratch)


def main(argv: list[str] | None = None) -> int:
    vp_bin, fw_bin, is_secure = parse_test_args(
        "uart_echo", "Secure Boot positive & negative tests on cccd-vp", argv
    )
    if not is_secure:
        raise AssertionError("secure_boot.py requires a secure-boot VP and .signed.bin firmware")

    _test_cold_and_fast_boot(vp_bin, fw_bin)
    _test_negative_cases(vp_bin, fw_bin.read_bytes())
    return 0


if __name__ == "__main__":
    sys.exit(main())
