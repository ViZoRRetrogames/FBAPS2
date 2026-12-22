// FBA-PS2: lista de dibujo para el GS (chip grafico de la PS2).
//
// En vez de pintar cada pixel con el procesador principal, los drivers que lo
// soportan describen la imagen como una lista de cuadrados ("quads"): cada uno
// es una casilla o un trozo de sprite del juego, con su grafico, su paleta,
// su posicion, su tamano en pantalla (zoom) y si va volteado. El frontend
// convierte la lista en primitivas del GS, que es quien pinta.
//
// La misma lista se puede pintar por software con PS2GsRefRender (banco de
// pruebas del PC) para comprobar que da la misma imagen que el dibujo normal.
#ifndef PS2_GSLIST_H
#define PS2_GSLIST_H

#include "burnint.h"

#define PS2GS_FLIPX			0x01
#define PS2GS_FLIPY			0x02
// variante de paleta (bits 2-3)
#define PS2GS_VAR_NORMAL	0x00	// color 0 transparente
#define PS2GS_VAR_OPAQUE	0x04	// todos los colores se pintan
#define PS2GS_VAR_SHADOW	0x08	// solo el ultimo color, que oscurece lo de debajo
#define PS2GS_VAR_NOSHADOW	0x0c	// como normal pero sin el color de sombra
#define PS2GS_VAR_MASK		0x0c
// profundidad (para prioridades sprite/capa): sin nada = se pinta siempre
#define PS2GS_ZWRITE		0x10	// se pinta siempre y apunta su z (capas)
#define PS2GS_ZTEST			0x20	// solo donde su z es mayor que la apuntada (sprites)

// sombra con todos los colores que se pintan (la paleta debe ser negra)
#define PS2GS_SHADOWALL		0x40

#define PS2GS_MAX_BANKS		4
#define PS2GS_BANK_FILL		0xff	// rectangulo de un color (code = indice de color)

typedef struct {
	INT16 x, y;			// esquina en pantalla
	UINT16 w, h;		// tamano en pantalla
	UINT32 code;		// numero de casilla dentro del banco
	UINT16 pal;			// paleta de 16 colores
	UINT8 bank;
	UINT8 flags;
	UINT8 u, v;			// trozo de la casilla que se usa (normalmente 0,0)
	UINT8 su, sv;		// y su tamano (normalmente el de la casilla)
	UINT8 z;			// profundidad (ver PS2GS_ZWRITE/ZTEST)
} PS2GsQuad;

typedef struct {
	UINT8 *gfx;			// graficos expandidos: 1 byte por pixel (0-15)
	INT32 tw, th;		// tamano de casilla (8x8 o 16x16)
	UINT32 count;		// numero de casillas
	void (*fetch)(UINT32 code, UINT8 *dst);	// si no hay gfx: prepara la casilla a 4 bits por pixel
	UINT32 gen;			// cambia cuando los codigos dejan de valer lo mismo
} PS2GsBank;

// el frontend pone esto a 1 si quiere que el driver genere la lista
extern INT32 nPS2GsWanted;
// el driver lo pone a 1 al iniciar si sabe generar lista
extern INT32 nPS2GsSupported;
// el driver lo pone a 1 cuando ha generado la lista de este frame
extern INT32 nPS2GsReady;

extern PS2GsBank PS2GsBanks[PS2GS_MAX_BANKS];
extern PS2GsQuad *PS2GsList;
extern INT32 nPS2GsCount, nPS2GsMax, nPS2GsOverflow;
extern UINT32 *pPS2GsPalette;		// colores de 32 bits
extern INT32 nPS2GsPalBGR;			// 1: 0x00BBGGRR, 0: 0x00RRGGBB
extern INT32 nPS2GsPalettes;		// numero de paletas de 16 colores
extern INT32 nPS2GsShadowAlpha;		// cuanto oscurece la sombra (formula del GS: d - d*a/128)
extern INT32 nPS2GsWidth, nPS2GsHeight;
// profundidad y modo que reciben los cuadrados que se anaden (lo pone el driver
// antes de cada capa o grupo de sprites)
extern INT32 nPS2GsCurZ, nPS2GsCurZFlags;
// para los chips de sprites con mascara de prioridad: z de cada mascara
extern INT32 (*pPS2GsSpriteZ)(INT32 pri);

// conexion automatica de los chips de Konami (ver konamiic.cpp)
extern INT32 nKonamiGsAuto;
INT32 PS2GsInit(INT32 maxquads);	// lo llama el driver (si nPS2GsWanted)
void PS2GsExit();
void PS2GsBegin();					// al empezar a dibujar un frame
void PS2GsSetBank(INT32 n, UINT8 *gfx, INT32 tw, INT32 th, UINT32 count);
void PS2GsSetPalette(UINT32 *pal, INT32 npal16, INT32 bgr);

static inline INT32 PS2GsListing() { return nPS2GsReady; }

static inline void PS2GsAdd(INT32 bank, UINT32 code, INT32 pal, INT32 x, INT32 y, INT32 w, INT32 h, INT32 flags)
{
	if (x >= nPS2GsWidth || y >= nPS2GsHeight || x + w <= 0 || y + h <= 0 || w <= 0 || h <= 0) return;
	if (nPS2GsCount >= nPS2GsMax) { nPS2GsOverflow++; return; }
	PS2GsQuad *q = &PS2GsList[nPS2GsCount++];
	q->x = x; q->y = y; q->w = w; q->h = h;
	q->code = code; q->pal = pal; q->bank = bank; q->flags = flags | nPS2GsCurZFlags;
	q->u = 0; q->v = 0; q->z = nPS2GsCurZ;
	q->su = PS2GsBanks[bank].tw; q->sv = PS2GsBanks[bank].th;
}

// casilla de la que solo se usan unas filas (desplazamiento por lineas)
static inline void PS2GsAddRows(INT32 bank, UINT32 code, INT32 pal, INT32 x, INT32 y, INT32 v, INT32 rows, INT32 flags)
{
	INT32 w = PS2GsBanks[bank].tw;
	if (x >= nPS2GsWidth || y >= nPS2GsHeight || x + w <= 0 || y + rows <= 0) return;
	if (nPS2GsCount >= nPS2GsMax) { nPS2GsOverflow++; return; }
	PS2GsQuad *q = &PS2GsList[nPS2GsCount++];
	q->x = x; q->y = y; q->w = w; q->h = rows;
	q->code = code; q->pal = pal; q->bank = bank; q->flags = flags | nPS2GsCurZFlags;
	q->u = 0; q->v = v; q->su = w; q->sv = rows; q->z = nPS2GsCurZ;
}

// rectangulo de un solo color (color = indice en la paleta de 32 bits)
static inline void PS2GsFill(INT32 color, INT32 x, INT32 y, INT32 w, INT32 h)
{
	if (nPS2GsCount >= nPS2GsMax) { nPS2GsOverflow++; return; }
	PS2GsQuad *q = &PS2GsList[nPS2GsCount++];
	q->x = x; q->y = y; q->w = w; q->h = h;
	q->code = color; q->pal = 0; q->bank = PS2GS_BANK_FILL; q->flags = PS2GS_ZWRITE;
	q->u = q->v = q->su = q->sv = 0; q->z = 0;
}

// color tal cual (no indice de paleta), en el mismo orden que la paleta
#define PS2GS_RAWCOLOR		0x80000000
static inline UINT32 PS2GsFillColor(UINT32 code) { return (code & PS2GS_RAWCOLOR) ? (code & 0xffffff) : pPS2GsPalette[code]; }

// pinta la lista por software, igual que lo hara el GS (banco de pruebas)
void PS2GsRefRender(UINT32 *dst, INT32 pitch);

#endif
