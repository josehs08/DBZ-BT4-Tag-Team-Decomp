#!/usr/bin/env python3
"""Turns a screenshot taken with BT4_CUTOUT=1 into a render for the native main menu.

With BT4_CUTOUT=1 the game draws only the fighters, over magenta. Take a screenshot of the frame you like
(BT3_SHOT / BT3_SHOT_VBLANK write PPM files), then:

    python3 port/tools/cutout_renders.py shot.ppm renders/main_0.png [--box x0,y0,x1,y1] [--height 900]

The magenta becomes transparent (its tint taken back out of the soft edges), the picture is cut down to the
fighter (inside --box, in the screenshot's pixels, when two are on screen) and scaled to --height. The menu reads
renders/main_<n>.png next to the program, n the menu item: 0 Dragon History ... 10, 11 Tenkaichi Budokai Online.

Only the standard library: runs with any Python 3.
"""
import argparse
import struct
import sys
import zlib


def read_ppm(path):
    with open(path, "rb") as f:
        data = f.read()
    fields, pos = [], 0
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            pos = data.index(b"\n", pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    if fields[0] != b"P6" or int(fields[3]) != 255:
        sys.exit(f"{path}: not an 8-bit binary PPM")
    w, h = int(fields[1]), int(fields[2])
    return w, h, data[pos + 1:pos + 1 + w * h * 3]


def write_png(path, w, h, rgba):
    raw = b"".join(b"\0" + bytes(rgba[y * w * 4:(y + 1) * w * 4]) for y in range(h))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def key(w, h, rgb, box):
    """RGBA with the magenta keyed out: how magenta a pixel is (min(r, b) - g) from 240 is background, up to 170
    the fighter (purple clothes and Frieza's plates stay whole), between them a soft edge whose magenta share is taken back out of its colour."""
    x0, y0, x1, y1 = box
    out = bytearray(w * h * 4)
    for y in range(y0, y1):
        row = y * w
        for x in range(x0, x1):
            i = (row + x) * 3
            r, g, b = rgb[i], rgb[i + 1], rgb[i + 2]
            m = min(r, b) - g
            if m >= 240:
                continue
            o = (row + x) * 4
            if m <= 170:
                out[o:o + 4] = bytes((r, g, b, 255))
                continue
            a = (240 - m) / 70.0
            k = 1.0 - a  # magenta share: (255, 0, 255) * k
            out[o] = max(0, min(255, int((r - 255 * k) / a)))
            out[o + 1] = max(0, min(255, int(g / a)))
            out[o + 2] = max(0, min(255, int((b - 255 * k) / a)))
            out[o + 3] = int(a * 255)
    return out


def bbox(w, h, rgba):
    xs, ys = [], []
    for y in range(h):
        row = rgba[y * w * 4:(y + 1) * w * 4]
        alphas = row[3::4]
        if any(alphas):
            ys.append(y)
            first = next(i for i, a in enumerate(alphas) if a)
            last = w - 1 - next(i for i, a in enumerate(reversed(alphas)) if a)
            xs += [first, last]
    if not ys:
        sys.exit("nothing but magenta: was the shot taken with BT4_CUTOUT=1, with a fighter on screen?")
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def crop_scale(w, rgba, box, height):
    """The box, scaled (area average when smaller, nearest when larger) to `height` rows."""
    x0, y0, x1, y1 = box
    cw, ch = x1 - x0, y1 - y0
    oh = height if height > 0 else ch
    ow = max(1, round(cw * oh / ch))
    out = bytearray(ow * oh * 4)
    sx, sy = cw / ow, ch / oh
    for oy in range(oh):
        ya, yb = y0 + int(oy * sy), y0 + max(int(oy * sy) + 1, int((oy + 1) * sy))
        for ox in range(ow):
            xa, xb = x0 + int(ox * sx), x0 + max(int(ox * sx) + 1, int((ox + 1) * sx))
            acc = [0, 0, 0, 0]
            n = 0
            for yy in range(ya, yb):
                base = yy * w
                for xx in range(xa, xb):
                    i = (base + xx) * 4
                    a = rgba[i + 3]
                    acc[0] += rgba[i] * a
                    acc[1] += rgba[i + 1] * a
                    acc[2] += rgba[i + 2] * a
                    acc[3] += a
                    n += 1
            o = (oy * ow + ox) * 4
            if acc[3]:
                out[o] = acc[0] // acc[3]
                out[o + 1] = acc[1] // acc[3]
                out[o + 2] = acc[2] // acc[3]
                out[o + 3] = acc[3] // n
    return ow, oh, out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("shot", help="a PPM screenshot taken with BT4_CUTOUT=1")
    ap.add_argument("out", help="the PNG to write, e.g. renders/main_0.png")
    ap.add_argument("--box", help="x0,y0,x1,y1: only this part of the screenshot (one fighter of two)")
    ap.add_argument("--height", type=int, default=900, help="rows of the result (0: as captured); default 900")
    ap.add_argument("--margin", type=int, default=8, help="pixels kept around the fighter; default 8")
    args = ap.parse_args()

    w, h, rgb = read_ppm(args.shot)
    box = (0, 0, w, h)
    if args.box:
        x0, y0, x1, y1 = (int(v) for v in args.box.split(","))
        box = (max(0, x0), max(0, y0), min(w, x1), min(h, y1))
    rgba = key(w, h, rgb, box)
    x0, y0, x1, y1 = bbox(w, h, rgba)
    m = args.margin
    x0, y0, x1, y1 = max(0, x0 - m), max(0, y0 - m), min(w, x1 + m), min(h, y1 + m)
    ow, oh, out = crop_scale(w, rgba, (x0, y0, x1, y1), args.height)
    write_png(args.out, ow, oh, out)
    print(f"{args.out}: {ow} x {oh} (from {x1 - x0} x {y1 - y0} at {x0},{y0})")


if __name__ == "__main__":
    main()
