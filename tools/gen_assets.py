#!/usr/bin/env python3
"""Generates placeholder LiveArea art for the Vita Music VPK.

Writes RGBA PNG files using only the standard library:
  assets/sce_sys/icon0.png                   128x128 app icon
  assets/sce_sys/pic0.png                    960x544 start screen
  assets/sce_sys/livearea/contents/bg.png    840x500 livearea background
  assets/sce_sys/livearea/contents/startup.png 280x158 startup image

Replace the files with real art any time — the build only copies them.
"""

import os
import struct
import zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "sce_sys")
LIVE = os.path.join(ROOT, "livearea", "contents")


def png_chunk(tag, data):
    out = struct.pack(">I", len(data)) + tag + data
    out += struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    return out


def write_png(path, w, h, pixels):
    """pixels: list of h rows, each row is a list of (r, g, b, a) tuples."""
    raw = b""
    for row in pixels:
        raw += b"\x00" + b"".join(struct.pack("4B", *px) for px in row)
    data = b"\x89PNG\r\n\x1a\n"
    data += png_chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    data += png_chunk(b"IDAT", zlib.compress(raw, 9))
    data += png_chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def canvas(w, h, top, bottom):
    """Vertical gradient background."""
    return [[lerp(top, bottom, y / max(1, h - 1)) + (255,) for x in range(w)]
            for y in range(h)]


def in_ellipse(x, y, cx, cy, rx, ry):
    dx, dy = (x - cx) / rx, (y - cy) / ry
    return dx * dx + dy * dy <= 1.0


def draw_note(px, w, h, cx, cy, s, color):
    """A stylized quarter note (filled head, stem, flag)."""
    head_x, head_y = cx - 0.9 * s, cy + 0.55 * s
    rx, ry = 0.62 * s, 0.50 * s
    stem_x0, stem_x1 = int(cx + 0.02 * s), int(cx + 0.30 * s)
    stem_y0, stem_y1 = int(cy - 0.60 * s), int(cy + 0.55 * s)
    flag_cx, flag_cy = cx + 0.72 * s, cy - 0.38 * s
    flag_rx, flag_ry = 0.48 * s, 0.38 * s
    for y in range(h):
        row = px[y]
        for x in range(w):
            if in_ellipse(x, y, head_x, head_y, rx, ry):
                row[x] = color
            elif stem_x0 <= x < stem_x1 and stem_y0 <= y <= stem_y1:
                row[x] = color
            elif in_ellipse(x, y, flag_cx, flag_cy, flag_rx, flag_ry):
                row[x] = color


def rounded_alpha(w, h, radius):
    """Return a per-pixel alpha multiplier for rounded corners."""
    def alpha(x, y):
        cx = min(x, w - 1 - x)
        cy = min(y, h - 1 - y)
        if cx >= radius or cy >= radius:
            return 255
        d = radius - ((cx - radius) ** 2 + (cy - radius) ** 2) ** 0.5
        return max(0, min(255, int(255 * min(1.0, d))))
    return alpha


ACCENT = (255, 140, 66)
ACCENT_DARK = (196, 96, 32)
DARK_TOP = (34, 37, 46)
DARK_BOTTOM = (17, 19, 24)
WHITE = (240, 242, 246)


def icon0():
    w = h = 128
    px = canvas(w, h, ACCENT, ACCENT_DARK)
    note = (26, 28, 34, 255)
    draw_note(px, w, h, 66, 60, 34, note)
    alpha = rounded_alpha(w, h, 24)
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[y][x]
            px[y][x] = (r, g, b, alpha(x, y))
    write_png(os.path.join(ROOT, "icon0.png"), w, h, px)


def startup():
    w, h = 280, 158
    px = canvas(w, h, DARK_TOP, DARK_BOTTOM)
    note = ACCENT + (255,)
    draw_note(px, w, h, 150, 78, 46, note)
    write_png(os.path.join(LIVE, "startup.png"), w, h, px)


def bg():
    w, h = 840, 500
    px = canvas(w, h, DARK_TOP, DARK_BOTTOM)
    # subtle diagonal accent glow in the lower right
    for y in range(h):
        row = px[y]
        for x in range(w):
            if in_ellipse(x, y, 660, 400, 380, 260):
                t = 1.0 - (y / h)
                r, g, b, _ = px[y][x]
                px[y][x] = lerp((r, g, b), ACCENT, 0.06 * (0.4 + t)) + (255,)
    note = ACCENT + (255,)
    draw_note(px, w, h, 640, 330, 120, note)
    write_png(os.path.join(LIVE, "bg.png"), w, h, px)


def pic0():
    w, h = 960, 544
    px = canvas(w, h, DARK_TOP, DARK_BOTTOM)
    note = ACCENT + (255,)
    draw_note(px, w, h, 700, 330, 120, note)
    write_png(os.path.join(ROOT, "pic0.png"), w, h, px)


def main():
    os.makedirs(LIVE, exist_ok=True)
    icon0()
    startup()
    bg()
    pic0()
    print("LiveArea assets generated in", ROOT)


if __name__ == "__main__":
    main()
