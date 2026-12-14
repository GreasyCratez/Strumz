"""bent_spec.py - Strumz's BENT page: the chord harp's board after a circuit bender got to it (drawn by
tools/bent_board.py, the family's shared board; this file only says what is on Strumz's board).

The board is a small battery-powered chord instrument: a tone generator chip divides one master clock down to every
note, a microcontroller scans the chord keys and the strum plate, a rhythm ROM holds the drum patterns, a sound chip
plays the drums, the strum plate's sense chip reads the touch strip, a regulator feeds it all from the batteries, and
an op-amp mixes the voices to the jack. The bends:
  SAG        a trimpot in the regulator's feedback          -> the batteries dying: pitch and level droop on every hit
  STUTTER    a jumper on the rhythm ROM's address line       -> the rhythm box repeats its last step
  RATCHET    a cap pulled off the plate's debounce            -> the plate's contacts bounce: strings pluck twice, three times
  CROSSTALK  a bodge wire from the drum chip to the chord VCA  -> the drums gate the chord
  CRUSH      a trimpot across the master crystal              -> the converter's clock starved: it crunches
  DRIFT      a lead lifted on the tone generator's divider     -> the strings fall out of tune, some jump octaves
  PLATE      three taped jumpers on the plate's note table     -> Stock, Ninths (adds the 9th and 6th), Chromatic
  BEND       the toggle that switches all of it in (down = the stock instrument)
Mustard solder mask, a harp in the copper, REV GC-78.

Q-Links in COLUMNS (the house direction): left column (bank 1) Sag, Stutter, Ratchet, Crosstalk; right column (bank 2)
Crush, Drift, Plate, BEND. The two-column layout, the mustard mask and the harp are registered here at import, so
bent_board.py stays identical to the master.
"""

import math

import bent_board as bb

# ---- Strumz's own mask and mascot (added to the shared board's tables at import)
bb.MASKS.setdefault("mustard", dict(sub=(52, 38, 4), pour=(150, 112, 18), hi=(172, 130, 24), hi2=(204, 160, 44),
                                    hatch=(196, 152, 40), panel=(30, 22, 2), line=(248, 238, 206),
                                    dim=(240, 226, 186), edge=(34, 24, 2), bevel=(184, 140, 32)))

_mascot_mask = bb.mascot_mask


def _harp_mask(kind, x, y, s=1.0):
    """A small frame harp on its side of the board: the curved neck, the straight pillar, the sounding box, the pegs
    along the neck and the strings in gold, each a little shorter than the last."""
    if kind != "harp":
        return _mascot_mask(kind, x, y, s)
    from PIL import Image, ImageDraw
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    extras, dots = [], []

    def T(px, py):
        return (x + px * s, y + py * s)

    def ell(cx, cy, rx, ry, fill=255):
        a = T(cx, cy)
        bb._ell(d, a[0], a[1], rx * s, ry * s, fill)

    def poly(points, fill=255):
        d.polygon(bb.pts([T(*q) for q in points]), fill=fill)

    # the sounding box: a long wedge from the foot (bottom left) up to the top of the neck (right)
    poly([(10, 150), (24, 160), (210, 36), (196, 24)])
    # the pillar: a straight column from the foot up the left side
    poly([(8, 150), (22, 150), (30, 10), (16, 8)])
    ell(22, 8, 11, 9)                                   # the pillar's crown
    # the neck: a swan curve from the crown to the box's top, drawn as a fat band of discs
    neck = bb.bezier((22, 12), (80, 50), (140, -10), (204, 28), 60)
    for (px, py) in neck:
        ell(px, py, 8, 8)
    ell(204, 30, 10, 10)
    # pegs along the neck, strings from the neck down to the box: shorter towards the right
    for k in range(9):
        t = (k + 1) / 10.0
        nx, ny = neck[int(t * (len(neck) - 1))]
        bx = 22 + (210 - 22) * t * 0.98
        by = 154 - (154 - 30) * t
        dots.append((T(nx, ny + 6)[0], T(nx, ny + 6)[1], 2.2 * s))
        extras.append(([T(nx, ny + 8), T(bx - 4, by - 6)], 1.4))
    # sound holes on the box
    for k in range(3):
        ell(60 + k * 46, 128 - k * 30, 5, 5, 0)
    return m, extras, dots


bb.mascot_mask = _harp_mask

# ---- the two-column layout (registered into the shared board at import) --------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -------------------------------------------------------------------------------------------------
TONE = (500, 100)        # the tone generator: one clock divided down to every note
MCU = (500, 214)         # the microcontroller: chord keys and strum plate scan
ROM = (720, 104)         # the rhythm ROM (STUTTER)
XTAL = (660, 214)        # the master crystal (CRUSH)
DRUM = (720, 300)        # the drum sound chip (CROSSTALK starts here)
REG = (420, 334)         # the regulator (SAG's trimpot sits by it)
OPA = (560, 350)         # the mixer op-amp
SAGP = (360, 400)        # SAG's trimpot
DEB = (420, 214)         # the plate's debounce cap, pulled (RATCHET)
DIV = (612, 152)         # DRIFT's lifted divider lead
VCA = (470, 470)         # the chord VCA pad (CROSSTALK lands here)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, TONE[0], TONE[1], 14, 140, 48, ["TONE GEN", "DIV-12"], print_size=14)
    bb.silk_text(d, (TONE[0] - 92, TONE[1] - 14), "U1", 14)
    bb.dip(d, MCU[0], MCU[1], 14, 120, 44, ["MCU", "SCAN"], print_size=14)
    bb.silk_text(d, (MCU[0] - 82, MCU[1] - 14), "U2", 14)
    bb.dip(d, ROM[0], ROM[1], 8, 96, 40, ["RHYTHM", "ROM"], print_size=13)
    bb.silk_text(d, (ROM[0] + 56, ROM[1] - 14), "U3", 14)
    bb.crystal(d, XTAL[0], XTAL[1], "4.000")
    bb.silk_text(d, (XTAL[0] - 30, XTAL[1] - 34), "Y1", 13)
    bb.dip(d, DRUM[0], DRUM[1], 8, 96, 40, ["DRUMS"], print_size=13)
    bb.silk_text(d, (DRUM[0] + 56, DRUM[1] - 14), "U4", 14)
    bb.electrolytic(d, REG[0], REG[1], 16, "100u", col=(30, 40, 90))
    bb.silk_text(d, (REG[0] - 24, REG[1] - 40), "REG", 12)
    bb.dip(d, OPA[0], OPA[1], 8, 80, 36, ["MIX"], print_size=12)
    bb.silk_text(d, (OPA[0] + 48, OPA[1] - 6), "U5", 13)
    bb.trimpot(d, SAGP[0], SAGP[1], 24, 30)
    bb.silk_text(d, (SAGP[0] - 18, SAGP[1] + 20), "SAG", 12)
    bb.solder_joint(d, DEB[0], DEB[1], 6)
    bb.silk_text(d, (DEB[0] - 22, DEB[1] + 12), "DEB", 12)
    bb.solder_joint(d, DIV[0], DIV[1], 5)
    bb.solder_joint(d, VCA[0], VCA[1], 8)
    bb.silk_text(d, (VCA[0] - 16, VCA[1] + 14), "VCA", 12)
    bb.resistor(d, 380, 470, 440)
    bb.silk_text(d, (410, 456), "R7", 13)


def on_tape(d, lyr):
    _ = lyr
    # PLATE: three taped jumpers on the plate's note table (Stock, Ninths, Chromatic)
    for x, label, col in ((640, "STK", (196, 150, 40)), (724, "9TH", (40, 60, 150)), (808, "CHR", (200, 60, 50))):
        bb.film_box(d, x, 540, 46, 24, label, col)
        bb.leads(d, (x - 12, 552), (x - 16, 564), 2)
        bb.leads(d, (x + 12, 552), (x + 16, 564), 2)


PRODUCT = "Strumz"
TABS = ["PLAY", "SOUND", "RHYTHM", "STRUM", "BENT"]
ACTIVE = 4
DEMO = {"Sag": (0.4, "40 %"), "Stutter": (0.25, "25 %"), "Ratchet": (0.0, "Off"), "Crosstalk": (0.3, "30 %"),
        "Crush": (0.0, "Off"), "Drift": (0.35, "35 %"), "Plate": (1, ""), "Bend": (1, "")}

SPEC = dict(
    mask="mustard",
    title="STRUMZ",
    rev="REV GC-78",
    mascot=("harp", 600, 372, 0.95),
    seed=78,
    top=[
        dict(kind="knob", param="Sag", name="Sag", pad_dx=LPAD, to=(SAGP[0] - 16, SAGP[1] + 6),
             path=bb.route_hv(lpad(0), (SAGP[0] - 16, SAGP[1] + 6))),
        dict(kind="knob", param="Stutter", name="Stutter", pad_dx=LPAD, to=(ROM[0] - 40, ROM[1] + 26),
             path=bb.route_hv(lpad(1), (ROM[0] - 40, ROM[1] + 26))),
        dict(kind="knob", param="Ratchet", name="Ratchet", pad_dx=LPAD, to=(DEB[0] - 14, DEB[1] + 4),
             path=bb.route_hv(lpad(2), (DEB[0] - 14, DEB[1] + 4))),
        dict(kind="knob", param="Crosstalk", name="Crosstalk", pad_dx=LPAD, to=(VCA[0] - 14, VCA[1] + 8),
             path=bb.route_hv(lpad(3), (VCA[0] - 14, VCA[1] + 8))),
    ],
    bottom=[
        dict(kind="knob", param="Crush", name="Crush", pad_dx=RPAD, to=(XTAL[0] + 34, XTAL[1] - 14),
             path=bb.route_hv(rpad(0), (XTAL[0] + 34, XTAL[1] - 14))),
        dict(kind="knob", param="Drift", name="Drift", pad_dx=RPAD, to=(DIV[0] + 10, DIV[1] + 6),
             path=bb.route_hv(rpad(1), (DIV[0] + 10, DIV[1] + 6))),
        dict(kind="seg", param="Plate", name="Plate", options=["Stock", "Ninths", "Chromatic"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(TONE[0] + 72, TONE[1]), (ROM[0] - 50, ROM[1])],                                     # tone gen -> ROM bus
        [(MCU[0] + 62, MCU[1] - 8), (600, MCU[1] - 8), (600, TONE[1] + 14), (TONE[0] + 72, TONE[1] + 14)],   # scan -> tone gen
        [(XTAL[0] - 30, XTAL[1]), (MCU[0] + 62, MCU[1] + 8)],                               # crystal -> MCU
        [(DRUM[0] - 50, DRUM[1]), (640, DRUM[1]), (640, OPA[1] - 10), (OPA[0] + 42, OPA[1] - 10)],   # drums -> mix
        [(OPA[0] - 42, OPA[1]), (REG[0] + 30, REG[1])],                                       # mix <- supply
        [(TONE[0] - 72, TONE[1] + 8), (420, TONE[1] + 8), (420, MCU[1] - 8), (MCU[0] - 62, MCU[1] - 8)],   # chain
    ],
    parts=parts,
    tape=[(724, 544, 262, 46, 0.8, 78), (REG[0] + 10, REG[1] + 26, 80, 24, -4.0, 21)],
    on_tape=on_tape,
    wires=[
        ((DRUM[0] + 8, DRUM[1] + 22), (700, 420), (560, 470), (VCA[0] + 8, VCA[1] - 4), (226, 60, 60)),   # CROSSTALK: drums -> chord VCA
        ((ROM[0] + 20, ROM[1] + 24), (760, 160), (700, 180), (MCU[0] + 60, MCU[1] - 20), (240, 200, 40)),  # STUTTER jumper
        ((XTAL[0] + 20, XTAL[1] + 14), (700, 250), (690, 270), (DRUM[0] - 30, DRUM[1] - 20), (236, 236, 236)),   # CRUSH
    ],
    leads=[],
    glue=[(SAGP[0], SAGP[1] + 2, 30, 24)],
    kapton=[(DIV[0] - 20, DIV[1] + 10, 50, 14, 6, 23)],
    notes=[
        (440, 30, "divider lead lifted", 19, -2),
        (440, 404, "batteries dying", 18, 3),
        (330, 520, "drums into chord", 19, -3),
        (790, 196, "clock starved", 19, 3),
        (440, 268, "debounce pulled", 18, -2),
        (790, 104, "ROM skips", 19, -3),
        (812, 480, "plate rewired", 19, -3, bb.PAINT_RED),
        (866, 566, "flip it", 20, -5),
    ],
    arrows=[[(904, 578), (926, 568), (950, 556)]],
    skulls=[(1150, 120, 10)],
    stars=[(372, 52), (944, 440)],
    tag=(856, 330),
    legend=(360, 570),
)

_ = math
