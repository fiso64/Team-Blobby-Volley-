#!/usr/bin/env python3
"""The main menu's title: Blobby / Volley in the original logo's letters, a burning TEAM above them.

Makes data/gfx/title3d.bmp and src/TitleGlyphs.h. The words are cut out of the original logo
(data/gfx/titel.bmp: its green letters; where the ball is, the ball goes again; the two l's of
Volley, crossed there by the 2, are drawn whole again) and smoothed as they grow. The 3, which the
original does not have, is drawn in the same hand: round strokes, slanted. TEAM (the piece the 3 was) is set
in a heavy sans, slanted like the letters, and burns like the 3 did. Per piece three pictures:
its lit front (green chrome, or fire for the 3, in a dark rim), its silhouette a little bigger (the
renderer stacks it behind the front for the depth and tints it: the coloured edge, blue on the left,
red on the right) and a soft glow.

    python3 tools/titlegen.py
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCALE = 2
RIM = 3 * SCALE      # the dark line around the front
EDGE = 4 * SCALE     # the silhouette beyond it (the coloured edge)
GLOW = 18 * SCALE    # the glow's reach
PAD = RIM + EDGE + 3 * GLOW
GLOW_DOWN = 4        # the glows are kept at a quarter of the size (they are soft anyway)

GROW = 1.18          # the original logo's size to the title's (1x)
LOGO_MID = (213, 123)  # the original logo's middle: the title's
THREE_AT = (372, 96)   # the 3's middle, where the original has its 2 (logo px)
THREE_H = 215          # its height (1x)
TEAM_AT = (-222, -147)  # TEAM's middle (1x, from the title's middle): over the top of the B of Blobby
TEAM_H = 40            # its letters' height (1x)
TEAM_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"


def smooth_up(native, factor):
    """a mask from the logo, grown by factor (to 2x) and smoothed"""
    m = ndimage.gaussian_filter(native.astype(np.float32), 0.7)
    m = ndimage.zoom(m, factor, order=3)
    m = np.clip((m - 0.42) * 2.6 + 0.5, 0, 1)
    m = ndimage.gaussian_filter(m, 0.8)
    return np.clip((m - 0.5) * 3 + 0.5, 0, 1)


def logo_words():
    """Blobby and Volley from the original logo: masks (2x, padded), middles (1x, from the title's), the ball"""
    im = np.asarray(Image.open(os.path.join(ROOT, "data", "gfx", "titel.bmp")).convert("RGB"), np.float32)
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    green = ndimage.binary_closing((g > r * 1.15) & (g > b * 1.05) & (g > 60), iterations=1)
    lab, n = ndimage.label(green)
    words = {"Blobby": np.zeros(green.shape, bool), "Volley": np.zeros(green.shape, bool)}
    for k in range(1, n + 1):
        ys, xs = np.where(lab == k)
        if len(ys) < 30:
            continue
        word = "Blobby" if ys.min() < 100 else "Volley"
        part = lab == k
        if word == "Volley" and xs.max() - xs.min() < 40 and ys.max() - ys.min() > 60:
            # an l: a straight stroke, drawn whole again (the 2 crosses it in the original)
            a, c = np.polyfit(ys, xs, 1)
            half = (len(ys) / (ys.max() - ys.min() + 1)) / 2
            yy, xx = np.mgrid[0:green.shape[0], 0:green.shape[1]]
            part = (np.abs(xx - (a * yy + c)) <= half) & (yy >= ys.min()) & (yy <= ys.max())
        words[word] |= part
    # the ball: the biggest light grey patch
    sat = im.max(axis=2) - im.min(axis=2)
    lab, n = ndimage.label((sat < 40) & (im.mean(axis=2) > 120))
    big = max(range(1, n + 1), key=lambda k: (lab == k).sum())
    ys, xs = np.where(lab == big)
    ball = ((xs.min() + xs.max()) / 2, (ys.min() + ys.max()) / 2, (ys.max() - ys.min()) / 2)
    f = GROW * SCALE
    out = []
    for name in ("Blobby", "Volley"):
        native = words[name]
        ys, xs = np.where(native)
        y0, y1, x0, x1 = ys.min() - 2, ys.max() + 3, xs.min() - 2, xs.max() + 3
        m = np.pad(smooth_up(native[y0:y1, x0:x1], f), PAD)
        mid = ((x0 + x1) / 2, (y0 + y1) / 2)
        at = ((mid[0] - LOGO_MID[0]) * GROW, (mid[1] - LOGO_MID[1]) * GROW)
        disk = None
        ballpos = None
        if name == "Volley":
            cx = (ball[0] - x0) * f + PAD
            cy = (ball[1] - y0) * f + PAD
            rad = ball[2] * f * 1.06
            yy, xx = np.mgrid[0:m.shape[0], 0:m.shape[1]]
            disk = np.clip(rad + 0.5 - np.hypot(xx - cx, yy - cy), 0, 1)
            ballpos = (cx, cy, rad)
        out.append((name, at, m, disk, ballpos))
    return out


def three_mask():
    """a 3 in the logo's hand: two round strokes with round ends, slanted like the letters"""
    H = int(THREE_H * SCALE)
    W = int(H * 0.9)
    w = int(H * 0.2)                      # the stroke
    img = Image.new("L", (W + 2 * w, H + 2 * w), 0)
    d = ImageDraw.Draw(img)
    ox, oy = w + int(W * 0.12), w
    r1 = H * 0.24                         # the top bowl, the smaller
    r2 = H * 0.285                        # the bottom one
    c1 = (ox + W * 0.38, oy + r1 + w * 0.2)
    c2 = (ox + W * 0.38, oy + H - r2 - w * 0.2)

    def arc(c, r, a0, a1):
        d.arc([c[0] - r, c[1] - r, c[0] + r, c[1] + r], a0, a1, fill=255, width=w)
        for a in (a0, a1):
            t = np.radians(a)
            px, py = c[0] + (r - w / 2) * np.cos(t), c[1] + (r - w / 2) * np.sin(t)
            d.ellipse([px - w / 2, py - w / 2, px + w / 2, py + w / 2], fill=255)

    arc(c1, r1, 195, 100)
    arc(c2, r2, 262, 155)
    m = np.asarray(img, np.float32) / 255
    # slanted: the top further right
    shear = 0.22
    h = m.shape[0]
    out = np.zeros((h, m.shape[1] + int(shear * h)), np.float32)
    for y in range(h):
        dx = int(shear * (h - y))
        out[y, dx:dx + m.shape[1]] = m[y]
    out = ndimage.gaussian_filter(out, 1.0)
    out = np.clip((out - 0.5) * 3 + 0.5, 0, 1)
    rows = np.where(out.max(axis=1) > 0.5)[0]
    cols = np.where(out.max(axis=0) > 0.5)[0]
    return np.pad(out[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1], PAD)


def team_mask():
    """TEAM in a heavy sans, rounded a little and slanted like the letters"""
    from PIL import ImageFont
    H = int(TEAM_H * SCALE)
    font = ImageFont.truetype(TEAM_FONT, int(H * 1.37))
    box = font.getbbox("TEAM")
    img = Image.new("L", (box[2] - box[0] + 4 * H, box[3] - box[1] + 2 * H), 0)
    ImageDraw.Draw(img).text((2 * H - box[0], H - box[1]), "TEAM", font=font, fill=255)
    m = np.asarray(img, np.float32) / 255
    shear = 0.22
    h = m.shape[0]
    out = np.zeros((h, m.shape[1] + int(shear * h)), np.float32)
    for y in range(h):
        dx = int(shear * (h - y))
        out[y, dx:dx + m.shape[1]] = m[y]
    out = ndimage.gaussian_filter(out, 1.2 * SCALE)
    out = np.clip((out - 0.5) * 3 + 0.5, 0, 1)
    rows = np.where(out.max(axis=1) > 0.5)[0]
    cols = np.where(out.max(axis=0) > 0.5)[0]
    return np.pad(out[rows[0]:rows[-1] + 1, cols[0]:cols[-1] + 1], PAD)


def grown(mask, r):
    d = ndimage.distance_transform_edt(mask < 0.5)
    return np.clip(r + 0.5 - d, 0, 1)


def chrome(mask):
    """polished metal: bright sky above a dark horizon, light ground below, a hot line on top"""
    h, w = mask.shape
    rows = np.where(mask.max(axis=1) > 0.5)[0]
    top, bot = rows[0], rows[-1]
    y = np.clip((np.arange(h) - top) / max(1, bot - top), 0, 1)
    # green, like the original's letters
    stops = [(0.0, (246, 255, 228)), (0.44, (150, 214, 110)), (0.5, (22, 78, 30)), (0.56, (64, 150, 54)),
             (0.85, (176, 240, 140)), (1.0, (236, 255, 220))]
    col = np.zeros((h, 3))
    for c in range(3):
        col[:, c] = np.interp(y, [s[0] for s in stops], [s[1][c] for s in stops])
    img = np.repeat(col[:, None, :], w, axis=1)
    # a bevel: lit from above along the inside of the edge
    inside = ndimage.distance_transform_edt(mask >= 0.5)
    bevel = np.clip(1 - inside / (3.0 * SCALE), 0, 1) * (mask >= 0.5)
    gy = np.gradient(ndimage.gaussian_filter(mask, 1.2 * SCALE), axis=0)
    img += (bevel * np.clip(gy * 40, -1, 1))[..., None] * 90
    return img


def fire(mask):
    """the 3: white-hot at the heart, yellow, orange, deep red at its edges and its foot"""
    inside = ndimage.distance_transform_edt(mask >= 0.5)
    heat = np.clip(inside / (22.0 * SCALE), 0, 1)
    h, w = mask.shape
    y = np.linspace(0, 1, h)[:, None]
    heat = np.clip(heat * (1.05 - 0.5 * y), 0, 1)
    stops = [(0.0, (150, 16, 0)), (0.3, (235, 70, 0)), (0.6, (255, 140, 10)), (0.85, (255, 205, 70)), (1.0, (255, 245, 190))]
    img = np.zeros((h, w, 3))
    for c in range(3):
        img[..., c] = np.interp(heat, [s[0] for s in stops], [s[1][c] for s in stops])
    return img


def piece(mask, face_fn, rim_col, disk=None):
    """its front, its silhouette (tight), its glow (quarter size, with room around). A disk (the ball's place)
    is part of the block, its front dark: the ball is drawn there"""
    face = face_fn(mask)
    shape = mask if disk is None else np.maximum(mask, disk)
    rimmed = grown(shape, RIM)
    inside = np.clip(mask, 0, 1)[..., None]
    face = face * inside + np.array(rim_col)[None, None, :] * (1 - inside)
    sil = grown(shape, RIM + EDGE)
    m = PAD - (RIM + EDGE + 4)      # the tight pictures: only the silhouette's room
    cut = (slice(m, -m), slice(m, -m))
    front = np.dstack([np.clip(face, 0, 255), rimmed * 255]).astype(np.uint8)[cut]
    side = np.dstack([np.full(mask.shape + (3,), 255), sil * 255]).astype(np.uint8)[cut]
    g = ndimage.gaussian_filter(sil, GLOW / 2.2)
    g = g / max(1e-6, g.max())
    g = np.asarray(Image.fromarray((g * 255).astype(np.uint8)).resize((g.shape[1] // GLOW_DOWN, g.shape[0] // GLOW_DOWN), Image.LANCZOS))
    glow = np.dstack([np.full(g.shape + (3,), 255, np.uint8), g])
    return front, side, glow


def main():
    pieces = []
    balls = []
    for name, at, m, disk, ballpos in logo_words():
        pieces.append((name, float(at[0]), float(at[1]), piece(m, chrome, (8, 14, 10), disk)))
        balls.append(ballpos and (ballpos, m.shape))
    m = team_mask()
    pieces.append(("TEAM", float(TEAM_AT[0]), float(TEAM_AT[1]), piece(m, fire, (40, 4, 0))))
    balls.append(None)

    # the picture: per piece its front and silhouette side by side, the glows in a row at the bottom
    W = max(2 * f.shape[1] + 4 for _, _, _, (f, s, g) in pieces)
    W = max(W, sum(g.shape[1] + 2 for _, _, _, (f, s, g) in pieces))
    H = sum(f.shape[0] + 2 for _, _, _, (f, s, g) in pieces) + max(g.shape[0] for _, _, _, (f, s, g) in pieces)
    atlas = np.zeros((H, W, 4), np.uint8)
    places = []
    oy = 0
    for name, x, y, (front, side, glow) in pieces:
        h, w = front.shape[:2]
        atlas[oy:oy + h, 0:w] = front
        atlas[oy:oy + h, w + 4:2 * w + 4] = side
        places.append([name, 0, w + 4, oy, w, h, x, y])
        oy += h + 2
    gx = 0
    for k, (name, x, y, (front, side, glow)) in enumerate(pieces):
        gh, gw = glow.shape[:2]
        atlas[oy:oy + gh, gx:gx + gw] = glow
        places[k] += [gx, oy, gw, gh]
        gx += gw + 2

    out = os.path.join(ROOT, "data", "gfx", "title3d.png")
    Image.fromarray(atlas, "RGBA").save(out)
    bmp = os.path.join(ROOT, "data", "gfx", "title3d.bmp")
    os.system(f"magick '{out}' -define bmp:format=bmp4 '{bmp}' && rm '{out}'")

    with open(os.path.join(ROOT, "src", "TitleGlyphs.h"), "w") as f:
        f.write("// made by tools/titlegen.py: the main menu's title (data/gfx/title3d.bmp)\n#pragma once\n\n")
        f.write("struct TitlePiece\n{\n\tconst char* name;\n")
        f.write("\tint frontX, sideX, y, w, h;           // its front and silhouette in the picture (TITLE_SCALE)\n")
        f.write("\tfloat x, cy;                          // its middle in the title (1x, from the title's middle)\n")
        f.write("\tint glowX, glowY, glowW, glowH;       // its glow (TITLE_SCALE / TITLE_GLOW_DOWN), the same middle\n")
        f.write("\tfloat ballX, ballY, ballR;            // the ball in place of a letter (1x, from its middle; r 0: none)\n};\n\n")
        f.write(f"const int TITLE_SCALE = {SCALE};\n")
        f.write(f"const int TITLE_GLOW_DOWN = {GLOW_DOWN};\n")
        f.write(f"const int TITLE_PIECES = {len(places)};   // BLOBBY, VOLLEY, TEAM\n")
        f.write("const TitlePiece TITLE_PIECE[TITLE_PIECES] = {\n")
        for (name, fx, sx, oy, w, h, x, y, gx, gy, gw, gh), b in zip(places, balls):
            bx = by = br = 0.0
            if b:
                (cx, cy, rad), (mh, mw) = b
                m = PAD - (RIM + EDGE + 4)        # the tight cut
                bx = (cx - m - w / 2) / SCALE
                by = (cy - m - h / 2) / SCALE
                br = rad / SCALE
            f.write(f"\t{{\"{name}\", {fx}, {sx}, {oy}, {w}, {h}, {x:.1f}f, {y:.1f}f, {gx}, {gy}, {gw}, {gh}, {bx:.1f}f, {by:.1f}f, {br:.1f}f}},\n")
        f.write("};\n")
    print("title3d.bmp", W, "x", H)


if __name__ == "__main__":
    main()
