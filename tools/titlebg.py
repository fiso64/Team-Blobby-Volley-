#!/usr/bin/env python3
"""The band behind the main menu's title: the four characters' elements, one picture each, plus smoke.

Makes data/gfx/titlebg.bmp: five pictures one under the other, each 512 x 256 and seamless from
left to right (the renderer scrolls them sideways): SMOKE (dark, laid over the beach), STORM (Blitz:
clouds and lightning, added light), MAGMA (Koloss: cracked rock with glowing seams), WIND (Springer:
storm streaks and dust, added), GOLD (Normal: shafts of warm light and sparkles, added) and LIGHTNING (Blitz's bolts,
apart from the clouds: they strike).

    python3 tools/titlebg.py
"""
import os

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W, H = 512, 256
rng = np.random.default_rng(3)


def fbm(octaves=6, base=48.0, sx=1.0, sy=1.0):
    """fractal noise, 0..1, seamless (wraps)"""
    out = np.zeros((H, W))
    amp, total = 1.0, 0.0
    sigma = base
    for _ in range(octaves):
        n = ndimage.gaussian_filter(rng.standard_normal((H, W)), (sigma * sy, sigma * sx), mode="wrap")
        out += amp * n / n.std()
        total += amp
        amp *= 0.55
        sigma /= 2
    out /= total
    return np.clip((out - out.min()) / (out.max() - out.min()), 0, 1)


def ramp(v, stops):
    v = np.clip(v, 0, 1)
    img = np.zeros(v.shape + (3,))
    for c in range(3):
        img[..., c] = np.interp(v, [s[0] for s in stops], [s[1][c] for s in stops])
    return img


def wrapped_draw(draw_fn, sigmas, col):
    """lines drawn with copies left and right (seamless), blurred into glows: an rgb image"""
    img = Image.new("L", (W * 3, H), 0)
    d = ImageDraw.Draw(img)
    draw_fn(d)
    a = np.asarray(img, np.float32) / 255
    a = a[:, :W] + a[:, W:2 * W] + a[:, 2 * W:]
    glow = np.zeros_like(a)
    for s, k in sigmas:
        glow += ndimage.gaussian_filter(a, s, mode="wrap") * k
    glow += a
    return np.clip(glow, 0, 3)[..., None] * np.array(col)[None, None, :]


def smoke():
    f = fbm(6, 40)
    g = fbm(5, 24)
    col = ramp(f * 0.7 + g * 0.3, [(0, (4, 4, 14)), (0.5, (16, 12, 36)), (1, (44, 30, 70))])
    alpha = np.clip(0.62 + 0.38 * (f - 0.5) * 2, 0, 1)
    return col, alpha


def storm():
    """the clouds (bolts() are the lightning, apart: it strikes)"""
    clouds = fbm(7, 30) ** 2.6
    edge = np.clip(ndimage.gaussian_gradient_magnitude(clouds, 1.0, mode="wrap") * 30, 0, 1)
    col = ramp(clouds, [(0, (0, 0, 0)), (0.35, (10, 22, 70)), (0.7, (50, 90, 200)), (1, (140, 180, 255))])
    col += edge[..., None] * np.array([40, 60, 120])
    return np.clip(col, 0, 255), np.ones((H, W))


def lightning():

    def bolts(d):
        for _ in range(7):
            x = rng.uniform(W, 2 * W)
            y = rng.uniform(10, H - 10)
            pts = [(x, y)]
            ang = rng.uniform(-0.6, 0.6) + (0 if rng.random() < 0.5 else np.pi)
            for _ in range(int(rng.uniform(10, 22))):
                ang += rng.uniform(-0.7, 0.7)
                x += np.cos(ang) * rng.uniform(8, 18)
                y += np.sin(ang) * rng.uniform(5, 12)
                pts.append((x, y))
                if rng.random() < 0.18:
                    bx, by, ba = x, y, ang + rng.uniform(-1.2, 1.2)
                    br = [(bx, by)]
                    for _ in range(int(rng.uniform(3, 7))):
                        ba += rng.uniform(-0.6, 0.6)
                        bx += np.cos(ba) * 9
                        by += np.sin(ba) * 7
                        br.append((bx, by))
                    d.line(br, fill=150, width=1)
            d.line(pts, fill=255, width=2)

    col = wrapped_draw(bolts, [(1.2, 1.0), (4, 0.7), (12, 0.45)], (160, 200, 255))
    return np.clip(col, 0, 255), np.ones((H, W))


def magma():
    # plates of rock (voronoi cells), seamless: the points also left and right of the picture
    n = 34
    pts = np.c_[rng.uniform(0, W, n), rng.uniform(0, H, n)]
    allp = np.vstack([pts + [dx, 0] for dx in (-W, 0, W)])
    yy, xx = np.mgrid[0:H, 0:W]
    d = np.sqrt((xx[..., None] - allp[:, 0]) ** 2 + (yy[..., None] - allp[:, 1]) ** 2)
    d.sort(axis=2)
    edge = d[..., 1] - d[..., 0]
    shade = fbm(5, 20)
    rock = ramp(shade * 0.8 + np.clip(d[..., 0] / 60, 0, 1) * 0.2, [(0, (18, 12, 10)), (0.6, (48, 34, 28)), (1, (80, 60, 48))])
    # the seams: glowing, white-hot deep in, wider where the plates part
    width = 2.2 + 3 * fbm(3, 30)
    seam = np.clip(1 - edge / width, 0, 1)
    halo = ndimage.gaussian_filter(seam, 4, mode="wrap") * 1.6
    lava = ramp(np.clip(seam * 1.2, 0, 1), [(0, (120, 20, 0)), (0.4, (240, 80, 0)), (0.75, (255, 170, 40)), (1, (255, 240, 180))])
    k = np.clip(seam + halo * 0.5, 0, 1)[..., None]
    col = rock * (1 - k) + lava * k
    col += (halo[..., None] * np.array([120, 30, 0]))
    return np.clip(col, 0, 255), np.ones((H, W))


def wind():
    """storm wind: hard, thin streaks driven sideways, with a haze of dust"""
    def streaks(d):
        for _ in range(170):
            x = rng.uniform(W, 2 * W)
            y = rng.uniform(4, H - 4)
            ln = rng.uniform(60, 260) * (1.6 if rng.random() < 0.15 else 1)
            slope = rng.uniform(-0.02, 0.02)
            v = int(rng.uniform(70, 255) if rng.random() < 0.35 else rng.uniform(30, 110))
            # tapered: a few segments, brightest towards the front
            seg = 6
            for k in range(seg):
                a, b = k / seg, (k + 1) / seg
                d.line([(x - ln * (1 - a), y - ln * (1 - a) * slope), (x - ln * (1 - b), y - ln * (1 - b) * slope)],
                       fill=int(v * (1 - 0.75 * a)), width=1 if v < 150 else 2)

    col = wrapped_draw(streaks, [(0.7, 0.8), (3, 0.25)], (190, 230, 255))
    # dust: a faint haze in sheets, smeared sideways
    dust = ndimage.gaussian_filter(rng.standard_normal((H, W)), (5, 50), mode="wrap")
    dust = np.clip((dust - dust.mean()) / dust.std() - 0.3, 0, None) * 0.35
    col += dust[..., None] * np.array([70, 100, 130])
    return np.clip(col, 0, 255), np.ones((H, W))


def gold():
    shafts = ndimage.gaussian_filter(rng.standard_normal((H, W)), (60, 2.2), mode="wrap")
    shafts = np.clip((shafts - shafts.mean()) / shafts.std() - 0.4, 0, None)
    yy = np.linspace(-1, 1, H)[:, None]
    core = np.exp(-yy * yy * 3)
    col = (shafts * core)[..., None] * np.array([150, 105, 40])
    col += core[..., None] * np.array([40, 26, 6])
    # sparkles
    sp = np.zeros((H, W))
    for _ in range(90):
        sp[rng.integers(0, H), rng.integers(0, W)] = rng.uniform(0.5, 1)
    sp = ndimage.gaussian_filter(sp, 1.0, mode="wrap") * 9 + ndimage.gaussian_filter(sp, 4, mode="wrap") * 12
    col += np.clip(sp, 0, 1.5)[..., None] * np.array([255, 220, 140])
    return np.clip(col, 0, 255), np.ones((H, W))


def main():
    layers = [smoke(), storm(), magma(), wind(), gold(), lightning()]
    atlas = np.zeros((H * len(layers), W, 4), np.uint8)
    for k, (col, alpha) in enumerate(layers):
        atlas[k * H:(k + 1) * H, :, :3] = np.clip(col, 0, 255).astype(np.uint8)
        atlas[k * H:(k + 1) * H, :, 3] = (np.clip(alpha, 0, 1) * 255).astype(np.uint8)
    out = os.path.join(ROOT, "data", "gfx", "titlebg.png")
    Image.fromarray(atlas, "RGBA").save(out)
    bmp = os.path.join(ROOT, "data", "gfx", "titlebg.bmp")
    os.system(f"magick '{out}' -define bmp:format=bmp4 '{bmp}' && rm '{out}'")
    print("titlebg.bmp", W, "x", H * len(layers))


if __name__ == "__main__":
    main()
