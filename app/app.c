/* SPDX-License-Identifier: MPL-2.0
 * TURBO GUYS original offline engine & driving simulation. */
#include "profiles.h"
#include "drive_specs.h"
#include "art_assets.h"
#define REV_MAGIC 0x52455631u
#define RB(b) (1u<<(b))
#define RWHITE RGB(236,241,246)
#define RGRAY RGB(152,163,177)
#define RBLACK RGB(8,11,15)
#define RRED RGB(250,62,49)
#define RMAX(a,b) ((a)>(b)?(a):(b))
#define RMIN(a,b) ((a)<(b)?(a):(b))
enum {R_OFF,R_CRANK,R_CATCH,R_RUN};
enum {P_DRIVE,P_HOME,P_GARAGE,P_DYNO,P_RECORDS,P_DEVICE,P_SETTINGS,P_GUIDE,P_CONFIRM};
enum {RESET_TIMES,RESET_USAGE,RESET_FACTORY,RESET_DAY};
enum {D_FREE,D_AUTO,D_MANUAL};
enum {PWR_NORMAL,PWR_WARN,PWR_ECO,PWR_PROTECT};
/* Conservative test thresholds in filtered ADC counts, not calibrated volts.
 * Base firmware uses 531 as its first bar; stop above that floor. */
#define BAT_WARN 550
#define BAT_ECO 541
#define BAT_STOP 535
#define BAT_FLASH_MIN 556
#define BAT_SAMPLE_MS 250u
#define BAT_DEBOUNCE_MS 4000u
#define SCREEN_IDLE_MS 60000u
#define SCREEN_ECO_IDLE_MS 20000u
#define PROTECT_SCREEN_MS 12000u
static const char *const rev_exhausts[]={"STOCK","SPORT","STRAIGHT","MUFFLED"};
static const char *const rev_popnames[]={"OFF","BURBLE","CRACKLE","BANGS"};
static const char *const rev_envnames[]={"OUTSIDE","CABIN","TUNNEL"};
static const char *const rev_modes[]={"COMFORT","SPORT","SPORT+","TRACK"};
static const char *const rev_drives[]={"FREE REV","AUTO","MANUAL"};
static const char *const rev_turbos[]={"STOCK","STAGE 1","STAGE 2","BIG TURBO"};
static const char *const menu_items[]={"DRIVE","GARAGE","DYNO LAB","RECORDS","DEVICE","SETTINGS","CONTROLS"};
typedef struct {
 uint32_t magic;
 uint8_t exhaust[REV_COUNT],pops[REV_COUNT],strength[REV_COUNT]; /* v0.1 layout preserved */
 uint8_t turbo[REV_COUNT],env[REV_COUNT],mode[REV_COUNT];
 uint16_t highhp[REV_COUNT],hightrq[REV_COUNT];
 uint32_t best60[REV_COUNT],bestquarter[REV_COUNT],total_s,day_s;
 uint8_t units,skip_intro;
} rev_store;
static rev_store rs;
static struct {
 int car,selected,page,focus,menu,setting,guide,stage,rpm,throttle,prevth,brake,exhaust,pops,strength,turbo,env,mode,drive,gear,units,launch,boost,temp,dyno_peak,dyno_trq,flash,popseq,dirty,full,boot,boot_started,confirm_kind,confirm_from;
 uint16_t dyno_curve[24];
 uint32_t started,last,draw_at,keys,buttons,lim_at,shift_until,toast_until,toast_draw,boot_at,boot_draw,usage_at,save_at,session_s,warm_ms,run_ms,t60,tquarter,dist,bat_at,bat_base,bat_sample,bat_est_min,bat_percent,record,trust,bat_seconds;
 int speed;
 uint32_t power_at,power_candidate_at,activity_at,master_last,led_buttons,led_keys;
 uint8_t power,power_candidate,guard_saved,screen_dark,led_valid,led_glow;
 char toast[48];
} rv;
#include "audio_impl.h"
static unsigned rlen(const char *s){unsigned n=0;while(s[n])n++;return n;}
static void rcopy(char *d,const char *s,unsigned cap){unsigned n=0;while(n+1<cap&&s[n]){d[n]=s[n];n++;}d[n]=0;}
static void rcat(char *d,const char *s,unsigned cap){unsigned n=rlen(d);if(n<cap)rcopy(d+n,s,cap-n);}
static char *rnum(char *b,unsigned v){char t[14];unsigned n=0,k;do{t[n++]=(char)('0'+v%10);v/=10;}while(v);for(k=0;k<n;k++)b[k]=t[n-1-k];b[n]=0;return b;}
static int rwrap(int v,int n){v%=n;return v<0?v+n:v;}
static int rmove(int x,int target,int up,int dn,unsigned dt){int d=target-x,step=(d>=0?up:dn)*(int)dt/1000;if(step<1)step=1;if(d>step)return x+step;if(d< -step)return x-step;return target;}
static const rev_profile *rp(void){return &rev_cars[rv.car];}
static const drive_spec *dp(void){return &drive_specs[rv.car];}
static void rev_msg(const char *s){rcopy(rv.toast,s,sizeof rv.toast);rv.toast_until=plat_ms()+1800;rv.toast_draw=0;rv.dirty=1;}
#ifdef PLAT_HOST
static int rev_test_raw=-1,rev_test_usb=0;
#endif
static int rev_raw(void){
#ifdef PLAT_HOST
 if(rev_test_raw>=0)return rev_test_raw;
#endif
 return plat_battery_raw();
}
static int rev_bars(void){
#ifdef PLAT_HOST
 if(rev_test_usb)return 4;
 if(rev_test_raw>=0)return rev_test_raw?(rev_test_raw>=531)+(rev_test_raw>=561)+(rev_test_raw>=591):-1;
#endif
 return plat_battery();
}
static int can_write(void){
 int raw=rev_raw();
 return rv.power!=PWR_PROTECT&&(rev_bars()==4||(rv.power==PWR_NORMAL&&raw>=BAT_FLASH_MIN));
}
static int save_settings(int toast){
 if(!can_write()){if(toast)rev_msg("CHARGE BEFORE SAVING");return -1;}
 rs.exhaust[rv.car]=rv.exhaust;rs.pops[rv.car]=rv.pops;rs.strength[rv.car]=rv.strength;
 rs.turbo[rv.car]=rv.turbo;rs.env[rv.car]=rv.env;rs.mode[rv.car]=rv.mode;rs.units=rv.units;
 int e=plat_store_save(OBJ_REV,&rs,sizeof rs);rv.save_at=plat_ms();
 if(toast)rev_msg(e?"Save failed":"BUILD SAVED");
 return e;
}
static void defaults(void){memset(&rs,0,sizeof rs);rs.magic=REV_MAGIC;for(unsigned i=0;i<REV_COUNT;i++)rs.strength[i]=55;}
void app_init(void){
 memset(&rs,0,sizeof rs);int n=plat_store_load(OBJ_REV,&rs,sizeof rs);
 if(n<4||rs.magic!=REV_MAGIC)defaults();
 for(unsigned i=0;i<REV_COUNT;i++){
  if(rs.exhaust[i]>3)rs.exhaust[i]=0;if(rs.pops[i]>3)rs.pops[i]=0;if(rs.strength[i]>100)rs.strength[i]=55;
  if(rs.turbo[i]>3)rs.turbo[i]=0;if(rs.env[i]>2)rs.env[i]=0;if(rs.mode[i]>3)rs.mode[i]=0;
 }
 if(rs.units>1)rs.units=0;if(rs.skip_intro>1)rs.skip_intro=0;
}
static void rev_publish(void){
 au_muted=rv.power==PWR_PROTECT||(rv.page!=P_DRIVE&&rv.page!=P_DYNO&&!rv.boot);au_car=rv.car;au_rpm=rv.rpm;au_stage=rv.stage;au_throttle=rv.throttle;au_brake=rv.brake;au_speed=rv.speed;au_exhaust=rv.exhaust;au_pops=rv.pops;au_strength=rv.strength;au_env=rv.env;au_temp=rv.temp;au_boost=rv.boost;
}
static void reset_run(void){rv.speed=0;rv.gear=1;rv.launch=0;rv.brake=0;rv.run_ms=rv.t60=rv.tquarter=rv.dist=0;rv.shift_until=0;}
static void rev_start(int car){
 rv.toast_until=0;rv.car=rwrap(car,REV_COUNT);rv.selected=rv.car;rv.page=P_DRIVE;rv.exhaust=rs.exhaust[rv.car];rv.pops=rs.pops[rv.car];rv.strength=rs.strength[rv.car];rv.turbo=rs.turbo[rv.car];rv.env=rs.env[rv.car];rv.mode=rs.mode[rv.car];
 rv.stage=R_CRANK;rv.rpm=rp()->boost==BOOST_EV?0:185;rv.throttle=rv.prevth=0;rv.started=rv.last=plat_ms();rv.lim_at=0;rv.dirty=rv.full=1;rv.flash=0;
 rv.temp=20;rv.warm_ms=0;rv.boost=0;reset_run();rv.dyno_peak=rv.dyno_trq=0;memset(rv.dyno_curve,0,sizeof rv.dyno_curve);au_cut=0;au_cold_serial++;rev_publish();
}
static void rev_stop(void){rv.stage=R_OFF;rv.rpm=0;rv.throttle=0;rv.boost=0;reset_run();rv.dirty=rv.full=1;rev_publish();}
void app_panic(void){rev_stop();}
/* Keep the platform and USB updater alive; no undocumented rail manipulation. */
static void screen_set(int dark){
 if(rv.screen_dark==(unsigned)dark)return;
 rv.screen_dark=(uint8_t)dark;plat_backlight(!dark);
 if(!dark)rv.full=rv.dirty=1;
}
static void power_poll(uint32_t now){
 if(rv.power_at&&now-rv.power_at<BAT_SAMPLE_MS)return;
 rv.power_at=now;
 int raw=rev_raw(),usb=rev_bars()==4;
 if(usb){
  rv.power_candidate=PWR_NORMAL;rv.power_candidate_at=now;
  if(rv.power!=PWR_NORMAL){
   int stopped=rv.power==PWR_PROTECT;
   rv.power=PWR_NORMAL;rv.guard_saved=0;rv.led_valid=0;rv.bat_at=0;
   rv.activity_at=now;screen_set(0);rv.full=rv.dirty=1;
   if(stopped){rv.page=P_HOME;rv.menu=0;rv.last=rv.usage_at=now;rev_publish();}
   rev_msg("USB POWER CONNECTED");
  }
  return;
 }
 if(raw<=0){rv.power_candidate=rv.power;rv.power_candidate_at=now;return;}
 int want=raw<=BAT_STOP?PWR_PROTECT:raw<=BAT_ECO?PWR_ECO:raw<=BAT_WARN?PWR_WARN:PWR_NORMAL;
 /* A brief heavy-load sag should not cause a shutdown. Once protection
  * is entered, latch until USB host power or a physical restart. */
 if(rv.power==PWR_PROTECT||want==rv.power||
    (want<rv.power&&raw<(rv.power==PWR_ECO?BAT_ECO+6:BAT_WARN+6))){
  rv.power_candidate=rv.power;rv.power_candidate_at=now;return;
 }
 if(rv.power_candidate!=want){rv.power_candidate=want;rv.power_candidate_at=now;}
 if(raw>520&&now-rv.power_candidate_at<(want==PWR_WARN&&rv.power==PWR_NORMAL?1250u:BAT_DEBOUNCE_MS))return;
 /* No automatic flash erase/program at low voltage; retain earlier valid saves. */
 rv.power=(uint8_t)want;rv.led_valid=0;rv.full=rv.dirty=1;rv.bat_at=0;
 rv.activity_at=now;screen_set(0);
 if(want==PWR_PROTECT){
  rv.boot=0;rv.boot_started=1;rv.toast_until=0;rv.page=P_HOME;rv.menu=0;rev_stop();rv.usage_at=now;plat_lights(0,0,0,0,0);
 }else rev_msg(want==PWR_NORMAL?"BATTERY STABLE":want==PWR_ECO?"LOW BATTERY - ECO MODE":"LOW BATTERY - CHARGE SOON");
}
void app_say(const char *a,const char *b){char t[48];rcopy(t,a,sizeof t);rcat(t," ",sizeof t);rcat(t,b,sizeof t);rev_msg(t);}
static int e_mph(void){return rv.speed/100;}
static int show_speed(void){return rv.units?(rv.speed*161/10000):e_mph();}
static int gear_end(int g){
 unsigned ng=dp()->gears;
 if(ng<=1)return dp()->mph*100;
 // Gear fractions of modeled top speed: short first gear, broader high gears.
 static const uint8_t ends[9][8]={
 {100},{55,100},{43,69,100},{33,55,77,100},{29,46,64,82,100},{26,42,58,72,87,100},{24,38,51,64,76,89,100},{22,34,46,57,68,79,90,100},{22,34,46,57,68,79,90,100}};
 if(g<1)g=1;if(g>(int)ng)g=ng;
 return dp()->mph*ends[ng-1][g-1];
}
static void shift_to(int gear,uint32_t now){
 int max=dp()->gears;gear=clamp(gear,0,max);
 if(gear==rv.gear)return;
 if(gear<rv.gear&&gear>0&&rv.speed>gear_end(gear)*105/100){rev_msg("DOWNSHIFT LOCKOUT");return;}
 rv.gear=gear;rv.shift_until=now+145;au_shift++;rv.dirty=1;
}
static int power_model(void){
 const rev_profile *p=rp();int k=clamp(rv.rpm*100/p->limit,0,100);
 int torque=k<35?50+k*50/35:k<75?100:100-(k-75)*28/25;
 int curve=clamp(k*torque/76,0,100);
 if(p->boost==BOOST_EV)curve=k<35?k*100/35:k<65?100:100-(k-65)/2;
 int tune=rv.turbo*9+(rv.exhaust==2?3:rv.exhaust==1?2:0);
 int hp=(int)dp()->hp*(100+tune)/100;
 return hp*curve*rv.throttle/10000;
}
static void update_records(uint32_t dt){
 if(rv.speed<=15&&!rv.throttle){rv.run_ms=rv.t60=rv.tquarter=rv.dist=0;return;}
 if(!rv.run_ms&&rv.throttle&&!rv.launch)rv.run_ms=1;
 if(!rv.run_ms)return;
 rv.run_ms+=dt;
 rv.dist+=(uint32_t)(rv.speed*447*(int)dt/100000);
 if(rv.speed>=6000&&!rv.t60){rv.t60=rv.run_ms;if(!rs.best60[rv.car]||rv.t60<rs.best60[rv.car]){rs.best60[rv.car]=rv.t60;rv.record=1;rev_msg("NEW 0-60 RECORD");}}
 if(rv.dist>=402336&&!rv.tquarter){rv.tquarter=rv.run_ms;if(!rs.bestquarter[rv.car]||rv.tquarter<rs.bestquarter[rv.car]){rs.bestquarter[rv.car]=rv.tquarter;rv.record=1;rev_msg("NEW 1/4 MILE RECORD");}}
 if(rv.run_ms>3600000u)rv.run_ms=3600000u;
}
static void physics(uint32_t now,unsigned dt){
 const rev_profile *p=rp();const drive_spec *d=dp();
 int old=rv.rpm;
 if(rv.drive==D_FREE||rv.page==P_DYNO||rv.gear==0){
  int target=p->idle+(p->limit-p->idle)*rv.throttle/100;
  if(rv.mode==0)target=p->idle+(target-p->idle)*94/100;
  rv.rpm=rmove(rv.rpm,target,p->rise+(p->rise*rv.throttle/300),p->fall+rv.brake*25,dt);
  if(rv.drive==D_FREE||rv.page==P_DYNO)rv.speed=0;
  else rv.speed=rmove(rv.speed,0,1,180+rv.brake*53,dt);
  if(rv.throttle>=96&&rv.rpm>=p->limit-60&&p->boost!=BOOST_EV){if(now-rv.lim_at>95){rv.lim_at=now;rv.rpm-=p->limit>12000?430:170;}au_cut=(now-rv.lim_at<45);}else au_cut=0;
 }else{
  if(rv.brake)rv.launch=0;
  if(rv.launch&&rv.speed<50){rv.rpm=rmove(rv.rpm,rv.throttle?RMAX(p->idle,p->limit*48/100):p->idle,p->rise,p->fall,dt);au_cut=0;return;}
  int gend=gear_end(rv.gear),target=RMAX((int)p->idle,rv.speed*p->limit/RMAX(1,gend));
  int slip=rv.throttle>0&&rv.speed<900?(900-rv.speed)*p->limit/4500:0;
  target=clamp(target+slip,p->idle,p->limit);
  int shift=(int32_t)(rv.shift_until-now)>0;
  if(rv.drive==D_AUTO&&d->gears>1&&!shift){
   int threshold=rv.mode==0?80:rv.mode==1?88:rv.mode==2?94:97;
   if(rv.gear<d->gears&&rv.speed>150&&rv.throttle&&target>p->limit*threshold/100){shift_to(rv.gear+1,now);shift=1;gend=gear_end(rv.gear);target=RMAX((int)p->idle,rv.speed*p->limit/RMAX(1,gend));}
   else if(rv.gear>1&&target<p->limit*30/100&&rv.speed<gear_end(rv.gear-1)*76/100){shift_to(rv.gear-1,now);shift=1;}
  }
  rv.rpm=rmove(rv.rpm,target,p->rise*2,p->fall*4,dt);
  int traction=clamp(620+d->hp*2600/(int)d->kg+rv.turbo*85,650,2180);
  int drag=150+(rv.speed/100)*(rv.speed/100)/16;
  int accel=traction*rv.throttle/100*(110-((rv.gear-1)*6))/100;
  if(rv.mode==0)accel=accel*84/100;else if(rv.mode==3)accel=accel*109/100;
  if(shift)accel/=12;
  // Long top gears and higher simulated aerodynamic drag.
  int vmax=RMIN((int)d->mph*100,gend);
  if(rv.speed>vmax*88/100)accel=accel*RMAX(0,vmax-rv.speed)/RMAX(1,vmax*12/100);
  if(rv.brake)accel=-300-rv.brake*53-drag/2;
  else if(!rv.throttle)accel=-150-drag/2;
  else accel-=drag/3;
  rv.speed=clamp(rv.speed+accel*(int)dt/1000,0,vmax);
  au_cut=shift||(rv.throttle>90&&rv.rpm>=p->limit-20&&p->boost!=BOOST_EV);
  update_records(dt);rv.dirty=1;
 }
 if(rv.rpm!=old)rv.dirty=1;
}
static void update_usage(uint32_t now){
 if(now-rv.usage_at>=1000){unsigned t=(now-rv.usage_at)/1000;rv.usage_at+=t*1000;rv.session_s+=t;rs.total_s+=t;rs.day_s+=t;if(rv.page==P_DEVICE)rv.dirty=1;}
 // Only periodic checkpoints and explicit SAVE; avoid excessive flash wear.
 if(now-rv.save_at>180000u&&can_write()&&(rv.stage==R_OFF||(!rv.boot&&rv.page!=P_DRIVE&&rv.page!=P_DYNO))){save_settings(0);}
 if(now-rv.bat_at>=5000u||!rv.bat_at){
  rv.bat_at=now;int bars=rev_bars();int raw=rev_raw();unsigned oldbat=rv.bat_percent;
  if(bars==4){rv.bat_base=0;rv.bat_seconds=0;rv.bat_est_min=0;rv.trust=0;rv.bat_percent=101;}
  else if(raw>0){rv.bat_percent=clamp((raw-531)*100/89,0,100);
   if(!rv.bat_base){rv.bat_base=raw;rv.bat_sample=now;}
   rv.bat_seconds=(now-rv.bat_sample)/1000;
   if(rv.bat_seconds>=180&&rv.bat_base>(unsigned)(raw+4)){
    rv.bat_est_min=clamp((raw-531)*(int)rv.bat_seconds/(int)(rv.bat_base-raw)/60,0,720);
    rv.trust=1;
   }
   if(raw>(int)rv.bat_base+7){rv.bat_base=raw;rv.bat_sample=now;rv.trust=0;}
  }else rv.bat_percent=102;
  if(oldbat!=rv.bat_percent||rv.page==P_DEVICE)rv.dirty=rv.full=1;
 }
}
static void rev_tick(uint32_t now){
 update_usage(now);
 unsigned dt=now-rv.last;if(!dt)return;if(dt>100)dt=100;rv.last=now;const rev_profile*p=rp();int oldrpm=rv.rpm,oldstage=rv.stage;
 /* Menus are silent: freeze the background drivetrain instead of simulating
  * and invalidating an invisible dashboard 60 times a second. */
 if(!rv.boot&&rv.page!=P_DRIVE&&rv.page!=P_DYNO){rev_publish();return;}
 if(rv.stage==R_CRANK){
  if(now-rv.started>=p->crank){rv.stage=R_CATCH;rv.started=now;}
  else if(p->boost!=BOOST_EV)rv.rpm=185+((now-rv.started)/47%4)*16;
 }
 if(rv.stage==R_CATCH){
  if(p->boost==BOOST_EV){rv.rpm=0;if(now-rv.started>450)rv.stage=R_RUN;}
  else{uint32_t e=now-rv.started;int target=e<320?p->flare:p->idle;rv.rpm=rmove(rv.rpm,target,7800,1850,dt);if(e>1200&&rv.rpm<=p->idle+80)rv.stage=R_RUN;}
 }
 if(rv.stage==R_RUN){
  /* No drivetrain math at a settled, stationary idle. Preserve launch, neutral, automatic downshifts,
   * shift cut timers, RPM dynamics, records and full physics whenever moving or a pedal is held. */
  if(rv.rpm!=p->idle||rv.throttle||rv.brake||rv.speed||rv.launch||
     (rv.drive==D_AUTO&&rv.gear>1)||(int32_t)(rv.shift_until-now)>0)physics(now,dt);
  else au_cut=0;
 }
 if(rv.stage==R_OFF){rv.rpm=rv.throttle=rv.boost=0;au_cut=0;}
 else{
  rv.warm_ms=RMIN(rv.warm_ms+dt,180000u);rv.temp=20+rv.warm_ms/2500;
  int wanted=p->boost==BOOST_EV?0:((int)dp()->stock_boost+rv.turbo*7)*rv.throttle*10/100;
  if(p->boost!=BOOST_SC)wanted=wanted*clamp(rv.rpm*150/p->limit,0,100)/100;
  rv.boost=rmove(rv.boost,wanted,p->boost==BOOST_SC?700:220,600,dt);
 }
 if((rv.page==P_DRIVE||rv.page==P_DYNO)&&rv.prevth>=40&&rv.throttle<15&&!rv.brake&&rv.rpm>p->idle+600&&rv.stage==R_RUN)au_release++;
 rv.prevth=rv.throttle;
 if(rv.page==P_DYNO&&rv.stage==R_RUN&&rv.throttle){
  int hp=power_model(),trq=p->boost==BOOST_EV?(hp*5252/RMAX(rv.rpm,1500)):hp*5252/RMAX(rv.rpm,300);
  if(hp>rv.dyno_peak){rv.dyno_peak=hp;if(hp>rs.highhp[rv.car]){rs.highhp[rv.car]=hp;rv.record=1;}}
  if(trq>rv.dyno_trq){rv.dyno_trq=trq;if(trq>rs.hightrq[rv.car])rs.hightrq[rv.car]=trq;}
  int k=clamp(rv.rpm*23/p->limit,0,23);rv.dyno_curve[k]=RMAX(rv.dyno_curve[k],hp);rv.dirty=1;
 }
 if(rv.rpm!=oldrpm||rv.stage!=oldstage)rv.dirty=1;
 if(au_flash!=(unsigned)rv.popseq){rv.popseq=au_flash;rv.flash=4;rv.dirty=1;}
 rev_publish();
}
static void page_set(int p){rv.toast_until=0;rv.page=p;rv.throttle=0;rv.prevth=0;rv.brake=0;au_muted=(p!=P_DRIVE&&p!=P_DYNO);rv.dirty=rv.full=1;if(p==P_GARAGE)rv.selected=rv.car;if(p==P_SETTINGS)rv.setting=0;if(p==P_GUIDE)rv.guide=0;}
static void open_confirm(int kind){
 rv.confirm_kind=kind;rv.confirm_from=rv.page;page_set(P_CONFIRM);
}
static void finish_confirm(int use){
 int from=rv.confirm_from,kind=rv.confirm_kind;
 if(!use){page_set(from);rev_msg("CANCELLED");return;}
 if(!can_write()){page_set(from);rev_msg("CHARGE BEFORE RESET");return;}
 if(kind==RESET_TIMES){memset(rs.best60,0,sizeof rs.best60);memset(rs.bestquarter,0,sizeof rs.bestquarter);reset_run();rv.record=0;}
 else if(kind==RESET_USAGE){rs.total_s=rs.day_s=rv.session_s=0;rv.usage_at=plat_ms();}
 else if(kind==RESET_DAY){rs.day_s=0;}
 else if(kind==RESET_FACTORY){
  defaults();rv.car=rv.selected=0;rv.exhaust=rv.pops=rv.turbo=rv.env=rv.mode=rv.drive=rv.units=rv.focus=0;rv.strength=55;
  rv.dyno_peak=rv.dyno_trq=rv.session_s=rv.record=0;memset(rv.dyno_curve,0,sizeof rv.dyno_curve);rv.usage_at=plat_ms();rev_stop();
 }
 int err=plat_store_save(OBJ_REV,&rs,sizeof rs);rv.save_at=plat_ms();
 page_set(from==P_CONFIRM?P_SETTINGS:from);
 rev_msg(err?"SAVE FAILED":kind==RESET_TIMES?"SAVED TIMES CLEARED":kind==RESET_USAGE?"USAGE CLEARED":kind==RESET_DAY?"DAILY TIME CLEARED":"FACTORY RESET DONE");
}
static void dyno_open(int car){
 if(car!=rv.car||rv.stage==R_OFF)rev_start(car);
 rv.drive=D_FREE;reset_run();rv.page=P_DYNO;au_muted=0;rv.dyno_peak=rv.dyno_trq=0;memset(rv.dyno_curve,0,sizeof rv.dyno_curve);rv.throttle=0;rv.dirty=rv.full=1;
}
static void boot_skip(void){if(!rv.boot)return;rv.boot=0;rv.boot_started=1;if(rv.stage==R_OFF)rev_start(0);rv.throttle=0;rv.full=rv.dirty=1;}
static void rev_input(void){
 uint32_t b=plat_buttons(),down=b&~rv.buttons,k=plat_keys(),kd=k&~rv.keys;rv.buttons=b;rv.keys=k;
 int sel=plat_enc(EN_SELECT),pre=plat_enc(EN_PRESET),algo=plat_enc(EN_ALGO),k1=plat_enc(EN_K1),k2=plat_enc(EN_K2),k3=plat_enc(EN_K3),k4=plat_enc(EN_K4);
 uint32_t now=plat_ms(),master=plat_master();
 int moving=master>rv.master_last+64u||master+64u<rv.master_last;
 int activity=down||kd||sel||pre||algo||k1||k2||k3||k4||moving;
 if(moving)rv.master_last=master;
 if(activity){rv.activity_at=now;if(rv.screen_dark){screen_set(0);return;}}
 if(rv.power==PWR_PROTECT)return;
 if(rv.boot){if(down||kd||sel||pre||algo)boot_skip();return;}
 if(rv.page==P_CONFIRM){if(down&RB(B_SAVE))finish_confirm(1);else if(down&(RB(B_HOME)|RB(B_GLO)|RB(B_PLAY)))finish_confirm(0);return;}
 if(down&RB(B_HOME)){
  if(rv.page==P_HOME)page_set(P_DRIVE);else{rv.menu=0;page_set(P_HOME);if(rv.record&&save_settings(0)==0)rv.record=0;}
  return;
 }
 if(down&RB(B_GLO)){page_set(rv.page==P_GUIDE?P_DRIVE:P_GUIDE);return;}
 if(rv.page==P_HOME){
  if(sel||pre||algo){rv.menu=rwrap(rv.menu+sel+pre+algo,7);rv.dirty=1;}
  if(down&(RB(B_PLAY)|RB(B_SEL))){if(rv.menu==2)dyno_open(rv.car);else{static const int p[]={P_DRIVE,P_GARAGE,P_DYNO,P_RECORDS,P_DEVICE,P_SETTINGS,P_GUIDE};page_set(p[rv.menu]);}}return;
 }
 if(rv.page==P_GARAGE){
  if(sel||pre||algo){rv.selected=rwrap(rv.selected+sel+pre+algo*5,REV_COUNT);rv.dirty=1;}
  if(down&RB(B_EDIT))dyno_open(rv.selected);
  if(down&(RB(B_PLAY)|RB(B_SEL)))rev_start(rv.selected);
  return;
 }
 if(rv.page==P_RECORDS){if(down&RB(B_REC)){open_confirm(RESET_TIMES);return;}if(sel||pre){rv.selected=rwrap(rv.selected+sel+pre,REV_COUNT);rv.dirty=1;}if(down&RB(B_PLAY))rev_start(rv.selected);return;}
 if(rv.page==P_DEVICE){if(down&RB(B_REC)){open_confirm(RESET_DAY);return;}if(down&RB(B_SAVE))save_settings(1);return;}
 if(rv.page==P_GUIDE){if(sel||pre||algo){rv.guide=rwrap(rv.guide+sel+pre+algo,2);rv.dirty=1;}if(down&RB(B_PLAY))page_set(P_DRIVE);return;}
 if(rv.page==P_SETTINGS){
  if(sel){rv.setting=rwrap(rv.setting+sel,10);rv.dirty=1;}
  if(rv.setting>=7){if(down&(RB(B_PLAY)|RB(B_SEL)))open_confirm(rv.setting==7?RESET_TIMES:rv.setting==8?RESET_USAGE:RESET_FACTORY);return;}
  int delta=pre+algo+k1+k2+k3+k4+((down&(RB(B_PLAY)|RB(B_SEL)))?1:0);
  if(delta){
   switch(rv.setting){case 0:rv.drive=rwrap(rv.drive+delta,3);reset_run();break;case 1:rv.units^=1;break;case 2:rv.mode=rwrap(rv.mode+delta,4);break;case 3:rv.env=rwrap(rv.env+delta,3);break;case 4:rv.turbo=rwrap(rv.turbo+delta,4);break;case 5:rs.skip_intro^=1;break;case 6:save_settings(1);break;}
   rv.dirty=1;
  }
  if(down&RB(B_SAVE))save_settings(1);return;
 }
 if(pre&&rv.page==P_DRIVE){rev_start(rv.car+pre);return;}
 if(down&RB(B_PLAY)){if(rv.stage==R_OFF){int pg=rv.page;rev_start(rv.car);rv.page=pg;}else rev_stop();return;}
 if(down&RB(B_REC)){if(rv.page==P_DYNO){rv.dyno_peak=rv.dyno_trq=0;memset(rv.dyno_curve,0,sizeof rv.dyno_curve);rv.dirty=1;}else rev_start(rv.car);return;}
 if(down&RB(B_EDIT)){if(rv.page==P_DYNO)page_set(P_DRIVE);else{rv.focus=!rv.focus;rv.dirty=rv.full=1;}}
 if(down&RB(B_ENV)){rv.drive=rwrap(rv.drive+1,3);reset_run();rv.dirty=rv.full=1;rev_msg(rev_drives[rv.drive]);}
 if(down&RB(B_SEQ)){rv.units^=1;rv.dirty=rv.full=1;}
 if(down&RB(B_SEL)&&rv.drive!=D_FREE&&rv.page==P_DRIVE&&rv.speed<50){rv.launch^=1;rev_msg(rv.launch?"LAUNCH CONTROL":"LAUNCH");rv.dirty=rv.full=1;}
 if(dp()->gears>1&&rv.page==P_DRIVE&&(down&(RB(B_OCTUP)|RB(B_OCTDN)))){
  if(rv.drive==D_FREE)rv.gear=1;
  rv.drive=D_MANUAL;shift_to(rv.gear+(down&RB(B_OCTUP)?1:-1),plat_ms());rv.full=rv.dirty=1;
 }
 if(down&RB(B_FX)){if(rp()->boost!=BOOST_EV){rv.exhaust=rwrap(rv.exhaust+1,4);rv.dirty=rv.full=1;}else rev_msg("ELECTRIC MOTOR");}
 if(down&RB(B_LFO)){if(rp()->boost==BOOST_EV)rev_msg("NO EXHAUST ON EV");else{rv.pops=rwrap(rv.pops+1,4);rv.dirty=rv.full=1;}}
 if((down&RB(B_ARP))||k4){if(rp()->boost!=BOOST_EV){rv.turbo=rwrap(rv.turbo+k4+((down&RB(B_ARP))?1:0),4);rv.dirty=rv.full=1;rev_msg(rev_turbos[rv.turbo]);}}
 if(k1||algo){rv.strength=clamp(rv.strength+5*(k1+algo),0,100);rv.dirty=rv.full=1;}
 if(k2){rv.env=rwrap(rv.env+k2,3);rv.dirty=rv.full=1;rev_msg(rev_envnames[rv.env]);}
 if(k3){rv.mode=rwrap(rv.mode+k3,4);rv.dirty=rv.full=1;rev_msg(rev_modes[rv.mode]);}
 if(down&RB(B_SAVE))save_settings(1);
 /* Three lowest keys: hard / medium / gentle brake. All others retain progressive gas. */
 int brake=(k&1u)?100:(k&2u)?65:(k&4u)?35:0;
 int throttle=0;for(int j=26;j>=3;j--)if(k&RB(j)){throttle=36+(j-3)*64/23;break;}
 if(rv.stage!=R_RUN)throttle=brake=0;
 if(brake)throttle=0;
 if(rv.throttle!=throttle||rv.brake!=brake||kd){rv.throttle=throttle;rv.brake=brake;rv.dirty=1;}
}
void app_input_only(void){rev_input();}
/* Graphics: small scanline strips, source palettes in flash. No full-frame or decoded
 * image allocations. All engine/car sprites are original generated illustrations. */
static uint16_t shade(uint16_t c,int n){int r=((c>>11)&31)*n/100,g=((c>>5)&63)*n/100,b=(c&31)*n/100;return (uint16_t)((clamp(r,0,31)<<11)|(clamp(g,0,63)<<5)|clamp(b,0,31));}
static int band_y;
static void line(int x,int y,int xx,int yy,uint16_t c){cv_line(x,y-band_y,xx,yy-band_y,c);}
static void box(int x,int y,int w,int h,uint16_t c){cv_rect(x,y-band_y,w,h,c);}
static void txt(int x,int y,const felucca_font_t *font,const char *s,uint16_t c){cv_text(x,y-band_y,font,s,c);}
static void right(int x,int y,const felucca_font_t *font,const char *s,uint16_t c){txt(x-text_w(font,s),y,font,s,c);}
static void center(int x,int y,const felucca_font_t *font,const char *s,uint16_t c){txt(x-text_w(font,s)/2,y,font,s,c);}
static void band(int y,int h,uint16_t bg){band_y=y;cv_begin(240,h,bg);}
static void send(void){cv_blit(0,band_y);}
static void art_draw(const uint16_t *pal,const uint8_t *pix,int idx,int w,int h,int x,int y,int transparent){
 pal+=idx*16;pix+=(unsigned)idx*(unsigned)(w*h/2);
 int first=RMAX(0,band_y-y),last=RMIN(h,band_y+(int)cv_h-y);
 for(int row=first;row<last;row++){
  const uint8_t *r=pix+row*w/2;int sy=y+row-band_y;
  for(int j=0;j<w;j+=2){
   uint8_t q=r[j/2];uint16_t a=pal[q>>4],b=pal[q&15];
   if(!transparent||((a>>11)>2||((a>>5)&63)>5||(a&31)>3))cv_pset(x+j,sy,a);
   if(!transparent||((b>>11)>2||((b>>5)&63)>5||(b&31)>3))cv_pset(x+j+1,sy,b);
  }
 }
}
static void scaled_art(const uint16_t *pal,const uint8_t*pix,int idx,int x,int y,int dw,int dh){
 pal+=idx*16;pix+=idx*REV_IMG_W*REV_IMG_H/2;
 int first=RMAX(0,band_y-y),last=RMIN(dh,band_y+(int)cv_h-y);
 unsigned xs=(REV_IMG_W<<12)/dw,ys=(REV_IMG_H<<12)/dh;
 for(int row=first;row<last;row++){
  const uint8_t*r=pix+((row*ys)>>12)*REV_IMG_W/2;unsigned xp=0;
  for(int j=0;j<dw;j++,xp+=xs){unsigned ix=xp>>12;uint8_t q=r[ix/2];uint16_t c=pal[(ix&1)?q&15:q>>4];
   if((c>>11)>2||((c>>5)&63)>5||(c&31)>3)cv_pset(x+j,y+row-band_y,c);
  }
 }
}
static void engine_art(int idx,int x,int y){scaled_art(rev_engine_art_pal,rev_engine_art_pixels,idx,x,y,192,112);}
static void car_art(int idx,int x,int y){art_draw(rev_car_art_pal,rev_car_art_pixels,idx,REV_IMG_W,REV_IMG_H,x,y,1);}
static void logo_art(int x,int y){art_draw(rev_logo_art_pal,rev_logo_art_pixels,0,REV_LOGO_W,REV_LOGO_H,x,y,1);}
static void bat_text(char *b){
 if(rv.bat_percent==101)rcopy(b,"USB",12);else if(rv.bat_percent>=102)rcopy(b,"--",12);
 else{char n[8];rcopy(b,rnum(n,rv.bat_percent),12);rcat(b,"%",12);}
}
static void battery(int y,uint16_t col){char b[12],t[24];bat_text(b);if(rv.power>=PWR_ECO){col=RRED;rcopy(t,"ECO ",sizeof t);}else if(rv.power==PWR_WARN){col=RGB(255,184,54);rcopy(t,"LOW ",sizeof t);}else t[0]=0;rcat(t,b,sizeof t);right(232,y,&FONT_XS,t,col);}
static void fmt_time(char *b,uint32_t s){char n[16];rnum(b,s/3600);rcat(b,"h ",24);rnum(n,(s/60)%60);rcat(b,n,24);rcat(b,"m",24);}
static void fmt_ms(char *b,uint32_t ms){char n[12];if(!ms){rcopy(b,"--",24);return;}rnum(b,ms/1000);rcat(b,".",24);if((ms%1000)/10<10)rcat(b,"0",24);rcat(b,rnum(n,(ms%1000)/10),24);rcat(b," s",24);}
static const char* stage_name(void){
 if(rv.stage==R_OFF)return "IGNITION OFF";if(rv.stage==R_CRANK)return rp()->boost==BOOST_EV?"POWER ON":"CRANKING";
 if(rv.stage==R_CATCH)return rp()->boost==BOOST_EV?"READY":"COLD START";if(rv.launch)return "LAUNCH CONTROL";
 if((int32_t)(rv.shift_until-plat_ms())>0)return "SHIFTING";return rv.brake?"BRAKING":rv.throttle?"ACCELERATING":rv.speed?"COASTING":"IDLE";
}
static void backdrop(const rev_profile *p,int level,int frame){
 uint16_t c=shade(p->accent,10+level/13),d=shade(p->second,9+level/22);
 switch(p->style%5){
  case 0:for(int i=0;i<7;i++)line(i*43+(frame%13),48,i*43-60+(frame%13),153,c);break;
  case 1:for(int i=0;i<8;i++)line(120,68,4+i*34,153,c);break;
  case 2:for(int i=0;i<8;i++){line(0,49+i*14,239,49+i*14,c);line(i*36,48,i*36,153,d);}break;
  case 3:for(int i=0;i<6;i++){line(i*8,48,72+i*8,152,c);line(240-i*8,48,168-i*8,152,d);}break;
  default:for(int i=0;i<6;i++)line(2,50+i*18,50+i*22,50+i*18,c);break;
 }
 box(0,160,240,2,shade(p->accent,55));
}
static void rev_header(void){
 const rev_profile *p=rp();band(0,48,RBLACK);
 box(0,0,240,3,p->accent);box(0,3,240,1,shade(p->second,60));
 txt(8,5,&FONT_XS,p->make,RGRAY);battery(5,p->second);
 int w=text_w(&FONT_M,p->model);txt(8,19,&FONT_M,p->model,RWHITE);
 if(w+text_w(&FONT_B,p->badge)+18<230)txt(13+w,25,&FONT_B,p->badge,p->accent);
 else right(232,32,&FONT_XS,p->badge,p->accent);
 box(0,47,240,1,shade(p->accent,65));send();
}
static void draw_bangs(uint16_t a,uint16_t b,int frame){
 if(!rv.flash)return;
 int q=rv.flash,spread=10+q*3;
 for(int j=0;j<8;j++){
  int yy=107+(j-4)*3;line(38,111,5+(j%3)*spread/4,yy,j%2?a:b);
  line(202,111,235-(j%3)*spread/4,yy,j%2?a:b);
 }
 if(q>2){box(8,106,11,9,RGB(245,198,67));box(220,106,11,9,RGB(245,198,67));}
 (void)frame;
}
static void draw_illustration(uint32_t now){
 const rev_profile*p=rp();int level=rv.rpm*100/p->limit,frame=(int)(now/(rv.rpm>3800?51:105)),shake=rv.stage==R_OFF?0:level>78?3:rv.throttle?2:1;
 int ox=shake?((frame&1)?-shake:shake):0,oy=shake?((frame%3)-1)*shake/2:0;
 for(int y=48;y<162;y+=38){int h=RMIN(38,162-y);band(y,h,RBLACK);backdrop(p,level,frame);engine_art(rv.car,24+ox,48+oy);
  if(y==48)txt(8,49,&FONT_T,p->spec,p->second);
  if(y==124)txt(8,145,&FONT_XS,stage_name(),p->accent);
  draw_bangs(p->accent,p->second,frame);send();
 }
 if(rv.flash)rv.flash--;
}
static void meter(int x,int y,int width,int height,int fill,uint16_t c){
 int bars=26;for(int j=0;j<bars;j++){int sx=x+j*width/bars;uint16_t co=j>=23?RRED:c;int h=height-4+j*4/bars;box(sx,y+height-h,width/bars-2,h,j<fill?co:shade(co,22));}
}
static void tach_small(void){
 const rev_profile*p=rp();char n[18],s[18];band(162,42,RBLACK);
 box(0,162,240,1,shade(p->accent,40));txt(8,162,&FONT_M,rnum(n,rv.rpm),RWHITE);
 int x=12+text_w(&FONT_M,n);txt(x,170,&FONT_XS,"RPM",RGRAY);
 if(rv.drive==D_FREE){right(232,167,&FONT_XS,"FREE REV",p->second);}
 else{rnum(s,show_speed());rcat(s,rv.units?" KMH":" MPH",sizeof s);right(232,162,&FONT_B,s,RWHITE);rcopy(s,dp()->gears==1?"D":rv.gear?"G":"N",sizeof s);if(rv.gear&&dp()->gears>1)rcat(s,rnum(n,rv.gear),sizeof s);right(232,179,&FONT_XS,s,p->accent);}
 meter(8,189,224,11,rv.rpm*26/p->limit,p->accent);
 box(8,201,224,2,shade(p->accent,25));box(8,201,224*(rv.brake?rv.brake:rv.throttle)/100,2,rv.brake?RRED:p->second);send();
}
static void drive_footer(void){
 const rev_profile*p=rp();char s[64],n[18];band(204,36,RBLACK);
 box(0,204,240,1,shade(p->accent,50));
 rcopy(s,"FX ",sizeof s);rcat(s,p->boost==BOOST_EV?"ELECTRIC":rev_exhausts[rv.exhaust],sizeof s);txt(8,205,&FONT_XS,s,p->accent);
 rcopy(s,"POP ",sizeof s);rcat(s,rev_popnames[rv.pops],sizeof s);right(232,205,&FONT_XS,s,p->second);
 if(p->boost==BOOST_EV)rcopy(s,"MOTOR",sizeof s);else{rcopy(s,"BOOST ",sizeof s);rcat(s,rnum(n,rv.boost/10),sizeof s);rcat(s," PSI",sizeof s);}
 txt(8,219,&FONT_T,s,RGRAY);right(232,219,&FONT_T,rev_modes[rv.mode],RGRAY);
 txt(8,229,&FONT_T,"3 left keys: brake   GLO help",RWHITE);send();
}
static void tach_full(void){
 const rev_profile*p=rp();static const int16_t sx[]={-100,-97,-90,-80,-66,-50,-32,-12,8,28,46,62,76,87,95,100};
 static const int16_t sy[]={0,-22,-43,-60,-75,-87,-95,-99,-100,-96,-89,-78,-65,-49,-30,0};
 int scaled=clamp(rv.rpm*1500/p->limit,0,1500),active=scaled/100;char n[24],s[24];
 for(int y=48;y<204;y+=39){band(y,RMIN(39,204-y),RBLACK);int cy=155;
  for(int i=0;i<16;i++){int x=120+sx[i],yy=cy+sy[i];line(x,yy,120+sx[i]*89/100,cy+sy[i]*89/100,i>=13?RRED:i<=active?p->accent:shade(p->accent,30));}
  for(int i=0;i<15;i++)line(120+sx[i],cy+sy[i],120+sx[i+1],cy+sy[i+1],i<active?p->accent:shade(p->accent,24));
  int a=RMIN(active,14),f=scaled-a*100,x=120+(sx[a]*100+(sx[a+1]-sx[a])*f)*85/10000,yy=cy+(sy[a]*100+(sy[a+1]-sy[a])*f)*85/10000;
  line(120,cy,x,yy,p->accent);line(121,cy,x+1,yy,p->second);box(117,152,7,7,p->second);
  box(78,105,84,41,RBLACK);center(120,106,&FONT_M,rnum(n,rv.rpm),RWHITE);center(120,130,&FONT_XS,"RPM",RGRAY);
  if(rv.drive==D_FREE){center(120,170,&FONT_B,"FREE REV",p->second);}
  else{rnum(s,show_speed());rcat(s,rv.units?" KMH":" MPH",sizeof s);txt(12,163,&FONT_M,s,RWHITE);
   rcopy(s,dp()->gears==1?"D":"GEAR ",sizeof s);if(dp()->gears>1)rcat(s,rnum(n,rv.gear),sizeof s);right(232,171,&FONT_B,s,p->accent);}
  send();
 }
}
static void top(const char *title,const char *sub,uint16_t accent){
 band(0,46,RBLACK);box(0,0,240,3,accent);txt(8,6,&FONT_M,title,RWHITE);battery(6,RGRAY);txt(8,30,&FONT_XS,sub,RGRAY);send();
}
static void home_screen(void){
 const rev_profile*p=rp();char time[24],s[32];top("TURBO GUYS","SELECT browse  /  PLAY open",p->accent);
 for(int i=0;i<7;i++){int y=46+i*24;band(y,24,i==rv.menu?shade(p->accent,19):RBLACK);box(0,y,3,24,i==rv.menu?p->accent:RBLACK);txt(9,y+3,&FONT_B,menu_items[i],i==rv.menu?p->accent:RWHITE);if(i==rv.menu)right(230,y+3,&FONT_B,">",p->accent);send();}
 band(214,26,RBLACK);fmt_time(time,rs.day_s);rcopy(s,"TODAY ",sizeof s);rcat(s,time,sizeof s);txt(8,220,&FONT_XS,s,p->second);right(232,220,&FONT_XS,"23 VEHICLES",RGRAY);send();
}
static void garage_screen(void){
 const rev_profile*p=&rev_cars[rv.selected];const drive_spec*d=&drive_specs[rv.selected];char s[48],n[16];top("GARAGE","SELECT browse  /  ALGO jump 5",p->accent);
 for(int y=46;y<156;y+=37){band(y,RMIN(37,156-y),RBLACK);backdrop(p,18,0);scaled_art(rev_car_art_pal,rev_car_art_pixels,rv.selected,22,46,196,110);send();}
 band(156,40,RBLACK);txt(8,156,&FONT_XS,p->make,RGRAY);txt(8,170,&FONT_M,p->model,RWHITE);
 int w=text_w(&FONT_M,p->model);if(w+text_w(&FONT_B,p->badge)+16<230)txt(w+14,176,&FONT_B,p->badge,p->accent);else right(232,184,&FONT_T,p->badge,p->accent);
 send();
 band(196,44,RBLACK);box(0,196,240,1,shade(p->accent,60));rnum(s,d->hp);rcat(s," HP  |  ",sizeof s);rcat(s,rnum(n,d->gears),sizeof s);rcat(s," SPEED",sizeof s);txt(8,200,&FONT_XS,s,RGRAY);
 rnum(s,rv.selected+1);rcat(s,"/23",sizeof s);right(232,200,&FONT_XS,s,p->second);txt(8,221,&FONT_XS,"PLAY drive     EDIT dyno",RWHITE);send();
}
static void dyno_screen(void){
 const rev_profile*p=rp();char n[24],s[34];top("DYNO LAB",p->model,p->accent);
 for(int y=46;y<132;y+=43){band(y,RMIN(43,132-y),RBLACK);car_art(rv.car,38,39);send();}
 band(132,48,RBLACK);txt(8,132,&FONT_XS,"PEAK POWER",RGRAY);right(232,132,&FONT_XS,"PEAK TORQUE",RGRAY);
 txt(8,148,&FONT_M,rnum(n,rv.dyno_peak),p->accent);right(232,148,&FONT_M,rnum(n,rv.dyno_trq),p->second);
 txt(8,170,&FONT_T,"HP (SIM)",RGRAY);right(232,170,&FONT_T,"LB-FT (SIM)",RGRAY);send();
 band(180,36,RBLACK);box(8,212,224,1,RGRAY);
 unsigned max=RMAX(dp()->hp,rv.dyno_peak);for(int i=0;i<24;i++){int h=rv.dyno_curve[i]*29/RMAX(1,max);box(9+i*9,212-h,7,h,p->accent);}rnum(s,rv.rpm);rcat(s," RPM",sizeof s);txt(8,181,&FONT_T,s,RWHITE);send();
 band(216,24,RBLACK);txt(8,218,&FONT_T,"Hold keys: test  REC reset  SAVE record",RWHITE);send();
}
static void records_screen(void){
 int i=rv.selected;const rev_profile*p=&rev_cars[i];char n[24];top("RECORDS","SELECT vehicle  /  PLAY drive",p->accent);
 for(int y=46;y<124;y+=39){band(y,RMIN(39,124-y),RBLACK);car_art(i,38,34);send();}
 band(124,34,RBLACK);txt(8,124,&FONT_XS,p->make,RGRAY);txt(8,138,&FONT_B,p->model,RWHITE);right(232,138,&FONT_XS,p->badge,p->accent);send();
 band(158,38,RBLACK);txt(8,158,&FONT_XS,"0-60 MPH",RGRAY);right(232,158,&FONT_XS,"1/4 MILE",RGRAY);fmt_ms(n,rs.best60[i]);txt(8,173,&FONT_B,n,p->accent);fmt_ms(n,rs.bestquarter[i]);right(232,173,&FONT_B,n,p->second);send();
 band(196,44,RBLACK);txt(8,197,&FONT_XS,"DYNO PEAK HP",RGRAY);right(232,197,&FONT_XS,"TORQUE",RGRAY);txt(8,212,&FONT_B,rnum(n,rs.highhp[i]),p->accent);right(232,212,&FONT_B,rnum(n,rs.hightrq[i]),p->second);txt(8,228,&FONT_T,"REC reset acceleration times",RGRAY);send();
}
static void device_screen(void){
 const rev_profile*p=rp();char s[24];top("DEVICE",rv.power==PWR_ECO?"ECO MODE / CHARGE SOON":rv.power==PWR_WARN?"LOW BATTERY / CHARGE SOON":"Usage and battery estimates",p->accent);
 band(46,46,RBLACK);txt(8,47,&FONT_XS,"BATTERY ESTIMATE",RGRAY);bat_text(s);txt(8,61,&FONT_M,s,RWHITE);
 int pct=rv.bat_percent<=100?rv.bat_percent:0;box(112,66,116,9,shade(p->accent,30));box(112,66,116*pct/100,9,p->accent);send();
 band(92,46,RBLACK);txt(8,93,&FONT_XS,"ESTIMATED TIME LEFT",RGRAY);
 if(rv.bat_percent==101)rcopy(s,"USB POWER",sizeof s);else if(rv.trust)fmt_time(s,rv.bat_est_min*60);else rcopy(s,"CALIBRATING",sizeof s);
 txt(8,107,&FONT_B,s,p->second);txt(8,124,&FONT_T,"Learns from unplugged discharge",RGRAY);send();
 band(138,46,RBLACK);txt(8,138,&FONT_XS,"ALL TIME",RGRAY);fmt_time(s,rs.total_s);txt(8,154,&FONT_B,s,RWHITE);
 right(232,138,&FONT_XS,"THIS SESSION",RGRAY);fmt_time(s,rv.session_s);right(232,154,&FONT_B,s,RWHITE);char n[16],a[32];rcopy(a,"DSP ",sizeof a);rcat(a,rnum(n,plat_cpu_pct()),sizeof a);rcat(a,"%  DROPS ",sizeof a);rcat(a,rnum(n,plat_xruns()),sizeof a);txt(8,171,&FONT_T,a,RGRAY);send();
 band(184,36,RBLACK);txt(8,184,&FONT_XS,"DAILY (MANUAL RESET)",RGRAY);fmt_time(s,rs.day_s);txt(8,200,&FONT_B,s,p->accent);send();
 band(220,20,RBLACK);txt(8,221,&FONT_T,"REC reset day   SAVE checkpoint",RWHITE);send();
}
static void settings_screen(void){
 const rev_profile*p=rp();static const char*const names[]={"DRIVE","SPEED UNITS","DRIVE MODE","LISTENING","TURBO","STARTUP INTRO","SAVE BUILD","RESET TIMES","RESET USAGE","FACTORY RESET"};
 const char*values[]={rev_drives[rv.drive],rv.units?"KMH":"MPH",rev_modes[rv.mode],rev_envnames[rv.env],rev_turbos[rv.turbo],rs.skip_intro?"SKIP":"PLAY","PLAY TO SAVE","PLAY","PLAY","PLAY"};
 top("SETTINGS","SELECT item  /  ALGO change",p->accent);
 int base=clamp(rv.setting-6,0,3);for(int j=0;j<7;j++){int i=base+j,y=46+j*25;band(y,25,i==rv.setting?shade(p->accent,18):RBLACK);box(0,y,3,25,i==rv.setting?p->accent:RBLACK);txt(8,y+4,&FONT_XS,names[i],i>=7?RRED:RGRAY);right(232,y+3,&FONT_B,values[i],i==rv.setting?p->accent:RWHITE);send();}
 band(221,19,RBLACK);txt(8,222,&FONT_T,"SAVE settings   HOME menu",RWHITE);send();
}
static void confirmation_screen(void){
 int kind=rv.confirm_kind;
 const char*title=kind==RESET_TIMES?"RESET TIMES":kind==RESET_USAGE?"RESET USAGE":kind==RESET_DAY?"RESET DAY":"FACTORY RESET";
 top(title,"CONFIRM ACTION",RRED);
 band(46,46,RBLACK);center(120,51,&FONT_B,kind==RESET_FACTORY?"Erase all local data?":kind==RESET_TIMES?"Clear all best times?":kind==RESET_USAGE?"Clear all usage counters?":"Clear daily usage? ",RWHITE);send();
 band(92,44,RBLACK);center(120,95,&FONT_XS,kind==RESET_FACTORY?"Builds, times, dyno and usage":kind==RESET_TIMES?"0-60 and 1/4 mile, all cars":kind==RESET_USAGE?"All-time, daily and session":"All-time usage stays saved",RGRAY);center(120,116,&FONT_XS,kind==RESET_FACTORY?"Firmware stays installed":kind==RESET_TIMES?"Builds and dyno stay saved":"Vehicle records stay saved",RGRAY);send();
 band(136,44,RBLACK);box(12,141,216,32,shade(RRED,24));center(120,149,&FONT_B,"SAVE - CONFIRM",RRED);send();
 band(180,44,RBLACK);box(12,184,216,32,RGB(18,28,36));center(120,191,&FONT_B,"HOME - CANCEL",RWHITE);send();
 band(224,16,RBLACK);center(120,225,&FONT_T,"This cannot be undone.",RGRAY);send();
}
static void guide_screen(void){
 const rev_profile*p=rp();static const char*const guide1[]={"3 left keys: brake","Other keys: throttle (right=max)","ENV: free rev / auto / manual","OCT+ / OCT-: paddle shift","SEQ: MPH / KMH","SEL: arm/release launch control","PLAY: ignition  REC: restart","PRESET: switch vehicles","EDIT: tachometer","SELECT: next page"};
 static const char*const guide2[]={"FX: exhaust  LFO: pop pattern","ALGO / K1: pop strength","ARP / K4: turbo upgrade","K2: outside / cabin / tunnel","K3: comfort / sport / track","HOME: garage, dyno, records","SAVE: current build + records","GLO: back to drive","Garage: EDIT opens dyno","Device: REC resets daily time"};
 top("CONTROLS",rv.guide?"2 / 2   MODS & GARAGE":"1 / 2   DRIVE",p->accent);
 for(int i=0;i<10;i++){int y=46+i*19;band(y,19,i%2?RGB(12,18,24):RBLACK);txt(7,y+1,&FONT_XS,(rv.guide?guide2:guide1)[i],i==0?p->accent:RWHITE);send();}
}
static void boot_logo(uint32_t age){
 uint16_t silver=RGB(217,225,233),red=RGB(246,57,52);int slide=RMAX(0,18-(int)(age/35)),frame=(int)(age/50);
 for(int y=0;y<240;y+=40){band(y,40,RBLACK);
  for(int k=0;k<10;k++)line(0,k*24+frame%24,240,k*24+frame%24-9,RGB(15,22,29));
  logo_art(74,16+slide);center(120,120,&FONT_L,"TURBO",silver);center(120,157,&FONT_L,"GUYS",red);
  for(int j=0;j<5;j++){box(34+j*7,199,4,3,shade(silver,80-j*9));box(170+j*7,199,4,3,shade(red,80-j*9));}
  center(120,193,&FONT_XS,"ENGINE SIMULATOR",RGRAY);
  center(120,221,&FONT_T,"PLAY  SKIP INTRO",RGRAY);send();
 }
}
static void boot_challenger(uint32_t age){
 int enter=RMAX(0,190-(int)(age-1450)*190/850),jitter=rv.stage==R_RUN&&rv.throttle?(int)(age/60%3)-1:0;
 const rev_profile*p=rp();
 for(int y=0;y<240;y+=40){band(y,40,RBLACK);
  for(int k=0;k<8;k++){int yy=95+k*14;line(0,yy,239,yy-8,shade(p->accent,10+k*2));}
  center(120,7,&FONT_XS,"TURBO GUYS",RGRAY);center(120,24,&FONT_M,"2018 CHALLENGER",RWHITE);center(120,48,&FONT_B,"SRT  HELLCAT",p->accent);
  art_draw(rev_boot_art_pal,rev_boot_art_pixels,0,REV_BOOT_W,REV_BOOT_H,8+enter,62+jitter,1);
  if(age>2450&&age<2700){box(8,161,10,2,p->second);box(222,161,10,2,p->second);}
  box(12,211,216,2,shade(p->accent,50));box(12,211,(int)RMIN(216u,age*216u/5600u),2,p->accent);
  center(120,218,&FONT_XS,age<2300?"IGNITION":stage_name(),p->accent);right(232,230,&FONT_T,"PLAY SKIP",RGRAY);send();
 }
}
void app_splash(void){boot_logo(400);}
static void protection_screen(void){
 uint16_t amber=RGB(250,180,55);
 for(int y=0;y<240;y+=40){
  band(y,40,RBLACK);
  box(82,30,76,29,amber);box(86,34,68,21,RBLACK);box(158,38,5,13,amber);box(90,38,6,13,amber);
  center(120,78,&FONT_M,"LOW BATTERY",amber);
  center(120,110,&FONT_B,"PROTECTED STANDBY",RWHITE);
  center(120,141,&FONT_XS,"Previous saves retained",RGRAY);
  center(120,164,&FONT_XS,"Switch off and recharge",RWHITE);
  center(120,183,&FONT_XS,"Connect USB host to resume",RGRAY);
  center(120,211,&FONT_T,"Audio and lights disabled",RGRAY);
  send();
 }
}
static void update_lights(void){
 uint32_t buttons=RB(B_PLAY)|RB(B_HOME)|RB(B_FX)|RB(B_LFO)|(rv.drive?RB(B_ENV):0)|(rv.launch?RB(B_SEL):0);
 uint32_t keys=rv.keys;
 int glow=rv.power==PWR_NORMAL&&rv.page==P_DRIVE&&!rv.screen_dark&&(rev_bars()==4||plat_ms()-rv.activity_at<2500u);
 if(rv.power>=PWR_ECO){buttons=RB(B_HOME)|RB(B_PLAY);keys=0;}
 if(rv.screen_dark||rv.power==PWR_PROTECT)buttons=keys=0;
 if(!rv.led_valid||buttons!=rv.led_buttons||keys!=rv.led_keys||glow!=rv.led_glow){
  rv.led_valid=1;rv.led_buttons=buttons;rv.led_keys=keys;rv.led_glow=(uint8_t)glow;
  plat_glow(glow);plat_leds(buttons,keys);
 }
}
void app_ui_init(void){
 memset(&rv,0,sizeof rv);rv.units=rs.units;rv.gear=1;rv.bat_percent=102;rv.usage_at=rv.save_at=rv.last=rv.activity_at=plat_ms();rv.master_last=plat_master();plat_backlight(1);
 rev_start(0);if(!rs.skip_intro){rv.boot=1;rv.boot_at=plat_ms();rev_stop();boot_logo(0);}
 plat_leds(RB(B_PLAY)|RB(B_HOME)|RB(B_FX)|RB(B_LFO),0);
}
void app_frame(void){
 uint32_t now=plat_ms();power_poll(now);rev_input();
 if(rv.power==PWR_PROTECT){
  if(now-rv.activity_at>=PROTECT_SCREEN_MS)screen_set(1);
  if(!rv.screen_dark&&rv.full){protection_screen();rv.full=rv.dirty=0;}
  update_lights();return;
 }
 if(rv.boot){
  uint32_t age=now-rv.boot_at;
  if(age>=2150&&!rv.boot_started){rv.boot_started=1;rev_start(0);}
  if(rv.stage==R_RUN)rv.throttle=age>=4400&&age<4950?68:0;
  rev_tick(now);
  if(age>=5600){boot_skip();return;}
  if(now-rv.boot_draw>=90||!rv.boot_draw){rv.boot_draw=now;if(age<1450)boot_logo(age);else boot_challenger(age);}
  return;
 }
 rev_tick(now);
 int quiet=(rv.page!=P_DRIVE&&rv.page!=P_DYNO)||rv.stage==R_OFF;
 uint32_t idle=rv.power>=PWR_ECO?SCREEN_ECO_IDLE_MS:SCREEN_IDLE_MS;
 if(quiet&&!rv.keys&&!rv.buttons&&now-rv.activity_at>=idle)screen_set(1);
 if(rv.screen_dark){update_lights();return;}
 if(rv.toast_until&&(int32_t)(now-rv.toast_until)>=0){rv.toast_until=0;rv.full=rv.dirty=1;}
 if(rv.page!=P_DRIVE){
  if(rv.dirty&&(now-rv.draw_at>=(rv.power>=PWR_ECO?220u:110u)||rv.full)){rv.draw_at=now;rv.dirty=rv.full=0;rv.toast_draw=0;
   switch(rv.page){case P_HOME:home_screen();break;case P_GARAGE:garage_screen();break;case P_DYNO:dyno_screen();break;case P_RECORDS:records_screen();break;case P_DEVICE:device_screen();break;case P_SETTINGS:settings_screen();break;case P_GUIDE:guide_screen();break;case P_CONFIRM:confirmation_screen();break;}
  }
 }else{
  if(rv.full){rev_header();drive_footer();rv.full=0;rv.dirty=1;rv.toast_draw=0;}
  int settled=rv.stage==R_RUN&&!rv.throttle&&!rv.brake&&!rv.speed&&!rv.launch&&rv.rpm==rp()->idle&&!rv.flash;
  uint32_t draw_ms=rv.power>=PWR_ECO?220u:105u;
  if(settled&&now-rv.activity_at>500u)draw_ms=rv.power>=PWR_ECO?650u:400u;
  if(now-rv.draw_at>=draw_ms&&(rv.dirty||rv.stage!=R_OFF)){rv.draw_at=now;rv.dirty=0;rv.toast_draw=0;if(rv.focus)tach_full();else{draw_illustration(now);tach_small();}drive_footer();}
 }
 if(rv.toast_until&&(int32_t)(rv.toast_until-now)>0&&(!rv.toast_draw||now-rv.toast_draw>=(rv.power>=PWR_ECO?220u:105u))){rv.toast_draw=now;band(224,16,shade(rp()->accent,23));txt(8,224,&FONT_XS,rv.toast,RWHITE);send();}
 update_lights();
}
#ifdef PLAT_HOST
int app_expect(const char *w,int *got){
 #define V(a,b) if(!strcmp(w,a)){*got=(int)(b);return 1;}
 V("power",rv.power) V("screen_dark",rv.screen_dark) V("glow",rv.led_glow) V("pop_queue",dsp_pop_left) V("pop_active",dsp_pop_at) V("guard_saved",rv.guard_saved) V("battery_est",rv.bat_percent) V("car",rv.car) V("count",REV_COUNT) V("rpm",rv.rpm) V("stage",rv.stage) V("throttle",rv.throttle) V("brake",rv.brake) V("exhaust",rv.exhaust) V("pops",rv.pops) V("strength",rv.strength) V("page",rv.page) V("selected",rv.selected) V("focus",rv.focus) V("cold",au_cold_serial) V("boot",rv.boot) V("speed",rv.speed) V("gear",rv.gear) V("drive",rv.drive) V("units",rv.units) V("turbo",rv.turbo) V("boost",rv.boost) V("launch",rv.launch) V("dyno",rv.dyno_peak) V("env",rv.env) V("mode",rv.mode) V("usage",rs.total_s) V("day",rs.day_s) V("t60",rv.t60) V("quarter",rv.tquarter) V("flash",au_flash) V("muted",au_muted) V("best60",rs.best60[rv.car]) V("bestquarter",rs.bestquarter[rv.car]) V("recordhp",rs.highhp[rv.car]) V("confirm",rv.confirm_kind)
 #undef V
 return 0;
}
int app_host_cmd(const char *cmd,const char *a,const char *b,const char *c,const char *d){
 (void)b;(void)c;(void)d;if(!strcmp(cmd,"battery")){rev_test_usb=!strcmp(a,"usb");rev_test_raw=rev_test_usb?0:atoi(a);return 1;}if(!strcmp(cmd,"vehicle")){int v=atoi(a);if(v>=0&&v<(int)REV_COUNT){boot_skip();rev_start(v);}return 1;}return 0;
}
void app_host_reboot(void){memset(&rs,0,sizeof rs);dsp_gain=dsp_serial=0;}
#endif
