/* PS2: espera activa generica para las CPU de la familia 6809 (6809, HD6309, Konami).
   En cada salto hacia atras se guarda el estado (PC y registros). Si se vuelve al mismo
   sitio con los mismos registros, la memoria que se ha escrito por el camino vuelve a
   tener el mismo valor que antes (p. ej. la pila de una llamada a subrutina) y no se ha
   tocado ningun registro de hardware, la CPU esta en un bucle que no cambia nada mientras
   ella se ejecuta: se gastan los ciclos que quedan (hasta la siguiente interrupcion o
   hasta que otra CPU escriba algo, cosa que solo pasa entre trozos de ejecucion). */
#ifndef PS2_IDLE_H
#define PS2_IDLE_H
#include <string.h>

extern unsigned int ps2cpu_wcount;
extern "C" int ps2_hwread_stable;		/* lo pone a 1 una lectura de hardware estable (ym2151.c) */      /* escrituras en hardware */
extern int ps2cpu_idle_on;
extern unsigned int ps2cpu_idle_cycles;

/* registro de las posiciones de RAM cambiadas desde la ultima comprobacion */
#define PS2IDLE_LOG 16
extern unsigned char *ps2idle_logp[PS2IDLE_LOG];
extern unsigned char ps2idle_logv[PS2IDLE_LOG];
extern int ps2idle_logn;		/* > PS2IDLE_LOG: demasiados cambios */

static inline void PS2IdleLog(unsigned char *p)
{
	int n = ps2idle_logn;
	if (n > PS2IDLE_LOG) return;
	for (int i = 0; i < n; i++) if (ps2idle_logp[i] == p) return;
	if (n == PS2IDLE_LOG) { ps2idle_logn = PS2IDLE_LOG + 1; return; }
	ps2idle_logp[n] = p; ps2idle_logv[n] = *p; ps2idle_logn = n + 1;
}

/* escritura en RAM: solo se apunta si cambia el valor */
#define PS2_IDLE_RAMWRITE(p, v) do { unsigned char *p_ = (p); unsigned char v_ = (v); if (*p_ != v_) { PS2IdleLog(p_); *p_ = v_; } } while (0)

typedef struct { unsigned int pc, wc, cyc; int valid, misses, backoff, skip; unsigned char st[48]; } PS2IdleState;

/* Se vigila un solo punto (el bucle exterior): los saltos hacia atras de los bucles
   internos (subrutinas llamadas desde el bucle) no lo sustituyen salvo que se den mas
   de 64 seguidos sin volver a el.
   'now' es un contador de ciclos que crece dentro del trozo de ejecucion. Devuelve la
   duracion en ciclos de una vuelta del bucle si la vuelta no ha cambiado nada (0 si no).
   La CPU salta solo vueltas enteras, asi que el resultado es identico a ejecutarlas. */
static inline unsigned int PS2IdleTest(PS2IdleState *s, unsigned int pc, const void *st, int len, unsigned int now)
{
	if (s->valid && s->pc == pc) {
		int same = s->wc == ps2cpu_wcount && ps2idle_logn <= PS2IDLE_LOG && !memcmp(s->st, st, len);
		if (same) for (int i = 0; i < ps2idle_logn; i++) if (*ps2idle_logp[i] != ps2idle_logv[i]) { same = 0; break; }
		unsigned int period = now - s->cyc;
		if (!same) {
			s->wc = ps2cpu_wcount; memcpy(s->st, st, len);
			/* bucle que si cambia cosas (un contador): se comprueba cada vez menos a
			   menudo para no gastar; las vueltas saltadas no tocan la referencia, asi
			   que la comprobacion siguiente sigue siendo exacta */
			s->backoff = s->backoff ? (s->backoff >= 32 ? 64 : s->backoff * 2) : 1;
			s->skip = s->backoff;
		} else s->backoff = 0;
		s->cyc = now; ps2idle_logn = 0; s->misses = 0;
		return same ? period : 0;
	}
	if (!s->valid || ++s->misses > 64) {
		s->valid = 1; s->misses = 0; s->backoff = 0; s->skip = 0; s->pc = pc; s->wc = ps2cpu_wcount; s->cyc = now; memcpy(s->st, st, len);
		ps2idle_logn = 0;
	}
	return 0;
}

/* Salida rapida para los saltos hacia atras que no son el punto vigilado (bucles
   internos): no hace falta copiar los registros para descartarlos. Devuelve 1 si
   ya se puede descartar; si no, hay que llamar a PS2IdleTest. */
static inline int PS2IdleQuickMiss(PS2IdleState *s, unsigned int pc)
{
	if (!s->valid) return 0;
	if (s->pc != pc) { if (s->misses < 64) { s->misses++; return 1; } return 0; }
	if (s->skip) { s->skip--; s->misses = 0; return 1; }
	return 0;
}

/* vueltas enteras que caben antes de que se acaben los ciclos (deja al menos 1 ciclo) */
static inline int PS2IdleSkip(int icount, unsigned int period)
{
	if (period == 0 || icount <= 1) return 0;
	return (int)(((unsigned int)(icount - 1) / period) * period);
}

extern void *ps2idle_owner;
static inline void PS2IdleEnter(PS2IdleState *s)
{
	/* Cada trozo empieza de cero: la vuelta comprobada tiene que estar entera dentro
	   del trozo, porque entre trozos otra CPU puede haber cambiado la memoria. */
	ps2idle_owner = (void*)s; ps2idle_logn = PS2IDLE_LOG + 1; s->valid = 0;
}
#endif
