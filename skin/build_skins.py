#!/usr/bin/env python3
"""build_skins.py - Splinter (MPC) touch UI -> ../skins/

  F1 PERFORM  hand-made, live:
              * LOOPS A-D: sound, detected beats / BPM / key / slice count, on/off, a flash when a slice plays
              * WAVEFORM of the viewed loop (Auto = the loop playing now) with its slice points and playhead
              * SEQUENCE: 32 steps (on / playing / locked); tap a step to select it for the STEP editor
              * STEP editor values, ROLL and RE-ROLL
              * XY pad: X = Bus A Cutoff, Y = Bus B Delay; XY Strip (Q-Link 3 / touch strip) moves both
  F2 SEQ (sub-tab SLICE)   F3 LOOPS   F4 BUS A / BUS B   F5 STEP

Usage (after a native build so build/params.json exists):
    python3 skin/build_skins.py --sdk /path/to/mpc-plugin-builder-sdk
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import neonkit as nk  # noqa: E402

PINK, CYAN, LIME, VIOLET = (236, 64, 154), (64, 208, 224), (184, 232, 64), (124, 92, 240)
LOOPC = [PINK, CYAN, LIME, VIOLET]
NAVY = (18, 20, 44)


def bus(n):
    b = "Bus %s " % n
    return [b + x for x in ["Drive", "Crush", "Filter", "Cutoff", "Resonance", "Delay", "Delay Feedback", "Delay Time", "Reverb", "Level"]]


PAGES = [
    ("SEQ", ["Steps", "Rate", "Swing", "Chance", "Nudge", "Random Pitch", "Tighten", "Choke", "Glitch", "Density", "Time Mode", "Key",
             "Roll", "Re-Roll", "Master", "Dry Level"]),
    ("SLICE", ["Slice Mode", "Sensitivity", "Slice Count", "Grid", "Loop A Sound", "Loop B Sound", "Loop C Sound", "Loop D Sound",
               "View Loop", "Low Cut", "Glue", "Preset"]),
    ("LOOPS", [("Loop %s " % L) + x for L in "ABCD" for x in ["On", "Gain", "Beats", "Pitch"]]),
    ("BUS A", bus("A")),
    ("BUS B", bus("B")),
    ("STEP", ["Edit Step", "Step On", "Step Loop", "Step Slice", "Step Ratchet", "Step Pitch", "Step Reverse", "Step Fade", "Step Split",
              "Step Bus", "Step Lock", "Step Velocity", "XY Strip", "Strip Path"]),
]
FN = {"SEQ": (1, 0), "SLICE": (1, 1), "LOOPS": (2, 0), "BUS A": (3, 0), "BUS B": (3, 1), "STEP": (4, 0)}
DYNAMIC = {"Preset", "Loop A Sound", "Loop B Sound", "Loop C Sound", "Loop D Sound"}
BIPOLAR = ("Step Pitch", "Loop A Pitch", "Loop B Pitch", "Loop C Pitch", "Loop D Pitch")
QLINKS = ["Bus A Cutoff", "Bus B Delay", "XY Strip", "Preset", "Edit Step", "Step Slice", "Step Loop", "Step Ratchet",
          "Step Pitch", "Glitch", "Density", "Swing", "Chance", "Tighten", "Key", "Master"]
THEME = {"kit": "mpc-red", "accent": "ffec409a", "background": "ff12142c", "text": "fff0f0ff", "muted": "ffa0a8d8"}
COLS = [PINK, CYAN, LIME, VIOLET]

LOOPS = (14, 70, 770, 186)
TILE_W = 182
WAVE = (14, 194, 770, 318)
WV_X, WV_Y, WV_W, WV_H = 70, 222, 686, 84
SEQ = (14, 326, 770, 456)
ST_X, ST_Y, ST_W, ST_H, ST_GAP = 26, 352, 44, 46, 2
STEP = (14, 464, 770, 576)


def step_box(i):
    row, col = divmod(i, 16)
    return (ST_X + col * (ST_W + ST_GAP), ST_Y + row * (ST_H + 6), ST_W, ST_H)


def perform(P):
    c = [nk.value("preset", P("Preset"), 250, 10, 300, 30, 24, nk.WHITE, "left verticallyCentred"),
         nk.toggle("roll", P("Roll"), "roll_on.png", "roll_off.png", 556, 8, 104, 50),
         nk.toggle("reroll", P("Re-Roll"), "reroll_on.png", "reroll_off.png", 664, 8, 106, 50)]
    for s, L in enumerate("ABCD"):
        x = LOOPS[0] + 8 + s * (TILE_W + 6)
        c += nk.film_strip("flash %d" % s, "flash%d_" % s, P("Vis Loop %d" % (s + 1)), 8, x + 6, 80, 30, 30, first=1)
        c.append(nk.toggle("lon %d" % s, P("Loop %s On" % L), "lon%d.png" % s, "loff%d.png" % s, x + 120, 76, 56, 36))
        c.append(nk.value("lsrc %d" % s, P("Loop %s Sound" % L), x + 6, 114, TILE_W - 12, 30, 17, nk.WHITE, "left verticallyCentred"))
        c.append(nk.value("linfo %d" % s, P("Loop %s Info" % L), x + 6, 146, TILE_W - 12, 34, 11, LOOPC[s], "left verticallyCentred"))
    cw = WV_W / 32
    for k in range(32):
        x = int(WV_X + k * cw)
        c += nk.film_strip("wave %d" % k, "wave", P("Vis Wave %d" % (k + 1)), 12, x + 1, WV_Y, int(cw) - 2, WV_H)
        c += nk.film_strip("mark %d" % k, "mark", P("Vis Mark %d" % (k + 1)), 2, x - 1, WV_Y - 4, 6, WV_H + 8, first=1)
    c += nk.marker_strip("head", "head.png", P("Vis Head"), 33, [(int(WV_X + k * cw + cw / 2) - 6, WV_Y - 8, 12, WV_H + 16) for k in range(32)])
    c += nk.film_strip("viewed", "viewed", P("Vis Viewed"), 5, 22, 230, 42, 42, first=1)
    c.append(nk.value("view", P("View Loop"), 18, 276, 50, 30, 14, nk.WHITE))
    for i in range(32):
        bx = step_box(i)
        c += nk.film_strip("step %d" % i, "step", P("Vis Step %d" % (i + 1)), 9, *bx)
    c += [nk.button("sel %d" % i, "sel.png", "blank.png", P("Edit Step"), i + 1, 32, *step_box(i)) for i in range(32)]
    # step editor read-outs (Q-Links 5-9 turn them)
    fields = [("STEP", "Edit Step", 70), ("SLICE", "Step Slice", 70), ("LOOP", "Step Loop", 60), ("RATCHET", "Step Ratchet", 80),
              ("PITCH", "Step Pitch", 70), ("SPLIT", "Step Split", 96), ("BUS", "Step Bus", 80)]
    x = 26
    for cap, name, w in fields:
        c.append(nk.text("cap %s" % name, cap, x, 488, w, 18, 12, CYAN))
        c.append(nk.value("val %s" % name, P(name), x, 506, w, 30, 20, nk.WHITE, "left verticallyCentred"))
        x += w + 6
    for k, (name, lab) in enumerate([("Step On", "ON"), ("Step Reverse", "REV"), ("Step Lock", "LOCK")]):
        c.append(nk.toggle("tg %s" % name, P(name), "tg%d_on.png" % k, "tg%d_off.png" % k, 590 + k * 60, 492, 56, 40))
    c.append(nk.text("hint2", "TAP A STEP TO EDIT IT   Q5 STEP  Q6 SLICE  Q7 LOOP  Q8 RATCHET  Q9 PITCH   PADS C1+ PLAY SLICES   HOLD C3+ = SEQUENCE",
                     14, 584, 760, 30, 12, (220, 210, 255)))
    c += nk.xy_block(P, COLS, "Bus A Cutoff", "Bus B Delay", "X  BUS A CUTOFF", "Y  BUS B DELAY", meters="out", envs=False,
                     hint="Q1 CUTOFF   Q2 DELAY   Q3 XY STRIP   Q4 PRESET   TOUCH STRIP: Q-LINK MODE")
    return c


def make_images(out):
    import math
    from PIL import Image, ImageDraw

    def warp(x, y):                                  # shards: the grid is cut into offset slices
        band = int(x // 110)
        return (x + (band % 2) * 8, y + math.sin(band * 1.7) * 18 + (y / nk.H) * band * 3)
    bg = nk.background(warp, [VIOLET, PINK, CYAN], seed=51, step=30, glitch=22, darken=150)
    nk.logo(bg, (18, -4), "SPLINTER", 54, (PINK, CYAN))
    nk.split_text(bg, (250, 46), "SLICE SEQUENCER  BY ECHOSCAPE", 12, (200, 180, 230), split=0)
    nk.panel(bg, LOOPS, PINK, title=None)
    for s, L in enumerate("ABCD"):
        x = LOOPS[0] + 8 + s * (TILE_W + 6)
        nk.panel(bg, (x, 76, x + TILE_W, 182), LOOPC[s], fill_alpha=200, radius=10, width=2)
        nk.split_text(bg, (x + 44, 84), "LOOP " + L, 18, LOOPC[s], split=0)
    nk.panel(bg, WAVE, CYAN, title=None)
    nk.split_text(bg, (WV_X + WV_W, 200), "WAVEFORM + SLICES", 12, (170, 200, 230), anchor="ra", split=0)
    nk.panel(bg, SEQ, VIOLET, title="SEQUENCE", title_size=14)
    nk.panel(bg, STEP, PINK, title="STEP", title_size=14)
    nk.xy_block_images(out, bg, COLS, "BUS A CUTOFF", "BUS B DELAY", meters="out", envs=False)
    nk.save(bg, out, "bg_perform.png")
    pages = nk.background(warp, [VIOLET, PINK], seed=52, step=40, glitch=10, darken=190)
    nk.logo(pages, (1080, -6), "SPLINTER", 36, (PINK, CYAN))
    nk.save(pages, out, "bg_pages.png")

    nk.pill(out, "roll_on.png", 104, 50, PINK, "ROLL", True, 22)
    nk.pill(out, "roll_off.png", 104, 50, PINK, "ROLL", False, 22)
    nk.pill(out, "reroll_on.png", 106, 50, VIOLET, "RE-ROLL", True, 17)
    nk.pill(out, "reroll_off.png", 106, 50, VIOLET, "RE-ROLL", False, 17)
    for s in range(4):
        nk.pill(out, "lon%d.png" % s, 56, 36, LOOPC[s], "ON", True, 14)
        nk.pill(out, "loff%d.png" % s, 56, 36, LOOPC[s], "OFF", False, 14)
        for k in range(1, 8):
            im = Image.new("RGBA", (30, 30), (0, 0, 0, 0))
            ImageDraw.Draw(im).ellipse((5, 5, 25, 25), fill=LOOPC[s] + (int(255 * k / 7),))
            nk.save(nk.glow(im, 4, 1.2), out, "flash%d_%02d.png" % (s, k))
    for k, (col, lab) in enumerate([(LIME, "ON"), (CYAN, "REV"), (nk.ORANGE, "LOCK")]):
        nk.pill(out, "tg%d_on.png" % k, 56, 40, col, lab, True, 13)
        nk.pill(out, "tg%d_off.png" % k, 56, 40, col, lab, False, 13)
    # waveform column: a centred bar, louder = taller
    cw = int(WV_W / 32) - 2
    for k in range(12):
        im = Image.new("RGBA", (cw, WV_H), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        h = max(2, int(WV_H * (0.06 + 0.94 * k / 11)))
        d.rectangle((1, (WV_H - h) // 2, cw - 2, (WV_H + h) // 2), fill=PINK + (230,))
        d.line((0, WV_H // 2, cw, WV_H // 2), fill=(90, 60, 120, 200))
        nk.save(im, out, "wave%02d.png" % k)
    im = Image.new("RGBA", (6, WV_H + 8), (0, 0, 0, 0))
    ImageDraw.Draw(im).rectangle((2, 0, 3, WV_H + 8), fill=nk.WHITE + (230,))
    nk.save(im, out, "mark01.png")
    nk.marker(out, "head.png", 12, WV_H + 16, LIME, "up")
    for s in range(4):
        im = Image.new("RGBA", (42, 42), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((2, 2, 40, 40), 8, fill=LOOPC[s] + (255,))
        d.text((21, 21), "ABCD"[s], fill=NAVY + (255,), font=nk.font(24, "display"), anchor="mm")
        nk.save(im, out, "viewed%02d.png" % (s + 1))
    # step cells: bit0 on, bit1 playing, bit2 locked; 8 = outside the sequence length
    for v in range(9):
        im = Image.new("RGBA", (ST_W, ST_H), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        if v == 8:
            d.rounded_rectangle((2, 2, ST_W - 3, ST_H - 3), 6, fill=(20, 18, 34, 180))
        else:
            on, play, lock = v & 1, v & 2, v & 4
            fill = (PINK if on else (34, 30, 64)) + (255,)
            d.rounded_rectangle((2, 2, ST_W - 3, ST_H - 3), 6, fill=fill, outline=(LIME if play else (70, 60, 110)) + (255,), width=3 if play else 1)
            if lock:
                d.rectangle((ST_W - 14, 6, ST_W - 6, 13), fill=nk.ORANGE + (255,))
            if play:
                im = nk.glow(im, 4, 1.0)
        nk.save(im, out, "step%02d.png" % v)
    sel = Image.new("RGBA", (ST_W, ST_H), (0, 0, 0, 0))
    ImageDraw.Draw(sel).rounded_rectangle((0, 0, ST_W - 1, ST_H - 1), 7, outline=nk.WHITE + (255,), width=3)
    nk.save(sel, out, "sel.png")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sdk", required=True)
    ap.add_argument("--basic", action="store_true")
    ap.add_argument("--out", default=None)
    ap.add_argument("--preview", default=None)
    a = ap.parse_args()
    custom = [dict(name="PERFORM", key=0, sub=0, build=perform, qlinks=QLINKS)]
    dest = nk.build(PROJECT, a.sdk, PAGES, FN, custom, THEME, make_images, DYNAMIC, BIPOLAR, out=a.out, basic=a.basic)
    if a.preview and not a.basic:
        nk.preview(dest, "PERFORM", a.preview)


if __name__ == "__main__":
    main()
