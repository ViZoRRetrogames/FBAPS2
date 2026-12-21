/* Envoltorio del nucleo C68K (Stephane Dallongeville, modificado por NJ, del
   port FBA4PSP) para el interfaz Sek de FB Alpha 0.2.97.44 en PS2.
   El nucleo usa funciones "inline static"; aqui se exportan. */
#include "c68k.c"

int C68KExecPS2(c68k_struc *cpu, int cycles) { return C68k_Exec(cpu, cycles); }
void C68KInitPS2(c68k_struc *cpu) { C68k_Init(cpu); }
void C68KExitPS2(void) { C68k_Exit(); }
void C68KResetPS2(c68k_struc *cpu) { C68k_Reset(cpu); }
unsigned int C68KGetRegPS2(c68k_struc *cpu, int reg) { return C68k_Get_Reg(cpu, reg); }
void C68KSetRegPS2(c68k_struc *cpu, int reg, unsigned int val) { C68k_Set_Reg(cpu, reg, val); }

/* crea la tabla de saltos (256 KB) al arrancar el programa, antes de cualquier
   juego, para que no quede en medio de la memoria que luego usan los juegos */
void C68KPreInitPS2(void)
{
	static c68k_struc dummy;
	C68k_Init(&dummy);
}
