#!/usr/bin/env python3
"""face_paint.py - paints Strumz's flat prints and writes the scene files for the Blender bake.

    python tools/face_paint.py [build/params.json]

For every page it writes into tools/chassis/:
    <page>_print.png       everything printed on the plastic: key colours and legends, captions, knob scales, the
                           speaker grille, the wordmark. Blender lays it straight down onto every part.
    <page>_print_lit.png   the same with every key cap lit (the bake's second pass: the keys' ON pictures)
    <page>_scene.json      the body outline and where each key, knob and the plate stands (from face_geom.py)
Then:  blender -b -P tools/render_face.py            (see render_face.py; the results are checked in)

All artwork is original and drawn here from code: our own strum harp, no maker's name, logo or artwork.
"""
import json
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import face_geom as G  # noqa: E402
import gc_mark  # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
FONT_ARCHIVO = os.path.join(HERE, "fonts", "ArchivoBlack-Regular.ttf")
K = G.PRINT_K

# the plastic and its inks (sRGB)
BODY = (231, 223, 203)            # warm ivory ABS
INK = (58, 48, 40)                # the dark brown print
SOFT = (126, 112, 96)             # captions, rules, scales
BLUE = (34, 68, 150)              # the wordmark
ORANGE = (224, 112, 36)
HOLE = (46, 40, 36)
CAPS = {"ivory": (247, 243, 232), "tan": (222, 206, 176), "butter": (240, 219, 142), "peach": (240, 198, 156),
        "dark": (78, 68, 60)}
CAP_INK = {"dark": (240, 232, 214)}
LIT = (255, 118, 22)              # a lit key
LIT_INK = (60, 28, 4)


def font(path, px):
    return ImageFont.truetype(path, int(round(px)))


def tracked(d, x, y, text, fnt, fill, track=0.0, anchor="l"):
    """One line of letter-spaced text; y is its vertical middle. Returns its width."""
    widths = [d.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + track * (len(text) - 1)
    if anchor == "m":
        x -= total / 2
    elif anchor == "r":
        x -= total
    for ch, w_ in zip(text, widths):
        d.text((x, y), ch, font=fnt, fill=fill, anchor="lm")
        x += w_ + track
    return total


def rot_text(im, cx, cy, text, fnt, fill, track):
    """Text reading upward, centred on (cx, cy)."""
    tmp = Image.new("L", (int(fnt.size * len(text) * 1.2) + 40, int(fnt.size * 1.6)), 0)
    tracked(ImageDraw.Draw(tmp), tmp.width / 2, tmp.height / 2, text, fnt, 255, track, "m")
    tmp = tmp.crop(tmp.getbbox()).rotate(90, expand=True)
    im.paste(Image.new("RGB", tmp.size, fill), (int(cx - tmp.width / 2), int(cy - tmp.height / 2)), tmp)


def wordmark(im, x, ymid, size, with_line=True):
    """'strumz': heavy, leaning, blue, on an orange rule that ends in a pick. x = left, ymid = middle, print px."""
    f = font(FONT_ARCHIVO, size)
    tmp = Image.new("L", (int(size * 4.6), int(size * 1.5)), 0)
    ImageDraw.Draw(tmp).text((size * 0.3, size * 0.75), "strumz", font=f, fill=255, anchor="lm")
    sh = 0.20
    tmp = tmp.transform(tmp.size, Image.AFFINE, (1, sh, -sh * size * 0.75, 0, 1, 0), Image.BICUBIC)
    box = tmp.getbbox()
    tmp = tmp.crop(box)
    im.paste(Image.new("RGB", tmp.size, BLUE), (int(x), int(ymid - tmp.height / 2)), tmp)
    if with_line:
        d = ImageDraw.Draw(im)
        uy = ymid + tmp.height / 2 + size * 0.10
        t = max(3, size * 0.075)
        d.rounded_rectangle([x, uy, x + tmp.width * 0.86, uy + t], radius=t / 2, fill=ORANGE)
        px, s = x + tmp.width * 0.86 + size * 0.16, size * 0.13
        d.polygon([(px - s, uy - s * 0.4), (px + s, uy - s * 0.4), (px, uy + s * 1.4)], fill=ORANGE)
    return tmp.width


def paint(page, wg, boxes, lit):
    im = Image.new("RGB", (G.PRINT_W, G.PRINT_H), BODY)
    d = ImageDraw.Draw(im)
    f_cap = font(FONT_SEMI, 12.5 * K)
    f_name = font(FONT_SEMI, 14.5 * K)
    f_row = font(FONT_SEMI, 11 * K)

    def P(sx, sy, z=0.0):
        return G.print_xy(sx, sy, z)

    for wd in wg:
        k = wd["kind"]
        if k in ("key", "toggle"):
            x0, y0 = P(wd["x"], wd["y"], G.KEY_Z)
            x1, y1 = P(wd["x"] + wd["w"], wd["y"] + wd["h"], G.KEY_Z)
            col = LIT if lit else CAPS[wd["style"]]
            ink = LIT_INK if lit else CAP_INK.get(wd["style"], INK)
            d.rectangle([x0 - 4, y0 - 4, x1 + 4, y1 + 4], fill=col)
            fs = wd.get("fs", 16)
            f = font(FONT_SEMI, fs * K)
            while d.textlength(wd["text"], font=f) > (wd["w"] - 8) * K and fs > 11:
                fs -= 1
                f = font(FONT_SEMI, fs * K)
            tracked(d, (x0 + x1) / 2, (y0 + y1) / 2 - K * 0.5, wd["text"], f, ink, K * 0.4, "m")
        elif k == "knob":
            cx, cy = P(wd["kx"], wd["ky"], G.KNOB_Z)
            r0, r1 = (G.KNOB_R * 100 + 4.0) * K, (G.KNOB_R * 100 + 7.5) * K
            for i in range(11):                               # the scale: eleven ticks over 300 degrees
                a = math.radians(-90 - 150 + 30 * i)
                end = i in (0, 5, 10)
                d.line([(cx + r0 * math.cos(a), cy + r0 * math.sin(a)),
                        (cx + (r1 + (K if end else 0)) * math.cos(a), cy + (r1 + (K if end else 0)) * math.sin(a))],
                       fill=INK if end else SOFT, width=int(K * (1.7 if end else 1.2)))
            nx, ny = P(wd["x"] + 72, wd["y"] + 17)
            tracked(d, nx, ny, wd["param"].upper(), f_name, INK, K * 0.9)
        elif k == "cap":
            x0, y0 = P(wd["x"], wd["y"] + wd["h"] / 2)
            if wd.get("centred"):
                tracked(d, x0 + wd["w"] * K / 2, y0, wd["text"], f_cap, SOFT, K * 1.6, "m")
            else:
                tw = tracked(d, x0 + K, y0, wd["text"], f_cap, SOFT, K * 1.6)
                d.line([(x0 + tw + 5 * K, y0 + K), (x0 + wd["w"] * K, y0 + K)], fill=(190, 180, 160), width=K)
        elif k == "rowcap":
            cx, cy = P(wd["x"] + wd["w"] / 2, wd["y"] + wd["h"] / 2)
            rot_text(im, cx, cy, wd["text"], f_row, SOFT, K * 1.4)
            d = ImageDraw.Draw(im)

    if page["name"] == "PLAY":
        # the wordmark, top right of the rhythm box
        x0, y0 = P(252, 60)
        ww = wordmark(im, x0, y0 - 5 * K, 50 * K)
        d = ImageDraw.Draw(im)
        tracked(d, x0 + ww + 18 * K, y0 - 8 * K, "STRUM HARP", font(FONT_SEMI, 10.5 * K), SOFT, K * 1.3)
        tracked(d, x0 + ww + 18 * K, y0 + 8 * K, "CHORD ORGAN", font(FONT_SEMI, 10.5 * K), SOFT, K * 1.3)
        tracked(d, x0 + ww + 18 * K, y0 + 24 * K, "RHYTHM BOX", font(FONT_SEMI, 10.5 * K), SOFT, K * 1.3)
        # a rule between the rhythm box and the mix
        d.line([P(555, 38), P(555, 316)], fill=(190, 180, 160), width=K)
        # our mark, bottom right of the panel (where a maker's badge sits)
        mw = 132 * K
        mh = mw / gc_mark.ASPECT
        mx, my = P(755, 517)
        gc_mark.stamp(im, mx - mw, my - mh / 2, mw, INK)
        tracked(d, mx - mw - 14 * K, my, "MADE FOR MPC", font(FONT_SEMI, 10.5 * K), SOFT, K * 1.8, "r")
        # the speaker: a field of holes in a pressed frame
        cx, cy = P(G.SPEAKER[0], G.SPEAKER[1])
        half = G.SPEAKER[2] * K
        rr = 34 * K
        for off, col in ((K * 1.2, (250, 245, 232)), (0, (176, 164, 142))):
            d.rounded_rectangle([cx - half - 10 * K + off, cy - half - 10 * K + off, cx + half + 10 * K + off, cy + half + 10 * K + off],
                                radius=rr + 8 * K, outline=col, width=int(K * 1.4))
        pitch, hr = 9.4 * K, 2.7 * K
        n = int(half // pitch)
        for iy in range(-n, n + 1):
            for ix in range(-n, n + 1):
                hx, hy = cx + ix * pitch, cy + iy * pitch
                ax, ay = abs(ix * pitch) - (half - rr), abs(iy * pitch) - (half - rr)
                if ax > 0 and ay > 0 and ax * ax + ay * ay > (rr - hr) ** 2:
                    continue                                  # outside the rounded corner
                d.ellipse([hx - hr + K * 0.9, hy - hr + K * 0.9, hx + hr + K * 0.9, hy + hr + K * 0.9], fill=(250, 246, 234))
                d.ellipse([hx - hr, hy - hr, hx + hr, hy + hr], fill=HOLE)
    else:
        for col, t in zip(page["cols"], page.get("titles", [])):
            x0, y0 = P(col["x"], page["top"] - 26)
            tw = tracked(d, x0, y0, t, font(FONT_SEMI, 18 * K), INK, K * 2.6)
            d.line([(x0 + tw + 10 * K, y0 + K), (P(col["x"] + col["w"], 0)[0], y0 + K)], fill=(190, 180, 160), width=K)
        x0, y0 = P(1010, 520)
        wordmark(im, x0, y0, 40 * K)
        mw = 120 * K
        mx, my = P(60, 528)
        gc_mark.stamp(im, mx, my - mw / gc_mark.ASPECT / 2, mw, INK)
        d = ImageDraw.Draw(im)
        tracked(d, mx + mw + 14 * K, my, "MADE FOR MPC", font(FONT_SEMI, 10.5 * K), SOFT, K * 1.8)
    return im


def scene(page, wg):
    return dict(page=page["name"], tilt=G.TILT, body_t=G.BODY_T, key_z=G.KEY_Z, knob_r=G.KNOB_R, knob_z=G.KNOB_Z,
                plate_z=G.PLATE_Z, body=[c / 255 for c in BODY],
                outline=[[round(x, 2), round(y, 2)] for x, y in (G.harp_outline() if page["name"] == "PLAY" else G.slab_outline())],
                keys=[dict(x=w["x"], y=w["y"], w=w["w"], h=w["h"], col=[c / 255 for c in CAPS[w["style"]]])
                      for w in wg if w["kind"] in ("key", "toggle")],
                knobs=[dict(x=w["kx"], y=w["ky"]) for w in wg if w["kind"] == "knob"],
                plates=[dict(x=w["x"], y=w["y"], w=w["w"], h=w["h"]) for w in wg if w["kind"] == "plate"])


def load_choices(params_json):
    with open(params_json, encoding="utf-8") as f:
        return {p["name"]: list(p["choices"]) for p in json.load(f)["params"] if p.get("choices")}


def main():
    pj = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "build", "params.json")
    CH = load_choices(pj)
    os.makedirs(CHASSIS, exist_ok=True)
    for page in G.PAGES:
        wg, boxes = G.layout(page, CH)
        n = page["name"].lower()
        paint(page, wg, boxes, False).save(os.path.join(CHASSIS, n + "_print.png"))
        paint(page, wg, boxes, True).save(os.path.join(CHASSIS, n + "_print_lit.png"))
        with open(os.path.join(CHASSIS, n + "_scene.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(scene(page, wg), f, indent=1)
            f.write("\n")
        print("face_paint: " + n)


if __name__ == "__main__":
    main()
