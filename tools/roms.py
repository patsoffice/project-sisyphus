#!/usr/bin/env python3
"""Stage Marble Madness ROMs for analysis, de-banked.

Reads MAME's marble.zip and atarisy1.zip in place (dumps never enter
the repo), CRC-checks every chip against the driver values, and writes
analysis-ready big-endian images to atari-assets/ (gitignored):
program.bin (128KB flat program), slapstic.bin (32KB with all four
chip-103 banks laid out flat), and marble_program.bin (the unified
0x88000 Ghidra image: BIOS at 0x00000, cart at 0x10000, Slapstic at
0x80000, gaps zero-filled). Everything this script produces is
regenerable; only this script is committed.

Usage:
    python3 tools/roms.py [--mame-roms DIR] [--out DIR]
"""

import argparse
import os
import struct
import sys
import zipfile
import zlib

# (chip, crc32) in bus order: even chip holds the high byte of each
# word, odd chip the low byte. Pairs map to $10000, $18000, $20000,
# $28000, per the MAME marble driver (ROM_START(marble)).
PAIRS = [
    (("136033.623", 0x284ED2E9), ("136033.624", 0xD541B021)),
    (("136033.625", 0x563755C7), ("136033.626", 0x860FEEB3)),
    (("136033.627", 0xD1DBD439), ("136033.628", 0x957D6801)),
    (("136033.229", 0xC81D5C14), ("136033.630", 0x687A09F7)),
]
CHIP_SIZE = 0x4000
BASE = 0x10000

# The cartridge's four EMPTY program sockets, 17D/18D/17E/18E, which
# docs/cartridge-expansion.md confirms are wired and decoded - MAME
# maps $000000-$07FFFF as ROM outright. Atari never stuffed them on
# Marble; these names continue the sequence past .630, which is what
# Indiana Jones does with its own 17 pair (136036.456/457 at
# $30000/$30001, 16KB, unsuffixed).
#
# NO CRCs, deliberately: these hold OUR code, so there is nothing to
# check them against, exactly as for the eight program chips above.
#
# Used only by the substitution set, never by the normal romset: a
# routine built into this window can be called by the genuine ROM
# through a patched call site, which validates the port against the
# real game one function at a time. See rom3.ld.
ROM3_PAIRS = [
    (("136033.631", None), ("136033.632", None)),
    (("136033.633", None), ("136033.634", None)),
]
ROM3_BASE = 0x30000

# 32KB PARTS AND 128KB, WITH OP3 AT 256. Pin 27 is /PGM or NC on a 16KB
# part and A14 on a 32KB one, so the jumper that used to strap MA15
# there to SPLIT this window between the two pairs now feeds a part
# address line instead: one pair covers 64KB, and the two pairs cover
# $30000-$4FFFF. marble2/3 ships that way already, 4x 32KB with one
# pair per window.
#
# IT IS THE SOCKETS THAT HOLD 128KB AND NOT A STOCK CARTRIDGE THAT
# REACHES IT. The Marble edge carries MA1-MA15, fifteen lines, which is
# 32K words whatever is in the sockets, and nothing on the cartridge
# selects between the pairs; $40000 aliases ROM0 on the real decode
# besides. phosphor has no window decode at all, which is what makes
# this layout work under the gates. docs/cartridge-expansion.md has the
# whole argument and rom3.ld names everything that moves together: this
# constant, add_rom3's pair base, and MARBLE_EXT_PROGRAM_ROM in
# phosphor's marblemadness.rs.
ROM3_CHIP_SIZE = 0x8000
ROM3_SIZE = 0x20000
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Slapstic-banked ROM: one 32KB image, four 8KB banks. Chip 103 boots
# to bank 3, and the $080000-$081FFF window mirrors each bank across
# $080000-$087FFF (MAME atarisy1.cpp, slapstic.cpp).
SLAP_EVEN = ("136033.107", 0xF3B8745B)
SLAP_ODD = ("136033.108", 0xE51EECAA)
SLAP_BANK_SIZE = 0x2000
SLAP_START_BANK = 3

# The driver's full marble.zip entry list (name, size, CRC32),
# from `mame -listxml marble`: the eight program chips plus
# every entry cartrom.py copies. cartrom.py verifies each entry
# it copies against this table, so a wrong or tampered set
# aborts instead of building a bad romset. Program chips carry
# crc None: the build replaces them with our image, whose CRCs
# are ours by design, so there is nothing to check them against.
# Parent BIOS entries (136032.*) may live in marble.zip, as in
# merged sets, or in atarisy1.zip; cartrom.py takes them from
# marble.zip first and falls back to the parent file.
MARBLE_ZIP = (
    ("136032.205.l13", 16384, 0x88D0BE26),
    ("136032.206.l12", 16384, 0x3C79EF05),
    ("136032.105.l13", 16384, 0x79021D3C),
    ("136032.106.l12", 16384, 0x76EE86C4),
    ("136032.114.j11", 16384, 0x195C54AD),
    ("136032.115.j10", 16384, 0x7275B4DC),
    ("136032.104.f5", 8192, 0x7A29DC07),
    ("136032.107.b2", 8192, 0x7A29DC07),
    ("136032.101.e3", 256, 0x7E84972A),
    ("136032.102.e5", 256, 0xEBF1E0AE),
    ("136032.103.f7", 235, 0x92D6A0B4),
    ("136033.623", 16384, None),
    ("136033.624", 16384, None),
    ("136033.625", 16384, None),
    ("136033.626", 16384, None),
    ("136033.627", 16384, None),
    ("136033.628", 16384, None),
    ("136033.229", 16384, None),
    ("136033.630", 16384, None),
    ("136033.107", 16384, 0xF3B8745B),
    ("136033.108", 16384, 0xE51EECAA),
    ("136033.421", 16384, 0x78153DC3),
    ("136033.422", 16384, 0x2E66300E),
    ("136033.137", 16384, 0x7A45F5C1),
    ("136033.138", 16384, 0x7E954A88),
    ("136033.139", 16384, 0x1EB1BB5F),
    ("136033.140", 16384, 0x8A82467B),
    ("136033.141", 16384, 0x52448965),
    ("136033.142", 16384, 0xB4A70E4F),
    ("136033.143", 16384, 0x7156E449),
    ("136033.144", 16384, 0x4C3E4C79),
    ("136033.145", 16384, 0x9062BE7F),
    ("136033.146", 16384, 0x14566DCA),
    ("136033.149", 16384, 0xB6658F06),
    ("136033.151", 16384, 0x84EE1C80),
    ("136033.153", 16384, 0xDAA02926),
    ("136033.118", 512, 0x2101B0ED),
    ("136033.119", 512, 0x19F6E767),
)

# Motherboard BIOS (TTL rev 2) from the parent atarisy1 set, for the
# unified image only. The cartridge never carries these.
BIOS_EVEN = ("136032.205.l13", 0x88D0BE26)
BIOS_ODD = ("136032.206.l12", 0x3C79EF05)

# Unified Ghidra image: 0x88000 bytes, zero-filled gaps.
FULL_SIZE = 0x88000
FULL_NAME = "marble_program.bin"

# Interleaved program image: four pairs of 0x4000 chips.
PROGRAM_SIZE = 0x20000
# Interleaved Slapstic image: two 0x4000 chips.
SLAP_SIZE = 0x8000


def load_chip(archive, name, want_crc):
    try:
        with archive.open(name) as f:
            data = f.read()
    except KeyError:
        sys.exit(f"roms: FAIL: marble.zip has no {name}")
    if len(data) != CHIP_SIZE:
        sys.exit(f"roms: FAIL: {name} is {len(data)} bytes, want {CHIP_SIZE}")
    got = zlib.crc32(data) & 0xFFFFFFFF
    if got != want_crc:
        sys.exit(f"roms: FAIL: {name} CRC {got:08X} != {want_crc:08X}")
    print(f"roms: ok {name} ({len(data)} bytes, CRC {got:08X})")
    return data


def parse_args():
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--mame-roms", default=os.path.expanduser("~/ws/mame-runtime/roms")
    )
    parser.add_argument("--out", default=os.path.join(REPO, "atari-assets"))
    parser.add_argument(
        "--bios-zip",
        default=None,
        help="atarisy1.zip path (defaults to <mame-roms>/atarisy1.zip)",
    )
    return parser.parse_args()


def open_archive(path, what):
    try:
        return zipfile.ZipFile(path)
    except (OSError, zipfile.BadZipFile) as e:
        sys.exit(f"roms: FAIL: cannot open {path} ({what}): {e}")


def load_program(archive):
    image = bytearray()
    for even, odd in PAIRS:
        hi = load_chip(archive, even[0], even[1])
        lo = load_chip(archive, odd[0], odd[1])
        for i in range(CHIP_SIZE):
            image.append(hi[i])
            image.append(lo[i])
    assert len(image) == PROGRAM_SIZE
    return image


def write_blob(out_dir, name, blob):
    os.makedirs(out_dir, exist_ok=True)
    out_path = os.path.join(out_dir, name)
    with open(out_path, "wb") as f:
        f.write(blob)
    print(f"roms: wrote {out_path} ({len(blob)} bytes)")
    return out_path


def check_program(image):
    entry = struct.unpack_from(">6B", image, 0)
    print("roms: bytes at $10000: " + " ".join(f"{b:02X}" for b in entry))
    if bytes(entry) != bytes((0x4E, 0xF9, 0x00, 0x01, 0x00, 0xA8)):
        sys.exit("roms: FAIL: expected JMP $100A8 at $10000, check interleave")

    start, end, pairs, flags = struct.unpack_from(">IIII", image, 0x80)
    print(
        f"roms: checksum dir: ${start:05X}-${end:05X} pairs ${pairs:04X} flags {flags}"
    )
    if (start, end, pairs, flags) != (0x10000, 0x2FFFE, 0x4000, 1):
        sys.exit("roms: FAIL: unexpected checksum directory")
    print("roms: image sane, ready for disassembly")


def load_slap(archive):
    hi = load_chip(archive, SLAP_EVEN[0], SLAP_EVEN[1])
    lo = load_chip(archive, SLAP_ODD[0], SLAP_ODD[1])
    slap = bytearray()
    for i in range(CHIP_SIZE):
        slap.append(hi[i])
        slap.append(lo[i])
    assert len(slap) == SLAP_SIZE
    return slap


def print_banks(slap):
    for bank in range(4):
        off = bank * SLAP_BANK_SIZE
        first = struct.unpack_from(">H", slap, off)[0]
        tag = " (reset bank)" if bank == SLAP_START_BANK else ""
        print(
            f"roms: bank {bank}: image offset ${off:05X}, first word ${first:04X}{tag}"
        )


def assemble_full(image, slap, bios_hi, bios_lo, out_dir):
    full = bytearray(FULL_SIZE)
    for i in range(CHIP_SIZE):
        full[2 * i] = bios_hi[i]
        full[2 * i + 1] = bios_lo[i]
    full[BASE : BASE + len(image)] = image
    full[0x80000 : 0x80000 + len(slap)] = slap
    assert full[BASE : BASE + len(image)] == image
    assert full[0x80000 : 0x80000 + len(slap)] == slap
    write_blob(out_dir, FULL_NAME, full)
    print(f"roms: unified image sane ({len(full)} bytes)")


def main():
    args = parse_args()
    zip_path = os.path.join(args.mame_roms, "marble.zip")
    archive = open_archive(zip_path, "marble.zip")
    image = load_program(archive)
    write_blob(args.out, "program.bin", image)
    check_program(image)
    slap = load_slap(archive)
    write_blob(args.out, "slapstic.bin", slap)
    print_banks(slap)

    bios_zip = args.bios_zip or os.path.join(args.mame_roms, "atarisy1.zip")
    bios_archive = open_archive(bios_zip, "atarisy1.zip")
    bios_hi = load_chip(bios_archive, BIOS_EVEN[0], BIOS_EVEN[1])
    bios_lo = load_chip(bios_archive, BIOS_ODD[0], BIOS_ODD[1])
    assemble_full(image, slap, bios_hi, bios_lo, args.out)


if __name__ == "__main__":
    main()
