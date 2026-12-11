"""Stand the Lunar Lander mission panel up, for wide screens.

usage: python llander_panel.py llander.zip out.zip

Reads MAME's Lunar Lander artwork (lunaroff.png, lunaron.png and the five
lamp masks lunarins/trn/cad/prm/com.png, 1024x164, cases side by side) and
writes a copy with, in addition:
- lunaroff_v.png, lunaron_v.png and <mask>_v.png (164x880): the same cases
  cut out, kept upright (their text reads normally) and stacked, on the
  panel's metal with a screw at each end;
- a view "Upright_Artwork_Wide" first in default.lay: the game at full
  height in the middle of a 16:9 view, the standing panel on its right,
  black elsewhere. The application picks it by default (its name says
  "wide"); the original views are kept.
"""
import io
import sys
import zipfile

from PIL import Image

NAMES = ["lunarins", "lunartrn", "lunarcad", "lunarprm", "lunarcom"]
LAMPS = ["lamp0", "lamp1", "lamp2", "lamp3", "lamp4"]
W, TOP, CELL, GAP, BOTTOM = 164, 72, 136, 14, 72
H = TOP + 5 * CELL + 4 * GAP + BOTTOM
CASE_W = 144  # a case with its grey frame, around the lamp mask


def png(img):
    out = io.BytesIO()
    img.save(out, "PNG")
    return out.getvalue()


def main():
    src, dst = sys.argv[1], sys.argv[2]
    zin = zipfile.ZipFile(src)
    files = {n: zin.read(n) for n in zin.namelist()}
    load = lambda n, mode: Image.open(io.BytesIO(files[n + ".png"])).convert(mode)
    off, on = load("lunaroff", "RGB"), load("lunaron", "RGB")
    masks = [load(n, "L") for n in NAMES]
    boxes = []
    for m in masks:
        bb = m.getbbox()
        cx = (bb[0] + bb[2]) // 2
        boxes.append((cx - CASE_W // 2, 18, cx + CASE_W // 2, 154))

    def background(pic):
        # A slice of bare metal between two cases, turned to run down the strip.
        piece = pic.crop((245, 0, 262, 164)).rotate(-90, expand=True)
        bg = Image.new("RGB", (W, H))
        for y in range(0, H, piece.height):
            bg.paste(piece, (0, y))
        screw = pic.crop((14, 54, 64, 104))
        for y in (TOP // 2 - 25, H - BOTTOM // 2 - 25):
            bg.paste(screw, ((W - 50) // 2, y))
        return bg

    def stacked(img, pic):
        for k, box in enumerate(boxes):
            img.paste(pic.crop(box), ((W - CASE_W) // 2, TOP + k * (CELL + GAP)))
        return img

    files["lunaroff_v.png"] = png(stacked(background(off), off))
    files["lunaron_v.png"] = png(stacked(background(on), on))
    for k, n in enumerate(NAMES):
        mk = Image.new("L", (W, H), 0)
        mk.paste(masks[k].crop(boxes[k]), ((W - CASE_W) // 2, TOP + k * (CELL + GAP)))
        files[n + "_v.png"] = png(mk)

    lay = files["default.lay"].decode("utf-8")
    if "Upright_Artwork_Wide" in lay:
        sys.exit("default.lay already has the wide view")
    els = ('\t<!-- Added for Arcade Enhanced (tools/llander_panel.py): the mission panel\n'
           '\t     standing up, its cases upright and stacked. -->\n'
           '\t<element name="ae_black">\n\t\t<rect><color red="0" green="0" blue="0" /></rect>\n\t</element>\n'
           '\t<element name="lunaroff_v">\n\t\t<image file="lunaroff_v.png" />\n\t</element>\n')
    for n in NAMES:
        els += (f'\t<element name="{n}_v" defstate="0" >\n'
                f'\t\t<image file="lunaron_v.png" alphafile="{n}_v.png" state="1" />\n\t</element>\n')
    x0 = 1.025
    x1 = x0 + 0.75 * W / H
    items = ""
    for el, name in [("lunaroff_v", None)] + [(n + "_v", l) for n, l in zip(NAMES, LAMPS)]:
        attr = f' name="{name}"' if name else ""
        items += (f'\t\t<bezel{attr} element="{el}">\n'
                  f'\t\t\t<bounds left="{x0:.4f}" top="0" right="{x1:.4f}" bottom="0.75" />\n\t\t</bezel>\n')
    view = ('\t<!-- Added for Arcade Enhanced: the game at full height in the middle of a\n'
            '\t     16:9 view, the mission panel standing on its right (wide screens). -->\n'
            '\t<view name="Upright_Artwork_Wide">\n'
            '\t\t<bezel element="ae_black">\n\t\t\t<bounds left="-0.1667" top="0" right="0" bottom="0.75" />\n\t\t</bezel>\n'
            f'\t\t<bezel element="ae_black">\n\t\t\t<bounds left="{x1:.4f}" top="0" right="1.1667" bottom="0.75" />\n\t\t</bezel>\n'
            '\t\t<screen index="0">\n\t\t\t<bounds left="0" top="0" right="1" bottom="0.75" />\n\t\t</screen>\n'
            + items + '\t</view>\n')
    first_el, first_view = lay.index("\t<element"), lay.index("\t<view")
    lay = lay[:first_view] + view + lay[first_view:]
    lay = lay[:first_el] + els + lay[first_el:]
    files["default.lay"] = lay.encode("utf-8")
    with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as z:
        for n, data in files.items():
            z.writestr(n, data)
    print(f"{dst}: panel {W}x{H}, view right edge {x1:.4f}")


main()
