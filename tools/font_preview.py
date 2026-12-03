#!/usr/bin/env python3
"""Frames of a reply being typed, drawn from a baked .wfont exactly as the board will draw it.

The point is to judge the look before any C: the same trimmed 4-bit masks, the same pen
advances, a line width taken from the circle's chord, a per-glyph fade and, as an option, a
soft halo. Frames land as PNGs and can be opened side by side.

    python3 tools/font_preview.py build/font/title.wfont build/font/body.wfont build/font/out
    python3 tools/font_preview.py ... --glow
"""

import math
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from font_bake import nibble, read

WIDTH = 466
HEIGHT = 466
MARGIN = 34
LINE_GAP = 6
STEP_US = 24000  # a character every 24 ms
FADE_US = 130000  # takes this long to come up


def smoothstep(u):
    u = min(1.0, max(0.0, u))
    return u * u * (3.0 - 2.0 * u)


def chord(y, line):
    """How wide a line of text may be at this y on a round panel."""
    radius = WIDTH / 2.0
    dy = (y + line / 2.0) - radius
    return 2.0 * math.sqrt(max(0.0, radius * radius - dy * dy)) - 2 * MARGIN


def is_cjk(code):
    return 0x3040 <= code <= 0x30FF or 0x4E00 <= code <= 0x9FFF or 0xAC00 <= code <= 0xD7AF


def layout(atlas, text, top):
    """Glyphs in the order they are typed, already placed; a word too long is cut."""
    lines = []
    pen = 0.0
    line_y = top
    line_width = chord(line_y, atlas["line"])
    placed = []
    line = []

    for char in text:
        if char == "\n":
            lines.append((line, line_y, pen))
            line, pen = [], 0.0
            line_y += atlas["line"] + LINE_GAP
            line_width = chord(line_y, atlas["line"])
            continue

        glyph = atlas["glyphs"].get(ord(char))
        adv = glyph["adv"] if glyph else 0

        if char == " ":
            line.append((char, pen, line_y, adv))
            pen += adv
            continue

        if pen + adv > line_width and line:
            # Wrap before the word that does not fit, not inside it
            back = 0
            for index in range(len(line) - 1, -1, -1):
                if line[index][0] == " ":
                    back = index
                    break
            carry = line[back + 1 :] if back else []
            line = line[:back]
            lines.append((line, line_y, sum(item[3] for item in line)))
            line_y += atlas["line"] + LINE_GAP
            line_width = chord(line_y, atlas["line"])
            pen = 0.0
            line = []
            for item in carry:
                line.append((item[0], pen, line_y, item[3]))
                pen += item[3]

        line.append((char, pen, line_y, adv))
        pen += adv

    if line:
        lines.append((line, line_y, pen))

    for index, (glyphs, y, width) in enumerate(lines):
        left = (WIDTH - width) / 2.0
        for char, x, line_y_of, adv in glyphs:
            placed.append((char, left + x, line_y_of, index))
    return placed, len(lines), atlas["line"]


def place_at(atlas, text, top):
    return layout(atlas, text, top)[0]


def place(atlas, text):
    """Vertical centering needs the line count, which needs the start, so settle it by rounds."""
    top = HEIGHT / 2.0 - atlas["line"]
    for _ in range(3):
        placed, count, line = layout(atlas, text, top)
        block = count * line + max(0, count - 1) * LINE_GAP
        next_top = (HEIGHT - block) / 2.0
        if abs(next_top - top) < 0.5:
            break
        top = next_top
    return placed


def blur(rows, width, height, passes=2):
    """A 3x3 box twice: the halo of a glyph, cheap enough for a preview."""
    out = [row[:] for row in rows]
    for _ in range(passes):
        source = [row[:] for row in out]
        for y in range(height):
            for x in range(width):
                total = 0
                count = 0
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        sy, sx = y + dy, x + dx
                        if 0 <= sy < height and 0 <= sx < width:
                            total += source[sy][sx]
                            count += 1
                out[y][x] = total // count
    return out


def draw(atlas, canvas, char, x, y, alpha, glow, passes=2):
    glyph = atlas["glyphs"].get(ord(char))
    if not glyph or not glyph["w"] or alpha <= 0:
        return

    ox, oy = int(round(x)) + glyph["ox"], int(round(y)) + glyph["oy"]
    width, height = glyph["w"], glyph["h"]

    if glow:
        cell = [[nibble(glyph, gx, gy) * 17 for gx in range(width)] for gy in range(height)]
        halo = blur(cell, width, height, passes)
        amount = glow * alpha * 0.55
        for gy in range(height):
            for gx in range(width):
                add(canvas, ox + gx, oy + gy, int(halo[gy][gx] * amount))

    for gy in range(height):
        for gx in range(width):
            add(canvas, ox + gx, oy + gy, int(nibble(glyph, gx, gy) * 17 * alpha))


def add(canvas, x, y, value):
    if not 0 <= x < WIDTH or not 0 <= y < HEIGHT or value <= 0:
        return
    # The panel is round: what falls outside the glass is not lit
    dx, dy = x - WIDTH / 2.0 + 0.5, y - HEIGHT / 2.0 + 0.5
    if dx * dx + dy * dy > (WIDTH / 2.0) ** 2:
        return
    row = canvas[y]
    row[x] = min(255, row[x] + value)


def write_png(path, canvas):
    raw = bytearray()
    for row in canvas:
        raw.append(0)
        raw += bytes(row)

    def chunk(kind, body):
        return (
            struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
        )

    header = struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 0, 0, 0, 0)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
    data += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as file:
        file.write(data)


def frames(title, reply, out, glow, text, passes=2):
    title_atlas = read(title)
    body_atlas = read(reply)

    placed_body = place(body_atlas, text)
    _, count, line = layout(body_atlas, text, 0)
    block = count * line + max(0, count - 1) * LINE_GAP
    title_line = title_atlas["line"]

    # The glass is round: keep the block inside the chords, not just inside the square
    top = max((HEIGHT - title_line - LINE_GAP - block) / 2.0, 74)
    title_y = top
    body_y = top + title_line + LINE_GAP
    placed_body = place_at(body_atlas, text, body_y)

    placed = [
        (title_atlas, char, x, title_y)
        for char, x, y, _ in place_at(title_atlas, "Облачко", title_y)
    ]
    placed += [(body_atlas, char, x, y) for char, x, y, _ in placed_body]

    span = len(placed) * STEP_US + FADE_US
    shots = [0.2, 0.45, 0.75, 1.0]

    for number, share in enumerate(shots):
        now = span * share
        canvas = [[0] * WIDTH for _ in range(HEIGHT)]
        for order, (atlas, char, x, y) in enumerate(placed):
            age = now - order * STEP_US
            if age <= 0:
                continue
            draw(atlas, canvas, char, x, y, smoothstep(age / FADE_US), glow, passes)
        name = "typing-glow" if glow else "typing"
        write_png(os.path.join(out, f"{name}-{number}.png"), canvas)

    print(f"{len(placed)} glyphs, {count} lines, {span / 1e6:.2f} s to type, {len(shots)} frames")


def main(argv):
    if len(argv) < 4:
        print(__doc__.strip().split("\n\n")[1], file=sys.stderr)
        return 2
    title, body, out = argv[1], argv[2], argv[3]
    glow, passes = 0.0, 2
    for arg in argv:
        if arg.startswith("--glow"):
            glow, passes = 1.0, 2
            if "=" in arg:
                parts = arg.split("=", 1)[1].split(",")
                glow = float(parts[0])
                passes = int(parts[1]) if len(parts) > 1 else 2
    text = os.environ.get(
        "FONT_PREVIEW_TEXT", "Привет! Сегодня 8 420 шагов — это около 6 км. Так держать!"
    )
    frames(title, body, out, glow, text, passes)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
