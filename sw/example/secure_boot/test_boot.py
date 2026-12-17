"""Exercise the Boot ROM against signed and modified flash images in the VP."""

from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time


MANIFEST_OFFSET = 0xF800
APP_BANNER = b"Hello from cccd\r\n"
BOOT_OK = b"SECURE_BOOT_OK\r\n"
BOOT_FAIL = b"SECURE_BOOT_FAIL\r\n"


def test_image(case, build, directory):
    signed = build / "uart_echo.signed.bin"
    payload = build / "uart_echo.bin"
    if case == "valid":
        return signed
    if case == "unsigned":
        return payload

    output = directory / "test.bin"
    if case == "wrong-key":
        key = directory / "wrong.pem"
        subprocess.run(
            ["openssl", "genpkey", "-algorithm", "EC", "-pkeyopt",
             "ec_paramgen_curve:prime256v1", "-out", key],
            check=True,
        )
        signer = Path(__file__).resolve().parents[2] / "tools" / "sign_fw.py"
        subprocess.run([sys.executable, signer, "sign", key, payload, output], check=True)
    else:
        image = bytearray(signed.read_bytes())
        if case == "manifest":
            # Change the length while keeping it aligned and inside the partition.
            size_offset = MANIFEST_OFFSET + 8
            size, = struct.unpack_from("<I", image, size_offset)
            struct.pack_into("<I", image, size_offset, size + 4)
        elif case == "signature":
            image[MANIFEST_OFFSET + 16] ^= 1
        elif case == "payload":
            image[0x80] ^= 1
        else:
            raise ValueError(f"Unknown test case {case}")
        output.write_bytes(image)
    return output


def main():
    vp, build = map(Path, sys.argv[1:3])
    case = sys.argv[3]
    with tempfile.TemporaryDirectory(prefix="cccd-secure-boot-") as scratch:
        directory = Path(scratch)
        image = test_image(case, build, directory)
        uart = directory / "uart.log"
        args = [vp, "--flash", image, "--uart-log", uart]
        with subprocess.Popen(args) as sim:
            try:
                deadline = time.monotonic() + 130
                output = b""
                while time.monotonic() < deadline and sim.poll() is None:
                    if uart.exists():
                        output = uart.read_bytes()
                    if case == "valid" and BOOT_OK in output and APP_BANNER in output:
                        return
                    if case != "valid" and BOOT_FAIL in output and APP_BANNER not in output:
                        return
                    if BOOT_FAIL in output or (case != "valid" and BOOT_OK in output):
                        break
                    time.sleep(0.05)
                raise AssertionError(f"{case}: unexpected UART log {output!r}")
            finally:
                if sim.poll() is None:
                    sim.terminate()
                    sim.wait(timeout=5)


if __name__ == "__main__":
    main()
