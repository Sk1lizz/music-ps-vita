#!/usr/bin/env python3
"""Generates placeholder LiveArea art for the Vita Music VPK.

The Vita's app-metadata loader only accepts 8-bit indexed PNGs
(color type 3, palette + tRNS) for sce_sys images — plain RGBA PNGs
fail to install with error 0x8010113D. This script draws RGBA art and
quantizes it (median cut) into indexed PNGs.

Outputs:
  assets/sce_sys/icon0.png                    128x128 app icon
  assets/sce_sys/pic0.png                     960x544 start screen
  assets/sce_sys/livearea/contents/bg.png     840x500 livearea background
  assets/sce_sys/livearea/contents/startup.png 280x158 startup image

Replace the files with real art any time — just keep them 8-bit indexed
PNGs (e.g. run them through pngquant).
"""

import os
import struct
import zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "sce_sys")
LIVE = os.path.join(ROOT, "livearea", "contents")

ACCENT = (255, 140, 66)
ACCENT_DARK = (196, 96, 32)
DARK_TOP = (34, 37, 46)
DARK_BOTTOM = (17, 19, 24)
WHITE = (240, 242, 246)
NOTE = (26, 28, 34, 255)


# ------------------------------------------------------------- quantizer

def median_cut(hist, target=255):
    """hist: {color: count} → list of boxes (lists of (color, count))."""
    boxes = [[(c, n) for c, n in hist.items()]]
    while len(boxes) < target:
        best_box, best_range, best_ch = None, -1, 0
        for box in boxes:
            if len(box) < 2:
                continue
            for ch in range(4):
                lo = min(c[ch] for c, _ in box)
                hi = max(c[ch] for c, _ in box)
                if hi - lo > best_range:
                    best_range, best_box, best_ch = hi - lo, box, ch
        if best_box is None:
            break
        boxes.remove(best_box)
        best_box.sort(key=lambda item: item[0][best_ch])
        half = sum(n for _, n in best_box) // 2
        acc, split = 0, 1
        for i, (_, n) in enumerate(best_box):
            acc += n
            if acc >= half:
                split = i + 1
                break
        split = min(split, len(best_box) - 1)
        boxes.append(best_box[:split])
        boxes.append(best_box[split:])
    return boxes


# ------------------------------------------------------------- png writer

def png_chunk(tag, data):
    out = struct.pack(">I", len(data)) + tag + data
    out += struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    return out


def write_png_indexed(path, w, h, pixels):
    """pixels: list of h rows, each row a list of (r, g, b, a) tuples."""
    hist = {}
    for row in pixels:
        for px in row:
            hist[px] = hist.get(px, 0) + 1

    boxes = median_cut(hist)
    palette = []
    color_to_idx = {}
    for bi, box in enumerate(boxes):
        total = sum(n for _, n in box)
        r = sum(c[0] * n for c, n in box) // total
        g = sum(c[1] * n for c, n in box) // total
        b = sum(c[2] * n for c, n in box) // total
        a = sum(c[3] * n for c, n in box) // total
        palette.append((r, g, b, a))
        for c, _ in box:
            color_to_idx[c] = bi

    raw = b""
    for row in pixels:
        raw += b"\x00" + bytes(color_to_idx[px] for px in row)

    data = b"\x89PNG\r\n\x1a\n"
    data += png_chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0))
    data += png_chunk(b"PLTE", b"".join(struct.pack("3B", *c[:3]) for c in palette))
    data += png_chunk(b"tRNS", bytes(c[3] for c in palette))
    data += png_chunk(b"IDAT", zlib.compress(raw, 9))
    data += png_chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)
    print(f"  {os.path.basename(path)}: {w}x{h}, {len(palette)} цветов, indexed")


# -------------------------------------------------------------- drawing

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
    """Per-pixel alpha multiplier for rounded corners."""
    def alpha(x, y):
        cx = min(x, w - 1 - x)
        cy = min(y, h - 1 - y)
        if cx >= radius or cy >= radius:
            return 255
        d = radius - ((cx - radius) ** 2 + (cy - radius) ** 2) ** 0.5
        return max(0, min(255, int(255 * min(1.0, d))))
    return alpha


def icon0():
    w = h = 128
    px = canvas(w, h, ACCENT, ACCENT_DARK)
    draw_note(px, w, h, 66, 60, 34, NOTE)
    alpha = rounded_alpha(w, h, 24)
    for y in range(h):
        for x in range(w):
            r, g, b, a = px[y][x]
            px[y][x] = (r, g, b, alpha(x, y))
    write_png_indexed(os.path.join(ROOT, "icon0.png"), w, h, px)


def startup():
    w, h = 280, 158
    px = canvas(w, h, DARK_TOP, DARK_BOTTOM)
    draw_note(px, w, h, 150, 78, 46, ACCENT + (255,))
    write_png_indexed(os.path.join(LIVE, "startup.png"), w, h, px)


def bg():
    w, h = 840, 500
    px = canvas(w, h, DARK_TOP, DARK_BOTTOM)
    for y in range(h):
        row = px[y]
        for x in range(w):
            if in_ellipse(x, y, 660, 400, 380, 260):
                t = 1.0 - (y / h)
                r, g, b, _ = px[y][x]
                px[y][x] = lerp((r, g, b), ACCENT, 0.06 * (0.4 + t)) + (255,)
    draw_note(px, w, h, 640, 330, 120, ACCENT + (255,))
    write_png_indexed(os.path.join(LIVE, "bg.png"), w, h, px)


def pic0():
    w, h = 960, 544
    px = canvas(w, h, DARK_TOP, DARK_BOTTOM)
    draw_note(px, w, h, 700, 330, 120, ACCENT + (255,))
    write_png_indexed(os.path.join(ROOT, "pic0.png"), w, h, px)


def main():
    os.makedirs(LIVE, exist_ok=True)
    icon0()
    startup()
    bg()
    pic0()
    print("LiveArea assets generated in", ROOT)


if __name__ == "__main__":
    main()
