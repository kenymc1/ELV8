"""Dark colour mockups for ELV8, the McEastlandAudio build-to-the-drop plugin.
Usage: python3 mock.py <split|fade|ember> <out.png>
Black like the rest of the family, with blue and orange accents.
Design units 1000 x 780, rendered at 2x."""
import math, sys, random, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import brand

S = 2
W, H = 1000, 780
FD = '/usr/share/fonts/opentype/inter/'
BLK = dict(bg=(11, 11, 14), panel=(19, 19, 24), panel2=(26, 26, 32), border=(46, 46, 56))
BLUE = [(0, (30, 96, 235)), (0.55, (48, 150, 255)), (1, (130, 205, 255))]
ORNG = [(0, (240, 84, 28)), (0.55, (255, 138, 36)), (1, (255, 190, 80))]
B2O = [(0, (36, 110, 245)), (0.35, (70, 170, 255)), (0.62, (255, 150, 60)), (1, (255, 96, 30))]
THEMES = {
    # 1: blue runs the build, orange owns the drop (GO, impact, drop marker)
    'split': dict(BLK, title='1  BLUE BUILD, ORANGE DROP', acc=(64, 156, 255), hi=(170, 215, 255), lo=(30, 96, 235),
                  grad=BLUE, drop=ORNG, hot=(255, 150, 50), curve=BLUE),
    # 2: one blue-to-orange gradient across everything, cool at the start, hot at the drop
    'fade':  dict(BLK, title='2  BLUE TO ORANGE', acc=(80, 166, 255), hi=(255, 200, 140), lo=(36, 110, 245),
                  grad=B2O, drop=ORNG, hot=(255, 150, 50), curve=B2O),
    # 3: orange leads, blue for the sweeps and motion
    'ember': dict(BLK, title='3  ORANGE LEAD, BLUE DETAIL', acc=(255, 140, 40), hi=(150, 205, 255), lo=(240, 84, 28),
                  grad=ORNG, drop=ORNG, hot=(110, 190, 255), curve=[(0, (40, 120, 250)), (0.6, (80, 175, 255)), (1, (255, 150, 50))],
                  blue_sections=True),
}
T = THEMES[sys.argv[1]]; OUT = sys.argv[2]
BG, PANEL, PANEL2, BORDER, ACC, HI, LO, GRAD, HOT, DROPG, CURVE = (T[k] for k in ('bg', 'panel', 'panel2', 'border', 'acc', 'hi', 'lo', 'grad', 'hot', 'drop', 'curve'))
BLUEACC = (64, 156, 255)
SECG = BLUE if T.get('blue_sections') else GRAD
SECACC = BLUEACC if T.get('blue_sections') else ACC
if sys.argv[1] == 'fade': SECG = BLUE; SECACC = BLUEACC
INK = (236, 238, 244); MUTED = (128, 136, 150); LAB = (176, 182, 196); TRACK = (44, 48, 60); KNOB = (34, 37, 46)
random.seed(8); np.random.seed(8)

def font(w, px): return ImageFont.truetype(FD + f'Inter-{w}.otf', int(px * S))
def dfont(w, px): return ImageFont.truetype(FD + f'InterDisplay-{w}.otf', int(px * S))
def R(*v): return tuple(int(round(x * S)) for x in v)
def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))
def ramp(stops, t):
    t = min(max(t, 0.0), 1.0)
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]; p1, c1 = stops[i + 1]
        if t <= p1: return lerp(c0, c1, (t - p0) / max(p1 - p0, 1e-9))
    return stops[-1][1]
def gimg(w, h, stops, horiz=True):
    w, h = max(w, 1), max(h, 1)
    arr = np.zeros((h, w, 4), np.uint8); arr[..., 3] = 255
    n = w if horiz else h
    line = np.array([ramp(stops, i / max(n - 1, 1)) for i in range(n)], np.uint8)
    if horiz: arr[:, :, :3] = line[None, :, :]
    else: arr[:, :, :3] = line[:, None, :]
    return Image.fromarray(arr, 'RGBA')

img = Image.new('RGBA', R(W, H), BG + (255,))
# faint glow behind the header, in the theme colour
gl = Image.new('RGBA', img.size, (0, 0, 0, 0))
ImageDraw.Draw(gl).ellipse(R(-120, -160, 520, 140), fill=LO + (38,))
img.alpha_composite(gl.filter(ImageFilter.GaussianBlur(70 * S)))

def D(): return ImageDraw.Draw(img)
def layer(): return Image.new('RGBA', img.size, (0, 0, 0, 0))
def shadow(box, r, rad=6, alpha=90, dy=2):
    l = layer(); x0, y0, x1, y1 = box
    ImageDraw.Draw(l).rounded_rectangle(R(x0, y0 + dy, x1, y1 + dy), radius=int(r * S), fill=(0, 0, 0, alpha))
    img.alpha_composite(l.filter(ImageFilter.GaussianBlur(rad * S)))
def rrect(box, r, fill=None, outline=None, width=1):
    D().rounded_rectangle(R(*box), radius=int(r * S), fill=fill, outline=outline, width=max(1, int(width * S)))
def arect(box, r, fill, outline=None):
    l = layer(); ImageDraw.Draw(l).rounded_rectangle(R(*box), radius=int(r * S), fill=fill, outline=outline, width=S)
    img.alpha_composite(l)
def grad_box(box, r, stops, horiz=True, alpha=255):
    x0, y0, x1, y1 = R(*box)
    g = gimg(x1 - x0, y1 - y0, stops, horiz)
    m = Image.new('L', g.size, 0); ImageDraw.Draw(m).rounded_rectangle((0, 0, g.size[0] - 1, g.size[1] - 1), radius=int(r * S), fill=alpha)
    img.paste(g, (x0, y0), m)
def text(xy, t, col, px, w='Bold', anchor='la', disp=False, sp=0):
    d = D(); f = dfont(w, px) if disp else font(w, px)
    if sp:
        x, y = xy
        tw = sum(d.textlength(ch, font=f) for ch in t) / S + sp * (len(t) - 1)
        if anchor[0] == 'm': x -= tw / 2
        elif anchor[0] == 'r': x -= tw
        for ch in t:
            d.text(R(x, y), ch, fill=col, font=f, anchor='l' + anchor[1]); x += d.textlength(ch, font=f) / S + sp
    else:
        d.text(R(*xy), t, fill=col, font=f, anchor=anchor)
def panel(box, r=9, fill=None, glow=False):
    shadow(box, r, 8, 110, 3)
    rrect(box, r, fill=(fill or PANEL) + (255,), outline=BORDER + (255,))
    if glow:
        x0, y0, x1, y1 = box
        grad_box((x0 + 1, y0 + 1, x1 - 1, y0 + 3), 1, GRAD)
def btn(box, t, on=False, px=9.5, r=5, ghost=False, stops=None):
    x0, y0, x1, y1 = box
    if on:
        shadow(box, r, 5, 120, 2); grad_box(box, r, stops or GRAD); col = (14, 14, 20)
    elif ghost:
        rrect(box, r, fill=PANEL2 + (255,), outline=ACC + (255,)); col = ACC
    else:
        rrect(box, r, fill=PANEL2 + (255,), outline=BORDER + (255,)); col = LAB
    text(((x0 + x1) / 2, (y0 + y1) / 2), t, col, px, 'Bold', 'mm')
def lock(cx, cy, locked, s=1.0):
    col = ACC if locked else (90, 96, 110)
    bw, bh = 8 * s, 6.5 * s
    d = D()
    rr = 2.6 * s
    shackle_y = cy - bh / 2 - rr * 0.2
    if locked:
        d.arc(R(cx - rr, shackle_y - rr * 1.6, cx + rr, shackle_y + rr * 0.8), 180, 360, fill=col + (255,), width=int(1.4 * s * S))
        d.line(R(cx - rr, shackle_y - rr * 0.4, cx - rr, shackle_y + 1), fill=col + (255,), width=int(1.4 * s * S))
        d.line(R(cx + rr, shackle_y - rr * 0.4, cx + rr, shackle_y + 1), fill=col + (255,), width=int(1.4 * s * S))
    else:
        d.arc(R(cx - rr + 3 * s, shackle_y - rr * 1.9, cx + rr + 3 * s, shackle_y + rr * 0.5), 180, 360, fill=col + (255,), width=int(1.4 * s * S))
        d.line(R(cx + rr + 3 * s, shackle_y - rr * 0.7, cx + rr + 3 * s, shackle_y - 0.5), fill=col + (255,), width=int(1.4 * s * S))
        d.line(R(cx - rr + 3 * s, shackle_y - rr * 0.7, cx - rr + 3 * s, shackle_y + 1), fill=col + (255,), width=int(1.4 * s * S))
    d.rounded_rectangle(R(cx - bw / 2, cy - bh / 2 + 1, cx + bw / 2, cy + bh / 2 + 1), radius=int(1.4 * s * S), fill=col + (255,))
def knob(c, rad, v, lab, val, big=False, bip=False, stops=None):
    cx, cy = c; a0, a1 = 135, 405
    shadow((cx - rad, cy - rad, cx + rad, cy + rad), rad, 5, 140, 3)
    d = D()
    tw = 4.5 if big else 3.2; rr = rad + (8 if big else 5.5)
    d.arc(R(cx - rr, cy - rr, cx + rr, cy + rr), a0, a1, fill=TRACK + (255,), width=int(tw * S))
    st = 270 if bip else a0
    av = a0 + (a1 - a0) * v
    lo_, hi_ = (min(st, av), max(st, av))
    steps = max(2, int((hi_ - lo_) / 2))
    for i in range(steps):
        s = lo_ + (hi_ - lo_) * i / steps; e = lo_ + (hi_ - lo_) * (i + 1) / steps + 0.6
        d.arc(R(cx - rr, cy - rr, cx + rr, cy + rr), s, e, fill=ramp(stops or GRAD, (s - a0) / (a1 - a0)) + (255,), width=int(tw * S))
    x0, y0, x1, y1 = R(cx - rad, cy - rad, cx + rad, cy + rad)
    g = gimg(x1 - x0, y1 - y0, [(0, (58, 62, 74)), (1, (26, 28, 36))], False)
    m = Image.new('L', g.size, 0); ImageDraw.Draw(m).ellipse((0, 0, g.size[0] - 1, g.size[1] - 1), fill=255)
    img.paste(g, (x0, y0), m)
    D().ellipse(R(cx - rad, cy - rad, cx + rad, cy + rad), outline=(70, 74, 88, 255), width=S)
    ang = math.radians(av); p0 = 0.3 * rad; p1 = 0.84 * rad
    D().line(R(cx + p0 * math.cos(ang), cy + p0 * math.sin(ang), cx + p1 * math.cos(ang), cy + p1 * math.sin(ang)),
             fill=(245, 245, 250, 255), width=int((3 if big else 2.2) * S))
    if lab: text((cx, cy - rr - (14 if big else 10)), lab, LAB, 9.5 if big else 8.5, 'Bold', 'mm', sp=0.8)
    if val: text((cx, cy + rr + (13 if big else 9)), val, INK, 11 if big else 9, 'Bold' if big else 'Medium', 'mm')
def hslider(x0, y, x1, v, stops=None):
    rrect((x0, y - 2, x1, y + 2), 2, fill=TRACK + (255,))
    xv = x0 + (x1 - x0) * v
    grad_box((x0, y - 2, xv, y + 2), 2, stops or GRAD)
    D().ellipse(R(xv - 5, y - 5, xv + 5, y + 5), fill=(240, 240, 246, 255), outline=ramp(stops or GRAD, 0.6) + (255,), width=S)
def head(xy, t, sub=None, dot=True, col=None):
    x, y = xy
    if dot: D().ellipse(R(x, y + 2, x + 6, y + 8), fill=(col or ACC) + (255,)); x += 11
    text((x, y), t, INK, 10, 'ExtraBold', 'la', sp=2.2)
    if sub: text((xy[0], y + 16), sub, MUTED, 8.2, 'Medium')
def chevron(cx, cy, col, s=1.0):
    D().polygon([R(cx - 3.5 * s, cy - 1.5 * s), R(cx + 3.5 * s, cy - 1.5 * s), R(cx, cy + 2.5 * s)], fill=col + (255,))
def dice(cx, cy, s, col):
    rrect((cx - s, cy - s, cx + s, cy + s), s * 0.3, fill=col + (255,))
    for dx, dy in [(-0.45, -0.45), (0.45, 0.45), (0, 0), (0.45, -0.45), (-0.45, 0.45)]:
        D().ellipse(R(cx + dx * s - 1.4, cy + dy * s - 1.4, cx + dx * s + 1.4, cy + dy * s + 1.4), fill=(14, 14, 20, 255))

# ================= header =================
# ELV8 wordmark: gradient letters with an upward arrow through the 8
f = dfont('Black', 50); d = D()
NAME = 'ELV8'
x0, y0 = 22, 8
l = layer(); ld = ImageDraw.Draw(l); ld.text(R(x0, y0 - 6), NAME, font=f, fill=(255, 255, 255, 255))
bb = l.getbbox()
g = gimg(bb[2] - bb[0], bb[3] - bb[1], [(0, GRAD[0][1]), (1, GRAD[-1][1])])
gl2 = layer(); gl2.paste(g, (bb[0], bb[1]))
mask = l.split()[3]; out = layer(); out.paste(gl2, (0, 0), mask)
sh = layer(); ImageDraw.Draw(sh).text(R(x0, y0 - 6), NAME, font=f, fill=ACC + (120,))
img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(9 * S))); img.alpha_composite(out)
tw = D().textlength(NAME, font=f) / S
# rising tick marks after the word, like a build climbing
for i in range(6):
    t = i / 5; bx = x0 + tw + 8 + i * 7; bh = 6 + t * 26
    grad_box((bx, 54 - bh, bx + 4, 54), 1.5, [(0, ramp(GRAD, t)), (1, ramp(GRAD, max(t - 0.3, 0)))], False)
text((x0 + 2, 64), 'ELEVATE', MUTED, 7.5, 'Bold', sp=4.2)

text((262, 18), 'BUILD-TO-THE-DROP ENGINE', INK, 10.5, 'ExtraBold', 'la', sp=2.4)
grad_box((262, 34, 360, 36), 1, GRAD)
text((262, 44), 'risers  +  sweeps  +  impacts  +  falls', MUTED, 8.8, 'Medium')

# BUILD / FALL mode switch
text((500, 8), 'MODE', MUTED, 7.5, 'Bold', sp=1.5)
rrect((500, 20, 640, 56), 9, fill=PANEL2 + (255,), outline=BORDER + (255,))
btn((503, 23, 570, 53), 'BUILD  ↑', True, 11, 7)
text((605, 38), 'FALL  ↓', LAB, 11, 'Bold', 'mm')
text((500, 61), 'fall = the build in reverse, out of a drop', MUTED, 7, 'Medium')

# tempo
text((676, 8), 'TEMPO', MUTED, 7.5, 'Bold', sp=1.5)
rrect((676, 20, 800, 56), 8, fill=PANEL2 + (255,), outline=BORDER + (255,))
D().ellipse(R(686, 28, 692, 34), fill=ACC + (255,))
text((698, 31), '140.0 BPM', INK, 12.5, 'Bold', 'lm'); text((686, 46), 'HOST  4/4', MUTED, 7.5, 'Bold', 'lm', sp=1)
knob((866, 38), 13, 0.5, '', ''); text((866, 8), 'INPUT', LAB, 7.5, 'Bold', 'ma', sp=1); text((866, 59), '0.0 dB', LAB, 7.5, 'Medium', 'ma')
knob((944, 38), 13, 0.55, '', ''); text((944, 8), 'OUTPUT', LAB, 7.5, 'Bold', 'ma', sp=1); text((944, 59), '+0.5 dB', LAB, 7.5, 'Medium', 'ma')

# ================= preset bar =================
y = 82
btn((16, y, 38, y + 26), '<')
rrect((44, y, 290, y + 26), 5, fill=PANEL2 + (255,), outline=BORDER + (255,))
text((54, y + 13), 'Festival Lift', INK, 11.5, 'Bold', 'lm')
arect((218, y + 6, 284, y + 20), 7, fill=ACC + (46,)); text((251, y + 13), 'EDM', ACC, 7.5, 'ExtraBold', 'mm', sp=1.4)
btn((296, y, 318, y + 26), '>'); btn((324, y, 370, y + 26), 'SAVE')
# randomise with lock
shadow((378, y, 478, y + 26), 5, 5, 120, 2); grad_box((378, y, 478, y + 26), 5, GRAD)
dice(392, y + 13, 6, (245, 245, 250)); text((440, y + 13), 'RANDOMISE', (14, 14, 20), 9, 'ExtraBold', 'mm')
lock(490, y + 13, True, 1.1); text((499, y + 13), 'locked parts stay put', MUTED, 7.8, 'Medium', 'lm')
text((620, y + 13), 'SNAPSHOTS', MUTED, 7.8, 'Bold', 'lm', sp=1.4)
for i, s in enumerate('ABCD'): btn((690 + i * 30, y, 716 + i * 30, y + 26), s, i == 0)
btn((812, y, 862, y + 26), 'MIDI', ghost=True)
btn((868, y, 920, y + 26), 'UNDO'); btn((926, y, 984, y + 26), 'REDO')

# ================= build timeline =================
bx = (16, 118, 984, 292)
panel(bx, 10, glow=True)
text((30, 130), 'BUILD TO THE DROP', ACC, 10, 'ExtraBold', sp=2.2)
text((186, 131), 'everything rides this curve, then lands on the drop', MUTED, 8.3, 'Medium')
# trigger + length controls
btn((520, 126, 556, 144), 'GO', True, 9, 9, stops=DROPG)
btn((560, 126, 600, 144), 'LOOP', False, 8.5, 9)
text((612, 135), 'LENGTH', MUTED, 7.8, 'Bold', 'lm', sp=1.2)
for i, s in enumerate(['1', '2', '4', '8', '16']):
    btn((660 + i * 24, 126, 681 + i * 24, 144), s, s == '4', 8.5, 4)
text((786, 135), 'BARS', MUTED, 7.8, 'Bold', 'lm', sp=1.2)
text((826, 135), 'CURVE', MUTED, 7.8, 'Bold', 'lm', sp=1.2)
rrect((868, 126, 970, 144), 4, fill=PANEL2 + (255,), outline=BORDER + (255,))
pts = [R(874 + t * 74, 140 - (t ** 2.2) * 10) for t in np.linspace(0, 1, 30)]
D().line(pts, fill=ACC + (255,), width=int(1.6 * S)); text((958, 135), 'EXP', LAB, 7, 'Bold', 'mm')

# lane area
gx0, gx1, gy0, gy1 = 30, 800, 154, 252
for b in range(5):
    x = gx0 + (gx1 - gx0) * b / 4
    D().line(R(x, gy0, x, gy1 + 30), fill=(48, 54, 66, 255), width=S)
    if b < 4: text((x + 4, gy0 + 1), f'{b + 1}', MUTED, 7.5, 'Bold')
for q in range(16):
    x = gx0 + (gx1 - gx0) * q / 16
    D().line(R(x, gy1 - 3, x, gy1), fill=(60, 66, 80, 255), width=S)
# track wave (dim)
n = 300; xs = np.linspace(gx0, gx1, n)
amp = (0.25 + 0.75 * np.abs(np.sin(np.linspace(0, 64, n)))) * np.random.uniform(0.4, 1, n) * 14
l = layer(); ld = ImageDraw.Draw(l)
for x, a in zip(xs, amp): ld.line(R(x, 206 - a, x, 206 + a), fill=(120, 126, 140, 60), width=S)
img.alpha_composite(l)
# curve + fill up to playhead
ph = 0.62
cx_ = np.linspace(0, 1, 200)
cy_ = cx_ ** 2.2
ptsc = [(gx0 + (gx1 - gx0) * t, gy1 - 6 - v * 80) for t, v in zip(cx_, cy_)]
upto = [p for t, p in zip(cx_, ptsc) if t <= ph]
fill_l = layer(); fd = ImageDraw.Draw(fill_l)
poly = [R(*p) for p in upto] + [R(upto[-1][0], gy1), R(gx0, gy1)]
fd.polygon(poly, fill=(255, 255, 255, 255))
gfill = gimg(*fill_l.size, CURVE)
gfill = Image.fromarray(np.dstack([np.array(gfill)[..., :3], (np.array(fill_l)[..., 3] * 0.55).astype(np.uint8)]), 'RGBA')
img.alpha_composite(gfill)
cl = layer(); cd = ImageDraw.Draw(cl)
for i in range(len(ptsc) - 1):
    cd.line([R(*ptsc[i]), R(*ptsc[i + 1])], fill=ramp(CURVE, i / len(ptsc)) + (255,), width=int(2.4 * S))
img.alpha_composite(cl.filter(ImageFilter.GaussianBlur(3 * S))); img.alpha_composite(cl)
# LFO wobble riding the curve (dotted)
for t in np.linspace(0.1, 0.98, 120):
    x = gx0 + (gx1 - gx0) * t; v = t ** 2.2
    yy = gy1 - 6 - v * 80 + math.sin(t * 2 * math.pi * 16) * (3 + 8 * t)
    D().ellipse(R(x - 0.8, yy - 0.8, x + 0.8, yy + 0.8), fill=HI + (150,))
# playhead
px_ = gx0 + (gx1 - gx0) * ph; py_ = gy1 - 6 - ph ** 2.2 * 80
D().line(R(px_, gy0, px_, gy1 + 28), fill=(240, 240, 248, 255), width=int(1.4 * S))
D().ellipse(R(px_ - 5, py_ - 5, px_ + 5, py_ + 5), fill=HOT + (255,), outline=(255, 255, 255, 255), width=S)
rrect((px_ + 6, gy0 + 2, px_ + 66, gy0 + 16), 4, fill=(20, 22, 30, 255), outline=BORDER + (255,))
text((px_ + 36, gy0 + 9), 'BAR 3.2  62%', INK, 7.5, 'Bold', 'mm')
# drop marker
dl = layer(); ImageDraw.Draw(dl).ellipse(R(gx1 - 16, gy1 - 101, gx1 + 16, gy1 - 69), fill=DROPG[1][1] + (140,)); img.alpha_composite(dl.filter(ImageFilter.GaussianBlur(6 * S)))
D().polygon([R(gx1, gy1 - 93), R(gx1 + 8, gy1 - 85), R(gx1, gy1 - 77), R(gx1 - 8, gy1 - 85)], fill=DROPG[1][1] + (255,))
text((gx1 + 4, gy1 - 64), 'DROP', DROPG[1][1], 8, 'ExtraBold', 'ra', sp=1.2)
text((gx1 + 4, gy1 - 52), 'IMPACT', MUTED, 7, 'Bold', 'ra', sp=1)
# layer start markers (3 lanes)
lanes = [('R1', 0.0, True), ('R2', 0.25, True), ('R3', 0.5, True), ('S1', 0.0, False), ('S2', 0.5, False), ('S3', 0.75, False)]
for i, (nm, st, riser) in enumerate(lanes):
    yy = gy1 + 6 + (i % 3) * 8 + (0 if riser else 0)
    xx0 = gx0 + (gx1 - gx0) * st
    if not riser: continue
    col = ramp(GRAD, 0.2 + 0.25 * i)
    arect((xx0 + 2, yy, gx1, yy + 5), 2.5, fill=col + (170,))
    text((xx0 + 6, yy + 2.5), nm, (14, 14, 20), 6, 'ExtraBold', 'lm')
text((gx0, gy1 + 34), 'layers start where you set them in the build', MUTED, 7, 'Medium')
# meters
for k, (lab, mx) in enumerate([('IN', 834), ('OUT', 912)]):
    for ch in range(2):
        x = mx + ch * 14; lvl = [0.62, 0.66, 0.78, 0.82][k * 2 + ch]
        for sgi in range(24):
            yy = 252 - sgi * 4.2
            on = sgi / 24 < lvl
            c = ramp(GRAD, sgi / 24) if on else (38, 42, 52)
            D().rectangle(R(x, yy - 3, x + 10, yy), fill=c + (255,))
    text((mx + 12, 262), lab, LAB, 7.8, 'Bold', 'ma', sp=1)
for v, yy in [('0', 152), ('-12', 190), ('-24', 222), ('-48', 248)]:
    text((882, yy), v, MUTED, 6.5, 'Medium', 'mm')

# ================= trigger strip =================
ty = 300
panel((16, ty, 984, ty + 44), 9)
text((30, ty + 22), 'TRIGGER', ACC, 9.5, 'ExtraBold', 'lm', sp=2)
for i, (s, on) in enumerate([('GO BUTTON', False), ('MIDI NOTE', False), ('SIDECHAIN', True)]):
    btn((112 + i * 92, ty + 11, 198 + i * 92, ty + 33), s, on, 8.5, 11)
text((400, ty + 22), 'KEY  /  PAD', MUTED, 7.8, 'Bold', 'lm', sp=1.2)
rrect((462, ty + 11, 520, ty + 33), 5, fill=PANEL2 + (255,), outline=BORDER + (255,)); text((491, ty + 22), 'C1', INK, 9.5, 'Bold', 'mm')
text((540, ty + 22), 'SIDECHAIN IN', MUTED, 7.8, 'Bold', 'lm', sp=1.2)
# little sidechain meter with threshold
rrect((616, ty + 17, 760, ty + 27), 3, fill=(14, 16, 22, 255), outline=BORDER + (255,))
for i in range(30):
    a = abs(math.sin(i * 0.9)) ** 3 * 8
    D().line(R(620 + i * 4.6, ty + 26 - a, 620 + i * 4.6, ty + 26), fill=LAB + (200,), width=S)
D().line(R(720, ty + 14, 720, ty + 30), fill=DROPG[1][1] + (255,), width=int(1.5 * S))
text((724, ty + 9), 'THRESH', MUTED, 6, 'Bold', 'lm')
text((776, ty + 22), 'kick fires the build', MUTED, 8, 'Medium', 'lm')
btn((892, ty + 11, 970, ty + 33), 'ON BAR', True, 8.5, 11)

# ================= middle row: risers / sweeps / motion =================
my0, my1 = 354, 586
cw = (968 - 2 * 10) / 3
cols_x = [16 + i * (cw + 10) for i in range(3)]

def layer_rows(x0, y0, names, starts, levels, locks, LG, LA):
    for i in range(3):
        yy = y0 + i * 40
        rrect((x0, yy, x0 + cw - 50, yy + 34), 6, fill=PANEL2 + (255,), outline=(LA if i == 0 else BORDER) + (255,))
        rrect((x0 + 6, yy + 6, x0 + 22, yy + 22), 4, fill=ramp(LG, 0.2 + 0.35 * i) + (255,))
        text((x0 + 14, yy + 14), str(i + 1), (14, 14, 20), 8.5, 'ExtraBold', 'mm')
        text((x0 + 30, yy + 14), names[i], INK, 9.5, 'Bold', 'lm')
        chevron(x0 + 140, yy + 14, LAB)
        text((x0 + cw - 92, yy + 14), 'START', MUTED, 6.5, 'Bold', 'rm', sp=0.8)
        rrect((x0 + cw - 88, yy + 6, x0 + cw - 56, yy + 22), 4, fill=(14, 16, 22, 255), outline=BORDER + (255,))
        text((x0 + cw - 72, yy + 14), starts[i], INK, 8, 'Bold', 'mm')
        text((x0 + 6, yy + 28), 'LVL', MUTED, 6.5, 'Bold', 'lm')
        hslider(x0 + 26, yy + 28, x0 + cw - 62, levels[i], LG)
        lock(x0 + cw - 39, yy + 17, locks[i], 1.05)

# RISERS
x0 = cols_x[0]
panel((x0, my0, x0 + cw, my1), glow=True)
head((x0 + 14, my0 + 14), 'RISERS', 'built in, locked to tempo, stack up to 3')
arect((x0 + cw - 70, my0 + 12, x0 + cw - 14, my0 + 26), 7, fill=ACC + (46,)); text((x0 + cw - 42, my0 + 19), '16 SOUNDS', ACC, 6.8, 'ExtraBold', 'mm', sp=0.6)
layer_rows(x0 + 14, my0 + 44, ['Noise Sweep', 'Snare Roll', 'Sub Rise'], ['BAR 1', 'BAR 2', 'BAR 3'], [0.8, 0.6, 0.7], [True, False, False], GRAD, ACC)
# library peek
text((x0 + 14, my0 + 172), 'LIBRARY', MUTED, 7.2, 'Bold', sp=1.2)
lib = ['Noise', 'Synth Saw', 'Tonal Swell', 'Rev Cymbal', 'Snare Roll', 'Sub Rise', 'Pitch Rise', 'Choir Air']
xx = x0 + 14; yy = my0 + 184
for nm in lib:
    w_ = D().textlength(nm, font=font('Bold', 7.5)) / S + 12
    if xx + w_ > x0 + cw - 14: xx = x0 + 14; yy += 19
    on = nm in ('Noise', 'Snare Roll', 'Sub Rise')
    arect((xx, yy, xx + w_, yy + 15), 7.5, fill=(ACC + (50,)) if on else (PANEL2 + (255,)), outline=(ACC if on else BORDER) + (255,))
    text((xx + w_ / 2, yy + 7.5), nm, ACC if on else LAB, 7.5, 'Bold', 'mm'); xx += w_ + 5
text((x0 + cw - 14, yy + 7.5), '+8 more', MUTED, 7.2, 'Medium', 'rm')

# SWEEPS
x0 = cols_x[1]
panel((x0, my0, x0 + cw, my1), glow=True)
head((x0 + 14, my0 + 14), 'SWEEPS', 'whooshes and air, stack up to 3', col=SECACC)
arect((x0 + cw - 70, my0 + 12, x0 + cw - 14, my0 + 26), 7, fill=SECACC + (46,)); text((x0 + cw - 42, my0 + 19), '12 SOUNDS', SECACC, 6.8, 'ExtraBold', 'mm', sp=0.6)
layer_rows(x0 + 14, my0 + 44, ['Airy Whoosh', 'White Noise', 'Downlifter'], ['BAR 1', 'BAR 3', 'DROP'], [0.65, 0.5, 0.75], [False, True, False], SECG, SECACC)
text((x0 + 14, my0 + 172), 'IMPACT ON THE DROP', MUTED, 7.2, 'Bold', sp=1.2)
for i, s in enumerate(['SUB BOOM', 'CRASH', 'GLITCH', 'NONE']):
    btn((x0 + 14 + i * 74, my0 + 184, x0 + 82 + i * 74, my0 + 202), s, i == 0, 8, 9, stops=DROPG)
text((x0 + 14, my0 + 216), 'TAIL', MUTED, 6.8, 'Bold', 'lm', sp=0.8)
hslider(x0 + 44, my0 + 216, x0 + cw - 36, 0.45)
lock(x0 + cw - 14, my0 + 216, False, 1.0)

# MOTION (filter, wash, pitch + LFO)
x0 = cols_x[2]
panel((x0, my0, x0 + cw, my1), glow=True)
head((x0 + 14, my0 + 14), 'TRACK MOTION', 'what the build does to your track', col=SECACC)
for i, (lab, v, val, bip) in enumerate([('FILTER', 0.78, 'HP 78%', False), ('WASH', 0.55, '55%', False), ('PITCH', 0.68, '+7 st', False)]):
    knob((x0 + 46 + i * 98, my0 + 84), 19, v, lab, val, stops=SECG)
lock(x0 + cw - 16, my0 + 18, True, 1.0)
rrect((x0 + 14, my0 + 132, x0 + cw - 14, my0 + 222), 7, fill=PANEL2 + (255,), outline=BORDER + (255,))
text((x0 + 24, my0 + 144), 'LFO', SECACC, 8.5, 'ExtraBold', 'lm', sp=1.6)
text((x0 + 52, my0 + 144), 'tempo-synced wobble on the sweeps', MUTED, 7.5, 'Medium', 'lm')
for i, s in enumerate(['1/4', '1/8', '1/16', '1/32']):
    btn((x0 + 24 + i * 40, my0 + 156, x0 + 60 + i * 40, my0 + 172), s, s == '1/16', 8, 4, stops=SECG)
for i, s in enumerate(['SINE', 'SQR', 'SAW']):
    btn((x0 + 24 + i * 42, my0 + 180, x0 + 62 + i * 42, my0 + 196), s, i == 0, 7.5, 4, stops=SECG)
# lfo picture
lx0, lx1, ly = x0 + 190, x0 + cw - 70, my0 + 186
pts = []
for t in np.linspace(0, 1, 80):
    a = (0.25 + 0.75 * t) * 11
    pts.append(R(lx0 + (lx1 - lx0) * t, ly - math.sin(t * 2 * math.pi * 4) * a))
D().line(pts, fill=SECACC + (255,), width=int(1.6 * S))
text((x0 + 24, my0 + 210), 'DEPTH', MUTED, 6.8, 'Bold', 'lm', sp=0.8)
hslider(x0 + 58, my0 + 210, x0 + cw - 70, 0.6, SECG)
knob((x0 + cw - 40, my0 + 188), 12, 0.7, '', 'RISE', stops=SECG)
text((x0 + cw - 40, my0 + 158), 'GROWS', MUTED, 6.5, 'Bold', 'mm', sp=0.6)

# ================= bottom row: launch + controller =================
by0, by1 = 596, 728
panel((16, by0, 560, by1), glow=True)
text((30, by0 + 16), 'LAUNCH', INK, 10, 'ExtraBold', sp=2.2)
text((30, by0 + 32), 'tap it live, play C1, or let the kick fire it', MUTED, 8, 'Medium')
# big GO pad
pad = (30, by0 + 46, 330, by1 - 14)
l = layer(); ImageDraw.Draw(l).rounded_rectangle(R(*pad), radius=10 * S, fill=DROPG[1][1] + (130,))
img.alpha_composite(l.filter(ImageFilter.GaussianBlur(10 * S)))
grad_box(pad, 10, DROPG)
text(((pad[0] + pad[2]) / 2, (pad[1] + pad[3]) / 2 - 2), 'GO', (14, 14, 20), 26, 'Black', 'mm', disp=True)
text(((pad[0] + pad[2]) / 2, pad[3] - 10), 'STARTS ON THE NEXT BAR', (14, 14, 20), 7, 'ExtraBold', 'mm', sp=1)
text((348, by0 + 58), 'Drop lands 4 bars later,', LAB, 8.5, 'Medium')
text((348, by0 + 71), 'in time with your song.', LAB, 8.5, 'Medium')
btn((348, by0 + 88, 410, by0 + 108), 'TAILS', True, 8.5, 9)
btn((416, by0 + 88, 478, by0 + 108), 'LOOP', False, 8.5, 9)
knob((516, by0 + 76), 20, 1.0, 'MIX', '100%')

# controller panel
panel((570, by0, 984, by1), glow=True)
text((584, by0 + 16), 'CONTROLLER', INK, 10, 'ExtraBold', sp=2.2)
text((584, by0 + 32), '8 key controls land on any keyboard’s knobs', MUTED, 8, 'Medium')
btn((900, by0 + 12, 970, by0 + 30), 'MIDI LEARN', ghost=True, px=7.5, r=9)
ctl = [('LENGTH', 0.5), ('RISER', 0.8), ('SWEEP', 0.65), ('FILTER', 0.78), ('WASH', 0.55), ('PITCH', 0.68), ('LFO', 0.6), ('MIX', 1.0)]
for i, (nm, v) in enumerate(ctl):
    cx = 604 + i * 47; cy = by0 + 74
    knob((cx, cy), 12, v, '', '')
    arect((cx - 6, cy - 32, cx + 6, cy - 21), 3, fill=ACC + (60,)); text((cx, cy - 26.5), str(i + 1), ACC, 7, 'ExtraBold', 'mm')
    text((cx, cy + 27), nm, LAB, 6.8, 'Bold', 'mm', sp=0.3)
text((584, by1 - 14), 'GO on key C1  ·  right-click any control to learn', MUTED, 7.5, 'Medium', 'lm')

# ================= footer =================
rrect((16, 738, 984, 758), 6, fill=PANEL + (255,), outline=BORDER + (255,))
D().ellipse(R(28, 745, 34, 751), fill=ACC + (255,))
text((42, 748), 'Pick risers and sweeps, set where each one starts, then hit GO. Everything lands on the drop.', LAB, 8, 'Medium', 'lm')
brand.draw(img, W / 2, 771, 7.5, (245, 245, 250), (190, 194, 206), 'bars', [(0, ACC), (1, LO)], S)
# label in corner (mockup only)
text((984, 771), T['title'], MUTED, 6.5, 'Bold', 'rm', sp=1.2)

img.convert('RGB').save(OUT); print('saved', OUT)
