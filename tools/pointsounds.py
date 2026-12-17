#!/usr/bin/env python3
"""The points' and the end's sounds (data/sounds/point_*.wav, finale_game, finale_land, finale_victory,
finale_defeat), in the style of the power sounds (tools/powersounds.py, its layers):

  point_win.wav   a point for your side, an arena stinger, short: da-DAAA, a stab on E with a punch, then the big
                  A major chord hitting hard and closing like brass, a timpani under it, a cymbal crash
  point_lose.wav  a point for the other side: a heavy low thud with a dark crunch, a dark chord (A, C, E: minor)
                  sinking a semitone as it closes and fades; a blow, not a joke
  (with no side of one's own, two players on both sides or watching: point_win, softer, at the scoring side)
  finale_touchdown.wav  the winning point landing as time stops: one big long boom, thunder rolling off
  finale_game.wav     GAME! slammed in as time stops (state/Finale.cpp): a huge strike, a gong ringing out over a
                      sub falling away
  finale_land.wav     a winner slamming down on the stage: a heavy slam, stone knocked, debris settling
  finale_victory.wav  the headline, won (or watching): two brass-like stabs on E, then the big A major chord held and
                      ringing, a timpani under each, a wash of shimmer
  finale_defeat.wav   the headline, lost: a deep bell tolling twice, a dark A minor chord sinking under it

Run: python3 tools/pointsounds.py   (needs numpy and scipy; fixed seed)
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import powersounds as P   # noqa: E402

P.rng = np.random.default_rng(2024)


def chord(n, start, freqs, length, cut0, cut1, swell=0.03, sag=0.0, gain=1.0):
    """detuned saws (two a note) through a low pass gliding cut0 .. cut1 over the chord's length, swelling in over
    `swell` seconds and dying off; sag: semitones it sinks by its end"""
    m = P.n_of(length)
    u = np.linspace(0, 1, m)
    bend = 2 ** (-sag * u ** 1.5 / 12)
    y = np.zeros(m)
    for f in freqs:
        for det in (0.997, 1.003):
            ph = np.cumsum(f * det * bend) / P.RATE
            y += 2 * (ph % 1) - 1
    y /= 2 * len(freqs)
    cut = cut0 * (cut1 / cut0) ** u
    y = P.resonant(y, cut, q=1.1) * 2.5
    env = np.clip(u * length / swell, 0, 1) ** 2 * (1 - u) ** 1.6
    return P.at(n, start, y * env * gain)


def win():
    # an arena stinger, short: da-DAAA. A stab on E (the dominant) with a punch, then the big A major chord hitting
    # hard, bright at its attack and closing like brass, a timpani under it, a cymbal crash
    n = P.n_of(1.2)
    x = np.zeros(n)
    x += P.crack(n, 0, 0.003, 2500, 2.0) + P.thump(n, 0, 70, 260, 40, 14) * 2.0
    x += chord(n, 0.0, [82.4, 123.5, 164.8, 246.9], 0.15, 3000, 5000, swell=0.006, gain=1.8)
    t1 = 0.17
    x += chord(n, t1, [110.0, 164.8, 220.0, 277.2, 329.6, 440.0], 0.8, 7000, 1100, swell=0.006, gain=2.6)
    x += chord(n, t1, [55.0, 110.0], 0.7, 1500, 400, swell=0.006, gain=1.2)
    x += P.thump(n, t1, 50, 220, 26, 10) * 2.6 + P.crack(n, t1, 0.003, 2500, 1.6)
    crash = P.filt(P.noise(n), "highpass", 3500, 2) * P.env_exp(n, 5.0, t1) * P.attack(n, 0.003, t1)
    x += crash * 0.9
    return P.hall(tail(P.drive(x, 1.5), 0.25), 0.9, 4.5, 0.18, bright=7000)


def lose():
    n = P.n_of(1.5)
    x = np.zeros(n)
    x += P.thump(n, 0, 38, 150, 16, 7) * 2.4
    x += P.body(n, 1200, 14, 0.0, 1.3)
    x += P.knock(n, 0.0, [70, 103, 151, 222], 9, 0.9)
    x += chord(n, 0.03, [110.0, 130.8, 164.8], 1.35, 1400, 180, swell=0.08, sag=1.0, gain=1.0)
    return P.hall(P.drive(x, 1.3), 1.4, 3.4, 0.2, bright=2200)


def tail(x, sec=0.8):
    """the end faded (nothing cut off ringing)"""
    m = P.n_of(sec)
    x[-m:] *= np.cos(np.linspace(0, np.pi / 2, m)) ** 2
    return x


def gong(n, start, freqs, decay, gain=1.0):
    """struck metal: inharmonic modes ringing long, the higher dying faster"""
    return P.modes(n, freqs, decay, start, gain)


def game():
    n = P.n_of(4.4)
    x = np.zeros(n)
    x += P.crack(n, 0, 0.004, 2000, 2.2) + P.thump(n, 0, 34, 210, 14, 5) * 2.2
    x += P.blast(n, 0, 10, 1.0, cut=4000)
    x += P.body(n, 2200, 16, 0, 1.2)
    x += gong(n, 0.005, [98.0, 151.3, 207.9, 266.1, 347.7, 461.0, 588.2], 1.1, 2.4)
    x += gong(n, 0.005, [415.3, 622.0, 873.5, 1190.2, 1544.0], 1.6, 0.9)   # the metal's ring
    x += P.rumble(n, 0.05, 1.8, 160, 1.6)
    return P.hall(tail(P.drive(x, 1.4)), 2.2, 2.2, 0.28, bright=4500)


def land():
    n = P.n_of(1.1)
    x = np.zeros(n)
    x += P.thump(n, 0, 44, 190, 24, 9) * 1.8 + P.crack(n, 0, 0.003, 2200, 1.4)
    x += P.knock(n, 0, [82, 121, 167, 241, 333], 14, 1.0)
    x += P.body(n, 1800, 20, 0, 1.2)
    x += P.settle(n, 0.05, 0.6, 70, 1500, 8000, 0.6)
    return P.hall(P.drive(x, 1.4), 1.0, 4, 0.15)


def victory():
    n = P.n_of(4.4)
    x = np.zeros(n)
    E = [82.4, 123.5, 164.8, 207.7, 329.6]           # E major: the dominant, pushing
    A = [110.0, 164.8, 220.0, 277.2, 329.6, 440.0]   # A major: home, triumphant
    for k, t0 in enumerate((0.0, 0.22)):
        x += chord(n, t0, E, 0.2, 500, 3200, swell=0.015, gain=1.1)
        x += P.thump(n, t0, 60, 170, 30, 12) * 1.2
    x += chord(n, 0.44, A, 3.6, 600, 4200, swell=0.03, gain=1.6)
    x += chord(n, 0.44, [55.0, 82.4], 3.0, 300, 900, swell=0.03, gain=0.9)
    x += P.thump(n, 0.44, 48, 180, 20, 6) * 2.0
    wash = P.filt(P.noise(n), "highpass", 5000, 2) * P.env_exp(n, 1.3, 0.44) * P.attack(n, 0.06, 0.44)
    x += wash * 0.35
    x += P.settle(n, 0.5, 1.6, 90, 4000, 12000, 0.5)
    return P.hall(x, 2.4, 2.0, 0.26, bright=6000)


def defeat():
    n = P.n_of(6.0)
    x = np.zeros(n)
    bell = [110.0, 165.2, 232.2, 303.8, 398.8, 525.4]
    x += P.thump(n, 0, 36, 140, 14, 5) * 1.8
    x += gong(n, 0.0, bell, 0.9, 1.5)
    x += gong(n, 1.7, bell, 1.1, 0.9)
    x += P.thump(n, 1.7, 36, 120, 14, 6) * 1.4
    x += chord(n, 0.05, [55.0, 82.4, 110.0, 130.8], 4.2, 900, 160, swell=0.4, sag=1.0, gain=1.3)
    return P.hall(tail(P.drive(x, 1.2)), 2.6, 1.8, 0.3, bright=2400)


def touchdown():
    """the winning point landing as time stops: one big long boom. A crack, a huge sub falling slowly (its octave
    above for small speakers), a dark explosion, thunder rolling off and a long rumble under the slow motion, sand
    settling; fading out as the camera rushes in (3 s)"""
    n = P.n_of(4.2)
    x = np.zeros(n)
    x += P.crack(n, 0, 0.005, 1800, 2.6)
    x += P.thump(n, 0, 27, 210, 5.5, 1.5) * 3.2
    x += P.thump(n, 0, 54, 380, 7, 2.2) * 1.3
    x += P.blast(n, 0, 3.2, 1.9, cut=2800)
    x += P.body(n, 900, 3.5, 0, 1.4)
    x += P.thunder(n, 0.1, 3.0, 1.0)
    x += P.rumble(n, 0.02, 3.4, 140, 2.6)
    x += P.settle(n, 0.35, 2.2, 45, 800, 5000, 0.6)
    return P.hall(tail(P.drive(x, 1.5), 1.0), 3.0, 1.5, 0.3, bright=2500)


def main():
    P.write("point_win.wav", win())
    P.write("point_lose.wav", lose())
    P.write("finale_game.wav", game())
    P.write("finale_touchdown.wav", touchdown())
    P.write("finale_land.wav", land())
    P.write("finale_victory.wav", victory())
    P.write("finale_defeat.wav", defeat())


if __name__ == "__main__":
    main()
