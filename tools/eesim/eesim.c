/* Banco de pruebas: ejecuta el codigo REAL compilado para el EE (R5900) y estima
   ciclos: emision doble en orden, latencias, prediccion de saltos, caches
   I 16K/2v/64B y D 8K/2v/64B (reemplazo FIFO), un fallo de datos pendiente.   */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <elf.h>
#include <dirent.h>
#include <zlib.h>
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64; typedef uint8_t u8; typedef uint16_t u16; typedef int16_t s16;
#define MEMSZ (32u<<20)
static u8 *ram, spr[16384+16];
static u64 R[34], RH[32]; static u64 HI, LO, HI1, LO1; static union { float f; u32 u; s32 s; } F[32]; static int FCC;
static u8 mmio[65536+16]; static inline u8 *P(u32 a){ if ((a>>28)==7) return spr+(a&0x3fff); if ((a>>28)==1) return mmio+0x8000; return ram+(a&0x1ffffff); }
#define M8(a) (*(u8*)P(a))
#define M16(a) (*(u16*)P(a))
#define M32(a) (*(u32*)P(a))
#define M64(a) (*(u64*)P(a))
enum { O_ILL, O_NOP,O_SLL,O_SRL,O_SRA,O_SLLV,O_SRLV,O_SRAV,O_JR,O_JALR,O_MOVZ,O_MOVN,O_SYSCALL,O_BREAK,O_SYNC,O_MFHI,O_MTHI,O_MFLO,O_MTLO,
 O_DSLLV,O_DSRLV,O_DSRAV,O_MULT,O_MULTU,O_DIV,O_DIVU,O_ADDU,O_SUBU,O_AND,O_OR,O_XOR,O_NOR,O_SLT,O_SLTU,O_DADDU,O_DSUBU,O_TRAP,
 O_DSLL,O_DSRL,O_DSRA,O_DSLL32,O_DSRL32,O_DSRA32,O_BLTZ,O_BGEZ,O_BLTZL,O_BGEZL,O_BLTZAL,O_BGEZAL,O_J,O_JAL,O_BEQ,O_BNE,O_BLEZ,O_BGTZ,O_BEQL,O_BNEL,O_BLEZL,O_BGTZL,
 O_ADDIU,O_SLTI,O_SLTIU,O_ANDI,O_ORI,O_XORI,O_LUI,O_MFC0,O_MTC0,O_COP0,O_DADDIU,O_LDL,O_LDR,O_LQ,O_SQ,O_LB,O_LH,O_LWL,O_LW,O_LBU,O_LHU,O_LWR,O_LWU,O_SB,O_SH,O_SWL,O_SW,O_SDL,O_SDR,O_SWR,O_CACHE,O_LWC1,O_LD,O_SWC1,O_SD,
 O_MADD,O_MADDU,O_MULT1,O_MULTU1,O_DIV1,O_DIVU1,O_MFHI1,O_MFLO1,O_MTHI1,O_MTLO1,O_PLZCW,O_PMFHLLW,O_MMI,
 O_MFC1,O_MTC1,O_BC1F,O_BC1T,O_BC1FL,O_BC1TL,O_ADDS,O_SUBS,O_MULS,O_DIVS,O_SQRTS,O_ABSS,O_MOVS,O_NEGS,O_CVTWS,O_CVTSW,O_CEQ,O_CLT,O_CLE,O_CF,O_MAXS,O_MINS };
enum { U_ALU, U_LS, U_BR, U_MAC, U_FP, U_SER };
typedef struct { u8 op, unit, s1, s2, d, sa, rs, rt, rd, lat; s16 imm; u32 raw; } In;   /* s1,s2: registros leidos; d: escrito (33=hilo,34=..) */
static In *code; static u32 cbase, cend;
#define NREG 72 /* 0-31 gpr, 32 hi/lo, 33 fcc, 34-65 fpr */
static u64 rdy[NREG]; static u8 why[NREG];
static u64 cyc; static u64 ninst; static int timing = 0, slotfree; static int lastunit, lastd;
/* parametros ajustables */
static double pDM=50, pIM=45, pWB=10; static int pMP=4, pJR=8, pBT=2, pLD=2, pBUS=0;
typedef struct { char *n; u32 a, e; u64 ex, im, dm, br, dep, calls, nim, ndm; } Fn; static Fn *fn; static int nfn; static u32 *fnof;
static u64 T_im,T_dm,T_br,T_dep,N_im,N_dm,N_wb,N_mp; static u64 memfree; static Fn *cf; static Fn dummy;
static u32 itag[128][2]; static u8 iff[128]; static u32 dtag[64][2]; static u8 dff[64], ddirty[64][2];
static u32 *pcst; static const char *pcf; static u8 *bht; static u32 btt[64], btv[64];
static void icache(u32 pc){ u32 l=pc>>6, s=l&127; if (itag[s][0]==l||itag[s][1]==l) return;
  itag[s][iff[s]]=l; iff[s]^=1; u64 t=cyc>memfree?cyc:memfree; u64 n=t+(u64)pIM; T_im+=n-cyc; cf->im+=n-cyc; cf->nim++; N_im++; cyc=n; memfree=n; slotfree=0; }
static inline u64 dcache(u32 a,int st,u64 t,int *miss){ *miss=0; if ((a>>28)==7) return t+pLD; u32 l=(a&0x1fffffff)>>6, s=l&63; int w;
  if (dtag[s][0]==l) w=0; else if (dtag[s][1]==l) w=1; else { w=dff[s]; dff[s]^=1; u64 b=t>memfree?t:memfree;
    double c=pDM; if (ddirty[s][w]&&dtag[s][w]!=0xffffffff){ c+=pWB; N_wb++; } dtag[s][w]=l; ddirty[s][w]=st; N_dm++; cf->ndm++; *miss=1; memfree=b+(u64)c; return memfree; }
  if (st) ddirty[s][w]=1; return t+pLD; }
static In dec(u32 w){ In i; memset(&i,0,sizeof i); i.raw=w; int op=w>>26, fu=w&63; i.rs=(w>>21)&31; i.rt=(w>>16)&31; i.rd=(w>>11)&31; i.sa=(w>>6)&31; i.imm=(s16)w; i.lat=1; i.unit=U_ALU;
#define RRR i.s1=i.rs; i.s2=i.rt; i.d=i.rd
#define SH i.s1=i.rt; i.d=i.rd
#define BRN i.unit=U_BR
  if (!w){ i.op=O_NOP; return i; }
  if (op==0){ switch(fu){
   case 0: i.op=O_SLL; SH; break; case 2: i.op=O_SRL; SH; break; case 3: i.op=O_SRA; SH; break;
   case 4: i.op=O_SLLV; RRR; break; case 6: i.op=O_SRLV; RRR; break; case 7: i.op=O_SRAV; RRR; break;
   case 8: i.op=O_JR; i.s1=i.rs; BRN; break; case 9: i.op=O_JALR; i.s1=i.rs; i.d=i.rd; BRN; break;
   case 10: i.op=O_MOVZ; RRR; break; case 11: i.op=O_MOVN; RRR; break;
   case 12: i.op=O_SYSCALL; i.unit=U_SER; break; case 13: i.op=O_BREAK; break; case 15: i.op=O_SYNC; i.unit=U_SER; break;
   case 16: i.op=O_MFHI; i.s1=32; i.d=i.rd; break; case 17: i.op=O_MTHI; i.s1=i.rs; i.d=32; break; case 18: i.op=O_MFLO; i.s1=32; i.d=i.rd; break; case 19: i.op=O_MTLO; i.s1=i.rs; i.d=32; break;
   case 20: i.op=O_DSLLV; RRR; break; case 22: i.op=O_DSRLV; RRR; break; case 23: i.op=O_DSRAV; RRR; break;
   case 24: i.op=O_MULT; RRR; i.unit=U_MAC; i.lat=4; break; case 25: i.op=O_MULTU; RRR; i.unit=U_MAC; i.lat=4; break;
   case 26: i.op=O_DIV; i.s1=i.rs; i.s2=i.rt; i.d=32; i.unit=U_MAC; i.lat=37; break; case 27: i.op=O_DIVU; i.s1=i.rs; i.s2=i.rt; i.d=32; i.unit=U_MAC; i.lat=37; break;
   case 32: case 33: i.op=O_ADDU; RRR; break; case 34: case 35: i.op=O_SUBU; RRR; break; case 36: i.op=O_AND; RRR; break; case 37: i.op=O_OR; RRR; break; case 38: i.op=O_XOR; RRR; break; case 39: i.op=O_NOR; RRR; break;
   case 42: i.op=O_SLT; RRR; break; case 43: i.op=O_SLTU; RRR; break; case 44: case 45: i.op=O_DADDU; RRR; break; case 46: case 47: i.op=O_DSUBU; RRR; break;
   case 48: case 49: case 50: case 51: case 52: case 54: i.op=O_TRAP; i.s1=i.rs; i.s2=i.rt; break;
   case 56: i.op=O_DSLL; SH; break; case 58: i.op=O_DSRL; SH; break; case 59: i.op=O_DSRA; SH; break; case 60: i.op=O_DSLL32; SH; break; case 62: i.op=O_DSRL32; SH; break; case 63: i.op=O_DSRA32; SH; break; }
   return i; }
#define LD_(o) i.op=o; i.s1=i.rs; i.d=i.rt; i.unit=U_LS; break
#define ST_(o) i.op=o; i.s1=i.rs; i.s2=i.rt; i.unit=U_LS; break
#define IM_(o) i.op=o; i.s1=i.rs; i.d=i.rt; break
  switch(op){
   case 1: i.s1=i.rs; BRN; switch(i.rt){ case 0:i.op=O_BLTZ;break;case 1:i.op=O_BGEZ;break;case 2:i.op=O_BLTZL;break;case 3:i.op=O_BGEZL;break;case 16:i.op=O_BLTZAL;i.d=31;break;case 17:i.op=O_BGEZAL;i.d=31;break;} break;
   case 2: i.op=O_J; BRN; break; case 3: i.op=O_JAL; BRN; i.d=31; break;
   case 4: i.op=O_BEQ; goto b2; case 5: i.op=O_BNE; goto b2; case 6: i.op=O_BLEZ; goto b2; case 7: i.op=O_BGTZ; goto b2;
   case 20: i.op=O_BEQL; goto b2; case 21: i.op=O_BNEL; goto b2; case 22: i.op=O_BLEZL; goto b2; case 23: i.op=O_BGTZL; b2: i.s1=i.rs; i.s2=i.rt; BRN; break;
   case 8: case 9: IM_(O_ADDIU); case 10: IM_(O_SLTI); case 11: IM_(O_SLTIU); case 12: IM_(O_ANDI); case 13: IM_(O_ORI); case 14: IM_(O_XORI); case 15: i.op=O_LUI; i.d=i.rt; break;
   case 16: i.unit=U_LS; if (i.rs==0){ i.op=O_MFC0; i.d=i.rt; } else if (i.rs==4) { i.op=O_MTC0; } else i.op=O_COP0; break;
   case 17: if (i.rs==0){ i.op=O_MFC1; i.s1=34+i.rd; i.d=i.rt; i.unit=U_LS; i.lat=2; } else if (i.rs==4){ i.op=O_MTC1; i.s1=i.rt; i.d=34+i.rd; i.unit=U_LS; i.lat=2; }
     else if (i.rs==8){ i.s1=33; BRN; i.op=i.rt==0?O_BC1F:i.rt==1?O_BC1T:i.rt==2?O_BC1FL:O_BC1TL; }
     else { i.unit=U_FP; i.lat=4; i.s1=34+i.rd; i.s2=34+i.rt; i.d=34+i.sa; if (i.rs==20){ i.op=O_CVTSW; i.s2=0; } else switch(fu){ case 0:i.op=O_ADDS;break;case 1:i.op=O_SUBS;break;case 2:i.op=O_MULS;break;case 3:i.op=O_DIVS;i.lat=8;break;case 4:i.op=O_SQRTS;i.lat=8;break;case 5:i.op=O_ABSS;break;case 6:i.op=O_MOVS;break;case 7:i.op=O_NEGS;break;case 0x24:case 13:i.op=O_CVTWS;i.s2=0;break;case 0x28:i.op=O_MAXS;break;case 0x29:i.op=O_MINS;break;
        case 0x30:i.op=O_CF;i.d=33;break;case 0x32:i.op=O_CEQ;i.d=33;break;case 0x34:i.op=O_CLT;i.d=33;i.lat=2;break;case 0x36:i.op=O_CLE;i.d=33;i.lat=2;break; } } break;
   case 24: case 25: IM_(O_DADDIU); case 26: LD_(O_LDL); case 27: LD_(O_LDR);
   case 28: if((fu&0x1e)==8){ i.op=O_MMI; RRR; break; } switch(fu){ case 0:i.op=O_MADD;RRR;i.unit=U_MAC;i.lat=4;break;case 1:i.op=O_MADDU;RRR;i.unit=U_MAC;i.lat=4;break;case 4:i.op=O_PLZCW;i.s1=i.rs;i.d=i.rd;break;
      case 0x18:i.op=O_MULT1;RRR;i.unit=U_MAC;i.lat=4;break;case 0x19:i.op=O_MULTU1;RRR;i.unit=U_MAC;i.lat=4;break;case 0x1a:i.op=O_DIV1;i.s1=i.rs;i.s2=i.rt;i.d=32;i.lat=37;i.unit=U_MAC;break;case 0x1b:i.op=O_DIVU1;i.s1=i.rs;i.s2=i.rt;i.d=32;i.lat=37;i.unit=U_MAC;break;
      case 0x10:i.op=O_MFHI1;i.s1=32;i.d=i.rd;break;case 0x12:i.op=O_MFLO1;i.s1=32;i.d=i.rd;break;case 0x11:i.op=O_MTHI1;i.s1=i.rs;break;case 0x13:i.op=O_MTLO1;i.s1=i.rs;break;case 0x30:i.op=O_PMFHLLW;i.s1=32;i.d=i.rd;break; } break;
   case 30: LD_(O_LQ); case 31: ST_(O_SQ); case 32: LD_(O_LB); case 33: LD_(O_LH); case 34: LD_(O_LWL); case 35: LD_(O_LW); case 36: LD_(O_LBU); case 37: LD_(O_LHU); case 38: LD_(O_LWR); case 39: LD_(O_LWU);
   case 40: ST_(O_SB); case 41: ST_(O_SH); case 42: ST_(O_SWL); case 43: ST_(O_SW); case 44: ST_(O_SDL); case 45: ST_(O_SDR); case 46: ST_(O_SWR); case 47: i.op=O_CACHE; i.unit=U_LS; break;
   case 49: i.op=O_LWC1; i.s1=i.rs; i.d=34+i.rt; i.unit=U_LS; break; case 51: i.op=O_NOP; break; case 55: LD_(O_LD); case 57: i.op=O_SWC1; i.s1=i.rs; i.s2=34+i.rt; i.unit=U_LS; break; case 63: ST_(O_SD); }
  if (i.op==O_LWL||i.op==O_LWR||i.op==O_LDL||i.op==O_LDR) i.s2=i.rt;
  return i; }
/* ---- servicios para el programa de prueba (syscall con v1=0x7Fxx) ---- */
static const char *romdir; static char **gargv; static int gargc; static u8 *rf[256]; static u32 rl[256], rc[256]; static int nrf;
static void scan(void){ DIR*d=opendir(romdir); struct dirent*e; while(d&&(e=readdir(d))){ if(e->d_name[0]=='.')continue; char p[600]; snprintf(p,600,"%s/%s",romdir,e->d_name); FILE*f=fopen(p,"rb"); if(!f)continue; fseek(f,0,2); long l=ftell(f); rewind(f); rf[nrf]=malloc(l+1); rl[nrf]=fread(rf[nrf],1,l,f); rc[nrf]=crc32(0,rf[nrf],l); { unsigned v_; if(sscanf(e->d_name,"crc_%x",&v_)==1) rc[nrf]=v_; } fclose(f); nrf++; } }
static int fcmp(const void*a,const void*b){ const Fn*x=a,*y=b; u64 p=x->ex+x->im+x->dm+x->br+x->dep,q=y->ex+y->im+y->dm+y->br+y->dep; return p<q?1:p>q?-1:0; }
static u64 c0; static void stats_reset(void){ T_im=T_dm=T_br=T_dep=N_im=N_dm=N_wb=N_mp=0; ninst=0; c0=cyc; if(pcst) memset(pcst,0,4*((cend-cbase)>>2)); for(int i=0;i<nfn;i++){ fn[i].ex=fn[i].im=fn[i].dm=fn[i].br=fn[i].dep=fn[i].calls=fn[i].nim=fn[i].ndm=0; } }
static void report(int nf){ double k=294912.0*nf; Fn*g=malloc(sizeof(Fn)*nfn); memcpy(g,fn,sizeof(Fn)*nfn); qsort(g,nfn,sizeof(Fn),fcmp);
  u64 tot=cyc-c0; printf("PERFIL %d fotogramas: %.2f ms/fot | instr %.2fM | cache codigo %.2f ms (%.1fK fallos) | cache datos %.2f ms (%.1fK, %.1fK escrituras) | saltos %.2f | esperas %.2f | resto %.2f\n",nf,tot/k,ninst/1e6/nf,T_im/k,N_im/1e3/nf,T_dm/k,N_dm/1e3/nf,N_wb/1e3/nf,T_br/k,T_dep/k,(tot-T_im-T_dm-T_br-T_dep)/k);
  int n=getenv("TOP")?atoi(getenv("TOP")):25; for(int i=0;i<n&&i<nfn;i++){ Fn*f=g+i; printf("%7.3f ms  ejec %.2f  codigo %.2f  datos %.2f  saltos %.2f  esperas %.2f  llamadas %6.0f  %s\n",(f->ex+f->im+f->dm+f->br+f->dep)/k,f->ex/k,f->im/k,f->dm/k,f->br/k,f->dep/k,(double)f->calls/nf,f->n);} free(g); if(pcst){ for(int q=1;q<nfn;q++) if(strstr(fn[q].n,pcf)&&fn[q].calls){ printf("== %s\n",fn[q].n); for(u32 a=fn[q].a;a<cend&&fnof[(a-cbase)>>2]==q;a+=4) if(pcst[(a-cbase)>>2]/k>0.0005) printf("%08x %.3f\n",a,pcst[(a-cbase)>>2]/k); } } fflush(stdout); }
static void sys(void){ u32 n=(u32)R[3]; s64 r=0; u32 a=(u32)R[4],b=(u32)R[5],c=(u32)R[6];
  switch(n){
   case 0x7F00: fputs((char*)P(a),stdout); fflush(stdout); break;
   case 0x7F01: exit((int)a);
   case 0x7F02: { r=-1; for(int i=0;i<nrf;i++) if (rc[i]==a){ u32 l=rl[i]<c?rl[i]:c; memcpy(P(b),rf[i],l); r=l; break; } } break;
   case 0x7F03: { char*e=getenv((char*)P(a)); r=e?strtol(e,0,0):(s32)b; } break;
   case 0x7F04: strcpy((char*)P(a),gargv[2]); break;
   case 0x7F05: timing=a; break;
   case 0x7F06: stats_reset(); break; case 0x7F07: report(a); break;
   case 0x7F09: { static FILE*sf; if(!sf) sf=fopen("/tmp/ee.raw","wb"); fwrite(P(a),1,b,sf); fflush(sf); r=0; } break;
   case 0x7F08: { FILE*f=fopen((char*)P(a),"wb"); fwrite(P(b),1,c,f); fclose(f);} break;
   case 0x3E: r=0x01ff0000; break;
   default: { static u8 seen[256]; if((s32)n<0)n=-n; if(n<256&&!seen[n]){seen[n]=1; fprintf(stderr,"[syscall %u]\n",n);} r=(n==0x40||n==0x41)?1:a; } }
  R[2]=r; }
#define SX32(x) ((u64)(s64)(s32)(x))
static u32 entry_pc;
static void die(u32 pc,const char*m){ fprintf(stderr,"!! %s pc=%08x (%s) raw=%08x ra=%08x\n",m,pc,fn[fnof[(pc-cbase)>>2]].n,code[(pc-cbase)>>2].raw,(u32)R[31]); exit(3); }
static void run(void){
  u32 pc=entry_pc, npc=pc+4; int inds=0; (void)inds;
  for(;;){
    if (pc-cbase>=cend-cbase) { fprintf(stderr,"!! salto fuera del codigo pc=%08x ra=%08x\n",pc,(u32)R[31]); exit(3); }
    const u32 ix=(pc-cbase)>>2; if(pcst&&timing){ static u64 lc; static u32 li; pcst[li]+=cyc-lc; lc=cyc; li=ix; } const In *i=code+ix; u32 next=npc+4; ninst++;
    u64 iss=0; u32 ea=0;
    if (timing){ cf=fn+fnof[ix]; if (((pc&63)==0)||!inds) icache(pc); else if (itag[(pc>>6)&127][0]!=(pc>>6)&&itag[(pc>>6)&127][1]!=(pc>>6)) icache(pc); inds=1;
      u64 t=rdy[i->s1]; int wr=why[i->s1]; if (rdy[i->s2]>t){ t=rdy[i->s2]; wr=why[i->s2]; }
      /* emision doble */
      int pair = slotfree && !(i->unit==lastunit && i->unit!=U_ALU) && i->unit!=U_SER && lastunit!=U_SER && !(lastd && (lastd==i->s1||lastd==i->s2||lastd==i->d)) && !(i->unit==U_MAC&&lastunit==U_FP) && !(i->unit==U_FP&&lastunit==U_MAC);
      if (pair && t<=cyc) { slotfree=0; iss=cyc; }
      else { cyc++; cf->ex++; if (t>cyc){ u64 d=t-cyc; if (wr){ T_dm+=d; cf->dm+=d; } else { T_dep+=d; cf->dep+=d; } cyc=t; } iss=cyc; slotfree=1; }
      lastunit=i->unit; lastd=i->d;
      if (i->unit!=U_LS || i->lat>1) if (i->d){ rdy[i->d]=iss+i->lat; why[i->d]=0; if (i->unit==U_MAC) { rdy[32]=iss+i->lat; why[32]=0; } }
    }
#define VS R[i->rs]
#define VT R[i->rt]
#define WD(v) do{ if(i->rd) R[i->rd]=(v); }while(0)
#define WT(v) do{ if(i->rt) R[i->rt]=(v); }while(0)
#define EA ea=(u32)VS+i->imm
#define TLD(r_) if(timing){ int ms; u64 q=dcache(ea,0,iss,&ms); rdy[r_]=q; why[r_]=ms; if(ms&&memfree-iss>2*(u64)pDM){ u64 d=memfree-(u64)pDM-iss; T_dm+=d; cf->dm+=d; cyc+=d; slotfree=0; } }
#define TST if(timing){ int ms; dcache(ea,1,iss,&ms); if(ms&&memfree-iss>2*(u64)pDM){ u64 d=memfree-(u64)pDM-iss; T_dm+=d; cf->dm+=d; cyc+=d; slotfree=0; } }
#define AL(n) if(ea&(n)) die(pc,"acceso no alineado")
    int isb=0,tk=0; u32 tg=0; int likely=0;
    switch(i->op){
    case O_NOP: case O_SYNC: case O_CACHE: case O_COP0: case O_MTC0: break;
    case O_SLL: WD(SX32((u32)VT<<i->sa)); break; case O_SRL: WD(SX32((u32)VT>>i->sa)); break; case O_SRA: WD(SX32((s32)VT>>i->sa)); break;
    case O_SLLV: WD(SX32((u32)VT<<(VS&31))); break; case O_SRLV: WD(SX32((u32)VT>>(VS&31))); break; case O_SRAV: WD(SX32((s32)VT>>(VS&31))); break;
    case O_JR: isb=2; tk=1; tg=(u32)VS; break; case O_JALR: isb=2; tk=1; tg=(u32)VS; WD(SX32(pc+8)); break;
    case O_MOVZ: if(!VT) WD(VS); break; case O_MOVN: if(VT) WD(VS); break;
    case O_SYSCALL: sys(); break; case O_BREAK: die(pc,"break");
    case O_TRAP: if ((i->raw&63)==52 && VS==VT) die(pc,"teq (division por cero)"); break;
    case O_MFHI: WD(HI); break; case O_MTHI: HI=VS; break; case O_MFLO: WD(LO); break; case O_MTLO: LO=VS; break;
    case O_MFHI1: WD(HI1); break; case O_MTHI1: HI1=VS; break; case O_MFLO1: WD(LO1); break; case O_MTLO1: LO1=VS; break;
    case O_DSLLV: WD(VT<<(VS&63)); break; case O_DSRLV: WD(VT>>(VS&63)); break; case O_DSRAV: WD((s64)VT>>(VS&63)); break;
    case O_MULT: { s64 v=(s64)(s32)VS*(s32)VT; LO=SX32(v); HI=SX32(v>>32); WD(LO);} break; case O_MULTU: { u64 v=(u64)(u32)VS*(u32)VT; LO=SX32(v); HI=SX32(v>>32); WD(LO);} break;
    case O_MULT1: { s64 v=(s64)(s32)VS*(s32)VT; LO1=SX32(v); HI1=SX32(v>>32); WD(LO1);} break; case O_MULTU1: { u64 v=(u64)(u32)VS*(u32)VT; LO1=SX32(v); HI1=SX32(v>>32); WD(LO1);} break;
    case O_MADD: { s64 v=(s64)(((u64)(u32)HI<<32)|(u32)LO)+(s64)(s32)VS*(s32)VT; LO=SX32(v); HI=SX32(v>>32); WD(LO);} break; case O_MADDU: { u64 v=(((u64)(u32)HI<<32)|(u32)LO)+(u64)(u32)VS*(u32)VT; LO=SX32(v); HI=SX32(v>>32); WD(LO);} break;
    case O_DIV: { s32 a=VS,b=VT; if(b==0){LO=a<0?1:-1;HI=SX32(a);} else if(a==(s32)0x80000000&&b==-1){LO=SX32(a);HI=0;} else {LO=SX32(a/b);HI=SX32(a%b);} } break;
    case O_DIVU: { u32 a=VS,b=VT; if(!b){LO=-1;HI=SX32(a);} else {LO=SX32(a/b);HI=SX32(a%b);} } break;
    case O_DIV1: { s32 a=VS,b=VT; if(b&&!(a==(s32)0x80000000&&b==-1)){LO1=SX32(a/b);HI1=SX32(a%b);} } break; case O_DIVU1: { u32 a=VS,b=VT; if(b){LO1=SX32(a/b);HI1=SX32(a%b);} } break;
    case O_ADDU: WD(SX32((u32)VS+(u32)VT)); break; case O_SUBU: WD(SX32((u32)VS-(u32)VT)); break; case O_AND: WD(VS&VT); break; case O_OR: WD(VS|VT); break; case O_XOR: WD(VS^VT); break; case O_NOR: WD(~(VS|VT)); break;
    case O_SLT: WD((s64)VS<(s64)VT); break; case O_SLTU: WD(VS<VT); break; case O_DADDU: WD(VS+VT); break; case O_DSUBU: WD(VS-VT); break;
    case O_DSLL: WD(VT<<i->sa); break; case O_DSRL: WD(VT>>i->sa); break; case O_DSRA: WD((s64)VT>>i->sa); break; case O_DSLL32: WD(VT<<(i->sa+32)); break; case O_DSRL32: WD(VT>>(i->sa+32)); break; case O_DSRA32: WD((s64)VT>>(i->sa+32)); break;
    case O_BLTZL: likely=1; case O_BLTZ: isb=1; tk=(s64)VS<0; break; case O_BGEZL: likely=1; case O_BGEZ: isb=1; tk=(s64)VS>=0; break;
    case O_BLTZAL: isb=1; tk=(s64)VS<0; R[31]=SX32(pc+8); break; case O_BGEZAL: isb=1; tk=(s64)VS>=0; R[31]=SX32(pc+8); break;
    case O_J: isb=3; tk=1; tg=(pc&0xf0000000)|((i->raw&0x3ffffff)<<2); break; case O_JAL: isb=3; tk=1; tg=(pc&0xf0000000)|((i->raw&0x3ffffff)<<2); R[31]=SX32(pc+8); break;
    case O_BEQL: likely=1; case O_BEQ: isb=1; tk=VS==VT; break; case O_BNEL: likely=1; case O_BNE: isb=1; tk=VS!=VT; break;
    case O_BLEZL: likely=1; case O_BLEZ: isb=1; tk=(s64)VS<=0; break; case O_BGTZL: likely=1; case O_BGTZ: isb=1; tk=(s64)VS>0; break;
    case O_ADDIU: WT(SX32((u32)VS+i->imm)); break; case O_SLTI: WT((s64)VS<(s64)i->imm); break; case O_SLTIU: WT(VS<(u64)(s64)i->imm); break;
    case O_ANDI: WT(VS&(u16)i->imm); break; case O_ORI: WT(VS|(u16)i->imm); break; case O_XORI: WT(VS^(u16)i->imm); break; case O_LUI: WT(SX32((u32)(u16)i->imm<<16)); break; case O_DADDIU: WT(VS+(s64)i->imm); break;
    case O_MFC0: if (i->rd==9) WT(SX32((u32)cyc)); else WT(0); break;
    case O_LB: EA; TLD(i->rt); WT((s64)(int8_t)M8(ea)); break; case O_LBU: EA; TLD(i->rt); WT(M8(ea)); break;
    case O_LH: EA; AL(1); TLD(i->rt); WT((s64)(s16)M16(ea)); break; case O_LHU: EA; AL(1); TLD(i->rt); WT(M16(ea)); break;
    case O_LW: EA; AL(3); TLD(i->rt); WT(SX32(M32(ea))); break; case O_LWU: EA; AL(3); TLD(i->rt); WT((u64)M32(ea)); break; case O_LD: EA; AL(7); TLD(i->rt); WT(M64(ea)); break;
    case O_LQ: EA; ea&=~15; TLD(i->rt); if(i->rt){ R[i->rt]=M64(ea); RH[i->rt]=M64(ea+8);} break; case O_SQ: EA; ea&=~15; TST; M64(ea)=VT; M64(ea+8)=RH[i->rt]; break;
    case O_LWL: { EA; TLD(i->rt); u32 m=M32(ea&~3); int s=ea&3; static const u32 k[4]={0xffffff,0xffff,0xff,0}; WT(SX32(((u32)VT&k[s])|(m<<(24-8*s)))); } break;
    case O_LWR: { EA; TLD(i->rt); u32 m=M32(ea&~3); int s=ea&3; if(!s) WT(SX32(m)); else WT(SX32(((u32)VT&(0xffffffffu<<(32-8*s)))|(m>>(8*s)))); } break;
    case O_LDL: { EA; TLD(i->rt); u64 m=M64(ea&~7); int s=ea&7; u64 k=s==7?0:(~0ull>>(8*(s+1))); WT((VT&k)|(m<<(56-8*s))); } break;
    case O_LDR: { EA; TLD(i->rt); u64 m=M64(ea&~7); int s=ea&7; u64 k=s?(~0ull<<(64-8*s)):0; WT((VT&k)|(m>>(8*s))); } break;
    case O_SB: EA; TST; M8(ea)=VT; break; case O_SH: EA; AL(1); TST; M16(ea)=VT; break; case O_SW: EA; AL(3); if((ea>>28)==1) break; TST; M32(ea)=VT; break; case O_SD: EA; AL(7); TST; M64(ea)=VT; break;
    case O_SWL: { EA; TST; int s=ea&3; for(int k=0;k<=s;k++) M8((ea&~3)+k)=(u32)VT>>(8*(3-s+k)); } break; case O_SWR: { EA; TST; int s=ea&3; for(int k=s;k<4;k++) M8((ea&~3)+k)=(u32)VT>>(8*(k-s)); } break;
    case O_SDL: { EA; TST; int s=ea&7; for(int k=0;k<=s;k++) M8((ea&~7)+k)=VT>>(8*(7-s+k)); } break; case O_SDR: { EA; TST; int s=ea&7; for(int k=s;k<8;k++) M8((ea&~7)+k)=VT>>(8*(k-s)); } break;
    case O_LWC1: EA; TLD(34+i->rt); F[i->rt].u=M32(ea); break; case O_SWC1: EA; TST; M32(ea)=F[i->rt].u; break;
    case O_PLZCW: { u32 a=(u32)VS,b=(u32)(VS>>32); a^=(s32)a>>31; b^=(s32)b>>31; u32 x=(a?__builtin_clz(a):32)-1,y=(b?__builtin_clz(b):32)-1; WD(x|((u64)y<<32)); } break;
    case O_MMI: { u64 al=VS,ah=RH[i->rs],bl=VT,bh=RH[i->rt],l=0,h=0; switch(((i->raw&63)<<8)|i->sa){
      case 0x090e: l=bl; h=al; break; case 0x290e: l=ah; h=bh; break; case 0x0912: l=al&bl; h=ah&bh; break; case 0x2913: l=~(al|bl); h=~(ah|bh); break;
      case 0x291b: l=(bl&0xffff)*0x0001000100010001ull; h=(bh&0xffff)*0x0001000100010001ull; break;
      case 0x0809: for(int k=0;k<8;k++){ l|=(u64)(u8)((al>>(8*k))-(bl>>(8*k)))<<(8*k); h|=(u64)(u8)((ah>>(8*k))-(bh>>(8*k)))<<(8*k);} break;
      default: die(pc,"MMI desconocida"); } if(i->rd){ R[i->rd]=l; RH[i->rd]=h; } } break;
    case O_PMFHLLW: WD((u64)(u32)LO|((u64)(u32)HI<<32)); break;
    case O_MFC1: WT(SX32(F[i->rd].u)); break; case O_MTC1: F[i->rd].u=(u32)VT; break;
    case O_BC1FL: likely=1; case O_BC1F: isb=1; tk=!FCC; break; case O_BC1TL: likely=1; case O_BC1T: isb=1; tk=FCC; break;
#define fs F[i->rd]
#define ft F[i->rt]
#define fd F[i->sa]
    case O_ADDS: fd.f=fs.f+ft.f; break; case O_SUBS: fd.f=fs.f-ft.f; break; case O_MULS: fd.f=fs.f*ft.f; break; case O_DIVS: fd.f=fs.f/ft.f; break; case O_SQRTS: fd.f=sqrtf(fabsf(ft.f)); break;
    case O_ABSS: fd.f=fabsf(fs.f); break; case O_MOVS: fd=fs; break; case O_NEGS: fd.u=fs.u^0x80000000; break; case O_CVTSW: fd.f=(float)fs.s; break;
    case O_CVTWS: { float v=fs.f; fd.s=v>=2147483648.0f?0x7fffffff:v<=-2147483648.0f?(s32)0x80000000:(s32)v; } break; case O_MAXS: fd.f=fs.f>ft.f?fs.f:ft.f; break; case O_MINS: fd.f=fs.f<ft.f?fs.f:ft.f; break;
    case O_CF: FCC=0; break; case O_CEQ: FCC=fs.f==ft.f; break; case O_CLT: FCC=fs.f<ft.f; break; case O_CLE: FCC=fs.f<=ft.f; break;
    default: die(pc,"instruccion desconocida");
    }
    if (isb){ if (isb==1) tg=pc+4+((s32)i->imm<<2);
      if (timing){ int pen=0; u32 h=ix&0xfffff; if (isb==1){ int pr=bht[h]>=2; if (pr!=tk){ pen=pMP; N_mp++; } else if (tk && !(btt[(pc>>2)&63]==pc)) pen=pBT; if (tk){ if(bht[h]<3)bht[h]++; } else if (bht[h]) bht[h]--; }
         else if (isb==3) { if (btt[(pc>>2)&63]!=pc) pen=pBT; } else pen=pJR;
         if (tk) btt[(pc>>2)&63]=pc;
         if (pen){ T_br+=pen; cf->br+=pen; /* el hueco del salto se ejecuta antes; la penalizacion se suma igual */ cyc+=pen; slotfree=0; }
         if (isb>=2 && tk) fn[fnof[(tg-cbase)>>2]].calls += (fn[fnof[(tg-cbase)>>2]].a==tg); }
      if (tk) next=tg; else if (likely){ pc=npc+4; npc=pc+4; continue; } }
    pc=npc; npc=next;
  } }
int main(int c,char**v){ gargv=v; gargc=c; setvbuf(stdout,0,_IOLBF,0); romdir=v[3]; scan(); cf=&dummy;
  char*e; if((e=getenv("DM")))pDM=atof(e); if((e=getenv("IM")))pIM=atof(e); if((e=getenv("WB")))pWB=atof(e); if((e=getenv("MP")))pMP=atoi(e); if((e=getenv("JR")))pJR=atoi(e); if((e=getenv("BT")))pBT=atoi(e);
  ram=calloc(1,MEMSZ+4096); FILE*f=fopen(v[1],"rb"); fseek(f,0,2); long l=ftell(f); rewind(f); u8*b=malloc(l); fread(b,1,l,f); fclose(f);
  Elf32_Ehdr*h=(void*)b; Elf32_Phdr*p=(void*)(b+h->e_phoff); for(int i=0;i<h->e_phnum;i++) if(p[i].p_type==PT_LOAD) memcpy(P(p[i].p_vaddr),b+p[i].p_offset,p[i].p_filesz);
  Elf32_Shdr*s=(void*)(b+h->e_shoff); char*sn=(char*)(b+s[h->e_shstrndx].sh_offset); cbase=~0u; for(int i=0;i<h->e_shnum;i++) if((s[i].sh_flags&SHF_EXECINSTR)&&s[i].sh_type==SHT_PROGBITS){ if(s[i].sh_addr<cbase)cbase=s[i].sh_addr; if(s[i].sh_addr+s[i].sh_size>cend)cend=s[i].sh_addr+s[i].sh_size; }
  (void)sn; u32 n=(cend-cbase)>>2; code=malloc(sizeof(In)*(n+1)); for(u32 i=0;i<n;i++) code[i]=dec(M32(cbase+i*4)); fnof=calloc(4,n+1); bht=malloc(1<<20); memset(bht,1,1<<20);
  memset(itag,255,sizeof itag); memset(dtag,255,sizeof dtag);
  fn=calloc(sizeof(Fn),60000); fn[nfn++].n="(?)"; for(int i=0;i<h->e_shnum;i++) if(s[i].sh_type==SHT_SYMTAB){ Elf32_Sym*y=(void*)(b+s[i].sh_offset); char*st=(char*)(b+s[s[i].sh_link].sh_offset); for(u32 k=0;k<s[i].sh_size/sizeof*y;k++) if(ELF32_ST_TYPE(y[k].st_info)==STT_FUNC&&y[k].st_size&&y[k].st_value>=cbase&&y[k].st_value<cend){ fn[nfn].n=st+y[k].st_name; fn[nfn].a=y[k].st_value; for(u32 a=y[k].st_value;a<y[k].st_value+y[k].st_size&&a<cend;a+=4) fnof[(a-cbase)>>2]=nfn; nfn++; } }
  if((pcf=getenv("PCF"))) pcst=calloc(4,n+1); entry_pc=h->e_entry; R[29]=0x01fffe00; run(); }
