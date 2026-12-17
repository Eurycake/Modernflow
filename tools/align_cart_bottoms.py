#!/usr/bin/env python3
"""Run after gen_cart_bottoms.py: line bottom slots up with the back-art pins."""
import os
import numpy as np
from PIL import Image
ART = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "cart_25d")

def load(f): return np.array(Image.open(os.path.join(ART, f)).convert("RGBA")).astype(np.float32)
def save(f, a): Image.fromarray(np.clip(a + .5, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(ART, f))

def centres(mask, lo):
    x = np.flatnonzero(np.diff(np.r_[0, mask.astype(int), 0]))
    return [(a + b) / 2 / len(mask) for a, b in zip(x[::2], x[1::2]) if b - a >= lo]

def align(n):
    back, bot = load(f"{n}_back.png")[:, ::-1], load(f"{n}_bottom.png")
    h, w = back.shape[:2]
    gold = (back[..., 0] - back[..., 2] > 45) & (back[..., 3] > 128)
    pins = centres(gold[h // 2:].mean(0) > .08, w * .012)
    bh, bw = bot.shape[:2]
    lum = bot[int(bh * .65):int(bh * .9), :, :3].mean((0, 2))
    lo, hi = np.percentile(lum, 10), np.percentile(lum, 80)
    slots = [c for c in centres(lum < lo + (hi - lo) * .4, bw * .012) if .08 < c < .92]
    print(n, "pins", len(pins), "slots", len(slots))
    if len(pins) != len(slots) or len(pins) < 5: return
    src = np.interp((np.arange(bw) + .5) / bw, [0] + pins + [1], [0] + slots + [1]) * bw - .5
    for s in ("", "_plastic", "_metal"):
        a = load(f"{n}_bottom{s}.png")
        save(f"{n}_bottom{s}.png", np.stack([[np.interp(src, np.arange(bw), r) for r in a[..., c]] for c in range(4)], -1))

for n in ("3ds_cart", "nds_cart", "vita_card"): align(n)
