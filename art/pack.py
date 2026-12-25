"""Gathers the rendered pieces into art/images, which is built into the app. Usage: pack.py rendered_folder"""
import sys, os
from PIL import Image
src = sys.argv[1]; dst = os.path.join(os.path.dirname(os.path.abspath(__file__)), "images"); os.makedirs(dst, exist_ok=True)
def sheet(name, digits, count, across):
    """All the positions of something that turns, in rows on one picture."""
    each = [Image.open(os.path.join(src, "%s%0*d.png" % (name, digits, i))).convert("RGBA") for i in range(count)]
    w = each[0].width; s = Image.new("RGBA", (w * across, w * (count // across)))
    for i, e in enumerate(each): s.paste(e, (w * (i % across), w * (i // across)))
    s.save(os.path.join(dst, name + "s.png"), optimize=True)
sheet("spool", 2, 20, 5); sheet("knob", 1, 10, 5)
Image.open(os.path.join(src, "plate.png")).convert("RGB").resize((692, 923), Image.LANCZOS).save(os.path.join(dst, "plate.jpg"), quality=90)       # twice the size it is drawn at
icon = Image.open(os.path.join(src, "icon.png")); icon = icon.crop(icon.getbbox()); side = round(max(icon.size) * 1.02); square = Image.new("RGBA", (side, side)); square.paste(icon, ((side - icon.width) // 2, (side - icon.height) // 2))
square.resize((512, 512), Image.LANCZOS).save(os.path.join(dst, "..", "icon.png"), optimize=True)      # for the program file, not shown in the window
for n in ("pack", "key_up", "key_down", "fader", "jack", "heads", "screw", "meter"): Image.open(os.path.join(src, n + ".png")).save(os.path.join(dst, n + ".png"), optimize=True)
