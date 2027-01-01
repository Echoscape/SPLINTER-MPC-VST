"""The two pages of 1.2: PERFORM (redrawn, with bigger words and a choice of what the XY pad moves) and LOAD (F3).
Called by add_pages.py, whose drawing helpers it uses. Everything here can be run again at any time."""
import copy
import math
import os

from PIL import Image

from skinlib import O, bounds, entry, get, setk

LOOPS = [(236, 64, 154), (166, 161, 255), (255, 158, 208), (122, 104, 236)]         # A-D: shades of the same pink and lilac
SEMI = "TitilliumWeb-SemiBold.ttf"
TAPS = (["none"] + ["slot%d" % i for i in range(4)] + "builtin mine drives up clear prev next half double preset- preset+ x- x+ y- y+".split()
        + ["row%d" % i for i in range(10)])                                          # the order of Tap in Splinter.cpp
LEVELS, COLS = 10, 32

# PERFORM
TX, TY, TW, TH, TG = 15, 76, 185, 104, 10                       # loop tiles
WAVE = (15, 190, 770, 122)
COL = (21, 96)
SEQ = (15, 322, 770, 132)
SX, SY, SP, SW, SH, SROW = 16, 328, 48, 48, 60, 60              # step tiles
FX0, FY, FW, FH, FPX, FPY = 15, 464, 148, 73, 155.5, 82         # step boxes
XY = (800, 76, 404, 356)
METER = (1214, 76, 51, 356)
MOVES = [(800, 442, 227, 86), (1038, 442, 227, 86)]
STRIPS = [(800, 538, 227, 80), (1038, 538, 227, 80)]
# LOAD
CARD_X, CARD_Y, CARD = [15, 335, 655, 975], 76, (290, 96)
SIDE_X, SIDE_Y, SIDE, SIDE_P = 15, 184, (196, 64), 73
ROW_X, ROW_Y, ROW, ROW_P = [224, 748], 240, (517, 58), 65
FOOT_Y = 570          # half speed means twice as many beats


def build(A, tui, data, defs, tabs, P, params):
    Art, film, mix, value = A.Art, A.film, A.mix, A.value
    PINK, LILAC, WHITE, MUTED, BACK, EDGE = A.PINK, A.LILAC, A.WHITE, A.MUTED, A.CARD, A.EDGE
    W, H, OUT = A.W, A.H, A.OUT
    save = lambda im, name: im.save(os.path.join(OUT, name))

    # -------------------------------------------------------------------------------------- small pictures
    def pill(w, h, text, size, on, icon=None):
        a = Art(w, h)
        a.box(2, 2, w - 2, h - 2, 14, mix(BACK, PINK, 0.85) if on else mix(BACK, LILAC, 0.16), PINK if on else mix(BACK, LILAC, 0.75), 2.5)
        c = WHITE
        if icon == "left" or icon == "right":
            s, m = (1 if icon == "left" else -1), (w / 2, h / 2)
            a.line([(m[0] + 7 * s, m[1] - 13), (m[0] - 7 * s, m[1]), (m[0] + 7 * s, m[1] + 13)], c, 5)
        else:
            a.text(w / 2, h / 2 - 1, text, size, c)
        return a.done()

    def press(w, h):
        a = Art(w, h)
        a.box(2, 2, w - 2, h - 2, 14, WHITE)
        im = a.done()
        im.putalpha(im.getchannel("A").point(lambda v: v // 4))
        name = "press_%dx%d.png" % (w, h)
        save(im, name)
        return name

    def button(name, param, x, y, w, h, on, off="blank.png", bid=1, n=1):
        return entry(name, "Button", O(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", bid), ("numButtonsInGroup", n), ("handleName", param), ("gestureBehaviour", "Instant")), bounds(x, y, w, h))

    def tap(what, x, y, w, h):
        return button("tap " + what, P("Load Tap"), x, y, w, h, press(w, h), bid=TAPS.index(what), n=len(TAPS))

    def strip(name, param, picture, frames, x, y, w, h):
        return entry(name, "Image", O(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", picture), ("numFrames", frames), ("handleName", param)), bounds(x, y, w, h))

    def toggle(name, param, caption, x, y, w, h, key):
        for on in (0, 1):
            a = Art(w, h)
            a.box(2, 2, w - 2, h - 2, 12, mix(BACK, PINK, 0.8) if on else mix(BACK, LILAC, 0.1), PINK if on else EDGE, 2.5)
            a.text(w / 2, h * 0.3, caption, 19, WHITE if on else MUTED)
            a.text(w / 2, h * 0.68, "ON" if on else "OFF", 26, WHITE)
            save(a.done(), "%s_%s.png" % (key, "on" if on else "off"))
        return button(name, param, x, y, w, h, key + "_on.png", key + "_off.png")

    # a value without a knob: drag it, turn it with a Q-Link, double-tap for the big view
    for key, like in (("fieldMenu", "knobUniMenu"), ("fieldKnob", "knobUni"), ("fieldBi", "knobBi")):
        defs[:] = [d for d in defs if get(d, "key") != key]
        A.add_control(defs, key, like, FW, FH, "field_none.png", 2, (0, 0, FW, FH))
    film([Art(FW, FH).done()] * 2, "field_none.png")

    def field(name, kind, x, y, w=FW, size=30):
        return [A.use(name, kind, P(name), x, y, FW, FH), value(name + " text", P(name), x + 4, y + 30, w - 8, 38, size, WHITE)]

    # ------------------------------------------------------------------------------------------ PERFORM
    bg = A.blank_page("")
    A.cards(bg, [(TX + i * (TW + TG), TY, TW, TH) for i in range(4)] + [WAVE, SEQ, XY, METER] + MOVES + STRIPS)
    t = Art(W, H)
    for i in range(10):
        x, y = round(FX0 + (i % 5) * FPX), FY + (i // 5) * FPY
        if i not in (0, 5, 6):                                  # the three switches draw their own
            t.box(x + 2, y + 2, x + FW - 2, y + FH - 2, 12, BACK, EDGE, 2.5)
    for (x, y, w, h), s in zip(MOVES + STRIPS, ["LEFT-RIGHT MOVES", "UP-DOWN MOVES", "XY STRIP", "STRIP PATH"]):
        t.text(x + w / 2, y + 17, s, 18, LILAC)
    names = [["", "LOOP", "SLICE", "PITCH", "RATCHET"], ["", "", "HALF", "SEND TO", "VELOCITY"]]
    for r in range(2):
        for c in range(5):
            if names[r][c]:
                t.text(round(FX0 + c * FPX) + FW / 2, FY + r * FPY + 17, names[r][c], 18, LILAC)
    x, y, w, h = XY
    for k in range(1, 8):
        big = k == 4
        t.line([(x + w * k / 8, y + 4), (x + w * k / 8, y + h - 4)], mix(BACK, LILAC, 0.42 if big else 0.16), 1.6)
        t.line([(x + 4, y + h * k / 8), (x + w - 4, y + h * k / 8)], mix(BACK, LILAC, 0.42 if big else 0.16), 1.6)
    t.text(x + w / 2, y + h - 18, "XY PAD", 17, mix(BACK, LILAC, 0.6))
    bg.alpha_composite(t.done())
    a = Art(W, 66)                                              # the preset's box in the header
    a.box(260, 8, 648, 58, 12, BACK, EDGE, 2)
    bg.alpha_composite(a.done())
    for x0, ic in ((204, "left"), (656, "right")):
        bg.alpha_composite(pill(50, 50, "", 0, False, ic), (x0, 8))
    for (x, y, w, h) in MOVES:
        bg.alpha_composite(pill(48, 50, "", 0, False, "left"), (x + 6, y + 31))
        bg.alpha_composite(pill(48, 50, "", 0, False, "right"), (x + w - 54, y + 31))
    bg = bg.convert("RGB")
    save(bg, "page_perform.png")

    def badge(i, hit):                                          # a loop's letter; it lights up as the loop plays
        a, c = Art(46, 46), LOOPS[i]
        a.box(3, 3, 43, 43, 10, mix(mix(BACK, c, 0.3), mix(c, WHITE, 0.35), hit / 7), c, 2.5)
        a.text(23, 22, "ABCD"[i], 30, (20, 14, 34) if hit > 4 and i in (1, 2) else WHITE)
        return a.done()
    for i in range(4):
        film([badge(i, k) for k in range(8)], "badge_%s.png" % "abcd"[i])

    def step(f):
        a, cut = Art(SW, SH), lambda v, n: (v // n, v % n)
        if f == 0:
            a.box(3, 4, SW - 3, SH - 4, 8, mix(BACK, LILAC, 0.03), mix(BACK, LILAC, 0.14), 1.5)
            return a.done()
        sel, f = cut(f - 1, 20)
        lock, f = cut(f, 10)
        cur, on = cut(f, 5)
        c = LOOPS[on - 1] if on else LILAC
        a.box(3, 4, SW - 3, SH - 4, 8, mix(BACK, c, (1 if cur else 0.72) if on else (0.5 if cur else 0.1)), WHITE if sel else mix(BACK, c, 1 if on else 0.35), 3.5 if sel else 1.8)
        if on:
            a.text(SW / 2, SH / 2 - 1, "ABCD"[on - 1], 27, WHITE if on in (1, 4) and not cur else (20, 14, 34))
        if cur:
            a.box(11, SH - 13, SW - 11, SH - 9, 2, WHITE)
        if lock:                                                # a small padlock
            a.box(SW - 18, 13, SW - 7, 22, 2, WHITE); a.d.arc([v * A.SS for v in (SW - 16, 7, SW - 9, 18)], 180, 360, fill=WHITE + (255,), width=2 * A.SS)
        return a.done()
    film([step(f) for f in range(41)], "steps.png")

    def column(f):
        lvl, mark, head = f % LEVELS, f // LEVELS % 2, f // (2 * LEVELS)
        a = Art(*COL)
        if mark:
            a.line([(1, 2), (1, COL[1] - 2)], mix(BACK, LILAC, 0.85), 2)
        h = 2 + (COL[1] - 12) / 2 * lvl / (LEVELS - 1)
        a.box(4, COL[1] / 2 - h, COL[0] - 2, COL[1] / 2 + h, 3, WHITE if head else mix(PINK, BACK, 0.1))
        return a.done()
    film([column(f) for f in range(4 * LEVELS)], "wave_columns.png")
    film([(lambda a: (a.text(28, 24, "VIEW", 17, MUTED), a.text(28, 60, s, 24 if i == 0 else 38, LILAC if i == 0 else LOOPS[i - 1]), a.done())[-1])(Art(56, 96)) for i, s in enumerate(["AUTO", "A", "B", "C", "D"])], "view_pick.png")
    for k in range(16):
        a, n, mw, mh = Art(METER[2], METER[3]), 15, METER[2], METER[3]
        for i in range(n):
            y = mh - 12 - (i + 1) * (mh - 24) / n
            c = mix(LILAC, PINK, i / (n - 1))
            a.box(9, y + 2, mw - 9, y + (mh - 24) / n - 2, 3, c if i < k else mix(BACK, c, 0.16))
        save(a.done(), "out_%02d.png" % k)
    a = Art(64, 64)
    a.dot(32, 32, 24, PINK); a.dot(32, 32, 17, mix(PINK, WHITE, 0.25)); a.dot(32, 32, 7, WHITE)
    save(a.done(), "xy_puck.png")
    for s, w in (("ROLL", 130), ("RE-ROLL", 150)):
        for on in (0, 1):
            save(pill(w, 50, s, 25, True if on else False), "%s_%d.png" % ("roll" if s == "ROLL" else "reroll", on))
    for on in (0, 1):
        save(pill(76, 48, "ON" if on else "OFF", 22, on), "loop_%s.png" % ("on" if on else "off"))

    c = [value("preset", P("Preset"), 268, 12, 372, 42, 31, WHITE), tap("preset-", 204, 8, 50, 50), tap("preset+", 656, 8, 50, 50),
         button("roll", P("Roll"), 722, 8, 130, 50, "roll_1.png", "roll_0.png"), button("reroll", P("Re-Roll"), 862, 8, 150, 50, "reroll_1.png", "reroll_0.png")]
    for i, L in enumerate("ABCD"):
        x = TX + i * (TW + TG)
        c += [strip("letter " + L, P("Vis Loop %d" % (i + 1)), "badge_%s.png" % L.lower(), 8, x + 9, TY + 7, 46, 46),
              button("loop on " + L, P("Loop %s On" % L), x + TW - 83, TY + 4, 76, 48, "loop_on.png", "loop_off.png"),
              value("loop name " + L, P("Loop %s Name" % L), x + 11, TY + 49, TW - 16, 30, 24, WHITE, "left verticallyCentred"),
              value("loop info " + L, P("Loop %s Tempo Key" % L), x + 11, TY + 75, TW - 14, 27, 22, MUTED, "left verticallyCentred")]
    defs[:] = [d for d in defs if get(d, "key") != "viewPick"]
    A.add_control(defs, "viewPick", "knobUniMenu", 56, 96, "view_pick.png", 5, (0, 0, 56, 96))
    c.append(A.use("View Loop", "viewPick", P("View Loop"), 24, 203, 56, 96))
    c += [strip("wave %d" % i, P("Vis Col %d" % (i + 1)), "wave_columns.png", 4 * LEVELS, 92 + i * 21, 203, *COL) for i in range(COLS)]
    for i in range(32):
        x, y = SX + (i % 16) * SP, SY + (i // 16) * SROW
        c += [strip("step %d" % i, P("Vis Seq %d" % (i + 1)), "steps.png", 41, x, y, SW, SH), button("pick %d" % i, P("Edit Step"), x, y, SW, SH, "blank.png", bid=i, n=32)]
    fx = lambda k: round(FX0 + k * FPX)
    c += [toggle("step on", P("Step On"), "STEP", fx(0), FY, FW, FH, "box_step"), toggle("step reverse", P("Step Reverse"), "REVERSE", fx(0), FY + FPY, FW, FH, "box_reverse"),
          toggle("step lock", P("Step Lock"), "LOCK", fx(1), FY + FPY, FW, FH, "box_lock")]
    for n, kind, k, r in (("Step Loop", "fieldMenu", 1, 0), ("Step Slice", "fieldKnob", 2, 0), ("Step Pitch", "fieldBi", 3, 0), ("Step Ratchet", "fieldKnob", 4, 0),
                          ("Step Split", "fieldMenu", 2, 1), ("Step Bus", "fieldMenu", 3, 1), ("Step Velocity", "fieldKnob", 4, 1)):
        c += field(n, kind, fx(k), FY + r * FPY)
    c.append(entry("xy", "XYPad", O(("version", 1), ("xPositionHandle", P("XY Left-Right")), ("yPositionHandle", P("XY Up-Down")), ("image", "xy_puck.png")), bounds(*XY)))
    c += [button("out %d" % k, P("Vis Out"), *METER, "out_%02d.png" % k, bid=k, n=16) for k in range(16)]
    for (x, y, w, h), ax, v, to in zip(MOVES, "xy", ("XY Left-Right", "XY Up-Down"), ("Left-Right Moves", "Up-Down Moves")):
        c += [value(to, P(to), x + 55, y + 28, w - 110, 30, 24, WHITE), value(v, P(v), x + 55, y + 55, w - 110, 28, 23, PINK),
              tap(ax + "-", x + 6, y + 31, 48, 50), tap(ax + "+", x + w - 54, y + 31, 48, 50)]
    for (x, y, w, h), n, kind in zip(STRIPS, ("XY Strip", "Strip Path"), ("fieldKnob", "fieldMenu")):
        c += field(n, kind, x + (w - FW) // 2, y + 4)
    perform = A.page("PERFORM", "page_perform.png", 0, 0, c, [])

    # ------------------------------------------------------------------------------------------ LOAD
    bg = A.blank_page("LOAD")
    a = Art(W, H)
    a.box(224, 184, 1265, 232, 12, BACK, EDGE, 2)
    for k, s in enumerate(["BUILT-IN", "MY LOOPS", "DRIVES", "FOLDER UP", "", "CLEAR SLOT"]):
        if s:
            y = SIDE_Y + k * SIDE_P
            a.box(SIDE_X + 2, y + 2, SIDE_X + SIDE[0] - 2, y + SIDE[1] - 2, 14, mix(BACK, LILAC, 0.16), mix(BACK, LILAC, 0.75), 2.5)
            a.text(SIDE_X + SIDE[0] / 2, y + SIDE[1] / 2 - 1, s, 25, WHITE)
    a.text(224, FOOT_Y + 24, "Lit slot's tempo:", 23, LILAC, "lm")
    a.text(824, FOOT_Y + 24, "Tap a slot, then tap a loop.", 23, MUTED, "lm", SEMI)
    bg.alpha_composite(a.done())
    bg.alpha_composite(pill(190, 48, "HALF SPEED", 23, False), (410, FOOT_Y)); bg.alpha_composite(pill(200, 48, "DOUBLE SPEED", 23, False), (608, FOOT_Y))
    for x, s in ((1094, "left"), (1180, "right")):
        bg.alpha_composite(pill(80, 48, "", 0, False, s), (x, 184))
    bg = bg.convert("RGB")
    save(bg, "page_load.png")
    for on in (0, 1):
        a = Art(*CARD)
        a.box(2, 2, CARD[0] - 2, CARD[1] - 2, 14, mix(BACK, PINK, 0.3) if on else BACK, PINK if on else EDGE, 4 if on else 2)
        save(a.done(), "slot_%s.png" % ("on" if on else "off"))
        a = Art(*SIDE)
        a.box(2, 2, SIDE[0] - 2, SIDE[1] - 2, 14, mix(BACK, PINK, 0.8) if on else mix(BACK, LILAC, 0.16), PINK if on else mix(BACK, LILAC, 0.75), 2.5)
        a.text(SIDE[0] / 2, SIDE[1] / 2 - 1, "HEAR IT: " + ("ON" if on else "OFF"), 25, WHITE)
        save(a.done(), "hear_%s.png" % ("on" if on else "off"))

    def row(k):
        a, (w, h) = Art(*ROW), ROW
        if k == 0:
            return a.done()
        lit = k == 4
        a.box(2, 2, w - 2, h - 2, 12, mix(BACK, PINK, 0.5) if lit else mix(BACK, LILAC, 0.1), PINK if lit else mix(BACK, LILAC, 0.42), 3 if lit else 1.8)
        m, c = h / 2, WHITE if lit else PINK if k == 1 else LILAC
        if k in (1, 4):                                         # a sound
            for i, q in enumerate((7, 15, 10, 18, 6)):
                a.line([(18 + i * 7, m - q), (18 + i * 7, m + q)], c, 4)
        elif k == 2:                                            # a folder
            a.box(16, m - 16, 32, m, 4, c); a.box(16, m - 11, 50, m + 15, 4, c)
        else:                                                   # a drive
            a.box(16, m - 12, 50, m + 12, 5, None, c, 3.5); a.dot(41, m + 3, 3.5, c); a.line([(23, m + 3), (32, m + 3)], c, 3)
        return a.done()
    film([row(k) for k in range(5)], "load_rows.png")
    c = []
    for i, L in enumerate("ABCD"):
        x = CARD_X[i]
        c += [button("slot " + L, P("Load Into"), x, CARD_Y, *CARD, "slot_on.png", "slot_off.png", i, 4),
              strip("letter " + L, P("Vis Loop %d" % (i + 1)), "badge_%s.png" % L.lower(), 8, x + 12, CARD_Y + 25, 46, 46),
              value("loop name " + L, P("Loop %s Name" % L), x + 70, CARD_Y + 14, CARD[0] - 78, 36, 29, WHITE, "left verticallyCentred"),
              value("loop info " + L, P("Loop %s Info" % L), x + 70, CARD_Y + 50, CARD[0] - 74, 30, 22, LILAC, "left verticallyCentred"),
              button("pick slot " + L, P("Load Into"), x, CARD_Y, *CARD, "blank.png", bid=i, n=4)]      # on top: words and pictures take taps
    lit = []
    for k in range(4):                                          # which of the three places is open; a folder is one of the drives
        a, y = Art(SIDE[0], 2 * SIDE_P + SIDE[1]), min(k, 2) * SIDE_P
        a.box(2, y + 2, SIDE[0] - 2, y + SIDE[1] - 2, 14, None, PINK, 4)
        lit.append(a.done())
    film(lit, "load_place.png")
    c.append(strip("place", P("Load Place"), "load_place.png", 4, SIDE_X, SIDE_Y, *lit[0].size))
    c += [tap(s, SIDE_X, SIDE_Y + k * SIDE_P, *SIDE) for k, s in enumerate(["builtin", "mine", "drives", "up", None, "clear"]) if s]
    c.append(button("hear", P("Hear It"), SIDE_X, SIDE_Y + 4 * SIDE_P, *SIDE, "hear_on.png", "hear_off.png"))
    c += [value("path", P("Load Path"), 240, 188, 640, 40, 29, WHITE, "left verticallyCentred"), value("page", P("Load Page"), 890, 188, 190, 40, 25, LILAC, "right verticallyCentred"),
          tap("prev", 1094, 184, 80, 48), tap("next", 1180, 184, 80, 48), tap("double", 410, FOOT_Y, 190, 48), tap("half", 608, FOOT_Y, 200, 48)]
    for i in range(10):
        x, y = ROW_X[i // 5], ROW_Y + (i % 5) * ROW_P
        c += [strip("row %d" % i, P("Load Row Kind %d" % (i + 1)), "load_rows.png", 5, x, y, *ROW),
              value("row text %d" % i, P("Load Row %d" % (i + 1)), x + 64, y + 8, ROW[0] - 70, 42, 29, WHITE, "left verticallyCentred"), tap("row%d" % i, x, y, *ROW)]
    load = A.page("LOAD", "page_load.png", 2, 0, c, [])

    tabs[:] = [t for t in tabs if get(t, "tabName") not in ("PERFORM", "LOAD")]
    tabs.insert(0, perform)
    at = next(i for i, t in enumerate(tabs) if get(t, "tabName") == "LOOPS")
    setk(tabs[at], "fnKeySubIndex", 1)
    tabs.insert(at, load)


def qlinks(maps, index):
    cells = get(next(m for m in maps if get(m, "Tab") == 1), "Q-Links")
    setk(cells, "Q-Link 1", index["XY Left-Right"]); setk(cells, "Q-Link 2", index["XY Up-Down"])
    third = [m for m in maps if get(m, "Tab") == 3]
    if len(third) == 1:                                         # LOAD comes first now and has the same knobs as LOOPS
        new = copy.deepcopy(third[0])
        setk(third[0], "SubTab", 2)
        maps.insert(maps.index(third[0]), new)


def tidy(out, used):
    """Takes away pictures no page shows any more."""
    for f in sorted(os.listdir(out)):
        if f.endswith(".png") and f not in used:
            os.remove(os.path.join(out, f))
