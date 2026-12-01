# Draws the ELV8 app icon: Resources/icon/ELV8-icon-1024.png, ELV8-icon-256.png and Resources/icon/ELV8.ico.
# Usage: python3 tools/make_icon.py   (run from the project folder)
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
S = 1024
FONT = "Resources/fonts/InterDisplay-Black.otf"
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))

# rounded-square tile (macOS icon grid: 824 px tile, centred), near-black with a warm glow
tile = 824; off = (S - tile) // 2; rad = 185
mask = Image.new("L", (S, S), 0)
ImageDraw.Draw(mask).rounded_rectangle([off, off, off + tile, off + tile], rad, fill=255)
bg = Image.new("RGBA", (S, S))
d = ImageDraw.Draw(bg)
for y in range(S):
    t = y / S
    d.line([(0, y), (S, y)], fill=(int(24 - 12 * t), int(20 - 9 * t), int(22 - 8 * t), 255))
warm = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(warm).ellipse([150, 120, 880, 640], fill=(240, 84, 28, 70))
warm = warm.filter(ImageFilter.GaussianBlur(120))
bg.alpha_composite(warm)
sh = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(sh).rounded_rectangle([off, off + 14, off + tile, off + tile + 14], rad, fill=(0, 0, 0, 150))
sh = sh.filter(ImageFilter.GaussianBlur(18))
img.alpha_composite(sh)
img.paste(bg, (0, 0), mask)
rim = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(rim).rounded_rectangle([off + 3, off + 3, off + tile - 3, off + tile - 3], rad - 3, outline=(255, 140, 40, 90), width=5)
img.alpha_composite(rim)

# the wordmark, orange gradient
font = ImageFont.truetype(FONT, 300)
txt = "ELV8"
word = Image.new("L", (S, S), 0)
wd = ImageDraw.Draw(word)
bb = wd.textbbox((0, 0), txt, font=font)
tw, th = bb[2] - bb[0], bb[3] - bb[1]
wx, wy = (S - tw) // 2 - bb[0], 300 - bb[1]
wd.text((wx, wy), txt, font=font, fill=255)
box = word.getbbox(); top, bot = box[1], box[3]
grad = Image.new("RGBA", (S, S))
gd = ImageDraw.Draw(grad)
for x in range(S):
    t = min(1, max(0, (x - box[0]) / max(1, box[2] - box[0])))
    a, b = (240, 84, 28), (255, 190, 80)
    gd.line([(x, 0), (x, S)], fill=tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3)) + (255,))
glow = Image.new("RGBA", (S, S), (255, 120, 30, 0)); glow.putalpha(word.point(lambda v: int(v * 0.5)).filter(ImageFilter.GaussianBlur(28)))
img.alpha_composite(glow)
layer = grad.copy(); layer.putalpha(ImageChops.multiply(word, mask))
img.alpha_composite(layer)

# rising level bars under it, and a blue build curve sweeping up into a drop diamond
bars = Image.new("RGBA", (S, S), (0, 0, 0, 0))
bd = ImageDraw.Draw(bars)
n = 9; x0 = 232; x1 = 792; bw = 40; base = 770
for i in range(n):
    h = 40 + 150 * (i / (n - 1)) ** 1.6
    x = x0 + (x1 - x0 - bw) * i / (n - 1)
    t = i / (n - 1)
    c = (int(240 + 15 * t), int(84 + 106 * t), int(28 + 52 * t), 255)
    bd.rounded_rectangle([x, base - h, x + bw, base], 10, fill=c)
img.alpha_composite(bars)
curve = Image.new("RGBA", (S, S), (0, 0, 0, 0))
cd = ImageDraw.Draw(curve)
pts = [(200 + 600 * u, 790 - 230 * (u ** 2.2)) for u in [i / 60 for i in range(61)]]
cd.line(pts, fill=(64, 156, 255, 255), width=14, joint="curve")
cglow = curve.filter(ImageFilter.GaussianBlur(10))
img.alpha_composite(cglow); img.alpha_composite(curve)
dx, dy = pts[-1]
dia = Image.new("RGBA", (S, S), (0, 0, 0, 0))
ImageDraw.Draw(dia).polygon([(dx, dy - 34), (dx + 34, dy), (dx, dy + 34), (dx - 34, dy)], fill=(255, 150, 50, 255))
img.alpha_composite(dia.filter(ImageFilter.GaussianBlur(14)))
img.alpha_composite(dia)

img.save("Resources/icon/ELV8-icon-1024.png")
img.resize((256, 256), Image.LANCZOS).save("Resources/icon/ELV8-icon-256.png")
img.save("Resources/icon/ELV8.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
print("saved the ELV8 icons")
