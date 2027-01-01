"""Makes the bubble's icon."""
import sys
from PIL import Image, ImageDraw

root = sys.argv[1]
S = 4
im = Image.new("RGB", (128 * S, 128 * S), "#1b1f2a")
d = ImageDraw.Draw(im)
for i, c in enumerate(("#e5484d", "#f5a623", "#30a46c", "#0091ff", "#8e4ec6", "#ec5990")):
    d.pieslice((22 * S, 22 * S, 106 * S, 106 * S), i * 60 - 90, i * 60 - 30, fill=c)
d.ellipse((48 * S, 48 * S, 80 * S, 80 * S), fill="#1b1f2a")
im.resize((128, 128), Image.LANCZOS).quantize(64).save(root + "/app/sce_sys/icon0.png")
