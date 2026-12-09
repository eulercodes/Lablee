#!/usr/bin/env python3
"""Regenerate README banners and the GitHub social preview from the logo and a screenshot.

Usage: python3 scripts/make_brand_images.py
Reads resources/icons/app/lablee-512.png and docs/images/main-{light,dark}.png.
Writes docs/images/banner-light.png, banner-dark.png, social-preview.png.
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
IMG = ROOT / "docs/images"
FONTS = Path("/usr/share/fonts/opentype/inter")
SS = 2  # supersampling factor for smooth edges

LIGHT = dict(bg="#F1EBDD", text="#29252B", muted="#777078", accent="#39766D", border="#DED6C9")
DARK = dict(bg="#191A20", text="#EEE7DC", muted="#AAA5B0", accent="#4C9E92", border="#41404A")


def font(weight, size):
    return ImageFont.truetype(str(FONTS / f"Inter-{weight}.otf"), size * SS)


def logo(px):
    im = Image.open(ROOT / "resources/icons/app/lablee-512.png").convert("RGBA")
    return im.resize((px * SS, px * SS), Image.LANCZOS)


def banner(path, t):
    W, H = 1280, 320
    im = Image.new("RGB", (W * SS, H * SS), t["bg"])
    d = ImageDraw.Draw(im)
    word, tag = font("Bold", 124), font("Medium", 30)
    lg = 214
    tw = max(d.textlength("Lablee", font=word), d.textlength("Image annotation for computer vision", font=tag))
    gap = 44 * SS
    total = lg * SS + gap + tw
    x0 = (W * SS - total) / 2
    im.paste(logo(lg), (int(x0), int((H * SS - lg * SS) / 2)), logo(lg))
    tx = x0 + lg * SS + gap
    d.text((tx, 52 * SS), "Lablee", font=word, fill=t["text"])
    d.text((tx + 4 * SS, 206 * SS), "Image annotation for computer vision", font=tag, fill=t["muted"])
    d.rounded_rectangle((tx + 4 * SS, 262 * SS, tx + 124 * SS, 267 * SS), radius=3 * SS, fill=t["accent"])
    im.resize((W, H), Image.LANCZOS).save(path, optimize=True)


def social(path):
    W, H = 1280, 640
    t = DARK
    im = Image.new("RGB", (W * SS, H * SS), t["bg"])
    d = ImageDraw.Draw(im)

    # app window card, bleeding off the right and bottom edges, with a soft shadow
    shot = Image.open(IMG / "main-light.png").convert("RGB")
    cw = 860
    ch = int(cw * shot.height / shot.width)
    card = shot.resize((cw * SS, ch * SS), Image.LANCZOS)
    mask = Image.new("L", card.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, card.width - 1, card.height - 1), radius=22 * SS, fill=255)
    cx, cy = 500 * SS, 118 * SS
    shadow = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle((cx, cy + 14 * SS, cx + card.width, cy + card.height + 14 * SS), radius=22 * SS, fill=(0, 0, 0, 150))
    shadow = shadow.filter(ImageFilter.GaussianBlur(26 * SS))
    im.paste(shadow, (0, 0), shadow)
    im.paste(card, (cx, cy), mask)

    # text column
    lg = logo(120)
    im.paste(lg, (70 * SS, 92 * SS), lg)
    d.text((64 * SS, 232 * SS), "Lablee", font=font("Bold", 112), fill=t["text"])
    d.text((70 * SS, 372 * SS), "Image annotation for\ncomputer vision", font=font("Medium", 36), fill=t["text"], spacing=10 * SS)
    d.rounded_rectangle((70 * SS, 470 * SS, 190 * SS, 475 * SS), radius=3 * SS, fill=t["accent"])
    for i, line in enumerate(["Boxes  Oriented boxes", "3D cuboids  Masks", "YOLO  VOC  COCO  DOTA"]):
        d.text((70 * SS, (498 + i * 36) * SS), line, font=font("Regular", 22), fill=t["muted"])
    d.rectangle((0, (H - 10) * SS, W * SS, H * SS), fill="#39766D")
    im.resize((W, H), Image.LANCZOS).save(path, optimize=True)


if __name__ == "__main__":
    banner(IMG / "banner-light.png", LIGHT)
    banner(IMG / "banner-dark.png", DARK)
    social(IMG / "social-preview.png")
    print("brand images written")
