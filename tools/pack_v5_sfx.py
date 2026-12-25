#!/usr/bin/env python3
"""Pack EDITS of the original Sound-generated effects (not synthesized effects).
Four exhaust samples at 22.05kHz and two seamless brake textures at 11.025kHz.
Int8 PCM, interpolated by the 44.1kHz firmware. Exactly 8192 flash bytes."""
from pathlib import Path
import wave, numpy as np
from scipy.signal import butter, sosfiltfilt
root=Path(__file__).resolve().parents[1]
def read(p):
    with wave.open(str(p),'rb') as w:
        assert w.getsampwidth()==2
        x=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,w.getnchannels()).astype(float).mean(1)
        return x,w.getframerate()
def edit(x,fs,rate,n,start,speed=1,peak=115,lo=140,hi=7500):
    filtered=sosfiltfilt(butter(2,[lo,min(hi,rate*.45)],btype='bandpass',fs=fs,output='sos'),x)
    t=start*fs+np.arange(n)*fs/rate*speed
    y=np.interp(t,np.arange(len(filtered)),filtered,left=0,right=0)
    y-=y.mean()
    return y*peak/max(1,np.max(abs(y)))
def pop(x,fs,speed,region):
    lo,hi=region
    j=int(lo*fs)+np.argmax(abs(x[int(lo*fs):int(hi*fs)]))
    y=edit(x,fs,22050,1536,max(0,j/fs-.012),speed,120)
    y=120*np.tanh(y/55)/np.tanh(120/55)
    y[:28]*=np.linspace(0,1,28)
    y[-230:]*=np.linspace(1,0,230)
    return np.clip(np.round(y),-120,120).astype(np.int8)
def loop(x,fs,start,speed):
    # Overlap-add a short head and tail to make the road friction loop continuous.
    y=edit(x,fs,11025,1024+128,start,speed,110,220,4300)
    z=y[128:].copy()
    f=np.linspace(0,1,128)
    z[-128:]=z[-128:]*(1-f)+y[:128]*f
    z-=z.mean()
    return np.clip(np.round(z*112/max(1,np.max(np.abs(z)))),-120,120).astype(np.int8)
x,fs=read(root/'audio/exhaust-brake-sound-sheet.wav')
o,ofs=read(root/'audio/original-exhaust-pop.wav')
pops=np.concatenate([pop(x,fs,.83,(0,.4)),pop(x,fs,1.08,(1,1.4)),pop(x,fs,.98,(0,.4)),pop(o,ofs,.72,(1,2))])
brakes=np.concatenate([loop(x,fs,3.015,.85),loop(x,fs,5.010,.88)])
def arr(name,y):
    return f'static const int8_t {name}[{len(y)}]={{\n'+''.join(','.join(map(str,y[i:i+32]))+',\n' for i in range(0,len(y),32))+'};\n'
p=root/'app/audio_assets.h';s=p.read_text()
s=s.replace('#define REV_POP_N 1024','#define REV_POP_N 1536\n#define REV_BRAKE_N 1024')
i=s.index('static const int8_t rev_bangs[')
s=s[:i]+arr('rev_bangs',pops)+arr('rev_brakes',brakes)
p.write_text(s)
print('Packed pop and brake samples:',len(pops)+len(brakes),'bytes')
for n,z in enumerate(np.split(pops,4)+[]):
    print('pop',n,'peak',abs(z.astype(int)).max(),'rms',round(np.sqrt(np.mean(z.astype(float)**2)),2))
for n,z in enumerate(np.split(brakes,2)):
    print('brake',n,'peak',abs(z.astype(int)).max(),'rms',round(np.sqrt(np.mean(z.astype(float)**2)),2),'seam',int(z[0])-int(z[-1]))
