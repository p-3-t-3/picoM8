#!/usr/bin/env python3
"""
bin2c.py — převede obraz ROM do C pole pro vestavěný fallback firmwaru.

Použití:
    python3 scripts/bin2c.py eprom.rom ondra_eprom > src/rom_eprom.c

Povolené jsou obrazy 2, 4, 8, 16 a 32 kB: 2-8 kB jsou EPROM Ondry (menší
obraz Ondra v rámci 8kB patice hardwarově zrcadlí), 16 a 32 kB monitory a
BIOSy ostatních strojů.
"""
import sys
import os

VALID_LENGTHS = (0x0800, 0x1000, 0x2000, 0x4000, 0x8000)


def main():
    if len(sys.argv) != 3:
        sys.stderr.write(__doc__)
        sys.exit(2)

    path, sym = sys.argv[1], sys.argv[2]
    with open(path, "rb") as f:
        data = f.read()

    if not data:
        sys.stderr.write("CHYBA: soubor je prazdny.\n")
        sys.exit(1)
    if len(data) not in VALID_LENGTHS:
        sys.stderr.write("CHYBA: obraz musi mit 2, 4, 8, 16 nebo 32 kB.\n")
        sys.exit(1)

    out = sys.stdout
    out.write("// AUTOGEN z %s (%d bajtu) pomoci scripts/bin2c.py\n"
              % (os.path.basename(path), len(data)))
    out.write("#include <stdint.h>\n\n")
    out.write("const uint8_t %s[%d] = {\n" % (sym, len(data)))
    for i in range(0, len(data), 16):
        chunk = data[i:i + 16]
        out.write("  " + ",".join("0x%02X" % b for b in chunk) + ",\n")
    out.write("};\n")
    out.write("const int %s_len = %d;\n" % (sym, len(data)))


if __name__ == "__main__":
    main()
