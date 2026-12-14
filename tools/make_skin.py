#!/usr/bin/env python3
"""Strumz skin: writes Plugin Skins (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

A control panel, not a pedal (the handbook's rule for instruments). The look is calm: a warm charcoal deck, bone
print, dark knobs with a marigold pointer, and one accent colour (marigold) for whatever is lit: the chord you hold,
the picked pattern, the strum marker. Choice lists are drawn as pick-lists of keys, never the MPC's menu overlay.

Tabs (function keys):
  PLAY    what you play. Q-Link columns: 1 the chord keys (Chord, Hold), 2 the strum plate (Strum, Sustain,
          Vibrato), 3 the rhythm box (Tempo, Pattern, Rhythm, Bass), 4 the mix (Harp, Chord, Drum, Bass levels).
          The chord keys are three columns (major, minor, seventh) of twelve keys in fifths, Db at the top, the way
          the old strum instruments lay them out in rows. The strum plate is a tall touch strip: low at the bottom.
  SOUND   1 Harp (Harp Vol, Harp Tone, Sustain, Harp Voice), 2 Chord (Chord Vol, Chord Tone, Attack, Chord Voice),
          3 Space (Release, Width, Level, Vibrato).
  RHYTHM  1 Time (Tempo, Swing, Rhythm, Clock), 2 Drums (Drum Vol, Pattern), 3 Bass (Bass Vol, Bass, Progression).
  STRUM   1 Auto (Auto Strum, Strum Rate), 2 Plate (Octave, Roll, Span, Pad Strum), 3 Keys (Keys, Chord Type).
  BENT    the circuit-bent board (tools/bent_board.py, shared by the family; tools/bent_spec.py).

One layout table drives both TUI.json and the previews, so the previews show the geometry the MPC gets (text is
approximate: the MPC draws labels in Titillium Web).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>]
"""
import argparse
import json
import math
import os
import shutil
import sys
import tempfile

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, action, knob_filmstrip_data,  # noqa: E402
                    button_data, knob_overlay_data, overlay_component)
import bent_board  # noqa: E402  the BENT page, shared look across the GreasyCratez family
import bent_spec   # noqa: E402  (registers Strumz's mustard mask and harp mascot)

FONT_SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
FONT_MED = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")
FONT_MONT = os.path.join(HERE, "fonts", "Montserrat-VF.ttf")
FONT_ARCHIVO = os.path.join(HERE, "fonts", "ArchivoBlack-Regular.ttf")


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
          "Release", "Progression", "Sag", "Stutter", "Ratchet", "Crosstalk", "Crush", "Drift", "Plate", "Bend"]
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES = {}      # filled from build/params.json: every choice and bool parameter
DEFAULTS = {}     # normalised defaults, for the previews
DISPLAY = {}      # the plugin's own default value texts, for the previews


def H(name):
    return "Parameter %d" % P[name]


# ------------------------------------------------------------------------------------------------------------------
# Palette: warm charcoal, bone print, one accent (marigold)
# ------------------------------------------------------------------------------------------------------------------
BG_TOP, BG_BOT = (34, 31, 28), (20, 18, 16)
PANEL = (42, 38, 34)
PANEL_EDGE = (62, 57, 51)
BONE = (236, 226, 208)
MUTED = (160, 150, 136)
FAINT = (104, 97, 88)
ACCENT = (244, 172, 52)          # marigold
ACCENT_DEEP = (168, 108, 22)
KEY_OFF = (52, 48, 44)
KEY_EDGE = (78, 72, 65)
INK = (30, 24, 16)               # text on a lit key
KNOB_BASE, KNOB_LIT = (64, 60, 56), (128, 121, 112)
W, HT = 1280, 628
SS = 4

KNOB = 60                        # knob film strip size
CELL_H = 64                      # a knob cell: knob left, name and value right
CAP_H = 18                       # caption height above a key list
CAP_GAP = 4
GAP = 14                         # between items in a column
QGAP = 12                        # the Q-Link frame's gap round its controls
PLATE_FRAMES = 21                # strum marker film strip frames (21 x 384 px tall: under 8192 px)


def font(path, size):
    return ImageFont.truetype(path, size)


def rgba(rgb, a=255):
    return tuple(rgb) + (a,)


def argb(rgb, a=255):
    return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])


def mix(c1, c2, t):
    return tuple(int(round(c1[i] + (c2[i] - c1[i]) * t)) for i in range(3))


def tracked(d, xy, text, fnt, fill, track=1.5, anchor="mm"):
    """Text with letter spacing. anchor 'mm' = centred on xy, 'lm' = left middle."""
    widths = [d.textlength(ch, font=fnt) for ch in text]
    total = sum(widths) + track * (len(text) - 1)
    x = xy[0] - total / 2 if anchor[0] == "m" else (xy[0] - total if anchor[0] == "r" else xy[0])
    asc, desc = fnt.getmetrics()
    y = xy[1] - (asc + desc) / 2 + desc * 0.35 if anchor[1] == "m" else xy[1]
    for ch, w_ in zip(text, widths):
        d.text((x, y), ch, font=fnt, fill=fill)
        x += w_ + track
    return total


def downsample(im, w, h):
    return im.resize((w, h), Image.LANCZOS)


def linear(w, h, c1, c2, angle_deg=90):
    a = math.radians(angle_deg)
    dx, dy = math.cos(a), math.sin(a)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    p = xx * dx + yy * dy
    t = (p - p.min()) / max(1e-6, p.max() - p.min())
    c1, c2 = np.array(c1, np.float32), np.array(c2, np.float32)
    arr = c1[None, None, :] + (c2 - c1)[None, None, :] * t[..., None]
    return Image.fromarray(np.clip(arr + 0.5, 0, 255).astype(np.uint8), "RGB")


def frame(img, k, frames):
    hh = img.height // frames
    return img.crop((0, k * hh, img.width, (k + 1) * hh))


# ------------------------------------------------------------------------------------------------------------------
# Hardware
# ------------------------------------------------------------------------------------------------------------------
def knob_strip(size, base, lit, frames=127, sweep=300.0, pointer=ACCENT):
    """A dark knurled knob from above, lit from the top left, with a marigold line pointer."""
    big = size * SS
    c = big / 2
    R = big * 0.455
    yy, xx = np.mgrid[0:big, 0:big].astype(np.float32)
    dx, dy = xx - c, yy - c
    rr = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)
    rn = rr / R
    L = np.cos(ang - math.radians(-135))
    pat = 0.5 * (np.cos(48 * ang + 24 * rn) + np.cos(48 * ang - 24 * rn))
    lit_w = np.clip(L * 0.5 + 0.55, 0, 1.2)
    s_sk = 0.80 + 0.22 * L + 0.12 * pat * (0.55 + 0.45 * lit_w)
    s_sk -= 0.30 * np.clip((rn - 0.93) / 0.07, 0, 1) * (1.15 - 0.6 * lit_w)
    t = np.clip(rn / 0.80, 0, 1)
    s_top = 1.0 + 0.16 * L * t + 0.06 * np.cos(2 * (ang + math.radians(38))) * t ** 2
    bevel = np.clip((rn - 0.725) / 0.075, 0, 1)
    s_top += bevel * (0.40 * L - 0.04)
    shade = np.where(rn > 0.80, s_sk, s_top)
    shade = np.where(np.abs(rn - 0.80) < 0.012, 0.55, shade)
    base_a, lit_a = np.array(base, np.float32), np.array(lit, np.float32)
    dark_a = base_a * 0.25
    sh = shade[..., None]
    col = np.where(sh < 1.0, dark_a + (base_a - dark_a) * np.clip((sh - 0.2) / 0.8, 0, 1),
                   base_a + (lit_a - base_a) * np.clip((sh - 1.0) / 0.45, 0, 1))
    a = np.clip((R - rr) * 1.4, 0, 1) * 255
    body = Image.fromarray(np.concatenate([np.clip(col, 0, 255), a[..., None]], -1).astype(np.uint8), "RGBA")
    shadow = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).ellipse([c - R + big * 0.02, c - R + big * 0.05, c + R + big * 0.04, c + R + big * 0.07],
                                   fill=(0, 0, 0, 130))
    ground = Image.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(big * 0.03)), body)
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for fi in range(frames):
        v = fi / (frames - 1)
        an = math.radians(-90 - sweep / 2 + sweep * v)
        im = ground.copy()
        ux, uy = math.cos(an), math.sin(an)
        px, py = -uy, ux
        half = big * 0.034

        def quad(r0, r1, hw):
            return [(c + ux * r0 + px * hw, c + uy * r0 + py * hw), (c + ux * r1 + px * hw, c + uy * r1 + py * hw),
                    (c + ux * r1 - px * hw, c + uy * r1 - py * hw), (c + ux * r0 - px * hw, c + uy * r0 - py * hw)]
        ImageDraw.Draw(im).polygon(quad(R * 0.30, R * 0.92, half), fill=rgba(pointer))
        strip.paste(downsample(im, size, size), (0, fi * size))
    return strip


def key_image(text, on, w, h, fsize=17, accent=ACCENT):
    """A flat panel key: dark with bone print when off, marigold with dark print when lit."""
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    r = 7 * SS
    if on:
        glow = Image.new("RGBA", big.size, (0, 0, 0, 0))
        ImageDraw.Draw(glow).rounded_rectangle([SS, SS, w * SS - SS, h * SS - SS], radius=r, fill=rgba(accent, 120))
        big = Image.alpha_composite(big, glow.filter(ImageFilter.GaussianBlur(SS * 1.5)))
        d = ImageDraw.Draw(big)
        d.rounded_rectangle([SS, SS, w * SS - SS, h * SS - SS], radius=r, fill=rgba(accent))
        col = INK
    else:
        d.rounded_rectangle([SS, SS, w * SS - SS, h * SS - SS], radius=r, fill=rgba(KEY_OFF), outline=rgba(KEY_EDGE), width=SS)
        d.line([(r, SS * 2), (w * SS - r, SS * 2)], fill=(255, 255, 255, 26), width=SS)
        col = BONE
    f = font(FONT_SEMI, fsize * SS)
    while d.textlength(text, font=f) > (w - 10) * SS and fsize > 11:
        fsize -= 1
        f = font(FONT_SEMI, fsize * SS)
    tracked(d, (w * SS / 2, h * SS / 2), text, f, rgba(col), track=SS * 0.6)
    return downsample(big, w, h)


def plate_marker_strip(w, h, frames=PLATE_FRAMES):
    """The strum plate's marker: a marigold bar across the plate, bottom (low) at frame 0, top at the last frame."""
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    for fi in range(frames):
        im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        y = plate_y(fi / (frames - 1), h) * SS
        glow = Image.new("RGBA", im.size, (0, 0, 0, 0))
        ImageDraw.Draw(glow).rounded_rectangle([8 * SS, y - 9 * SS, (w - 8) * SS, y + 9 * SS], radius=9 * SS, fill=rgba(ACCENT, 80))
        im = Image.alpha_composite(im, glow.filter(ImageFilter.GaussianBlur(SS * 4)))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle([10 * SS, y - 3 * SS, (w - 10) * SS, y + 3 * SS], radius=3 * SS, fill=rgba(ACCENT))
        for sx in (4 * SS, (w - 4) * SS):                                     # little notches at the plate's edges
            d.polygon([(sx, y - 6 * SS), (sx + (5 * SS if sx < w * SS / 2 else -5 * SS), y), (sx, y + 6 * SS)], fill=rgba(ACCENT))
        strip.paste(downsample(im, w, h), (0, fi * h))
    return strip


PLATE_PAD = 16


def plate_y(v, h):
    """Marker centre (in plate pixels) for a plate position 0..1 (0 = low, at the bottom)."""
    return h - PLATE_PAD - v * (h - 2 * PLATE_PAD)


def crate_mark(d, cx, cy, s, col, fill):
    """Our record crate: an open slatted box seen from the front, a record peeking out."""
    w, h = 26 * s, 17 * s
    d.ellipse([cx - 9 * s, cy - h / 2 - 9 * s, cx + 9 * s, cy - h / 2 + 9 * s], outline=rgba(col), width=max(1, int(1.6 * s)))
    d.ellipse([cx - 2.4 * s, cy - h / 2 - 2.4 * s, cx + 2.4 * s, cy - h / 2 + 2.4 * s], fill=rgba(col))
    d.rectangle([cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2], fill=rgba(fill), outline=rgba(col), width=max(1, int(1.8 * s)))
    for k in (-1, 1):
        d.line([(cx + k * w / 6, cy - h / 2), (cx + k * w / 6, cy + h / 2)], fill=rgba(col), width=max(1, int(1.4 * s)))
    d.line([(cx - w / 2, cy), (cx + w / 2, cy)], fill=rgba(col), width=max(1, int(1.2 * s)))


# ------------------------------------------------------------------------------------------------------------------
# Layout: pages of Q-Link columns. Each column is a list of items stacked top to bottom; every item is a control of
# one parameter, in Q-Link order (the top item is the column's top Q-Link).
#   ("knob", param)                         knob cell (knob left, name and value right)
#   ("list", param, caption, cols, key_h)   a pick-list of keys, one per choice, `cols` across
#   ("toggle", param, text, key_h)          a latching key
#   ("chords",)                             the chord keys (PLAY)
#   ("plate",)                              the strum plate (PLAY)
#   ("gap", px)                             extra space (not a control)
# ------------------------------------------------------------------------------------------------------------------
FIFTHS = [1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6]          # Db Ab Eb Bb F C G D A E B F#, top to bottom
PLATE_W, PLATE_H = 160, 384

PAGES = [
    dict(name="PLAY", top=22, cols=[
        dict(x=20, w=300, items=[("chords",), ("toggle", "Hold", "HOLD", 34)]),
        dict(x=377, w=180, items=[("plate",), ("knob", "Sustain"), ("toggle", "Vibrato", "VIBRATO", 34)]),
        dict(x=614, w=300, items=[("knob", "Tempo"), ("list", "Pattern", "PATTERN", 3, 34), ("list", "Rhythm", "RHYTHM", 3, 34),
                                  ("list", "Bass", "BASS", 3, 34)]),
        dict(x=971, w=288, spread=2, items=[("knob", "Harp Vol"), ("knob", "Chord Vol"), ("knob", "Drum Vol"), ("knob", "Bass Vol")]),
    ]),
    dict(name="SOUND", top=82, titles=["HARP", "CHORD", "SPACE"], cols=[
        dict(x=106, w=300, items=[("knob", "Harp Vol"), ("knob", "Harp Tone"), ("knob", "Sustain"),
                                  ("list", "Harp Voice", "HARP VOICE", 2, 40)]),
        dict(x=490, w=300, items=[("knob", "Chord Vol"), ("knob", "Chord Tone"), ("knob", "Attack"),
                                  ("list", "Chord Voice", "CHORD VOICE", 2, 40)]),
        dict(x=874, w=300, items=[("knob", "Release"), ("knob", "Width"), ("knob", "Level"), ("gap", 22),
                                  ("toggle", "Vibrato", "VIBRATO", 40)]),
    ]),
    dict(name="RHYTHM", top=82, titles=["TIME", "DRUMS", "BASS"], cols=[
        dict(x=106, w=300, items=[("knob", "Tempo"), ("knob", "Swing"), ("list", "Rhythm", "RHYTHM", 3, 40),
                                  ("list", "Clock", "CLOCK", 2, 40)]),
        dict(x=490, w=300, items=[("knob", "Drum Vol"), ("list", "Pattern", "PATTERN", 2, 36)]),
        dict(x=874, w=300, items=[("knob", "Bass Vol"), ("list", "Bass", "BASS LINE", 3, 40),
                                  ("list", "Progression", "PROGRESSION", 2, 36)]),
    ]),
    dict(name="STRUM", top=82, titles=["AUTO STRUM", "PLATE", "KEYS"], cols=[
        dict(x=106, w=300, items=[("list", "Auto Strum", "PATTERN", 2, 40), ("list", "Strum Rate", "RATE", 5, 40)]),
        dict(x=490, w=300, items=[("knob", "Octave"), ("knob", "Roll"), ("list", "Span", "SPAN", 4, 40),
                                  ("list", "Pad Strum", "PAD STRUM", 3, 40)]),
        dict(x=874, w=300, items=[("list", "Keys", "PADS PLAY", 3, 40), ("list", "Chord Type", "CHORD TYPE (ROOT+TYPE)", 2, 34)]),
    ]),
]
KEY_GAP_X, KEY_GAP_Y = 6, 5
SPAN_TEXT = {"1 oct": "1 OCT", "2 octs": "2", "3 octs": "3", "4 octs": "4"}


def item_height(it, w):
    k = it[0]
    if k == "knob":
        return CELL_H
    if k == "gap":
        return it[1]
    if k == "toggle":
        return it[3]
    if k == "list":
        n = len(CHOICES[it[1]])
        rows = (n + it[3] - 1) // it[3]
        return CAP_H + CAP_GAP + rows * it[4] + (rows - 1) * KEY_GAP_Y
    if k == "chords":
        return CAP_H + CAP_GAP + 32 + 8 + 12 * 34 + 11 * KEY_GAP_Y
    if k == "plate":
        return CAP_H + CAP_GAP + PLATE_H
    raise ValueError(k)


def layout(page):
    """Returns (widgets, column boxes). A widget: dict(kind, param, x, y, w, h, ...). Kinds: knob, key (one choice of a
    list; idx, n, text), toggle, cap (a caption: a static Text label), plate."""
    wg, boxes = [], []
    for col in page["cols"]:
        x0, w = col["x"], col["w"]
        items = col["items"]
        heights = [item_height(it, w) for it in items]
        gap = GAP
        if col.get("spread") is not None:              # spread the column to the height of another column
            c = page["cols"][col["spread"]]
            target = sum(item_height(it, c["w"]) for it in c["items"]) + GAP * (len(c["items"]) - 1)
            gap = max(GAP, (target - sum(heights)) / max(1, len(items) - 1))
        y = page["top"]
        mine = []
        for it, ih in zip(items, heights):
            k = it[0]
            yi = int(round(y))
            if k == "knob":
                mine.append(dict(kind="knob", param=it[1], x=x0, y=yi, w=w, h=CELL_H))
            elif k == "toggle":
                mine.append(dict(kind="toggle", param=it[1], text=it[2], x=x0, y=yi, w=w, h=it[3]))
            elif k == "list":
                p, cap, nc, kh = it[1], it[2], it[3], it[4]
                mine.append(dict(kind="cap", text=cap, x=x0, y=yi, w=w, h=CAP_H))
                ch = CHOICES[p]
                kw = (w - (nc - 1) * KEY_GAP_X) / nc
                for i, c in enumerate(ch):
                    r, cc = divmod(i, nc)
                    kx = x0 + cc * (kw + KEY_GAP_X)
                    ky = yi + CAP_H + CAP_GAP + r * (kh + KEY_GAP_Y)
                    text = c
                    if p == "Span":
                        text = SPAN_TEXT.get(c, c)
                    mine.append(dict(kind="key", param=p, idx=i, n=len(ch), text=text, x=int(round(kx)), y=ky,
                                     w=int(round(kx + kw)) - int(round(kx)), h=kh))
            elif k == "chords":
                kw = (w - 2 * KEY_GAP_X) // 3
                for ci, t in enumerate(("MAJOR", "MINOR", "SEVENTH")):
                    mine.append(dict(kind="cap", text=t, x=x0 + ci * (kw + KEY_GAP_X), y=yi, w=kw, h=CAP_H, centred=True))
                ky = yi + CAP_H + CAP_GAP
                mine.append(dict(kind="key", param="Chord", idx=0, n=37, text="OFF", x=x0, y=ky, w=w, h=32))
                ky += 32 + 8
                names = CHOICES["Chord"]
                for r, pc in enumerate(FIFTHS):
                    for ci, base in enumerate((1, 13, 25)):
                        idx = base + pc
                        mine.append(dict(kind="key", param="Chord", idx=idx, n=37, text=names[idx],
                                         x=x0 + ci * (kw + KEY_GAP_X), y=ky + r * (34 + KEY_GAP_Y), w=kw, h=34, fs=18))
            elif k == "plate":
                mine.append(dict(kind="cap", text="STRUM  ·  LOW TO HIGH", x=x0, y=yi, w=w, h=CAP_H, centred=True))
                mine.append(dict(kind="plate", param="Strum", x=x0 + (w - PLATE_W) // 2, y=yi + CAP_H + CAP_GAP, w=PLATE_W, h=PLATE_H))
            y += ih + gap
        l = min(m["x"] for m in mine)
        t = min(m["y"] for m in mine)
        r = max(m["x"] + m["w"] for m in mine)
        b = max(m["y"] + m["h"] for m in mine)
        boxes.append((l - QGAP, t - QGAP, r - l + 2 * QGAP, b - t + 2 * QGAP))
        wg.extend(mine)
    return wg, boxes


def qlink_params(page):
    """Each column's parameters, top to bottom (its Q-Links 13 / 9 / 5 / 1 for the first column, and so on)."""
    special = {"chords": "Chord", "plate": "Strum"}
    return [[special.get(it[0], it[1] if len(it) > 1 else None) for it in col["items"] if it[0] != "gap"] for col in page["cols"]]


def key_asset(wd, on):
    t = "".join(ch if ch.isalnum() else "_" for ch in wd["text"])
    return "key_%d_%d_%s_%s.png" % (wd["w"], wd["h"], t, "on" if on else "off")


# ------------------------------------------------------------------------------------------------------------------
# Backgrounds
# ------------------------------------------------------------------------------------------------------------------
def draw_wordmark(im, x, base_y, size, with_brand=True):
    """'strumz' in a heavy face, bone, with a marigold underline that ends in a little pick."""
    d = ImageDraw.Draw(im)
    f = font(FONT_ARCHIVO, size)
    d.text((x, base_y), "strumz", font=f, fill=rgba(BONE), anchor="ls")
    wlen = d.textlength("strumz", font=f)
    uy = base_y + size * 0.16
    d.rounded_rectangle([x + 2, uy, x + wlen * 0.82, uy + max(3, size * 0.07)], radius=2, fill=rgba(ACCENT))
    px = x + wlen * 0.82 + size * 0.16                     # the pick
    s = size * 0.13
    d.polygon([(px - s, uy - s * 0.5), (px + s, uy - s * 0.5), (px, uy + s * 1.3)], fill=rgba(ACCENT))
    if with_brand:
        bf = font(FONT_SEMI, max(12, int(size * 0.2)))
        bx = x + wlen + size * 0.30 + 14 + d.textlength("GREASYCRATEZ", font=bf) / 2 + 8
        crate_mark(d, bx, base_y - size * 0.36, max(0.6, size / 70), MUTED, PANEL)
        tracked(d, (bx, base_y + size * 0.02), "GREASYCRATEZ", bf, rgba(MUTED), track=1.4)


def base_bg():
    im = linear(W, HT, BG_TOP, BG_BOT, 90).convert("RGBA")
    rng = np.random.default_rng(11)                        # a whisper of grain so the gradient does not band
    n = (rng.normal(0, 1.6, (HT, W))).astype(np.float32)
    arr = np.asarray(im, np.float32)
    arr[..., :3] += n[..., None]
    return Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), "RGBA")


def draw_panels(im, boxes):
    d = ImageDraw.Draw(im)
    for x, y, w, h in boxes:
        d.rounded_rectangle([x + 3, y + 3, x + w - 3, y + h - 3], radius=12, fill=rgba(PANEL), outline=rgba(PANEL_EDGE), width=1)


def draw_plate(im, wd):
    """The strum plate: a recessed strip with four octave bands of string lines."""
    x, y, w, h = wd["x"], wd["y"], wd["w"], wd["h"]
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    d.rounded_rectangle([0, 0, w * SS - 1, h * SS - 1], radius=10 * SS, fill=(18, 16, 14, 255), outline=rgba(PANEL_EDGE), width=SS)
    inner = linear(w * SS - 8 * SS, h * SS - 8 * SS, (40, 37, 34), (26, 24, 22), 0)
    m = Image.new("L", inner.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, inner.width - 1, inner.height - 1], radius=7 * SS, fill=255)
    big.paste(inner, (4 * SS, 4 * SS), m)
    d = ImageDraw.Draw(big)
    for k in range(49):                                     # 48 semitone lines, octave lines brighter
        v = k / 48
        yy = plate_y(v, h) * SS
        octave = k % 12 == 0
        col = (120, 112, 100, 170) if octave else (90, 84, 76, 70)
        inset = 12 * SS if octave else 22 * SS
        d.line([(inset, yy), (w * SS - inset, yy)], fill=col, width=SS if not octave else int(SS * 1.5))
    fl = font(FONT_SEMI, 13 * SS)
    for o in range(4):
        yy = plate_y((o + 0.5) / 4, h) * SS
        tracked(d, (w * SS / 2, yy), "OCT %d" % (o + 1), fl, (110, 103, 93, 120), track=SS)
    im.alpha_composite(downsample(big, w, h), (x, y))


def draw_page_bg(page, widgets, boxes):
    im = base_bg()
    draw_panels(im, boxes)
    d = ImageDraw.Draw(im)
    for wd in widgets:
        if wd["kind"] == "plate":
            draw_plate(im, wd)
        if wd["kind"] == "knob":                            # a soft well under each knob
            cx, cy = wd["x"] + KNOB // 2 + 2, wd["y"] + CELL_H // 2
            d.ellipse([cx - 33, cy - 33, cx + 33, cy + 33], fill=(24, 22, 20, 255))
            d.arc([cx - 33, cy - 33, cx + 33, cy + 33], 200, 340, fill=(0, 0, 0, 255), width=2)
            d.arc([cx - 33, cy - 33, cx + 33, cy + 33], 20, 160, fill=(78, 72, 65, 255), width=1)
    if page["name"] == "PLAY":
        draw_wordmark(im, 632, 545, 84)
        tracked(d, (642, 596), "STRUM HARP  ·  CHORD ORGAN  ·  RHYTHM BOX", font(FONT_SEMI, 15), rgba(FAINT), track=2.2, anchor="lm")
    else:
        for (x, y, w, h), t in zip(boxes, page.get("titles", [])):
            tracked(d, (x + 14, y - 16), t, font(FONT_SEMI, 17), rgba(MUTED), track=2.4, anchor="lm")
        bottom = max(b[1] + b[3] for b in boxes)
        draw_wordmark(im, 1280 - 400, min(606, bottom + 92), 48)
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
    return entry("focus", "Focus", obj(("version", 1), ("backgroundColour", "18ffffff"), ("outlineColour", argb(ACCENT)),
                                       ("backgroundInset", 2.0), ("outlineThickness", 1.0)),
                 "0 0 %d %d" % (w, h), "No", "Show", "WhenFocussed")


def acts():
    return [action("Mouse Down", "Q-Link", "Data", ""), action("Double Click", "Show Overlay", "Data", "knob overlay"),
            action("Enter Pressed", "Show Overlay", "Data", "knob overlay")]


def knob_cell_def(w):
    tx = KNOB + 14
    children = [focus_child(w, CELL_H),
                entry("knob", "Knob", knob_filmstrip_data("knob.png", 127), "2 2 %d %d" % (KNOB, KNOB), "No", "Show", "Always"),
                entry("name", "Label", label("Name", argb(MUTED), 17.0), "%d 6 %d 24" % (tx, w - tx), "No", "Show", "Always"),
                entry("value", "Label", label("Value", argb(BONE), 22.0), "%d 32 %d 28" % (tx, w - tx), "No", "Show", "Always")]
    return component_definition(acts(), children, "00000000")


def plate_def():
    children = [focus_child(PLATE_W, PLATE_H),
                entry("plate", "Knob", knob_filmstrip_data("plate_marker.png", PLATE_FRAMES, drag="Vertical"),
                      "0 0 %d %d" % (PLATE_W, PLATE_H), "No", "Show", "Always")]
    return component_definition(acts(), children, "00000000")


def tab_children(widgets):
    ch = []
    for wd in widgets:
        k = wd["kind"]
        b = "%d %d %d %d" % (wd["x"], wd["y"], wd["w"], wd["h"])
        if k == "knob":
            ch.append(entry(wd["param"], "knob cell %d" % wd["w"], obj(("version", 1), ("handleName", "Data")), b, "Yes", "Hide",
                            "Always", remap=[("Data", H(wd["param"]))]))
        elif k == "plate":
            ch.append(entry("Strum", "strum plate", obj(("version", 1), ("handleName", "Data")), b, "Yes", "Hide", "Always",
                            remap=[("Data", H("Strum"))]))
        elif k == "key":
            ch.append(entry("%s %d" % (wd["param"], wd["idx"]), "Button", button_data(key_asset(wd, True), key_asset(wd, False), wd["idx"], wd["n"]),
                            b, "No", "Hide", "Always", remap=[("Data", H(wd["param"]))]))
        elif k == "toggle":
            ch.append(entry(wd["param"], "Button", button_data(key_asset(wd, True), key_asset(wd, False), 1, 1), b, "No", "Hide",
                            "Always", remap=[("Data", H(wd["param"]))]))
        elif k == "cap":
            just = "horizontallyCentred verticallyCentred" if wd.get("centred") else "left verticallyCentred"
            ch.append(entry("caption %s" % wd["text"].lower(), "Label", label("Text", argb(MUTED), 15.0, just=just, text=wd["text"]),
                            b, "No", "Show", "Always"))
    return ch


def build_tui(laid):
    bgc = "ff141210"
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
    for ti, page in enumerate(PAGES):
        entries.append(obj(("Tab", ti + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap_cols(qlink_params(page)))))
    entries.append(obj(("Tab", len(PAGES) + 1), ("SubTab", 1), ("Bank Direction", "Column"),
                       ("Q-Links", qmap_cols(bent_spec.qlink_columns(bent_spec.SPEC)))))
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))),
               ("Program Mode Q-Links", qmap_cols(PROGRAM_QLINKS)))


# ------------------------------------------------------------------------------------------------------------------
# Previews
# ------------------------------------------------------------------------------------------------------------------
DEMO = {"Chord": 8, "Strum": 0.62, "Hold": 1}               # G held, the strum half way up
DEMO_TEXT = {}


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
    fname, fval, fcap = font(FONT_SEMI, 17), font(FONT_SEMI, 22), font(FONT_SEMI, 15)
    for wd in widgets:
        k, x, y, w, h = wd["kind"], wd["x"], wd["y"], wd["w"], wd["h"]
        if k == "knob":
            p = wd["param"]
            fi = int(round(demo_norm(p) * 126))
            im.alpha_composite(frame(assets["knob.png"], fi, 127), (x + 2, y + 2))
            d.text((x + KNOB + 14, y + 18), p, font=fname, fill=rgba(MUTED), anchor="lm")
            d.text((x + KNOB + 14, y + 46), DEMO_TEXT.get(p, DISPLAY[p]), font=fval, fill=rgba(BONE), anchor="lm")
        elif k == "plate":
            fi = int(round(demo_norm("Strum") * (PLATE_FRAMES - 1)))
            im.alpha_composite(frame(assets["plate_marker.png"], fi, PLATE_FRAMES), (x, y))
        elif k in ("key", "toggle"):
            on = (demo_index(wd["param"]) == wd["idx"]) if k == "key" else demo_norm(wd["param"]) >= 0.5
            im.alpha_composite(assets[key_asset(wd, on)], (x, y))
        elif k == "cap":
            if wd.get("centred"):
                tracked(d, (x + w / 2, y + h / 2), wd["text"], fcap, rgba(MUTED), track=1.6)
            else:
                tracked(d, (x + 2, y + h / 2), wd["text"], fcap, rgba(MUTED), track=1.6, anchor="lm")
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
    for page in PAGES:
        for col in page["cols"]:
            for it in col["items"]:
                if it[0] == "list" and it[1] not in CHOICES:
                    sys.exit('make_skin: "%s" is drawn as a list but has no choices in params.json' % it[1])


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

    save("knob.png", knob_strip(KNOB, KNOB_BASE, KNOB_LIT))
    save("plate_marker.png", plate_marker_strip(PLATE_W, PLATE_H))
    laid = []
    for page in PAGES:
        wg, boxes = layout(page)
        laid.append((page, wg, boxes))
        for wd in wg:
            if wd["kind"] in ("key", "toggle"):
                for on in (True, False):
                    n = key_asset(wd, on)
                    if n not in assets:
                        save(n, key_image(wd["text"], on, wd["w"], wd["h"], fsize=wd.get("fs", 17)))
        bg = draw_page_bg(page, wg, boxes)
        bg.convert("RGB").save(os.path.join(a.out, "bg_%s.png" % page["name"].lower()), optimize=True)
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
        tabs = [p["name"] for p in PAGES] + ["BENT"]
        for ti, (page, wg, boxes) in enumerate(laid):
            render_preview(page["_bg"], wg, assets, boxes).convert("RGB").save(
                os.path.join(a.preview, "Strumz - %s.png" % page["name"]))
            with_header(render_preview(page["_bg"], wg, assets), "Strumz", tabs, ti).save(
                os.path.join(a.preview, "Strumz - %s (screen).png" % page["name"]))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(
            os.path.join(a.preview, "Strumz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
