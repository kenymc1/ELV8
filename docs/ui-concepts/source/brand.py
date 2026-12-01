"""McEastlandAudio wordmark: 'McEastland' bold + 'Audio' light, one word, meters on each side.
draw(img, cx, cy, h, ink, ink2, style, cols, S)  h = cap height-ish in design units.
style: 'bars' (mirrored level bars) or 'led' (segmented meters).
Run directly to render the standalone sheet: python3 brand.py <out.png>"""
import sys
from PIL import Image, ImageDraw, ImageFont

FD = '/usr/share/fonts/opentype/inter/'
BAR_H = [0.42, 0.7, 0.55, 0.92, 0.66, 1.0, 0.8]       # nearest the word first? no: outermost first
LED_N = [1, 2, 2, 3, 2, 4, 3]

def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
def ramp(stops, t):
    t = min(max(t, 0.0), 1.0)
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]; p1, c1 = stops[i + 1]
        if t <= p1: return lerp(c0, c1, (t - p0) / max(p1 - p0, 1e-9))
    return stops[-1][1]

def draw(img, cx, cy, h, ink, ink2, style, cols, S=2, bars=7):
    d = ImageDraw.Draw(img)
    fb = ImageFont.truetype(FD + 'Inter-ExtraBold.otf', int(h * 1.38 * S))
    fl = ImageFont.truetype(FD + 'Inter-Light.otf', int(h * 1.38 * S))
    w1 = d.textlength('McEastland', font=fb) / S; w2 = d.textlength('Audio', font=fl) / S
    tw = w1 + w2; x = cx - tw / 2
    d.text((x * S, cy * S), 'McEastland', font=fb, fill=ink, anchor='lm')
    d.text(((x + w1) * S, cy * S), 'Audio', font=fl, fill=ink2, anchor='lm')
    bw = h * 0.22; gap = h * 0.2; pad = h * 0.55; mh = h * 1.15
    hs = BAR_H[-bars:]
    for side in (-1, 1):
        for i in range(bars):
            # i = 0 nearest the word, bars shrink as they move outward
            k = bars - 1 - i
            hh = hs[k] * mh * (1 - 0.06 * i)
            xc = (cx - tw / 2 - pad - i * (bw + gap) - bw / 2) if side < 0 else (cx + tw / 2 + pad + i * (bw + gap) + bw / 2)
            fade = 1 - 0.09 * i
            if style == 'bars':
                X0, X1 = int((xc - bw / 2) * S), int((xc + bw / 2) * S)
                Y0, Y1 = int((cy - hh / 2) * S), int((cy + hh / 2) * S)
                for yy in range(Y0, Y1):
                    t = abs(yy / S - cy) / (mh / 2)
                    c = lerp(ramp(cols, t), cols[0][1], 1 - fade)
                    d.line((X0, yy, X1 - 1, yy), fill=c + (255,))
            else:
                segs = LED_N[-bars:][k]; sh = mh / 2 / 4.2
                for j in range(segs):
                    t = j / 3
                    c = ramp(cols, t)
                    for sgn in (-1, 1):
                        yc = cy + sgn * (j * sh * 1.0 + sh * 0.5)
                        d.rounded_rectangle(((xc - bw / 2) * S, (yc - sh * 0.36) * S, (xc + bw / 2) * S, (yc + sh * 0.36) * S),
                                            radius=max(1, int(sh * 0.15 * S)), fill=c + (int(255 * fade),))
    return tw + 2 * (pad + bars * (bw + gap))

if __name__ == '__main__':
    S = 2; W, H = 1000, 640
    img = Image.new('RGBA', (W * S, H * S), (255, 255, 255, 255)); d = ImageDraw.Draw(img)
    dark = (16, 16, 20); light = (246, 246, 248)
    meter = [(0, (60, 214, 120)), (0.62, (246, 210, 60)), (1, (255, 72, 72))]
    mono_w = [(0, (255, 255, 255)), (1, (180, 180, 190))]
    mono_k = [(0, (40, 44, 52)), (1, (150, 154, 166))]
    rows = [('A  Level bars, classic meter colours', 'bars', meter),
            ('B  LED meters, classic meter colours', 'led', meter),
            ('C  Level bars, one colour', 'bars', None)]
    lab = ImageFont.truetype(FD + 'Inter-Bold.otf', 11 * S)
    for r, (title, style, cols) in enumerate(rows):
        y0 = 20 + r * 205
        d.rectangle((0, y0 * S, W // 2 * S, (y0 + 190) * S), fill=dark + (255,))
        d.rectangle((W // 2 * S, y0 * S, W * S, (y0 + 190) * S), fill=light + (255,))
        d.text((16 * S, (y0 + 12) * S), title + '  (on dark)', font=lab, fill=(150, 150, 160))
        d.text(((W // 2 + 16) * S, (y0 + 12) * S), title + '  (on light)', font=lab, fill=(120, 120, 130))
        draw(img, W / 4, y0 + 105, 22, (255, 255, 255), (205, 205, 214), style, cols or mono_w, S)
        draw(img, 3 * W / 4, y0 + 105, 22, (24, 26, 32), (92, 96, 108), style, cols or mono_k, S)
    img.convert('RGB').save(sys.argv[1]); print('saved', sys.argv[1])
