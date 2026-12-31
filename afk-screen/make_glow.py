# The soft spot of light for the glow: white, alpha is a Gaussian, the edge of the picture is at 3.2 sigma.
import math, os
from PIL import Image
N = 128; e = math.exp(-3.2 ** 2 / 2)
px = [round(255 * max(0, (math.exp(-(((x + .5) / N * 2 - 1) ** 2 + ((y + .5) / N * 2 - 1) ** 2) * 3.2 ** 2 / 2) - e) / (1 - e))) for y in range(N) for x in range(N)]
a = Image.new("L", (N, N)); a.putdata(px); im = Image.new("RGBA", (N, N), (255, 255, 255, 0)); im.putalpha(a)
im.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "afk_screen", "glow.png"))
