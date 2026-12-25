"""The picture on the manual's cover and in the About box: the lampshade half as it looks and half as the polygons it is made of. Usage: cover.py rendered_folder
Needs icon, facets and which from render.py, all from the same camera."""
import sys, os
import numpy as np
from PIL import Image
src = sys.argv[1]; load = lambda n: np.asarray(Image.open(os.path.join(src, n + ".png")).convert("RGBA")).astype(float) / 255
real, facets, which = load("icon"), load("facets"), load("which"); h, w = real.shape[:2]
show = which[..., :1] * (which[..., 3:] > .5)                       # 1 where a polygon is to be seen
beyond = (np.arange(w)[None, :, None] > w * .54) & (which[..., 3:] < .5)          # no slivers of the smooth one outside the polygons
def premultiplied(p): return np.concatenate([p[..., :3] * p[..., 3:], p[..., 3:]], 2)
out = premultiplied(real) * (1 - show) * ~beyond + premultiplied(facets) * show
out[..., :3] /= np.maximum(out[..., 3:], 1e-6); im = Image.fromarray((out.clip(0, 1) * 255).round().astype("uint8"), "RGBA"); here = os.path.dirname(os.path.abspath(__file__))
im = im.crop(im.getbbox()); im.save(os.path.join(here, "cover.png"), optimize=True)
im.resize((320, 320), Image.LANCZOS).save(os.path.join(here, "images", "lampshade.png"), optimize=True)      # twice the size it is drawn at
