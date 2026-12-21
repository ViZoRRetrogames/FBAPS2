// PS2: graficos expandidos "en el sitio" para ahorrar memoria.
//
// Los drivers cargan la ROM grafica (4 bits por pixel, en planos) y la expanden
// a 1 byte por pixel para dibujar rapido; luego conservan las dos copias. Aqui
// la ROM se carga en la mitad alta del propio buffer expandido y se expande
// encima, asi que la copia original desaparece (en Turtles in Time son 5 MB).
//
// Algunos chips permiten que el juego lea la ROM original (lo usa la prueba de
// ROMs del arranque); esos bytes se reconstruyen a partir de los pixeles
// expandidos con una tabla inversa precalculada.

#include "tiles_generic.h"
#include "ps2_gfxinplace.h"

static inline INT32 rdbit(const UINT8 *src, INT32 bitnum)
{
	return src[bitnum / 8] & (0x80 >> (bitnum % 8));
}

UINT8 *PS2GfxRawArea(PS2GfxLayout *l, INT32 num, UINT8 *buf)
{
	INT32 expsize = num * l->xs * l->ys;
	INT32 rawsize = num * (l->mod / 8);
	return buf + expsize - rawsize;
}

void PS2GfxDecodeInPlace(PS2GfxLayout *l, INT32 num, UINT8 *buf)
{
	INT32 tile_raw = l->mod / 8;
	INT32 tile_exp = l->xs * l->ys;
	UINT8 *raw = PS2GfxRawArea(l, num, buf);
	if (num <= 0) return;

	// la ultima pieza se solaparia consigo misma: se copia aparte
	UINT8 *last = (UINT8*)BurnMalloc(tile_raw);
	memcpy(last, raw + (num - 1) * tile_raw, tile_raw);

	// las piezas 0..num-2 se pueden expandir en orden sin pisar ROM pendiente:
	// la salida de la pieza c acaba en exp*(c+1) <= raw*(num+c) mientras c <= num-2
	GfxDecode(num - 1, l->planes, l->xs, l->ys, l->po, l->xo, l->yo, l->mod, raw, buf);
	GfxDecode(1, l->planes, l->xs, l->ys, l->po, l->xo, l->yo, l->mod, last, buf + (num - 1) * tile_exp);

	BurnFree(last);
}

static void build_inverse(PS2GfxLayout *l)
{
	if (l->inv) return;
	l->inv = (INT32*)BurnMalloc(l->mod * sizeof(INT32));
	for (INT32 b = 0; b < l->mod; b++) l->inv[b] = -1;
	for (INT32 p = 0; p < l->planes; p++)
		for (INT32 y = 0; y < l->ys; y++)
			for (INT32 x = 0; x < l->xs; x++) {
				INT32 bit = l->po[p] + l->yo[y] + l->xo[x];
				if (bit >= 0 && bit < l->mod)
					l->inv[bit] = ((y * l->xs + x) << 3) | (l->planes - 1 - p);	// pixel, bit del plano
			}
}

UINT8 PS2GfxReadRaw(PS2GfxLayout *l, UINT8 *exp, INT32 nexp, INT32 addr)
{
	build_inverse(l);
	INT32 tile_raw = l->mod / 8;
	INT32 tile = addr / tile_raw;
	INT32 off  = addr % tile_raw;
	if (tile >= nexp) return 0xff;
	UINT8 *pix = exp + tile * l->xs * l->ys;
	UINT8 v = 0;
	for (INT32 i = 0; i < 8; i++) {
		INT32 e = l->inv[off * 8 + i];
		if (e < 0) continue;
		if (pix[e >> 3] & (1 << (e & 7))) v |= 0x80 >> i;
	}
	return v;
}

void PS2GfxLayoutExit(PS2GfxLayout *l)
{
	if (l->inv) { BurnFree(l->inv); l->inv = NULL; }
}

// comprobacion (banco de pruebas): expande y reconstruye una ROM entera
INT32 PS2GfxSelfTest(PS2GfxLayout *l, UINT8 *rom, INT32 len)
{
	INT32 num = len / (l->mod / 8);
	UINT8 *buf = (UINT8*)BurnMalloc(num * l->xs * l->ys);
	memcpy(PS2GfxRawArea(l, num, buf), rom, len);
	PS2GfxDecodeInPlace(l, num, buf);
	INT32 bad = 0;
	for (INT32 a = 0; a < len; a++) if (PS2GfxReadRaw(l, buf, num, a) != rom[a]) bad++;
	BurnFree(buf);
	return bad;
}
