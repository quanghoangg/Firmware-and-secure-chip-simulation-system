"""Build a CCCD ECDSA-P256 signed flash image and export its ROM public key."""

import argparse
from pathlib import Path
import struct
import subprocess


MAGIC = b"CCCD"
FORMAT_VERSION = 1
# DER SubjectPublicKeyInfo prefix for an uncompressed, named prime256v1 key.
P256_SPKI_PREFIX = bytes.fromhex("3059301306072a8648ce3d020106082a8648ce3d03010703420004")
P256_ORDER = 0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551


def run_openssl(openssl, *args, data=None):
    return subprocess.run([openssl, *args], input=data, stdout=subprocess.PIPE, check=True).stdout


def public_coordinates(openssl, key):
    der = run_openssl(
        openssl, "ec", "-in", key, "-pubout", "-conv_form", "uncompressed",
        "-param_enc", "named_curve", "-outform", "DER",
    )
    if not der.startswith(P256_SPKI_PREFIX) or len(der) != len(P256_SPKI_PREFIX) + 64:
        raise ValueError("Signing key must use the prime256v1 (P-256) curve")
    return der[len(P256_SPKI_PREFIX):]


def signature_words(der):
    # P-256 signatures are at most 72 bytes, so all DER lengths are short-form.
    if len(der) < 8 or der[0] != 0x30 or der[1] != len(der) - 2:
        raise ValueError("Invalid ECDSA signature sequence")
    offset = 2
    encoded = bytearray()
    for _ in range(2):
        if offset + 2 > len(der) or der[offset] != 0x02:
            raise ValueError("Invalid ECDSA signature integer")
        size = der[offset + 1]
        start = offset + 2
        offset = start + size
        number = der[start:offset]
        if not 1 <= size <= 33 or offset > len(der) or number[0] & 0x80:
            raise ValueError("Invalid ECDSA signature integer size or sign")
        value = int.from_bytes(number, "big")
        if not 0 < value < P256_ORDER:
            raise ValueError("ECDSA signature scalar out of range")
        encoded.extend(value.to_bytes(32, "little"))
    if offset != len(der):
        raise ValueError("Trailing data in ECDSA signature")
    return encoded


def write_public_key(output, coords):
    lines = ["#include <stdint.h>", ""]
    for name, data in (("kBootPublicX", coords[:32]), ("kBootPublicY", coords[32:])):
        words = struct.unpack("<8I", data[::-1])
        lines += [
            f"static const uint32_t {name}[8] = {{",
            "    " + ", ".join(f"0x{word:08x}u" for word in words[:4]) + ",",
            "    " + ", ".join(f"0x{word:08x}u" for word in words[4:]) + ",",
            "};",
        ]
    output.write_text("\n".join(lines) + "\n", encoding="ascii")


def sign_image(args):
    firmware = args.firmware.read_bytes()
    if not 0 <= args.entry_offset <= len(firmware) - 4 or args.entry_offset % 4:
        raise ValueError("Firmware must contain a word-aligned entry point")
    firmware += b"\xff" * (-len(firmware) % 4)
    if len(firmware) > args.manifest_offset:
        raise ValueError("Firmware overlaps reserved manifest page")
    header = struct.pack("<4sIII", MAGIC, FORMAT_VERSION, len(firmware), args.entry_offset)
    signature = run_openssl(
        args.openssl, "dgst", "-sha256", "-sign", args.key, data=firmware + header
    )
    image = firmware.ljust(args.manifest_offset, b"\xff") + header + signature_words(signature)
    args.output.write_bytes(image)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--openssl", default="openssl")
    modes = parser.add_subparsers(dest="mode", required=True)
    public = modes.add_parser("public-key", help="export C coordinates from a signing key")
    signer = modes.add_parser("sign", help="package a signed flash image")
    for mode in (public, signer):
        mode.add_argument("key", type=Path)
        if mode is signer:
            mode.add_argument("firmware", type=Path)
        mode.add_argument("output", type=Path)
    signer.add_argument("--manifest-offset", type=lambda value: int(value, 0), default=0xF800)
    signer.add_argument("--entry-offset", type=lambda value: int(value, 0), default=0x80)
    args = parser.parse_args()
    try:
        coords = public_coordinates(args.openssl, args.key)
        if args.mode == "public-key":
            write_public_key(args.output, coords)
        else:
            sign_image(args)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
