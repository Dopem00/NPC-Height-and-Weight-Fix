"""Draws the pictures for the page and the README. Needs Pillow and the Segoe UI fonts of Windows.

python docs/make_pictures.py
"""
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Fonts")

BACK, PANEL = "#000000", "#141414"
WHITE, SOFT, GREY = "#ffffff", "#e6e6e6", "#9a9a9a"
GOOD, BAD = "#7fb8d8", "#d98a5b"

TITLE = "Height and Weight Keeper"
FOOT = "SKSE plugin  ·  Skyrim AE 1.6 – 1.7  ·  SE 1.5.97  ·  VR 1.4.15  ·  no esp"


def font(size, bold=False, mono=False):
    name = "consola.ttf" if mono else "segoeuib.ttf" if bold else "segoeui.ttf"
    return ImageFont.truetype(os.path.join(FONTS, name), size)


def text(d, xy, s, size, fill=WHITE, bold=False, anchor="mm", mono=False):
    d.text(xy, s, font=font(size, bold, mono), fill=fill, anchor=anchor)


def person(d, x, floor, height, fill):
    """A plain figure, feet on the floor line."""
    head = height * 0.075
    w = height * 0.13
    d.ellipse((x - head, floor - height, x + head, floor - height + 2 * head), fill=fill)
    d.rounded_rectangle((x - w, floor - height * 0.83, x + w, floor - height * 0.42), radius=w * 0.5, fill=fill)
    d.rounded_rectangle((x - w * 0.8, floor - height * 0.5, x - w * 0.1, floor), radius=w * 0.25, fill=fill)
    d.rounded_rectangle((x + w * 0.1, floor - height * 0.5, x + w * 0.8, floor), radius=w * 0.25, fill=fill)


def banner():
    im = Image.new("RGB", (1280, 640), BACK)
    d = ImageDraw.Draw(im)
    text(d, (640, 205), "SkyPatcher", 44, SOFT)
    text(d, (640, 280), TITLE, 76, bold=True)
    text(d, (640, 365), "NPCs keep their size when you load a save again", 30, SOFT)
    text(d, (640, 420), FOOT, 20, GREY)
    im.save(os.path.join(HERE, "banner.png"))


def sizes():
    im = Image.new("RGB", (1280, 800), BACK)
    d = ImageDraw.Draw(im)
    text(d, (640, 52), "The same NPC, the same save, loaded twice", 38, bold=True)
    rows = (("Without the plugin", 0.8975, 1.05, BAD), ("With the plugin", 0.8975, 0.8975, GOOD))
    for i, (name, first, second, colour) in enumerate(rows):
        left = 40 + i * 610
        d.rounded_rectangle((left, 105, left + 590, 700), radius=14, fill=PANEL)
        text(d, (left + 295, 145), name, 28, bold=True)
        floor = 590
        top = floor - 380 * first
        for x in range(left + 40, left + 550, 16):
            d.line((x, top, x + 8, top), fill=GREY, width=2)
        d.line((left + 40, floor, left + 550, floor), fill=GREY, width=2)
        for x, value, label, fill in ((left + 165, first, "First load", SOFT), (left + 425, second, "Second load", colour)):
            person(d, x, floor, 380 * value, fill)
            text(d, (x, 625), label, 22, SOFT)
            text(d, (x, 660), f"{value:g}", 26, fill, bold=True)
    text(d, (640, 735), "Hulda, GetScale, Skyrim 1.7.104. She has a SkyPatcher height line; 1.05 is what the plugin files give.", 20, GREY)
    text(d, (640, 765), "The numbers on the right were measured with the version before this release.", 20, GREY)
    im.save(os.path.join(HERE, "two_loads.png"))


def rule():
    im = Image.new("RGB", (1280, 640), BACK)
    d = ImageDraw.Draw(im)
    text(d, (640, 52), "After each load, for every NPC", 38, bold=True)
    rows = (
        ("Still the value from game start", "Nothing to do", SOFT),
        ("Back at the value from the plugin file", "The load reset it: put it back", GOOD),
        ("Any other value", "A script or another mod set it: leave it", SOFT),
    )
    for i, (left, right, fill) in enumerate(rows):
        y = 120 + i * 145
        d.rounded_rectangle((60, y, 590, y + 115), radius=14, fill=PANEL)
        d.rounded_rectangle((690, y, 1220, y + 115), radius=14, fill=PANEL, outline=fill if fill == GOOD else None, width=3)
        text(d, (325, y + 57), left, 25, SOFT)
        text(d, (955, y + 57), right, 25, fill, bold=fill == GOOD)
        d.line((605, y + 57, 662, y + 57), fill=GREY, width=3)
        d.polygon(((675, y + 57), (658, y + 48), (658, y + 66)), fill=GREY)
    text(d, (640, 590), "Height and weight are checked separately. The player is never touched.", 22, GREY)
    im.save(os.path.join(HERE, "rule.png"))


if __name__ == "__main__":
    banner()
    sizes()
    rule()
