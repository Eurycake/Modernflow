#!/usr/bin/env python3
"""Cartridge art -> assets/cart_25d/*_plastic.png / *_metal.png, and silhouette contours header."""
import glob, os
import numpy as np, cv2
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "assets", "cart_25d")
NAMES = ["vita_card","psp_umd","ps1_disc","gb_cart","gba_cart","nds_cart","nes_cart","snes_cart",
         "n64_cart","genesis_cart","neogeo_cart","3ds_cart","gg_cart","sms_cart","s32x_cart",
         "pce_hucard","wswan_cart","ngpc_cart","atari_cart","coleco_cart","floppy_disk","sd_card","micro_sd"]

def load(p):
    return np.array(Image.open(p).convert("RGBA")).astype(np.float32)

def metal_mask(name, side, a):
    h, w = a.shape[:2]
    r, g, b, al = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    gold = ((r - b > 40) & (r > 90) & (g - b > 20)).astype(np.float32)
    m = cv2.GaussianBlur(cv2.dilate(gold, np.ones((2, 2))), (3, 3), 0)
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    u, v = (xx + 0.5) / w, (yy + 0.5) / h
    def circle(cu, cv, ru):
        return np.clip(ru * w - np.hypot((u - cu) * w, (v - cv) * h) + 0.5, 0, 1)
    def rect(u0, v0, u1, v1):
        return ((u >= u0) & (u <= u1) & (v >= v0) & (v <= v1)).astype(np.float32)
    if name == "ps1_disc":
        m = np.ones_like(m) if side == "back" else np.maximum(m, circle(0.5, 0.5, 0.17))
    if name == "psp_umd" and side == "back":
        m = np.maximum(m, circle(0.500, 0.494, 0.452))
    if name == "floppy_disk":
        # shutter outline and window traced in art pixels, drawn 8x for smooth edges
        (x0, y0, x1, y1), win = {"front": ((56.4, 169.8, 184.0, 256), (77.6, 174.2, 109.8, 242.6)),
                                 "back": ((61.0, 170.4, 188.8, 256), (135.6, 174.8, 168.4, 243.0))}[side]
        K = 8
        c = Image.new("L", (w * K, h * K), 0)
        d = ImageDraw.Draw(c)
        d.rounded_rectangle([x0 * K, y0 * K, x1 * K - 1, y1 * K + 8 * K], radius=6 * K, fill=255)
        d.rounded_rectangle([win[0] * K, win[1] * K, win[2] * K - 1, win[3] * K - 1], radius=1 * K, fill=0)
        sh = np.array(c.resize((w, h), Image.BOX)).astype(np.float32) / 255.0
        if side == "back":
            lum = 0.299 * r + 0.587 * g + 0.114 * b
            hub = cv2.morphologyEx((lum < 215).astype(np.uint8), cv2.MORPH_CLOSE, np.ones((5, 5), np.uint8))
            sh = np.maximum(sh, circle(0.5033, 0.4855, 0.1394) * hub)
        m = np.maximum(m, sh)
    return np.clip(m, 0, 1)

def contour(al):
    h, w = al.shape
    big = cv2.resize(al, (w * 4, h * 4), interpolation=cv2.INTER_CUBIC)
    big = np.pad((big > 127).astype(np.uint8), 2)
    cs, _ = cv2.findContours(big, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_NONE)
    c = max(cs, key=cv2.contourArea)
    eps = 1.0
    while True:
        p = cv2.approxPolyDP(c, eps, True)[:, 0, :].astype(np.float64)
        if len(p) <= 64:
            break
        eps += 0.25
    p = (p - 2 + 0.5) / 4.0
    pts = [(x / w * 2 - 1, 1 - y / h * 2) for x, y in p]
    area = sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))
    return pts if area > 0 else pts[::-1]

out = ["#ifndef MODERNFLOW_CART_25D_CONTOURS_H", "#define MODERNFLOW_CART_25D_CONTOURS_H",
       "typedef struct { float x, y; } Cart25dPt;", "typedef struct { int count; Cart25dPt pts[64]; } Cart25dContour;",
       "static const Cart25dContour k_25d_contours[23] = {"]
for name in NAMES:
    for side in ("front", "back"):
        a = load(os.path.join(ART, f"{name}_{side}.png"))
        al = a[..., 3]
        m = metal_mask(name, side, a)
        lum = 0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]
        ref = lum[(al > 250) & (m < 0.1)]
        med = max(float(np.median(ref)), 1.0) if ref.size else 128.0
        # relative shading: flat plastic -> 230, seams darker, highlights lighter
        d = lum - med
        shade = np.clip(230 + d * np.where(d < 0, min(230 / med, 2.0), 0.6), 0, 255)
        pl = np.dstack([shade, shade, shade, al])
        Image.fromarray(pl.astype(np.uint8), "RGBA").save(os.path.join(ART, f"{name}_{side}_plastic.png"))
        mt = a.copy(); mt[..., 3] = al * m
        mt[mt[..., 3] < 1] = 0
        Image.fromarray(mt.astype(np.uint8), "RGBA").save(os.path.join(ART, f"{name}_{side}_metal.png"))
        if side == "front":
            pts = contour(al.astype(np.uint8))
            out.append("    { %d, { %s } }, /* %s */" % (len(pts), ", ".join("{ %.4ff, %.4ff }" % p for p in pts), name))
out += ["};", "#endif", ""]
open(os.path.join(ROOT, "src", "ui", "cart_25d_contours.h"), "w", newline="\r\n").write("\n".join(out))
