"""neonkit.py - ECHOSCAPE 2.0 "neon wireframe" skin kit for the MPC plugin skins.

Shared by Meltdown 2, Rift 2, Warp Zone and Supernova. Everything is drawn procedurally here (no
outside artwork): warped wireframe grids, RGB-split line work, glitch bands and scanlines in neon
pink / cyan / green / orange on near-black, plus the film-strip frames the visualizers use.

Visualizers on the MPC are "film strips": stacked radio buttons bound to a display-only parameter,
one button per value, each with its own frame (or its own position, for markers). The plugin moves
those parameters from the audio thread ~30 times a second.
"""
import json
import math
import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from skinlib import O, bounds, dump_pairs, entry, get, label_text, label_value, load_pairs, setk, text_style  # noqa: E402,F401

W, H = 1280, 628
INK = (6, 5, 12)
PINK = (255, 46, 170)
CYAN = (0, 230, 255)
GREEN = (70, 255, 140)
ORANGE = (255, 140, 30)
PURPLE = (150, 80, 255)
YELLOW = (255, 228, 60)
RED = (255, 50, 70)
WHITE = (255, 255, 255)
FONTDIR = "/usr/share/fonts/truetype/google-fonts/ofl"


def argb(c, a=255):
    return "%02x%02x%02x%02x" % (a, c[0], c[1], c[2])


# ---------------------------------------------------------------- JSON components

def button(name, on, off, handle, bid, count, x, y, w, h, behaviour="Instant"):
    data = O(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", bid), ("numButtonsInGroup", count),
             ("handleName", handle), ("gestureBehaviour", behaviour))
    return entry(name, "Button", data, bounds(x, y, w, h))


def toggle(name, handle, on_img, off_img, x, y, w, h):
    return button(name, on_img, off_img, handle, 1, 1, x, y, w, h)


def film_strip(name, prefix, handle, frames, x, y, w, h, first=0):
    """One button per value, stacked; only the button matching the value shows its frame.
    Value 0 shows nothing when first=1 (frame files start at prefix01)."""
    return [button("%s %d" % (name, k), "%s%02d.png" % (prefix, k), "blank.png", handle, k, frames, x, y, w, h)
            for k in range(first, frames)]


def marker_strip(name, img, handle, frames, boxes):
    """Value k (1..) shows `img` at boxes[k-1]; value 0 shows nothing."""
    return [button("%s %d" % (name, k), img, "blank.png", handle, k, frames, *boxes[k - 1]) for k in range(1, frames)]


def image(name, path, x, y, w, h):
    return entry(name, "Image", O(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", path)), bounds(x, y, w, h))


def xypad(name, xh, yh, img, x, y, w, h):
    return entry(name, "XYPad", O(("version", 1), ("xPositionHandle", xh), ("yPositionHandle", yh), ("image", img)), bounds(x, y, w, h))


def knob(name, handle, strip, frames, x, y, w, h):
    data = O(("version", 3), ("knobType", "FilmStrip"), ("filmStrip", strip), ("numFrames", frames), ("invert", False),
             ("dragOrientation", "Vertical"), ("handleName", handle))
    return entry(name, "Knob", data, bounds(x, y, w, h, focus="Yes"))


def value(name, handle, x, y, w, h, size=22, colour=WHITE, just="horizontallyCentred verticallyCentred"):
    return label_value(name, handle, x, y, w, h, size, argb(colour), just)


def text(name, s, x, y, w, h, size=16, colour=CYAN, just="left verticallyCentred"):
    return label_text(name, s, x, y, w, h, size, argb(colour), just)


def root(comps, bg_image):
    bg = O(("version", 1), ("colour", argb(INK)), ("image", bg_image))
    return O(("version", 2), ("actions", []),
             ("backgroundData", O(("version", 1), ("focussed", bg), ("unfocussed", O(*list(bg))))),
             ("ignoreMousePresses", False), ("disableCoarseDataWheel", False), ("componentsData", comps))


def tab(name, comps, bg_image):
    return O(("version", 1), ("tabName", name), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
             ("componentDefinition", root(comps, bg_image)), ("qlinkBoundsData", []))


# ---------------------------------------------------------------- drawing

def font(size, kind="mono"):
    from PIL import ImageFont
    files = {"mono": ["anonymouspro/AnonymousPro-Bold.ttf"], "display": ["anton/Anton-Regular.ttf"]}[kind]
    for f in files:
        try:
            return ImageFont.truetype(os.path.join(FONTDIR, f), size)
        except OSError:
            pass
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


class Blend:
    """ImageDraw that blends translucent ink over what is already there (plain ImageDraw on an RGBA
    image replaces pixels, alpha included)."""

    def __init__(self, im):
        from PIL import ImageDraw
        self.im = im
        self.measure = ImageDraw.Draw(im)

    def _do(self, fn):
        from PIL import Image, ImageDraw
        layer = Image.new("RGBA", self.im.size, (0, 0, 0, 0))
        fn(ImageDraw.Draw(layer))
        self.im.alpha_composite(layer)

    def __getattr__(self, name):
        def call(*a, **k):
            self._do(lambda d: getattr(d, name)(*a, **k))
        return call


def add(base, layer):
    """Additive blend of an RGBA layer over an RGBA base (neon light adds up)."""
    from PIL import Image, ImageChops
    r = ImageChops.add(base.convert("RGB"), Image.alpha_composite(Image.new("RGBA", base.size, (0, 0, 0, 255)), layer).convert("RGB"))
    out = r.convert("RGBA")
    out.putalpha(ImageChops.lighter(base.getchannel("A"), layer.getchannel("A")))
    return out


def glow(im, radius=6, strength=1.0):
    from PIL import ImageEnhance, ImageFilter
    g = im.filter(ImageFilter.GaussianBlur(radius))
    if strength != 1.0:
        a = g.getchannel("A").point(lambda v: min(255, int(v * strength)))
        g.putalpha(a)
    return add(g, im)


def neon_lines(size, polylines, colour, width=2, split=3, blur=4, alpha=255):
    """Polylines drawn as glowing neon with an RGB split (red left, blue right)."""
    from PIL import Image, ImageDraw
    w, h = size
    out = Image.new("RGBA", size, (0, 0, 0, 0))
    chans = [((colour[0], 0, 0), -split), ((0, colour[1], 0), 0), ((0, 0, colour[2]), split)] if split else [(colour, 0)]
    for col, dx in chans:
        layer = Image.new("RGBA", size, (0, 0, 0, 0))
        d = ImageDraw.Draw(layer)
        for pl in polylines:
            d.line([(x + dx, y) for x, y in pl], fill=col + (alpha,), width=width, joint="curve")
        out = add(out, layer)
    return glow(out, blur, 0.9) if blur else out


def warped_grid(size, step, warp, colour_fn, width=1, split=2, blur=3, alpha=200, res=6):
    """A wireframe grid pushed around by warp(x, y) -> (x', y'); colour_fn(t) gives the line colour
    for t in 0..1 across the image."""
    from PIL import Image
    w, h = size
    out = Image.new("RGBA", size, (0, 0, 0, 0))
    groups = {}
    for gx in range(-step, w + step * 2, step):
        pl = [warp(gx, y) for y in range(-step, h + step, res)]
        groups.setdefault(colour_fn(gx / w), []).append(pl)
    for gy in range(-step, h + step * 2, step):
        pl = [warp(x, gy) for x in range(-step, w + step, res)]
        groups.setdefault(colour_fn(gy / h * 0.6 + 0.2), []).append(pl)
    for col, pls in groups.items():
        out = add(out, neon_lines(size, pls, col, width, split, 0, alpha))
    return glow(out, blur, 0.8) if blur else out


def mix(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def ramp(cols, t):
    t = min(max(t, 0.0), 0.9999) * (len(cols) - 1)
    i = int(t)
    return mix(cols[i], cols[i + 1], t - i)


def quantised(cols, steps=6):
    return lambda t: ramp(cols, round(t * steps) / steps)


def glitch_bands(im, n, seed, max_shift=40, tint=None):
    """Horizontal slices shifted sideways (and optionally tinted), like a corrupt video frame."""
    from PIL import Image
    rnd = random.Random(seed)
    w, h = im.size
    for _ in range(n):
        y = rnd.randint(0, h - 4)
        bh = rnd.randint(2, 18)
        dx = rnd.randint(-max_shift, max_shift)
        band = im.crop((0, y, w, min(h, y + bh)))
        if tint:
            col = rnd.choice(tint)
            overlay = Image.new("RGBA", band.size, col + (50,))
            band = Image.alpha_composite(band, overlay)
        im.paste(band, (dx, y))
    return im


def scanlines(im, alpha=28, every=3):
    d = Blend(im)
    for y in range(0, im.size[1], every):
        d.line((0, y, im.size[0], y), fill=(0, 0, 0, alpha))
    return im


def vignette(im, strength=170):
    from PIL import Image, ImageDraw, ImageFilter
    w, h = im.size
    m = Image.new("L", (w, h), 0)
    ImageDraw.Draw(m).ellipse((-w * 0.15, -h * 0.35, w * 1.15, h * 1.35), fill=255)
    m = m.filter(ImageFilter.GaussianBlur(120))
    dark = Image.new("RGBA", (w, h), INK + (strength,))
    dark.putalpha(m.point(lambda v: int((255 - v) * strength / 255)))
    im.alpha_composite(dark)
    return im


def panel(im, box, colour, fill_alpha=200, radius=14, width=2, title=None, title_size=18):
    """Dark glass panel with a neon outline (and an RGB-split title)."""
    from PIL import Image, ImageDraw
    x0, y0, x1, y1 = box
    d = Blend(im)
    d.rounded_rectangle(box, radius, fill=INK + (fill_alpha,))
    line = Image.new("RGBA", im.size, (0, 0, 0, 0))
    ImageDraw.Draw(line).rounded_rectangle(box, radius, outline=colour + (255,), width=width)
    im.alpha_composite(glow(line, 5, 0.9))
    if title:
        split_text(im, (x0 + 14, y0 + 6), title, title_size, colour)
    return im


def split_text(im, xy, s, size, colour, kind="mono", anchor="la", split=2):
    from PIL import Image, ImageDraw
    f = font(size, kind)
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    if split:
        d.text((xy[0] - split, xy[1]), s, fill=(255, 0, 60, 170), font=f, anchor=anchor)
        d.text((xy[0] + split, xy[1]), s, fill=(0, 200, 255, 170), font=f, anchor=anchor)
    d.text(xy, s, fill=colour + (255,), font=f, anchor=anchor)
    im.alpha_composite(glow(layer, 3, 0.7))


def logo(im, xy, s, size, cols):
    """Big display-font title with a chromatic split and glow."""
    from PIL import Image, ImageDraw
    f = font(size, "display")
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    d.text((xy[0] - 4, xy[1] + 1), s, fill=cols[0] + (230,), font=f)
    d.text((xy[0] + 4, xy[1] - 1), s, fill=cols[1] + (230,), font=f)
    d.text(xy, s, fill=WHITE + (255,), font=f)
    im.alpha_composite(glow(layer, 8, 1.0))


def background(warp, cols, seed, step=34, glitch=14, darken=150):
    """Full-screen warped wireframe on ink, RGB split, glitch bands, scanlines, vignette."""
    from PIL import Image
    im = Image.new("RGBA", (W, H), INK + (255,))
    grid = warped_grid((W, H), step, warp, quantised(cols), width=1, split=2, blur=3, alpha=170)
    im = add(im, grid)
    shade = Image.new("RGBA", (W, H), INK + (darken,))
    im.alpha_composite(shade)
    glitch_bands(im, glitch, seed, 50, tint=cols)
    scanlines(im)
    vignette(im)
    return im


# ---------------------------------------------------------------- film-strip frames

def save(im, out, name):
    im.save(os.path.join(out, name), optimize=True)


def blank(out):
    from PIL import Image
    save(Image.new("RGBA", (4, 4), (0, 0, 0, 0)), out, "blank.png")


def bar_frames(out, prefix, steps, w, h, cols, segs=None, gap=2):
    """Vertical segmented bar meter: frame k lights k of `segs` segments (frame 0 = dim only)."""
    from PIL import Image
    segs = segs or (steps - 1)
    for k in range(steps):
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = Blend(im)
        sh = (h - 4) / segs
        lit = round(k * segs / (steps - 1))
        for s in range(segs):
            y1 = h - 2 - s * sh
            y0 = y1 - sh + gap
            c = ramp(cols, s / max(1, segs - 1))
            d.rectangle((3, y0, w - 4, y1), fill=c + (235 if s < lit else 26,))
        if k:
            im = glow(im, 4, 0.8)
        save(im, out, "%s%02d.png" % (prefix, k))


def hbar_frames(out, prefix, steps, w, h, cols, segs=None, gap=2):
    from PIL import Image
    segs = segs or (steps - 1)
    for k in range(steps):
        im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        d = Blend(im)
        sw = (w - 4) / segs
        lit = round(k * segs / (steps - 1))
        for s in range(segs):
            x0 = 2 + s * sw
            c = ramp(cols, s / max(1, segs - 1))
            d.rectangle((x0, 3, x0 + sw - gap, h - 4), fill=c + (235 if s < lit else 26,))
        if k:
            im = glow(im, 4, 0.8)
        save(im, out, "%s%02d.png" % (prefix, k))


def ring_frames(out, prefix, steps, size, cols, width=8):
    """Arc meter around a circle, 270 degrees."""
    from PIL import Image, ImageDraw
    for k in range(steps):
        im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        box = (width, width, size - width, size - width)
        d.arc(box, 135, 405, fill=cols[0] + (40,), width=width)
        n = 48
        lit = int(n * k / (steps - 1))
        for i in range(lit):
            a0 = 135 + 270 * i / n
            d.arc(box, a0, a0 + 270 / n - 1, fill=ramp(cols, i / n) + (255,), width=width)
        if k:
            im = glow(im, 5, 0.9)
        save(im, out, "%s%02d.png" % (prefix, k))


def marker(out, name, w, h, colour, arrow="up"):
    """Thin glowing vertical marker line with a small arrow head."""
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx = w // 2
    d.line((cx, 8, cx, h - 2), fill=colour + (255,), width=2)
    if arrow == "right":
        d.polygon([(cx, 0), (cx + 7, 5), (cx, 10)], fill=colour + (255,))
    elif arrow == "left":
        d.polygon([(cx, 0), (cx - 7, 5), (cx, 10)], fill=colour + (255,))
    else:
        d.polygon([(cx - 5, 8), (cx + 5, 8), (cx, 0)], fill=colour + (255,))
    save(glow(im, 3, 1.0), out, name)


def pill(out, name, w, h, colour, label, on, size=20):
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    g = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(g).rounded_rectangle((5, 5, w - 6, h - 6), (h - 10) // 2, fill=colour + (190 if on else 30,))
    from PIL import ImageFilter
    im.alpha_composite(g.filter(ImageFilter.GaussianBlur(5)))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((7, 7, w - 8, h - 8), (h - 14) // 2, fill=(colour if on else (24, 18, 36)) + (255,),
                        outline=(colour if not on else WHITE) + (255,), width=2)
    d.text((w // 2, h // 2 + 1), label, fill=(INK if on else colour) + (255,), font=font(size), anchor="mm")
    save(im, out, name)


def xy_field(out, name, s, cols, label_x, label_y, warp_amt=0.12, seed=1):
    """XY pad face: a bulging wireframe with corner glows and axis captions."""
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (s, s), INK + (235,))
    c = s / 2

    def warp(x, y):
        dx, dy = x - c, y - c
        r = math.hypot(dx, dy) / c
        k = 1 + warp_amt * math.cos(min(r, 1.0) * math.pi / 2)
        return (c + dx * k, c + dy * k)
    im = add(im, warped_grid((s, s), s // 12, warp, quantised(cols, 4), 1, 2, 2, 150, 4))
    corners = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(corners)
    for (x, y), col in zip([(0, s), (s, s), (0, 0), (s, 0)], cols * 2):
        d.ellipse((x - s * 0.3, y - s * 0.3, x + s * 0.3, y + s * 0.3), fill=col + (60,))
    from PIL import ImageFilter
    im.alpha_composite(corners.filter(ImageFilter.GaussianBlur(s // 10)))
    edge = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    ImageDraw.Draw(edge).rounded_rectangle((2, 2, s - 3, s - 3), 22, outline=cols[0] + (255,), width=3)
    im.alpha_composite(glow(edge, 5))
    split_text(im, (s - 14, s - 12), label_x + "  >", 18, WHITE, anchor="rs")
    split_text(im, (14, 12), "^  " + label_y, 18, WHITE, anchor="lt")
    save(im, out, name)


def xy_dot(out, name, colour, size=60):
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse((6, 6, size - 6, size - 6), outline=WHITE + (255,), width=3)
    d.ellipse((size // 2 - 8, size // 2 - 8, size // 2 + 8, size // 2 + 8), fill=colour + (255,))
    d.line((0, size // 2, 10, size // 2), fill=colour + (255,), width=2)
    d.line((size - 10, size // 2, size, size // 2), fill=colour + (255,), width=2)
    d.line((size // 2, 0, size // 2, 10), fill=colour + (255,), width=2)
    d.line((size // 2, size - 10, size // 2, size), fill=colour + (255,), width=2)
    save(glow(im, 4, 1.0), out, name)


def curve_frame(w, h, ys, colour, grid_col=(60, 60, 90), fill=True, face=(10, 8, 18, 255)):
    """A transfer curve / waveform: ys are -1..1 samples across the width (opaque face by default)."""
    from PIL import Image, ImageDraw
    im = Image.new("RGBA", (w, h), face or (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.line((0, h / 2, w, h / 2), fill=grid_col + (160,), width=1)
    d.line((w / 2, 0, w / 2, h), fill=grid_col + (160,), width=1)
    n = len(ys)
    pts = [(i * (w - 1) / (n - 1), h / 2 - max(-1, min(1, y)) * (h / 2 - 6)) for i, y in enumerate(ys)]
    if fill:
        f = Image.new("RGBA", (w, h), (0, 0, 0, 0))
        ImageDraw.Draw(f).polygon([(0, h / 2)] + pts + [(w - 1, h / 2)], fill=colour + (50,))
        im.alpha_composite(f)
    return add(im, neon_lines((w, h), [pts], colour, 2, 2, 3))


def knob_strip(out, name, frames, size, cols, bipolar=False):
    """Film-strip knob (vertical strip of frames): dark disc, neon arc, pointer."""
    from PIL import Image, ImageDraw
    strip = Image.new("RGBA", (size, size * frames), (0, 0, 0, 0))
    for k in range(frames):
        t = k / (frames - 1)
        im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        m = size * 0.12
        d.ellipse((m + 6, m + 6, size - m - 6, size - m - 6), fill=(16, 12, 30, 255), outline=(60, 50, 90, 255), width=2)
        box = (m - 2, m - 2, size - m + 2, size - m + 2)
        d.arc(box, 135, 405, fill=(50, 40, 80, 255), width=5)
        a0, a1 = (270, 135 + 270 * t) if bipolar else (135, 135 + 270 * t)
        if bipolar and a1 < a0:
            a0, a1 = a1, a0
        if a1 - a0 > 0.5:
            d.arc(box, a0, a1, fill=ramp(cols, t) + (255,), width=5)
        ang = math.radians(135 + 270 * t)
        c = size / 2
        r0, r1 = size * 0.12, size * 0.30
        d.line((c + r0 * math.cos(ang), c + r0 * math.sin(ang), c + r1 * math.cos(ang), c + r1 * math.sin(ang)), fill=WHITE + (255,), width=3)
        strip.paste(glow(im, 3, 0.7), (0, k * size))
    save(strip, out, name)


# ---------------------------------------------------------------- build

def control(p, bipolar=()):
    if p["kind"] == "bool":
        return {"param": p["name"], "widget": "switch"}
    c = {"param": p["name"], "widget": "knob"}
    if p["kind"] == "choice":
        c["overlay"] = "menu"
    else:
        c["polarity"] = "bipolar" if p["name"] in bipolar else "unipolar"
    return c


def build(project, sdk, pages, fn, custom, theme, make_images, dynamic=(), bipolar=(), bg_generated="bg_pages.png", out=None, basic=False):
    """pages: [(tab name, [param names])] generated by gen_ui; fn: tab name -> (fn key, sub index);
    custom: [dict(name, key, sub, build=f(P) -> comps, qlinks=[16 names])] hand-made tabs, P(name) -> handle.
    make_images(out_dir) draws every image the custom tabs and bg_generated need."""
    params_path = os.path.join(project, "build", "params.json")
    if not os.path.exists(params_path):
        sys.exit("build/params.json not found: run  python3 tools/build.py <project> --target native  first")
    data = json.load(open(params_path))
    for p in data["params"]:
        if p["name"] in dynamic:
            p["kind"], p["choices"] = "int", []
    params = data["params"]
    by = {p["name"]: p for p in params}
    idx = {p["name"]: p["index"] for p in params}
    missing = [c for _, cs in pages for c in cs if c not in by]
    if missing:
        sys.exit("unknown parameters in pages: %s" % missing)
    ui = {"kit": {"theme": theme["kit"], "accent": theme["accent"]}, "qlinkGroups": "rows",
          "pages": [{"name": n, "controls": [control(by[c], bipolar) for c in cs]} for n, cs in pages],
          "style": {"background": theme["background"], "text": theme["text"], "muted": theme["muted"]}}
    tmp = tempfile.mkdtemp()
    patched = os.path.join(tmp, "params.json")
    json.dump(data, open(patched, "w"))
    ui_path = os.path.join(tmp, "ui.json")
    json.dump(ui, open(ui_path, "w"), indent=1)
    shutil.copy(ui_path, os.path.join(project, "ui.json"))
    gen = os.path.join(tmp, "skins")
    subprocess.check_call([sys.executable, os.path.join(sdk, "tools", "gen_ui.py"), "--params", patched,
                           "--ui", ui_path, "--out", gen, "--kit-cache", os.path.join(tmp, "kit")])
    tui_path, ql_path = os.path.join(gen, "TUI.json"), os.path.join(gen, "Q-Links.json")
    tui = load_pairs(tui_path)
    tabs = get(get(tui, "pageData"), "tabs")
    names = [get(t, "tabName") for t in tabs]
    P = lambda n: "Parameter %d" % idx[n]
    if not basic:
        for t in tabs:
            comp = get(t, "componentDefinition")
            bg = O(("version", 1), ("colour", theme["background"]), ("image", bg_generated))
            setk(comp, "backgroundData", O(("version", 1), ("focussed", bg), ("unfocussed", O(*list(bg)))))
        for k, c in enumerate(custom):
            tabs.insert(k, tab(c["name"], c["build"](P), c.get("bg", "bg_%s.png" % c["name"].lower().replace(" ", "_"))))
    allfn = dict(fn)
    for c in custom:
        allfn[c["name"]] = (c["key"], c["sub"])
    for t in tabs:
        key, sub = allfn[get(t, "tabName")]
        setk(t, "fnKeyIndex", key)
        setk(t, "fnKeySubIndex", sub)
    open(tui_path, "w").write(dump_pairs(tui) + "\n")
    ql = load_pairs(ql_path)
    mapping = get(get(ql, "Screen Mode Q-Links"), "map")
    for m in mapping:
        key, sub = fn[names[get(m, "Tab") - 1]]
        setk(m, "Tab", key + 1)
        setk(m, "SubTab", sub + 1)
    if not basic:
        for c in reversed(custom):
            q = c["qlinks"]
            assert len(q) == 16, c["name"]
            mapping.insert(0, O(("Tab", c["key"] + 1), ("SubTab", c["sub"] + 1), ("Bank Direction", "RowTopDown"),
                                ("Q-Links", O(*[("Q-Link %d" % (i + 1), idx[q[i]]) for i in range(16)]))))
    open(ql_path, "w").write(dump_pairs(ql) + "\n")
    if not basic:
        blank(gen)
        make_images(gen)
    dest = os.path.abspath(out or os.path.join(project, "skins"))
    if os.path.exists(dest):
        shutil.rmtree(dest)
    shutil.copytree(gen, dest)
    shutil.rmtree(tmp)
    print("skins written to", dest)
    return dest


def preview(skins, tab_name, out_png, values=None):
    """Rough PNG of a hand-made tab: background + images + the 'on' frame each film strip shows for
    `values` (handle -> value; default: a lively mid frame) + value labels as boxes. For eyeballing only."""
    from PIL import Image, ImageDraw
    tui = load_pairs(os.path.join(skins, "TUI.json"))
    for t in get(get(tui, "pageData"), "tabs"):
        if get(t, "tabName") != tab_name:
            continue
        cd = get(t, "componentDefinition")
        bgimg = get(get(get(cd, "backgroundData"), "focussed"), "image")
        im = Image.open(os.path.join(skins, bgimg)).convert("RGBA") if bgimg else Image.new("RGBA", (W, H), INK + (255,))
        d = ImageDraw.Draw(im)
        rnd = random.Random(7)
        chosen = {}
        for c in get(cd, "componentsData"):
            cdata = get(c, "componentData")
            typ, dat = get(cdata, "type"), get(cdata, "data")
            x, y, w, h = map(int, get(get(c, "bounds"), "bounds").split())
            if typ == "Image":
                im.alpha_composite(Image.open(os.path.join(skins, get(dat, "image"))).convert("RGBA").resize((w, h)), (x, y))
            elif typ == "Button":
                hnd, bid, cnt = get(dat, "handleName"), get(dat, "buttonId"), get(dat, "numButtonsInGroup")
                if hnd not in chosen:
                    chosen[hnd] = (values or {}).get(hnd, rnd.randint(max(1, cnt // 3), cnt - 1) if cnt > 1 else 1)
                if bid == chosen[hnd]:
                    f = os.path.join(skins, get(dat, "onImage"))
                    im.alpha_composite(Image.open(f).convert("RGBA").resize((w, h)), (x, y))
            elif typ == "XYPad":
                im.alpha_composite(Image.open(os.path.join(skins, get(dat, "image"))).convert("RGBA"), (x + w // 3, y + h // 2))
            elif typ == "Knob":
                strip = Image.open(os.path.join(skins, get(dat, "filmStrip"))).convert("RGBA")
                n = get(dat, "numFrames")
                fh = strip.size[1] // n
                fr = strip.crop((0, fh * (n * 2 // 3), strip.size[0], fh * (n * 2 // 3 + 1))).resize((w, h))
                im.alpha_composite(fr, (x, y))
            elif typ == "Label":
                ts = get(dat, "textStyle")
                col = get(ts, "colour")
                rgb = tuple(int(col[i:i + 2], 16) for i in (2, 4, 6))
                txt = get(dat, "text") if get(dat, "type") == "Text" else "<%s>" % get(cdata, "name")
                d.text((x + 2, y + h // 2), txt, fill=rgb, anchor="lm", font=font(max(10, int(get(get(ts, "font"), "height") * 0.8))))
        im.convert("RGB").save(out_png)
        return out_png
    raise KeyError(tab_name)


# ---------------------------------------------------------------- the shared XY mixer block (right side of PERFORM)

XY_X, XY_Y, XY_S = 790, 70, 410
MET_X, MET_Y, MET_W, MET_H = 1214, 70, 26, 410


def xy_block(P, cols, x_name="Macro 1", y_name="Macro 2", x_cap="X  MACRO 1", y_cap="Y  MACRO 2", meters=True, envs=True,
             strip=True, hint="Q1 X   Q2 Y   Q3 XY STRIP   Q4 PRESET   TOUCH STRIP: Q-LINK MODE"):
    c = [image("xy field", "xy_field.png", XY_X, XY_Y, XY_S, XY_S),
         xypad("xy", P(x_name), P(y_name), "xy_dot.png", XY_X, XY_Y, XY_S, XY_S)]
    if meters == "out":
        c += film_strip("out", "meterw", P("Vis Out"), 16, MET_X, MET_Y, MET_W + 32, MET_H)
    elif meters:
        c += film_strip("in", "meter", P("Vis In"), 16, MET_X, MET_Y, MET_W, MET_H)
        c += film_strip("out", "meter", P("Vis Out"), 16, MET_X + 32, MET_Y, MET_W, MET_H)
    if envs:
        for e in range(2):
            x = XY_X + e * 214
            c.append(text("env cap %d" % e, "ENV %d" % (e + 1), x, 488, 60, 26, 16, cols[e]))
            c += film_strip("env %d" % e, "env%d_" % (e + 1), P("Vis Env %d" % (e + 1)), 16, x + 56, 488, 140, 26)
    c.append(text("m1 cap", x_cap, XY_X, 522, 150, 22, 15, cols[0]))
    c.append(value("m1", P(x_name), XY_X, 542, 140, 30, 24, WHITE, "left verticallyCentred"))
    c.append(text("m2 cap", y_cap, XY_X + 150, 522, 150, 22, 15, cols[1]))
    c.append(value("m2", P(y_name), XY_X + 150, 542, 140, 30, 24, WHITE, "left verticallyCentred"))
    if strip:
        c.append(text("strip cap", "XY STRIP", XY_X + 300, 522, 180, 22, 15, cols[2]))
        c.append(value("strip", P("XY Strip"), XY_X + 300, 542, 80, 30, 24, WHITE, "left verticallyCentred"))
        c.append(value("path", P("Strip Path"), XY_X + 380, 542, 100, 30, 18, cols[2], "left verticallyCentred"))
    c.append(text("hint", hint, XY_X, 584, 480, 30, 13, (230, 220, 240)))
    return c


def xy_block_images(out, bg, cols, x_label="MACRO 1", y_label="MACRO 2", meters=True, envs=True):
    """Draws the block's frame onto bg and writes its frames (xy field/dot, meters, env bars)."""
    if meters == "out":
        panel(bg, (MET_X - 4, MET_Y - 4, MET_X + 62, MET_Y + MET_H + 4), CYAN, radius=8, width=1)
        split_text(bg, (MET_X + 29, MET_Y + MET_H + 22), "OUT", 13, CYAN, anchor="mm", split=0)
        bar_frames(out, "meterw", 16, MET_W + 32, MET_H, [GREEN, CYAN, YELLOW, RED], segs=30)
    elif meters:
        panel(bg, (MET_X - 4, MET_Y - 4, MET_X + 62, MET_Y + MET_H + 4), CYAN, radius=8, width=1)
        split_text(bg, (MET_X + 13, MET_Y + MET_H + 22), "IN", 13, CYAN, anchor="mm", split=0)
        split_text(bg, (MET_X + 45, MET_Y + MET_H + 22), "OUT", 13, CYAN, anchor="mm", split=0)
        bar_frames(out, "meter", 16, MET_W, MET_H, [GREEN, CYAN, YELLOW, RED], segs=30)
    if envs:
        hbar_frames(out, "env1_", 16, 140, 26, [PURPLE, cols[0]], segs=15)
        hbar_frames(out, "env2_", 16, 140, 26, [PURPLE, cols[1]], segs=15)
    xy_field(out, "xy_field.png", XY_S, cols, x_label, y_label, 0.16)
    xy_dot(out, "xy_dot.png", cols[2])
