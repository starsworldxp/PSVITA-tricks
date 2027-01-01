"""Makes app/art/star.png, heart.png, planet.png and sparkles.png, the pictures that come with the app.
Needs playwright; set CHROMIUM to use a Chromium of your own."""
import os
import pathlib

from playwright.sync_api import sync_playwright

root = pathlib.Path(__file__).resolve().parent.parent
GRAD = ('<defs><linearGradient id="c" x1="0" y1="0" x2="0" y2="1"><stop stop-color="#fdfdff"/><stop offset=".32" stop-color="#b7c3de"/>'
        '<stop offset=".49" stop-color="#5a6892"/><stop offset=".5" stop-color="#f3f0ff"/><stop offset=".72" stop-color="#f6a9dc"/>'
        '<stop offset="1" stop-color="#7f8fd8"/></linearGradient><radialGradient id="p" cx=".35" cy=".25" r=".9"><stop stop-color="#fff"/>'
        '<stop offset=".3" stop-color="#ff9fe0"/><stop offset=".8" stop-color="#e02fa4"/><stop offset="1" stop-color="#ff9ae2"/></radialGradient>'
        '<radialGradient id="b" cx=".5" cy=".9" r="1"><stop stop-color="#9ff6ff"/><stop offset=".45" stop-color="#2f9bff"/>'
        '<stop offset="1" stop-color="#2a33c9"/></radialGradient></defs>')


def star(x, y, s, fill, edge=0):
    return (f'<path transform="translate({x} {y}) scale({s})" d="M0-1C.15-.3.3-.15 1 0C.3.15.15.3 0 1C-.15.3-.3.15-1 0C-.3-.15-.15-.3 0-1Z" '
            f'fill="{fill}" stroke="#2b347f" stroke-width="{edge / s}"/>')


def ring(arc):
    return (f'<g transform="rotate(-24 80 82)"><path d="M{arc}" fill="none" stroke="#2b347f" stroke-width="11" stroke-linecap="round"/>'
            f'<path d="M{arc}" fill="none" stroke="url(#c)" stroke-width="7" stroke-linecap="round"/></g>')


def shine(x, y, rx, ry, turn=0):
    return f'<ellipse cx="{x}" cy="{y}" rx="{rx}" ry="{ry}" fill="#fff" opacity=".8" transform="rotate({turn} {x} {y})"/>'


HEART = ('M80 142C36 110 14 86 14 58C14 36 30 22 49 22C63 22 74 30 80 42C86 30 97 22 111 22C130 22 146 36 146 58'
         'C146 86 124 110 80 142Z')
PICTURES = {
    "star": ring("12 82A68 24 0 0 1 148 82") + star(80, 80, 70, "url(#c)", 4) + ring("148 82A68 24 0 0 1 12 82") + star(130, 34, 18, "#fff", 2),
    "heart": f'<path d="{HEART}" fill="url(#p)" stroke="#8a1566" stroke-width="5"/>' + shine(48, 46, 18, 11, -30) + star(134, 24, 20, "#fff", 3),
    "planet": (ring("8 82A72 24 0 0 1 152 82") + '<circle cx="80" cy="80" r="50" fill="url(#b)" stroke="#1b237f" stroke-width="3"/>'
               + shine(80, 48, 30, 15) + ring("152 82A72 24 0 0 1 8 82") + star(132, 28, 18, "#fff", 2)),
    "sparkles": star(64, 90, 60, "url(#p)", 4) + star(118, 46, 36, "url(#b)", 4) + star(38, 30, 22, "url(#c)", 3),
}
with sync_playwright() as p:
    browser = p.chromium.launch(executable_path=os.environ.get("CHROMIUM"))
    page = browser.new_page(viewport={"width": 160, "height": 160})
    for name, body in PICTURES.items():
        page.set_content('<style>*{margin:0}body{background:transparent}svg{display:block}</style>'
                         f'<svg xmlns="http://www.w3.org/2000/svg" width="160" height="160">{GRAD}{body}</svg>')
        page.screenshot(path=str(root / "app/art" / (name + ".png")), omit_background=True)
    browser.close()
