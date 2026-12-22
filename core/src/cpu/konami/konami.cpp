/*** konami: Portable Konami cpu emulator ******************************************

    Copyright Nicola Salmoria and the MAME Team

    Based on M6809 cpu core copyright John Butler

    References:

        6809 Simulator V09, By L.C. Benschop, Eidnhoven The Netherlands.

        m6809: Portable 6809 emulator, DS (6809 code in MAME, derived from
            the 6809 Simulator V09)

        6809 Microcomputer Programming & Interfacing with Experiments"
            by Andrew C. Staugaard, Jr.; Howard W. Sams & Co., Inc.

    System dependencies:    UINT16 must be 16 bit unsigned int
                            UINT8 must be 8 bit unsigned int
                            UINT32 must be more than 16 bits
                            arrays up to 65536 bytes must be supported
                            machine must be twos complement

    History:
991022 HJB:
    Tried to improve speed: Using bit7 of cycles1 as flag for multi
    byte opcodes is gone, those opcodes now instead go through opcode2().
    KONAMI_INLINEd fetch_effective_address() into that function as well.
    Got rid of the slow/fast flags for stack (S and U) memory accesses.
    Minor changes to use 32 bit values as arguments to memory functions
    and added defines for that purpose (e.g. X = 16bit XD = 32bit).

990720 EHC:
    Created this file

*****************************************************************************/

#include "burnint.h"
#include "konami.h"
#include "konami_intf.h"
#include <stddef.h>
#define VERBOSE 0

#define change_pc(x)	do {} while (0)
#define logerror printf

#define LOG(x)	do { if (VERBOSE) logerror x; } while (0)

/* PS2: todas las instrucciones se incrustan en una sola funcion (konamirun.inc) */
#define KONAMI_INLINE	static inline __attribute__((always_inline))

/* Konami Registers */
typedef struct
{
	PAIR	pc; 		/* Program counter */
	PAIR    ppc;        /* Previous program counter */
	PAIR    d;          /* Accumulator a and b */
	PAIR    dp;         /* Direct Page register (page in MSB) */
	PAIR	u, s;		/* Stack pointers */
	PAIR	x, y;		/* Index registers */
	UINT8   cc;
	UINT8	ireg;		/* first opcode */
	UINT8   irq_state[2];
	INT32   extra_cycles; /* cycles used up by interrupts */
	UINT8   int_state;  /* SYNC and CWAI flags */
	UINT8	nmi_state;
	INT32   nTotalCycles;
	INT32   hold_irq;
	int     (*irq_callback)(int irqline);
	void 	(*setlines_callback)( int lines ); /* callback called when A16-A23 are set */
	INT32	icount;
	PAIR	ea_;
} konami_Regs;

/* flag bits in the cc register */
#define CC_C    0x01        /* Carry */
#define CC_V    0x02        /* Overflow */
#define CC_Z    0x04        /* Zero */
#define CC_N    0x08        /* Negative */
#define CC_II   0x10        /* Inhibit IRQ */
#define CC_H    0x20        /* Half (auxiliary) carry */
#define CC_IF   0x40        /* Inhibit FIRQ */
#define CC_E    0x80        /* entire state pushed */

/* Konami registers */
static konami_Regs konami_g;
extern UINT8 *konami_mem[3][0x100];

/* PS2: la estructura, el mapa de memoria y el contador de ciclos viven en registros
   fijos del EE mientras corre la CPU (los conserva cualquier funcion llamada desde
   aqui). KScope los pone y los devuelve en las entradas desde fuera. */
#if defined(BUILD_PS2) && defined(__mips__)
register konami_Regs *kReg asm("$23");
register UINT8 *(*kMem)[0x100] asm("$22");
register INT32 kIC asm("$21");
register UINT32 kPC asm("$20");		/* PC: los 16 bits de abajo; los de arriba pueden llevar basura */
struct KScope {
	konami_Regs *a; UINT8 *(*b)[0x100]; INT32 c; UINT32 p;
	__attribute__((always_inline)) KScope() { a = kReg; b = kMem; c = kIC; p = kPC; kReg = &konami_g; kMem = konami_mem; kPC = konami_g.pc.d; }
	__attribute__((always_inline)) ~KScope() { kReg = a; kMem = b; kIC = c; konami_g.pc.d = kPC & 0xffff; kPC = p; }
};
#else
#define kReg (&konami_g)
#define kMem konami_mem
#define kIC konami_g.icount
static UINT32 kPC;
struct KScope { UINT32 p; KScope() { p = kPC; kPC = konami_g.pc.d; } ~KScope() { konami_g.pc.d = kPC & 0xffff; kPC = p; } };
#endif
#define konami (*kReg)

#define	pPPC    konami.ppc
#define pU		konami.u
#define pS		konami.s
#define pX		konami.x
#define pY		konami.y
#define pD		konami.d

#define	PPC		konami.ppc.w.l
#define PC  	kPC
#define PCD 	(kPC & 0xffff)
#define U		konami.u.w.l
#define UD		konami.u.d
#define S		konami.s.w.l
#define SD		konami.s.d
#define X		konami.x.w.l
#define XD		konami.x.d
#define Y		konami.y.w.l
#define YD		konami.y.d
#define D   	konami.d.w.l
#define A   	konami.d.b.h
#define B		konami.d.b.l
#define DP		konami.dp.b.h
#define DPD 	konami.dp.d
#define CC  	konami.cc

#define ea konami.ea_         /* effective address */
#define EA	ea.w.l
#define EAD ea.d

#define KONAMI_CWAI		8	/* set when CWAI is waiting for an interrupt */
#define KONAMI_SYNC		16	/* set when SYNC is waiting for an interrupt */
#define KONAMI_LDS		32	/* set when LDS occured at least once */

static int nCyclesToDo = 0;

#define CHECK_IRQ_LINES 												\
	if( konami.irq_state[KONAMI_IRQ_LINE] != CPU_IRQSTATUS_NONE ||				\
		konami.irq_state[KONAMI_FIRQ_LINE] != CPU_IRQSTATUS_NONE )				\
		konami.int_state &= ~KONAMI_SYNC; /* clear SYNC flag */			\
	if( konami.irq_state[KONAMI_FIRQ_LINE]!=CPU_IRQSTATUS_NONE && !(CC & CC_IF) ) \
	{																	\
		/* fast IRQ */													\
		/* state already saved by CWAI? */								\
		if( konami.int_state & KONAMI_CWAI )							\
		{																\
			konami.int_state &= ~KONAMI_CWAI;  /* clear CWAI */			\
			konami.extra_cycles += 7;		 /* subtract +7 cycles */	\
        }                                                               \
		else															\
		{																\
			CC &= ~CC_E;				/* save 'short' state */        \
			PUSHPC;												\
			PUSHBYTE(CC);												\
			konami.extra_cycles += 10;	/* subtract +10 cycles */		\
		}																\
		CC |= CC_IF | CC_II;			/* inhibit FIRQ and IRQ */		\
		PC = RM16(0xfff6); 											\
		change_pc(PC);					/* TS 971002 */ 				\
	    if (konami.hold_irq == (1 << KONAMI_FIRQ_LINE)) {               \
		    konami.hold_irq = 0;                                        \
		    konami.irq_state[KONAMI_FIRQ_LINE] = 0;                     \
	    }                                                               \
        (void)(*konami.irq_callback)(KONAMI_FIRQ_LINE);					\
	}																	\
	else																\
	if( konami.irq_state[KONAMI_IRQ_LINE]!=CPU_IRQSTATUS_NONE && !(CC & CC_II) )\
	{																	\
		/* standard IRQ */												\
		/* state already saved by CWAI? */								\
		if( konami.int_state & KONAMI_CWAI )							\
		{																\
			konami.int_state &= ~KONAMI_CWAI;  /* clear CWAI flag */	\
			konami.extra_cycles += 7;		 /* subtract +7 cycles */	\
		}																\
		else															\
		{																\
			CC |= CC_E; 				/* save entire state */ 		\
			PUSHPC;												\
			PUSHWORD(pU);												\
			PUSHWORD(pY);												\
			PUSHWORD(pX);												\
			PUSHBYTE(DP);												\
			PUSHBYTE(B);												\
			PUSHBYTE(A);												\
			PUSHBYTE(CC);												\
			konami.extra_cycles += 19;	 /* subtract +19 cycles */		\
		}																\
		CC |= CC_II;					/* inhibit IRQ */				\
		PC = RM16(0xfff8); 											\
		change_pc(PC);					/* TS 971002 */ 				\
	    if (konami.hold_irq == (1 << KONAMI_IRQ_LINE)) {                \
		    konami.hold_irq = 0;                                        \
		    konami.irq_state[KONAMI_IRQ_LINE] = 0;                      \
	    }                                                               \
		(void)(*konami.irq_callback)(KONAMI_IRQ_LINE);					\
	}

/* public globals */
#define konami_ICount kIC

/* PS2: espera activa generica (ver ps2_idle.h) */
#include "../ps2_idle.h"
static PS2IdleState ps2idle;
static __attribute__((noinline)) void ps2_idle_back(void)
{
	if (!ps2cpu_idle_on || PS2IdleQuickMiss(&ps2idle, PCD) || PS2IdleQuickMiss(&ps2idle, PCD)) return;
	struct { UINT32 d, x, y, u, s, dp, w, v; UINT8 cc, md, i0, i1, is, pad[3]; } st;
	memset(&st, 0, sizeof(st));
	st.d = konami.d.d; st.x = konami.x.d; st.y = konami.y.d; st.u = konami.u.d; st.s = konami.s.d; st.dp = konami.dp.d;
	st.cc = konami.cc; st.i0 = konami.irq_state[0]; st.i1 = konami.irq_state[1]; st.is = konami.int_state;
	unsigned int period = PS2IdleTest(&ps2idle, PCD, &st, sizeof(st), (unsigned int)-konami_ICount);
	if (period) {
		/* con una interrupcion pendiente y habilitada no se salta nada */
		if ((konami.irq_state[0] && !(konami.cc & 0x10)) || (konami.irq_state[1] && !(konami.cc & 0x40))) return;
		int skip = PS2IdleSkip(konami_ICount, period);
		konami_ICount -= skip; ps2cpu_idle_cycles += skip;
	}
}
#define PS2_IDLE_CHK(oldpc) if (PCD <= (UINT32)(oldpc)) ps2_idle_back();

//int konami_Flags; /* flags for speed optimization (obsolete!!) */

/* these are re-defined in konami.h TO RAM, ROM or functions in memory.c */
/* PS2: acceso directo a las paginas de memoria (mismo resultado que konamiRead,
   konamiWrite y konamiFetch, sin la llamada a funcion para la RAM y la ROM) */
static inline __attribute__((always_inline)) UINT8 KonamiRdFast(UINT32 a) { a &= 0xffff; UINT8 *p = kMem[0][a >> 8]; return __builtin_expect(p != 0, 1) ? p[a & 0xff] : konamiRead(a); }
static inline __attribute__((always_inline)) UINT8 KonamiOpFast(UINT32 a) { a &= 0xffff; UINT8 *p = kMem[2][a >> 8]; return __builtin_expect(p != 0, 1) ? p[a & 0xff] : konamiFetch(a); }
static __attribute__((noinline)) void KonamiWrFast(UINT32 a, UINT8 d) { a &= 0xffff; UINT8 *p = kMem[1][a >> 8]; if (p) PS2_IDLE_RAMWRITE(&p[a & 0xff], d); else konamiWrite(a, d); }
#define RM(Addr)			KonamiRdFast(Addr)
#define WM(Addr,Value)		KonamiWrFast(Addr,Value)
#define ROP(Addr)			KonamiOpFast(Addr)
#define ROP_ARG(Addr)		KonamiOpFast(Addr)

#define SIGNED(a)	(UINT16)(INT16)(INT8)(a)

/* macros to access memory */
#define IMMBYTE(b)	{ b = ROP_ARG(PCD); PC++; }
#define IMMWORD(w)	{ w.d = (ROP_ARG(PCD)<<8) | ROP_ARG(PCD+1); PC += 2; }

#define PUSHBYTE(b) --S; WM(SD,b)
#define PUSHWORD(w) --S; WM(SD,w.b.l); --S; WM(SD,w.b.h)
#define PULLBYTE(b) b=KONAMI_RDMEM(SD); S++
#define PULLWORD(w) w=KONAMI_RDMEM(SD)<<8; S++; w|=KONAMI_RDMEM(SD); S++

#define PUSHPC { PAIR t_; t_.d = PC; PUSHWORD(t_); }
#define PSHUPC { PAIR t_; t_.d = PC; PSHUWORD(t_); }
#define PSHUBYTE(b) --U; WM(UD,b);
#define PSHUWORD(w) --U; WM(UD,w.b.l); --U; WM(UD,w.b.h)
#define PULUBYTE(b) b=KONAMI_RDMEM(UD); U++
#define PULUWORD(w) w=KONAMI_RDMEM(UD)<<8; U++; w|=KONAMI_RDMEM(UD); U++

#define CLR_HNZVC	CC&=~(CC_H|CC_N|CC_Z|CC_V|CC_C)
#define CLR_NZV 	CC&=~(CC_N|CC_Z|CC_V)
#define CLR_NZ		CC&=~(CC_N|CC_Z)
#define CLR_HNZC	CC&=~(CC_H|CC_N|CC_Z|CC_C)
#define CLR_NZVC	CC&=~(CC_N|CC_Z|CC_V|CC_C)
#define CLR_Z		CC&=~(CC_Z)
#define CLR_NZC 	CC&=~(CC_N|CC_Z|CC_C)
#define CLR_ZC		CC&=~(CC_Z|CC_C)

/* macros for CC -- CC bits affected should be reset before calling */
#define SET_Z(a)		if(!a)SEZ
#define SET_Z8(a)		SET_Z((UINT8)a)
#define SET_Z16(a)		SET_Z((UINT16)a)
#define SET_N8(a)		CC|=((a&0x80)>>4)
#define SET_N16(a)		CC|=((a&0x8000)>>12)
#define SET_H(a,b,r)	CC|=(((a^b^r)&0x10)<<1)
#define SET_C8(a)		CC|=((a&0x100)>>8)
#define SET_C16(a)		CC|=((a&0x10000)>>16)
#define SET_V8(a,b,r)	CC|=(((a^b^r^(r>>1))&0x80)>>6)
#define SET_V16(a,b,r)	CC|=(((a^b^r^(r>>1))&0x8000)>>14)

static const UINT8 flags8i[256]=	 /* increment */
{
CC_Z,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
CC_N|CC_V,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N
};
static const UINT8 flags8d[256]= /* decrement */
{
CC_Z,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,CC_V,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,
CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N,CC_N
};
#define SET_FLAGS8I(a)		{CC|=flags8i[(a)&0xff];}
#define SET_FLAGS8D(a)		{CC|=flags8d[(a)&0xff];}

/* combos */
#define SET_NZ8(a)			{SET_N8(a);SET_Z(a);}
#define SET_NZ16(a)			{SET_N16(a);SET_Z(a);}
#define SET_FLAGS8(a,b,r)	{SET_N8(r);SET_Z8(r);SET_V8(a,b,r);SET_C8(r);}
#define SET_FLAGS16(a,b,r)	{SET_N16(r);SET_Z16(r);SET_V16(a,b,r);SET_C16(r);}

/* macros for addressing modes (postbytes have their own code) */
#define DIRECT	EAD = DPD; IMMBYTE(ea.b.l)
#define IMM8	EAD = PCD; PC++
#define IMM16	EAD = PCD; PC+=2
#define EXTENDED IMMWORD(ea)

/* macros to set status flags */
#if defined(SEC)
#undef SEC
#endif
#define SEC CC|=CC_C
#define CLC CC&=~CC_C
#define SEZ CC|=CC_Z
#define CLZ CC&=~CC_Z
#define SEN CC|=CC_N
#define CLN CC&=~CC_N
#define SEV CC|=CC_V
#define CLV CC&=~CC_V
#define SEH CC|=CC_H
#define CLH CC&=~CC_H

/* macros for convenience */
#define DIRBYTE(b) DIRECT; b=RM(EAD)
#define DIRWORD(w) DIRECT; w.d=RM16(EAD)
#define EXTBYTE(b) EXTENDED; b=RM(EAD)
#define EXTWORD(w) EXTENDED; w.d=RM16(EAD)

/* macros for branch instructions */
#define BRANCH(f) { 					\
	UINT8 t;							\
	IMMBYTE(t); 						\
	if( f ) 							\
	{									\
		UINT32 ps2op_ = PCD;		\
		PC += SIGNED(t);				\
		PS2_IDLE_CHK(ps2op_)			\
		change_pc(PC);	/* TS 971002 */ \
	}									\
}

#define LBRANCH(f) {                    \
	PAIR t; 							\
	IMMWORD(t); 						\
	if( f ) 							\
	{									\
		konami_ICount -= 1;				\
		{ UINT32 ps2op_ = PCD;		\
		PC += t.w.l;					\
		PS2_IDLE_CHK(ps2op_) }			\
		change_pc(PC);	/* TS 971002 */ \
	}									\
}

#define NXORV  ((CC&CC_N)^((CC&CC_V)<<2))

/* macros for setting/getting registers in TFR/EXG instructions */
#define GETREG(val,reg) 				\
	switch(reg) {						\
	case 0: val = A;	break;			\
	case 1: val = B; 	break; 			\
	case 2: val = X; 	break;			\
	case 3: val = Y;	break; 			\
	case 4: val = S; 	break; /* ? */	\
	case 5: val = U;	break;			\
	default: val = 0xff; logerror("Unknown TFR/EXG idx at PC:%04x\n", PC ); break; \
}

#define SETREG(val,reg) 				\
	switch(reg) {						\
	case 0: A = val;	break;			\
	case 1: B = val;	break;			\
	case 2: X = val; 	break;			\
	case 3: Y = val;	break;			\
	case 4: S = val;	break; /* ? */	\
	case 5: U = val; 	break;			\
	default: logerror("Unknown TFR/EXG idx at PC:%04x\n", PC ); break; \
}

/* opcode timings */
static const UINT8 cycles1[] =
{
	/*   0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F */
  /*0*/  1, 1, 1, 1, 1, 1, 1, 1, 4, 4, 4, 4, 5, 5, 5, 5,
  /*1*/  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  /*2*/  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  /*3*/  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 7, 6,
  /*4*/  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 3, 3, 4, 4,
  /*5*/  4, 4, 4, 4, 4, 4, 4, 4, 3, 3, 3, 3, 3, 1, 1, 1,
  /*6*/  3, 3, 3, 3, 3, 3, 3, 3, 5, 5, 5, 5, 5, 5, 5, 5,
  /*7*/  3, 3, 3, 3, 3, 3, 3, 3, 5, 5, 5, 5, 5, 5, 5, 5,
  /*8*/  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 5,
  /*9*/  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 6,
  /*A*/  2, 2, 2, 4, 4, 4, 4, 4, 2, 2, 2, 2, 3, 3, 2, 1,
  /*B*/  3, 2, 2,11,22,11, 2, 4, 3, 3, 3, 3, 3, 3, 3, 3,
  /*C*/  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 3, 2,
  /*D*/  2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  /*E*/  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  /*F*/  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};

KONAMI_INLINE UINT32 RM16( UINT32 Addr )
{
	UINT32 result = RM(Addr) << 8;
	return result | RM((Addr+1)&0xffff);
}

KONAMI_INLINE void WM16( UINT32 Addr, PAIR *p )
{
	WM( Addr, p->b.h );
	WM( (Addr+1)&0xffff, p->b.l );
}

/****************************************************************************
 * Get all registers in given buffer
 ****************************************************************************/
#if 0
static void konami_get_context(void *dst)
{
	if( dst )
		*(konami_Regs*)dst = konami;
}
#endif

/****************************************************************************
 * Set all registers to given values
 ****************************************************************************/
#if 0
static void konami_set_context(void *src)
{
	if( src )
		konami = *(konami_Regs*)src;
    change_pc(PC);    /* TS 971002 */

    CHECK_IRQ_LINES;
}
#endif

/****************************************************************************/
/* Reset registers to their initial values                                  */
/****************************************************************************/
void konami_init(int (*irqcallback)(int))
{
	konami_g.irq_callback = irqcallback;
}

void konamiReset()
{
	KScope ks;
#if defined FBA_DEBUG
	if (!DebugCPU_KonamiInitted) bprintf(PRINT_ERROR, _T("konamiReset called without init\n"));
#endif

	konami.nTotalCycles = 0;
	konami.int_state = 0;
	konami.nmi_state = CPU_IRQSTATUS_NONE;
	konami.irq_state[0] = CPU_IRQSTATUS_NONE;
	konami.irq_state[1] = CPU_IRQSTATUS_NONE;

	DPD = 0;			/* Reset direct page register */

	CC |= CC_II;        /* IRQ disabled */
	CC |= CC_IF;        /* FIRQ disabled */

	PC = RM16(0xfffe);
	change_pc(PC);    /* TS 971002 */
}

#if 0
static void konami_exit(void)
{
}
#endif

/* Generate interrupts */
/****************************************************************************
 * Set IRQ line state
 ****************************************************************************/
void konami_set_irq_hold(INT32 irq)
{
	konami_g.hold_irq = 1 << irq;
}

void konami_set_irq_line(int irqline, int state)
{
	KScope ks;
#if defined FBA_DEBUG
	if (!DebugCPU_KonamiInitted) bprintf(PRINT_ERROR, _T("konami_set_irq_line called without init\n"));
#endif

	if (irqline == KONAMI_INPUT_LINE_NMI)
	{
		if (konami.nmi_state == state) return;
		konami.nmi_state = state;
	//	LOG(("KONAMI#%d set_nmi_line %d\n", cpu_getactivecpu(), state));
		if( state == CPU_IRQSTATUS_NONE ) return;

		/* if the stack was not yet initialized */
	    if( !(konami.int_state & KONAMI_LDS) ) return;

	    konami.int_state &= ~KONAMI_SYNC;
		/* state already saved by CWAI? */
		if( konami.int_state & KONAMI_CWAI )
		{
			konami.int_state &= ~KONAMI_CWAI;
			konami.extra_cycles += 7;	/* subtract +7 cycles next time */
	    }
		else
		{
			CC |= CC_E; 				/* save entire state */
			PUSHPC;
			PUSHWORD(pU);
			PUSHWORD(pY);
			PUSHWORD(pX);
			PUSHBYTE(DP);
			PUSHBYTE(B);
			PUSHBYTE(A);
			PUSHBYTE(CC);
			konami.extra_cycles += 19;	/* subtract +19 cycles next time */
		}
		CC |= CC_IF | CC_II;			/* inhibit FIRQ and IRQ */
		PC = RM16(0xfffc);
		change_pc(PC);					/* TS 971002 */
	}
	else if (irqline < 2)
	{
	//	LOG(("KONAMI#%d set_irq_line %d, %d\n", cpu_getactivecpu(), irqline, state));
		konami.irq_state[irqline] = state;
		if (state == CPU_IRQSTATUS_NONE) return;
		CHECK_IRQ_LINES;
	}
}

/* includes the static function prototypes and the master opcode table */
#include "konamtbl.c"

/* includes the actual opcode implementations */
#include "konamops.c"

/* execute instructions on this CPU until icount expires */
#include "ps2prof.h"
static int konamiRunReal(int cycles);
int konamiRun(int cycles)
{
	PROF_BEGIN(t);
	int r = konamiRunReal(cycles);
	PROF_END(8, t);
	return r;
}

/* PS2: bucle principal. Cada instruccion termina leyendo la siguiente y saltando
   directamente a ella: sin llamadas a funcion ni vuelta a un bucle comun. */
#ifdef KHIST
unsigned int khist[65536], kop[4][256];
#define KH khist[PCD]++;
#define KH2 kop[0][ireg]++;
#else
#define KH
#define KH2
#endif
#define KDISPATCH() do { KH ireg = ROP(PCD); PC++; KH2 goto *tm[ireg]; } while (0)
#define KNEXT(c) do { konami_ICount -= (c); if (konami_ICount <= 0) return; KDISPATCH(); } while (0)
static __attribute__((noinline)) void konami_exec(void)
{
	UINT32 ireg;
#include "konamirun.inc"
postbyte:
	int pb = konami_postbyte();
#ifdef KHIST
	kop[pb + 1][ireg]++;
#endif
	switch (pb) {
		case 0: goto *tIdx[ireg];
		case 1: goto *tDir[ireg];
		default: goto *tExt[ireg];
	}
}

static int konamiRunReal(int cycles)
{
	KScope ks;
	PS2IdleEnter(&ps2idle);	/* una sola CPU Konami por maquina */
#if defined FBA_DEBUG
	if (!DebugCPU_KonamiInitted) bprintf(PRINT_ERROR, _T("konamiRun called without init\n"));
#endif

	konami_ICount = cycles - konami.extra_cycles;
	nCyclesToDo = konami_ICount;
	konami.extra_cycles = 0;

	if( konami.int_state & (KONAMI_CWAI | KONAMI_SYNC) )
	{
		konami_ICount = 0;
	}
	else
	{
		konami_exec();	/* siempre ejecuta al menos una, como el bucle original */

		konami_ICount -= konami.extra_cycles;
		konami.extra_cycles = 0;
	}

	konami.nTotalCycles += cycles - konami_ICount;
	return cycles - konami_ICount;
}

int konamiCpuScan(int nAction)
{
#if defined FBA_DEBUG
	if (!DebugCPU_KonamiInitted) bprintf(PRINT_ERROR, _T("konamiCpuScan called without init\n"));
#endif

	if (nAction & ACB_DRIVER_DATA) {
		struct BurnArea ba;

		memset(&ba, 0, sizeof(ba));
		ba.Data	  = (unsigned char*)&konami_g;
		ba.nLen	  = STRUCT_SIZE_HELPER(konami_Regs, hold_irq);
		ba.szName = "KonamiCPU Registers";
		BurnAcb(&ba);

		SCAN_VAR(ea);
	}

	return 0;
}

void konamiSetlinesCallback(void  (*setlines_callback)(int lines))
{
#if defined FBA_DEBUG
	if (!DebugCPU_KonamiInitted) bprintf(PRINT_ERROR, _T("konamiSetlinesCallback called without init\n"));
#endif

	konami_g.setlines_callback = setlines_callback;
}

int konamiTotalCycles()
{
#if defined FBA_DEBUG
	if (!DebugCPU_KonamiInitted) bprintf(PRINT_ERROR, _T("konamiTotalCycles called without init\n"));
#endif

	return konami_g.nTotalCycles;
}

void konamiNewFrame()
{
#if defined FBA_DEBUG
	if (!DebugCPU_KonamiInitted) bprintf(PRINT_ERROR, _T("konamiNewFrame called without init\n"));
#endif

	konami_g.nTotalCycles = 0;
}
