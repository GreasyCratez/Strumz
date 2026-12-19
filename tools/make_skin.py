#!/usr/bin/env python3
"""Strumz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

0.2.0: the instrument itself. PLAY is a strum harp seen from in front and a little above: an ivory body with a round
speaker end, three rows of twelve chord keys in fifths, a ribbed steel strum plate, a rhythm box and four mix knobs.
The body, keys, knobs and plate are a Blender bake (tools/render_face.py, results checked in under tools/chassis/;
the build never calls Blender). This script draws only what moves on top of the baked plates:
  - each key's ON picture, cut out of the "every key lit" plate (its OFF picture is clear glass over the plate);
  - the knob pointer film strip (one strip: the camera is orthographic, so every knob is seen the same way);
  - the strum plate's marker film strip.
Names, captions and scales are printed on the plastic (tools/face_paint.py); only values are live MPC labels.
Positions come from tools/face_geom.py, shared with the painter and the bake.

Tabs (function keys), Q-Link columns top to bottom, unchanged from 0.1.0 (Q-Links.json is byte-identical):
  PLAY    1 the chord keys (Chord, Hold), 2 the strum plate (Strum, Sustain, Vibrato), 3 the rhythm box (Tempo,
          Pattern, Rhythm, Bass), 4 the mix (Harp, Chord, Drum, Bass levels).
  SOUND   1 Harp (Harp Vol, Harp Tone, Sustain, Harp Voice), 2 Chord (Chord Vol, Chord Tone, Attack, Chord Voice),
          3 Space (Release, Width, Level, Vibrato).
  RHYTHM  1 Time (Tempo, Swing, Rhythm, Clock), 2 Drums (Drum Vol, Pattern), 3 Bass (Bass Vol, Bass, Progression).
  STRUM   1 Auto (Auto Strum, Strum Rate), 2 Plate (Octave, Roll, Span, Pad Strum), 3 Keys (Keys, Chord Type).
  BENT    the circuit-bent board (tools/bent_board.py, shared by the family; tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import shutil
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402  (registers Strumz's mustard mask and harp mascot)
import face_geom as G  # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")


def _font_shim():
    """bent_board.py draws its board text in Windows' Bahnschrift and Consolas (the family is built on Windows). Away
    from Windows those files are missing, so point the board at stand-ins from tools/fonts and the system: the BENT page
    then renders anywhere, and on Windows nothing changes."""
    if os.path.isfile(os.path.join(bent_board.SYS_FONTS, "bahnschrift.ttf")):
        return
    mono = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
    monob = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf"
    sub = {"bahnschrift.ttf": FONT_SEMI, "consola.ttf": mono if os.path.isfile(mono) else FONT_MED,
           "consolab.ttf": monob if os.path.isfile(monob) else FONT_SEMI}
    d = tempfile.mkdtemp(prefix="strumz_fonts_")
    for name, src in sub.items():
        shutil.copyfile(src, os.path.join(d, name))
    bent_board.SYS_FONTS = d


_font_shim()

# ------------------------------------------------------------------------------------------------------------------
# Parameters: a mirror of src/strumz_params.h (checked against build/params.json)
# ------------------------------------------------------------------------------------------------------------------
PARAMS = ["Level", "Strum", "Chord", "Harp Vol", "Chord Vol", "Drum Vol", "Bass Vol", "Sustain", "Hold", "Rhythm",
          "Pattern", "Tempo", "Bass", "Harp Voice", "Chord Voice", "Harp Tone", "Chord Tone", "Vibrato", "Auto Strum",
          "Strum Rate", "Span", "Keys", "Chord Type", "Octave", "Pad Strum", "Roll", "Swing", "Width", "Clock", "Attack",
          "Release", "Progression", "Sag", "Stutter", "Ratchet", "Crosstalk", "Crush", "Drift", "Plate", "Bend", "Strum X"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {}      # filled from build/params.json: every choice and bool parameter
DEFAULTS = {}     # normalised defaults, for the previews
DISPLAY = {}      # the plugin's own default value texts, for the previews


def H(name):
    return "Parameter %d" % P[name]


INK = (58, 48, 40)                # live values: the print's dark brown
AMBER = (255, 138, 28)            # whatever is lit
POINTER = (246, 240, 224)
W, HT = G.W, G.HT
SS = 4
KB = G.KNOB_BOX
PLATE_PAD = 16
KEY_M = (2, 2, 2, 4)              # a key's picture reaches this far past its cap: left, top, right, bottom (its front)


def font(path, size):
    return ImageFont.truetype(path, size)


def rgba(rgb, a=255):
    return tuple(rgb) + (a,)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def downsample(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def frame(img, k, frames):
    hh = img.height // frames
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


# ------------------------------------------------------------------------------------------------------------------
# Live parts
# ------------------------------------------------------------------------------------------------------------------
def pointer_strip(frames=127, sweep=300.0):
    """The knob's pointer: an ivory line on the knob's top, turned in the plate's own view (the top is an ellipse,
    squeezed by the camera's tilt), running on down the ribbed side when that side faces the player."""
    strip = Image.new("RGBA", (KB, KB * frames), (0, 0, 0, 0))
    c = KB * SS / 2
    R = G.KNOB_R * G.UNIT * SS
    top = R * 0.78
    for fi in range(frames):
        a = math.radians(-90 - sweep / 2 + sweep * fi / (frames - 1))
        ux, uy = math.cos(a), math.sin(a)
        im = Image.new("RGBA", (KB * SS, KB * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)

        def pt(r):
            return (c + ux * r, c + uy * r * G.COS)
        d.line([pt(top * 0.22), pt(top * 0.96)], fill=rgba(POINTER), width=int(SS * 3.0))
        for r in (top * 0.22, top * 0.96):
            x, y = pt(r)
            d.ellipse([x - SS * 1.5, y - SS * 1.5, x + SS * 1.5, y + SS * 1.5], fill=rgba(POINTER))
        if uy > 0.30:                                         # the side of the knob that faces the player
            vis = min(1.0, (uy - 0.30) / 0.35)
            x, y = c + ux * R * 0.99, c + uy * R * 0.99 * G.COS + G.lift(G.KNOB_Z) * SS * 0.30
            d.line([(x, y), (x, y + G.lift(G.KNOB_Z) * SS * 0.62)], fill=rgba(POINTER, int(235 * vis)), width=int(SS * 2.6))
        strip.paste(downsample(im, KB, KB), (0, fi * KB))
    return strip


def plate_y(v, h):
    """Marker centre (in plate pixels) for a plate position 0..1 (0 = low, at the bottom)."""
    return h - PLATE_PAD - v * (h - 2 * PLATE_PAD)


def plate_marker_strip(w, h, frames):
    """The strum plate's marker: the string under the finger glows amber. Bottom (low) at frame 0."""
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for fi in range(frames):
        im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        y = plate_y(fi / (frames - 1), h) * SS
        glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(glow).rounded_rectangle([6 * SS, y - 10 * SS, (w - 6) * SS, y + 10 * SS], radius=10 * SS, fill=rgba(AMBER, 120))
        im = Image.alpha_composite(im, glow.filter(ImageFilter.GaussianBlur(SS * 5)))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([8 * SS, y - 3.5 * SS, (w - 8) * SS, y + 3.5 * SS], radius=3.5 * SS, fill=rgba(AMBER))
        d.rounded_rectangle([12 * SS, y - 1.2 * SS, (w - 12) * SS, y + 0.4 * SS], radius=SS, fill=(255, 226, 170, 255))
        strip.paste(downsample(im, w, h), (0, fi * h))
    return strip


def key_rect(wd):
    return (wd["x"] - KEY_M[0], wd["y"] - KEY_M[1], wd["w"] + KEY_M[0] + KEY_M[2], wd["h"] + KEY_M[1] + KEY_M[3])


def key_on(lit_plate, wd):
    """A key's ON picture: the same key out of the lit plate, its outermost pixels feathered into the dark plate."""
    x, y, w, h = key_rect(wd)
    im = lit_plate.crop((x, y, x + w, y + h)).convert("RGBA")
    a = Image.new("L", (w, h), 255)
    d = ImageDraw.Draw(a)
    d.rectangle([0, 0, w - 1, h - 1], outline=110)
    im.putalpha(a)
    return im


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
FONT_NAME = "Titillium Web"


def label(kind, colour, height, just="left verticallyCentred", style="SemiBold", text=None):
    pairs = [("version", 1),
             ("textStyle", obj(("version", 1),
                               ("font", obj(("version", 1), ("name", FONT_NAME), ("style", style), ("height", float(height)))),
                               ("colour", colour), ("justification", just), ("case", "Original"))),
             ("type", kind), ("handleName", "Data")]
    if text is not None:
        pairs.append(("text", text))
    return Obj(pairs)


def focus_child(w, h):
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "12000000"), ("outlineColour", argb(AMBER)),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)),
                 "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def acts():
    return [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
            action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]


VAL_X, VAL_Y, VAL_H = 71, 30, 28           # the live value inside a knob cell (the cell starts 5 px above the layout's y)


def knob_cell_def(w):
    children = [focus_child(w, KB),
                entry("knob", "Knob", knob_filmstrip_data("knob.png", 127), "0 0 %d %d" % (KB, KB), "No", "Show", "Always"),
                entry("value", "Label", label("Value", argb(INK), 21.0), "%d %d %d %d" % (VAL_X, VAL_Y, w - VAL_X, VAL_H),
                      "No", "Show", "Always")]
    return component_definition(acts(), children, "00000000")


def plate_def():
    # The marker only shows the value; the XY pad on top (later = above) takes the touch and jumps to the finger, from
    # wherever it comes down. A dragged knob would move the value from where it already was.
    box = "0 0 %d %d" % (G.PLATE_W, G.PLATE_H)
    marker = obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "plate_marker.png"),
                 ("numFrames", G.PLATE_FRAMES), ("handleName", "Data"))
    pad = obj(("version", 1), ("xPositionHandle", H("Strum X")), ("yPositionHandle", "Data"), ("image", "plate_puck.png"))
    children = [focus_child(G.PLATE_W, G.PLATE_H),
                entry("plate", "Image", marker, box, "No", "Show", "Always"),
                entry("pad", "XYPad", pad, box, "No", "Show", "Always")]
    return component_definition(acts(), children, "00000000")


def tab_children(widgets):
    ch = []
    for wd in widgets:
        k = wd["kind"]
        if k == "knob":
            ch.append(entry(wd["param"], "knob cell %d" % wd["w"], obj(("version", 1), ("handleName", "Data")),
                            "%d %d %d %d" % (wd["x"], wd["ty"], wd["w"], wd["th"]), "Yes", "Hide", "Always",
                            remap=[("Data", H(wd["param"]))]))
        elif k == "plate":
            ch.append(entry("Strum", "strum plate", obj(("version", 1), ("handleName", "Data")),
                            "%d %d %d %d" % (wd["x"], wd["y"], wd["w"], wd["h"]), "Yes", "Hide", "Always",
                            remap=[("Data", H("Strum"))]))
        elif k in ("key", "toggle"):
            idx, n = (wd["idx"], wd["n"]) if k == "key" else (1, 1)
            name = "%s %d" % (wd["param"], idx) if k == "key" else wd["param"]
            ch.append(entry(name, "Button", button_data(wd["on"], wd["off"], idx, n), "%d %d %d %d" % key_rect(wd), "No", "Hide",
                            "Always", remap=[("Data", H(wd["param"]))]))
    return ch


def build_tui(laid):
    bgc = "ff1c1a18"
    defs = []
    widths = sorted({wd["w"] for _p, wg, _b in laid for wd in wg if wd["kind"] == "knob"})
    for w in widths:
        defs.append(("knob cell %d" % w, knob_cell_def(w)))
    defs.append(("strum plate", plate_def()))
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), bgc)))
    tabs = []
    for fk, (page, wg, boxes) in enumerate(laid):
        tabs.append(obj(("version", 1), ("tabName", page["name"]), ("fnKeyIndex", fk), ("fnKeySubIndex", 0),
                        ("componentDefinition", component_definition([], tab_children(wg), bgc, bg_image="bg_%s.png" % page["name"].lower())),
                        ("qlinkBoundsData", ["%d %d %d %d" % b for b in boxes])))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", len(laid)), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, bgc, bg_image="bg_bent.png")),
                    ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(CHOICES[n]))) for n in PARAMS if n in CHOICES]
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements),
               ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("tabs", tabs))
    return obj(("pageData", page))


def qmap_cols(cols):
    """Column c of the 4 x 4 grid, read top to bottom (Q-Links 13, 9, 5, 1 for the first)."""
    m = {}
    for c, params in enumerate(cols):
        assert len(params) <= 4, params
        for r, p in enumerate(params):
            m[13 + c - 4 * r] = P[p]
    return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))


PROGRAM_QLINKS = [["Strum", "Chord", "Sustain", "Harp Vol"], ["Chord Vol", "Drum Vol", "Bass Vol", "Tempo"],
                  ["Pattern", "Auto Strum", "Harp Voice", "Chord Voice"], ["Hold", "Rhythm", "Swing", "Level"]]


def build_qlinks():
    entries = []
    for ti, page in enumerate(G.PAGES):
        entries.append(obj(("Tab", ti + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap_cols(G.qlink_params(page)))))
    entries.append(obj(("Tab", len(G.PAGES) + 1), ("SubTab", 1), ("Bank Direction", "Column"),
                       ("Q-Links", qmap_cols(bent_spec.qlink_columns(bent_spec.SPEC)))))
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", qmap_cols(PROGRAM_QLINKS)))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Chord": 8, "Strum": 0.62, "Hold": 1}               # G held, the strum most of the way up


def demo_norm(p):
    if p in DEMO:
        v = DEMO[p]
        return v / max(1, len(CHOICES[p]) - 1) if p in CHOICES else float(v)
    return DEFAULTS[p]


def demo_index(p):
    if p in DEMO and p in CHOICES:
        return DEMO[p]
    return int(round(DEFAULTS[p] * (len(CHOICES[p]) - 1)))


def render_preview(bg, widgets, assets, boxes=()):
    im = bg.copy()
    d = ImageDraw.Draw(im, "RGBA")
    fval = font(FONT_SEMI, 21)
    for wd in widgets:
        k = wd["kind"]
        if k == "knob":
            p = wd["param"]
            im.alpha_composite(frame(assets["knob.png"], int(round(demo_norm(p) * 126)), 127), (wd["x"], wd["ty"]))
            d.text((wd["x"] + VAL_X, wd["ty"] + VAL_Y + VAL_H / 2), DISPLAY[p], font=fval, fill=rgba(INK), anchor="lm")
        elif k == "plate":
            fi = int(round(demo_norm("Strum") * (G.PLATE_FRAMES - 1)))
            im.alpha_composite(frame(assets["plate_marker.png"], fi, G.PLATE_FRAMES), (wd["x"], wd["y"]))
        elif k in ("key", "toggle"):
            on = (demo_index(wd["param"]) == wd["idx"]) if k == "key" else demo_norm(wd["param"]) >= 0.5
            if on:
                im.alpha_composite(assets[wd["on"]], key_rect(wd)[:2])
    for bx, by, bw, bh in boxes:
        d.rounded_rectangle([bx, by, bx + bw, by + bh], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def with_header(page_im, product, tabs, active):
    """1280 x 800: the MPC's header and function-key row round the 628 px plugin area (approximate)."""
    im = Image.new("RGB", (1280, 800), (24, 24, 26))
    d = ImageDraw.Draw(im)
    d.text((24, 30), "GreasyCratez  " + product, font=font(FONT_SEMI, 26), fill=(236, 236, 236), anchor="lm")
    im.paste(page_im.convert("RGB"), (0, 60))
    tw = 1280 // 6
    for i, t in enumerate(tabs):
        x0 = i * tw
        d.rectangle([x0 + 4, 700, x0 + tw - 4, 790], fill=(60, 60, 64) if i == active else (36, 36, 40))
        d.text((x0 + tw // 2, 745), t, font=font(FONT_SEMI, 24), fill=(240, 240, 240), anchor="mm")
    return im


# ------------------------------------------------------------------------------------------------------------------
def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        for i, (a, b) in enumerate(zip(names, PARAMS)):
            if a != b:
                sys.exit('make_skin: parameter %d is "%s", the skin expects "%s"' % (i, a, b))
        sys.exit("make_skin: the plugin has %d parameters, the skin expects %d" % (len(names), len(PARAMS)))
    for p in params:
        if p.get("choices"):
            CHOICES[p["name"]] = list(p["choices"])
        DEFAULTS[p["name"]] = float(p["default"])
        DISPLAY[p["name"]] = p.get("display", "")


def check_chassis(page, wg):
    """The baked plates must be the ones this layout was rendered from."""
    n = page["name"].lower()
    for f in (n + ".png", n + "_lit.png", n + "_scene.json"):
        if not os.path.isfile(os.path.join(CHASSIS, f)):
            sys.exit("make_skin: tools/chassis/%s is missing (python tools/face_paint.py, then blender -b -P tools/render_face.py)" % f)
    with open(os.path.join(CHASSIS, n + "_scene.json"), encoding="utf-8") as f:
        sc = json.load(f)
    keys = [[w["x"], w["y"], w["w"], w["h"]] for w in wg if w["kind"] in ("key", "toggle")]
    knobs = [[w["kx"], w["ky"]] for w in wg if w["kind"] == "knob"]
    if keys != [[k["x"], k["y"], k["w"], k["h"]] for k in sc["keys"]] or knobs != [[k["x"], k["y"]] for k in sc["knobs"]]:
        sys.exit("make_skin: the %s layout no longer matches tools/chassis/%s.png: re-run face_paint.py and the Blender bake"
                 % (page["name"], n))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    a = ap.parse_args()
    check_params(a.params)
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    save("knob.png", pointer_strip())
    save("plate_marker.png", plate_marker_strip(G.PLATE_W, G.PLATE_H, G.PLATE_FRAMES))
    save("plate_puck.png", Image.new("RGBA", (8, 8), (0, 0, 0, 0)))     # the XY pad draws nothing of its own
    laid = []
    for page in G.PAGES:
        wg, boxes = G.layout(page, CHOICES)
        check_chassis(page, wg)
        n = page["name"].lower()
        bg = Image.open(os.path.join(CHASSIS, n + ".png")).convert("RGBA")
        lit = Image.open(os.path.join(CHASSIS, n + "_lit.png")).convert("RGB")
        for wd in wg:
            if wd["kind"] in ("key", "toggle"):
                r = key_rect(wd)
                wd["off"] = "clear_%d_%d.png" % (r[2], r[3])
                if wd["off"] not in assets:
                    save(wd["off"], Image.new("RGBA", (r[2], r[3]), (0, 0, 0, 0)))
                wd["on"] = "on_%s_%s_%d.png" % (n, wd["param"].lower().replace(" ", ""), wd.get("idx", 1))
                save(wd["on"], key_on(lit, wd))
        laid.append((page, wg, boxes))
        bg.convert("RGB").save(os.path.join(a.out, "bg_%s.png" % n), optimize=True)
        page["_bg"] = bg

    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    with open(os.path.join(a.out, "TUI.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_tui(laid)) + "\n")
    with open(os.path.join(a.out, "Q-Links.json"), "w", encoding="utf-8", newline="\n") as f:
        f.write(dump_json(build_qlinks()) + "\n")

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        tabs = [p["name"] for p in G.PAGES] + ["BENT"]
        for ti, (page, wg, boxes) in enumerate(laid):
            render_preview(page["_bg"], wg, assets, boxes).convert("RGB").save(
                os.path.join(a.preview, "Strumz - %s.png" % page["name"]))
            clean = render_preview(page["_bg"], wg, assets)
            clean.convert("RGB").save(os.path.join(a.preview, "Strumz - %s (clean).png" % page["name"]))
            with_header(clean, "Strumz", tabs, ti).save(os.path.join(a.preview, "Strumz - %s (screen).png" % page["name"]))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Strumz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
