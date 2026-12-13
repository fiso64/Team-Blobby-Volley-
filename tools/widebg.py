#!/usr/bin/env python3
"""Builds the wide versions of the two beach backgrounds for long courts.

The game shows a court of width W in a W x 0.75W view. For W > 800 it crops
the matching part out of a 1400 x 1050 picture made here (the 800 x 600
original sits at the bottom middle). Nothing is mirrored: sky, sea, sand and
crowd are built new from the original's colors and textures, the original is
blended in, and the sides get extra palms / flags / banners cut out of it.

usage: widebg.py SRC_BACKGROUNDS_DIR OUT_DIR [PREVIEW_DIR]
"""
import sys
import math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 1400, 1050
OX, OY = (W - 800) // 2, H - 600
rng = np.random.default_rng(7)


def load(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(np.float32)


def noise(h, w, cell_y, cell_x, octaves=4):
    """smooth fractal value noise in 0..1"""
    out = np.zeros((h, w), np.float32)
    amp, total = 1.0, 0.0
    for o in range(octaves):
        gy, gx = max(2, int(h / cell_y) + 2), max(2, int(w / cell_x) + 2)
        g = Image.fromarray((rng.random((gy, gx)) * 255).astype(np.uint8))
        g = np.asarray(g.resize((w, h), Image.BICUBIC)).astype(np.float32) / 255
        out += g * amp
        total += amp
        amp *= 0.5
        cell_x /= 2
        cell_y /= 2
    return out / total


def quilt(src, out_h, out_w, patch, overlap, rowlock=True):
    """fills out_h x out_w with feathered random patches of src (rows kept in place when rowlock)"""
    sh, sw, _ = src.shape
    acc = np.zeros((out_h, out_w, 3), np.float32)
    wsum = np.zeros((out_h, out_w, 1), np.float32)
    step = patch - overlap
    ramp = np.minimum(1, np.minimum(np.arange(patch) + 1, patch - np.arange(patch)) / overlap).astype(np.float32)
    for y0 in range(-overlap, out_h, step):
        for x0 in range(-overlap, out_w, step):
            ph = min(patch, sh)
            pw = min(patch, sw)
            if rowlock:
                sy = int(np.clip(y0 * (sh - ph) / max(1, out_h - ph), 0, sh - ph))
            else:
                sy = rng.integers(0, sh - ph + 1)
            sx = rng.integers(0, sw - pw + 1)
            p = src[sy:sy + ph, sx:sx + pw]
            wy = ramp[:ph] if ph == patch else np.ones(ph, np.float32)
            wx = ramp[:pw] if pw == patch else np.ones(pw, np.float32)
            wgt = (wy[:, None] * wx[None, :])[..., None]
            ys, xs = max(0, y0), max(0, x0)
            ye, xe = min(out_h, y0 + ph), min(out_w, x0 + pw)
            if ye <= ys or xe <= xs:
                continue
            acc[ys:ye, xs:xe] += p[ys - y0:ye - y0, xs - x0:xe - x0] * wgt[ys - y0:ye - y0, xs - x0:xe - x0]
            wsum[ys:ye, xs:xe] += wgt[ys - y0:ye - y0, xs - x0:xe - x0]
    return acc / np.maximum(wsum, 1e-6)


def edge_alpha(feather):
    """alpha of the original inside the wide picture: 1 in the middle, soft towards its left/right edges"""
    a = np.ones((600, 800), np.float32)
    r = np.clip(np.arange(800) / feather, 0, 1)
    r = np.minimum(r, r[::-1])
    return a * r[None, :]


def paste(dst, img, alpha, x, y):
    h, w = img.shape[:2]
    ys, xs = max(0, y), max(0, x)
    ye, xe = min(dst.shape[0], y + h), min(dst.shape[1], x + w)
    if ye <= ys or xe <= xs:
        return
    a = alpha[ys - y:ye - y, xs - x:xe - x][..., None]
    dst[ys:ye, xs:xe] = dst[ys:ye, xs:xe] * (1 - a) + img[ys - y:ye - y, xs - x:xe - x] * a


def blur(mask, r):
    m = Image.fromarray((np.clip(mask, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(r))
    return np.asarray(m).astype(np.float32) / 255


def scale(img, alpha, f):
    h, w = alpha.shape
    nw, nh = int(w * f), int(h * f)
    im = np.asarray(Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).resize((nw, nh), Image.LANCZOS)).astype(np.float32)
    al = np.asarray(Image.fromarray((alpha * 255).astype(np.uint8)).resize((nw, nh), Image.LANCZOS)).astype(np.float32) / 255
    return im, al


# ------------------------------------------------------------------ strand2: beach with palms

def palm(seed, height=230, lean=0.25, fronds=8, scale=1.0):
    """draws one palm tree (RGBA, 1x size) in the style of the original: dark ringed trunk, bright drooping fronds.
    returns image and the trunk base position inside it"""
    r = np.random.default_rng(seed)
    S = 3                                   # drawn 3x, scaled down for smooth edges
    h = height * scale
    W_, H_ = int(h * 2.2), int(h * 1.7)
    im = Image.new("RGBA", (W_ * S, H_ * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    base = np.array([W_ * 0.5 - lean * h * 0.35, H_ - 4.0]) * S
    top = base + np.array([lean * h, -h]) * S
    ctrl = (base + top) / 2 + np.array([-lean * h * 0.35 + r.uniform(-8, 8), 0]) * S
    def bez(t):
        return (1 - t) ** 2 * base + 2 * (1 - t) * t * ctrl + t * t * top
    # trunk: tapered, rings, light side on the left
    n = 60
    w0, w1 = 5.5 * scale * S, 3.0 * scale * S
    for i in range(n):
        t0, t1 = i / n, (i + 1) / n
        p0, p1 = bez(t0), bez(t1)
        w = w0 + (w1 - w0) * t0
        ring = 0.75 if (i % 3 == 0) else 1.0
        dark = np.array([62, 42, 28]) * ring
        light = np.array([128, 92, 58]) * ring
        d.polygon([tuple(p0 + [-w, 0]), tuple(p0 + [w, 0]), tuple(p1 + [w, 0]), tuple(p1 + [-w, 0])], fill=tuple(int(c) for c in dark) + (255,))
        d.polygon([tuple(p0 + [-w, 0]), tuple(p0 + [-w * 0.2, 0]), tuple(p1 + [-w * 0.2, 0]), tuple(p1 + [-w, 0])], fill=tuple(int(c) for c in light) + (255,))
    # fronds: a star of arching fronds (some up, most sideways, a few hanging), leaflets hanging from them
    thetas = np.linspace(-math.pi * 0.98, -math.pi * 0.02, fronds) + r.uniform(-0.18, 0.18, fronds)
    thetas = np.concatenate([thetas, [math.pi * 0.62 + r.uniform(-0.2, 0.2), math.pi * 0.38 + r.uniform(-0.2, 0.2)]])
    depths = r.uniform(-1, 1, len(thetas))
    for k in np.argsort(depths):
        th, depth = thetas[k], depths[k]
        L = (125 + r.uniform(-18, 20)) * scale * S * (0.8 if th > 0 else 1.0)
        dirn = np.array([math.cos(th), math.sin(th) * 0.95])
        bend = (0.3 + 0.3 * r.random() + 0.35 * abs(math.cos(th))) * (1.0 if th < 0 else 0.3)
        shade = 0.55 + 0.45 * (depth + 1) / 2
        spine = np.array([top + dirn * L * t + np.array([0, bend * L * t * t]) for t in np.linspace(0, 1, 30)])
        for i in range(2, 30):
            t = i / 29
            p = spine[i]
            dirv = spine[i] - spine[i - 1]
            dirv /= np.linalg.norm(dirv) + 1e-6
            nrm = np.array([-dirv[1], dirv[0]])
            ll = (30 * math.sin(math.pi * min(1, 0.12 + t * 0.95)) + 6) * scale * S
            for sgn in (-1, 1):
                tip = p + nrm * sgn * ll * 0.28 + dirv * ll * 0.45 + np.array([0, ll * 0.85])
                g = int((95 + 105 * r.random()) * shade)
                col = (int(4 + 40 * r.random() * shade), min(255, g), int(6 + 24 * r.random()), 255)
                d.line([tuple(p), tuple(tip)], fill=col, width=max(1, int(1.25 * scale * S)))
        d.line([tuple(x) for x in spine], fill=(int(30 * shade), int(95 * shade), int(20 * shade), 255), width=max(1, int(2.2 * scale * S)))
    im = im.resize((W_, H_), Image.LANCZOS)
    return im, (base / S)




def shoreline(o):
    """y (original coordinates) where the sand starts, per column of the original"""
    ys = []
    for x in range(800):
        col = o[:, x]
        y = 345
        for yy in range(300, 380):
            r, g, b = col[yy]
            if r > b + 40 and g > b + 30 and yy > 300:
                y = yy
                break
        ys.append(y)
    return np.array(ys)


def palm_sprite(o, x0, y0, x1, y1, shore):
    """cut a palm group out of the original: green/brown on blue sky and sea, dark trunks on sand"""
    reg = o[y0:y1, x0:x1]
    r, g, b = reg[..., 0], reg[..., 1], reg[..., 2]
    yy = np.arange(y0, y1)[:, None]
    above = yy < shore[x0:x1][None, :]
    key_sky = (b < np.maximum(r, g) + 8) & ((r + g + b) < 620)
    key_sand = (r + g + b) < 210
    m = np.where(above, key_sky, key_sand).astype(np.float32)
    # clean up single pixels, soft edge
    m = blur(m, 0.7)
    m = np.clip((m - 0.25) * 2.0, 0, 1)
    return reg.copy(), m


def strand2(o):
    shore = shoreline(o)
    horizon = 285
    out = np.zeros((H, W, 3), np.float32)

    # sky: row colors of the open sky in the middle of the picture, deeper blue further up
    clean = o[:horizon, 290:390]
    rows = np.median(clean, axis=1)
    rows = np.array([np.convolve(rows[:, c], np.ones(15) / 15, mode="same") for c in range(3)]).T
    rows[:8] = rows[8]
    rows[-8:] = rows[-9]
    top = rows[0]
    deep = np.array([12, 40, 205], np.float32)
    sky = np.zeros((OY + horizon, 3), np.float32)
    for y in range(OY + horizon):
        oy = y - OY
        if oy >= 0:
            sky[y] = rows[oy]
        else:
            t = min(1, -oy / OY)
            sky[y] = top * (1 - t) + deep * t
    out[:OY + horizon] = sky[:, None, :]

    # clouds: soft, stretched sideways like the original ones, thinner high up
    n = noise(OY + horizon, W, 70, 260, 5)
    n2 = noise(OY + horizon, W, 18, 120, 3)
    d = np.clip((n * 0.75 + n2 * 0.25 - 0.52) * 3.2, 0, 1) ** 1.4
    hgt = np.clip(np.linspace(0.25, 1.0, OY + horizon), 0, 1)[:, None]
    d *= hgt
    cloud = np.array([238, 242, 255], np.float32)
    out[:OY + horizon] = out[:OY + horizon] * (1 - d[..., None] * 0.85) + cloud * d[..., None] * 0.85

    # sea: patches of the open sea between the rock and the pole
    sea_src = o[horizon + 1:331, 262:388]
    sea = quilt(sea_src, 80, W, 48, 16)
    out[OY + horizon:OY + horizon + 80] = sea

    # sand: patches of clean sand, rows kept in place (the sand gets lighter towards the front)
    sand_src = o[352:600, 540:800]
    sand_top = OY + 300
    sand = quilt(sand_src, H - sand_top, W, 110, 36)
    # shoreline of the wide picture: the original's in the middle, gently wandering outside
    wl = shore[0] + (noise(1, OX, 1, 120, 2)[0] - 0.5) * 10
    wr = shore[-1] + (noise(1, W - OX - 800, 1, 120, 2)[0] - 0.5) * 8 - np.linspace(0, 4, W - OX - 800)
    line = np.concatenate([wl[::-1] * 0 + wl, shore.astype(np.float32), wr]) + OY
    ycoord = np.arange(sand_top, H)[:, None].astype(np.float32)
    sm = np.clip(ycoord - line[None, :] + 0.5, 0, 1)
    out[sand_top:] = out[sand_top:] * (1 - sm[..., None]) + sand * sm[..., None]

    # the original in the middle: narrow soft sides (palms planted in front hide them), the open sky at
    # its top fades into the new sky, the palm crowns that reach the top edge stay
    # blend width per row: narrow in the sky, wide on the sea, medium on the sand
    fw = np.interp(np.arange(600), [0, 284, 290, 330, 380, 600], [60, 60, 170, 170, 90, 90])
    xx = np.arange(800)[None, :].astype(np.float32)
    a = np.clip(np.minimum(xx, 799 - xx) / fw[:, None], 0, 1)
    pm = palm_sprite(o, 0, 0, 800, 600, shore)[1]
    ramp = np.clip((np.arange(600) - 10) / 110.0, 0, 1)[:, None]
    a = a * ramp
    inner = (np.minimum(xx, 799 - xx) >= 30).astype(np.float32)
    a = np.maximum(a, np.clip(pm * 1.5, 0, 1) * inner)
    # the cliff at the left edge stays solid, the new rock continues it
    cl = o[170:300, :40]
    cliff = (cl[..., 2] < cl[..., 0] + 25) & ~(cl[..., 1] > cl[..., 0] + 20)
    a[170:300, :40] = np.maximum(a[170:300, :40], blur(cliff.astype(np.float32), 0.8))
    paste(out, o, a, OX, OY)

    # the cliff on the left goes on a bit and rounds off down into the sea
    rock = o[170:300, 8:170]
    r, g, b = rock[..., 0], rock[..., 1], rock[..., 2]
    rm = ((b < r + 25) & ~(g > r + 20) & (r + g + b > 60)).astype(np.float32)
    rw = rock.shape[1]
    t = np.clip(1 - np.arange(rw) / (rw - 1.0), 0, 1)            # 0 at the seam, 1 at the far end
    bumps = (noise(1, rw, 1, 25, 3)[0] - 0.5) * 14
    prof = 16 + 100 * (t ** 1.8) + bumps * (1 - t * 0.5)          # rock top per column (rows of `rock`)
    keep = (np.arange(rock.shape[0])[:, None] > prof[None, :]).astype(np.float32)
    paste(out, rock, blur(rm * keep, 0.8), OX - rw + 4, OY + 170)

    # new palms on both sides, each one drawn here (own height, lean and fronds), with shadows on the sand
    def plant(seed, x_base, y_base, sc, lean):
        img, base_pt = palm(seed, scale=sc, lean=lean)
        arr = np.asarray(img).astype(np.float32)
        al = arr[..., 3] / 255
        x0 = int(x_base - base_pt[0])
        y0 = int(OY + y_base - base_pt[1])
        # shadow: thrown to the right and a little forward, like the original ones
        sh = np.zeros((H, W), np.float32)
        ys, xs = np.nonzero(al > 0.5)
        hgt_ = base_pt[1] - ys
        ok = hgt_ > 0
        sx = (x0 + xs[ok] + hgt_[ok] * 0.4).astype(int)
        sy = (OY + y_base + hgt_[ok] * 0.07).astype(int)
        keep = (sx >= 0) & (sx < W) & (sy >= 0) & (sy < H)
        sh[sy[keep], sx[keep]] = 1
        sh = blur(blur(sh, 1.5) * 1.6, 2.0)
        out[:] = out * (1 - (sh * 0.42)[..., None])
        paste(out, arr[..., :3], al, x0, y0)

    # (seed, trunk base x, base y in original rows, size, lean): far ones first, big ones in front of the seams
    for args in [(11, 40, 327, 0.62, 0.18), (12, 150, 330, 0.7, -0.12), (13, 1195, 323, 0.66, 0.1),
                 (14, 1330, 325, 0.72, -0.2), (15, 262, 372, 1.08, 0.22), (16, 1122, 352, 1.0, -0.16)]:
        plant(*args)
    return out


# ------------------------------------------------------------------ strand1: stadium

def strand1(o):
    out = np.zeros((H, W, 3), np.float32)
    crowd_top, crowd_bot, ban_top, ban_bot = 80, 322, 322, 380

    # sky: like the original's, deeper blue higher up, light clouds
    rows = np.median(o[:crowd_top, 230:370], axis=1)
    top = rows[0]
    deep = np.array([40, 110, 220], np.float32)
    for y in range(OY + crowd_top):
        oy = y - OY
        out[y] = rows[oy] if oy >= 0 else top * (1 - min(1, -oy / OY)) + deep * min(1, -oy / OY)
    n = noise(OY + crowd_top, W, 60, 160, 5)
    d = np.clip((n - 0.55) * 3.0, 0, 1) ** 1.5
    out[:OY + crowd_top] = out[:OY + crowd_top] * (1 - d[..., None] * 0.8) + 245 * d[..., None] * 0.8

    # crowd: random patches of the stand (keeps the rows)
    src = np.concatenate([o[crowd_top:crowd_bot, 180:370], o[crowd_top:crowd_bot, 430:660]], axis=1)
    crowd = quilt(src, crowd_bot - crowd_top, W, 64, 4)
    out[OY + crowd_top:OY + crowd_bot] = crowd
    # boards: the original five stay in the middle, new ones continue the row on both sides
    boards_new = [("BLOBBY", (250, 250, 245), (200, 30, 40)), ("BEACH CUP", (20, 60, 150), (255, 255, 255)),
                  ("VOLLEY 2", (255, 205, 0), (20, 20, 20)), ("GPL", (30, 140, 70), (255, 255, 255)),
                  ("NIGHTLY", (25, 25, 30), (255, 214, 90)), ("SAND", (230, 120, 30), (255, 255, 255))]
    font = ImageFont.load_default(size=30)
    bh = ban_bot - ban_top

    def board(i, w):
        text, bgc, fg = boards_new[i % len(boards_new)]
        im = Image.new("RGB", (w, bh), bgc)
        dd = ImageDraw.Draw(im)
        tw = dd.textlength(text, font=font)
        dd.text(((w - tw) / 2, bh / 2 - 17), text, font=font, fill=fg, stroke_width=1, stroke_fill=fg)
        dd.rectangle([0, 0, w - 1, bh - 1], outline=tuple(int(c * 0.6) for c in bgc))
        return np.asarray(im).astype(np.float32)

    x, i = OX, 0
    while x > -160:
        w = 160
        x -= w
        b_ = board(i, w); paste(out, b_, np.ones(b_.shape[:2], np.float32), x, OY + ban_top); i += 1
    x, i = OX + 800, 3
    while x < W:
        w = 160
        b_ = board(i, w); paste(out, b_, np.ones(b_.shape[:2], np.float32), x, OY + ban_top); i += 1
        x += w
    # sand: patches without the court lines
    s = o[392:600, 120:380].copy()
    lav = (s[..., 2] > s[..., 0] + 10)
    sand_src = o[430:575, 90:390]
    sand = quilt(sand_src, H - (OY + ban_bot), W, 100, 34)
    out[OY + ban_bot:] = sand

    # the original in the middle, without its court lines (the game draws lines for the court in use)
    a = edge_alpha(60)
    lines = (o[..., 2] > o[..., 0] + 8) & (np.arange(600)[:, None] > ban_bot)
    lines = blur(lines.astype(np.float32), 1.2) > 0.05
    a = a * (1 - lines)
    # the boards are continued exactly, so keep them hard; the sky fades into the new one
    a[ban_top:ban_bot, :] = 1
    a[:crowd_top + 4] *= np.clip((np.arange(crowd_top + 4) - 4) / 60.0, 0, 1)[:, None]
    paste(out, o, a, OX, OY)

    # the original's flags stay; new flags (other countries) continue the row on both sides
    flags = [(35, 62), (180, 207), (272, 304), (376, 404), (478, 508), (568, 600), (732, 760)]
    fy0, fy1 = 34, 80
    sky_ = np.median(o[fy0:fy1, 230:240], axis=1)[:, None, :]
    for x0, x1 in flags:
        reg = o[fy0:fy1, x0:x1]
        m = blur((np.abs(reg - sky_).sum(axis=2) > 60).astype(np.float32), 0.6)
        paste(out, reg, m, OX + x0, OY + fy0)

    def flag(kind, w=28, h=38):
        im = Image.new("RGB", (w, h))
        dd = ImageDraw.Draw(im)
        if kind == 0:   # black red gold
            for j, c in enumerate([(20, 20, 20), (210, 20, 30), (250, 200, 0)]): dd.rectangle([0, j * h // 3, w, (j + 1) * h // 3], fill=c)
        elif kind == 1:  # red white blue
            for j, c in enumerate([(190, 30, 45), (250, 250, 250), (30, 70, 160)]): dd.rectangle([0, j * h // 3, w, (j + 1) * h // 3], fill=c)
        elif kind == 2:  # blue with a yellow cross
            dd.rectangle([0, 0, w, h], fill=(20, 90, 170)); dd.rectangle([8, 0, 13, h], fill=(250, 205, 0)); dd.rectangle([0, 15, w, 21], fill=(250, 205, 0))
        elif kind == 3:  # white with a red disc
            dd.rectangle([0, 0, w, h], fill=(250, 250, 250)); dd.ellipse([6, 11, 22, 27], fill=(200, 20, 40))
        elif kind == 4:  # blue over yellow
            dd.rectangle([0, 0, w, h // 2], fill=(20, 90, 200)); dd.rectangle([0, h // 2, w, h], fill=(250, 210, 0))
        else:            # green white orange, upright stripes
            for j, c in enumerate([(20, 150, 70), (250, 250, 250), (250, 130, 30)]): dd.rectangle([j * w // 3, 0, (j + 1) * w // 3, h], fill=c)
        a_ = np.asarray(im).astype(np.float32)
        wave = 0.82 + 0.18 * np.sin(np.arange(w) / w * 2 * math.pi * 1.3)[None, :, None]   # cloth folds
        return a_ * wave

    k = 0
    for x in list(range(OX - 70, -30, -95)) + list(range(OX + 800 + 40, W - 20, 95)):
        f = flag(k % 6)
        k += 1
        paste(out, f, np.ones(f.shape[:2], np.float32), x, OY + fy0 + 2)
    return out


def main():
    src, dst = sys.argv[1], sys.argv[2]
    for name, fn in (("strand2", strand2), ("strand1", strand1)):
        o = load(f"{src}/{name}.bmp")
        img = Image.fromarray(np.clip(fn(o), 0, 255).astype(np.uint8))
        img.save(f"{dst}/{name}-wide.bmp")
        if len(sys.argv) > 3:
            img.save(f"{sys.argv[3]}/{name}-wide-preview.png")


if __name__ == "__main__":
    main()
