"""Makes pictures to test with, and checks what test_picture made of them.
make_samples.py FOLDER, then test_picture FOLDER, then make_samples.py FOLDER check"""
import sys
from PIL import Image, ImageDraw
d = sys.argv[1]
if len(sys.argv) == 2:
    im = Image.new("RGB", (280, 158))
    p = im.load()
    for y in range(158):
        for x in range(280):
            f = max(0.15, 1 - ((x - 140) ** 2 + (y - 79) ** 2) / 26000)
            p[x, y] = (int((170 - x * 0.4) * f), int(190 * f), 5)
    q = ImageDraw.Draw(im)
    q.rectangle((10, 10, 40, 40), fill=(255, 251, 224))   # cream
    q.rectangle((50, 10, 80, 40), fill=(220, 60, 30))     # red
    q.rectangle((90, 10, 120, 40), fill=(128, 128, 128))  # grey
    im.save(d + "/page24.png")
    im.quantize(256).save(d + "/page8.png")
    a = im.convert("RGBA")
    a.putpixel((0, 0), (0, 200, 0, 0))
    a.save(d + "/page32.png")
    s = Image.new("RGB", (400, 300), "white")
    ImageDraw.Draw(s).ellipse((100, 50, 300, 250), fill="white", outline="black", width=8)
    s.save(d + "/sticker.jpg", quality=80)
    s = Image.new("RGBA", (4096, 4096), (0, 0, 0, 0))
    ImageDraw.Draw(s).ellipse((1024, 1024, 3072, 3072), fill=(230, 20, 40, 255))
    s.save(d + "/big.png")
    white = Image.new("RGB", s.size, "white")
    white.paste(s, mask=s)
    white.save(d + "/big.jpg", quality=80)
    Image.new("RGB", (4100, 50), "red").save(d + "/toobig.png")
else:
    for n in ("page8", "page24", "page32"):
        a, b = (Image.open(f"{d}/{k}{n}.png").convert("RGBA") for k in ("", "pink_"))
        b.load()
        near = lambda u, v, by: max(abs(i - j) for i, j in zip(u, v)) <= by
        for spot in ((25, 25), (65, 25), (105, 25)):
            assert near(a.getpixel(spot), b.getpixel(spot), 8), (n, spot, b.getpixel(spot))
        assert near(b.getpixel((140, 79)), (0xE6, 0x47, 0xB6, 255), 30), (n, b.getpixel((140, 79)))
        assert sum(b.getpixel((2, 150))[:3]) < sum(b.getpixel((140, 79))[:3]) * 0.6, n
        for x in range(0, 280, 3):
            for y in range(45, 158, 3):
                r, g, bl, _ = b.getpixel((x, y))
                assert not (g > r and g > bl), (n, x, y, r, g, bl)
    a = Image.frombytes("RGBA", (120, 110), open(d + "/guide_own.raw", "rb").read())
    b = Image.open(d + "/guide_own.png")
    assert b.mode == "P" and Image.open(d + "/plain.png").mode == "P"
    for u, v in zip(a.getdata(), b.convert("RGBA").getdata()):
        assert abs(u[3] - v[3]) < 24 and (u[3] < 128 or max(abs(i - j) for i, j in zip(u, v)) < 24), (u, v)
    p = Image.open(d + "/plain.png").convert("RGB")
    p.load()
    assert max(abs(i - j) for i, j in zip(p.getpixel((336, 200)), (0xE6, 0x47, 0xB6))) < 8
    print("pictures look right")
