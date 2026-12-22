/* FBA-PS2: el GS dibuja los juegos que lo soportan (ver gsrender.cpp) */
#ifndef GSRENDER_H
#define GSRENDER_H
#include <gsKit.h>
u32 gsr_vram_setup(GSGLOBAL *g);   /* reserva VRAM tras gsKit_init_screen */
int gsr_render(void);              /* pinta la lista del driver; 1 si lo ha hecho */
void gsr_target(GSTEXTURE *t);     /* la imagen resultante, para mostrarla */
void gsr_game_end(void);
u32 gsr_vram_base(void);          /* zona de video del GS, libre si dibuja el procesador */
extern int gsr_stat_quads, gsr_stat_uploads, gsr_stat_states, gsr_stat_flushes;
#endif
