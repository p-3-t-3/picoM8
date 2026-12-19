#!/usr/bin/env python3
"""Computer pictures for the machine menu: svg/*.svg -> src/platform/machine_images.c

Run on a Mac after changing a picture (it is not part of the build; the
generated C file is committed):

    python3 scripts/machine_images.py            # writes the C file
    python3 scripts/machine_images.py --preview  # also svg/preview/*.png

A hand-drawn picture wins: svg/<name>.png (RGBA, at most IMAGE_W x
IMAGE_H) is taken pixel for pixel, only mapped to the board colours. The SVG
is the fallback for computers without one; a larger PNG is ignored.

The preview sheets show every picture exactly as each board draws it
(RGB222 and RGB332 colours, 3x like the menu on the XGA screen).

QuickLook (qlmanage) renders each SVG at 4x the target size on white; the
script flood-fills that background from the border, crops to the computer,
averages it down to fit IMAGE_W x IMAGE_H and darkens the edges onto the
black menu background. Every pixel then goes straight to its nearest board
colour (luma first, hue kept), separately for RGB222 and RGB332; each build
includes its own board's data. A picture's palette lists the board colours
it uses (index 0 = keep the background); one byte holds an index in bits
0-6, bit 7 set means a byte with the run length - 2 follows.
"""
import os
import struct
import subprocess
import sys
import tempfile
import zlib

IMAGE_W, IMAGE_H = 148, 102          # the box a computer is fitted into
RENDER = 4                           # render at 4x, then average

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SVG_DIR = os.path.join(ROOT, "svg")
OUT = os.path.join(ROOT, "src", "platform", "machine_images.c")
PREVIEW_DIR = os.path.join(SVG_DIR, "preview")
PREVIEW_SCALE = 3

# picoM8 machine -> picture (only machines picoM8 emulates)
PICTURES = [
    ("ondra", "ondra.svg"),
    ("pmd85", "pmd.svg"),
    ("sapi1", "sapi.svg"),
    ("sordm5", "sord.svg"),
    ("msx1", "msx1.svg"),
    ("mz800", "mz800.svg"),
]


def read_png(path):
    """8-bit RGBA PNG (what QuickLook writes) -> (w, h, rows of RGBA tuples)."""
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos, idat, w = 8, b"", 0
    while pos < len(data):
        n, = struct.unpack(">I", data[pos:pos + 4])
        kind, chunk = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", chunk[:10])
            assert depth == 8 and ctype == 6, "expected RGBA PNG"
        elif kind == b"IDAT":
            idat += chunk
    raw, bpp, stride = zlib.decompress(idat), 4, w * 4
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(h):
        f, line = raw[i], bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + b) & 255
            elif f == 3: line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(line)
        prev = line
    return w, h, rows


def render(svg):
    """SVG -> list of rows of premultiplied (r, g, b, alpha) floats, cropped to
    the computer and scaled to fit IMAGE_W x IMAGE_H."""
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["qlmanage", "-t", "-s", str(IMAGE_W * RENDER), "-o", tmp, svg],
                       check=True, capture_output=True)
        png = os.path.join(tmp, os.path.basename(svg) + ".png")
        w, h, rows = read_png(png)
    # QuickLook paints the background white: flood-fill near-white pixels from
    # the border (white keys inside the body stay), the rest is the computer.
    def light(x, y):
        o = x * 4
        return min(rows[y][o], rows[y][o + 1], rows[y][o + 2]) >= 236
    back = bytearray(w * h)
    stack = [(x, y) for x in range(w) for y in (0, h - 1)] + \
            [(x, y) for y in range(h) for x in (0, w - 1)]
    while stack:
        x, y = stack.pop()
        if back[y * w + x] or not light(x, y):
            continue
        back[y * w + x] = 1
        if x > 0: stack.append((x - 1, y))
        if x < w - 1: stack.append((x + 1, y))
        if y > 0: stack.append((x, y - 1))
        if y < h - 1: stack.append((x, y + 1))
    ys = [y for y in range(h) if any(not back[y * w + x] for x in range(w))]
    xs = [x for x in range(w) if any(not back[y * w + x] for y in range(h))]
    x0, x1, y0, y1 = min(xs), max(xs) + 1, min(ys), max(ys) + 1
    scale = max((x1 - x0) / IMAGE_W, (y1 - y0) / IMAGE_H)
    ow, oh = int((x1 - x0) / scale), int((y1 - y0) / scale)
    out = []
    for y in range(oh):
        row = []
        for x in range(ow):
            r = g = b = a = n = 0
            for yy in range(y0 + int(y * scale), y0 + int((y + 1) * scale)):
                line = rows[yy]
                for xx in range(x0 + int(x * scale), x0 + int((x + 1) * scale)):
                    n += 1
                    if back[yy * w + xx]:
                        continue
                    r += line[xx * 4]; g += line[xx * 4 + 1]; b += line[xx * 4 + 2]
                    a += 1
            # Premultiplied average = the computer over the black background.
            row.append((r / n, g / n, b / n, a / n))
        out.append(row)
    return out


def load_png(path):
    """Hand-drawn PNG at menu size -> premultiplied rows (no resampling), or
    None when it does not fit the box."""
    w, h, rows = read_png(path)
    if w > IMAGE_W or h > IMAGE_H:
        print("skip", os.path.relpath(path, ROOT), "(%dx%d is larger than %dx%d)"
              % (w, h, IMAGE_W, IMAGE_H))
        return None
    return [[(line[x * 4] * line[x * 4 + 3] / 255.0, line[x * 4 + 1] * line[x * 4 + 3] / 255.0,
              line[x * 4 + 2] * line[x * 4 + 3] / 255.0, line[x * 4 + 3] / 255.0)
             for x in range(w)] for line in rows]


def picture(svg):
    """svg/<name>.png when hand-drawn at menu size, else the rendered SVG."""
    png = os.path.join(SVG_DIR, os.path.splitext(svg)[0] + ".png")
    if os.path.exists(png):
        image = load_png(png)
        if image is not None:
            return os.path.basename(png), image
    return svg, render(os.path.join(SVG_DIR, svg))


# Board colours: picoM8's VGA_RGB() quantisation per profile, and the
# nearest board colour by a perceptual distance (luma first, hue kept).
def board_colours(bits):
    rb, gb, bb = (2, 2, 2) if bits == 6 else (3, 3, 2)
    out = []
    for r in range(1 << rb):
        for g in range(1 << gb):
            for b in range(1 << bb):
                code = (r << (gb + bb)) | (g << bb) | b
                out.append((code, (r * 255 // ((1 << rb) - 1), g * 255 // ((1 << gb) - 1),
                                   b * 255 // ((1 << bb) - 1))))
    return out


def ycc(c):
    r, g, b = c
    y = 0.299 * r + 0.587 * g + 0.114 * b
    return y, 0.564 * (b - y), 0.713 * (r - y)


def nearest(colour, board):
    y, cb, cr = ycc(colour)
    def dist(entry):
        y2, cb2, cr2 = ycc(entry[1])
        return (y - y2) ** 2 + 2.0 * ((cb - cb2) ** 2 + (cr - cr2) ** 2)
    return min(board, key=dist)[0]


def encode(image, board):
    """One board: (palette of board codes, run bytes)."""
    cache, palette, index_of = {}, [0], {}
    pixels = []
    for row in image:
        for r, g, b, a in row:
            if a < 0.25:
                pixels.append(0)
                continue
            key = (int(r), int(g), int(b))     # edges stay premultiplied (darker)
            if key not in cache:
                cache[key] = nearest(key, board)
            code = cache[key]
            if code not in index_of:
                index_of[code] = len(palette)
                palette.append(code)
            pixels.append(index_of[code])
    assert len(palette) <= 128, "too many colours for 7-bit indices"
    runs, i = bytearray(), 0
    while i < len(pixels):
        c, n = pixels[i], 1
        while n < 257 and i + n < len(pixels) and pixels[i + n] == c:
            n += 1
        if n == 1:
            runs.append(c)
        else:
            runs += bytes((0x80 | c, n - 2))
        i += n
    return palette, bytes(runs)


def write_png(path, w, h, pixels):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend(pixels[y * w + x])
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(bytes(raw))) + chunk(b"IEND", b""))


def board_rgb(code, bits):
    if bits == 6:
        return (((code >> 4) & 3) * 85, ((code >> 2) & 3) * 85, (code & 3) * 85)
    return (((code >> 5) & 7) * 255 // 7, ((code >> 2) & 7) * 255 // 7, (code & 3) * 85)


def decode(runs, count):
    pixels, i = [], 0
    while len(pixels) < count:
        b = runs[i]
        i += 1
        n = 1
        if b & 0x80:
            n = runs[i] + 2
            i += 1
        pixels += [b & 0x7f] * n
    return pixels


def write_previews(pictures):
    """pictures[board label] = list of (width, height, palette, runs)."""
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    cell_w, cell_h, cols = IMAGE_W * PREVIEW_SCALE + 8, IMAGE_H * PREVIEW_SCALE + 8, 2
    for bits, label in ((6, "rgb222"), (8, "rgb332")):
        pics = pictures[label]
        rows = (len(pics) + cols - 1) // cols
        sheet = [(40, 40, 40)] * (cell_w * cols * cell_h * rows)
        for t, (w, h, palette, runs) in enumerate(pics):
            pixels = decode(runs, w * h)
            ox = (t % cols) * cell_w + 4 + (IMAGE_W - w) * PREVIEW_SCALE // 2
            oy = (t // cols) * cell_h + 4 + (IMAGE_H - h) * PREVIEW_SCALE // 2
            for y in range(h * PREVIEW_SCALE):
                base = (oy + y) * cell_w * cols + ox
                src = (y // PREVIEW_SCALE) * w
                for x in range(w * PREVIEW_SCALE):
                    i = pixels[src + x // PREVIEW_SCALE]
                    sheet[base + x] = board_rgb(palette[i], bits) if i else (0, 0, 0)
        path = os.path.join(PREVIEW_DIR, label + ".png")
        write_png(path, cell_w * cols, cell_h * rows, sheet)
        print("preview", os.path.relpath(path, ROOT))


def main():
    boards = (("rgb222", 6, board_colours(6)), ("rgb332", 8, board_colours(8)))
    images = [(name,) + picture(svg) for name, svg in PICTURES]
    lines = [
        "// machine_images.c - GENERATED by scripts/machine_images.py from svg/;",
        "// do not edit. Computer pictures for the machine menu, per board.",
        '#include "machine_images.h"',
        '#include "vga_color.h"',
        "",
    ]
    previews = {}
    for label, bits, board in boards:
        lines.append("#%s PICOM8_VGA_RGB_BITS == %d" % ("if" if bits == 6 else "elif", bits))
        lines.append("")
        total, previews[label] = 0, []
        for name, svg, image in images:
            palette, runs = encode(image, board)
            w, h = len(image[0]), len(image)
            total += len(runs) + len(palette)
            previews[label].append((w, h, palette, runs))
            lines.append("static const uint8_t %s_palette[%d] = { %s };" % (
                name, len(palette), ", ".join("0x%02x" % c for c in palette)))
            lines.append("static const uint8_t %s_runs[%d] = {" % (name, len(runs)))
            for i in range(0, len(runs), 16):
                lines.append("    " + ", ".join("0x%02x" % b for b in runs[i:i + 16]) + ",")
            lines.append("};")
            lines.append("const machine_image_t machine_image_%s = {" % name)
            lines.append("    .width = %d, .height = %d, .palette = %s_palette," % (w, h, name))
            lines.append("    .runs = %s_runs, .run_count = %d," % (name, len(runs)))
            lines.append("};")
            lines.append("")
            print("%s %-8s %-10s %dx%d, %2d colours, %5d bytes" % (
                label, name, svg, w, h, len(palette) - 1, len(runs) + len(palette)))
        print("%s total %d bytes" % (label, total))
    lines.append("#endif")
    open(OUT, "w").write("\n".join(lines) + "\n")
    print("->", os.path.relpath(OUT, ROOT))
    if "--preview" in sys.argv[1:]:
        write_previews(previews)


if __name__ == "__main__":
    sys.exit(main())
