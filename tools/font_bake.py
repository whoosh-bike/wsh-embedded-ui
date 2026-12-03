#!/usr/bin/env python3
"""A font packed for the board: trimmed 4-bit glyph masks, baked here instead of on the MCU.

HarfBuzz does the shaping and the rasterising (hb-shape for advances and bearings, hb-view for
the ink), so the tool needs no Python packages. Each glyph keeps only its ink box: w, h, its
offset from the pen and from the line top, the pen advance, its coverage packed two pixels to a
byte, and the first and last inked column of every row so the board skips empty runs.

    python3 tools/font_bake.py assets/fonts/GoogleSansFlex.ttf 40 build/font/body.wfont \
        --axes wght=620 --fallback assets/fonts/Nunito-Bold.ttf:700 --sets latin,cyrillic,punct

Several sizes are several files: a 4-bit mask is drawn at the size it was baked for.
"""

import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib

MAGIC = b"WFNT"
VERSION = 2
# magic, version, glyphs, line height, baseline from the line top, bits size, ext size
HEADER = struct.Struct("<4s4H2I")
# code, bits offset, ext offset, advance, width, height, left of the pen, top of the line
GLYPH = struct.Struct("<3IHBBbb2x")
EMPTY_ROW = (1, 0)

SETS = {
    "latin": [chr(c) for c in range(0x20, 0x7F)],
    "cyrillic": [chr(c) for c in range(0x410, 0x450)] + ["Ё", "ё"],
    "cyrillic_full": [chr(c) for c in range(0x400, 0x500)],
    "punct": list("«»—–…№“”‘’"),
    # Between any two of these a line may break: the scripts write without spaces
    "cjk": [chr(c) for c in range(0x4E00, 0xA000)],
}


# Where the intermediates go: the build's own directory, so two bakes of one build never share
# a file, and a sandboxed TMPDIR cannot break them
WORKDIR = None


class BakeError(Exception):
    pass


def run(*args):
    result = subprocess.run(args, check=False, capture_output=True)
    if result.returncode != 0:
        raise BakeError(f"{args[0]}: {result.stderr.decode(errors='replace').strip()}")
    return result.stdout


def read_png(path):
    """An 8-bit grey or colour PNG into (width, height, grey rows), the filters undone."""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise BakeError(f"{path}: not a PNG")

    width = height = depth = color = 0
    idat = b""
    at = 8
    while at < len(data):
        size = struct.unpack(">I", data[at : at + 4])[0]
        kind = data[at + 4 : at + 8]
        body = data[at + 8 : at + 8 + size]
        if kind == b"IHDR":
            width, height, depth, color = struct.unpack(">IIBB", body[:10])
        elif kind == b"IDAT":
            idat += body
        at += 12 + size

    if depth != 8 or color not in (0, 2, 4, 6):
        raise BakeError(f"{path}: only 8-bit grey or colour PNG")
    channels = {0: 1, 2: 3, 4: 2, 6: 4}[color]
    stride = width * channels
    raw = zlib.decompress(idat)

    rows = []
    previous = bytearray(stride)
    at = 0
    for _ in range(height):
        filter = raw[at]
        line = bytearray(raw[at + 1 : at + 1 + stride])
        at += 1 + stride
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            corner = previous[i - channels] if i >= channels else 0
            if filter == 1:
                line[i] = (line[i] + left) & 0xFF
            elif filter == 2:
                line[i] = (line[i] + up) & 0xFF
            elif filter == 3:
                line[i] = (line[i] + ((left + up) >> 1)) & 0xFF
            elif filter == 4:
                estimate = left + up - corner
                da, db, dc = abs(estimate - left), abs(estimate - up), abs(estimate - corner)
                near = left if da <= db and da <= dc else (up if db <= dc else corner)
                line[i] = (line[i] + near) & 0xFF
            elif filter != 0:
                raise BakeError(f"{path}: filter {filter}")
        rows.append([line[x * channels] for x in range(width)])
        previous = line

    return width, height, rows


class Face:
    """One font file at one size: shaping metrics and the ink of a code point."""

    def __init__(self, path, size, axes=""):
        self.path = path
        self.size = size
        self.axes = axes
        self.cache = {}
        # Every bake its own file: ninja runs the body and the title at once
        self.work = tempfile.mkdtemp(prefix="wfont-")
        self.line, self.ascent = self.measure_line()

    def shape(self, char):
        args = [
            "hb-shape",
            "--show-extents",
            "--output-format=json",
            "--font-size",
            str(self.size),
            "--features=-kern,-liga,-clig",
        ]
        if self.axes:
            args.append(f"--variations={self.axes}")
        glyphs = json.loads(run(*args, self.path, char))
        glyph = glyphs[0]
        return {
            "gid": str(glyph["g"]),
            "adv": int(glyph["ax"]),
            "xb": int(glyph["xb"]),
            "yb": int(glyph["yb"]),
            "w": int(glyph["w"]),
            "h": int(glyph["h"]),
        }

    def raw(self, char):
        """Coverage rows with the pen at x = -min(0, xb), the baseline at ascent from the top."""
        if char in self.cache:
            return self.cache[char]

        metric = self.shape(char)
        path = os.path.join(self.work, f"glyph-{os.getpid()}.png")
        args = [
            "hb-view",
            "--font-file",
            self.path,
            "--text",
            char,
            "--font-size",
            str(self.size),
            "--margin=0",
            "--output-file",
            path,
            "--output-format=png",
        ]
        if self.axes:
            args.append(f"--variations={self.axes}")
        run(*args)
        width, height, rows = read_png(path)
        # hb-view paints dark ink and keeps a white margin: the board wants coverage
        coverage = [[255 - v for v in row] for row in rows]
        self.cache[char] = (metric, coverage)
        return metric, coverage

    def measure_line(self):
        """The line box and the baseline, taken from a capital that the hinting keeps exact."""
        metric, coverage = self.raw("H")
        line = len(coverage)
        top = next((y for y in range(line) if any(coverage[y])), None)
        if top is None:
            raise BakeError(f"{self.path}: no ink in 'H'")
        return line, top + metric["yb"]


def load_face(spec):
    path, _, size = spec.rpartition(":")
    return Face(path, int(size))


def cap_height(face):
    _, coverage = face.raw("H")
    rows = [y for y in range(len(coverage)) if any(coverage[y])]
    return rows[-1] - rows[0] + 1 if rows else 0


def quantise(value):
    return (value * 15 + 127) // 255


def bake(main, size, sets, fallback=None, fallback_weight=""):
    chars = []
    for name in sets.split(","):
        if name not in SETS:
            raise BakeError(f"unknown set {name!r}: {', '.join(SETS)}")
        chars += SETS[name]
    chars = list(dict.fromkeys(chars))

    faces = [main]
    if fallback:
        spare = Face(fallback, size)
        # A fallback's capitals must be as tall as the main font's, so a line does not jump
        main_cap, spare_cap = cap_height(main), cap_height(spare)
        if not main_cap or not spare_cap:
            raise BakeError("capitals are empty: is the text really there?")
        spare.size = max(1, round(size * main_cap / spare_cap))
        spare.cache.clear()
        spare.axes = fallback_weight
        spare.line, spare.ascent = spare.measure_line()
        faces.append(spare)

    glyphs = []
    missing = []
    for char in chars:
        metric, coverage = main.raw(char)
        source = main
        if metric["gid"] == ".notdef" and char != " " and len(faces) > 1:
            metric, coverage = faces[1].raw(char)
            source = faces[1]
        if metric["gid"] == ".notdef" and char != " ":
            missing.append(char)
            continue

        box = ink_box(coverage)
        if box is None:
            glyphs.append(
                {
                    "code": ord(char),
                    "adv": metric["adv"],
                    "w": 0,
                    "h": 0,
                    "ox": 0,
                    "oy": 0,
                    "bits": b"",
                    "ext": b"",
                }
            )
            continue

        x0, y0, x1, y1 = box
        width, height = x1 - x0 + 1, y1 - y0 + 1
        left = x0 + min(0, metric["xb"])
        # The line top is the main font's, so a fallback keeps the shared baseline
        top = main.ascent - (source.ascent - y0)
        glyphs.append(
            {
                "code": ord(char),
                "adv": metric["adv"],
                "w": width,
                "h": height,
                "ox": left,
                "oy": top,
                "bits": pack4(coverage, box),
                "ext": extents(coverage, box),
            }
        )

    glyphs.sort(key=lambda g: g["code"])
    return {
        "line": main.line,
        "ascent": main.ascent,
        "glyphs": glyphs,
        "missing": missing,
    }


def bake_look(font, size, sets, axes="", pixel=1, glow=None):
    """Bake with Pillow at the panel's own scale: a crisp pixel grid and a baked halo."""
    import numpy as np
    from PIL import Image, ImageDraw, ImageFilter, ImageFont

    face = ImageFont.truetype(font, size)
    if axes:
        tags = {a.split("=")[0]: float(a.split("=")[1]) for a in axes.split(",")}
        try:
            names = [a["name"] for a in face.get_variation_axes()]
            face.set_variation_by_axes([tags.get(n, 0.0) for n in names])
        except OSError:
            try:
                face.set_variation_by_name("Bold" if tags.get("wght", 400) >= 600 else "Regular")
            except OSError:
                pass

    ascent, descent = face.getmetrics()
    sd1 = glow[0] * pixel if glow else 0.0
    sd2 = glow[1] * pixel if glow else 0.0
    gain = (glow[2] if len(glow) > 2 else 0.55) if glow else 0.0
    pad = int(np.ceil(3 * sd2)) if glow else 0

    BAYER4 = (
        np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32) / 16.0
        - 15.0 / 32.0
    )

    chars = []
    for name in sets.split(","):
        if name not in SETS:
            raise BakeError(f"unknown set {name!r}: {', '.join(SETS)}")
        chars += SETS[name]
    chars = list(dict.fromkeys(chars))

    glyphs, missing = [], []
    line = (ascent + descent) * pixel
    for char in chars:
        adv = round(face.getlength(char))
        margin = 2
        # A diaeresis or a caron sits above the font's ascent: the canvas keeps room for it
        above = ascent + 2 * margin
        w1 = max(1, adv) + 2 * margin
        h1 = above + descent + 2 * margin
        ink = Image.new("L", (w1, h1), 0)
        ImageDraw.Draw(ink).text((margin, above), char, font=face, fill=255, anchor="ls")
        a = np.array(ink)

        if pixel > 1:
            a = np.where(a >= 128, 255, 0).astype(np.uint8)
            a = np.repeat(np.repeat(a, pixel, axis=0), pixel, axis=1)

        pen_x = margin * pixel
        top_y = 2 * margin * pixel

        if glow and a.any():
            a = np.pad(a, pad)
            pen_x += pad
            top_y += pad
            img = Image.fromarray(a)
            b1 = np.array(img.filter(ImageFilter.GaussianBlur(sd1)), np.float32) / 255.0
            b2 = np.array(img.filter(ImageFilter.GaussianBlur(sd2)), np.float32) / 255.0
            core = a.astype(np.float32) / 255.0
            halo = 1.0 - (1.0 - b2) * (1.0 - b1) ** 2
            merged = np.maximum(core, halo * gain) * 255.0
            bh, bw = merged.shape
            bayer = np.tile(BAYER4, ((bh + 3) // 4, (bw + 3) // 4))[:bh, :bw]
            soft = (merged > 0) & (merged < 255)
            a = np.clip(np.round(merged + bayer * (255.0 / 15.0) * soft), 0, 255).astype(np.uint8)

        rows = a.tolist()
        box = ink_box(rows)
        if box is None:
            glyphs.append(
                {
                    "code": ord(char),
                    "adv": adv * pixel,
                    "w": 0,
                    "h": 0,
                    "ox": 0,
                    "oy": 0,
                    "bits": b"",
                    "ext": b"",
                }
            )
            continue

        x0, y0, x1, y1 = box
        glyphs.append(
            {
                "code": ord(char),
                "adv": adv * pixel,
                "w": x1 - x0 + 1,
                "h": y1 - y0 + 1,
                "ox": x0 - pen_x,
                "oy": y0 - top_y,
                "bits": pack4(rows, box),
                "ext": extents(rows, box),
            }
        )
    glyphs.sort(key=lambda g: g["code"])
    return {"line": line, "ascent": ascent * pixel, "glyphs": glyphs, "missing": missing}


def ink_box(coverage):
    rows = [y for y in range(len(coverage)) if any(coverage[y])]
    if not rows:
        return None
    cols = [x for x in range(len(coverage[0])) if any(row[x] for row in coverage)]
    return min(cols), rows[0], max(cols), rows[-1]


def pack4(coverage, box):
    """Two pixels to a byte, the left one in the high nibble, rows padded to a whole byte."""
    x0, y0, x1, y1 = box
    width, height = x1 - x0 + 1, y1 - y0 + 1
    out = bytearray((width * height + 1) // 2)
    at = 0
    for y in range(height):
        for x in range(width):
            value = quantise(coverage[y0 + y][x0 + x])
            if at % 2 == 0:
                out[at // 2] = value << 4
            else:
                out[at // 2] |= value
            at += 1
    return bytes(out)


def extents(coverage, box):
    """First and last inked column of each row; an empty row is (1, 0)."""
    x0, y0, x1, y1 = box
    out = bytearray()
    for y in range(y0, y1 + 1):
        columns = [x for x in range(x0, x1 + 1) if quantise(coverage[y][x])]
        first, last = (columns[0] - x0, columns[-1] - x0) if columns else EMPTY_ROW
        out += bytes((first, last))
    return bytes(out)


def write(result, path):
    bits = bytearray()
    ext = bytearray()
    records = []
    for glyph in result["glyphs"]:
        records.append(
            GLYPH.pack(
                glyph["code"],
                len(bits),
                len(ext),
                glyph["adv"],
                glyph["w"],
                glyph["h"],
                glyph["ox"],
                glyph["oy"],
            )
        )
        bits += glyph["bits"]
        ext += glyph["ext"]

    header = HEADER.pack(
        MAGIC, VERSION, len(records), result["line"], result["ascent"], len(bits), len(ext)
    )
    body = bytearray(header) + b"".join(records) + bits + ext

    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as file:
        file.write(body)
    return len(body)


def read(path):
    """The pack as the board sees it: header, glyph records, and their masks."""
    data = open(path, "rb").read()
    magic, version, glyphs, line, ascent, bits_size, ext_size = HEADER.unpack_from(data)
    if magic != MAGIC or version != VERSION:
        raise BakeError(f"{path}: not a version {VERSION} pack")
    records_at = HEADER.size
    bits_at = records_at + glyphs * GLYPH.size
    ext_at = bits_at + bits_size
    if ext_at + ext_size != len(data):
        raise BakeError(f"{path}: the sections do not add up to the file")

    table = {}
    for index in range(glyphs):
        code, bits_off, ext_off, adv, w, h, ox, oy = GLYPH.unpack_from(
            data, records_at + index * GLYPH.size
        )
        size = (w * h + 1) // 2
        table[code] = {
            "adv": adv,
            "w": w,
            "h": h,
            "ox": ox,
            "oy": oy,
            "bits": data[bits_at + bits_off : bits_at + bits_off + size],
            "ext": data[ext_at + ext_off : ext_at + ext_off + 2 * h],
        }
    return {"line": line, "ascent": ascent, "glyphs": table}


def nibble(glyph, x, y):
    at = y * glyph["w"] + x
    value = glyph["bits"][at // 2]
    return value >> 4 if at % 2 == 0 else value & 0x0F


def main(argv):
    args = argv[1:]
    if len(args) < 3:
        print(__doc__.strip().split("\n\n")[1], file=sys.stderr)
        return 2

    font, size, out = args[0], int(args[1]), args[2]
    sets, axes, fallback, weight = "latin,cyrillic,punct", "", "", ""
    pixel, glow = 1, None
    at = 3
    while at < len(args):
        if args[at] == "--sets":
            sets = args[at + 1]
        elif args[at] == "--axes":
            axes = args[at + 1]
        elif args[at] == "--fallback":
            fallback = args[at + 1]
        elif args[at] == "--fallback-weight":
            weight = args[at + 1]
        elif args[at] == "--pixel":
            pixel = int(args[at + 1])
        elif args[at] == "--glow":
            glow = [float(v) for v in args[at + 1].split(":")]
        else:
            raise BakeError(f"unknown option {args[at]}")
        at += 2

    if pixel > 1 or glow:
        result = bake_look(font, size, sets, axes, pixel, glow)
    else:
        main_face = Face(font, size, axes)
        result = bake(main_face, size, sets, fallback, weight)
    total = write(result, out)

    print(
        f"{out}: {len(result['glyphs'])} glyphs at {size} px"
        f"{' x' + str(pixel) if pixel > 1 else ''}, line {result['line']}, "
        f"baseline {result['ascent']}, {total / 1024:.1f} KB"
    )
    if result["missing"]:
        print(f"missing in the font: {''.join(result['missing'])}", file=sys.stderr)

    packed = read(out)
    widths = sum(g["adv"] for g in packed["glyphs"].values())
    print(f"check: {len(packed['glyphs'])} readable, total advance {widths} px")
    empty = [chr(c) for c, g in packed["glyphs"].items() if g["w"] and not g["bits"]]
    return 1 if empty else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
