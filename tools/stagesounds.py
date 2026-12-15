#!/usr/bin/env python3
"""The room's stage sounds, made from scratch (no samples): data/sounds/stage_*.wav.

  stage_boom.wav    a deep hit: the VS slamming in, a blob landing, each number of the countdown
  stage_zap.wav     an electric crackle: a bot booting up
  stage_power_N.wav a blob changing to power N (team/Power.h), each with its own character:
                    0 NORMAL a pop and a bright two-note chime, 1 SPRINGER a springy boing wobbling up,
                    2 KOLOSS a heavy stone thud and a low growl, 3 BLITZ an electric charge-up and a crack
  stage_crowd.wav   a crowd roaring: FIGHT!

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
    # a boing: a twangy tone whose pitch springs up and wobbles, with a little metal ring
    n = int(RATE * 0.85)
    out = []
    ph = ph2 = 0.0
    for i in range(n):
        t = i / RATE
        wob = math.sin(2 * math.pi * 11 * t) * math.exp(-t * 4.5)
        f = 150 + 420 * (1 - math.exp(-t * 7)) + 120 * wob
        ph += 2 * math.pi * f / RATE
        ph2 += 2 * math.pi * f * 2.7 / RATE
        env = math.exp(-t * 3.2) * min(1, t / 0.005)
        x = (math.sin(ph) + 0.45 * math.sin(2 * ph + 0.3) + 0.2 * math.sin(ph2)) * env
        out.append(math.tanh(x * 1.3))
    return out


def power_koloss(rnd):
    # a heavy thud of stone, rubble rattling after it, under a low growl that swells and fades
    n = int(RATE * 1.3)
    out = []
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
        growl_env = math.sin(math.pi * min(1, t / 1.2)) ** 2 * 0.5
        growl = (math.sin(2 * math.pi * 62 * t + 2 * math.sin(2 * math.pi * 9 * t))
                 + 0.5 * math.sin(2 * math.pi * 124 * t)) * growl_env * (0.7 + 0.3 * rnd.random())
        out.append(math.tanh((thud * 1.7 + crunch + lp2 * 2 + growl * 0.55) * 1.3))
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


def main():
    rnd = random.Random(1234)
    write("stage_boom.wav", boom(rnd))
    write("stage_zap.wav", zap(rnd))
    for k, make in enumerate((power_normal, power_springer, power_koloss, power_blitz)):
        write("stage_power_%d.wav" % k, make(rnd))
    l, r = crowd(rnd)
    write("stage_crowd.wav", l, r)


if __name__ == "__main__":
    main()
