"""Generate the ROM contents linked into the VP executable."""

from pathlib import Path
import sys


def main():
    binary, source = map(Path, sys.argv[1:3])
    rom_size = int(sys.argv[3])
    data = binary.read_bytes()
    if not 0 < len(data) <= rom_size:
        raise SystemExit(f"Boot ROM image has {len(data)} bytes, expected 1 to {rom_size}")

    with source.open("w", encoding="ascii") as output:
        output.write('namespace {\nconstexpr unsigned int kBootRom[] = {\n')
        for offset in range(0, len(data), 4):
            word = int.from_bytes(data[offset:offset + 4], "little")
            output.write(f"    0x{word:08x}u,\n")
        output.write('''};
}  // namespace

extern "C" unsigned int cccd_boot_rom_word(unsigned int index) {
  return index < sizeof(kBootRom) / sizeof(kBootRom[0]) ? kBootRom[index] : 0;
}
''')


if __name__ == "__main__":
    main()
