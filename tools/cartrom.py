#!/usr/bin/env python3
"""Build a bootable ROM set with OUR cartridge in place of the real one.

tools/roms.py goes one way: real ROMs to flat analysis images. This goes
the other, and it is what lets the port actually boot. It reads the
checksummed build/game.bin, splits it back into the eight program chips
in bus order, and writes a marble.zip whose every other entry - the
motherboard BIOS, the Slapstic chips, the graphics and colour PROMs - is
copied byte for byte from the real set.

The result is a ROM set only in the sense that a machine can open it:
the CRCs of the eight program chips are ours and will not match the
driver, so it must be opened with --no-verify (phosphor-script) or
open_lenient (a script that opens its own machine). Sizes are still
enforced, which is the check worth keeping.

No dump ever enters the repo. The output goes under build/, which is
gitignored, and the real set is read from MAME_ROMS in place.

Usage:
    python3 tools/cartrom.py [--mame-roms DIR] [--out DIR] [--image FILE]
"""

import argparse
import os
import shutil
import sys
import zipfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Bus order, from tools/roms.py: the even chip holds the high byte of
# each word and the odd chip the low byte. Pair i covers $8000 of
# address space starting at $10000 + i * $8000.
PAIRS = [
    ("136033.623", "136033.624"),
    ("136033.625", "136033.626"),
    ("136033.627", "136033.628"),
    ("136033.229", "136033.630"),
]
CHIP_SIZE = 0x4000
IMAGE_SIZE = 0x20000
SET_NAME = "marble.zip"


def fail(msg):
    print(f"cartrom: FAIL: {msg}", file=sys.stderr)
    sys.exit(1)


def split_image(image):
    """De-interleave the flat image into {chip name: bytes}."""
    chips = {}
    for i, (even, odd) in enumerate(PAIRS):
        base = i * 2 * CHIP_SIZE
        window = image[base : base + 2 * CHIP_SIZE]
        chips[even] = bytes(window[0::2])
        chips[odd] = bytes(window[1::2])
        for name in (even, odd):
            if len(chips[name]) != CHIP_SIZE:
                fail(f"{name} came out {len(chips[name])} bytes, want {CHIP_SIZE}")
    return chips


def build(src_zip, out_zip, chips):
    """Copy the real set, substituting our program chips."""
    replaced, copied = [], 0
    with zipfile.ZipFile(src_zip) as src:
        names = set(src.namelist())
        missing = [n for n in chips if n not in names]
        if missing:
            fail(f"real set has no entry for {', '.join(sorted(missing))}")
        with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED) as out:
            for info in src.infolist():
                if info.filename in chips:
                    out.writestr(info.filename, chips[info.filename])
                    replaced.append(info.filename)
                else:
                    out.writestr(info, src.read(info.filename))
                    copied += 1
    return replaced, copied


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--mame-roms",
        default=os.environ.get("MAME_ROMS", ""),
        help="directory holding the real marble.zip (or $MAME_ROMS)",
    )
    ap.add_argument(
        "--out",
        default=os.path.join(REPO, "build", "romset"),
        help="directory to write the bootable set into",
    )
    ap.add_argument(
        "--image",
        default=os.path.join(REPO, "build", "game.bin"),
        help="the checksummed flat cartridge image",
    )
    args = ap.parse_args()

    if not args.mame_roms:
        fail("no --mame-roms and no MAME_ROMS in the environment")
    src_zip = os.path.join(args.mame_roms, SET_NAME)
    if not os.path.isfile(src_zip):
        fail(f"no {SET_NAME} in {args.mame_roms}")
    if not os.path.isfile(args.image):
        fail(f"no cartridge image at {args.image} - run make first")

    with open(args.image, "rb") as fh:
        image = fh.read()
    if len(image) != IMAGE_SIZE:
        fail(
            f"{args.image} is {len(image)} bytes, want {IMAGE_SIZE}"
            " (checksum.py pads a short build; is this a fresh make?)"
        )

    os.makedirs(args.out, exist_ok=True)
    out_zip = os.path.join(args.out, SET_NAME)
    replaced, copied = build(src_zip, out_zip, split_image(image))

    # A sibling set the machine may want as the parent. Copied whole,
    # unmodified, and only if it is there.
    parent = os.path.join(args.mame_roms, "atarisy1.zip")
    if os.path.isfile(parent):
        shutil.copy2(parent, os.path.join(args.out, "atarisy1.zip"))

    print(f"cartrom: wrote {out_zip}")
    print(f"cartrom: ours  {len(replaced)} chips: {' '.join(sorted(replaced))}")
    print(f"cartrom: real  {copied} entries copied unchanged")
    print("cartrom: open it with --no-verify; our CRCs are not the driver's")


if __name__ == "__main__":
    main()
