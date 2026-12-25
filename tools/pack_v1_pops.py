#!/usr/bin/env python3
"""Select the deep first Sound-generated backfire and repack it.
The high-frequency second transient and previous sharp sample are intentionally omitted.
Four pitch/time variants of the deep pop; lowpass protects the tiny speaker from ringing."""
from pathlib import Path
import numpy as np,wave,re
from scipy.signal import butter,sosfiltfilt
root=Path(__file__).resolve().parents[1]
with wave.open(str(root/'audio/exhaust-brake-sound-sheet.wav'),'rb') as w:
    assert w.getsampwidth()==2
    fs=w.getframerate()
    x=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,w.getnchannels()).astype(float).mean(1)
pk=np.argmax(abs(x[:int(.4*fs)]))
start=pk/fs-.012
# Preserve the useful low/mid-range body and remove hiss or tonal ring.
x=sosfiltfilt(butter(3,[100,1800],btype='bandpass',fs=fs,output='sos'),x)
variants=[]
for speed in (.76,.86,.97,1.08):
    y=np.interp(start*fs+np.arange(1536)*fs/22050*speed,np.arange(len(x)),x,left=0,right=0)
    y-=y.mean()
    y=y*120/max(1,np.max(np.abs(y)))
    y=120*np.tanh(y/70)/np.tanh(120/70)
    y[:34]*=np.linspace(0,1,34)
    y[-250:]*=np.linspace(1,0,250)
    z=np.clip(np.round(y),-120,120).astype(np.int8)
    variants.extend(z.tolist())
    f=np.fft.rfftfreq(4096,1/22050); e=abs(np.fft.rfft(z,4096))**2
    print(f'pop: {speed:.2f}x dominant {f[np.argmax(e)]:.0f} Hz; >2.5kHz {100*e[f>2500].sum()/e.sum():.2f}%')
p=root/'app/audio_assets.h';s=p.read_text()
s=s.replace('#define REV_BRAKE_N 1024\n','')
i=s.index('static const int8_t rev_bangs[')
s=s[:i]
s=s.replace('/* Sound-generated exhaust and brake samples, edited and compacted to four pops and two brake loops. */','/* Four low-passed, retimed edits of the deep original Sound-generated exhaust pop. */')
s+=f'static const int8_t rev_bangs[{len(variants)}]={{\n'+''.join(','.join(map(str,variants[i:i+32]))+',\n' for i in range(0,len(variants),32))+'};\n'
p.write_text(s)
