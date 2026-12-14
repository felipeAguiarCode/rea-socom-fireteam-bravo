#!/usr/bin/env python3
"""Draw the port's own application icon (host/resources/socom-ftb.ico).

The icon is an original, generic design -- a reticle on an olive tile -- drawn
here with the standard library only, so no game artwork is involved. The ICO
holds PNG images at the usual Windows sizes.

Usage:
    python make_icon.py [output.ico]
"""

from __future__ import annotations

import math
import struct
import sys
import zlib
from pathlib import Path

SIZES = (16, 24, 32, 48, 64, 128, 256)
SUPERSAMPLE = 4
BACKGROUND = (52, 66, 38)
BACKGROUND_EDGE = (30, 38, 22)
RETICLE = (236, 236, 228)
ACCENT = (214, 64, 48)


def coverage(size: int, x: int, y: int) -> tuple[float, float, float, float]:
    """Returns (tile, reticle, accent, edge) coverage of one output pixel."""
    tile = ret = acc = edge = 0.0
    n = SUPERSAMPLE
    for sy in range(n):
        for sx in range(n):
            u = (x + (sx + 0.5) / n) / size * 2.0 - 1.0
            v = (y + (sy + 0.5) / n) / size * 2.0 - 1.0
            # Rounded square tile.
            corner = 0.32
            dx = max(abs(u) - (1.0 - corner), 0.0)
            dy = max(abs(v) - (1.0 - corner), 0.0)
            inside = math.hypot(dx, dy) <= corner * 0.98
            if not inside:
                continue
            tile += 1.0
            if math.hypot(dx, dy) > corner * 0.98 - 0.06 or abs(u) > 0.94 or abs(v) > 0.94:
                edge += 1.0
            r = math.hypot(u, v)
            stroke = max(0.075, 1.6 / size)
            ring = abs(r - 0.55) <= stroke
            arms = (abs(u) <= stroke * 0.8 and 0.22 <= abs(v) <= 0.80) or \
                   (abs(v) <= stroke * 0.8 and 0.22 <= abs(u) <= 0.80)
            if ring or arms:
                ret += 1.0
            if r <= max(0.09, 1.2 / size):
                acc += 1.0
    total = float(n * n)
    return tile / total, ret / total, acc / total, edge / total


def render(size: int) -> bytes:
    rows = []
    for y in range(size):
        row = bytearray([0])  # PNG filter type 0
        for x in range(size):
            tile, ret, acc, edge = coverage(size, x, y)
            if tile == 0.0:
                row += bytes((0, 0, 0, 0))
                continue
            base = [BACKGROUND[i] * (1 - edge / tile) + BACKGROUND_EDGE[i] * (edge / tile) for i in range(3)]
            mix_r = min(ret / tile, 1.0)
            mix_a = min(acc / tile, 1.0)
            color = [base[i] * (1 - mix_r) + RETICLE[i] * mix_r for i in range(3)]
            color = [color[i] * (1 - mix_a) + ACCENT[i] * mix_a for i in range(3)]
            row += bytes(int(round(c)) for c in color) + bytes((int(round(255 * tile)),))
        rows.append(bytes(row))
    raw = b"".join(rows)

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def main() -> int:
    default = Path(__file__).resolve().parents[1] / "host" / "resources" / "socom-ftb.ico"
    output = Path(sys.argv[1]) if len(sys.argv) > 1 else default
    images = [render(size) for size in SIZES]
    directory = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = b""
    for size, png in zip(SIZES, images):
        dim = 0 if size >= 256 else size
        entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(png), offset)
        offset += len(png)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(directory + entries + b"".join(images))
    print(f"wrote {output} ({output.stat().st_size} bytes, sizes {', '.join(map(str, SIZES))})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
