#!/usr/bin/env python3
"""Builds the wide versions of the two beach backgrounds for long courts.

The game shows a court of width W in a W x 0.75W view. For W > 800 it crops the
matching part out of a 1400 x 1050 picture made here: the 800 x 600 original
sits unchanged at its bottom middle (a standard court shows the original itself,
and a slightly longer one must not look different in the middle). Around it the
scene goes on: sky, sea, sand, stands and crowd built from the original's own
colours and textures, a short mirrored strip at its edges fading into them so
nothing breaks off, props on the sides (palms cut out of the original, the ends
of the stands, floodlights), and high above - only long courts show that much
sky - the sky turns into space.

usage: widebg.py SRC_BACKGROUNDS_DIR OUT_DIR [PREVIEW_DIR]
"""
import sys
import math
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

W, H = 1400, 1050
OX, OY = (W - 800) // 2, H - 600


def rng(seed):
    return np.random.default_rng(seed)


def load(path):
    return np.asarray(Image.open(path).convert("RGB")).astype(np.float32)


def to_img(a):
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def noise(h, w, cell_y, cell_x, octaves=4, seed=1, persistence=0.5):
    """smooth fractal value noise in 0..1"""
    r = rng(seed)
    out = np.zeros((h, w), np.float32)
    amp, total = 1.0, 0.0
    for _ in range(octaves):
        gy, gx = max(2, int(h / cell_y) + 3), max(2, int(w / cell_x) + 3)
        g = to_img(r.random((gy, gx)) * 255)
        g = np.asarray(g.resize((w + int(cell_x * 2), h + int(cell_y * 2)), Image.BICUBIC)).astype(np.float32) / 255
        ox, oy = int(r.integers(0, max(1, int(cell_x)))), int(r.integers(0, max(1, int(cell_y))))
        out += g[oy:oy + h, ox:ox + w] * amp
        total += amp
        amp *= persistence
        cell_x /= 2
        cell_y /= 2
    return out / total


def blur(a, radius):
    """gaussian blur of a float array (2-D or 3-D)"""
    if a.ndim == 2:
        m = to_img(np.clip(a, 0, 1) * 255).filter(ImageFilter.GaussianBlur(radius))
        return np.asarray(m).astype(np.float32) / 255
    return np.asarray(to_img(a).filter(ImageFilter.GaussianBlur(radius))).astype(np.float32)


def quilt(src, out_h, out_w, patch, overlap, seed, rowlock=True):
    """fills out_h x out_w with feathered random patches of src (rows kept in place when rowlock)"""
    r = rng(seed)
    sh, sw, _ = src.shape
    acc = np.zeros((out_h, out_w, 3), np.float32)
    wsum = np.zeros((out_h, out_w, 1), np.float32)
    step = patch - overlap
    ph, pw = min(patch, sh), min(patch, sw)
    ry = np.minimum(1, np.minimum(np.arange(ph) + 1, ph - np.arange(ph)) / overlap).astype(np.float32)
    rx = np.minimum(1, np.minimum(np.arange(pw) + 1, pw - np.arange(pw)) / overlap).astype(np.float32)
    if ph < patch:
        ry[:] = 1
    wgt = (ry[:, None] * rx[None, :])[..., None]
    for y0 in range(-overlap, out_h, step):
        for x0 in range(-overlap, out_w, step):
            if rowlock:
                sy = int(np.clip(y0 * (sh - ph) / max(1, out_h - ph), 0, sh - ph))
            else:
                sy = int(r.integers(0, sh - ph + 1))
            sx = int(r.integers(0, sw - pw + 1))
            p = src[sy:sy + ph, sx:sx + pw]
            ys, xs = max(0, y0), max(0, x0)
            ye, xe = min(out_h, y0 + ph), min(out_w, x0 + pw)
            if ye <= ys or xe <= xs:
                continue
            acc[ys:ye, xs:xe] += p[ys - y0:ye - y0, xs - x0:xe - x0] * wgt[ys - y0:ye - y0, xs - x0:xe - x0]
            wsum[ys:ye, xs:xe] += wgt[ys - y0:ye - y0, xs - x0:xe - x0]
    return acc / np.maximum(wsum, 1e-6)


def paste(dst, img, alpha, x, y):
    """alpha-composite img (h x w x 3, alpha h x w) onto dst at x, y (clipped)"""
    h, w = alpha.shape
    ys, xs = max(0, y), max(0, x)
    ye, xe = min(dst.shape[0], y + h), min(dst.shape[1], x + w)
    if ye <= ys or xe <= xs:
        return
    a = alpha[ys - y:ye - y, xs - x:xe - x][..., None]
    dst[ys:ye, xs:xe] = dst[ys:ye, xs:xe] * (1 - a) + img[ys - y:ye - y, xs - x:xe - x] * a


def resize(img, alpha, f, flip=False):
    h, w = alpha.shape
    nw, nh = max(1, int(round(w * f))), max(1, int(round(h * f)))
    im = to_img(img)
    al = to_img(alpha * 255)
    if flip:
        im, al = im.transpose(Image.FLIP_LEFT_RIGHT), al.transpose(Image.FLIP_LEFT_RIGHT)
    im = im.resize((nw, nh), Image.LANCZOS)
    if f > 1.05:
        # enlarged: as crisp as the original's own palms
        im = im.filter(ImageFilter.UnsharpMask(radius=1.1, percent=110, threshold=1))
    im = np.asarray(im).astype(np.float32)
    al = np.asarray(al.resize((nw, nh), Image.LANCZOS)).astype(np.float32) / 255
    return im, np.clip(al, 0, 1)


def is_object(px):
    """palm (green), trunk / shadow (dark) or rock (grey-brown, not blue): not plain sky, sea or sand"""
    r, g, b = px[..., 0], px[..., 1], px[..., 2]
    green = (g > b + 10) & (g > r)
    sandy = (g > b + 22) & (r > b + 20)                   # sand, also in shadow: keeps its yellow hue
    dark = ((r + g + b) < 200) & ~sandy                   # trunks
    rock = (b < r + 25) & (b < 170) & ~(r > b + 40)       # not blue, and not sand (sand: r well above b)
    return (green | dark | rock) & ~(sandy & ~green)


def seam_blend(out, o, wide=90, narrow=5, is_obj=None, skip_rows=None, narrow_rows=None, narrow_width=5, wide_rows=None,
               top_clean=0):
    """the generated surroundings meet the original without a break: just outside each edge they fade
    from its mirrored edge strip into what was built there. The strip is wide where the edge is plain
    sky, sea or sand, and narrow where an object (palm, trunk, rock) crosses it, so objects are not
    mirrored. is_obj: the object test (default: palms, trunks, rocks); skip_rows: rows of the original
    (from, to) left out of the side strips, where the new picture already meets it exactly"""
    if is_obj is None:
        is_obj = is_object
    def widths(strip):
        obj = is_obj(strip).any(axis=1).astype(np.float32)             # per row (or column) of the edge
        # an object nearby also counts, then soften the change between narrow and wide
        k = 9
        obj = np.array([obj[max(0, i - k):i + k + 1].max() for i in range(len(obj))])
        w = narrow + (wide - narrow) * (1 - obj)
        return np.convolve(np.pad(w, 12, mode="edge"), np.ones(25) / 25, mode="same")[12:-12]
    # first the colours: along the left and right border of the original, the difference between its
    # background colour there (objects left out) and the new picture's; it spreads out smoothly (corners
    # included) and fades with the distance. No shapes are copied by this. (The top needs none: the sky
    # above starts with the original's top colour)
    D = np.zeros((H, W, 3), np.float32)
    M = np.zeros((H, W), np.float32)
    for side in ("left", "right"):
        # 24 px: wide enough to reach past a trunk standing at the edge
        o_strip = o[:, :24] if side == "left" else o[:, -24:][:, ::-1]
        new_strip = out[OY:, OX - 24:OX][:, ::-1] if side == "left" else out[OY:, OX + 800:OX + 824]
        bg = ~is_obj(o_strip)
        cnt = bg.sum(axis=1)
        mean_o = (o_strip * bg[..., None]).sum(axis=1) / np.maximum(cnt, 1)[:, None]
        diff = mean_o - new_strip.mean(axis=1)
        ok = (cnt > 2).astype(np.float32)
        if skip_rows:
            ok[skip_rows[0]:skip_rows[1]] = 0
        x = OX - 1 if side == "left" else OX + 800
        D[OY:, x] = diff * ok[:, None]
        M[OY:, x] = ok
    from scipy.ndimage import gaussian_filter
    def gblur(a, sigma):
        return gaussian_filter(a, sigma=(sigma, sigma) + ((0,) if a.ndim == 3 else ()))
    sig = 30
    mb = gblur(M, sig)
    field = gblur(D, sig) / np.maximum(mb, 1e-6)[..., None]
    conf = np.clip(mb / max(1e-6, mb.max() * 0.25), 0, 1)        # fades out smoothly where no samples are
    yy, xx = np.mgrid[0:H, 0:W]
    dist = np.hypot(np.maximum(np.maximum(OX - xx, xx - (OX + 799)), 0), np.maximum(OY - yy, 0))
    decay = np.exp(-dist / (wide * 0.6)) * conf
    out[:] = out + np.where((dist > 0)[..., None], field * decay[..., None], 0)

    # the test looks as deep into the original as the mirrored strip still shows clearly (an object further in
    # would come out at only a few percent)
    depth = 36
    wl = widths(o[:, :depth])
    wr = widths(o[:, -depth:][:, ::-1])
    if wide_rows:
        # rows where mirroring is always fine (sand: shadows mirror well), whatever the object test says;
        # (from, to) for both sides, or ((from, to) left, (from, to) right)
        both = wide_rows if isinstance(wide_rows[0], tuple) else (wide_rows, wide_rows)
        def ramp(r):
            return np.clip((np.arange(600) - r[0]) / 6.0, 0, 1) * (np.arange(600) < r[1])
        wl = wl * (1 - ramp(both[0])) + wide * ramp(both[0])
        wr = wr * (1 - ramp(both[1])) + wide * ramp(both[1])
    if narrow_rows:
        wl[narrow_rows[0]:narrow_rows[1]] = narrow_width
        wr[narrow_rows[0]:narrow_rows[1]] = narrow_width
    if skip_rows:
        wl[skip_rows[0]:skip_rows[1]] = 0.01
        wr[skip_rows[0]:skip_rows[1]] = 0.01
    # the top: the sky above the original has its top colour already, so a short strip is enough
    # (a long one would mirror its clouds upwards into columns)
    wt = np.minimum(widths(np.transpose(o[:wide // 2], (1, 0, 2))), 28)
    def k_of(d, w):
        t = np.clip((d + 0.5) / w, 0, 1)
        return (1 - t) ** 2
    for d in range(wide):
        x = OX - 1 - d
        kl = k_of(d, wl)[:, None]
        out[OY:, x] = out[OY:, x] * (1 - kl) + o[:, min(d, 799)] * kl
        x = OX + 800 + d
        kr = k_of(d, wr)[:, None]
        out[OY:, x] = out[OY:, x] * (1 - kr) + o[:, max(0, 799 - d)] * kr
    # the top, also over the corners: mirrored from the rows just blended (original in the middle,
    # its continuation at the sides), with the edge widths carried on at the corners
    out[OY:, OX:OX + 800] = o
    x0, x1 = OX - wide, OX + 800 + wide
    src = out[OY:OY + wide, x0:x1].copy()
    if top_clean:
        # fronds and other objects taken out of the strip first, the sky behind them filled in along each row:
        # then only sky is mirrored, and the strip can be as wide everywhere as over plain sky
        # (generously: the fronds' soft edges, green mixed into the sky, must go too)
        g_ = (src[..., 1] > src[..., 2] - 40) & (src[..., 1] > src[..., 0] + 15)
        obj = blur((is_obj(src) | g_).astype(np.float32), 2.5) > 0.02
        xs_ = np.arange(src.shape[1])
        for y in range(src.shape[0]):
            ok = ~obj[y]
            if ok.sum() > 10 and (~ok).any():
                for c in range(3):
                    src[y, ~ok, c] = np.interp(xs_[~ok], xs_[ok], src[y, ok, c])
        wt_full = np.full(x1 - x0, float(top_clean))
    else:
        wt_full = np.concatenate([np.full(wide, wt[0]), wt, np.full(wide, wt[-1])])
    for d in range(wide):
        y = OY - 1 - d
        kt = k_of(d, wt_full)[:, None]
        out[y, x0:x1] = out[y, x0:x1] * (1 - kt) + src[d] * kt


# ------------------------------------------------------------------ sky and space

def sky_into_space(top_color, horizon_y, seed, keys=None):
    """the sky above the original: from its top colour it darkens steadily all the way up into the black of
    space, red and green fading faster than blue (so it stays blue longest), without colour steps. Stars
    come out only where it is nearly black. Returns (H x W x 3, darkness 0..1 per row). (keys: unused,
    kept for callers)"""
    out = np.zeros((H, W, 3), np.float32)
    dark = np.zeros(H, np.float32)
    top = np.array(top_color, np.float32)
    for y in range(OY):
        t = (OY - y) / OY                                  # 0 at the original's top, 1 at the very top
        # brightness falls off like thinning air: slowly at first (a medium court still has a day sky),
        # night only near the top that the longest courts show
        L = math.exp(-3.2 * t ** 2.1)
        out[y] = top * np.array([L ** 1.7, L ** 1.35, L])
        dark[y] = np.clip((t - 0.72) / 0.26, 0, 1) ** 1.5
    # stars: many faint, few bright, a hint of colour; brighter ones with a small glow
    r = rng(seed)
    stars = np.zeros((H, W, 3), np.float32)
    n = 2200
    xs = r.integers(0, W, n)
    ys = (r.random(n) ** 1.8 * OY * 0.8).astype(int)      # more of them higher up
    mag = r.random(n) ** 3.5
    for x, y, m in zip(xs, ys, mag):
        a = dark[y] * (0.25 + 0.75 * m)
        if a < 0.03:
            continue
        tint = r.choice([np.array([1.0, 1.0, 1.0]), np.array([0.85, 0.9, 1.0]), np.array([1.0, 0.92, 0.8])])
        stars[y, x] += 255 * a * tint
    glow = blur(stars, 1.2) * 1.6
    stars = np.maximum(stars, glow)
    return out + stars, dark


def draw_palm(seed, height=165, lean=0.12, scale=1.0, fronds=13):
    """a whole palm in the style of the original's: a dark ringed trunk lit from the left, a crown of arching,
    drooping fronds, dense with thin leaflets that hang steeply down from both sides; mostly dark greens,
    the lit edges bright. Drawn 4x and scaled down. Returns (img, alpha, base) with base the trunk's foot"""
    r = rng(seed)
    S = 4
    h = height * scale
    span = 138 * scale
    Wc, Hc = int(span * 2.7 + h * abs(lean) + 40), int(h + span * 1.3 + 30)
    im = Image.new("RGBA", (Wc * S, Hc * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    base = np.array([Wc / 2 - lean * h * 0.5, Hc - 4.0])
    top = base + np.array([lean * h, -h])
    ctrl = (base + top) / 2 + np.array([-lean * h * 0.4 + r.uniform(-6, 6) * scale, 0])
    def bez(t):
        return (1 - t) ** 2 * base + 2 * (1 - t) * t * ctrl + t * t * top
    # trunk: dark, a lit strip on the left, faint rings
    n = int(h / 2.0)
    w0, w1 = 4.2 * scale, 2.4 * scale
    for k in range(n):
        t0, t1 = k / n, (k + 1) / n
        p0, p1 = bez(t0), bez(t1)
        tang = (p1 - p0) / (np.linalg.norm(p1 - p0) + 1e-6)
        nr = np.array([-tang[1], tang[0]])
        w = w0 + (w1 - w0) * t0
        ring = 0.78 if k % 3 == 0 else 1.0
        dark = np.array([40, 31, 25]) * ring * r.uniform(0.9, 1.1)
        lit = np.array([88, 70, 50]) * ring
        q = lambda p, o: tuple((p + nr * o) * S)
        d.polygon([q(p0, -w), q(p0, w), q(p1, w), q(p1, -w)], fill=tuple(int(c) for c in dark) + (255,))
        d.polygon([q(p0, -w), q(p0, -w * 0.3), q(p1, -w * 0.3), q(p1, -w)], fill=tuple(int(c) for c in lit) + (255,))
    # fronds: mostly sideways and drooping, a few up, irregular
    k_side = fronds - 3
    # fewer straight up: the angles bunch towards the sides
    u_ = np.linspace(-1, 1, k_side)
    ang = -math.pi / 2 + np.sign(u_) * np.abs(u_) ** 0.7 * math.pi * 0.47 + r.uniform(-0.14, 0.14, k_side)
    ang = np.concatenate([ang, [math.pi * 0.12 + r.uniform(0, 0.3), math.pi * 0.88 - r.uniform(0, 0.3), r.uniform(0.2, 0.9) * (1 if r.random() < 0.5 else -1)]])
    depth = r.uniform(-1, 1, len(ang))
    for k in np.argsort(depth):
        th, dep = ang[k], depth[k]
        up = max(0.0, -math.sin(th))                        # 1 for a frond pointing up
        L = span * r.uniform(0.6, 1.1) * (0.75 if th > 0 else 1.0) * (0.75 if up > 0.85 else 1.0)
        dirv = np.array([math.cos(th), math.sin(th)])
        droop = (0.62 - 0.4 * up) * r.uniform(0.7, 1.5)
        npts = 50
        pts = [top + dirv * L * t + np.array([0, droop * L * t * t]) for t in np.linspace(0, 1, npts)]
        shade = 0.5 + 0.5 * (dep + 1) / 2
        for i in range(3, npts):
            t = i / (npts - 1)
            p = pts[i]
            tg = pts[i] - pts[i - 1]
            tg /= np.linalg.norm(tg) + 1e-6
            nr = np.array([-tg[1], tg[0]])
            ll = (16 * math.sin(math.pi * min(1.0, 0.12 + t)) ** 0.6 * (1 - 0.3 * t) + 2) * scale * r.uniform(0.75, 1.15)
            for side in (-1, 1):
                # leaflets stand out from the midrib in a V, forward and drooping at their ends: a feather
                tip = p + nr * side * ll * 0.72 + tg * ll * 0.38 + np.array([0, ll * 0.42])
                mid = p + nr * side * ll * 0.42 + tg * ll * 0.24 + np.array([0, ll * 0.1])
                lit_edge = side * nr[1] < 0                      # the leaflet on the frond's upper side
                g = r.uniform(0.8, 1.1) * (182 if lit_edge else 90) * shade
                col = (5, int(min(215, g)), int(4 + 6 * r.random()), 255)
                d.line([tuple(p * S), tuple(mid * S), tuple(tip * S)], fill=col, width=max(1, int(1.3 * scale * S)), joint="curve")
            if r.random() < 0.35:
                # a bright glint along the lit top
                d.line([tuple(p * S), tuple((p + np.array([0, -1.0 * scale])) * S)], fill=(10, int(200 * shade), 10, 255), width=max(1, int(1.0 * scale * S)))
        d.line([tuple(q_ * S) for q_ in pts], fill=(6, int(58 * shade), 6, 255), width=max(1, int(1.2 * scale * S)))
    cr = 6 * scale * S
    d.ellipse([top[0] * S - cr, top[1] * S - cr * 0.8, top[0] * S + cr, top[1] * S + cr * 0.8], fill=(5, 44, 6, 255))
    im = im.resize((Wc, Hc), Image.LANCZOS)
    arr = np.asarray(im).astype(np.float32)
    return arr[..., :3], arr[..., 3] / 255, (base[0], base[1])




def palm_shadow(out, alpha, x, y, base_y, length=0.45, strength=0.42):
    """the shadow of a pasted sprite on the sand: thrown to the right and a little forward, like the
    original's (the sun is up on the left)"""
    hgt, wid = alpha.shape
    ys, xs = np.nonzero(alpha > 0.4)
    up = base_y - ys
    ok = up > 0
    sx = (x + xs[ok] + up[ok] * length).astype(int)
    sy = (y + base_y + up[ok] * 0.08).astype(int)
    keep = (sx >= 0) & (sx < W) & (sy >= 0) & (sy < H)
    sh = np.zeros((H, W), np.float32)
    sh[sy[keep], sx[keep]] = 1
    sh = blur(np.clip(blur(sh, 1.2) * 2.2, 0, 1), 1.8)
    out[:] = out * (1 - (sh * strength)[..., None])


def sailboat(out, x, y, s, seed):
    """a small sailboat far out on the sea (hull at y)"""
    S = 4
    w, h = int(40 * s), int(46 * s)
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    mx = w * 0.45 * S
    # sails: a big white one and a smaller one, lit from the left
    d.polygon([(mx, 2 * S), (mx, (h - 9 * s) * S), (mx + 15 * s * S, (h - 9 * s) * S)], fill=(246, 246, 240, 255))
    d.polygon([(mx - 1.5 * S, 8 * s * S), (mx - 1.5 * S, (h - 10 * s) * S), (mx - 11 * s * S, (h - 10 * s) * S)], fill=(214, 218, 230, 255))
    d.line([(mx, 1 * S), (mx, (h - 7 * s) * S)], fill=(70, 60, 50, 255), width=max(1, int(0.9 * S)))
    # hull
    d.polygon([(mx - 14 * s * S, (h - 8 * s) * S), (mx + 17 * s * S, (h - 8 * s) * S),
               (mx + 12 * s * S, (h - 3 * s) * S), (mx - 10 * s * S, (h - 3 * s) * S)], fill=(150, 52, 40, 255))
    im = im.resize((w, h), Image.LANCZOS)
    arr = np.asarray(im).astype(np.float32)
    al = arr[..., 3] / 255
    # haze: far away, a little of the sea's blue mixed in
    rgb = arr[..., :3] * 0.82 + np.array([95, 115, 235]) * 0.18
    paste(out, rgb, al, int(x - w * 0.45), int(y - h + 3 * s))
    # reflection, short and broken
    ref = np.flipud(rgb)[: int(h * 0.35)]
    ra = np.flipud(al)[: int(h * 0.35)] * 0.22
    ra *= (np.arange(ra.shape[0])[:, None] % 2 == 0)
    paste(out, ref, ra, int(x - w * 0.45), int(y + 2 * s))


def gulls(out, spots, seed):
    """a few gulls: small dark wing strokes"""
    r = rng(seed)
    S = 4
    for (x, y, s) in spots:
        w, h = int(18 * s) + 4, int(8 * s) + 4
        im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        cx, cy = w / 2 * S, h * 0.6 * S
        lift = r.uniform(0.3, 1.0)
        for sgn in (-1, 1):
            pts = [(cx, cy), (cx + sgn * 4 * s * S, cy - 3 * s * lift * S), (cx + sgn * 8 * s * S, cy - 1 * s * S)]
            d.line(pts, fill=(40, 46, 70, 230), width=max(2, int(1.3 * s * S)), joint="curve")
        im = im.resize((w, h), Image.LANCZOS)
        arr = np.asarray(im).astype(np.float32)
        paste(out, arr[..., :3], arr[..., 3] / 255, int(x - w / 2), int(y - h / 2))


def strand2(o):
    horizon = 285                     # sea starts (original rows)
    out, dark = sky_into_space(np.array([23, 65, 227], np.float32), OY + horizon, 21)

    # sky beside and above the original, down to the horizon: the original's row colours (clouds averaged
    # out), getting lighter towards the horizon like there, then clouds
    clean = o[:horizon, 250:480]
    rows = np.median(clean, axis=1)
    rows = np.array([np.convolve(np.pad(rows[:, c], 20, mode="edge"), np.ones(41) / 41, mode="same")[20:-20] for c in range(3)]).T
    for y in range(OY, OY + horizon):
        out[y] = rows[y - OY]
    # beside the original down to the horizon: patches of its own sky between the palms (the same clouds,
    # lighter towards the horizon like there)
    side = quilt(o[0:horizon, 300:478], horizon, W, 72, 26, 9)
    # above it: patches of the top of its sky, their clouds thinning out as the blue deepens into space
    # (they reach a little below the original's top, where the two cross-fade)
    XF = 80
    above = quilt(o[0:110, 300:478], OY + XF, W, 96, 34, 10, rowlock=False)
    yy = np.arange(OY + XF).astype(np.float32)
    keep = np.clip((yy - (OY - 200)) / 200, 0, 1) ** 1.6           # 1 by the original's top, 0 high up
    plain = np.array([23, 65, 227], np.float32)
    base = np.concatenate([out[:OY], np.repeat(plain[None, None, :], XF, axis=0) * np.ones((1, W, 1))], axis=0)
    # large gaps and thicker parts, so the clouds do not lie in an even band
    gaps = np.clip((noise(OY + XF, W, 90, 260, 3, 12) - 0.38) * 2.6, 0.1, 1.0)
    sky_above = base + (above - plain) * (keep[:, None] * gaps)[..., None]
    out[:OY] = sky_above[:OY]
    t = ((np.arange(XF) + 0.5) / XF)[:, None, None]
    t = t * t * (3 - 2 * t)
    out[OY:OY + XF] = sky_above[OY:] * (1 - t) + side[:XF] * t
    out[OY + XF:OY + horizon] = side[XF:]
    # sea: patches of the open sea between the rock and the pole, a faint horizon haze
    # (down to row 350: on the left the shore lies lower than the sea patches reach)
    sea_src = o[horizon + 1:331, 262:388]
    sea = quilt(sea_src, 350 - horizon - 1, W, 46, 6, 3)      # small overlaps: its ripples stay sharp
    out[OY + horizon + 1:OY + 350] = sea
    out[OY + horizon] = o[horizon, 330:420].mean(axis=0)

    # sand: patches of clean sand, rows kept in place (the sand gets lighter towards the front)
    sand_src = o[362:600, 520:800]       # below the palms' shadows
    sand_top = OY + 296
    sand = quilt(sand_src, H - sand_top, W, 110, 40, 4)
    # shoreline: the original's edge heights, wandering gently further out
    nl = (noise(1, OX, 1, 140, 3, 31)[0] - 0.5) * 12
    nr = (noise(1, W - OX - 800, 1, 140, 3, 32)[0] - 0.5) * 10
    # left: from the original's edge (sand from row 336) the shore curves up until the sand reaches the
    # foot of the cliff, which belongs to the same land: the sea ends there
    xl = np.arange(OX).astype(np.float32)
    u = np.clip((xl - 60) / (OX - 60), 0, 1)
    u = u * u * (3 - 2 * u)                          # leaves the seam level, no kink in the shore
    left_line = 301 + (343 - 301) * u + nl * 0.35 * u * (1 - u) * 4
    right_line = 326 + nr * np.linspace(0, 1, W - OX - 800) - np.linspace(0, 5, W - OX - 800)
    line = np.concatenate([left_line, np.full(800, 400.0), right_line]) + OY
    ycoord = np.arange(sand_top, H)[:, None].astype(np.float32)
    sm = np.clip((ycoord - line[None, :]) / 2.0 + 0.5, 0, 1)
    # wet sand at the water line: a little darker
    wet = np.exp(-np.clip(ycoord - line[None, :], 0, None) / 5.0) * sm
    sandc = sand * (1 - wet[..., None] * 0.18)
    out[sand_top:] = out[sand_top:] * (1 - sm[..., None]) + sandc * sm[..., None]

    # the seams, the original itself, unchanged; then the props, drawn over them (a prop may cover the
    # original's outer edge: that is where its own palms and trunk are cut off by the picture's border)
    # the sand: on the left below the leaning trunk, on the right from the shore (palm shadows run off there)
    seam_blend(out, o, wide_rows=((348, 600), (328, 600)), top_clean=40)
    out[OY:, OX:OX + 800] = o

    # far out on the horizon on the right: a hazy island (behind everything on the beach)
    ix0, iw = 1250, 230
    xs_ = np.arange(iw).astype(np.float32)
    hump = np.sin(np.clip(xs_ / iw, 0, 1) * math.pi) ** 0.8 * 26 + (noise(1, iw, 1, 18, 3, 51)[0] - 0.5) * 6
    hump = np.maximum(hump - 2, 0)
    ih = 30
    ry_ = np.arange(ih)[:, None].astype(np.float32)
    ia = np.clip(hump[None, :] - (ih - 1 - ry_) + 0.5, 0, 1)
    ishade = 0.85 + 0.25 * (1 - xs_ / iw)[None, :] - 0.15 * (ry_ / ih)
    icol = np.array([92, 112, 196], np.float32)[None, None, :] * ishade[..., None]
    paste(out, icol, ia * 0.9, ix0, OY + horizon - ih + 1)

    # the cliff on the left goes on as the end of the bay, at its height, a little higher further out;
    # the sand reaches its foot
    # drawn in the original's style (no part of its cliff is free of fronds and sky to copy): a dark
    # face, its lit top edge, lighter streaks running down from that edge
    rh = 215                                   # rows 95..310 of the original (it rises higher further out)
    xr = np.arange(OX).astype(np.float32)
    bumps = (noise(1, OX, 1, 40, 4, 41)[0] - 0.5) * 22 + (noise(1, OX, 1, 9, 2, 42)[0] - 0.5) * 5
    far = np.clip(1 - xr / OX, 0, 1)
    # its top (rows of the strip, 0 = row 95): at the original's height by the seam, rising into a
    # rounded headland further out
    top = 92 - 70 * np.sin(far * math.pi * 0.55) ** 1.4 + bumps * (0.4 + 0.6 * far)
    # its foot: in the water by the seam (as in the original, row 304), on the sand where the shore has
    # risen to it further out
    foot = np.minimum(left_line, 303.0) - 95
    rows = np.arange(rh)[:, None].astype(np.float32)
    ralpha = np.clip(rows - top[None, :] + 0.5, 0, 1) * np.clip(foot[None, :] - rows + 0.5, 0, 1)
    # where the cliff stands in the sea (near the seam) its foot is the water, not sand
    ralpha *= np.clip((rows - top[None, :]) / 3, 0, 1)
    face = np.array([44, 41, 43], np.float32)
    lit = np.array([152, 136, 120], np.float32)
    streak_c = np.array([126, 120, 120], np.float32)
    depth_r = (rows - top[None, :])
    grain = noise(rh, OX, 3, 3, 2, 47)[..., None]
    mott = noise(rh, OX, 14, 9, 3, 48)[..., None]
    rock_img = face * (0.82 + 0.3 * mott + 0.12 * grain)
    # streaks: per column a length (some long, most short), fading downwards
    sl = noise(1, OX, 1, 2.5, 2, 49)[0]
    length = 4 + 60 * np.clip((sl - 0.45) * 2.2, 0, 1) ** 1.5
    sk = np.clip(1 - depth_r / np.maximum(length[None, :], 1), 0, 1) ** 1.2 * (depth_r > 0)
    sk = sk * (0.35 + 0.65 * noise(rh, OX, 30, 1.6, 2, 50))
    rock_img = rock_img * (1 - sk[..., None]) + streak_c * sk[..., None]
    # the lit top edge, a few px
    edge = np.clip(1 - depth_r / (3 + 3 * mott[..., 0]), 0, 1) * (depth_r > -0.5)
    rock_img = rock_img * (1 - edge[..., None]) + lit * edge[..., None]
    # darker towards its foot
    foot_dark = np.clip((rows - (foot[None, :] - 16)) / 16, 0, 1)[..., None]
    rock_img = rock_img * (1 - foot_dark * 0.3)
    # by the seam it becomes the original's plain face (its edge there is that even grey)
    near = np.clip((xr - (OX - 70)) / 70, 0, 1)[None, :, None] ** 1.5
    rock_img = rock_img * (1 - near) + face * near
    clean_rock = rock_img[100:180, 20:120].copy()             # for the boulders
    ralpha = blur(ralpha, 0.7)
    paste(out, rock_img, ralpha, 0, OY + 95)
    # green growth on top of the headland: low bushes
    gn = noise(rh, OX, 6, 14, 3, 45)
    depth = rows - top[None, :]
    bush = np.clip((gn - 0.42) * 4, 0, 1) * np.clip(1 - depth / (10 + 14 * gn), 0, 1) * (depth > -6)
    above_top = np.clip((top[None, :] - rows) / 6, 0, 1) * np.clip((gn - 0.55) * 5, 0, 1) * (depth > -7)
    bmask = blur(np.clip(bush + above_top * 0.9, 0, 1), 0.6) * np.clip((OX - 30 - xr) / 60, 0, 1)[None, :]
    gcol = np.stack([18 + 30 * gn, 70 + 80 * gn, 16 + 20 * gn], axis=-1)
    paste(out, gcol, bmask, 0, OY + 95)
    # boulders at its foot, where it stands on the sand: the rock's own texture, lit from the upper
    # left, a soft shadow on the sand to the right
    r_ = rng(46)
    for _ in range(8):
        bx = int(r_.uniform(12, 150))
        by = int(OY + left_line[bx] + r_.uniform(0, 4))
        bw, bh = int(r_.uniform(6, 15)), int(r_.uniform(4, 9))
        yy2, xx2 = np.mgrid[0:bh * 2, 0:bw * 2]
        e = ((xx2 - bw) / bw) ** 2 + ((yy2 - bh) / bh) ** 2
        al = blur(((e < 1) & (yy2 < bh * 1.3)).astype(np.float32), 0.6)
        light = np.clip(1.15 - (xx2 / (2 * bw)) * 0.5 - (yy2 / (2 * bh)) * 0.45, 0.45, 1.15)[..., None]
        ty, tx = int(r_.integers(0, clean_rock.shape[0] - bh * 2)), int(r_.integers(0, clean_rock.shape[1] - bw * 2))
        img = clean_rock[ty:ty + bh * 2, tx:tx + bw * 2] * light
        sh = np.exp(-(((xx2 - bw * 1.4) / (bw * 1.1)) ** 2 + ((yy2 - bh * 1.3) / (bh * 0.3)) ** 2))
        paste(out, np.zeros_like(img), sh * 0.35, bx - bw + 3, by - int(bh * 1.3))
        paste(out, img, al, bx - bw, by - int(bh * 1.3))


    def plant(seed, x, y, f, lean, shadow=0.42, fronds=13, height=170):
        """a whole palm drawn in the original's style (draw_palm), its trunk's foot at (x, y), f its size"""
        im, a, (bx, by) = draw_palm(seed, height=height, lean=lean, scale=f, fronds=fronds)
        px, py = int(round(x - bx)), int(round(y - by))
        if shadow:
            palm_shadow(out, a, px, py, by, strength=shadow)
        if f < 0.7:    # further away: a little haze
            hz = 0.2 * (0.7 - f) / 0.7 * 2
            im = im * (1 - hz) + np.array([110, 130, 230]) * hz
        paste(out, im, a, px, py)

    # far ones first (small, near the water line): a few at the foot of the cliff, two on the right
    plant(11, 38, OY + 318, 0.55, 0.1)
    plant(12, 82, OY + 320, 0.62, -0.06)
    plant(13, 124, OY + 323, 0.5, 0.14)
    plant(14, 1372, OY + 333, 0.6, -0.12)
    plant(15, 1292, OY + 340, 0.78, 0.08)
    # the leaning trunk that leaves the original on the left: its own pixels carried on along the line it
    # leaves on, down to its base on the sand
    dirv = np.array([-37.0, 75.0]) / np.hypot(37, 75)
    for shift in (14, 28):
        v = dirv * shift
        for y in range(305, 342):                       # the trunk's rows (above: the cliff's foot)
            for x in range(0, 22):
                px = o[y, x]
                if px.sum() < 260 and not (px[2] > px[0] + 40):   # dark trunk, not sea
                    tx, ty = OX + x + v[0], OY + y + v[1]
                    if tx < OX and 0 <= tx < W:
                        xi, yi = int(round(tx)), int(round(ty))
                        out[yi, xi] = px
                        out[yi, min(W - 1, xi + 1)] = out[yi, min(W - 1, xi + 1)] * 0.5 + px * 0.5
    # it ends flat on the sand (the copies end on a slant): sand painted back below its foot, then a
    # little shadow where it stands and along the ground to the right
    foot_y = OY + 352
    for x in range(OX - 30, OX):
        for y in range(foot_y + 1, foot_y + 22):
            px = out[y, x]
            if px.sum() < 300:
                out[y, x] = out[y, x - 18] if out[y, x - 18].sum() >= 300 else out[y + 6, x]
    yy, xx = np.mgrid[0:H, 0:W]
    base = (OX - 13, foot_y)
    ring = np.exp(-(((xx - base[0]) / 9.0) ** 2 + ((yy - base[1]) / 2.5) ** 2))
    streak = np.exp(-(((xx - base[0] - 30) / 30.0) ** 2 + ((yy - base[1] - 2) / 2.2) ** 2)) * (xx > base[0])
    out[:] = out * (1 - (ring * 0.4 + streak * 0.25)[..., None])


    # big ones in front of the seams: their crowns join the fronds the picture's border cuts off
    # in the top-left corner the original's fronds run into its top edge, above where the big crown below
    # reaches: they taper off over their last 10 px into the sky behind them. A leaf that runs along its left
    # edge there is completed by its own mirror image over a few px instead (fading it would halve it)
    cw, ch = 210, 80
    for y in range(ch):
        for d in range(8):
            px = o[y, d]
            if px[1] > px[2] + 10 and px[1] > px[0]:
                k = 1 - (d / 8.0) ** 2
                out[OY + y, OX - 1 - d] = out[OY + y, OX - 1 - d] * (1 - k) + px * k
    reg = out[OY:OY + ch, OX:OX + cw]
    fr = ((reg[..., 1] > reg[..., 2] + 10) & (reg[..., 1] > reg[..., 0])).astype(np.float32)
    sky_row = np.median(out[OY:OY + ch, OX - 40:OX - 5], axis=1)[:, None, :] * np.ones((1, cw, 1))
    dist_edge = np.arange(ch)[:, None].astype(np.float32) * np.ones((1, cw))
    taper = np.clip(1 - dist_edge / 10.0, 0, 1) ** 1.2
    a_ = blur(fr, 0.6) * taper
    out[OY:OY + ch, OX:OX + cw] = reg * (1 - a_[..., None]) + sky_row * a_[..., None]

    # the original's left palm runs off its left edge (rows 0-280): the dense middle of this one's crown sits
    # right on that edge, its fronds carry the crown on over the seam
    plant(16, 262, OY + 345, 1.55, 0.1, shadow=0.3, fronds=17, height=150)
    plant(17, 1150, OY + 366, 1.05, -0.08, shadow=0.38)

    # far out on the sea: a sailboat; a few gulls
    sailboat(out, 1240, OY + horizon + 10, 0.8, 1)
    gulls(out, [(150, OY + 120, 1.0), (178, OY + 108, 0.8), (1262, OY + 92, 0.9)], 2)
    return out


# ------------------------------------------------------------------ strand1: stadium

FONT = "/usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf"


def crowd_quilt(src, out_h, out_w, patch, seed, overlap=3):
    """a crowd: patches of src (rows kept in place), each mirrored or not at random, joined with only a
    few px of overlap - a busy crowd hides hard joins, while soft ones give double exposures"""
    r = rng(seed)
    sh, sw, _ = src.shape
    out = np.zeros((out_h, out_w, 3), np.float32)
    ph = min(patch, sh)
    step = patch - overlap
    ramp = np.clip((np.arange(patch) + 1) / (overlap + 1), 0, 1).astype(np.float32)
    for y0 in range(0, out_h, ph - overlap):
        for x0 in range(-overlap, out_w, step):
            sy = int(np.clip(y0 * (sh - ph) / max(1, out_h - ph), 0, sh - ph))
            sx = int(r.integers(0, sw - patch + 1))
            p = src[sy:sy + ph, sx:sx + patch]
            if r.random() < 0.5:
                p = p[:, ::-1]
            ye, xe = min(out_h, y0 + ph), min(out_w, x0 + patch)
            xs = max(0, x0)
            if xe <= xs:
                continue
            a = (ramp[None, :] * np.clip((np.arange(ph)[:, None] + 1) / (overlap + 1), 0, 1) if y0 > 0 else ramp[None, :] * np.ones((ph, 1)))
            a = a[:ye - y0, xs - x0:xe - x0][..., None]
            out[y0:ye, xs:xe] = out[y0:ye, xs:xe] * (1 - a) + p[:ye - y0, xs - x0:xe - x0] * a
    return out


def photo(a, scale=0.55, grain=5.0, seed=0, alpha=None):
    """as soft as the original's photographed boards and flags: through a lower resolution and back, with a
    fine grain"""
    h, w = a.shape[:2]
    im = to_img(a).resize((max(1, int(w * scale)), max(1, int(h * scale))), Image.LANCZOS).resize((w, h), Image.BICUBIC)
    out = np.asarray(im).astype(np.float32) + rng(seed).normal(0, grain, (h, w, 1)).astype(np.float32)
    if alpha is None:
        return out
    al = to_img(alpha * 255).resize((max(1, int(w * scale)), max(1, int(h * scale))), Image.LANCZOS).resize((w, h), Image.BICUBIC)
    return out, np.asarray(al).astype(np.float32) / 255


def board(text, w, h, bg, fg, accent=None, seed=0):
    """an advertising board like the original's: printed cloth on a frame, slightly lighter at the top,
    soft folds, a thin dark edge; bold lettering with a darker outline"""
    S = 3
    im = Image.new("RGB", (w * S, h * S), bg)
    d = ImageDraw.Draw(im)
    if accent:
        d.rectangle([0, int(h * S * 0.78), w * S, h * S], fill=accent)
    size = int(h * S * 0.52)
    font = ImageFont.truetype(FONT, size)
    while d.textlength(text, font=font) > w * S * 0.86 and size > 10:
        size -= 3
        font = ImageFont.truetype(FONT, size)
    tw = d.textlength(text, font=font)
    ty = (h * S * (0.78 if accent else 1.0) - size) / 2 - size * 0.08
    outline = tuple(int(c * 0.55) for c in fg)
    d.text(((w * S - tw) / 2, ty), text, font=font, fill=fg, stroke_width=max(1, S // 2), stroke_fill=outline)
    im = im.resize((w, h), Image.LANCZOS)
    a = np.asarray(im).astype(np.float32)
    yy = np.arange(h)[:, None, None] / h
    a = a * (1.06 - 0.12 * yy)                                  # light from above
    folds = noise(h, w, h * 2, 22, 2, seed)[..., None]
    a = a * (0.93 + 0.12 * folds)
    a[0] *= 0.6; a[-1] *= 0.55; a[:, 0] *= 0.6; a[:, -1] *= 0.6   # the frame's edge
    return photo(a, 0.55, 5.0, seed)


def banner_flag(kind, w=27, h=44):
    """a hanging flag like the original's: a crossbar, the cloth with soft vertical folds"""
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    if kind == 0:   # black red gold, across
        for j, c in enumerate([(24, 24, 24), (205, 20, 30), (245, 195, 0)]): d.rectangle([0, j * h // 3, w, (j + 1) * h // 3], fill=c)
    elif kind == 1:  # blue white red, upright
        for j, c in enumerate([(25, 60, 160), (245, 245, 245), (205, 30, 45)]): d.rectangle([j * w // 3, 0, (j + 1) * w // 3, h], fill=c)
    elif kind == 2:  # blue, a yellow cross
        d.rectangle([0, 0, w, h], fill=(20, 90, 170)); d.rectangle([8, 0, 13, h], fill=(250, 205, 0)); d.rectangle([0, 16, w, 22], fill=(250, 205, 0))
    elif kind == 3:  # white, a red disc
        d.rectangle([0, 0, w, h], fill=(248, 248, 248)); d.ellipse([5, 14, 22, 31], fill=(200, 20, 40))
    elif kind == 4:  # blue over yellow
        d.rectangle([0, 0, w, h // 2], fill=(20, 90, 200)); d.rectangle([0, h // 2, w, h], fill=(250, 210, 0))
    elif kind == 5:  # green white orange, upright
        for j, c in enumerate([(20, 150, 70), (248, 248, 248), (245, 130, 30)]): d.rectangle([j * w // 3, 0, (j + 1) * w // 3, h], fill=c)
    elif kind == 6:  # red, a white cross
        d.rectangle([0, 0, w, h], fill=(210, 20, 40)); d.rectangle([11, 0, 16, h], fill=(250, 250, 250)); d.rectangle([0, 19, w, 24], fill=(250, 250, 250))
    else:            # white blue white, across
        for j, c in enumerate([(248, 248, 248), (30, 60, 170), (248, 248, 248)]): d.rectangle([0, j * h // 3, w, (j + 1) * h // 3], fill=c)
    a = np.asarray(im).astype(np.float32)
    folds = 0.8 + 0.2 * np.sin(np.arange(w) / w * 2 * math.pi * 1.6 + kind)[None, :, None]
    return photo(a * folds, 0.6, 4.0, kind)


def floodlight(out, x, top, bottom, seed):
    """a floodlight mast behind the stand: a slim steel lattice and a frame of lamps at the top"""
    S = 3
    w, h = 90, bottom - top
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cx = w / 2 * S
    head_h = 34
    # the mast: two legs, closer together at the top, cross braces
    def leg(t, side):
        half = (5 + 7 * t) * S
        return cx + side * half
    steel = (112, 118, 130, 255)
    dark = (70, 74, 86, 255)
    y0 = head_h * S
    for side in (-1, 1):
        d.line([(leg(0, side), y0), (leg(1, side), h * S)], fill=steel if side < 0 else dark, width=int(1.6 * S))
    n = int((h - head_h) / 14)
    for k in range(n):
        ta, tb = k / n, (k + 1) / n
        ya, yb = y0 + (h * S - y0) * ta, y0 + (h * S - y0) * tb
        d.line([(leg(ta, -1), ya), (leg(tb, 1), yb)], fill=dark, width=max(1, int(0.8 * S)))
        d.line([(leg(ta, 1), ya), (leg(tb, -1), yb)], fill=dark, width=max(1, int(0.8 * S)))
    # the head: a frame, lamps in rows, facing the court
    hx0, hx1 = cx - 34 * S, cx + 34 * S
    d.rectangle([hx0, 2 * S, hx1, (head_h - 6) * S], fill=(58, 62, 74, 255))
    for row in range(3):
        for col in range(6):
            lx = hx0 + (5 + col * 10.6) * S
            ly = (5 + row * 8.5) * S
            d.ellipse([lx, ly, lx + 7 * S, ly + 6 * S], fill=(236, 238, 226, 255))
            d.ellipse([lx + 1.5 * S, ly + 1.2 * S, lx + 4 * S, ly + 3.5 * S], fill=(255, 255, 250, 255))
    d.line([(cx, (head_h - 6) * S), (cx, y0)], fill=steel, width=int(2 * S))
    im = im.resize((w, h), Image.LANCZOS)
    arr = np.asarray(im).astype(np.float32)
    rgb, al = photo(arr[..., :3], 0.6, 3.0, seed, alpha=arr[..., 3] / 255)
    paste(out, rgb, al, int(x - w / 2), top)


def strand1(o):
    crowd_top, crowd_bot, ban_top, ban_bot = 80, 322, 322, 380
    sky = np.array([100, 169, 251], np.float32)
    # its sky is a light, bright blue: it stays light longer on its way up into space
    out, dark = sky_into_space(sky, OY + crowd_top, 31, keys=[(0.25, (70, 140, 240)), (0.5, (30, 80, 200)),
                                                              (0.72, (10, 26, 110)), (0.88, (4, 8, 44)), (1.0, (2, 3, 16))])
    out[OY:OY + crowd_top] = sky
    # a few loose fair-weather clouds like the original's one: soft puffs, lit from above, none high up
    n = noise(OY + crowd_top, W, 26, 46, 4, 36)
    big = noise(OY + crowd_top, W, 110, 300, 2, 37)
    dens = np.clip((n * 0.6 + big * 0.55 - 0.68) * 5.0, 0, 1) ** 1.2
    yy = np.arange(OY + crowd_top).astype(np.float32)
    dens *= (np.clip((yy - (OY - 230)) / 160, 0, 1) * np.clip((OY + 40 - yy) / 60, 0, 1))[:, None]
    under = np.clip(blur(dens, 3.0) - dens, 0, 1)
    col = np.array([250, 252, 255], np.float32) - under[..., None] * np.array([70, 55, 25], np.float32)
    a = np.clip(dens * 0.95, 0, 1)[..., None]
    out[:OY + crowd_top] = out[:OY + crowd_top] * (1 - a) + col * a

    # floodlight masts behind the stand, on both sides
    floodlight(out, 128, OY - 250, OY + crowd_top + 4, 1)
    floodlight(out, W - 128, OY - 250, OY + crowd_top + 4, 2)

    # the stand: the dark band along its top, then the crowd (patches of the original's, no banners, no pole)
    out[OY + 77:OY + 82] = np.array([51, 52, 74], np.float32)
    src = np.concatenate([o[82:crowd_bot, 180:370], o[82:crowd_bot, 430:660]], axis=1)
    crowd = crowd_quilt(src, crowd_bot - 82, W, 44, 34)
    out[OY + 82:OY + crowd_bot] = crowd

    # boards: new ones continue the row on both sides
    boards_new = [("BLOBBY", (250, 250, 245), (200, 30, 40), None), ("BEACH CUP", (20, 60, 150), (255, 255, 255), (250, 200, 0)),
                  ("VOLLEY 2", (255, 205, 0), (25, 25, 25), None), ("GPL", (30, 140, 70), (255, 255, 255), None),
                  ("NIGHTLY", (28, 28, 34), (255, 214, 90), None), ("SAND", (230, 120, 30), (255, 255, 255), (250, 250, 250)),
                  ("BLOBBY TV", (200, 30, 40), (255, 255, 255), None)]
    bh = ban_bot - ban_top
    x, i = OX, 0
    while x > 0:
        wdt = 150 + 10 * (i % 2)
        x -= wdt
        txt, bgc, fgc, acc = boards_new[i % len(boards_new)]
        b_ = board(txt, wdt, bh, bgc, fgc, acc, seed=60 + i)
        paste(out, b_, np.ones(b_.shape[:2], np.float32), x, OY + ban_top)
        i += 1
    x, i = OX + 800, 3
    while x < W:
        wdt = 150 + 10 * (i % 2)
        txt, bgc, fgc, acc = boards_new[i % len(boards_new)]
        b_ = board(txt, wdt, bh, bgc, fgc, acc, seed=80 + i)
        paste(out, b_, np.ones(b_.shape[:2], np.float32), x, OY + ban_top)
        i += 1
        x += wdt

    # sand: patches of clean sand (no court lines)
    sand_src = o[430:575, 90:390]
    sand = quilt(sand_src, H - (OY + ban_bot), W, 100, 34, 35)
    out[OY + ban_bot:] = sand
    # a soft shadow of the boards on the sand
    shade = np.exp(-np.arange(H - (OY + ban_bot)) / 6.0)[:, None, None] * 0.25
    out[OY + ban_bot:] *= (1 - shade)

    # the original in the middle, without its court lines (the game draws the lines of the court in use):
    # each line pixel takes the sand from a few px beside the line
    mid = o.copy()
    lines = (o[..., 2] > o[..., 0] + 8) & (np.arange(600)[:, None] > ban_bot + 2)
    from scipy.ndimage import binary_dilation, distance_transform_edt
    lines = binary_dilation(lines, iterations=2)
    _, (iy, ix) = distance_transform_edt(lines, return_indices=True)
    fill = o[iy, ix]
    # the nearest sand pixel repeated looks flat: take the sand texture from a little further away
    jy = np.clip(iy + (iy - np.arange(600)[:, None]) * 2, 0, 599)
    jx = np.clip(ix + (ix - np.arange(800)[None, :]) * 2, 0, 799)
    fill = o[jy, jx]
    mid[lines] = fill[lines]
    # the side mirror only for the sky, crowd and sand (the boards meet edge to edge)
    # the side mirror only for the sand: mirrored people would show as symmetric figures and mirrored flags as
    # ghosts, so the crowd and the sky get a short soft join; the boards meet edge to edge
    seam_blend(out, mid, wide=70, narrow=70, is_obj=lambda px: np.zeros(px.shape[:-1], bool), skip_rows=(ban_top - 2, ban_bot + 1),
               narrow_rows=(0, crowd_bot), narrow_width=4)    # (the sky too: one even colour, but its flags would mirror)
    out[OY:, OX:OX + 800] = mid

    # the flags: the original's stay, new ones continue the row on both sides, on poles like there
    k = 0
    for x in list(range(OX - 75, 10, -95)) + list(range(OX + 800 + 52, W - 20, 95)):
        f = banner_flag(k % 8)
        k += 1
        fh, fw = f.shape[:2]
        fy = OY + 36
        # the pole above the stand, a small knob on top, the crossbar
        out[fy - 6:OY + 78, x + fw // 2 - 1:x + fw // 2 + 1] = np.array([90, 90, 96], np.float32)
        out[fy - 8:fy - 5, x + fw // 2 - 2:x + fw // 2 + 2] = np.array([200, 190, 120], np.float32)
        out[fy - 1:fy + 1, x - 1:x + fw + 1] = np.array([80, 80, 86], np.float32)
        paste(out, f, np.ones((fh, fw), np.float32), x, fy)
    return out


def same_grain(img, original_path):
    """the originals are 256-colour pictures with dithering: their grain is part of their look, and smooth
    new parts beside them show where the original ends. Where the original's palette can show the colours
    (the whole scene and the day sky) the picture goes down to that palette, dithered like the original;
    where it cannot (the night sky: the palette has hardly any dark blues, it would come out in bands) it
    stays full colour with a grain of the same strength; the change between the two is spread over many
    rows. The original's own pixels in the middle stay exactly as they were"""
    from scipy.ndimage import gaussian_filter
    pal = Image.open(original_path)
    q = np.asarray(img.quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG).convert("RGB")).astype(np.float32)
    a = np.asarray(img).astype(np.float32)
    # how well the palette shows each place: its dithered colours averaged nearby against the true ones
    err = np.abs(gaussian_filter(q, (6, 6, 0)) - gaussian_filter(a, (6, 6, 0))).sum(axis=2)
    err = gaussian_filter(err, 25)
    wq = np.clip((32 - err) / 20, 0, 1)[..., None]
    # the grain of the original's dithering, for the full-colour part
    r = rng(99)
    grain = r.normal(0, 1, a.shape[:2]).astype(np.float32)[..., None] * 5.5
    n = a + grain * (0.6 + 0.4 * np.clip(a.mean(axis=2, keepdims=True) / 120, 0, 1))
    out = q * wq + n * (1 - wq)
    # the original's own pixels stay exactly as they were: only those still untouched (a palm or shadow laid
    # over its edge gets the grain like everything new, or it would stand out smooth against its other half)
    orig = np.asarray(pal.convert("RGB")).astype(np.float32)
    mid = a[OY:, OX:OX + 800]
    untouched = (np.abs(mid - orig).sum(axis=2) < 1)[..., None]
    out[OY:, OX:OX + 800] = np.where(untouched, mid, out[OY:, OX:OX + 800])
    return to_img(out)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    only = sys.argv[4] if len(sys.argv) > 4 else None
    for name, fn in (("strand2", strand2), ("strand1", strand1)):
        if only and name != only:
            continue
        o = load(f"{src}/{name}.bmp")
        img = same_grain(to_img(fn(o)), f"{src}/{name}.bmp")
        img.save(f"{dst}/{name}-wide.bmp")
        if len(sys.argv) > 3 and sys.argv[3]:
            img.save(f"{sys.argv[3]}/{name}-wide-preview.png")


if __name__ == "__main__":
    main()
