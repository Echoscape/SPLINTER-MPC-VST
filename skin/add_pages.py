#!/usr/bin/env python3
"""Adds the pages of 1.1 to skins/: PADS (MPCe pad corners) and CABLES (the mod matrix), both on F6. Then those of 1.2, see pages_12.py.

skins/ holds the 1.0.1 pages, which were retouched after build_skins.py drew them: do not run build_skins.py over them.
This script leaves them as they are and can be run again at any time; it replaces only its own pages.
Run it after a native build (it reads build/params.json)."""
import copy
import json
import math
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

import pages_12
from skinlib import O, bounds, dump_pairs, entry, get, load_pairs, setk, tab

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "skins")
W, H, SS = 1280, 628, 3
PINK, LILAC, WHITE, MUTED = (236, 64, 154), (166, 161, 255), (255, 255, 255), (170, 168, 196)
CARD, EDGE, DARK = (12, 11, 21), (112, 107, 170), (24, 22, 40)
CORNERS = ["Top Left", "Top Right", "Low Left", "Low Right"]
FX = ["Straight", "Roll", "Reverse", "Octave Up", "Octave Down", "Bus A", "Bus B"]
KIT_X, KIT_Y = [15, 335, 655, 975], [78, 212, 346, 480]        # the card grid of the other pages: 294 x 120
PAD = (15, 78, 614, 452)                                       # the drawn pad
GAP, RIM = 10, 12
QW, QH = (PAD[2] - 2 * RIM - GAP) // 2, (PAD[3] - 2 * RIM - GAP) // 2
JOB = (220, 150)
ROW_X, ROW_Y, ROW_W, ROW_H, ICON = [15, 647], [76, 214, 352], 618, 130, 84
CABLE, NCABLE = (350, 60), 41
SRC = ["Off", "LFO 1", "LFO 2", "Sequence", "Slice Hit", "Slice Random", "Pad Press", "Pad Left-Right", "Pad Up-Down", "Mod Wheel"]
DST = ["Off", "Volume", "Pitch", "Slice", "Chance", "Tighten", "Low Cut", "A Drive", "A Crush", "A Cutoff", "A Reverb", "B Cutoff", "B Delay", "B Reverb"]


# ------------------------------------------------------------------------------------------ drawing helpers
def font(size, name="TitilliumWeb-Bold.ttf"):
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), size)


def mix(a, b, t):
    return tuple(int(x + (y - x) * t) for x, y in zip(a, b))


class Art:
    """A picture drawn three times too large, then scaled down."""
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im)

    def line(self, pts, col, w=4, a=255):
        P = [(x * SS, y * SS) for x, y in pts]
        self.d.line(P, fill=col + (a,), width=int(w * SS), joint="curve")
        r = w * SS / 2
        for x, y in (P[0], P[-1]):
            self.d.ellipse((x - r, y - r, x + r, y + r), fill=col + (a,))

    def arrow(self, x0, y0, x1, y1, col, w=6, head=16):
        self.line([(x0, y0), (x1, y1)], col, w)
        t = math.atan2(y1 - y0, x1 - x0)
        for s in (2.5, -2.5):
            self.line([(x1 + head * math.cos(t + s), y1 + head * math.sin(t + s)), (x1, y1)], col, w)

    def box(self, x0, y0, x1, y1, r, fill=None, outline=None, w=2):
        self.d.rounded_rectangle([v * SS for v in (x0, y0, x1, y1)], r * SS, fill=fill and fill + (255,), outline=outline and outline + (255,), width=int(w * SS))

    def dot(self, x, y, r, col):
        self.d.ellipse([v * SS for v in (x - r, y - r, x + r, y + r)], fill=col + (255,))

    def text(self, x, y, s, size, col, anchor="mm", name="TitilliumWeb-Bold.ttf"):
        self.d.text((x * SS, y * SS), s, font=font(size * SS, name), fill=col + (255,), anchor=anchor)

    def done(self, glow=0):
        im = self.im.resize((self.w, self.h), Image.LANCZOS)
        if not glow:
            return im
        out = im.filter(ImageFilter.GaussianBlur(glow))
        out.alpha_composite(im)
        return out


def film(frames, name):
    w, h = frames[0].size
    strip = Image.new(frames[0].mode, (w, h * len(frames)))
    for i, f in enumerate(frames):
        strip.paste(f, (0, i * h))
    strip.save(os.path.join(OUT, name))


def blank_page(title):
    """The 1.0.1 page picture with its cards painted out and another page name."""
    a = np.asarray(Image.open(os.path.join(OUT, "page_03.png")).convert("RGB")).astype(np.float32)
    keep = np.ones((H, W), np.float32)
    keep[:70] = 0
    for x in KIT_X:
        for y in KIT_Y:
            keep[y - 4:y + 124, x - 4:x + 299] = 0
    keep[474:, :] = 1                                          # nothing was drawn down here
    keep[340:, 640:] = 1
    k = np.exp(-(np.arange(-12, 13) / 5.0) ** 2 / 2)
    k /= k.sum()

    def small(v):                                              # shrink, then blur both ways
        v = np.asarray(Image.fromarray(v.astype(np.float32)).resize((W // 8, H // 8), Image.BOX))
        for axis in (0, 1):
            pad = np.pad(v, [(12, 12) if i == axis else (0, 0) for i in (0, 1)], mode="edge")
            v = np.apply_along_axis(lambda r: np.convolve(r, k, "valid"), axis, pad)
        return v
    wgt = small(keep)
    out = a.copy()
    for c in range(3):
        soft = small(a[..., c] * keep) / np.maximum(wgt, 1e-3)
        out[..., c] = np.asarray(Image.fromarray(soft.astype(np.float32)).resize((W, H), Image.BICUBIC))
    out += np.random.default_rng(5).normal(0, 0.8, (H, W, 1))  # keeps the soft colours from banding
    out[:70] = a[:70]
    t = np.linspace(0, 1, 104)[None, :, None]                  # the old page name: fade from its left edge to its right edge
    left, right = a[4:62, 194:200].mean(axis=1, keepdims=True), a[4:62, 304:312].mean(axis=1, keepdims=True)
    out[4:62, 200:304] = left + (right - left) * t
    im = Image.fromarray(np.clip(out, 0, 255).astype(np.uint8)).convert("RGBA")
    t = Art(W, 66)
    t.text(210, 42, title, 26, LILAC, "ls", "Inter-Bold.otf")
    im.alpha_composite(t.done())
    return im


def cards(im, boxes):
    a = Art(W, H)
    for x, y, w, h in boxes:
        a.box(x, y, x + w, y + h, 14, CARD, EDGE, 2)
    im.alpha_composite(a.done())
    return a


# ------------------------------------------------------------------------------------------ pictures
def corner_xy(k):
    return PAD[0] + RIM + (k % 2) * (QW + GAP), PAD[1] + RIM + (k // 2) * (QH + GAP)


def pad_frame(state, page):
    """0 off, 1 ready, 2-5 a corner is held"""
    a = Art(PAD[2], PAD[3])
    a.box(1, 1, PAD[2] - 1, PAD[3] - 1, 16, CARD, EDGE, 2)
    for k in range(4):
        x, y = corner_xy(k)
        x, y, lit = x - PAD[0], y - PAD[1], state == k + 2
        a.box(x, y, x + QW, y + QH, 18, mix(CARD, PINK, 0.42) if lit else mix(CARD, LILAC, 0.13 if state else 0.03),
              mix(PINK, WHITE, 0.3) if lit else mix(CARD, LILAC, 0.75 if state else 0.25), 4 if lit else 2)
        sx, sy = (-1 if k % 2 == 0 else 1), (-1 if k < 2 else 1)
        ax, ay = (x + 18 if sx < 0 else x + QW - 18), (y + 18 if sy < 0 else y + QH - 18)
        c = WHITE if lit else mix(CARD, LILAC, 0.8 if state else 0.35)
        a.line([(ax - sx * 20, ay), (ax, ay), (ax, ay - sy * 20)], c, 4)
    im = page.crop((PAD[0], PAD[1], PAD[0] + PAD[2], PAD[1] + PAD[3]))
    im.alpha_composite(a.done())
    return im


def job_frame(i):
    a, m, y = Art(*JOB), JOB[0] / 2, 52
    if i == 0:
        a.arrow(m - 44, y, m + 44, y, WHITE, 7, 22)
    elif i == 1:
        for k in range(5):
            h = 34 - k * 5
            a.line([(m - 44 + k * 22, y - h), (m - 44 + k * 22, y + h)], mix(WHITE, LILAC, k / 5), 8)
    elif i == 2:
        a.arrow(m + 44, y, m - 44, y, WHITE, 7, 22)
    elif i in (3, 4):
        s = 1 if i == 3 else -1
        a.arrow(m, y + 34 * s, m, y - 34 * s, WHITE, 7, 22)
        for k in (-1, 1):
            a.line([(m + k * 34, y + 34 * s), (m + k * 34, y + 12 * s)], LILAC, 7)
    else:
        a.box(m - 36, y - 36, m + 36, y + 36, 16, None, WHITE, 5)
        a.text(m, y - 1, "AB"[i - 5], 50, WHITE)
    a.text(m, 124, FX[i].upper(), 30, WHITE)
    return a.done()


def badge(col, off):
    a, s = Art(ICON, ICON), ICON
    a.box(4, 4, s - 4, s - 4, 16, DARK if off else mix(CARD, col, 0.2), mix(CARD, col, 0.4) if off else col, 2.5)
    return a


def src_frame(i):
    a, m, c = badge(LILAC, i == 0), ICON / 2, MUTED if i == 0 else WHITE
    curve = lambda f: a.line([(m - 24 + 48 * t / 60, m - 15 * f(t / 60)) for t in range(61)], c)
    if i == 0:
        a.line([(m - 12, m), (m + 12, m)], c); a.line([(m, m - 12), (m, m + 12)], c)
    elif i == 1:
        curve(lambda t: math.sin(9.42 * t))
    elif i == 2:
        curve(lambda t: 4 * abs((t * 1.5 + 0.25) % 1 - 0.5) - 1)
    elif i == 3:                                               # a row of steps with one lit
        for k in range(4):
            a.box(m - 27 + k * 14, m - 12, m - 16 + k * 14, m + 12, 3, PINK if k == 2 else None, c, 2.5)
    elif i == 4:
        curve(lambda t: -1 + 2 * (t / 0.1 if t < 0.1 else math.exp(-(t - 0.1) * 4)))
    elif i == 5:
        a.box(m - 20, m - 20, m + 20, m + 20, 8, None, c, 3.5)
        for x, y in ((-1, -1), (1, 1), (0, 0), (1, -1), (-1, 1)):
            a.dot(m + x * 10, m + y * 10, 3.8, c)
    elif i == 6:
        a.box(m - 24, m + 9, m + 24, m + 21, 4, None, c, 3); a.arrow(m, m - 22, m, m + 2, c, 4, 13)
    elif i == 7:
        a.arrow(m, m, m - 24, m, c, 4, 12); a.arrow(m, m, m + 24, m, c, 4, 12)
    elif i == 8:
        a.arrow(m, m, m, m - 24, c, 4, 12); a.arrow(m, m, m, m + 24, c, 4, 12)
    else:
        a.box(m - 11, m - 24, m + 11, m + 24, 10, None, c, 3.5); a.line([(m - 5, m - 6), (m + 5, m - 6)], c, 5)
    return a.done()


def dst_frame(i):
    a, m = badge(PINK, i == 0), ICON / 2
    if i == 0:
        a.line([(m - 12, m), (m + 12, m)], MUTED); a.line([(m, m - 12), (m, m + 12)], MUTED)
    elif i >= 7:
        bus, what = DST[i].split()
        a.text(m, 28, bus, 30, mix(PINK, WHITE, 0.45)); a.text(m, 57, what.upper(), 17, WHITE)
    elif DST[i] == "Low Cut":
        a.text(m, 32, "LOW", 19, WHITE); a.text(m, 53, "CUT", 19, WHITE)
    else:
        a.text(m, m - 1, DST[i].upper(), 17, WHITE)
    return a.done()


def cable_frame(i):
    """Thicker and brighter with more amount: pink pushes up, lilac pulls down, a thin grey wire does nothing."""
    w, h = CABLE
    v = (i - NCABLE // 2) / (NCABLE // 2)
    m, up = abs(v), v >= 0
    col = (120, 118, 145) if m < 0.02 else PINK if up else LILAC
    pts = [(12 + (w - 24) * t / 60, h / 2 + (-6 if up else 6) * m * math.sin(math.pi * t / 60)) for t in range(61)]
    a = Art(w, h)
    a.line(pts, col, 2.5 + 9 * m)
    for x, y in (pts[0], pts[-1]):
        a.dot(x, y, 7, col)
    if m >= 0.02:
        s, q = 5 + 4 * m, 1 if up else -1
        for t in (20, 40):                                     # which way it pushes
            x, y = pts[t]
            a.d.polygon([(px * SS, py * SS) for px, py in ((x - s, y + s * q), (x + s, y + s * q), (x, y - 1.6 * s * q))], fill=WHITE + (255,))
    return a.done(3 if m >= 0.02 else 0)


def pictures():
    bg = blank_page("PADS")
    cards(bg, [(15, 540, 614, 60)] + [(x, y, 294, 120) for x in KIT_X[2:] for y in KIT_Y[:2]] + [(655, 346, 614, 254)])
    t = Art(W, H)
    for k, (word, what) in enumerate([("HIT", "keeps the corner you strike"), ("SLIDE", "follows your finger while you hold"), ("SLICE PADS", "play that one slice the new way"), ("SEQUENCE PADS", "change every step of the pattern")]):
        t.text(677, 376 + k * 44, word, 24, PINK, "lm")
        t.text(872, 376 + k * 44, what, 24, WHITE, "lm", "TitilliumWeb-SemiBold.ttf")
    t.text(677, 566, "The track's MPE must be on too.", 24, LILAC, "lm")
    t.text(1140, 250, "finger input", 22, MUTED, "lm", "TitilliumWeb-SemiBold.ttf")
    t.text(1000, 294, "The pads switch it on", 22, MUTED, "lm", "TitilliumWeb-SemiBold.ttf")
    for k, cap in enumerate(["LEFT-RIGHT", "UP-DOWN", "PRESS"]):
        t.text(37 + k * 212, 570, cap, 22, MUTED, "lm")
    bg.alpha_composite(t.done())
    bg.convert("RGB").save(os.path.join(OUT, "page_pads.png"))
    film([pad_frame(s, bg).convert("RGB") for s in range(6)], "pad_corners.png")
    film([job_frame(i) for i in range(len(FX))], "pad_jobs.png")
    bg = blank_page("CABLES")
    a = cards(bg, [(x, y, ROW_W, ROW_H) for x in ROW_X for y in ROW_Y] + [(x, 490, 294, 120) for x in KIT_X])
    a = Art(W, H)
    for x in ROW_X:
        for y in ROW_Y:
            for i in range(26):                                # a dotted line where nothing is plugged in
                a.dot(x + 120 + (ROW_W - 240) * i / 25, y + 6 + ICON / 2, 1.8, EDGE)
    bg.alpha_composite(a.done())
    bg.convert("RGB").save(os.path.join(OUT, "page_cables.png"))
    film([src_frame(i) for i in range(len(SRC))], "src_icons.png")
    film([dst_frame(i) for i in range(len(DST))], "dst_icons.png")
    film([cable_frame(i) for i in range(NCABLE)], "cable.png")


# ------------------------------------------------------------------------------------------ layouts
def use(name, kind, param, x, y, w, h, need=()):
    """One control. With `need` it shows only while those parameters are not Off."""
    b = O(("version", 2 if need else 1), ("acceptsHWFocus", "Yes"), ("showWhenDataModelInvalid", "Hide"), ("whenVisible", "Always"),
          ("boundsType", "Absolute"), ("bounds", "%d %d %d %d" % (x, y, w, h)))
    if need:
        b.append(("additionalInvalidatingHandles", ["NonZero/" + n for n in need]))
    return entry(name, kind, O(("version", 1), ("handleName", "Data")), b, remap=[("Data", param)])


def value(name, param, x, y, w, h, size, col, just="horizontallyCentred verticallyCentred", need=()):
    ts = O(("version", 1), ("font", O(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
           ("colour", "ff%02x%02x%02x" % col), ("justification", just), ("case", "Original"))
    e = use(name, "Label", param, x, y, w, h, need)
    setk(get(e, "bounds"), "acceptsHWFocus", "No")
    setk(get(e, "componentData"), "data", O(("version", 1), ("textStyle", ts), ("type", "Value"), ("handleName", "Data")))
    return e


def add_control(defs, key, like, w, h, strip, frames, box, drag="Vertical"):
    """A film-strip control that opens the same pop-up as the control it copies."""
    d = copy.deepcopy(next(d for d in defs if get(d, "key") == like))
    setk(d, "key", key)
    v = get(d, "value")
    focus = next(c for c in get(v, "componentsData") if get(get(c, "componentData"), "type") == "Focus")
    setk(get(focus, "bounds"), "bounds", "0 0 %d %d" % (w, h))
    data = O(("version", 3), ("knobType", "FilmStrip"), ("filmStrip", strip), ("numFrames", frames), ("invert", False), ("dragOrientation", drag), ("handleName", "Data"))
    setk(v, "componentsData", [focus, entry("picture", "Knob", data, bounds(*box))])
    defs.insert(0, d)


def page(name, picture, key, sub, comps, qbounds):
    t = tab(name, comps, "ff12142c")
    for k in ("focussed", "unfocussed"):
        setk(get(get(get(t, "componentDefinition"), "backgroundData"), k), "image", picture)
    setk(t, "fnKeyIndex", key); setk(t, "fnKeySubIndex", sub)
    setk(t, "qlinkBoundsData", qbounds)
    return t


def main():
    pictures()
    params = json.load(open(os.path.join(HERE, "..", "build", "params.json")))["params"]
    index = {p["name"]: p["index"] for p in params}
    P = lambda n: "Parameter %d" % index[n]
    path = os.path.join(OUT, "TUI.json")
    tui = load_pairs(path)
    data = get(tui, "pageData")
    defs = get(get(data, "componentDefinitions"), "localComponentDefinitions")
    mine = ("cornerJob", "cableFrom", "cableTo", "cableAmount")
    defs[:] = [d for d in defs if get(d, "key") not in mine]
    add_control(defs, "cornerJob", "knobUniMenu", QW, QH, "pad_jobs.png", len(FX), ((QW - JOB[0]) // 2, (QH - JOB[1]) // 2) + JOB)
    add_control(defs, "cableFrom", "knobUniMenu", ICON, ICON, "src_icons.png", len(SRC), (0, 0, ICON, ICON))
    add_control(defs, "cableTo", "knobUniMenu", ICON, ICON, "dst_icons.png", len(DST), (0, 0, ICON, ICON))
    add_control(defs, "cableAmount", "knobBi", CABLE[0], CABLE[1] + 20, "cable.png", NCABLE, (0, 10) + CABLE, "Horizontal")

    film_pad = entry("pad", "Image", O(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", "pad_corners.png"), ("numFrames", 6), ("handleName", P("Pad Corner"))), bounds(*PAD))
    pads = [film_pad] + [use(n, "cornerJob", P(n), *corner_xy(k), QW, QH) for k, n in enumerate(CORNERS)]
    pads += [value(n, P(n), x, 554, 70, 34, 26, WHITE, "left verticallyCentred") for n, x in (("Pad X", 158), ("Pad Y", 360), ("Pad Press", 534))]
    kit = [("MPCe Pads", "toggle", 2, 0), ("Pad Style", "toggle", 3, 0), ("Roll Rate", "knobUniMenu", 2, 1)]
    pads += [use(n, kind, P(n), KIT_X[c] + 8, KIT_Y[r] + 6, 278, 107) for n, kind, c, r in kit]

    cables = []
    for r in range(6):
        x, y = ROW_X[r // 3], ROW_Y[r % 3]
        f, t, a = ("Cable %d %s" % (r + 1, q) for q in ("From", "To", "Amount"))
        ends = (P(f), P(t))
        cables += [use(f, "cableFrom", P(f), x + 12, y + 6, ICON, ICON), use(a, "cableAmount", P(a), x + (ROW_W - CABLE[0]) // 2, y + 8, CABLE[0], CABLE[1] + 20, ends),
                   use(t, "cableTo", P(t), x + ROW_W - 12 - ICON, y + 6, ICON, ICON),
                   value(f + " text", P(f), x + 14, y + 92, 170, 34, 24, WHITE, "left verticallyCentred"), value(t + " text", P(t), x + ROW_W - 184, y + 92, 170, 34, 24, WHITE, "right verticallyCentred"),
                   value(a + " text", P(a), x + ROW_W // 2 - 70, y + 92, 140, 34, 28, PINK, need=ends)]
    lfos = ["LFO 1 Shape", "LFO 1 Rate", "LFO 2 Shape", "LFO 2 Rate"]
    cables += [use(n, "knobUniMenu", P(n), KIT_X[k] + 8, 496, 278, 107) for k, n in enumerate(lfos)]

    tabs = get(data, "tabs")
    tabs[:] = [t for t in tabs if get(t, "tabName") not in ("PADS", "CABLES")]
    tabs.append(page("PADS", "page_pads.png", 5, 0, pads, []))
    tabs.append(page("CABLES", "page_cables.png", 5, 1, cables, []))
    pages_12.build(sys.modules[__name__], tui, data, defs, tabs, P, params)
    for t in tabs:                                             # fixed texts bound to nothing stay blank on the MPC: bind them to parameter 0
        for c in get(get(t, "componentDefinition"), "componentsData"):
            d = get(get(c, "componentData"), "data")
            if get(get(c, "componentData"), "type") == "Label" and get(d, "type") == "Text" and get(d, "handleName") == "Invalid":
                setk(d, "handleName", "Data")
                setk(c, "handle remapping", O(("version", 1), ("map", [O(("key", "Data"), ("value", "Parameter 0"))])))
    words = get(data, "replacementStrings")
    new = {P(p["name"]): p["choices"] for p in params if (p["index"] >= index["MPCe Pads"] or p["name"] == "Strip Path") and p.get("choices") and not p["name"].startswith("MPE")}
    # the MPC only sets a radio button's or film's value when it has a word for every position
    steps = re.compile(r"Edit Step|Vis (Seq|Col|Loop) \d+|Vis Out|Load (Tap|Place)|Load Row Kind \d+")
    new.update({P(p["name"]): [str(v) for v in range(p["min"], p["max"] + 1)] for p in params if steps.fullmatch(p["name"])})
    words[:] = [w for w in words if get(w, "key") not in new] + [O(("key", k), ("value", v)) for k, v in new.items()]
    open(path, "w").write(dump_pairs(tui) + "\n")

    path = os.path.join(OUT, "Q-Links.json")
    ql = load_pairs(path)
    maps = get(get(ql, "Screen Mode Q-Links"), "map")
    maps[:] = [m for m in maps if get(m, "Tab") != 6]
    pages_12.qlinks(maps, index)
    grid = {1: [["Top Left", "Top Right", "MPCe Pads", "Pad Style"], ["Low Left", "Low Right", "Roll Rate", None], [None] * 4, [None] * 4],
            2: [["Cable %d %s" % (r + 1 + c, q) for c in (0, 3) for q in ("From", "Amount")] for r in range(3)] + [lfos]}
    for sub, rows in grid.items():                             # Q-Link 13-16 is the top row
        cells = {13 + c - 4 * r: index[n] if n else -1 for r, row in enumerate(rows) for c, n in enumerate(row)}
        maps.append(O(("Tab", 6), ("SubTab", sub), ("Bank Direction", "RowTopDown"), ("Q-Links", O(*[("Q-Link %d" % i, cells[i]) for i in range(1, 17)]))))
    open(path, "w").write(dump_pairs(ql) + "\n")
    pages_12.tidy(OUT, set(re.findall(r'[\w-]+\.png', open(os.path.join(OUT, "TUI.json")).read())) | {"page_03.png"})


main()
