#!/usr/bin/env python3
"""Cut the bottom views out of tools/cart_bottoms_sheet.png into assets/cart_25d/*_bottom{,_plastic,_metal}.png."""
import os
import numpy as np, cv2
from PIL import Image
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "assets", "cart_25d")
# reading order on the sheet; None = no cartridge mesh of its own (Vectrex shares the Atari mesh)
ORDER = ["nds_cart","nes_cart","snes_cart", "n64_cart","genesis_cart","neogeo_cart",
         "3ds_cart","gg_cart","sms_cart","s32x_cart", "pce_hucard","wswan_cart","ngpc_cart","atari_cart",
         None,"floppy_disk","sd_card","micro_sd","psp_umd"]
def cut(sheet, order):
    rgba = np.array(Image.open(os.path.join(ROOT, "tools", sheet)).convert("RGBA"))
    a, alpha = rgba[..., :3], rgba[..., 3]
    if alpha.min() == 255:  # white backdrop: flood it from the border
        white = np.pad((a.min(axis=2) > 235).astype(np.uint8), 1, constant_values=1)
        _, wl = cv2.connectedComponents(white, connectivity=4)
        alpha = np.where((wl == wl[0, 0])[1:-1, 1:-1], 0, 255).astype(np.uint8)
    W = a.shape[1]
    obj = (alpha > 128).astype(np.uint8)
    n, lab, st, cen = cv2.connectedComponentsWithStats(cv2.morphologyEx(obj, cv2.MORPH_CLOSE, np.ones((3, 3), np.uint8)))
    boxes = [st[i][:4] for i in range(1, n) if st[i][2] > W * 0.04]
    boxes.sort(key=lambda b: b[1] + b[3])
    rows = []
    for b in boxes:  # objects in one row share a baseline
        if rows and b[1] + b[3] - (rows[-1][0][1] + rows[-1][0][3]) < W * 0.03: rows[-1].append(b)
        else: rows.append([b])
    boxes = [b for r in rows for b in sorted(r, key=lambda b: b[0])]
    assert len(boxes) == len(order), [list(b) for b in boxes]
    for name, (x, y, w, h) in zip(order, boxes):
        if not name: continue
        if name == "gba_cart":  # drop the curved label bulge above the flat body
            full_rows = np.where((alpha[y:y + h, x:x + w] > 128).mean(axis=1) > 0.9)[0]
            y, h = y + full_rows[0], h - full_rows[0]
        c = a[y:y + h, x:x + w]
        pad = np.pad((alpha[y:y + h, x:x + w] < 200).astype(np.uint8), 1, constant_values=1)
        _, l = cv2.connectedComponents(pad, connectivity=4)
        bg = (l == l[0, 0])[1:-1, 1:-1]
        bg = cv2.dilate(bg.astype(np.uint8), np.ones((3, 3), np.uint8)).astype(bool)
        # fill the background with the nearest body color: the texture is fully opaque, so no blank seams
        _, near = cv2.distanceTransformWithLabels(bg.astype(np.uint8), cv2.DIST_L2, 5, labelType=cv2.DIST_LABEL_PIXEL)
        lut = np.zeros((near.max() + 1, 3), np.uint8); lut[near[~bg]] = c[~bg]
        c = lut[near]
        c = cv2.resize(c, (256, max(8, round(256 * h / w))), interpolation=cv2.INTER_AREA)
        f = c.astype(np.float32); r, g, b = f[..., 0], f[..., 1], f[..., 2]
        metal = (g - b > 12) & (r - b > 12)
        lum = 0.299 * r + 0.587 * g + 0.114 * b
        if name == "ps1_disc":
            metal = np.ones_like(metal)
        if name == "floppy_disk":
            yy, xx = np.mgrid[0:c.shape[0], 0:256]
            metal = metal | ((xx > 0.228 * 256) & (xx < 0.762 * 256))
        if name == "gba_cart":
            metal = metal | (g - r > 10)  # circuit board keeps its colour
        metal = metal.astype(np.float32)
        med = max(float(np.median(lum)), 1.0)
        d = lum - med
        shade = np.clip(230 + d * np.where(d < 0, min(230 / med, 2.0), 0.6), 0, 255)
        full = np.full(lum.shape, 255.0)
        def save(suffix, arr): Image.fromarray(arr.astype(np.uint8), "RGBA").save(os.path.join(ART, f"{name}_bottom{suffix}.png"))
        save("", np.dstack([f, full]))
        save("_plastic", np.dstack([shade, shade, shade, full]))
        save("_metal", np.dstack([f * metal[..., None], metal * 255]))
        print(name, w, h)

cut("cart_bottoms_sheet.png", ORDER)
cut("cart_bottoms_sheet2.png", [None,"gb_cart",None,"ps1_disc","coleco_cart"])
cut("cart_bottom_vita.png", ["vita_card"])
cut("cart_bottom_gba.png", ["gba_cart"])
cut("cart_bottom_3ds.png", ["3ds_cart"])
cut("cart_bottom_nds.png", ["nds_cart"])
