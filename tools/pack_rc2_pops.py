#!/usr/bin/env python3
"""Blend a band-limited original crackle into two RC1 deep-pop variants."""
from pathlib import Path
import re,wave,numpy as np
from scipy.signal import butter,sosfiltfilt
root=Path(__file__).resolve().parents[1]
p=root/'app/audio_assets.h'; s=p.read_text(); m=re.search(r'(static const int8_t rev_bangs\[6144\]=\{)(.*?)(\};)',s,re.S)
z=np.array([int(v) for v in re.findall(r'-?\d+',m[2])]).reshape(4,1536)
with wave.open(str(root/'audio/original-exhaust-pop.wav')) as w:
 fs=w.getframerate(); x=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,w.getnchannels()).mean(1)
peak=np.argmax(abs(x)); x=sosfiltfilt(butter(3,[450,2400],btype='bandpass',fs=fs,output='sos'),x)
for k,speed in [(1,.85),(3,1.0)]:
 y=np.interp(peak-0.012*fs+np.arange(1536)*fs/22050*speed,np.arange(len(x)),x,left=0,right=0); y-=y.mean(); y*=65/max(1,abs(y).max()); y[:34]*=np.linspace(0,1,34); y[-250:]*=np.linspace(1,0,250)
 v=z[k]+y; z[k]=np.rint(v*min(1,120/max(1,abs(v).max()))).astype(int)
body='\n'+''.join(','.join(map(str,row))+',\n' for row in z.reshape(-1,32)); p.write_text(s[:m.start(2)]+body+s[m.end(2):])
for i,v in enumerate(z):
 f=np.fft.rfftfreq(4096,1/22050); e=abs(np.fft.rfft(v,4096))**2; print(i,'peak',abs(v).max(),'energy above 2.5kHz %',round(100*e[f>2500].sum()/e.sum(),3))
