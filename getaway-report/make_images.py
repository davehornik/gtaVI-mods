# Draws the neon signs, with Rage from ../afk-screen, and the stars: python make_images.py
import math, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
here = os.path.dirname(os.path.abspath(__file__)); out = os.path.join(here, "assets", "getaway_report")
RAGE = os.path.join(here, "..", "afk-screen", "assets", "afk_screen", "own", "RAGE.TTF")
K = 2; W, H = 600 * K, 230 * K  # 600 x 230 on a screen 1080 high, the baseline at 150
f = ImageFont.truetype(RAGE, 100 * K)
for name, words in (("escaped", "Lost 'em"), ("off", "Heat's off"), ("wasted", "Wasted"), ("busted", "Busted")):
    m = Image.new("L", (W, H)); ImageDraw.Draw(m).text((60 * K, 150 * K), words, font=f, fill=255, anchor="ls")
    im = Image.new("RGBA", (W, H), (255, 45, 140, 0))
    for r, c, s in ((20, (255, 45, 140), .85), (8, (255, 45, 140), 1), (2.5, (255, 122, 184), 1), (0, (255, 240, 247), 1)):
        g = Image.new("RGBA", (W, H), c + (0,)); g.putalpha((m.filter(ImageFilter.GaussianBlur(r * K)) if r else m).point(lambda v: round(v * s))); im = Image.alpha_composite(im, g)
    a = im.getchannel("A"); rgb = Image.composite(im.convert("RGB"), Image.new("RGB", (W, H), (255, 45, 140)), a.point(lambda v: 255 if v else 0)); rgb.putalpha(a)
    edge = max(a.crop(b).getextrema()[1] for b in ((0, 0, W, 1), (0, H - 1, W, H), (0, 0, 1, H), (W - 1, 0, W, H)))
    rgb.save(os.path.join(out, "own", name + ".png")); print(name, m.getbbox(), "edge (should be 0):", edge)
N, Q = 96, 8
def star(r): return [((.5 + r * (1 if i % 2 == 0 else .45) * math.sin(i * math.pi / 5)) * N * Q, (.53 - r * (1 if i % 2 == 0 else .45) * math.cos(i * math.pi / 5)) * N * Q) for i in range(10)]
for name, inner in (("star", 0), ("star-off", .33)):
    m = Image.new("L", (N * Q, N * Q)); d = ImageDraw.Draw(m); d.polygon(star(.46), fill=255)
    if inner: d.polygon(star(inner), fill=0)
    im = Image.new("RGBA", (N, N), (255, 255, 255, 0)); im.putalpha(m.resize((N, N), Image.LANCZOS)); im.save(os.path.join(out, name + ".png"))
