"""Generates the game's chill background loops (Content/Music/*.wav).

Original compositions made from code: electric piano chords, soft bass, brushed drums,
a little melody, tape warmth and vinyl crackle. Each file loops seamlessly.
Run: python3 Tools/make_music.py   (needs numpy and scipy)
"""
import os
import wave

import numpy as np
from scipy.signal import butter, lfilter, fftconvolve

SR = 22050
OUT = os.path.join(os.path.dirname(__file__), "..", "Content", "Music")

NOTE = {n: i for i, n in enumerate(["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"])}


def hz(name, octave):
    return 440.0 * 2 ** ((NOTE[name] + 12 * (octave + 1) - 69) / 12)


def lowpass(x, cutoff):
    b, a = butter(2, cutoff / (SR / 2), "low")
    return lfilter(b, a, x)


def highpass(x, cutoff):
    b, a = butter(2, cutoff / (SR / 2), "high")
    return lfilter(b, a, x)


def ep_note(f, dur, vel):
    t = np.arange(int(dur * SR)) / SR
    env = np.exp(-t * 2.2) * (1 - np.exp(-t * 300))
    mod = np.sin(2 * np.pi * f * 1.0 * t) * 1.2 * np.exp(-t * 4)
    tone = np.sin(2 * np.pi * f * t + mod) + 0.25 * np.sin(2 * np.pi * 2 * f * t) * np.exp(-t * 3)
    trem = 1 + 0.12 * np.sin(2 * np.pi * 4.5 * t)
    return vel * tone * env * trem


def bass_note(f, dur, vel):
    t = np.arange(int(dur * SR)) / SR
    env = np.exp(-t * 1.6) * (1 - np.exp(-t * 200))
    tone = np.tanh(1.6 * (np.sin(2 * np.pi * f * t) + 0.3 * np.sin(2 * np.pi * 2 * f * t)))
    return vel * tone * env


def bell_note(f, dur, vel):
    t = np.arange(int(dur * SR)) / SR
    env = np.exp(-t * 3.0) * (1 - np.exp(-t * 400))
    tone = np.sin(2 * np.pi * f * t + 0.8 * np.sin(2 * np.pi * f * 3.5 * t) * np.exp(-t * 6))
    return vel * tone * env


def kick(vel):
    t = np.arange(int(0.35 * SR)) / SR
    f = 50 + 70 * np.exp(-t * 30)
    return vel * np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t * 9)


def snare(rng, vel):
    t = np.arange(int(0.3 * SR)) / SR
    noise = highpass(rng.standard_normal(len(t)), 1200) * np.exp(-t * 16)
    body = np.sin(2 * np.pi * 190 * t) * np.exp(-t * 25)
    return vel * (0.55 * noise + 0.4 * body)


def hat(rng, vel):
    t = np.arange(int(0.08 * SR)) / SR
    return vel * highpass(rng.standard_normal(len(t)), 6000) * np.exp(-t * 60)


def place(buf, sig, start):
    s = int(start)
    if s >= len(buf):
        return
    e = min(len(buf), s + len(sig))
    buf[s:e] += sig[: e - s]


def track(name, bpm, chords, scale, seed, bars_per_loop=16):
    rng = np.random.default_rng(seed)
    beat = 60.0 / bpm
    bar = 4 * beat
    loop_len = int(bars_per_loop * bar * SR)
    total = loop_len * 2 + int(SR * 2)
    music = np.zeros(total)
    drums = np.zeros(total)
    swing = 0.12 * beat
    for rep in range(2):
        for b in range(bars_per_loop):
            t0 = (rep * bars_per_loop + b) * bar * SR
            root, notes = chords[b % len(chords)]
            # Chords: a soft hit on 1 and a push before 3.
            for i, (n, o) in enumerate(notes):
                f = hz(n, o)
                strum = i * 0.012 * SR
                place(music, ep_note(f, bar * 0.9, 0.16), t0 + strum)
                if b % 2 == 1:
                    place(music, ep_note(f, beat * 1.8, 0.09), t0 + (2.5 * beat) * SR + strum)
            # Bass on 1 and the and-of-2.
            place(music, bass_note(hz(root, 2), beat * 1.5, 0.42), t0)
            place(music, bass_note(hz(root, 2), beat * 1.0, 0.28), t0 + 1.5 * beat * SR)
            # Melody now and then, from the scale.
            if b % 4 in (1, 3) or rng.random() < 0.3:
                for step in range(8):
                    if rng.random() < 0.32:
                        n, o = scale[rng.integers(0, len(scale))]
                        when = t0 + (step * beat / 2 + (swing if step % 2 else 0)) * SR
                        place(music, bell_note(hz(n, o), beat * 1.2, 0.07 + 0.04 * rng.random()), when)
            # Drums: lazy boom-bap with swung hats.
            for k in range(4):
                bt = t0 + k * beat * SR
                if k in (0,) or (k == 2 and b % 2 == 1):
                    place(drums, kick(0.55), bt)
                if k == 2 and b % 2 == 0:
                    place(drums, kick(0.4), bt + 0.5 * beat * SR)
                if k in (1, 3):
                    place(drums, snare(rng, 0.22), bt + 0.01 * SR)
                place(drums, hat(rng, 0.06 + 0.03 * rng.random()), bt)
                place(drums, hat(rng, 0.035), bt + (beat / 2 + swing) * SR)
    # Room: a short soft reverb on the music.
    ir_t = np.arange(int(1.2 * SR)) / SR
    ir = rng.standard_normal(len(ir_t)) * np.exp(-ir_t * 4.5)
    ir = lowpass(ir, 3500)
    ir /= np.max(np.abs(ir))
    wet = fftconvolve(music, ir)[:total] * 0.035
    mix = music + wet + 0.8 * lowpass(drums, 7000)
    # Tape: warm low-pass, gentle wobble, crackle and hiss.
    mix = lowpass(mix, 4800)
    n = np.arange(total)
    wob = 1 + 0.004 * np.sin(2 * np.pi * 0.35 * n / SR)
    mix = mix * wob
    crackle = np.zeros(total)
    clicks = rng.integers(0, total, size=int(total / SR * 6))
    crackle[clicks] = rng.uniform(-0.12, 0.12, size=len(clicks))
    crackle = lowpass(crackle, 3000)
    hiss = lowpass(rng.standard_normal(total), 2500) * 0.004
    mix = mix + crackle + hiss
    # Keep the second pass: the first pass's tails flow into its start, so it loops cleanly.
    out = mix[loop_len : 2 * loop_len]
    out = np.tanh(out * 1.1)
    out = out / np.max(np.abs(out)) * 0.7
    pcm = (out * 32767).astype("<i2")
    os.makedirs(OUT, exist_ok=True)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    print(name, f"{len(out) / SR:.1f}s")


def ch(root, *notes):
    return root, [(n, o) for n, o in notes]


track("morning_ledger", 78,
      [ch("F", ("A", 3), ("C", 4), ("E", 4), ("G", 4)), ch("E", ("G", 3), ("B", 3), ("D", 4), ("F#", 4)),
       ch("D", ("F", 3), ("A", 3), ("C", 4), ("E", 4)), ch("C", ("E", 3), ("G", 3), ("B", 3), ("D", 4))],
      [("C", 5), ("D", 5), ("E", 5), ("G", 5), ("A", 5)], seed=11)
track("quiet_hours", 72,
      [ch("A", ("C", 4), ("E", 4), ("G", 4), ("B", 4)), ch("F", ("A", 3), ("C", 4), ("E", 4), ("G", 4)),
       ch("C", ("E", 3), ("G", 3), ("B", 3), ("D", 4)), ch("G", ("B", 3), ("D", 4), ("E", 4), ("A", 4))],
      [("A", 4), ("C", 5), ("D", 5), ("E", 5), ("G", 5)], seed=23)
track("city_lights", 84,
      [ch("D", ("F", 3), ("A", 3), ("C", 4), ("E", 4)), ch("G", ("F", 3), ("B", 3), ("D", 4), ("E", 4)),
       ch("C", ("E", 3), ("G", 3), ("B", 3), ("D", 4)), ch("A", ("G", 3), ("C", 4), ("E", 4), ("G", 4))],
      [("D", 5), ("E", 5), ("G", 5), ("A", 5), ("C", 6)], seed=37)
