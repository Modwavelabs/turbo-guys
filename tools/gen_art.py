#!/usr/bin/env python3
"""Convert generated original photographic atlases to small embedded RGB565 palettes.
No image editing: only packaging, resizing and palette quantization for display."""
from pathlib import Path
from PIL import Image,ImageOps
import numpy as np
root=Path(__file__).resolve().parents[1]
W,H=164,96
def cells(path):
 im=Image.open(path).convert('RGB');a,b=im.size
 for i in range(24):
  col,row=i%4,i//4
  yield im.crop((round(a*col/4),round(b*row/6),round(a*(col+1)/4),round(b*(row+1)/6)))
def encode(im,w,h):
 # Preserve camera geometry. Palette quantization with dithering at display resolution.
 sm=ImageOps.contain(im,(w,h),Image.Resampling.LANCZOS);canvas=Image.new('RGB',(w,h),(8,11,15));canvas.paste(sm,((w-sm.width)//2,(h-sm.height)//2))
 q=canvas.quantize(colors=16,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.FLOYDSTEINBERG)
 pal=q.getpalette()[:48]
 # RGB565 display transfer correction: keep near-black transparent; lift dark metallic paint
 # to compensate for this tiny LCD's limited shadow contrast. Source artwork stays unchanged.
 def transfer(rgb):
  if max(rgb)<25:return (8,11,15)
  return tuple(min(255,round(255*(v/255)**.67)) for v in rgb)
 corrected=[transfer(pal[i:i+3]) for i in range(0,48,3)]
 pal=[((r>>3)<<11)|((g>>2)<<5)|(b>>3) for r,g,b in corrected]
 z=np.asarray(q).ravel();return pal,(z[::2]<<4)|z[1::2]
def emit(f,name,items,w,h):
 pp=[];pix=[]
 for im in items:
  p,z=encode(im,w,h);pp+=p;pix+=z.tolist()
 f.write(f'static const uint16_t {name}_pal[{len(pp)}]={{'+','.join(map(str,pp))+'};\n')
 f.write(f'static const uint8_t {name}_pixels[{len(pix)}]={{\n')
 for i in range(0,len(pix),48):f.write(','.join(map(str,pix[i:i+48]))+',\n')
 f.write('};\n')
 print(name,len(pix)+len(pp)*2,'bytes')
eng=list(cells(root/'art/engine-atlas.png'));cars=list(cells(root/'art/car-atlas.png'))
with (root/'app/art_assets.h').open('w') as f:
 f.write(f'/* Original generated artwork, 4-bit palette indexed assets. */\n#define REV_IMG_W {W}\n#define REV_IMG_H {H}\n#define REV_BOOT_W 224\n#define REV_BOOT_H 144\n')
 emit(f,'rev_engine_art',eng[:23],W,H)
 emit(f,'rev_car_art',cars[:23],W,H)
 emit(f,'rev_boot_art',[cars[23]],224,144)

with (root/'app/art_assets.h').open('a') as f:
 f.write('#define REV_LOGO_W 92\n#define REV_LOGO_H 92\n')
 emit(f,'rev_logo_art',[Image.open(root/'art/turbo-emblem.png').convert('RGB')],92,92)
