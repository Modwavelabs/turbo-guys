#!/usr/bin/env python3
"""Retimed and leveled variants of the original Sound-generated exhaust transient, converted to compact signed PCM."""
from pathlib import Path
import sys, wave
import numpy as np
root=Path(__file__).resolve().parents[1]
src=Path(sys.argv[1]); out=root/'app/audio_assets.h'
with wave.open(str(src),'rb') as w:
 assert w.getsampwidth()==2;fs=w.getframerate();x=np.frombuffer(w.readframes(w.getnframes()),dtype='<i2').reshape(-1,w.getnchannels()).astype(np.float64).mean(1)
pk=int(np.argmax(abs(x)));start=max(0,pk-int(.008*fs))
# Eight edits of the actual generated transient: different rates, decay and amplitude.
samples=[]
for rate in [.77,.87,.96,1.05,1.16,1.28,1.4,1.55]:
 t=start+np.arange(1024)*fs/44100*rate
 y=np.interp(t,np.arange(len(x)),x,left=0,right=0)
 y-=np.mean(y)
 y[:40]*=np.linspace(0,1,40);y[-100:]*=np.linspace(1,0,100)
 y=np.clip(np.round(y*110/max(1,np.max(abs(y)))),-110,110).astype(np.int8)
 samples+=y.tolist()
s=out.read_text();i=s.index('static const int8_t rev_bangs[')
s=s[:i]+'/* Original Sound-generated exhaust pop; retimed and leveled to eight compact playback variants. */\nstatic const int8_t rev_bangs[8192]={\n'+''.join(','.join(map(str,samples[j:j+32]))+',\n' for j in range(0,len(samples),32))+'};\n'
out.write_text(s)
print('Embedded eight edited pop variants (8192 bytes)')
