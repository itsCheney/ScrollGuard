"""Generate src/res/ScrollGuard.ico (no third-party dependencies).

The drawing matches CreateStateIcon() in src/icons.cpp.
Usage: python tools/make_icon.py
"""
import math
import pathlib
import struct
import zlib

COLOR = (0x2E, 0xB8, 0x72)  # RGB
SIZES = [16, 20, 24, 32, 40, 48, 64, 256]


def sd_round_box(px, py, cx, cy, hw, hh, r):
    qx = abs(px - cx) - hw + r
    qy = abs(py - cy) - hh + r
    outside = math.hypot(max(qx, 0.0), max(qy, 0.0))
    inside = min(max(qx, qy), 0.0)
    return outside + inside - r


def render(size):
    """Return rows (top-down) of RGBA tuples."""
    s = float(size)
    rows = []
    for y in range(size):
        row = []
        for x in range(size):
            px, py = x + 0.5, y + 0.5
            body = sd_round_box(px, py, s * 0.5, s * 0.5, s * 0.30, s * 0.45, s * 0.30)
            wheel = sd_round_box(px, py, s * 0.5, s * 0.32, s * 0.065, s * 0.12, s * 0.065)
            a_body = min(max(0.5 - body, 0.0), 1.0)
            a_wheel = min(max(0.5 - wheel, 0.0), 1.0)
            r = COLOR[0] * (1 - a_wheel) + 255 * a_wheel
            g = COLOR[1] * (1 - a_wheel) + 255 * a_wheel
            b = COLOR[2] * (1 - a_wheel) + 255 * a_wheel
            row.append((int(r + 0.5), int(g + 0.5), int(b + 0.5), int(a_body * 255 + 0.5)))
        rows.append(row)
    return rows


def bmp_entry(size):
    rows = render(size)
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = b"".join(
        bytes((b, g, r, a)) for row in reversed(rows) for (r, g, b, a) in row
    )
    mask_stride = ((size + 31) // 32) * 4
    mask = b"\x00" * (mask_stride * size)
    return header + pixels + mask


def png_entry(size):
    rows = render(size)
    raw = b"".join(b"\x00" + b"".join(bytes(p) for p in row) for row in rows)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    images = [png_entry(s) if s >= 256 else bmp_entry(s) for s in SIZES]
    out = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    for s, data in zip(SIZES, images):
        dim = 0 if s >= 256 else s
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    out += b"".join(images)
    target = pathlib.Path(__file__).resolve().parent.parent / "src" / "res" / "ScrollGuard.ico"
    target.write_bytes(out)
    print(f"wrote {target} ({len(out)} bytes)")


if __name__ == "__main__":
    main()
