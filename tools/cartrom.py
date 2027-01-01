# Split our checksummed program image back into its eight chips,
# and copy every other entry - BIOS, Slapstic, graphics - from
# the real marble.zip, verifying each copied entry's size and
# CRC32 against the driver table in tools/roms.py. A missing,
# foreign, or tampered entry aborts the build with the entry
# name and both CRCs instead of writing a bad romset.
#
# Parent BIOS entries live in marble.zip in merged sets; in split
# sets they come from atarisy1.zip. A missing atarisy1.zip is
# fine when marble.zip carries every parent entry, and an error
# naming the absent entries when it does not - otherwise the
# output set could not boot.
import argparse
import sys
import zipfile
import zlib

import roms


def fail(message):
    sys.exit(f"cartrom.py: FAIL: {message}")


def read_verified(archive, label, name, want_size, want_crc):
    try:
        with archive.open(name) as f:
            data = f.read()
    except KeyError:
        fail(f"{label} has no {name}")
    if len(data) != want_size:
        fail(f"{name} is {len(data)} bytes, want {want_size} (from {label})")
    if want_crc is not None:
        got = zlib.crc32(data) & 0xFFFFFFFF
        if got != want_crc:
            fail(f"{name} CRC is {got:#010x}, want {want_crc:#010x} (from {label})")
    return data


def collect(mame_roms):
    """Read and verify the source set; return (chunks, copied).

    chunks maps every output entry name to its bytes: the eight
    program chips from our image, everything else verified
    against the driver table. copied counts the verified ones.
    """
    table = {name: (size, crc) for name, size, crc in roms.MARBLE_ZIP}
    try:
        src = zipfile.ZipFile(f"{mame_roms}/marble.zip")
    except FileNotFoundError:
        fail(f"no marble.zip in {mame_roms or '.'}")
    names = set(src.namelist())
    unknown = sorted(names - set(table))
    if unknown:
        fail("marble.zip holds entries outside the driver set: " + ", ".join(unknown))
    try:
        parent = zipfile.ZipFile(f"{mame_roms}/atarisy1.zip")
        parent_names = set(parent.namelist())
    except FileNotFoundError:
        parent = None
        parent_names = set()
    chunks = {}
    copied = 0
    for name, (size, crc) in table.items():
        if name in names:
            chunks[name] = read_verified(src, "marble.zip", name, size, crc)
        elif parent is not None and name in parent_names:
            chunks[name] = read_verified(parent, "atarisy1.zip", name, size, crc)
        elif crc is None:
            pass  # replaced below from our image
        elif parent is None:
            fail(f"no {name} in marble.zip and no atarisy1.zip in {mame_roms or '.'}")
        else:
            fail(f"no {name} in marble.zip or atarisy1.zip")
        if crc is not None:
            copied += 1
    return chunks, copied


def add_program(chunks, program):
    """Split our own cartridge into the eight program chips.

    SEPARATE FROM collect() because --check-only does not want it:
    that path verifies the MAME set and writes nothing, so reading
    build/game.bin only coupled every caller to a cartridge link
    that need not succeed. check-sub and check-cycles run against
    the ROM3 window and reached this through check-roms.
    """
    # Normally our own cartridge. The substitution experiment hands it
    # the GENUINE cartridge instead, patched to call one of our
    # routines in the ROM3 window - see tools/substitute.py.
    with open(program, "rb") as f:
        image = f.read()
    if len(image) != roms.PROGRAM_SIZE:
        fail(f"{program} is {len(image)} bytes, want {roms.PROGRAM_SIZE}")
    # Each pair carries its OWN 32KB window of the image, which is
    # what the enumerate is for: without the base every pair
    # de-interleaved the first 32KB, so all four odd chips got the
    # same bytes and all four even chips did too, and the cartridge
    # became its first 32KB repeated four times. check-ourboot
    # caught it as "$10006 never ran".
    for n, ((odd, _), (even, _)) in enumerate(roms.PAIRS):
        base = n * 0x8000
        chunks[odd] = bytes(image[base + i * 2] for i in range(0x4000))
        chunks[even] = bytes(image[base + i * 2 + 1] for i in range(0x4000))


def verify_program(out_path, program):
    """Re-interleave the eight chips just written and compare them back.

    THE INVERSE IS WRITTEN OUT ON PURPOSE. Calling add_program again and
    comparing its answer would check the loop against itself; undoing the
    split by hand is what makes a wrong window base or a swapped odd and
    even pair fail here. The comment in add_program records the build
    where every pair de-interleaved the first 32KB, so the cartridge was
    its first 32KB four times over and a boot trace is what caught it.

    AND IT READS THE ZIP, not the chunks in memory, so the bytes it
    checks are the bytes that were stored.

    NAME THE EDIT THAT MAKES IT FAIL: drop the `base` from add_program's
    offsets, swap `odd` and `even` there, or take the chip size as
    anything but a quarter of the image.
    """
    chip = roms.PROGRAM_SIZE // (2 * len(roms.PAIRS))
    with open(program, "rb") as f:
        want = f.read()
    got = bytearray(len(want))
    with zipfile.ZipFile(out_path) as back:
        for n, ((odd, _), (even, _)) in enumerate(roms.PAIRS):
            base = n * chip * 2
            lo = back.read(odd)
            hi = back.read(even)
            if len(lo) != chip or len(hi) != chip:
                fail(
                    f"{odd} is {len(lo)} bytes and {even} is {len(hi)}, "
                    f"want {chip} each"
                )
            for i in range(chip):
                got[base + i * 2] = lo[i]
                got[base + i * 2 + 1] = hi[i]
    if bytes(got) != want:
        for i, (a, b) in enumerate(zip(want, got)):
            if a != b:
                fail(
                    f"the chips rebuild ${i:05X} as ${b:02X} and "
                    f"{program} has ${a:02X}, so the split and this "
                    f"do not agree"
                )
    print(f"{out_path}: the eight chips rebuild {program} exactly")


def add_rom3(chunks, path):
    """Split a ROM3 image into the four 17/18 socket parts.

    Same de-interleave as the program pairs above: 32KB parts with OP3
    at 256, so pair 17 carries $30000-$3FFFF and pair 18 carries
    $40000-$4FFFF, each taking its own 64KB window of the image.

    THE 0x10000 BASE IS WHAT THE PART SIZE BUYS. With 16KB parts OP3
    straps MA15 to pin 27 and the two pairs SPLIT one 64KB window at a
    0x8000 base; with 32KB parts pin 27 is a part address line and one
    pair spans the window on its own. tools/roms.py holds both
    constants and rom3.ld lists everything that moves together,
    phosphor's own manifest included.

    The image is PADDED rather than required to be full size. objcopy
    emits only as far as the last section, and a substitution image
    holding one routine's closure is a few hundred bytes; the sockets
    still have to be whole chips.
    """
    with open(path, "rb") as f:
        image = f.read()
    if len(image) > roms.ROM3_SIZE:
        fail(
            f"{path} is {len(image)} bytes, more than the {roms.ROM3_SIZE} "
            f"the 17/18 sockets hold"
        )
    image = image.ljust(roms.ROM3_SIZE, b"\xff")
    for n, ((odd, _), (even, _)) in enumerate(roms.ROM3_PAIRS):
        base = n * 0x10000
        chunks[odd] = bytes(image[base + i * 2] for i in range(roms.ROM3_CHIP_SIZE))
        chunks[even] = bytes(
            image[base + i * 2 + 1] for i in range(roms.ROM3_CHIP_SIZE)
        )
    return len(image)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--mame-roms", default="")
    parser.add_argument("--out", default=None)
    parser.add_argument(
        "--check-only",
        action="store_true",
        help="verify the source set and exit without writing",
    )
    parser.add_argument(
        "--rom3",
        default=None,
        help="image to put in the empty 17/18 sockets at $30000",
    )
    parser.add_argument(
        "--program",
        default="build/game.bin",
        help="the 128KB cartridge image for the eight program chips",
    )
    args = parser.parse_args()
    if not args.check_only and not args.out:
        parser.error("--out is required without --check-only")
    chunks, copied = collect(args.mame_roms)
    if not args.check_only:
        add_program(chunks, args.program)
    if args.check_only:
        print(f"marble.zip verified ({copied} entries)")
        return
    if args.rom3:
        add_rom3(chunks, args.rom3)
    with zipfile.ZipFile(args.out, "w", zipfile.ZIP_DEFLATED) as out:
        for name, data in chunks.items():
            out.writestr(name, data)
    print(f"wrote {args.out} ({len(chunks)} entries)")
    verify_program(args.out, args.program)


main()
