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
									// las dos: compara y apunta (asi no se mezcla dos veces lo transparente)

// sombra con todos los colores que se pintan (la paleta debe ser negra)
#define PS2GS_SHADOWALL		0x40

// u, v, su y sv van en octavos de pixel de la casilla (zoom exacto)
#define PS2GS_FRACUV		0x80

#define PS2GS_MAX_BANKS		6
// lineas de imagen ya pintadas por el procesador en 16 bits (color del GS): code = direccion
// de la primera linea, dentro de una imagen de nPS2GsWidth de ancho alineada a 16 bytes y con
// 16 bytes libres delante. Solo una imagen por fotograma y hasta 320 x 224
#define PS2GS_BANK_BITMAP	0xfe
// casilla de 16x16 y 256 colores hecha con dos de 16 colores (bits bajos y altos del color):
// code = clave que entiende pPS2GsMixFetch; pal = paleta de 256 colores (pal * 256). El color 0
// no se pinta. Solo para imagenes de hasta 320 x 256
#define PS2GS_BANK_MIX8		0xfd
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
	UINT8 a;			// 0: opaco; 1-127: transparente (peso del color sobre 128)
} PS2GsQuad;

typedef struct {
	UINT8 *gfx;			// graficos expandidos: 1 byte por pixel (0-15)
	INT32 tw, th;		// tamano de casilla (8x8 o 16x16)
	UINT32 count;		// numero de casillas
	void (*fetch)(UINT32 code, UINT8 *dst);	// si no hay gfx: prepara la casilla a 4 bits por pixel
	UINT16 *pens;		// ver PS2GsPens
	INT32 packed;		// gfx ya esta a 4 bits por pixel
	UINT32 gen;			// cambia cuando los codigos dejan de valer lo mismo
} PS2GsBank;

extern void (*pPS2GsMixFetch)(UINT32 key, UINT8 *dst);	// 256 bytes, alineado a 16
void PS2GsMixPalette(INT32 pal);	// esa paleta de 256 colores se usa con casillas MIX8 en este fotograma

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
// si no es 0: colores de la paleta con este bit son transparentes en la variante normal
#define PS2GS_PAL_TRANSP	0x01000000
extern UINT32 nPS2GsPalMask;
extern INT32 nPS2GsPalettes;		// numero de paletas de 16 colores
extern INT32 nPS2GsShadowAlpha;		// cuanto oscurece la sombra (formula del GS: d - d*a/128)
extern INT32 nPS2GsWidth, nPS2GsHeight;
// profundidad y modo que reciben los cuadrados que se anaden (lo pone el driver
// antes de cada capa o grupo de sprites)
extern INT32 nPS2GsCurZ, nPS2GsCurZFlags;
extern INT32 nPS2GsCurA;		// transparencia de lo que se anade (0 = opaco)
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
	q->u = 0; q->v = 0; q->z = nPS2GsCurZ; q->a = nPS2GsCurA;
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
	q->u = 0; q->v = v; q->su = w; q->sv = rows; q->z = nPS2GsCurZ; q->a = nPS2GsCurA;
}

// rectangulo de un solo color (color = indice en la paleta de 32 bits)
static inline void PS2GsFill(INT32 color, INT32 x, INT32 y, INT32 w, INT32 h)
{
	if (nPS2GsCount >= nPS2GsMax) { nPS2GsOverflow++; return; }
	PS2GsQuad *q = &PS2GsList[nPS2GsCount++];
	q->x = x; q->y = y; q->w = w; q->h = h;
	q->code = color; q->pal = 0; q->bank = PS2GS_BANK_FILL; q->flags = PS2GS_ZWRITE;
	q->u = q->v = q->su = q->sv = 0; q->z = 0; q->a = 0;
}

// color tal cual (no indice de paleta), en el mismo orden que la paleta
#define PS2GS_RAWCOLOR		0x80000000
static inline UINT32 PS2GsFillColor(UINT32 code) { return (code & PS2GS_RAWCOLOR) ? (code & 0xffffff) : pPS2GsPalette[code]; }

// colores que usa una casilla (bit n = usa el color n); se mira una vez y se guarda
UINT32 PS2GsPens(INT32 bank, UINT32 code);

// Fondo de casillas con desplazamiento, por lineas y/o por columnas si hace falta.
// tile() rellena la casilla de esa columna y fila: devuelve 0 si no se pinta,
// 1 casilla, 2 rectangulo del color "code"
typedef struct { UINT32 code; INT32 pal, flags, bank, a; } PS2GsCell;
typedef struct {
	INT32 (*tile)(INT32 col, INT32 row, PS2GsCell *c);
	INT32 size_sh;				// 3: casillas de 8, 4: de 16
	INT32 wmask, hmask;			// tamano del fondo en pixeles - 1
	const INT16 *linex;			// desplazamiento horizontal de cada linea de pantalla
	INT32 x, y;					// desplazamiento (x solo si linex es NULL)
	const UINT16 *coly;			// NULL, o desplazamiento vertical que se suma en cada columna
	INT32 coly_sh, coly_mask;	// columna = ((x del fondo) >> coly_sh) & coly_mask
	INT32 top, bottom;			// lineas de pantalla que se pintan (bottom sin incluir)
} PS2GsScroll;
void PS2GsDrawScroll(const PS2GsScroll *s);

// ---- Conexion general para drivers que pintan con las funciones de FBA ----
// (BurnTransferClear, Render16x16Tile_Mask..., chip deco16, BurnTransferCopy).
// El driver registra sus bancos con PS2GsSetBank y llama a PS2GsGenBegin al
// empezar a dibujar; BurnTransferCopy termina la lista con la paleta del driver.
extern INT32 nPS2GsGen;					// el driver usa la conexion general
INT32 PS2GsGenInit(INT32 maxquads, INT32 ncolours);
INT32 PS2GsGenBegin();					// 1: este frame lo pinta el GS
void PS2GsGenUnsupported();				// algo que el GS no sabe hacer: este frame y los proximos, con el procesador
INT32 PS2GsGenPalAt(INT32 colour, UINT32 transp);	// 16 colores seguidos desde cualquiera, con esos transparentes
INT32 PS2GsGenPal(INT32 pal, UINT32 transp);	// copia de la paleta con esos colores transparentes
INT32 PS2GsGenBank(const UINT8 *gfx, INT32 size);	// banco de esos graficos, -1 si no esta
void PS2GsGenFinish(const UINT32 *palette);	// paleta del driver (BurnHighCol de 16 bits)
// grupo de sprites en el que manda el primero que se pinta (se invierte al acabar)
void PS2GsRunBegin();
void PS2GsRunEnd();
static inline INT32 PS2GsGenOn() { return nPS2GsGen && nPS2GsReady; }
// banco de casillas de 16x16 ya empaquetadas a 4 bits por pixel (en el orden del GS)
void PS2GsSetPackedBank(INT32 n, UINT8 *gfx, INT32 size, UINT32 count);
// banco de casillas de 32 colores (1 byte por pixel); solo puede haber uno
void PS2GsSetBank5(INT32 n, UINT8 *gfx, UINT32 count);
void PS2GsAdd5(INT32 bank, UINT32 code, INT32 colour, INT32 x, INT32 y, INT32 flags);
// casilla de las funciones Render de FBA
void PS2GsGenTile(INT32 size, UINT32 code, INT32 x, INT32 y, INT32 pal, INT32 depth, INT32 mask, INT32 paloff, const UINT8 *gfx, INT32 flags);

// pinta la lista por software, igual que lo hara el GS (banco de pruebas)
void PS2GsRefRender(UINT32 *dst, INT32 pitch);

#endif
