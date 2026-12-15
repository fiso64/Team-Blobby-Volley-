#!/usr/bin/env python3
"""The room's stage sounds, made from scratch (no samples): data/sounds/stage_*.wav.

  stage_boom.wav    a deep hit: the VS slamming in, a blob landing, each number of the countdown
  stage_zap.wav     an electric crackle: a bot booting up
  stage_power_N.wav a blob changing to power N (team/Power.h), each with its own character:
                    0 NORMAL a pop and a bright two-note chime, 1 SPRINGER air: a breath in, a whoosh up, a puff landing,
                    2 KOLOSS a growl rising, a stone thud at the stomp, 3 BLITZ an electric charge-up and a crack
  stage_crowd.wav   a crowd roaring: FIGHT!
  title.wav         the main menu title's entrance: the 3 slamming down, the words shooting in

Run: python3 tools/stagesounds.py   (the same files every time: a fixed random seed)
"""
import math
import os
import random
import struct
import wave

RATE = 44100
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "sounds")


def write(name, left, right=None):
    right = right if right is not None else left
    peak = max(1e-9, max(max(abs(x) for x in left), max(abs(x) for x in right)))
    gain = 0.89 / peak
    with wave.open(os.path.join(OUT, name), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(RATE)
        frames = bytearray()
        for a, b in zip(left, right):
            frames += struct.pack("<hh", int(a * gain * 32767), int(b * gain * 32767))
        w.writeframes(bytes(frames))


class Band:
    """a state-variable filter: band pass around f with resonance q"""

    def __init__(self, q=0.5):
        self.low = self.band = 0.0
        self.q = q

    def __call__(self, x, f):
        k = 2 * math.sin(math.pi * min(f, RATE / 6) / RATE)
        self.low += k * self.band
        high = x - self.low - self.q * self.band
        self.band += k * high
        return self.band


def boom(rnd):
    n = int(RATE * 1.1)
    out = []
    ph = 0.0
    lp = 0.0
    for i in range(n):
        t = i / RATE
        f = 38 + 80 * math.exp(-t * 9)                    # a falling sub thump
        ph += 2 * math.pi * f / RATE
        body = math.sin(ph) * math.exp(-t * 3.6)
        lp += (rnd.uniform(-1, 1) - lp) * 0.08            # a dark crack at the start
        crack = lp * math.exp(-t * 40) * 2.2
        out.append(math.tanh((body * 1.6 + crack) * 1.4))
    return out


def zap(rnd):
    n = int(RATE * 0.55)
    out = []
    bp = Band(0.15)
    ph = 0.0
    for i in range(n):
        t = i / RATE
        env = math.exp(-t * 5) * (0.6 + 0.4 * (rnd.random() < 0.5))
        spark = (rnd.uniform(-1, 1) if rnd.random() < 0.08 else 0.0) * 3
        ph += 2 * math.pi * 120 / RATE
        buzz = (1 if math.sin(ph) > 0 else -1) * 0.25 * (rnd.random() < 0.7)
        out.append(math.tanh(bp(spark + buzz * 0.4, 2400 + 1800 * math.sin(t * 60)) * 2 * env + buzz * env * 0.3))
    return out


def power_normal(rnd):
    # a soft pop, then a quick bright chime of two notes (a fifth up)
    n = int(RATE * 0.7)
    out = []
    lp = 0.0
    for i in range(n):
        t = i / RATE
        lp += (rnd.uniform(-1, 1) - lp) * 0.3
        pop = math.sin(2 * math.pi * (180 + 500 * math.exp(-t * 60)) * t) * math.exp(-t * 35) + lp * math.exp(-t * 80) * 0.6
        chime = 0.0
        for start, f in ((0.03, 880.0), (0.11, 1318.5)):
            if t >= start:
                u = t - start
                env = math.exp(-u * 7) * min(1, u / 0.004)
                chime += (math.sin(2 * math.pi * f * u) + 0.3 * math.sin(2 * math.pi * f * 2.01 * u)) * env * 0.45
        out.append(pop * 0.8 + chime)
    return out


def power_springer(rnd):
    # made of air, in time with the entrance (60 frames a second): a breath in as it crouches, a punch and a
    # rising whoosh as it shoots up on its jet (0.23 s), a whistle falling away in the air, a soft thud and a
    # puff as it lands (0.57 s)
    LAUNCH, LAND = 14 / 60, 34 / 60
    n = int(RATE * 0.95)
    out = []
    bp, bp2, bp3 = Band(0.35), Band(0.12), Band(0.5)
    lp = soft = 0.0
    ph = ph2 = 0.0
    for i in range(n):
        t = i / RATE
        noise = rnd.uniform(-1, 1)
        x = 0.0
        if t < LAUNCH:
            # the breath in: soft, rising
            u = t / LAUNCH
            x += bp(noise, 500 + 900 * u) * 0.35 * u * u
        else:
            u = t - LAUNCH
            # the punch of the jet
            ph += 2 * math.pi * (140 * math.exp(-u * 25) + 55) / RATE
            x += math.sin(ph) * math.exp(-u * 22) * 0.9
            # the whoosh: rising fast, then falling away as it climbs
            f = 700 + 3000 * min(1, u / 0.06) * math.exp(-max(0, u - 0.06) * 2.2)
            env = min(1, u / 0.012) * math.exp(-u * 5)
            x += bp(noise, f) * env * 1.2
            # a thin whistle in it
            ph2 += 2 * math.pi * (f * 1.15) / RATE
            x += bp2(noise, f * 1.5) * env * 0.5 + math.sin(ph2) * env * 0.05
        if t >= LAND:
            u = t - LAND
            lp += (noise - lp) * 0.08
            thud = math.sin(2 * math.pi * (50 + 60 * math.exp(-u * 30)) * u) * math.exp(-u * 18)
            puff = bp3(noise, 900 - 500 * min(1, u / 0.2)) * math.exp(-u * 10) * min(1, u / 0.01)
            x += thud * 0.6 + puff * 0.5 + lp * math.exp(-u * 40) * 0.6
        # soft, no hiss on top
        soft += (math.tanh(x * 1.3) - soft) * 0.45
        out.append(soft)
    return out


def power_koloss(rnd, extra):
    # in time with the entrance (60 frames a second): a low growl swelling as it rises, a heavy whoosh coming
    # down with it, then at the stomp (0.4 s) a heavy thud of stone and rubble rattling after it, the growl
    # going on and fading. (The hit draws on rnd just as it always has, so the sounds made after it stay the
    # same; what comes before the stomp uses its own noise, extra.)
    STOMP, SLAM = 24 / 60, 18 / 60
    n = int(RATE * 1.3)
    hit, gr = [], []
    lp = lp2 = 0.0
    ph = 0.0
    for i in range(n):
        t = i / RATE
        f = 34 + 50 * math.exp(-t * 14)
        ph += 2 * math.pi * f / RATE
        thud = math.sin(ph) * math.exp(-t * 5)
        lp += (rnd.uniform(-1, 1) - lp) * 0.05
        crunch = lp * math.exp(-t * 18) * 3
        rattle = (rnd.uniform(-1, 1) if rnd.random() < 0.02 * math.exp(-t * 4) else 0.0)
        lp2 += (rattle - lp2) * 0.2
        hit.append(thud * 1.7 + crunch + lp2 * 2)
        gr.append(0.7 + 0.3 * rnd.random())
    lead = int(RATE * STOMP)
    out = []
    down = 0.0
    for i in range(lead + n):
        T = i / RATE
        u = T - STOMP
        if u < 0:
            genv = 0.32 * (T / STOMP) ** 2
            g = 0.85
        else:
            genv = max(0.32 * math.exp(-u * 2.5), math.sin(math.pi * min(1, u / 1.2)) ** 2 * 0.5)
            g = gr[i - lead]
        growl = (math.sin(2 * math.pi * 62 * T + 2 * math.sin(2 * math.pi * 9 * T))
                 + 0.5 * math.sin(2 * math.pi * 124 * T)) * genv * g
        x = growl * 0.55
        if SLAM <= T < STOMP + 0.05:
            # the whoosh down: dark air, growing until it hits
            w = (T - SLAM) / (STOMP - SLAM)
            down += (extra.uniform(-1, 1) - down) * (0.03 + 0.05 * min(1, w))
            x += down * 3.5 * min(1, w) ** 2 * (1 if u < 0 else math.exp(-u * 60))
        if u >= 0:
            x += hit[i - lead]
        out.append(math.tanh(x * 1.3))
    return out


def power_blitz(rnd):
    # a rising electric whine charging up, crackling more and more, then a sharp crack and its tail
    n = int(RATE * 0.8)
    out = []
    ph = 0.0
    bp = Band(0.2)
    charge = 0.42
    for i in range(n):
        t = i / RATE
        if t < charge:
            u = t / charge
            f = 300 + 2600 * u * u
            ph += 2 * math.pi * f / RATE
            saw = 2 * ((ph / (2 * math.pi)) % 1) - 1
            crackle = rnd.uniform(-1, 1) * 2.5 if rnd.random() < 0.01 + 0.08 * u else 0.0
            x = saw * 0.35 * u + bp(crackle, 3000)
        else:
            u = t - charge
            crack = rnd.uniform(-1, 1) * math.exp(-u * 45) * 1.6
            buzz = math.sin(2 * math.pi * 110 * u) * math.exp(-u * 9) * 0.5
            x = crack + bp(rnd.uniform(-1, 1), 2200) * math.exp(-u * 12) * 1.5 + buzz
        out.append(math.tanh(x * 1.5))
    return out


def crowd(rnd):
    n = int(RATE * 3.2)
    left = [0.0] * n
    right = [0.0] * n
    # the roar: layers of band-passed noise, each swelling and fading in its own rhythm
    for layer in range(7):
        bp = Band(0.7)
        centre = 450 + layer * 280 + rnd.uniform(-60, 60)
        rate = rnd.uniform(2.5, 6)
        phase = rnd.uniform(0, 6.28)
        pan = rnd.uniform(0.2, 0.8)
        for i in range(n):
            t = i / RATE
            env = min(1, t / 0.18) * (1 if t < 1.6 else math.exp(-(t - 1.6) * 1.6))
            mod = 0.65 + 0.35 * math.sin(t * rate + phase)
            x = bp(rnd.uniform(-1, 1), centre) * env * mod
            left[i] += x * (1 - pan)
            right[i] += x * pan
    # voices: cheers that glide up and wobble
    for v in range(16):
        start = rnd.uniform(0.0, 0.6)
        length = rnd.uniform(0.7, 1.8)
        base = rnd.uniform(260, 520)
        pan = rnd.uniform(0.1, 0.9)
        ph = 0.0
        vib = rnd.uniform(5, 7)
        for i in range(int(start * RATE), min(n, int((start + length) * RATE))):
            t = i / RATE - start
            u = t / length
            f = base * (1 + 0.35 * min(1, u * 3)) * (1 + 0.02 * math.sin(t * vib * 6.28))
            ph += 2 * math.pi * f / RATE
            env = max(0.0, math.sin(math.pi * u)) ** 1.5 * 0.05
            x = (math.sin(ph) + 0.4 * math.sin(2 * ph) + 0.2 * math.sin(3 * ph)) * env
            left[i] += x * (1 - pan)
            right[i] += x * pan
    return left, right


def title(rnd):
    """the main menu title's entrance (its times as in RenderManagerSDL::drawTitle), in stereo: the 3 falling
    as a burning roar rushing closer, slamming down at 0.35 s (a deep boom, a crack, flames bursting and
    crackling after), the words shooting in, BLOBBY from the left arriving at 0.6 s, VOLLEY from the right at
    0.78 s, each a whoosh braking hard with a hit; then a low rumble and the fire crackling, fading"""
    SLAM = 0.35
    WORDS = ((0.60, -1.0), (0.78, 1.0))     # arriving, from which side
    RUN = 0.42
    n = int(RATE * 2.6)
    left = [0.0] * n
    right = [0.0] * n

    def add(i, x, pan):
        # pan -1 left .. 1 right, equal power
        a = (pan + 1) * math.pi / 4
        left[i] += x * math.cos(a)
        right[i] += x * math.sin(a)

    roar, fall, crackle = Band(0.6), Band(0.3), Band(0.4)
    lp = rum = 0.0
    ph = 0.0
    for i in range(n):
        t = i / RATE
        noise = rnd.uniform(-1, 1)
        x = 0.0
        if t < SLAM + 0.02:
            # the 3 falling: a roar of fire swelling and rising as it rushes in
            u = t / SLAM
            lp += (noise - lp) * 0.12
            x += (roar(noise, 250 + 900 * u * u) * 0.9 + lp * 0.5) * u ** 2.2 * 1.3
        if t >= SLAM:
            u = t - SLAM
            # the slam: a falling sub boom, a crack, flames bursting
            ph += 2 * math.pi * (32 + 90 * math.exp(-u * 10)) / RATE
            x += math.sin(ph) * math.exp(-u * 3.2) * 1.6
            x += noise * math.exp(-u * 55) * 1.4
            x += fall(noise, 600 + 1400 * math.exp(-u * 6)) * math.exp(-u * 4) * 1.1
            # the fire after: crackles, and the low rumble of it
            if rnd.random() < 0.004 * math.exp(-u * 0.8):
                x += rnd.uniform(-1, 1) * 1.2
            rum += (noise - rum) * 0.01
            x += crackle(noise, 1800) * 0.06 * math.exp(-u * 1.2) + rum * 2.2 * math.exp(-u * 1.4)
        add(i, x, 0.15)    # the 3 is right of the middle
    for arrive, side in WORDS:
        bp, bp2 = Band(0.25), Band(0.5)
        start = arrive - RUN
        ph = 0.0
        for i in range(int(start * RATE), n):
            t = i / RATE
            u = t - start
            noise = rnd.uniform(-1, 1)
            x = 0.0
            pan = side
            if t < arrive:
                # the whoosh: rising as it comes, swept across from its side
                q = max(0.0, u / RUN)
                pan = side * (1 - q) * 0.9
                x += bp(noise, 500 + 2500 * q ** 1.5) * q ** 1.8 * 1.2
            else:
                v = t - arrive
                pan = side * 0.15
                # braking hard: a thump, and the air cut off
                ph += 2 * math.pi * (70 + 160 * math.exp(-v * 30)) / RATE
                x += math.sin(ph) * math.exp(-v * 14) * 0.9
                x += bp2(noise, 3000 * math.exp(-v * 8) + 400) * math.exp(-v * 22) * 0.9
                if v > 0.4:
                    break
            add(i, x * 0.8, pan)
    # fade the very end out
    for i in range(n - int(RATE * 0.3), n):
        f = (n - i) / (RATE * 0.3)
        left[i] *= f
        right[i] *= f
    return [math.tanh(v * 1.2) for v in left], [math.tanh(v * 1.2) for v in right]


def main():
    rnd = random.Random(1234)
    write("stage_boom.wav", boom(rnd))
    write("stage_zap.wav", zap(rnd))
    for k, make in enumerate((power_normal, power_springer, power_koloss, power_blitz)):
        # the springer's noise its own, so the others stay as they were
        if make is power_springer:
            sound = make(random.Random(77))
        elif make is power_koloss:
            sound = make(rnd, random.Random(78))
        else:
            sound = make(rnd)
        write("stage_power_%d.wav" % k, sound)
    l, r = crowd(rnd)
    write("stage_crowd.wav", l, r)
    l, r = title(random.Random(79))
    write("title.wav", l, r)


if __name__ == "__main__":
    main()
