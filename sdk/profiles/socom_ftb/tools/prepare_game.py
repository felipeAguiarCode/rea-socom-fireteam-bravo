#!/usr/bin/env python3
"""Prepare the local SOCOM FTB game root from the user's own UMD image.

The ISO is opened read-only and is never modified; its SHA-256 is checked
before and after extraction. Only PSP_GAME/ is copied (the firmware updater
under PSP_GAME/SYSDIR/UPDATE is skipped) into the variant work directory,
which is ignored by Git (/profiles/*/game/).

Usage:
    python prepare_game.py <path-to-iso> [--dest <game-root>] [--allow-unknown]
"""

from __future__ import annotations

import argparse
import hashlib
import os
import struct
import sys
from pathlib import Path

SECTOR = 2048
VARIANT_ID = "ucus98615_v101"
KNOWN_ISO_SHA256 = "1bd7374ce5cdde045ea8d2b8705a8b46d6926dde683d0c0b1afd93bb4c6499c9"
KNOWN_BOOT_SHA256 = "e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b"
SKIPPED_PREFIXES = ("PSP_GAME/SYSDIR/UPDATE/",)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 24), b""):
            digest.update(block)
    return digest.hexdigest()


def iso_files(image):
    """Yield (path, lba, size) for every file in the ISO9660 tree."""
    def read(lba: int, size: int) -> bytes:
        image.seek(lba * SECTOR)
        return image.read(size)

    pvd = read(16, SECTOR)
    if pvd[1:6] != b"CD001":
        raise SystemExit("not an ISO9660 image (missing CD001 descriptor)")

    def walk(lba: int, size: int, prefix: str):
        data = read(lba, size)
        offset = 0
        while offset < size:
            length = data[offset]
            if length == 0:
                offset = (offset // SECTOR + 1) * SECTOR
                continue
            record = data[offset:offset + length]
            extent = struct.unpack_from("<I", record, 2)[0]
            extent_size = struct.unpack_from("<I", record, 10)[0]
            flags = record[25]
            name = record[33:33 + record[32]]
            offset += length
            if name in (b"\x00", b"\x01"):
                continue
            text = name.decode("ascii").split(";")[0]
            path = prefix + text
            if flags & 2:
                yield from walk(extent, extent_size, path + "/")
            else:
                yield path, extent, extent_size

    root = pvd[156:190]
    yield from walk(struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0], "")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("iso", type=Path)
    default_dest = Path(__file__).resolve().parents[1] / "game" / VARIANT_ID
    parser.add_argument("--dest", type=Path, default=default_dest)
    parser.add_argument("--allow-unknown", action="store_true",
                        help="accept an ISO whose SHA-256 is not the validated variant")
    args = parser.parse_args()

    iso = args.iso.resolve()
    dest = args.dest.resolve()
    if dest == iso.parent or iso.parent in dest.parents:
        raise SystemExit("refusing to extract next to or inside the ISO folder")

    stat_before = iso.stat()
    print(f"hashing {iso} ...")
    before = sha256_file(iso)
    if before != KNOWN_ISO_SHA256 and not args.allow_unknown:
        raise SystemExit(f"unknown ISO SHA-256 {before}; expected {KNOWN_ISO_SHA256} ({VARIANT_ID})")

    copied = 0
    total = 0
    with iso.open("rb") as image:
        entries = [entry for entry in iso_files(image) if entry[0].startswith("PSP_GAME/")]
        for path, lba, size in entries:
            if path.startswith(SKIPPED_PREFIXES):
                continue
            target = dest / path
            target.parent.mkdir(parents=True, exist_ok=True)
            temporary = target.with_name(target.name + ".partial")
            image.seek(lba * SECTOR)
            remaining = size
            with temporary.open("wb") as out:
                while remaining:
                    chunk = image.read(min(remaining, 1 << 22))
                    if not chunk:
                        raise SystemExit(f"short read in {path}")
                    out.write(chunk)
                    remaining -= len(chunk)
            os.replace(temporary, target)
            copied += 1
            total += size

    boot = dest / "PSP_GAME" / "SYSDIR" / "BOOT.BIN"
    boot_sha = sha256_file(boot)
    after = sha256_file(iso)
    stat_after = iso.stat()
    print(f"copied {copied} files ({total} bytes) to {dest}")
    print(f"BOOT.BIN sha256 {boot_sha} {'(validated)' if boot_sha == KNOWN_BOOT_SHA256 else '(UNKNOWN)'}")
    print(f"ISO sha256 before {before}")
    print(f"ISO sha256 after  {after}")
    unchanged = before == after and stat_before.st_size == stat_after.st_size and \
        stat_before.st_mtime_ns == stat_after.st_mtime_ns
    if not unchanged:
        print("ERROR: the ISO changed during preparation", file=sys.stderr)
        return 2
    if boot_sha != KNOWN_BOOT_SHA256 and not args.allow_unknown:
        print("ERROR: BOOT.BIN does not match the validated variant", file=sys.stderr)
        return 3
    print("ISO unchanged (hash, size and mtime)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
