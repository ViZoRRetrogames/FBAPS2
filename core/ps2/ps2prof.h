/* Contadores de tiempo por CPU (ciclos del EE) para el medidor del frontend */
#ifndef PS2PROF_H
#define PS2PROF_H
#include <stdint.h>
extern uint32_t nProfSekTicks, nProfZetTicks;
static inline uint32_t ProfTicks(void)
{
#if defined(BUILD_PS2) && defined(__mips__)
	uint32_t c; __asm__ __volatile__("mfc0 %0, $9" : "=r"(c)); return c;
#else
	return 0;
#endif
}

/* Medidores por apartado (los usa d_tmnt para desglosar el tiempo) */
#define PROF_SLOTS 12	/* 8: CPU Konami, 9: YM2151, 10: K053260 (todos los juegos que los usan) */
extern uint32_t nProfSlot[PROF_SLOTS];
#define PROF_BEGIN(v) uint32_t v = ProfTicks()
#define PROF_END(slot, v) nProfSlot[slot] += ProfTicks() - (v)
#endif
