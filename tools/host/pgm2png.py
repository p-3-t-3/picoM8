#!/usr/bin/env python3
"""Prevede PGM (sede) a PPM (barevne) snimky z picoM8host a menushot na PNG,
volitelne s vyrezem a zvetsenim.

  python3 pgm2png.py shot.pgm [shot2.ppm ...]
  python3 pgm2png.py --crop X,Y,W,H --scale 4 shot.pgm
"""
import argparse
import struct
import sys
import zlib


def read_pnm(path):
    data = open(path, "rb").read()
    magic, dims, _maxval, pixels = data.split(b"\n", 3)
    channels = {b"P5": 1, b"P6": 3}.get(magic)
    if not channels:
        raise ValueError(f"{path}: not a binary PGM/PPM")
    width, height = map(int, dims.split())
    return width, height, channels, pixels


def write_png(path, width, height, channels, rows):
    def chunk(tag, payload):
        body = tag + payload
        return (struct.pack(">I", len(payload)) + body +
                struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF))

    color_type = 2 if channels == 3 else 0
    header = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
           chunk(b"IDAT", zlib.compress(b"".join(rows))) + chunk(b"IEND", b""))
    open(path, "wb").write(png)


def convert(path, crop, scale):
    width, height, channels, pixels = read_pnm(path)
    x0, y0, w, h = crop if crop else (0, 0, width, height)
    rows = []
    for y in range(y0, y0 + h):
        line = bytearray()
        for x in range(x0, x0 + w):
            i = (y * width + x) * channels
            line += pixels[i:i + channels] * scale
        rows.extend([b"\x00" + bytes(line)] * scale)
    out = path.rsplit(".", 1)[0] + ".png"
    write_png(out, w * scale, h * scale, channels, rows)
    print(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="+")
    ap.add_argument("--crop", help="X,Y,W,H")
    ap.add_argument("--scale", type=int, default=1)
    args = ap.parse_args()
    crop = tuple(int(v) for v in args.crop.split(",")) if args.crop else None
    for path in args.files:
        convert(path, crop, args.scale)


if __name__ == "__main__":
    sys.exit(main())
