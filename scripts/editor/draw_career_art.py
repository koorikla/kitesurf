#!/usr/bin/env python3
"""Draws the career's placeholder art (docs/story.md CR5): a round portrait per character and a
postcard picture per stop. Flat shapes in the palette's hero colours; real art replaces them later.

    python3 scripts/editor/draw_career_art.py [out directory, default Saved/CareerArt]

Needs Pillow. scripts/editor/make_career_art.py runs this and imports what it draws as
/Game/Textures/Career/T_Portrait_<Character> and T_Postcard_<Stop>. The character ids, their ring
colours and the stop ids are the ones in Source/KiteSurf/Private/Career/CareerCards.cpp.
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

SS = 4  # supersampling
P = 256  # portrait size
PW, PH = 1024, 576  # postcard size

NAVY = (12, 35, 64)
SKIN = [(244, 200, 160), (224, 172, 130), (190, 136, 96), (140, 96, 66)]


def circle(d, cx, cy, r, fill):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=fill)


def portrait(ring, bg, draw_face):
    """A face on a disc of `bg`, with a ring in the character's colour; transparent outside."""
    n = P * SS
    img = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    circle(d, n / 2, n / 2, n / 2 - 2 * SS, ring + (255,))
    inner = Image.new('RGBA', (n, n), (0, 0, 0, 0))
    di = ImageDraw.Draw(inner)
    circle(di, n / 2, n / 2, n / 2 - 12 * SS, bg + (255,))
    draw_face(di, n)
    mask = Image.new('L', (n, n), 0)
    circle(ImageDraw.Draw(mask), n / 2, n / 2, n / 2 - 12 * SS, 255)
    img.paste(inner, (0, 0), mask)
    return img.resize((P, P), Image.LANCZOS)


def face(d, n, skin, hair=None, hair_style='short', shirt=(255, 255, 255), eyes=True, smile=0.5):
    cx, cy = n / 2, n * 0.47
    r = n * 0.2
    # shoulders
    d.ellipse([cx - n * 0.3, n * 0.7, cx + n * 0.3, n * 1.2], fill=shirt)
    # neck and head
    d.rectangle([cx - r * 0.35, cy + r * 0.6, cx + r * 0.35, n * 0.76], fill=skin)
    if hair and hair_style == 'long':
        d.ellipse([cx - r * 1.3, cy - r * 1.25, cx + r * 1.3, cy + r * 1.9], fill=hair)
    circle(d, cx, cy, r, skin)
    if hair and hair_style in ('short', 'long'):
        d.pieslice([cx - r * 1.08, cy - r * 1.15, cx + r * 1.08, cy + r * 0.9], 180, 360, fill=hair)
    if hair and hair_style == 'bun':
        d.pieslice([cx - r * 1.08, cy - r * 1.15, cx + r * 1.08, cy + r * 0.9], 180, 360, fill=hair)
        circle(d, cx, cy - r * 1.2, r * 0.42, hair)
    if hair and hair_style == 'spiky':
        for i in range(-3, 4):
            x = cx + i * r * 0.3
            d.polygon([(x - r * 0.22, cy - r * 0.7), (x + r * 0.22, cy - r * 0.7), (x + i * r * 0.05, cy - r * 1.5)], fill=hair)
        d.pieslice([cx - r * 1.05, cy - r * 1.1, cx + r * 1.05, cy + r * 0.7], 180, 360, fill=hair)
    if eyes:
        circle(d, cx - r * 0.38, cy - r * 0.02, r * 0.09, NAVY)
        circle(d, cx + r * 0.38, cy - r * 0.02, r * 0.09, NAVY)
    w = max(int(r * 0.07), 2)
    d.arc([cx - r * 0.42, cy + r * 0.1 - r * smile * 0.2, cx + r * 0.42, cy + r * 0.62], 20, 160, fill=NAVY, width=w)
    return cx, cy, r


def mags(d, n):
    cx, cy, r = face(d, n, SKIN[1], (236, 236, 240), 'bun', shirt=(255, 176, 59))
    # sunglasses pushed up
    d.rounded_rectangle([cx - r * 0.75, cy - r * 0.95, cx - r * 0.1, cy - r * 0.6], r * 0.12, fill=NAVY)
    d.rounded_rectangle([cx + r * 0.1, cy - r * 0.95, cx + r * 0.75, cy - r * 0.6], r * 0.12, fill=NAVY)


def tiny(d, n):
    cx, cy, r = face(d, n, SKIN[2], (60, 40, 30), 'spiky', shirt=(255, 221, 87), smile=1.0)
    circle(d, cx - r * 0.6, cy + r * 0.3, r * 0.06, (170, 110, 80))
    circle(d, cx + r * 0.6, cy + r * 0.3, r * 0.06, (170, 110, 80))


def brock(d, n):
    cx, cy, r = face(d, n, SKIN[0], (250, 220, 110), 'spiky', shirt=(255, 92, 92), eyes=False)
    d.rounded_rectangle([cx - r * 0.85, cy - r * 0.22, cx + r * 0.85, cy + r * 0.16], r * 0.14, fill=NAVY)
    d.line([cx - r * 0.6, cy - r * 0.12, cx - r * 0.3, cy + r * 0.06], fill=(120, 200, 255), width=max(int(r * 0.06), 2))


def dredge(d, n):
    cx, cy, r = face(d, n, SKIN[0], (90, 90, 100), 'short', shirt=(60, 66, 84), smile=0.0)
    # tie and moustache, monocle
    d.polygon([(cx - r * 0.2, n * 0.76), (cx + r * 0.2, n * 0.76), (cx + r * 0.3, n * 1.0), (cx - r * 0.3, n * 1.0)], fill=(200, 60, 60))
    d.ellipse([cx - r * 0.5, cy + r * 0.2, cx + r * 0.5, cy + r * 0.42], fill=(90, 90, 100))
    d.ellipse([cx + r * 0.16, cy - r * 0.26, cx + r * 0.62, cy + r * 0.2], outline=(240, 210, 120), width=max(int(r * 0.07), 2))


def pip(d, n):
    cx, cy, r = face(d, n, SKIN[3], (30, 30, 40), 'long', shirt=(160, 232, 90), smile=1.0)
    # headset
    d.arc([cx - r * 1.2, cy - r * 1.25, cx + r * 1.2, cy + r * 0.6], 180, 360, fill=(240, 240, 240), width=max(int(r * 0.12), 3))
    circle(d, cx + r * 1.15, cy, r * 0.22, (240, 240, 240))


def buzz(d, n):
    cx, cy = n / 2, n * 0.5
    r = n * 0.14
    w = max(int(n * 0.022), 3)
    for sx, sy in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        d.line([cx, cy, cx + sx * r * 2.0, cy + sy * r * 1.3], fill=(230, 236, 245), width=w)
        d.ellipse([cx + sx * r * 2.0 - r * 0.9, cy + sy * r * 1.3 - r * 0.22, cx + sx * r * 2.0 + r * 0.9, cy + sy * r * 1.3 + r * 0.22], fill=(120, 200, 255))
    d.rounded_rectangle([cx - r * 1.1, cy - r * 0.8, cx + r * 1.1, cy + r * 0.8], r * 0.4, fill=(245, 248, 252))
    circle(d, cx, cy, r * 0.5, NAVY)
    circle(d, cx + r * 0.15, cy - r * 0.15, r * 0.16, (120, 200, 255))
    circle(d, cx + r * 0.8, cy - r * 0.5, r * 0.1, (255, 92, 92))


def coco(d, n):
    cx, cy, r = face(d, n, SKIN[2], (70, 40, 30), 'long', shirt=(255, 150, 190))
    # a flower
    for a in range(0, 360, 72):
        circle(d, cx + r * 0.85 + math.cos(math.radians(a)) * r * 0.2, cy - r * 0.7 + math.sin(math.radians(a)) * r * 0.2, r * 0.16, (255, 240, 120))
    circle(d, cx + r * 0.85, cy - r * 0.7, r * 0.12, (255, 150, 60))


def odd(d, n):
    cx, cy, r = face(d, n, SKIN[1], (240, 240, 240), 'short', shirt=(30, 60, 110))
    # captain's cap and beard
    d.pieslice([cx - r * 1.0, cy + r * 0.0, cx + r * 1.0, cy + r * 1.5], 0, 180, fill=(240, 240, 240))
    d.arc([cx - r * 0.42, cy + r * 0.15, cx + r * 0.42, cy + r * 0.62], 20, 160, fill=NAVY, width=max(int(r * 0.07), 2))
    d.rounded_rectangle([cx - r * 1.1, cy - r * 1.3, cx + r * 1.1, cy - r * 0.75], r * 0.2, fill=(245, 245, 250))
    d.rectangle([cx - r * 1.25, cy - r * 0.8, cx + r * 1.25, cy - r * 0.62], fill=NAVY)
    circle(d, cx, cy - r * 1.02, r * 0.16, (240, 200, 80))


def sven(d, n):
    cx, cy, r = face(d, n, SKIN[0], (200, 120, 60), 'short', shirt=(110, 210, 190))
    # beanie and a big beard
    d.pieslice([cx - r * 1.05, cy - r * 0.1, cx + r * 1.05, cy + r * 1.7], 0, 180, fill=(200, 120, 60))
    d.arc([cx - r * 0.4, cy + r * 0.12, cx + r * 0.4, cy + r * 0.6], 20, 160, fill=NAVY, width=max(int(r * 0.07), 2))
    d.pieslice([cx - r * 1.1, cy - r * 1.3, cx + r * 1.1, cy + r * 0.3], 180, 360, fill=(240, 200, 60))
    d.rectangle([cx - r * 1.12, cy - r * 0.55, cx + r * 1.12, cy - r * 0.3], fill=(220, 170, 40))


def lous(d, n):
    # two small heads
    r = n * 0.13
    for i, (ox, hair) in enumerate(((-0.14, (190, 140, 255)), (0.14, (120, 220, 200)))):
        cx, cy = n * (0.5 + ox), n * 0.5
        d.ellipse([cx - r * 1.5, n * 0.68, cx + r * 1.5, n * 1.1], fill=(250, 250, 250))
        circle(d, cx, cy, r, SKIN[1 + i])
        d.pieslice([cx - r * 1.08, cy - r * 1.2, cx + r * 1.08, cy + r * 0.8], 180, 360, fill=hair)
        circle(d, cx - r * 0.38, cy, r * 0.1, NAVY)
        circle(d, cx + r * 0.38, cy, r * 0.1, NAVY)
        d.arc([cx - r * 0.45, cy + r * 0.05, cx + r * 0.45, cy + r * 0.62], 20, 160, fill=NAVY, width=max(int(r * 0.09), 2))


def judge(d, n):
    cx, cy, r = face(d, n, SKIN[0], None, shirt=(210, 50, 50))
    white = (250, 250, 250)
    # a big white beard, a red hat with a bobble
    d.pieslice([cx - r * 1.15, cy - r * 0.5, cx + r * 1.15, cy + r * 2.0], 0, 180, fill=white)
    d.ellipse([cx - r * 0.55, cy + r * 0.12, cx + r * 0.55, cy + r * 0.45], fill=white)
    d.polygon([(cx - r * 1.05, cy - r * 0.6), (cx + r * 1.05, cy - r * 0.6), (cx + r * 0.9, cy - r * 1.7)], fill=(210, 50, 50))
    d.rounded_rectangle([cx - r * 1.15, cy - r * 0.8, cx + r * 1.15, cy - r * 0.45], r * 0.17, fill=white)
    circle(d, cx + r * 0.9, cy - r * 1.7, r * 0.22, white)


def rookie(d, n):
    cx, cy, r = face(d, n, SKIN[1], (120, 80, 50), 'short', shirt=(64, 224, 208), smile=1.0)
    # helmet
    d.pieslice([cx - r * 1.15, cy - r * 1.3, cx + r * 1.15, cy + r * 0.7], 180, 360, fill=(250, 250, 250))
    d.rectangle([cx - r * 1.15, cy - r * 0.34, cx + r * 1.15, cy - r * 0.2], fill=(64, 224, 208))


PORTRAITS = {
    'Mags': ((255, 176, 59), (40, 96, 130), mags),
    'Tiny': ((255, 221, 87), (60, 130, 150), tiny),
    'Brock': ((255, 92, 92), (50, 60, 100), brock),
    'Dredge': ((170, 178, 196), (36, 44, 66), dredge),
    'Pip': ((160, 232, 90), (40, 110, 110), pip),
    'Buzz': ((120, 200, 255), (30, 70, 120), buzz),
    'Coco': ((255, 150, 190), (250, 170, 110), coco),
    'CaptainOdd': ((90, 170, 230), (30, 90, 140), odd),
    'BigSven': ((110, 210, 190), (60, 90, 110), sven),
    'LouAndLou': ((190, 140, 255), (40, 150, 170), lous),
    'ThirdJudge': ((240, 80, 80), (50, 60, 90), judge),
    'Rookie': ((64, 224, 208), (30, 100, 150), rookie),
}


def gradient(size, top, bottom):
    w, h = size
    img = Image.new('RGB', size)
    px = img.load()
    for y in range(h):
        t = y / max(h - 1, 1)
        c = tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3))
        for x in range(w):
            px[x, y] = c
    return img


def kite(d, x, y, s, colour):
    d.pieslice([x - s, y - s * 0.7, x + s, y + s * 0.9], 200, 340, fill=colour)
    d.pieslice([x - s * 0.8, y - s * 0.35, x + s * 0.8, y + s * 0.9], 200, 340, fill=(255, 255, 255))


def postcard(sky_top, sky_bottom, sea_top, sea_bottom, sun, scenery):
    w, h = PW * 2, PH * 2
    img = gradient((w, h), sky_top, sky_bottom)
    d = ImageDraw.Draw(img)
    horizon = int(h * 0.58)
    if sun:
        sx, sy, sr, sc = sun
        circle(d, w * sx, h * sy, h * sr, sc)
    scenery(d, w, h, horizon, 'back')
    img.paste(gradient((w, h - horizon), sea_top, sea_bottom), (0, horizon))
    d = ImageDraw.Draw(img)
    # a few wave strokes
    for i in range(14):
        y = horizon + (h - horizon) * (0.12 + 0.06 * i)
        x = (i * 397) % w
        d.line([x, y, x + w * 0.08, y], fill=tuple(min(c + 40, 255) for c in sea_top), width=4)
    scenery(d, w, h, horizon, 'front')
    return img.resize((PW, PH), Image.LANCZOS).filter(ImageFilter.SMOOTH)


def island(d, x, horizon, wdt, hgt, colour):
    d.pieslice([x - wdt, horizon - hgt, x + wdt, horizon + hgt], 180, 360, fill=colour)


def palm(d, x, y, s):
    d.line([x, y, x + s * 0.15, y - s], fill=(110, 80, 50), width=int(s * 0.09))
    for a in (-150, -110, -60, -20, 200):
        d.line([x + s * 0.15, y - s, x + s * 0.15 + math.cos(math.radians(a)) * s * 0.55, y - s + math.sin(math.radians(a)) * s * 0.35 + s * 0.12],
               fill=(40, 150, 90), width=int(s * 0.1))


def shack_bay(d, w, h, hz, layer):
    if layer == 'back':
        island(d, w * 0.25, hz, w * 0.3, h * 0.12, (60, 160, 110))
        return
    d.pieslice([-w * 0.2, h * 0.72, w * 0.7, h * 1.4], 180, 360, fill=(245, 222, 160))
    d.rectangle([w * 0.16, h * 0.66, w * 0.3, h * 0.8], fill=(200, 130, 80))
    d.polygon([(w * 0.14, h * 0.66), (w * 0.32, h * 0.66), (w * 0.23, h * 0.57)], fill=(255, 176, 59))
    palm(d, w * 0.4, h * 0.82, h * 0.26)
    circle(d, w * 0.72, h * 0.7, h * 0.022, (255, 92, 92))  # Bob
    kite(d, w * 0.72, h * 0.25, h * 0.11, (64, 224, 208))


def mirror_lagoon(d, w, h, hz, layer):
    if layer == 'back':
        island(d, w * 0.75, hz, w * 0.22, h * 0.07, (220, 120, 110))
        island(d, w * 0.2, hz, w * 0.16, h * 0.05, (230, 140, 120))
        return
    # the sun's path and a jetty
    d.polygon([(w * 0.47, hz), (w * 0.53, hz), (w * 0.6, h), (w * 0.4, h)], fill=(255, 214, 150))
    d.rectangle([w * 0.72, h * 0.68, w * 1.0, h * 0.7], fill=(110, 70, 60))
    for x in (0.76, 0.86, 0.96):
        d.rectangle([w * x, h * 0.7, w * x + 8, h * 0.8], fill=(110, 70, 60))
    kite(d, w * 0.3, h * 0.22, h * 0.1, (255, 150, 190))


def tradewind(d, w, h, hz, layer):
    if layer == 'back':
        island(d, w * 0.85, hz, w * 0.14, h * 0.08, (50, 150, 110))
        return
    # the ferry and two gates
    d.polygon([(w * 0.2, h * 0.66), (w * 0.48, h * 0.66), (w * 0.45, h * 0.73), (w * 0.23, h * 0.73)], fill=(245, 245, 250))
    d.rectangle([w * 0.27, h * 0.6, w * 0.41, h * 0.66], fill=(90, 170, 230))
    d.rectangle([w * 0.33, h * 0.54, w * 0.36, h * 0.6], fill=(255, 92, 92))
    for x in (0.6, 0.68):
        circle(d, w * x, h * 0.8, h * 0.02, (255, 176, 59))
    kite(d, w * 0.68, h * 0.2, h * 0.1, (255, 221, 87))


def pier_point(d, w, h, hz, layer):
    if layer == 'back':
        return
    d.rectangle([w * 0.3, h * 0.62, w * 1.0, h * 0.65], fill=(90, 80, 80))
    for i in range(8):
        x = w * (0.33 + i * 0.09)
        d.rectangle([x, h * 0.65, x + 10, h * 0.76], fill=(70, 62, 62))
    d.polygon([(w * 0.84, h * 0.62), (w * 0.9, h * 0.62), (w * 0.885, h * 0.4), (w * 0.855, h * 0.4)], fill=(245, 245, 245))
    d.rectangle([w * 0.85, h * 0.36, w * 0.89, h * 0.4], fill=(255, 92, 92))
    kite(d, w * 0.25, h * 0.2, h * 0.1, (110, 210, 190))


def loop_reef(d, w, h, hz, layer):
    if layer == 'back':
        return
    for x in (0.0, 0.62):
        d.rounded_rectangle([w * x, h * 0.68, w * (x + 0.38), h * 0.71], 12, fill=(250, 250, 250))
    # the wreck
    d.polygon([(w * 0.7, h * 0.68), (w * 0.9, h * 0.68), (w * 0.86, h * 0.6), (w * 0.73, h * 0.63)], fill=(120, 80, 60))
    d.line([w * 0.8, h * 0.62, w * 0.83, h * 0.46], fill=(120, 80, 60), width=10)
    # a kite and its loop
    d.arc([w * 0.3, h * 0.1, w * 0.5, h * 0.42], 30, 330, fill=(255, 255, 255), width=5)
    kite(d, w * 0.48, h * 0.2, h * 0.09, (190, 140, 255))


def stormbreak(d, w, h, hz, layer):
    if layer == 'back':
        for x, y, s in ((0.2, 0.2, 0.2), (0.5, 0.14, 0.26), (0.8, 0.22, 0.2)):
            d.ellipse([w * (x - s), h * (y - 0.1), w * (x + s), h * (y + 0.1)], fill=(70, 82, 104))
        d.polygon([(w * 0.6, h * 0.24), (w * 0.57, h * 0.38), (w * 0.6, h * 0.38), (w * 0.57, h * 0.5), (w * 0.64, h * 0.34), (w * 0.61, h * 0.34), (w * 0.64, h * 0.24)],
                  fill=(255, 221, 87))
        island(d, w * 0.15, hz, w * 0.14, h * 0.14, (40, 50, 66))
        return
    for i in range(5):
        x = w * (0.05 + i * 0.22)
        d.pieslice([x - w * 0.12, h * 0.7, x + w * 0.12, h * 0.9], 180, 360, fill=(235, 240, 245))
    kite(d, w * 0.35, h * 0.3, h * 0.1, (240, 80, 80))


POSTCARDS = {
    'ShackBay': ((90, 190, 240), (200, 236, 250), (40, 200, 200), (20, 130, 170), (0.85, 0.2, 0.07, (255, 240, 170)), shack_bay),
    'MirrorLagoon': ((255, 160, 110), (255, 220, 150), (240, 150, 120), (120, 90, 140), (0.5, 0.5, 0.1, (255, 244, 200)), mirror_lagoon),
    'TradewindChannel': ((60, 150, 230), (170, 220, 250), (30, 120, 200), (16, 70, 140), (0.12, 0.2, 0.06, (255, 250, 210)), tradewind),
    'PierPoint': ((150, 170, 180), (220, 214, 190), (90, 130, 130), (50, 84, 92), (0.6, 0.5, 0.06, (255, 230, 170)), pier_point),
    'LoopReef': ((40, 150, 240), (150, 220, 250), (40, 210, 200), (20, 120, 170), (0.9, 0.15, 0.06, (255, 255, 220)), loop_reef),
    'Stormbreak': ((40, 48, 66), (100, 112, 130), (50, 80, 96), (24, 40, 56), None, stormbreak),
}


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, '..', '..', 'Saved', 'CareerArt')
    os.makedirs(out, exist_ok=True)
    for name, (ring, bg, fn) in PORTRAITS.items():
        portrait(ring, bg, fn).save(os.path.join(out, f'T_Portrait_{name}.png'))
    for name, args in POSTCARDS.items():
        postcard(*args).save(os.path.join(out, f'T_Postcard_{name}.png'))
    print(f'Drew {len(PORTRAITS)} portraits and {len(POSTCARDS)} postcards into {os.path.abspath(out)}')


if __name__ == '__main__':
    main()
