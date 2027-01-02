# The soft spot of light for the glow: white, alpha is a Gaussian, the edge of the picture is at 3.2 sigma.
import math, os
from PIL import Image
N = 128; e = math.exp(-3.2 ** 2 / 2)
px = [round(255 * max(0, (math.exp(-(((x + .5) / N * 2 - 1) ** 2 + ((y + .5) / N * 2 - 1) ** 2) * 3.2 ** 2 / 2) - e) / (1 - e))) for y in range(N) for x in range(N)]
a = Image.new("L", (N, N)); a.putdata(px); im = Image.new("RGBA", (N, N), (255, 255, 255, 0)); im.putalpha(a)
im.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "afk_screen", "glow.png"))
# The same spot set side by side along a line: bars of light, as long as BARS in afk_screen_look.luau says, in sigmas.
E, P = 3.2, 10
for i, long in enumerate((2, 3, 4.5, 6.5, 9, 13, 18, 25, 36, 52, 75, 104), 1):
    n = max(1, math.ceil(long / 1.5)); one = 1 - .6 ** (1.5 / 2.5066); w, h = round((long + 2 * E) * P), round(2 * E * P); px = []
    for y in range(h):
        v = (y + .5) / P - E
        for x in range(w):
            u, clear = (x + .5) / w * (long + 2 * E) - E, 1
            for k in range(n):
                clear *= 1 - one * max(0, (math.exp(-((u - (k + .5) / n * long) ** 2 + v * v) / 2) - e) / (1 - e))
            px.append(min(255, round((1 - clear) / .4 * 255)))
    a = Image.new("L", (w, h)); a.putdata(px); im = Image.new("RGBA", (w, h), (255, 255, 255, 0)); im.putalpha(a)
    im.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "afk_screen", f"bar{i}.png"), optimize=True)
