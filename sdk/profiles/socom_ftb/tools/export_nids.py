#!/usr/bin/env python3
"""Export and verify the profile's NID table (TASK-G1-07, TEST-RT-003).

Reads host/socom_nid_names.inc (the names the HLE uses), re-verifies every
entry as NID == first four bytes (little endian) of SHA-1(name), and writes
config/nids/socom_ftb_nids.csv in the format of the kit's configs/nids.csv
plus a `verified` column. With an analysis imports CSV (psp_analyze output)
it also checks that the table covers exactly the game's imports.

Usage:
    python export_nids.py [--imports analysis/run4/socom_report_imports.csv]
Exit code 0 only if every name verifies (and, with --imports, coverage is exact).
"""

from __future__ import annotations

import argparse
import csv
import hashlib
import re
import sys
from pathlib import Path

PROFILE = Path(__file__).resolve().parents[1]
ENTRY = re.compile(r'\{"(?P<library>[A-Za-z_0-9]+)",\s*0x(?P<nid>[0-9A-Fa-f]{8})u,\s*"(?P<name>[A-Za-z_0-9]+)"\}')


def nid_of(name: str) -> int:
    return int.from_bytes(hashlib.sha1(name.encode("ascii")).digest()[:4], "little")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--imports", type=Path, help="psp_analyze *_imports.csv to check coverage against")
    args = parser.parse_args()

    text = (PROFILE / "host" / "socom_nid_names.inc").read_text(encoding="utf-8")
    rows = []
    bad = []
    for match in ENTRY.finditer(text):
        nid = int(match["nid"], 16)
        verified = nid_of(match["name"]) == nid
        rows.append((match["library"], nid, match["name"], verified))
        if not verified:
            bad.append(f'{match["library"]} 0x{nid:08X} {match["name"]}')

    out = PROFILE / "config" / "nids" / "socom_ftb_nids.csv"
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(["library", "nid", "name", "source", "verified"])
        for library, nid, name, verified in sorted(rows, key=lambda r: (r[0], r[1])):
            writer.writerow([library, f"0x{nid:08X}", name, "host/socom_nid_names.inc", "sha1" if verified else "MISMATCH"])
    print(f"{len(rows)} NIDs written to {out.relative_to(PROFILE)}; {len(rows) - len(bad)} verified by SHA-1")
    for item in bad:
        print("MISMATCH", item)

    coverage_ok = True
    if args.imports:
        imported = set()
        with args.imports.open(newline="", encoding="utf-8") as handle:
            for row in csv.DictReader(handle):
                imported.add((row["library"], int(row["nid"], 16)))
        named = {(library, nid) for library, nid, _, _ in rows}
        missing = imported - named
        extra = named - imported
        print(f"imports: {len(imported)}; named: {len(named)}; missing names: {len(missing)}; not imported: {len(extra)}")
        for library, nid in sorted(missing):
            print(f"  no name: {library} 0x{nid:08X}")
        coverage_ok = not missing
    return 0 if not bad and coverage_ok else 1


if __name__ == "__main__":
    sys.exit(main())
