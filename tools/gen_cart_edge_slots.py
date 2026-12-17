#!/usr/bin/env python3
"""Draw *_edge.png: transparent overlays with contact slots that line up with the back-art pins.
Image bottom = back face. Used on the top edge (SD, microSD) and bottom edge (WonderSwan)."""
import os
import numpy as np
from PIL import Image, ImageDraw
ART = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "cart_25d")
W, H = 512, 32

for n, top, depth in (("sd_card", True, .62), ("micro_sd", True, .62), ("wswan_cart", False, .32)):
    a = np.array(Image.open(os.path.join(ART, n + "_back.png")).convert("RGBA")).astype(int)[:, ::-1]
    h, w = a.shape[:2]
    gold = (a[..., 0] - a[..., 2] > 45) & (a[..., 3] > 128)
    half = gold[:h // 2] if top else gold[h // 2:]
    on = half.sum(0) > h * .03
    if not top:  # thin, tightly packed pins: read them from the single clearest row
        rows = [np.count_nonzero(np.diff(r.astype(int)) == 1) for r in half]
        on = half[int(np.argmax(rows))]
    e = np.flatnonzero(np.diff(np.r_[0, on.astype(int), 0]))
    im = Image.new("RGBA", (W, H))
    d = ImageDraw.Draw(im)
    y0 = H - round(H * depth)
    if not top and len(e):  # one continuous slot band, so the thin pins do not shimmer
        d.rectangle([e[0] / w * W - 3, y0, e[-1] / w * W + 2, H - 1], fill=(60, 58, 50, 255))
    for x0, x1 in zip(e[::2], e[1::2]):
        u0, u1 = x0 / w * W, x1 / w * W
        if top:
            d.rectangle([u0, y0, u1 - 1, H - 1], fill=(10, 10, 12, 255))
        g = (u1 - u0) * .18 if top else 0
        d.rectangle([u0 + g, y0 + 3, u1 - 1 - g, H - 1], fill=(205, 170, 92, 255))
    im.save(os.path.join(ART, n + "_edge.png"))
    print(n, len(e) // 2, "slots")
