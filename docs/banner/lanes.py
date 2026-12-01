# One MIDI track fanning out into 8 lanes, each a stepped melody on its own channel; one ink colour stippled on kraft
# paper, in the style of Drum Mode's banner (its docs/banner/water.py), with a routing diagram for the digital layer.
import math, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
rng = np.random.default_rng(23)
K = 2; W, H = 1600 * K, 520 * K
KRAFT = np.array([196, 156, 110], np.float32); INK = np.array([30, 24, 20], np.float32)
Y, X = np.mgrid[0:H, 0:W].astype(np.float32) / K

def fbm(scale, octaves=5, seed=0):
    r = np.random.default_rng(seed); out = np.zeros((H, W), np.float32); amp = 1.0; tot = 0
    for o in range(octaves):
        n = r.random((int(H / scale) + 2, int(W / scale) + 2)).astype(np.float32)
        img = Image.fromarray((n * 255).astype(np.uint8)).resize((W, H), Image.BICUBIC)
        out += amp * np.asarray(img, np.float32) / 255; tot += amp; amp *= 0.5; scale /= 2
    return out / tot
def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)

# ---- the dark mass: on the right, fading out under the title ----
n = fbm(260 * K, 5, 4)
lean = smooth(600, 1000, X) * (0.8 + 0.2 * smooth(520, 0, Y))
mass = smooth(0.42, 0.62, n * 0.55 + lean * 0.62)
cloud = fbm(70 * K, 4, 12)                 # cloudy light inside the mass, as Drum Mode's water

# ---- 8 lanes: from one source, fanning out, each a run of notes at stepped heights ----
SX, SY = 760.0, 262.0                       # the track: where the lanes start
STEP = 38.0                                 # a step's width at the far end
targets = np.linspace(46, 474, 8)
noise = fbm(90 * K, 3, 7)
L = np.zeros((H, W), np.float32)
for i, ty in enumerate(targets):
    r = np.random.default_rng(100 + i)
    nsteps = 40
    pitch = np.cumsum(r.choice([-2, -1, 0, 0, 1, 2], nsteps)) * 4.2       # a melody: small steps up and down
    pitch -= pitch.mean()
    rest = r.random(nsteps) < (0.22 + 0.04 * (i % 3))                    # rests: gaps in the lane
    length = r.choice([0.45, 0.7, 0.9, 0.9], nsteps)                       # note length within its step
    u = np.clip((X - SX) / (1600 - SX), 0, 1)                             # 0 at the source, 1 at the edge
    fan = SY + (ty - SY) * (1 - (1 - u) ** 2.2)                            # the lane's centre line, fanning out
    s = (X - SX) / STEP * (0.55 + 0.45 * u)                               # steps get wider as the lanes spread
    k = np.clip(np.floor(s).astype(int), 0, nsteps - 1)
    frac = s - np.floor(s)
    yc = fan + pitch[k] * u ** 0.7                                        # stepped heights, flat near the source
    vel = r.uniform(0.75, 1.0, nsteps)
    thick = (2.0 + 3.8 * u) * vel[k]
    # a note as a capsule: rounded ends inside its step, the edge roughened by the noise
    stepw = STEP / (0.55 + 0.45 * u)
    cxn = (frac - length[k] / 2) * stepw                                  # px from the note's middle, along x
    half = np.maximum(length[k] * stepw / 2 - thick, 0)
    dx = np.maximum(np.abs(cxn) - half, 0)
    dist = np.hypot(dx, Y - yc) + (noise - 0.5) * 3.2
    on = (~rest[k]) & (X > SX + 6)
    fade = smooth(SX, SX + 120, X)
    L = np.maximum(L, on * smooth(thick + 1.2, thick - 0.6, dist) * fade)
    G = on * np.exp(-np.maximum(dist - thick, 0) / (5 + 7 * u)) * fade   # a faint glow round each note
    L = np.maximum(L, 0.28 * G * (0.6 + 0.8 * cloud))
    # a faint guide under each lane: where it runs when it rests
    L = np.maximum(L, 0.22 * smooth(1.4, 0.2, np.abs(Y - fan)) * smooth(SX + 40, SX + 260, X))
# the source: a bright knot where the lanes leave the track
d0 = np.hypot(X - SX, Y - SY)
L = np.maximum(L, smooth(18, 6, d0))

ink = mass * (0.84 + 0.12 * smooth(0.35, 0.75, cloud)) * (1 - 0.94 * L)   # light lanes on the cloudy dark mass
ink += (1 - mass) * 0.6 * L * smooth(660, 860, X)      # darker lanes where the mass thins out
ink += (1 - mass) * 0.06 * fbm(40 * K, 3, 5)

# ---- the digital layer: a routing diagram (dashed guides, channel ticks, a step grid), drawn as an inversion ----
dg = Image.new('L', (W, H), 0); dd = ImageDraw.Draw(dg)
def dashed(p0, p1, dash, gap, width, fill=255):
    x0, y0 = p0; x1, y1 = p1; ln = math.hypot(x1 - x0, y1 - y0); t = 0.0
    while t < ln:
        a, b = t / ln, min(t + dash, ln) / ln
        dd.line(((x0 + (x1 - x0) * a) * K, (y0 + (y1 - y0) * a) * K, (x0 + (x1 - x0) * b) * K, (y0 + (y1 - y0) * b) * K),
                fill=fill, width=max(1, int(width * K)))
        t += dash + gap
dashed((600, SY), (SX - 26, SY), 6, 5, 1.3)              # the track coming in
for ty in targets:                                       # each lane's port at the right edge
    dd.line((1568 * K, ty * K, 1584 * K, ty * K), fill=255, width=int(1.4 * K))
    dd.rectangle((1586 * K, (ty - 3) * K, 1592 * K, (ty + 3) * K), outline=255, width=int(1 * K))
for xg in np.arange(1000, 1560, 76):                     # the step grid: ticks along top and bottom
    dd.line((xg * K, 12 * K, xg * K, 22 * K), fill=255, width=int(1 * K))
    dd.line((xg * K, 498 * K, xg * K, 508 * K), fill=255, width=int(1 * K))
dashed((980, 17), (1560, 17), 3, 4, 1, 150); dashed((980, 503), (1560, 503), 3, 4, 1, 150)
rr = 34                                                  # rings round the source
for k in range(48):
    if k % 3 == 2: continue
    a0, a1 = 360 * k / 48, 360 * (k + 0.55) / 48
    dd.arc(((SX - rr) * K, (SY - rr) * K, (SX + rr) * K, (SY + rr) * K), a0, a1, fill=255, width=int(1.4 * K))
dd.ellipse(((SX - 60) * K, (SY - 60) * K, (SX + 60) * K, (SY + 60) * K), outline=110, width=int(1 * K))
dg = np.asarray(dg, np.float32) / 255
ink = np.abs(ink - dg)
st = Image.new('L', (W, H), 0); s2 = ImageDraw.Draw(st)  # sparkle
for _ in range(22):
    x, y = rng.uniform(820, 1560) * K, rng.uniform(30, 490) * K; s = rng.uniform(2, 5) * K
    s2.line((x - s, y, x + s, y), fill=255, width=int(1.1 * K)); s2.line((x, y - s, x, y + s), fill=255, width=int(1.1 * K))
ink = np.clip(ink - np.asarray(st, np.float32) / 255 * mass, 0, 1)

# ---- type, as Drum Mode's ----
F = '/usr/share/fonts/opentype/inter/'
tm = Image.new('L', (W, H), 0); td = ImageDraw.Draw(tm)
def tracked(x, y, t, f, track, fill=255):
    for c in t:
        td.text((x, y), c, font=f, fill=fill); x += td.textlength(c, font=f) + track * K
    return x
ft = ImageFont.truetype(F + 'Inter-ExtraBold.otf', 132 * K)
tracked(76 * K, 108 * K, 'Multi', ft, -4.5); tracked(76 * K, 228 * K, 'track', ft, -4.5)
fl = ImageFont.truetype(F + 'Inter-SemiBold.otf', 14 * K)
tracked(80 * K, 84 * K, 'DIGITONE MK1 · OS 1.44 · ELEKLOADER MOD', fl, 2.8)
fs = ImageFont.truetype(F + 'Inter-SemiBold.otf', 15 * K)
x = 80 * K
for p in ('8 LANES PER MIDI TRACK', '/', 'A CHANNEL PER LANE'):
    x = tracked(x, 404 * K, p, fs, 2.4, 255 if p != '/' else 120) + 26 * K
# the digital touch under the title: 4 lanes of 16 steps, a mark at each lane's notes, at their own heights
marks = [(0, 4, 8, 12), (2, 6, 7, 10, 14), (0, 3, 11), (5, 8, 9, 13, 15)]
for lane, steps in enumerate(marks):
    for s in range(16):
        x0 = 80 * K + s * 15 * K + (s // 4) * 8 * K; y0 = (440 + lane * 6) * K
        if s in steps:
            td.rectangle((x0, y0, x0 + 9 * K, y0 + 3 * K), fill=255)
        elif lane == 3:
            td.rectangle((x0, y0 + 2 * K, x0 + 9 * K, y0 + 3 * K), fill=90)
tm = np.asarray(tm, np.float32) / 255
ink = np.maximum(ink, tm * 0.96)

# ---- stipple ----
grain = rng.random((H, W)).astype(np.float32)
coarse = np.asarray(Image.fromarray((rng.random((H // 2, W // 2)) * 255).astype(np.uint8)).resize((W, H), Image.NEAREST), np.float32) / 255
g = grain * 0.6 + coarse * 0.4
dots = (g < np.power(np.clip(ink, 0, 1), 1.15)).astype(np.float32)
dots = np.asarray(Image.fromarray((dots * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.45)), np.float32) / 255
paper = KRAFT * (0.94 + 0.08 * fbm(120 * K, 4, 9))[..., None] + (rng.random((H, W, 1)) * 10 - 5)
img = paper * (1 - dots[..., None]) + INK * dots[..., None]
out = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).convert('RGB')
out.resize((2400, 780), Image.LANCZOS).save('multitrack-banner.jpg', quality=90)
print('ok')
