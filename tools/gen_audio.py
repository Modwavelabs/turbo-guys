#!/usr/bin/env python3
"""Generate ORIGINAL acoustic pressure cycle and exhaust-overrun wave assets.
No external/recorded audio. Oscillating pressure impulses and reflection models."""
from pathlib import Path
import re,numpy as np
root=Path(__file__).resolve().parents[1]
profiles=[]
for x in (root/'app/profiles.h').read_text().splitlines():
 if x.startswith('P('):
  a=re.match(r'P\("[^"]*","[^"]*","[^"]*","[^"]*",([\d,]+)',x).group(1).rstrip(',').split(',')
  profiles.append(list(map(int,a)))
# Each row: primary acoustic resonances, tube damping scale, low/high openness, bank character.
# These are intentionally distinct artist-designed response models, not measured vehicle IRs.
tuning=[
(78,164,580,.95,.62,1.35),(150,420,1190,.40,1.30,.82),(106,272,605,.66,.85,.50),
(136,373,970,.50,1.25,.95),(190,480,1510,.36,1.55,.90),(69,142,490,1.20,.60,1.20),
(82,183,560,1.10,.72,1.40),(85,250,560,.85,.70,.75),(94,250,770,.85,.82,.95),
(75,190,650,1.05,.70,1.35),(95,225,640,.80,.75,.75),(180,390,925,.50,1.25,.25),
(145,325,1050,.50,1.30,.85),(220,780,1800,.22,1.65,.45),(130,500,1300,.40,.5,.2),
(160,350,1100,.50,1.05,.4),(175,500,1450,.35,1.40,.4),(100,278,800,.65,1.00,.65),
(122,310,880,.60,1.15,.75),(120,300,650,.70,.78,.50),(112,245,730,.72,.95,.85),
(85,210,660,.95,.70,.85),(105,225,800,.75,.88,1.55)]
N=512; K=6; rng=np.random.default_rng(90127)
def cycle(i,p,k):
 idle,lim,_,_,_,_,cyl=p
 if not cyl:return np.zeros(N,np.int8)
 f0=max(idle,400)+(lim-max(idle,400))*k/(K-1)
 f0/=120
 h=np.arange(N//2+1); freq=h*f0
 f1,f2,f3,damp,top,bank=tuning[i]
 # Four-stroke event stream; different acoustic tube delays from banks create asymmetric pulses.
 loc=np.arange(cyl)/cyl
 if i==22: loc=np.array([0,.375]) # CP2 uneven 270 degree firing
 if i==11: loc=np.array([0,.25,.5,.75]) # rotary pulse stream
 stagger=np.array([0,1,1,0,1,0,0,1]) if cyl==8 and i in (0,6,9) else (np.arange(cyl)%2)
 if cyl==5: stagger=np.array([0,1,0,0,1])
 # phase delay in seconds along alternate headers, gradually moves with exhaust flow.
 delays=(stagger*bank*.0011 + np.sin(np.arange(cyl)*2.13+i)*.00012)*f0
 amps=(1+0.16*bank*np.cos(np.arange(cyl)*2.39+i))*(1-0.14*bank*stagger)
 E=(amps[:,None]*np.exp(-2j*np.pi*(loc+delays)[:,None]*h)).sum(0)
 def reson(f,q): return 1/(1-(freq/f)**2+1j*freq/(q*f))
 # Exhaust tube resonance + body resonance, reflection delay and intake overtones.
 primary=(.7*reson(f1,1.1)+.54*reson(f2,1.7)+.34*top*reson(f3,1.5))
 echo=(1+.30*damp*np.exp(-2j*np.pi*freq*(.0016+i%4*.00043))-.16*np.exp(-2j*np.pi*freq*.0034))
 pulse=(1+1j*freq/150)*(1+1j*freq/(750+top*440+k*220))**-2
 spec=E*primary*echo*pulse
 spec[0]=0;spec[freq>11000]=0
 w=np.fft.irfft(spec,N)
 # Retain the individual engine's waveform and moderate its level without hard clipping.
 w=w/(np.sqrt(np.mean(w*w))+1e-9)*39
 w=108*np.tanh(w/108)
 return np.round(w).astype(np.int8)
allw=np.stack([[cycle(i,p,k) for k in range(K)] for i,p in enumerate(profiles)])
# Separate recorded-like transient synthesis: acyclic damped pressure wave, low resonant tail and gritty attack.
POPN=1024
pops=[]
t=np.arange(POPN)/44100
for i in range(8):
 f=150+i*38
 n=rng.normal(size=POPN)
 n=np.convolve(n,[.15,.35,.35,.15],mode='same')
 wo=np.sin(2*np.pi*f*t)*np.exp(-t/(.008+i*.001))
 wo+=.48*np.sin(2*np.pi*(f*2.35)*t)*np.exp(-t/.004)
 wo+=.95*n*np.exp(-t/.0025)
 wo*=np.minimum(t/.0006,1)
 wo*=np.maximum(0,1-t/t[-1])**.25
 pops.append(np.round(110*wo/(np.max(np.abs(wo))+1e-9)).astype(np.int8))
def output_arr(f,name,arr):
 flat=np.array(arr,dtype=np.int8).ravel()
 f.write(f'static const int8_t {name}[{len(flat)}]={{\n')
 for j in range(0,len(flat),32):f.write(','.join(map(str,flat[j:j+32]))+',\n')
 f.write('};\n')
with (root/'app/audio_assets.h').open('w') as f:
 f.write('/* Generated original pressure waveforms: 23 vehicles, 6 RPM ranges, 512 samples. */\n#define REV_WAVE_N 512\n#define REV_WAVE_K 6\n#define REV_POP_N 1024\n')
 output_arr(f,'rev_waves',allw)
 output_arr(f,'rev_bangs',np.stack(pops))
print('audio:',allw.shape,'+ 8 overrun transients;',allw.nbytes+8*POPN,'bytes')
