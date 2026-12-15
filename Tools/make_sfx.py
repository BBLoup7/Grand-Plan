# Generates the original UI sound effects in Content/Sfx (22.05 kHz mono 16-bit WAV).
import math, random, struct, wave, sys, os
R = 22050
out = sys.argv[1]
random.seed(7)

def env(i, n, a=0.005, rel=0.3):
    t = i / R; dur = n / R
    at = min(1.0, t / a) if a > 0 else 1.0
    return at * math.exp(-t / max(1e-4, rel * dur))

def tone(f, dur, vol=0.5, rel=0.35, harm=(1.0, 0.3, 0.12), bend=0.0):
    n = int(dur * R); s = []
    ph = 0.0
    for i in range(n):
        ff = f * (1.0 + bend * i / n)
        ph += 2 * math.pi * ff / R
        v = sum(h * math.sin(ph * (k + 1)) for k, h in enumerate(harm))
        s.append(vol * env(i, n, rel=rel) * v / sum(harm))
    return s

def mix(*parts):
    n = max(off + len(p) for off, p in parts)
    o = [0.0] * n
    for off, p in parts:
        for i, v in enumerate(p): o[off + i] += v
    return o

def noise(dur, vol=0.3, rel=0.2):
    n = int(dur * R)
    return [vol * env(i, n, a=0.001, rel=rel) * (random.random() * 2 - 1) for i in range(n)]

def save(name, s):
    peak = max(1e-6, max(abs(v) for v in s))
    g = 0.85 / peak if peak > 0.85 else 1.0
    with wave.open(os.path.join(out, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(R)
        w.writeframes(b"".join(struct.pack("<h", int(max(-1, min(1, v * g)) * 32000)) for v in s))

ms = lambda t: int(t * R)
save("click", mix((0, tone(1800, 0.04, 0.4, rel=0.15, harm=(1.0,))), (0, noise(0.015, 0.15, 0.1))))
save("cash", mix((0, noise(0.06, 0.35, 0.2)), (ms(0.05), tone(2093, 0.5, 0.5, rel=0.4, harm=(1, .5, .25, .1))), (ms(0.12), tone(2637, 0.6, 0.45, rel=0.45, harm=(1, .5, .25, .1)))))
save("hire", mix((0, tone(523, 0.25, 0.45)), (ms(0.11), tone(659, 0.25, 0.45)), (ms(0.22), tone(784, 0.5, 0.5, rel=0.5))))
save("error", mix((0, tone(180, 0.12, 0.5, harm=(1, .6, .4, .3))), (ms(0.15), tone(150, 0.18, 0.5, harm=(1, .6, .4, .3)))))
save("sale", mix((0, tone(1318, 0.18, 0.4)), (ms(0.08), tone(1760, 0.3, 0.4)), (ms(0.16), tone(2349, 0.5, 0.35, rel=0.5))))
save("bankrupt", mix((0, tone(392, 0.45, 0.5, harm=(1, .5, .35, .2), bend=-0.03)), (ms(0.45), tone(370, 0.45, 0.5, harm=(1, .5, .35, .2), bend=-0.03)),
                     (ms(0.9), tone(349, 0.45, 0.5, harm=(1, .5, .35, .2), bend=-0.03)), (ms(1.35), tone(330, 1.2, 0.55, rel=0.6, harm=(1, .5, .35, .2), bend=-0.06))))
save("open", mix((0, tone(784, 0.2, 0.4)), (ms(0.1), tone(988, 0.2, 0.4)), (ms(0.2), tone(1175, 0.2, 0.4)), (ms(0.3), tone(1568, 0.6, 0.45, rel=0.5))))
