#!/usr/bin/env python3
"""Run after align_cart_bottoms.py: carry the back-art pin grooves down to the bottom edge
so they join the slots of the bottom view (Vita, DS, 3DS)."""
import os
import numpy as np
from PIL import Image
ART = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "cart_25d")

for n in ("3ds_cart", "nds_cart", "vita_card"):
    a = np.array(Image.open(os.path.join(ART, n + "_back.png")).convert("RGBA")).astype(int)
    h, w = a.shape[:2]
    gold = (a[..., 0] - a[..., 2] > 45) & (a[..., 3] > 128)
    low = gold[h // 2:]
    cols = np.flatnonzero(low.sum(0) > h * .04)
    x0, x1 = cols[0] - 2, cols[-1] + 3
    y = h // 2 + np.flatnonzero(low[:, x0:x1].mean(1) > .03)[-1] + 2
    for s in ("", "_plastic", "_metal"):
        f = os.path.join(ART, f"{n}_back{s}.png")
        t = np.array(Image.open(f).convert("RGBA"))
        keep = t[y:, x0:x1, 3].copy()
        t[y:, x0:x1] = t[y, x0:x1]
        t[y:, x0:x1, 3] = keep
        Image.fromarray(t, "RGBA").save(f)
    print(n, "rows", y, "to", h, "cols", x0, x1)
