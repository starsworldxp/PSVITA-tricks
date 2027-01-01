"""Makes app/font.h: the letters as pictures, from Inter (SIL Open Font License).

Needs pillow, fonttools and brotli. make_font.py FOLDER, with the files
inter-latin-{400,500,600,700}-normal.woff2 of the npm package @fontsource/inter.
"""
import io
import os
import sys
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STYLES = (("TITLE", 700, 36), ("HEAD", 700, 26), ("SUB", 700, 22), ("LABEL", 600, 20), ("BODY", 400, 19), ("TINY", 500, 16))
UP = 8  # each letter is drawn this much larger, then made smaller, for even edges
out = ["/* Made by tools/make_font.py from Inter (SIL Open Font License, see THIRD_PARTY.md). */",
       "/* advance: in 64ths of a dot. Two dots to a byte, each of 16 steps, the left one low. */",
       "typedef struct { unsigned char w, h; signed char left, top; short advance; int at; } Glyph;",
       "typedef struct { int line; const Glyph *glyph; const unsigned char *px; } Font;",
       "enum { " + ", ".join(s[0] for s in STYLES) + " };"]
fonts = []
for name, weight, size in STYLES:
    f = TTFont(f"{sys.argv[1]}/inter-latin-{weight}-normal.woff2")
    f.flavor = None
    ttf = io.BytesIO()
    f.save(ttf)
    ttf.seek(0)
    font = ImageFont.truetype(ttf, size * UP)
    tight = -0.018 * size  # large, heavy letters look better closer together
    data, glyphs = bytearray(), []
    for c in map(chr, range(32, 127)):
        l, t, r, b = font.getbbox(c)
        l, t, r, b = l // UP, t // UP, -(-r // UP), -(-b // UP)
        w, h = (r - l, b - t) if c != " " else (0, 0)
        glyphs.append((w, h, l, t, round((font.getlength(c) / UP + tight) * 64), len(data)))
        if not w:
            continue
        im = Image.new("L", (w * UP, h * UP))
        ImageDraw.Draw(im).text((-l * UP, -t * UP), c, font=font, fill=255)
        px = [round(v / 17) for v in im.resize((w, h), Image.BOX).tobytes()]
        px += [0] * (len(px) % 2)
        data += bytes(a | b << 4 for a, b in zip(px[::2], px[1::2]))
    low = name.lower()
    out.append(f"static const Glyph {low}_glyph[] = {{" + ",".join("{%d,%d,%d,%d,%d,%d}" % g for g in glyphs) + "};")
    out.append(f"static const unsigned char {low}_px[] = {{")
    out += [",".join(map(str, data[i:i + 40])) + "," for i in range(0, len(data), 40)]
    out.append("};")
    fonts.append(f"{{{round(size * 1.38)}, {low}_glyph, {low}_px}}")
out.append("static const Font FONTS[] = {" + ", ".join(fonts) + "};")
open(root + "/app/font.h", "w").write("\n".join(out) + "\n")
