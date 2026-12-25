/* Original engine acoustics using precomputed individual pressure cycles at six RPM ranges.
 * Dynamic exhaust filtering, load, boost, gear cut, overrun impulses and mic environment.
 * No captured vehicle recordings and no claims of measured acoustic fidelity. */
#include "audio_assets.h"
static volatile uint32_t au_car,au_rpm,au_throttle,au_brake,au_speed,au_stage,au_exhaust,au_pops,au_strength,au_cold_serial,au_cut,au_release,au_flash,au_shift,au_env,au_boost,au_temp,au_muted;
static uint32_t dsp_phase,dsp_oldrpm,dsp_whine,dsp_seed=0x8e17a63du,dsp_serial,dsp_lastrel,dsp_lastshift,dsp_echo_pos,dsp_pop_at,dsp_pop_left,dsp_pop_wait,dsp_pop_i,dsp_pop_variant,dsp_crank_phase;
static int32_t dsp_gain,dsp_fade,dsp_body,dsp_edge,dsp_noise,dsp_whirl,dsp_pop_gain,dsp_level,dsp_boost_lp,dsp_pulse,dsp_idle_mix;
static int16_t dsp_echo[2048];
static int8_t dsp_wave_cache[REV_WAVE_N*2],dsp_pop_cache[REV_POP_N];
static uint32_t dsp_wave_key=0xffffffffu,dsp_muted_prev,dsp_env_prev;
static int32_t dsp_dc,dsp_clear;
static uint32_t rev_rng(uint32_t *p){uint32_t x=*p;if(!x)x=0x8e17a63du;x^=x<<13;x^=x>>17;x^=x<<5;return *p=x;}
static inline int32_t rtri(uint32_t p){uint32_t q=p>>23;return (int32_t)(q<256?q:511-q)-128;}
static inline int32_t rsine(uint32_t p){int32_t t=rtri(p);return t*(256-(t<0?-t:t))>>7;}
static inline int32_t rsat(int32_t x,int32_t lo,int32_t hi){return x<lo?lo:x>hi?hi:x;}
static inline int32_t sample_cycle(const int8_t *w,uint32_t phase){
 unsigned i=phase>>23; int32_t f=(int32_t)((phase>>15)&255u);
 // The interpolation fraction MUST be signed: unsigned multiplication turns negative
 // pressure samples into enormous positive steps before the right shift.
 return ((int32_t)w[i]*(256-f)+(int32_t)w[(i+1)&511u]*f)>>8;
}
static inline int32_t softlimit(int32_t x){
 int32_t a=x<0?-x:x;if(a>1050)a=1050+((a-1050)>>2);if(a>1500)a=1500;return x<0?-a:a;
}
void app_render(int32_t *lr,uint32_t n,uint32_t gain){
 unsigned idx=au_car<REV_COUNT?au_car:0,stage=au_stage,ex=au_exhaust&3,th=au_throttle,pops=au_pops,strength=au_strength,cut=au_cut,env=au_env;
 unsigned rpm=au_rpm,boost=au_boost,temp=au_temp,muted=au_muted,brake=au_brake,speed=au_speed;
 if(muted)stage=R_OFF;
 if(stage==R_OFF||!pops||!strength)dsp_pop_at=dsp_pop_left=dsp_pop_wait=0;
 const rev_profile *p=&rev_cars[idx];
 if(dsp_serial!=au_cold_serial){
  dsp_serial=au_cold_serial;dsp_phase=dsp_whine=dsp_crank_phase=dsp_echo_pos=0;dsp_oldrpm=rpm*256;dsp_seed=0x8e17a63du+idx*0x9e3779b9u;
  dsp_dc=dsp_clear=0;dsp_wave_key=0xffffffffu;dsp_fade=dsp_body=dsp_edge=dsp_noise=dsp_whirl=dsp_level=dsp_boost_lp=dsp_pulse=0;dsp_idle_mix=65536;dsp_pop_left=dsp_pop_wait=dsp_pop_i=0;dsp_pop_at=0;dsp_lastshift=au_shift;dsp_lastrel=au_release;memset(dsp_echo,0,sizeof dsp_echo);
 }
 if(muted!=dsp_muted_prev){
  dsp_muted_prev=muted;dsp_pop_left=dsp_pop_wait=dsp_pop_at=0;dsp_lastrel=au_release;dsp_lastshift=au_shift;
  if(muted)memset(dsp_echo,0,sizeof dsp_echo);
 }
 if(env!=dsp_env_prev){dsp_env_prev=env;memset(dsp_echo,0,sizeof dsp_echo);}
 if(stage==R_OFF&&dsp_fade<2){memset(lr,0,n*2u*sizeof(*lr));dsp_lastrel=au_release;dsp_lastshift=au_shift;return;}
 if(!muted&&(dsp_lastrel!=au_release||dsp_lastshift!=au_shift)){
  unsigned shift=dsp_lastshift!=au_shift;
  dsp_lastrel=au_release;dsp_lastshift=au_shift;
  if(!brake&&pops&&p->boost!=BOOST_EV&&strength&&rpm>p->idle+420){
   dsp_pop_left=shift?1:pops==1?2:pops==2?4:3;
   if(!dsp_pop_at)dsp_pop_wait=150+(dsp_seed&1023u);
  }
 }
 unsigned idle=p->idle,lim=p->limit;
 unsigned mixpos=rpm<=idle?0:((rpm-idle)*1280u)/(lim>idle?lim-idle:1);if(mixpos>1280)mixpos=1280;
 unsigned wi=mixpos>>8,wf=mixpos&255u;if(wi>=5){wi=4;wf=255;}
 // Cache the current adjacent pressure tables in RAM, so per-sample playback doesn't compete
 // for random flash reads with the image renderer. 
 unsigned key=idx*REV_WAVE_K+wi;
 if(key!=dsp_wave_key){memcpy(dsp_wave_cache,rev_waves+key*REV_WAVE_N,sizeof dsp_wave_cache);dsp_wave_key=key;}
 const int8_t *wave=dsp_wave_cache,*wave2=wave+REV_WAVE_N;
 /* Use the existing quiet starter rumble as part of a continuous low-RPM blend.
  * Blend into the full engine cycle as load/RPM rise rather than jumping at ignition. */
 unsigned target_level=stage==R_OFF?0:145+((mixpos<380?mixpos:380)*140/380)+th*4;
 /* Let each car's own pressure waveform dominate idle, without changing crank or high RPM. */
 int32_t idle_character=68+p->rough/4;
 int32_t idle_mix=stage==R_CRANK?256:rsat(idle_character-(int32_t)mixpos*idle_character/410-(int32_t)th*2,0,idle_character);
 /* Braking cuts load and chokes the engine; no repeated brake samples, no new exhaust burst. */
 if(brake){dsp_pop_left=dsp_pop_wait=0;if(rpm>idle+150||speed>100)target_level=target_level*(256-brake)/256;}
 if(cut)target_level/=5;
 int32_t target_phase=(int32_t)(rpm*256u);
 unsigned sc=p->boost==BOOST_SC,ev=p->boost==BOOST_EV;
 for(unsigned i=0;i<n;i++){
  uint32_t noise=rev_rng(&dsp_seed);int32_t nz=(int32_t)(noise>>24)-128;int32_t sample=0;
  dsp_gain+=((int32_t)(gain<<8)-dsp_gain)>>6;
  dsp_fade+=((stage==R_OFF?0:256)-dsp_fade)>>5;
  dsp_level+=((int32_t)target_level-dsp_level)>>5;
  dsp_idle_mix+=(idle_mix*256-dsp_idle_mix)>>7;
  dsp_oldrpm=(uint32_t)((int32_t)dsp_oldrpm+((target_phase-(int32_t)dsp_oldrpm)>>6));
  uint32_t r=dsp_oldrpm>>8;
  dsp_phase+=r*812u;
  dsp_noise+=(nz-dsp_noise)>>3;
  if(ev){
   dsp_whine+=3900000u+r*3400u;dsp_whirl+=(rsine(dsp_whine)-dsp_whirl)>>2;
   sample=(dsp_whirl*3+rsine(dsp_whine*3u))*((int32_t)th+5)/160;
   if(stage==R_CRANK||stage==R_CATCH)sample+=rsine(dsp_whine/2u)/6;
  }else if(stage==R_CRANK){
   dsp_crank_phase+=9800000u+(idx%5u)*930000u+r*1200u;
   int32_t crank=rsine(dsp_crank_phase)+rsine(dsp_crank_phase*3u)/3;
   sample=crank*(110+rsine(dsp_phase*p->pulses)/2)/100+dsp_noise;
  }else{
   int32_t a=sample_cycle(wave,dsp_phase),w=a;
   if(wf){int32_t b=sample_cycle(wave2,dsp_phase);w=(a*(256-(int)wf)+b*(int)wf)>>8;}
   // Natural cycle-to-cycle turbulence and asymmetric load variation.
   int32_t rough=rsine(dsp_phase*(p->pulses==5?2u:1u));
   w+=(w*rough*(int)p->rough)>>17;
   int32_t signal=w*dsp_level/82;
   dsp_body+=(signal-dsp_body)>>(ex==3?5:ex==0?3:2);
   dsp_edge+=(signal-dsp_edge)>>2;
   int32_t air=signal-dsp_edge;
   if(ex==0)sample=(signal*6+dsp_body*2)/8;
   else if(ex==1)sample=(signal*7+dsp_body*2+air)/8;
   else if(ex==2)sample=(signal*8+air*2)/8;
   else sample=(signal+dsp_body*3)/7;
   // Less mechanical chatter when warm; load-dependent intake and exhaust air.
   sample+=dsp_noise*(2+(int)th/25+(temp<55?2:0))/18;
   if(dsp_idle_mix>=256){
    dsp_crank_phase+=9800000u+(idx%5u)*930000u+r*1200u;
    int32_t rumble=(rsine(dsp_crank_phase)+rsine(dsp_crank_phase*3u)/3)*(110+rsine(dsp_phase*p->pulses)/2)/100+dsp_noise;
    int32_t blend=dsp_idle_mix>>8;sample=(sample*(256-blend)+rumble*blend)>>8;
   }
   if(boost){
    dsp_boost_lp+=((int32_t)boost*8-dsp_boost_lp)>>7;
    dsp_whine+=12000000u+r*(sc?21000u:11000u)+(uint32_t)dsp_boost_lp*7000u;
    sample+=rsine(dsp_whine)*(dsp_boost_lp*(sc?3:2))/3072;
    sample+=dsp_noise*dsp_boost_lp/7200;
   }else dsp_boost_lp-=dsp_boost_lp>>7;
   if(dsp_pop_left&&dsp_pop_wait){dsp_pop_wait--;if(!dsp_pop_wait){
     dsp_pop_variant=pops==1?((noise>>17)&2u):pops==2?(1u|((noise>>17)&2u)):((noise>>17)&3u);memcpy(dsp_pop_cache,rev_bangs+dsp_pop_variant*REV_POP_N,REV_POP_N);dsp_pop_i=0;dsp_pop_at=1;
     unsigned base=pops==1?350:pops==2?560:780;
     dsp_pop_gain=(int32_t)base*(40+(int)strength)/100;
     dsp_pop_gain=dsp_pop_gain*(ex==2?125:ex==3?60:ex==1?110:95)/100;
     dsp_pop_gain=dsp_pop_gain*(86+(int)(noise&31))/100;
     au_flash++;dsp_pop_left--;
   }}
   if(dsp_pop_at){
    if(brake&&dsp_pop_gain>0)dsp_pop_gain-=1+(dsp_pop_gain>>5);
    unsigned j=dsp_pop_i>>1;
    int32_t v=dsp_pop_cache[j];if((dsp_pop_i&1u)&&j+1<REV_POP_N)v=(v+dsp_pop_cache[j+1])/2;
    // Keep the transient in front of the motor; smoothly release the duck with its envelope.
    int32_t duck=rsat((int32_t)(dsp_pop_i<128?dsp_pop_i:REV_POP_N*2-dsp_pop_i),0,128);
    sample=sample*(512-duck)/512+v*dsp_pop_gain/110;
    if(++dsp_pop_i>=REV_POP_N*2||dsp_pop_gain<=0){dsp_pop_at=0;dsp_pop_wait=brake?0:pops==2?250+(noise&511u):1100+(noise&4095u);}
   }
   // Turbo pressure release: softer filtered hiss, distinct from an exhaust bang.
   if(!th&&dsp_boost_lp>80)sample+=dsp_noise*dsp_boost_lp/4600;
  }
  // Cabin attenuates high frequency; tunnel has a short reflected tail.
  if(env==1){dsp_pulse+=(sample-dsp_pulse)>>3;sample=(sample+dsp_pulse*3)/5;}
  if(env==2){
   int32_t delayed=dsp_echo[(dsp_echo_pos+511)&2047u];dsp_echo[dsp_echo_pos]=(int16_t)rsat(sample+delayed/4,-1400,1400);
   dsp_echo_pos=(dsp_echo_pos+1)&2047u;sample=(sample*8+delayed*2)/9;
  }
  // Gentle DC removal and high-frequency smoothing, designed for the FM-1's tiny speaker.
  dsp_dc+=((sample*256-dsp_dc)>>7);sample-=dsp_dc>>8;
  dsp_clear+=((sample*256-dsp_clear)>>2);sample=(sample*3+(dsp_clear>>8))/4;
  sample=softlimit((sample*dsp_fade)>>8);
  if(stage==R_OFF&&dsp_fade<2)sample=0;
  int32_t v=sample*(dsp_gain>>8);lr[2*i]=v;lr[2*i+1]=v;
 }
}
