"""Draws Plum, the app's own lilac tabby kitten: python3 tools/make_kitty.py ."""
import sys
from PIL import Image, ImageDraw, ImageFilter
S = 6
N = 160
INK, FUR, STRIPE, PALE = "#35244f", "#b9a3e3", "#7d62b8", "#f3ecff"
MINT, DEEP, ROSE = "#5fd6c0", "#2a9c8c", "#f58fb8"
P = lambda *v: [x * S for x in v]
pt = lambda l: [(x * S, y * S) for x, y in l]
im = Image.new("RGBA", (N * S, N * S), (0, 0, 0, 0))
sil = Image.new("L", im.size, 0)
s = ImageDraw.Draw(sil)
s.polygon(pt([(26, 70), (24, 10), (68, 38)]), fill=255)
s.polygon(pt([(134, 70), (136, 10), (92, 38)]), fill=255)
s.ellipse(P(18, 30, 142, 130), fill=255)
sil = sil.filter(ImageFilter.GaussianBlur(3 * S)).point(lambda v: 255 if v > 127 else 0)
fat = sil.filter(ImageFilter.GaussianBlur(3 * S)).point(lambda v: 255 if v > 40 else 0)
im.paste(INK, mask=fat)
im.paste(FUR, mask=sil)
marks = Image.new("L", im.size, 0)
q = ImageDraw.Draw(marks)
q.polygon(pt([(75, 28), (85, 28), (80, 62)]), fill=255)
q.polygon(pt([(59, 30), (68, 29), (68, 54)]), fill=255)
q.polygon(pt([(101, 30), (92, 29), (92, 54)]), fill=255)
for f in (lambda x: x, lambda x: 160 - x):
    for y in (74, 88, 102):
        q.polygon(pt([(f(12), y - 5), (f(12), y + 5), (f(35), y + 1)]), fill=255)
im.paste(STRIPE, mask=Image.composite(marks, Image.new("L", im.size, 0), sil))
d = ImageDraw.Draw(im)
for f in (lambda x: x, lambda x: 160 - x):
    d.polygon(pt([(f(33), 50), (f(31), 24), (f(53), 38)]), fill=ROSE)
d.ellipse(P(52, 82, 108, 124), fill=PALE)
for cx in (53, 107):
    d.ellipse(P(cx - 15, 58, cx + 15, 92), fill=INK)
    d.ellipse(P(cx - 12, 61, cx + 12, 90), fill="#ffc84a")
    d.ellipse(P(cx - 7, 63, cx + 7, 89), fill="#1d1230")
    d.ellipse(P(cx - 8, 64, cx + 1, 73), fill="white")
    d.ellipse(P(cx + 2, 79, cx + 7, 84), fill="white")
d.polygon(pt([(74, 92), (86, 92), (80, 99)]), fill=ROSE)
d.arc(P(68, 93, 80, 107), 10, 150, fill=INK, width=int(2.4 * S))
d.arc(P(80, 93, 92, 107), 30, 170, fill=INK, width=int(2.4 * S))
# a mint scarf with a star
d.rounded_rectangle(P(38, 120, 122, 142), 11 * S, fill=INK)
d.rounded_rectangle(P(41, 123, 119, 139), 8 * S, fill=MINT)
d.polygon(pt([(94, 134), (118, 134), (122, 159), (106, 152), (96, 159)]), fill=INK)
d.polygon(pt([(97, 134), (115, 134), (118, 153), (106, 148), (99, 153)]), fill=DEEP)
d.regular_polygon(((66 * S, 131 * S), 6 * S), 3, fill="white")
d.regular_polygon(((66 * S, 131 * S), 6 * S), 3, rotation=180, fill="white")
im.resize((N, N), Image.LANCZOS).save(sys.argv[1] + "/app/art/kitty.png", optimize=True)
