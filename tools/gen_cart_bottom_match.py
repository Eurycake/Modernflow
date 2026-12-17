"""Rebuild slotted cartridge bottoms: upper half continues the front art's lower edge, lower half the back art's
(mirrored); only the slot opening is kept from the old bottom art. Run once on the old art."""
from PIL import Image, ImageChops
import numpy as np
from scipy import ndimage
D='assets/cart_25d/'
BOX=dict(atari_cart=(.18,.82,.2,.8),coleco_cart=(.04,.96,.1,.85),gb_cart=(.04,.96,.12,.8),gba_cart=(.06,.94,.08,.9),
 genesis_cart=(.11,.89,.08,.8),gg_cart=(.03,.97,.16,.88),n64_cart=(.2,.8,.16,.76),neogeo_cart=(.12,.88,.14,.82),
 nes_cart=(.1,.9,.2,.86),ngpc_cart=(.11,.89,.12,.9),s32x_cart=(.11,.89,.18,.82),sms_cart=(.02,.98,.22,.9),
 snes_cart=(.29,.71,.26,.86))
def load(f): return np.array(Image.open(D+f+'.png').convert('RGBA'))
def columns(a,W):
    h=a.shape[0];cols=[None]*a.shape[1]
    for x in range(a.shape[1]):
        ys=np.nonzero(a[:,x,3]>200)[0]
        if len(ys) and ys[-1]>h*.7: cols[x]=a[max(0,ys[-1]-int(h*.035)),x]
    ok=[x for x,c in enumerate(cols) if c is not None and 3<=x<len(cols)-3]
    for x in range(len(cols)):
        if x not in ok: cols[x]=None
    row=np.array([cols[min(ok,key=lambda k:abs(k-x))] for x in range(a.shape[1])],np.uint8)
    row[:,3]=255
    return np.array(Image.fromarray(row[None]).resize((W,1),Image.BILINEAR))[0]
G=[]
for n,(x0,x1,y0,y1) in BOX.items():
    old=load(n+'_bottom');H,W=old.shape[:2]
    pl=load(n+'_bottom_plastic');mt=load(n+'_bottom_metal')
    mask=np.zeros((H,W),bool);r=(slice(int(y0*H),int(y1*H)),slice(int(x0*W),int(x1*W)))
    g=old[...,:3].mean(axis=2);mask[r]=(g<np.median(g)*.6)[r]|(mt[...,3]>40)[r]
    mask=ndimage.binary_fill_holes(ndimage.binary_closing(mask,iterations=3))&(old[...,3]>0)
    for kind,src in (('','') ,('_plastic','_plastic')):
        f=columns(load(n+'_front'+src),W);b=columns(load(n+'_back'+src),W)[::-1]
        new=np.zeros_like(old);new[:H//2]=f;new[H//2:]=b
        new[H//2]=(new[H//2]*[.7,.7,.7,1]).astype(np.uint8)   # parting line
        o=old if not kind else pl
        new[mask]=o[mask];new[...,3]=old[...,3]
        Image.fromarray(new).save(D+n+'_bottom'+kind+'.png')
        if not kind: G.append(Image.fromarray(new))
    mt[~mask]=0;Image.fromarray(mt).save(D+n+'_bottom_metal.png')
S=Image.new('RGB',(1040,7*150),(20,30,60))
for i,g in enumerate(G): g=g.resize((500,int(g.height*500/g.width)));S.paste(g,(520*(i%2),150*(i//2)),g)
S.save('/tmp/n.png')
