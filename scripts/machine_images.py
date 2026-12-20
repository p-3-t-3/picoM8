#!/usr/bin/env python3
"""Computer pictures for the machine menu: pictures/*.png -> src/platform/machine_images.c

Run after changing a picture (it is not part of the build; the generated C
file is committed). Plain Python 3, no extra packages:

    python3 scripts/machine_images.py            # writes the C file
    python3 scripts/machine_images.py --preview  # also pictures/preview/*.png

Each computer is a hand-drawn pictures/<machine>.png, at most IMAGE_W x
IMAGE_H (148 x 102) pixels, taken pixel for pixel without any scaling.
Any 8-bit PNG works (RGB, RGBA, grey, or indexed with or without
transparency; not interlaced). A pixel with alpha below 50 % is background
(the menu's black); every other pixel goes to its nearest board colour
(luma first, hue kept), separately for RGB222 and RGB332, and each build
includes its own board's data. Draw with the board colours (components
0/85/170/255 for RGB222) to see exactly what the 64-colour board shows:
the script lists how many colours of each picture are not on a board's
grid. A missing or too large picture leaves that computer without one.

The preview sheets show every picture exactly as each board draws it
(RGB222 and RGB332 colours, 3x like the menu on the XGA screen).

A picture's palette lists the board colours it uses (index 0 = keep the
background); one byte holds an index in bits 0-6, bit 7 set means a byte
with the run length - 2 follows.
"""
import os
import struct
import sys
import zlib

IMAGE_W, IMAGE_H = 148, 102          # the menu's picture box

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PICTURE_DIR = os.path.join(ROOT, "pictures")
OUT = os.path.join(ROOT, "src", "platform", "machine_images.c")
PREVIEW_DIR = os.path.join(PICTURE_DIR, "preview")
PREVIEW_SCALE = 3

# picoM8 machines, in menu order; the picture is pictures/<machine>.png
MACHINES = ["ondra", "pmd85", "mato", "sapi1", "sordm5", "msx1", "mz800"]


def read_png(path):
    """8-bit (or indexed 1/2/4-bit) PNG -> (w, h, rows of (r, g, b, a))."""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG file")
    pos, idat, plte, trns = 8, b"", b"", b""
    w = h = depth = ctype = 0
    while pos < len(data):
        n, = struct.unpack(">I", data[pos:pos + 4])
        kind, chunk = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", chunk[:13])
            if interlace:
                raise ValueError("interlaced PNG; save it without interlacing")
        elif kind == b"PLTE":
            plte = chunk
        elif kind == b"tRNS":
            trns = chunk
        elif kind == b"IDAT":
            idat += chunk
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(ctype)
    if channels is None or (depth != 8 and not (ctype == 3 and depth in (1, 2, 4))):
        raise ValueError("unsupported PNG (%d-bit, colour type %d); save as 8-bit"
                         % (depth, ctype))
    bits = depth * channels
    bpp, stride = max(1, bits // 8), (w * bits + 7) // 8
    raw = zlib.decompress(idat)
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
        prev = line
        row = []
        for x in range(w):
            if ctype == 3:
                per = 8 // depth
                k = (line[x // per] >> ((per - 1 - x % per) * depth)) & ((1 << depth) - 1)
                r, g, b = plte[k * 3:k * 3 + 3]
                row.append((r, g, b, trns[k] if k < len(trns) else 255))
            elif ctype == 0:
                v = line[x]
                row.append((v, v, v, 0 if trns and v == struct.unpack(">H", trns[:2])[0] else 255))
            elif ctype == 4:
                row.append((line[x * 2], line[x * 2], line[x * 2], line[x * 2 + 1]))
            elif ctype == 2:
                r, g, b = line[x * 3:x * 3 + 3]
                key = trns and (r, g, b) == struct.unpack(">HHH", trns[:6])
                row.append((r, g, b, 0 if key else 255))
            else:
                row.append(tuple(line[x * 4:x * 4 + 4]))
        rows.append(row)
    return w, h, rows


def picture(name):
    """pictures/<name>.png -> (file name, rows of (r, g, b) or None for
    background), or (file name, None) when there is no usable picture."""
    file = name + ".png"
    path = os.path.join(PICTURE_DIR, file)
    if not os.path.exists(path):
        print("warning: no pictures/%s, %s gets no picture" % (file, name))
        return file, None
    try:
        w, h, rows = read_png(path)
    except (ValueError, zlib.error) as e:
        print("warning: pictures/%s: %s; %s gets no picture" % (file, e, name))
        return file, None
    if w > IMAGE_W or h > IMAGE_H:
        print("warning: pictures/%s is %dx%d, larger than %dx%d; %s gets no picture"
              % (file, w, h, IMAGE_W, IMAGE_H, name))
        return file, None
    return file, [[(r, g, b) if a >= 128 else None for r, g, b, a in row] for row in rows]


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


def off_grid(image, board):
    """Colours of a picture that are not exactly a board colour."""
    exact = set(rgb for _, rgb in board)
    return len(set(c for row in image for c in row if c is not None and c not in exact))


def encode(image, board):
    """One board: (palette of board codes, run bytes)."""
    cache, palette, index_of = {}, [0], {}
    pixels = []
    for row in image:
        for key in row:
            if key is None:
                pixels.append(0)
                continue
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
        if not pics:
            continue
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
    images = [(name,) + picture(name) for name in MACHINES]
    lines = [
        "// machine_images.c - GENERATED by scripts/machine_images.py from pictures/;",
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
        for name, file, image in images:
            if image is None:
                lines.append("const machine_image_t machine_image_%s = { 0 };   // no picture" % name)
                lines.append("")
                continue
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
            off = off_grid(image, board)
            print("%s %-8s %-11s %dx%d, %2d colours, %5d bytes%s" % (
                label, name, file, w, h, len(palette) - 1, len(runs) + len(palette),
                ", %d colours off the board grid" % off if off else ""))
        print("%s total %d bytes" % (label, total))
    lines.append("#endif")
    open(OUT, "w").write("\n".join(lines) + "\n")
    print("->", os.path.relpath(OUT, ROOT))
    if "--preview" in sys.argv[1:]:
        write_previews(previews)


if __name__ == "__main__":
    sys.exit(main())
