/* Programa EE minimo: el mismo nucleo que el ELF de la consola, sin mandos ni USB */
#include "burnint.h"
#include "ps2_gslist.h"
#include <stdarg.h>
#include <malloc.h>
extern "C" int host(int a,int b,int c,int n);
__asm__(".text\n.set noreorder\n.globl host\n.ent host\n.type host,@function\nhost: move $3,$7\n syscall\n jr $31\n nop\n.end host\n.size host,.-host\n"
 ".globl __start\n.ent __start\n__start: lui $28,%hi(_gp)\n addiu $28,$28,%lo(_gp)\n jal bmain\n nop\n.end __start\n.set reorder\n");
static void P(const char*f,...){ static char b[2048]; va_list a; va_start(a,f); vsnprintf(b,2048,f,a); va_end(a); host((int)b,0,0,0x7F00); }
static int CFG(const char*k,int d){ return host((int)k,d,0,0x7F03); }
static INT32 __cdecl lr(UINT8*d,INT32*w,INT32 i){ BurnRomInfo r; memset(&r,0,sizeof r); BurnDrvGetRomInfo(&r,i); int n=host(r.nCrc,(int)d,r.nLen,0x7F02); if(w)*w=n>0?n:0; if(n<0){ if(!(r.nType&BRF_OPT)) P("falta ROM %d crc %08x\n",i,r.nCrc); return 1;} return 0; }
static UINT32 __cdecl hc(INT32 r,INT32 g,INT32 b,INT32){ return 0x8000|((b>>3)<<10)|((g>>3)<<5)|(r>>3); }
extern void BurnPS2ArenaSetup(void*,UINT32);
extern uint32_t nProfSekTicks,nProfZetTicks,nProfSlot[12]; extern INT32 nPS2InterleaveMax; extern UINT32*pBurnPS2Direct32;
extern "C" { extern unsigned int ps2cpu_idle_cycles; extern int c68k_idle_on,z80_idle_on,ps2cpu_idle_on; }
extern bool bBurnUseASMCPUEmulation; extern "C" void _init(void);
static INT32 __cdecl bp(INT32,TCHAR*,...){ return 0; }
static inline UINT32 T(){ UINT32 c; __asm__ __volatile__("mfc0 %0,$9":"=r"(c)); return c; }
static UINT8*in[7];
struct GSGLOBAL_ { UINT32 CurrentPointer; }; typedef struct GSGLOBAL_ GSG; extern UINT32 bgsr_setup(UINT32); extern int gsr_render(void);

extern "C" void bmain(void){
 _init(); static char g[64]; host((int)g,0,0,0x7F04); bprintf=bp;
 static UINT8*ar; UINT32 as=(UINT32)CFG("ARENA",23040)<<10; ar=(UINT8*)malloc(as); if(!ar){P("sin memoria\n");host(1,0,0,0x7F01);} BurnPS2ArenaSetup(ar,as);
 BurnLibInit(); for(nBurnDrvActive=0;nBurnDrvActive<nBurnDrvCount;nBurnDrvActive++) if(!strcmp(BurnDrvGetTextA(DRV_NAME),g)) break;
 if(nBurnDrvActive>=nBurnDrvCount){P("no esta %s\n",g);host(1,0,0,0x7F01);}
 int vw,vh; BurnDrvGetVisibleSize(&vw,&vh); int ve=(BurnDrvGetFlags()&BDF_ORIENTATION_VERTICAL)!=0,bw=ve?vh:vw,bh=ve?vw:vh;
 UINT8*fb=(UINT8*)memalign(128,bw*bh*2); nBurnPitch=bw*2; nBurnBpp=2; BurnHighCol=hc; BurnExtLoadRom=lr; pBurnDraw=fb;
 nBurnSoundRate=CFG("SND",32000); nBurnSoundLen=(nBurnSoundRate*100+nBurnFPS/2)/nBurnFPS; pBurnSoundOut=(INT16*)memalign(64,nBurnSoundLen*8+64);
 { BurnInputInfo bi; for(int i=0;BurnDrvGetInputInfo(&bi,i)==0;i++) if(bi.pVal&&bi.nType==BIT_DIGITAL&&bi.szInfo&&bi.szInfo[0]=='p')*bi.pVal=0;
   BurnDIPInfo d; int off=0; for(int i=0;BurnDrvGetDIPInfo(&d,i)==0;i++) if(d.nFlags==0xF0){off=d.nInput;break;} for(int i=0;BurnDrvGetDIPInfo(&d,i)==0;i++){ if(d.nFlags!=0xFF)continue; if(BurnDrvGetInputInfo(&bi,d.nInput+off)==0&&bi.pVal)*bi.pVal=(*bi.pVal&~d.nMask)|(d.nSetting&d.nMask);} 
   static const char*nm[7]={"p1 coin","p1 start","p1 right","p1 fire 1","p1 fire 2","p1 up","p1 down"}; for(int i=0;BurnDrvGetInputInfo(&bi,i)==0;i++) for(int k=0;k<7;k++) if(bi.szInfo&&bi.pVal&&!strcmp(bi.szInfo,nm[k])) in[k]=bi.pVal; }
 c68k_idle_on=z80_idle_on=ps2cpu_idle_on=CFG("IDLE",1); nPS2InterleaveMax=CFG("ILMAX",256); nPS2GsWanted=CFG("GS",1);
 int r=BurnDrvInit(); if(r){P("Init=%d\n",r);host(1,0,0,0x7F01);} 
 int l=(nBurnSoundRate*100+nBurnFPS/2)/nBurnFPS; if(l<nBurnSoundLen)nBurnSoundLen=l;
 { BurnDIPInfo d; BurnInputInfo bi; int off=0; for(int i=0;BurnDrvGetDIPInfo(&d,i)==0;i++) if(d.nFlags==0xF0){off=d.nInput;break;} for(int i=0;BurnDrvGetDIPInfo(&d,i)==0;i++){ if(d.nFlags!=0xFF)continue; if(BurnDrvGetInputInfo(&bi,d.nInput+off)==0&&bi.pVal)*bi.pVal=(*bi.pVal&~d.nMask)|(d.nSetting&d.nMask);} }
 int nf=CFG("FRAMES",300),t0=CFG("TFROM",0),play=CFG("PLAY",0),step=CFG("STEP",60),ev=CFG("DRAWEVERY",2),pf=CFG("PROF",0),pt=CFG("PROFTO",1<<30);
 UINT32 ic=0; memset(nProfSlot,0,sizeof nProfSlot); bgsr_setup(1310720); double gsm=0; double sd=0,sn=0,sk=0,zt=0; int nd=0,nn=0;
 for(int f=0;f<nf;f++){
  if(play){ if(in[0])*in[0]=f>=play&&f<play+10; if(in[1])*in[1]=f>=play+100&&f<play+110; if(in[2])*in[2]=f>=play+400&&(f/90)%3!=2; if(in[3])*in[3]=f>=play+100&&(f%20)<4; if(in[4])*in[4]=f>=play+400&&(f%150)<3; if(CFG("PLAY2",0)){ if(in[0]&&f>play+600)*in[0]=(f%400)<8; if(in[1]&&f>play+600)*in[1]=(f%400)>=60&&(f%400)<70; if(in[2])*in[2]=f>=play+400&&(f/60)%4!=3; if(in[5])*in[5]=f>play+400&&(f/40)%5==1; if(in[6])*in[6]=f>play+400&&(f/40)%5==3; } }
  if(f==t0) host(1,0,0,0x7F05); if(pf&&f==pf) host(0,0,0,0x7F06);
  int dr=ev==0?0:(f%ev)==0; pBurnPS2Direct32=NULL; nPS2GsReady=0; pBurnDraw=dr?fb:NULL; nProfSekTicks=nProfZetTicks=0;
  UINT32 a=T(); BurnDrvFrame(); float ms=(T()-a)/294912.0f; if(CFG("DUMPSND",0)) host((int)pBurnSoundOut,nBurnSoundLen*4,0,0x7F09); if(dr&&nPS2GsReady){ a=T(); gsr_render(); gsm+=(T()-a)/294912.0f; } if(f>=t0){ if(dr){sd+=ms;nd++;}else{sn+=ms;nn++;} sk+=nProfSekTicks/294912.0f; zt+=nProfZetTicks/294912.0f; }
  if(f<5&&t0==0) P("F %d %.1f\n",f+1,ms);
  if(pf&&f+1==pt) { host(pt-pf,0,0,0x7F07); }
  if(f>=t0&&(f+1-t0)%step==0){ int n=nd+nn; P("S %d %d dib %.2f sin %.2f 68k %.2f z80 %.2f | gs %.2f kon %.2f ym %.2f k53260 %.2f idle %.2f\n",f+1-step,f+1,nd?(float)(sd/nd):0,nn?(float)(sn/nn):0,(float)(sk/n),(float)(zt/n),nd?(float)(gsm/nd):0,nProfSlot[8]/294912.0f/n,nProfSlot[9]/294912.0f/n,nProfSlot[10]/294912.0f/n,(ps2cpu_idle_cycles-ic)*60.0f/n/1e6f); ic=ps2cpu_idle_cycles; memset(nProfSlot,0,sizeof nProfSlot); sd=sn=sk=zt=gsm=0; nd=nn=0; }
 }
 host((int)"/tmp/fb.raw",(int)fb,bw*bh*2,0x7F08); host(0,0,0,0x7F01); }
extern "C" void _exit(int c){ host(c,0,0,0x7F01); for(;;); }
