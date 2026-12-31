"""Makes app/font.h (letters as pictures, from DejaVu Sans) and the bubble's icon."""
import sys
from PIL import Image, ImageDraw, ImageFont

FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
root = sys.argv[1]
out = ["/* Made by tools/make_assets.py from DejaVu Sans (free licence, dejavu-fonts.github.io). */",
       "typedef struct { short w, h, left, top, advance; int at; } Glyph;",
       "typedef struct { int line; const Glyph *glyph; const unsigned char *px; } Font;"]
for name, size in (("small", 18), ("big", 30)):
    f = ImageFont.truetype(FONT, size)
    data, glyphs = bytearray(), []
    for c in map(chr, range(32, 127)):
        l, t, r, b = f.getbbox(c)
        w, h = max(0, r - l), max(0, b - t)
        im = Image.new("L", (max(1, w), max(1, h)))
        ImageDraw.Draw(im).text((-l, -t), c, font=f, fill=255)
        glyphs.append((w, h, l, t, round(f.getlength(c)), len(data)))
        if w and h:
            data += im.tobytes()
    out.append(f"static const Glyph {name}_glyph[] = {{" + ",".join("{%d,%d,%d,%d,%d,%d}" % g for g in glyphs) + "};")
    out.append(f"static const unsigned char {name}_px[] = {{")
    out += [",".join(map(str, data[i:i + 32])) + "," for i in range(0, len(data), 32)]
    out.append("};")
    out.append(f"static const Font {name} = {{{sum(f.getmetrics())}, {name}_glyph, {name}_px}};")
open(root + "/app/font.h", "w").write("\n".join(out) + "\n")

S = 4
im = Image.new("RGB", (128 * S, 128 * S), "#1b1f2a")
d = ImageDraw.Draw(im)
for i, c in enumerate(("#e5484d", "#f5a623", "#30a46c", "#0091ff", "#8e4ec6", "#ec5990")):
    d.pieslice((22 * S, 22 * S, 106 * S, 106 * S), i * 60 - 90, i * 60 - 30, fill=c)
d.ellipse((48 * S, 48 * S, 80 * S, 80 * S), fill="#1b1f2a")
im.resize((128, 128), Image.LANCZOS).quantize(64).save(root + "/app/sce_sys/icon0.png")
