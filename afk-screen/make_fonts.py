# Prepares the included fonts (OFL): Latin only, and tighter lines, because VISE limits a font to a line
# height of 128 px. The OFL does not let a changed font keep a reserved name, so they get names of their own.
import os, sys
from fontTools.ttLib import TTFont
from fontTools import subset

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "afk_screen", "fonts")
SRC = sys.argv[1]  # folder with the original fonts
for src, out, name, line in (
    ("Pacifico-Regular.ttf", "title.ttf", "AFK Title", 0.6),
    ("SairaExtraCondensed-Black.ttf", "numbers.ttf", "AFK Numbers", 0.6),
    ("SofiaSansCondensed-SemiBold.ttf", "labels.ttf", "AFK Labels", 1.2),
):
    f = TTFont(os.path.join(SRC, src))
    o = subset.Options(); o.name_IDs = ["*"]; o.layout_features = []; o.hinting = False
    s = subset.Subsetter(o); s.populate(unicodes=list(range(0x20, 0x7F)) + list(range(0xA0, 0x180))); s.subset(f)
    em = f["head"].unitsPerEm
    up, down = round(line * em * 5 / 6), round(line * em / 6)  # baseline always at 5/6 of the line
    f["hhea"].ascent, f["hhea"].descent, f["hhea"].lineGap = up, -down, 0
    f["OS/2"].sTypoAscender, f["OS/2"].sTypoDescender, f["OS/2"].sTypoLineGap = up, -down, 0
    f["OS/2"].usWinAscent, f["OS/2"].usWinDescent = up, down
    n = f["name"]
    n.names = [r for r in n.names if r.nameID in (0, 5, 8, 9, 11, 12, 13, 14)]
    for i, v in ((1, name), (2, "Regular"), (3, name + " for AFK Screen"), (4, name), (6, name.replace(" ", ""))):
        n.setName(v, i, 3, 1, 0x409)
    f.save(os.path.join(OUT, out)); print(out, os.path.getsize(os.path.join(OUT, out)), up, down)
