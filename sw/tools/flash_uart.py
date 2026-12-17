#!/usr/bin/env python3
"""Upload firmware images to CCCD over UART using CCCD UART Bootloader v1."""

from __future__ import annotations

import argparse
import errno
import os
import select
import struct
import sys
import termios
import time
import zlib

REQ_MAGIC = b"CCCD"
RSP_MAGIC = b"RSP!"
RSP_SIZE = 12

CMD_SYNC = 0x01
CMD_ERASE_PAGE = 0x02
CMD_WRITE_CHUNK = 0x03
CMD_BOOT = 0x04

CMD_NAMES = {
    CMD_SYNC: "SYNC",
    CMD_ERASE_PAGE: "ERASE_PAGE",
    CMD_WRITE_CHUNK: "WRITE_CHUNK",
    CMD_BOOT: "BOOT",
}

STATUS_OK = 0x00
STATUS_ERR_CRC = 0x01
STATUS_ERR_PARAM = 0x02
STATUS_ERR_FLASH = 0x03
STATUS_ERR_CMD = 0x04

STATUS_NAMES = {
    STATUS_OK: "OK",
    STATUS_ERR_CRC: "ERR_CRC",
    STATUS_ERR_PARAM: "ERR_PARAM",
    STATUS_ERR_FLASH: "ERR_FLASH",
    STATUS_ERR_CMD: "ERR_CMD",
}

MAX_CHUNK_SIZE = 256


def build_frame(cmd: int, addr: int = 0, data: bytes = b"") -> bytes:
    """Build a CCCD UART Bootloader v1 request frame."""
    body = struct.pack("<B3sII", cmd, b"\x00\x00\x00", addr, len(data)) + data
    crc = zlib.crc32(body) & 0xFFFFFFFF
    return REQ_MAGIC + body + struct.pack("<I", crc)


def configure_port(fd: int, baud: int) -> None:
    """Configure a serial device or PTY in raw 8N1 mode."""
    baud_const = getattr(termios, f"B{baud}", None)
    if baud_const is None:
        raise ValueError(f"Unsupported baud rate: {baud}")

    attrs = termios.tcgetattr(fd)
    # Input flags: disable break/parity/strip/CR-NL/XON-XOFF processing.
    attrs[0] &= ~(
        termios.IGNBRK
        | termios.BRKINT
        | termios.PARMRK
        | termios.ISTRIP
        | termios.INLCR
        | termios.IGNCR
        | termios.ICRNL
        | termios.IXON
        | termios.IXOFF
        | termios.IXANY
    )
    # Output flags: disable post-processing.
    attrs[1] &= ~termios.OPOST
    # Control flags: 8N1, local receiver, no hardware flow control.
    attrs[2] &= ~(termios.CSIZE | termios.PARENB | termios.CSTOPB)
    if hasattr(termios, "CRTSCTS"):
        attrs[2] &= ~termios.CRTSCTS
    attrs[2] |= termios.CS8 | termios.CREAD | termios.CLOCAL
    # Local flags: disable canonical mode, echo, signals, extensions.
    attrs[3] &= ~(
        termios.ECHO
        | termios.ECHONL
        | termios.ICANON
        | termios.ISIG
        | termios.IEXTEN
    )
    attrs[6][termios.VMIN] = 0
    attrs[6][termios.VTIME] = 0

    attrs_with_baud = list(attrs)
    attrs_with_baud[4] = baud_const
    attrs_with_baud[5] = baud_const
    try:
        termios.tcsetattr(fd, termios.TCSANOW, attrs_with_baud)
    except termios.error:
        # Some pseudo-terminals may reject baud changes; fall back to raw mode.
        termios.tcsetattr(fd, termios.TCSANOW, attrs)


class UartBootClient:
    """Client for the CCCD UART Bootloader v1 wire protocol."""

    def __init__(self, port: str, baud: int, timeout: float, retries: int) -> None:
        self.port = port
        self.baud = baud
        self.timeout = timeout
        self.retries = retries
        self.fd = -1
        self._rx_buf = bytearray()

    def __enter__(self) -> "UartBootClient":
        self.fd = os.open(self.port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            configure_port(self.fd, self.baud)
        except Exception:
            os.close(self.fd)
            self.fd = -1
            raise
        return self

    def __exit__(self, exc_type, exc, tb) -> None:
        if self.fd >= 0:
            os.close(self.fd)
            self.fd = -1

    def _write_all(self, data: bytes, timeout: float) -> None:
        deadline = time.monotonic() + timeout
        view = memoryview(data)
        while len(view) > 0:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError("Timed out writing to UART port")
            try:
                _, writable, _ = select.select([], [self.fd], [], remaining)
            except OSError as err:
                if err.errno == errno.EINTR:
                    continue
                raise
            if not writable:
                raise TimeoutError("Timed out writing to UART port")
            try:
                written = os.write(self.fd, view)
            except OSError as err:
                if err.errno in (errno.EAGAIN, errno.EWOULDBLOCK, errno.EINTR):
                    continue
                raise
            if written == 0:
                raise OSError("UART write returned 0 bytes")
            view = view[written:]

    def _read_response(self, expected_cmd: int, timeout: float) -> tuple[int, int, int]:
        deadline = time.monotonic() + timeout
        while True:
            while True:
                idx = self._rx_buf.find(RSP_MAGIC)
                if idx < 0:
                    # Keep up to 3 trailing bytes in case RSP! spans reads.
                    if len(self._rx_buf) > 3:
                        del self._rx_buf[:-3]
                    break
                if idx > 0:
                    del self._rx_buf[:idx]
                if len(self._rx_buf) < RSP_SIZE:
                    break
                frame = bytes(self._rx_buf[:RSP_SIZE])
                del self._rx_buf[:RSP_SIZE]
                status, resp_cmd, _reserved, info = struct.unpack(
                    "<BB2sI", frame[4:RSP_SIZE]
                )
                if resp_cmd == expected_cmd:
                    return status, resp_cmd, info
                print(
                    f"Warning: ignoring unexpected response for cmd 0x{resp_cmd:02x} "
                    f"(expected 0x{expected_cmd:02x})",
                    file=sys.stderr,
                )

            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError("Timed out waiting for bootloader response")
            try:
                readable, _, _ = select.select([self.fd], [], [], remaining)
            except OSError as err:
                if err.errno == errno.EINTR:
                    continue
                raise
            if not readable:
                raise TimeoutError("Timed out waiting for bootloader response")
            try:
                chunk = os.read(self.fd, 4096)
            except OSError as err:
                if err.errno in (errno.EAGAIN, errno.EWOULDBLOCK, errno.EINTR):
                    continue
                raise
            if not chunk:
                raise EOFError("UART port closed while waiting for response")
            self._rx_buf.extend(chunk)

    def send_command(
        self,
        cmd: int,
        addr: int = 0,
        data: bytes = b"",
        timeout: float | None = None,
    ) -> int:
        frame = build_frame(cmd, addr, data)
        cmd_name = CMD_NAMES.get(cmd, f"0x{cmd:02x}")
        max_attempts = max(1, self.retries + 1)
        cmd_timeout = self.timeout if timeout is None else timeout

        for attempt in range(1, max_attempts + 1):
            try:
                self._write_all(frame, cmd_timeout)
                status, _resp_cmd, info = self._read_response(cmd, cmd_timeout)
            except TimeoutError:
                if attempt < max_attempts:
                    print(
                        f"Warning: {cmd_name} (addr=0x{addr:08x}) timed out "
                        f"(attempt {attempt}/{max_attempts}), retrying...",
                        file=sys.stderr,
                    )
                    continue
                raise RuntimeError(
                    f"{cmd_name} (addr=0x{addr:08x}) timed out after {max_attempts} attempts"
                )

            if status == STATUS_OK:
                return info

            if status == STATUS_ERR_CRC:
                if attempt < max_attempts:
                    print(
                        f"Warning: {cmd_name} (addr=0x{addr:08x}) returned ERR_CRC "
                        f"(attempt {attempt}/{max_attempts}), retrying...",
                        file=sys.stderr,
                    )
                    continue
                raise RuntimeError(
                    f"{cmd_name} (addr=0x{addr:08x}) failed with ERR_CRC "
                    f"after {max_attempts} attempts"
                )

            status_name = STATUS_NAMES.get(status, f"0x{status:02x}")
            raise RuntimeError(
                f"{cmd_name} (addr=0x{addr:08x}) failed with status "
                f"{status_name} (0x{status:02x})"
            )

        raise RuntimeError(f"{cmd_name} failed")


def flash_image(client: UartBootClient, image_path: str) -> None:
    with open(image_path, "rb") as f:
        image = f.read()

    if len(image) % 4 != 0:
        image += b"\xff" * (4 - (len(image) % 4))

    start_time = time.monotonic()

    print(f"Connecting to bootloader on {client.port} ({client.baud} 8N1)...")
    info = client.send_command(CMD_SYNC, timeout=min(client.timeout, 5.0))
    page_size = (info >> 16) & 0xFFFF
    num_pages = info & 0xFFFF
    flash_size = page_size * num_pages
    if page_size == 0 or num_pages == 0 or (page_size % 4) != 0:
        raise RuntimeError(
            f"Invalid flash geometry from SYNC: page_size={page_size}, num_pages={num_pages}"
        )

    print(
        f"Synced: flash={flash_size} bytes ({num_pages} pages x {page_size} bytes), "
        f"image={len(image)} bytes"
    )

    if len(image) > flash_size:
        raise RuntimeError(
            f"Image size ({len(image)} bytes) exceeds target flash size ({flash_size} bytes)"
        )

    blank_page = b"\xff" * page_size
    plan: list[tuple[int, list[tuple[int, bytes]]]] = []
    total_bytes = 0

    for page in range(num_pages):
        page_addr = page * page_size
        raw = image[page_addr : page_addr + page_size]
        if len(raw) < page_size:
            page_data = raw + b"\xff" * (page_size - len(raw))
        else:
            page_data = raw

        if page_data == blank_page:
            continue

        chunks: list[tuple[int, bytes]] = []
        offset = 0
        while offset < page_size:
            chunk_len = min(MAX_CHUNK_SIZE, page_size - offset)
            chunk = page_data[offset : offset + chunk_len]
            # Trim leading/trailing erased 0xFFFFFFFF words within the chunk.
            lead = 0
            while lead + 4 <= len(chunk) and chunk[lead : lead + 4] == b"\xff\xff\xff\xff":
                lead += 4
            end = len(chunk)
            while end - 4 >= lead and chunk[end - 4 : end] == b"\xff\xff\xff\xff":
                end -= 4
            if end > lead:
                trimmed = chunk[lead:end]
                chunks.append((page_addr + offset + lead, trimmed))
                total_bytes += len(trimmed)
            offset += chunk_len
        plan.append((page_addr, chunks))

    is_tty = sys.stdout.isatty()
    total_pages = len(plan)
    pages_erased = 0
    bytes_written = 0

    def print_progress(page_idx: int) -> None:
        pct = 100 if total_bytes == 0 else (bytes_written * 100) // total_bytes
        bar_width = 24
        filled = (pct * bar_width) // 100
        bar = "#" * filled + "-" * (bar_width - filled)
        line = (
            f"Flashing: [{bar}] {pct:3d}% "
            f"({bytes_written}/{total_bytes} bytes, page {page_idx}/{total_pages})"
        )
        if is_tty:
            print(f"\r{line}", end="", flush=True)
        else:
            print(line, flush=True)

    print_progress(0)
    for page_idx, (page_addr, chunks) in enumerate(plan, start=1):
        client.send_command(CMD_ERASE_PAGE, addr=page_addr)
        pages_erased += 1
        print_progress(page_idx)

        for chunk_addr, trimmed in chunks:
            client.send_command(CMD_WRITE_CHUNK, addr=chunk_addr, data=trimmed)
            bytes_written += len(trimmed)
            print_progress(page_idx)

    if is_tty:
        print(flush=True)

    client.send_command(CMD_BOOT)
    elapsed = time.monotonic() - start_time
    print(
        f"Flash succeed: {pages_erased} pages erased, {bytes_written} bytes written "
        f"in {elapsed:.2f}s. Press 'reset' on VP (or chip) to boot."
    )


def parse_args(argv: list[str]) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Flash firmware to CCCD over UART (CCCD UART Bootloader v1)."
    )
    parser.add_argument(
        "--image", required=True, help="Path to firmware .bin or .signed.bin image"
    )
    parser.add_argument(
        "--port",
        default="",
        help="UART0 bootloader device path (falls back to CCCD_UART_PORT environment variable)",
    )
    parser.add_argument(
        "--baud", type=int, default=115200, help="UART baud rate (default: 115200)"
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=30.0,
        help="Per-command response timeout in seconds (default: 30.0)",
    )
    parser.add_argument(
        "--retries",
        type=int,
        default=5,
        help="Retries on timeout or ERR_CRC (default: 5)",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(sys.argv[1:] if argv is None else argv)

    port = args.port.strip() if args.port else os.environ.get("CCCD_UART_PORT", "").strip()
    if not port:
        print(
            "Error: no UART0 bootloader port specified.\n"
            "Provide the UART0 device (printed as 'UART uart0: /dev/pts/X' by VP) via --port or CCCD_UART_PORT:\n"
            "  Virtual Platform: cmake -E env CCCD_UART_PORT=/dev/pts/X cmake --build --preset build --target flash\n"
            "  Hardware board:   cmake -E env CCCD_UART_PORT=/dev/ttyUSB0 cmake --build --preset build --target flash",
            file=sys.stderr,
        )
        return 2

    if not os.path.isfile(args.image):
        print(f"Error: firmware image not found: {args.image}", file=sys.stderr)
        return 1

    try:
        with UartBootClient(port, args.baud, args.timeout, args.retries) as client:
            flash_image(client, args.image)
    except Exception as err:
        print(f"Error: {err}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
