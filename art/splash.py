"""Gathers the loading window's pictures into art/splash. Usage: splash.py rendered_folder [folder with Cabin.woff2 and OFL.txt]
Needs splash00 to splash35 from render.py. They are laid on the window's own colour, so that they can be small files with no transparency."""
import sys, os, shutil
from PIL import Image
src = sys.argv[1]; dst = os.path.join(os.path.dirname(os.path.abspath(__file__)), "splash"); os.makedirs(dst, exist_ok=True)
for i in range(36):
    p = Image.open(os.path.join(src, "splash%02d.png" % i)).convert("RGBA"); b = Image.new("RGBA", p.size, "#b3dade"); b.alpha_composite(p)
    b.convert("RGB").save(os.path.join(dst, "deck%02d.jpg" % i), quality=84, optimize=True)
if len(sys.argv) > 2:                                               # the web page's typeface, in the two weights wanted
    from fontTools.ttLib import TTFont
    from fontTools.varLib.instancer import instantiateVariableFont
    for name, weight in (("CabinRegular", 400), ("CabinBold", 700)):
        f = TTFont(os.path.join(sys.argv[2], "Cabin.woff2")); axes = {a.axisTag: a.defaultValue for a in f["fvar"].axes}; axes["wght"] = weight
        f = instantiateVariableFont(f, axes); f.flavor = None; f.save(os.path.join(dst, name + ".ttf"))
    shutil.copy(os.path.join(sys.argv[2], "OFL.txt"), os.path.join(dst, "OFL.txt"))
