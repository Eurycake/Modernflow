#!/usr/bin/env python3
"""Emboss "Eureka" on every cart back, at the brand spot outside the game label. Run once."""
import os
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
ART = os.path.join(os.path.dirname(__file__), "..", "assets", "cart_25d")
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf"
import math
# Carts with a small elongated pill/slot on the back (the branding space): centre x, y, max width, max height
PILL = {"3ds_cart":(.523,.264,.33,.085),"gb_cart":(.50,.064,.27,.046),"n64_cart":(.50,.16,.2,.072),
 "snes_cart":(.50,.76,.16,.056),"gg_cart":(.50,.19,.29,.056),"ngpc_cart":(.50,.72,.29,.058),
 "coleco_cart":(.50,.096,.47,.066),"atari_cart":(.50,.14,.55,.075),"genesis_cart":(.50,.42,.23,.15),
 "s32x_cart":(.50,.33,.22,.14),"gba_cart":(.50,.32,.29,.2),"nes_cart":(.50,.87,.33,.08)}
# No pill on the back art: earlier placement, at 60%
REST = {"vita_card":(.5,.628,.4,.05),"nds_cart":(.5,.28,.5,.12),"neogeo_cart":(.5,.52,.45,.13),
 "sms_cart":(.5,.58,.5,.15),"pce_hucard":(.5,.5,.6,.1),"wswan_cart":(.5,.35,.45,.14),
 "floppy_disk":(.5,.255,.45,.08),"sd_card":(.47,.6,.55,.1),"micro_sd":(.5,.65,.6,.1)}
P = dict(PILL); P.update({n:(x,y,.6*w,.6*h) for n,(x,y,w,h) in REST.items()})
P.update({"ps1_disc":None, "psp_umd":None})

def text(s, mw, mh, font=FONT):
    f = ImageFont.truetype(font, 200); b = f.getbbox(s)
    t = Image.new("L", (b[2]-b[0], b[3]-b[1])); ImageDraw.Draw(t).text((-b[0],-b[1]), s, 255, font=f)
    k = min(mw/t.width, mh/t.height)
    return t.resize((max(1,round(t.width*k)), max(1,round(t.height*k))), Image.LANCZOS)

def arc(size, s, r, h):
    """Letters along a circle around the disc centre, centred at the top."""
    W,H = size; m = Image.new("L", size); f = ImageFont.truetype(FONT, 100); k = h/75
    adv = [f.getlength(c)*k for c in s]; a = -sum(adv)/2/r
    for c,w in zip(s,adv):
        a += w/2/r
        g = Image.new("L", (160,160)); ImageDraw.Draw(g).text((80,80), c, 255, font=f, anchor="mm")
        g = g.resize((round(160*k),)*2, Image.LANCZOS).rotate(-math.degrees(a), Image.BICUBIC)
        m.paste(255, (round(W/2+r*math.sin(a)-g.width/2), round(H/2-r*math.cos(a)-g.height/2)), g)
        a += w/2/r
    return m

def wipe(rgb, box, horizontal):
    """Erase a region by blending the pixels on either side of it."""
    x0,y0,x1,y1 = box; px = rgb.load()
    for y in range(y0,y1):
        for x in range(x0,x1):
            a,b,t = ((px[x0-1,y], px[x1,y], (x-x0+1)/(x1-x0+1)) if horizontal
                     else (px[x,y0-1], px[x,y1], (y-y0+1)/(y1-y0+1)))
            px[x,y] = tuple(round(i+(j-i)*t) for i,j in zip(a,b))

for n,spec in P.items():
    for v in ("", "_metal", "_plastic"):
        p = os.path.join(ART, f"{n}_back{v}.png")
        im = Image.open(p); mode = im.mode; im = im.convert("RGBA"); W,H = im.size
        rgb = im.convert("RGB"); before = rgb.copy(); m = Image.new("L", (W,H))
        if n == "vita_card":  # serial number -> 062722
            box = (round(.20*W), round(.672*H), round(.80*W), round(.728*H))
            ink = max(rgb.crop(box).getdata(), key=sum)
            wipe(rgb, box, False)
            t = text("062722", .42*W, .034*H, FONT.replace("-BoldOblique", ""))
            rgb.paste(ink, (round(.5*W-t.width/2), round(.70*H-t.height/2)), t)
        if n == "psp_umd":  # vertical "UMD" -> vertical Eureka
            wipe(rgb, (round(.155*W), round(.40*H), round(.245*W), round(.60*H)), True)
            t = text("Eureka", .22*H, .065*W).rotate(-90, expand=True)
            m.paste(t, (round(.20*W-t.width/2), round(.50*H-t.height/2)))
        elif n == "ps1_disc":
            m = arc((W,H), "Eureka", .128*W, .034*W)
        else:
            cx,cy,mw,mh = spec; t = text("Eureka", mw*W, mh*H)
            m.paste(t, (round(cx*W-t.width/2), round(cy*H-t.height/2)))
        d = max(1, round(min(W,H)*.004))
        hi = ImageChops.subtract(ImageChops.offset(m,-d,-d), m)
        sh = ImageChops.subtract(ImageChops.offset(m,d,d), m)
        lum = sum(rgb.crop(m.getbbox()).resize((1,1)).getpixel((0,0)))/3
        rgb.paste((255,255,255), mask=hi.point(lambda x: int(x*(.9 if lum>128 else .38))))
        rgb.paste((0,0,0), mask=sh.point(lambda x: int(x*(.45 if lum>128 else .9))))
        rgb.paste((0,0,0) if lum>128 else (255,255,255), mask=m.point(lambda x: int(x*.14)))
        if n == "ps1_disc":
            rgb = Image.blend(before, rgb, .65); rgb.paste((70,72,76), mask=m.point(lambda x: int(x*.3)))
        rgb.putalpha(im.getchannel("A"))
        rgb.convert(mode).save(p)
