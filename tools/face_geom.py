"""face_geom.py - where everything sits on Strumz's pages. One file of positions (handbook, pedal-3d-process.md):
the print painter (face_paint.py), the Blender bake (render_face.py, through the scene files face_paint.py writes) and
the skin (make_skin.py) all read it, so the art, the hardware and the touch areas cannot drift apart.

The instrument is seen from in front and a little above by an ORTHOGRAPHIC camera tilted TILT degrees. That keeps
every rectangle a rectangle on the screen (so MPC widgets fit the rendered hardware exactly) while the front wall, the
key fronts and the knob sides still show. All positions below are SCREEN pixels of the 1280 x 628 plugin area, of the
TOP of each part. A part whose top is z above the body's top face sits z * SIN * 100 px higher on the screen than its
footprint; `print_xy` gives the spot on the flat print that lands on a given screen pixel.

No imports beyond math: Blender's Python can load it too.
"""
import math

W, HT = 1280, 628
TILT = 20.0
COS, SIN = math.cos(math.radians(TILT)), math.sin(math.radians(TILT))
UNIT = 100.0                      # screen px per world unit
PRINT_K = 3                       # print pixels per screen pixel (across); down the face it is PRINT_K / COS
BODY_T = 0.90                     # body thickness, world units
KEY_Z = 0.07                      # key cap height above the face
KNOB_R, KNOB_Z = 0.26, 0.22       # knob radius and height
PLATE_Z = 0.08                   # top of the strum plate's ribs
PRINT_W, PRINT_H = W * PRINT_K, int(math.ceil(HT * PRINT_K / COS))


def world_xy(sx, sy, z=0.0):
    """World x, y of the point at height z that shows at screen (sx, sy)."""
    return sx / UNIT, -(sy / UNIT + z * SIN) / COS


def print_xy(sx, sy, z=0.0):
    """Print pixel that lands on screen (sx, sy) when it lies on a surface z above the face."""
    return sx * PRINT_K, (sy * PRINT_K + z * SIN * UNIT * PRINT_K) / COS


def lift(z):
    """How many screen px a part z above the face is shifted up."""
    return z * SIN * UNIT


# ------------------------------------------------------------------------------------------------------------------
# Body outlines (screen px of the top face)
# ------------------------------------------------------------------------------------------------------------------
TAIL = (1112, 172, 150)           # the speaker end: centre x, y, radius
SPEAKER = (1112, 172, 104)        # the grille: centre and half-size of its rounded square
BODY_L, BODY_T_Y, BODY_B_Y = 18, 10, 566


def _arc(cx, cy, r, a0, a1, n):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def _bezier(p0, p1, p2, p3, n):
    out = []
    for i in range(n + 1):
        t = i / n
        u = 1 - t
        out.append((u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                    u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]))
    return out


def harp_outline():
    """The strum harp's body from above: a deep left half for the keys and the plate, a round speaker end on a waisted
    neck at the top right. Clockwise on the screen, starting on the left wall."""
    cx, cy, r = TAIL
    rt, rb = 70, 62
    pts = _arc(BODY_L + rt, BODY_T_Y + rt, rt, 180, 270, 14)                       # top left corner
    pts += _arc(cx, cy, r, 270, 450, 56)                                  # the top edge runs into the round end
    pts += _bezier((cx, cy + r), (1012, cy + r), (1062, BODY_B_Y), (958, BODY_B_Y), 40)[1:]   # the waist, down to the bottom edge
    pts += _arc(BODY_L + rb, BODY_B_Y - rb, rb, 90, 180, 14)                       # bottom left corner
    return pts


def slab_outline(x0=16, y0=10, x1=1264, y1=566, r=34):
    """The inside pages: a plain panel of the same plastic."""
    return (_arc(x0 + r, y0 + r, r, 180, 270, 10) + _arc(x1 - r, y0 + r, r, 270, 360, 10) +
            _arc(x1 - r, y1 - r, r, 0, 90, 10) + _arc(x0 + r, y1 - r, r, 90, 180, 10))


# ------------------------------------------------------------------------------------------------------------------
# Controls
# ------------------------------------------------------------------------------------------------------------------
FIFTHS = [1, 8, 3, 10, 5, 0, 7, 2, 9, 4, 11, 6]          # Db Ab Eb Bb F C G D A E B F#, left to right
CELL_H = 60                       # a knob cell: knob left, printed name and live value right
KNOB_BOX = 64                     # the pointer film strip's frame
CAP_H = 14                        # a printed caption above a key list
CAP_GAP = 4
GAP = 12
KEY_GAP = 6
QGAP = 8
PLATE_W, PLATE_H, PLATE_FRAMES = 160, 368, 22            # 22 x 368 = 8096 px: under the 8192 px texture limit
SPAN_TEXT = {"1 oct": "1 OCT", "2 octs": "2", "3 octs": "3", "4 octs": "4"}

# the inside pages: Q-Link columns of items, top to bottom (same order as 0.1.0: Q-Links.json does not change)
#   ("knob", param) | ("list", param, caption, cols, key_h, style) | ("toggle", param, text, key_h, style) | ("gap", px)
PAGES = [
    dict(name="PLAY"),
    dict(name="SOUND", top=84, titles=["HARP", "CHORD", "SPACE"], cols=[
        dict(x=106, w=300, items=[("knob", "Harp Vol"), ("knob", "Harp Tone"), ("knob", "Sustain"),
                                  ("list", "Harp Voice", "HARP VOICE", 2, 40, "ivory")]),
        dict(x=490, w=300, items=[("knob", "Chord Vol"), ("knob", "Chord Tone"), ("knob", "Attack"),
                                  ("list", "Chord Voice", "CHORD VOICE", 2, 40, "ivory")]),
        dict(x=874, w=300, items=[("knob", "Release"), ("knob", "Width"), ("knob", "Level"), ("gap", 22),
                                  ("toggle", "Vibrato", "VIBRATO", 40, "butter")]),
    ]),
    dict(name="RHYTHM", top=84, titles=["TIME", "DRUMS", "BASS"], cols=[
        dict(x=106, w=300, items=[("knob", "Tempo"), ("knob", "Swing"), ("list", "Rhythm", "RHYTHM", 3, 40, "butter"),
                                  ("list", "Clock", "CLOCK", 2, 40, "ivory")]),
        dict(x=490, w=300, items=[("knob", "Drum Vol"), ("list", "Pattern", "PATTERN", 2, 36, "ivory")]),
        dict(x=874, w=300, items=[("knob", "Bass Vol"), ("list", "Bass", "BASS LINE", 3, 40, "peach"),
                                  ("list", "Progression", "PROGRESSION", 2, 36, "ivory")]),
    ]),
    dict(name="STRUM", top=84, titles=["AUTO STRUM", "PLATE", "KEYS"], cols=[
        dict(x=106, w=300, items=[("list", "Auto Strum", "PATTERN", 2, 40, "ivory"), ("list", "Strum Rate", "RATE", 5, 40, "butter")]),
        dict(x=490, w=300, items=[("knob", "Octave"), ("knob", "Roll"), ("list", "Span", "SPAN", 4, 40, "ivory"),
                                  ("list", "Pad Strum", "PAD STRUM", 3, 40, "peach")]),
        dict(x=874, w=300, items=[("list", "Keys", "PADS PLAY", 3, 40, "butter"),
                                  ("list", "Chord Type", "CHORD TYPE (ROOT+TYPE)", 2, 34, "ivory")]),
    ]),
]
# the PLAY page's Q-Link columns (parameters top to bottom), as in 0.1.0
PLAY_QLINKS = [["Chord", "Hold"], ["Strum", "Sustain", "Vibrato"], ["Tempo", "Pattern", "Rhythm", "Bass"],
               ["Harp Vol", "Chord Vol", "Drum Vol", "Bass Vol"]]


def knob_wd(param, x, y, w):
    """A knob cell. kx, ky: centre of the knob's TOP on the screen."""
    return dict(kind="knob", param=param, x=x, y=y, w=w, h=CELL_H, kx=x + 32, ky=y + 27, ty=y - 5, th=KNOB_BOX)


def key_list(param, choices, x, y, w, cols, kh, style, fs=16):
    out = []
    kw = (w - (cols - 1) * KEY_GAP) / cols
    for i, c in enumerate(choices):
        r, cc = divmod(i, cols)
        kx = x + cc * (kw + KEY_GAP)
        text = SPAN_TEXT.get(c, c) if param == "Span" else c
        out.append(dict(kind="key", param=param, idx=i, n=len(choices), text=text, x=int(round(kx)), y=y + r * (kh + KEY_GAP),
                        w=int(round(kx + kw)) - int(round(kx)), h=kh, style=style, fs=fs))
    return out


def _box(mine):
    c = [m for m in mine if m["kind"] in ("knob", "key", "toggle", "plate")]
    l, t = min(m["x"] for m in c), min(m.get("ty", m["y"]) for m in c)
    r, b = max(m["x"] + m["w"] for m in c), max(m.get("ty", m["y"]) + m.get("th", m["h"]) for m in c)
    return (l - QGAP, t - QGAP, r - l + 2 * QGAP, b - t + 2 * QGAP)


def layout_play(CH):
    """The instrument. Returns (widgets, Q-Link boxes); boxes in PLAY_QLINKS order."""
    c1, c2, c3, c4 = [], [], [], []
    # column 3: the rhythm box (top left of the panel)
    x0, w = 44, 496
    c3.append(knob_wd("Tempo", x0, 34, 190))
    c3.append(dict(kind="cap", text="PATTERN", x=x0, y=108, w=w, h=CAP_H))
    c3 += key_list("Pattern", CH["Pattern"], x0, 126, w, 6, 34, "ivory", fs=15)
    c3.append(dict(kind="cap", text="RHYTHM", x=x0, y=206, w=w, h=CAP_H))
    c3 += key_list("Rhythm", CH["Rhythm"], x0, 224, w, 3, 34, "butter")
    c3.append(dict(kind="cap", text="BASS", x=x0, y=264, w=w, h=CAP_H))
    c3 += key_list("Bass", CH["Bass"], x0, 282, w, 3, 34, "peach")
    # column 4: the mix
    for i, p in enumerate(("Harp Vol", "Chord Vol", "Drum Vol", "Bass Vol")):
        c4.append(knob_wd(p, 570, [34, 108, 182, 256][i], 185))
    # column 1: the chord keys, three rows of twelve in fifths, then OFF and HOLD
    gx, gw, kh = 68, 687, 44
    kw = (gw - 11 * 7) / 12
    names = CH["Chord"]
    for r, (base, style, cap) in enumerate(((1, "ivory", "MAJOR"), (13, "tan", "MINOR"), (25, "butter", "7TH"))):
        y = 342 + r * 50
        c1.append(dict(kind="rowcap", text=cap, x=40, y=y, w=22, h=kh))
        for ci, pc in enumerate(FIFTHS):
            kx = gx + ci * (kw + 7)
            c1.append(dict(kind="key", param="Chord", idx=base + pc, n=37, text=names[base + pc], x=int(round(kx)), y=y,
                           w=int(round(kx + kw)) - int(round(kx)), h=kh, style=style, fs=18))
    c1.append(dict(kind="key", param="Chord", idx=0, n=37, text="OFF", x=68, y=498, w=222, h=38, style="dark", fs=17))
    c1.append(dict(kind="toggle", param="Hold", text="HOLD", x=298, y=498, w=222, h=38, style="peach", fs=17))
    # column 2: the strum plate
    px = 780
    c2.append(dict(kind="cap", text="STRUM PLATE", x=px, y=33, w=PLATE_W, h=CAP_H, centred=True))
    c2.append(dict(kind="plate", param="Strum", x=px, y=66, w=PLATE_W, h=PLATE_H))
    c2.append(knob_wd("Sustain", px, 444, PLATE_W))
    c2.append(dict(kind="toggle", param="Vibrato", text="VIBRATO", x=px, y=512, w=PLATE_W, h=34, style="butter", fs=16))
    return c1 + c2 + c3 + c4, [_box(c1), _box(c2), _box(c3), _box(c4)]


def item_height(it, CH):
    k = it[0]
    if k == "knob":
        return CELL_H
    if k == "gap":
        return it[1]
    if k == "toggle":
        return it[3]
    n = len(CH[it[1]])
    rows = (n + it[3] - 1) // it[3]
    return CAP_H + CAP_GAP + rows * it[4] + (rows - 1) * KEY_GAP


def layout(page, CH):
    """Returns (widgets, column boxes). Kinds: knob, key (one choice of a list), toggle, plate, cap / rowcap (print)."""
    if page["name"] == "PLAY":
        return layout_play(CH)
    wg, boxes = [], []
    for col in page["cols"]:
        x0, w = col["x"], col["w"]
        y = page["top"]
        mine = []
        for it in col["items"]:
            k = it[0]
            if k == "knob":
                mine.append(knob_wd(it[1], x0, y, w))
            elif k == "toggle":
                mine.append(dict(kind="toggle", param=it[1], text=it[2], x=x0, y=y, w=w, h=it[3], style=it[4], fs=17))
            elif k == "list":
                mine.append(dict(kind="cap", text=it[2], x=x0, y=y, w=w, h=CAP_H))
                mine += key_list(it[1], CH[it[1]], x0, y + CAP_H + CAP_GAP, w, it[3], it[4], it[5])
            y += item_height(it, CH) + GAP
        boxes.append(_box(mine))
        wg.extend(mine)
    return wg, boxes


def qlink_params(page):
    """Each column's parameters, top to bottom (Q-Links 13 / 9 / 5 / 1 for the first column, and so on)."""
    if page["name"] == "PLAY":
        return PLAY_QLINKS
    return [[it[1] for it in col["items"] if it[0] != "gap"] for col in page["cols"]]
