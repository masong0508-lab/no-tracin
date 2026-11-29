#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.0-or-later
# Boot-header sequence from devkitPro gbafix by Dark Fader, BlackThunder,
# WinterMute and Diegoisawesome. See THIRD_PARTY_NOTICES.md.
"""Fill the conventional GBA boot header and complement checksum.

The 156-byte boot identification sequence is the standard GBA header
sequence used by devkitPro gba-tools / gbafix (src/gbafix.c).
https://github.com/devkitPro/gba-tools/blob/master/src/gbafix.c
"""
import sys
from pathlib import Path

BOOT_LOGO = bytes.fromhex("""
24 FF AE 51 69 9A A2 21 3D 84 82 0A 84 E4 09 AD
11 24 8B 98 C0 81 7F 21 A3 52 BE 19 93 09 CE 20
10 46 4A 4A F8 27 31 EC 58 C7 E8 33 82 E3 CE BF
85 F4 DF 94 CE 4B 09 C1 94 56 8A C0 13 72 A7 FC
9F 84 4D 73 A3 CA 9A 61 58 97 A3 27 FC 03 98 76
23 1D C7 61 03 04 AE 56 BF 38 84 00 40 A7 0E FD
FF 52 FE 03 6F 95 30 F1 97 FB C0 85 60 D6 80 25
A9 63 BE 03 01 4E 38 E2 F9 A2 34 FF BB 3E 03 44
78 00 90 CB 88 11 3A 94 65 C0 7C 63 87 F0 3C AF
D6 25 E4 8B 38 0A AC 72 21 D4 F8 07
""")

def fix(rom):
    if len(rom) < 0xc0 or len(BOOT_LOGO) != 156:
        raise ValueError("not a complete GBA header")
    if int.from_bytes(rom[:4], "little") != 0xea00002e:
        raise ValueError("unexpected ARM entry branch")
    rom[4:0xa0] = BOOT_LOGO
    rom[0xb2] = 0x96
    rom[0xbd] = (-0x19 - sum(rom[0xa0:0xbd])) & 255
    while len(rom) % 4:
        rom.append(0)
    return rom

if __name__ == "__main__":
    path = Path(sys.argv[1])
    rom = fix(bytearray(path.read_bytes()))
    path.write_bytes(rom)
    print(f"{path}: {len(rom)} bytes, boot logo and complement 0x{rom[0xbd]:02X}")
