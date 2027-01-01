"""Makes the bubble's icon and the LiveArea's pictures from app/art/*.svg.
Needs playwright and pillow; set CHROMIUM to use a Chromium of your own. The Vita takes only PNGs of 256 colours."""
import io
import os
import pathlib

from PIL import Image
from playwright.sync_api import sync_playwright

root = pathlib.Path(__file__).resolve().parent.parent
LIVE = "app/sce_sys/livearea/contents/"
with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"))
    for name, to, w, h in (("icon", "app/sce_sys/icon0.png", 128, 128),
                           ("bg", LIVE + "bg.png", 840, 500),
                           ("startup", LIVE + "startup.png", 280, 158)):
        page = browser.new_page(viewport={"width": w, "height": h})
        page.goto((root / "app/art" / (name + ".svg")).as_uri())
        page.evaluate("document.fonts.ready")
        shot = Image.open(io.BytesIO(page.screenshot())).convert("RGB")
        # Pillow spreads the error about only when it is given the colours.
        colours = shot.quantize(256, Image.MEDIANCUT, kmeans=3)
        shot.quantize(palette=colours, dither=Image.FLOYDSTEINBERG).save(root / to, optimize=True)
        page.close()
    # The pictures that come with the app, clear around them.
    page = browser.new_page(viewport={"width": 160, "height": 160})
    for name in ("star", "heart", "heart-left", "heart-pair", "heart-ring", "heart-chrome", "heart-sticker", "planet", "sparkles"):
        page.goto((root / "app/art" / (name + ".svg")).as_uri())
        page.screenshot(path=str(root / "app/art" / (name + ".png")), omit_background=True)
    browser.close()
