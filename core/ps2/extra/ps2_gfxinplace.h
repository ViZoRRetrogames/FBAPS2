#ifndef PS2_GFXINPLACE_H
#define PS2_GFXINPLACE_H

// formato de una pieza grafica (como los parametros de GfxDecode)
struct PS2GfxLayout {
	INT32 planes, xs, ys;
	INT32 *po, *xo, *yo;
	INT32 mod;			// bits por pieza en la ROM
	INT32 *inv;			// tabla inversa (se crea al primer uso)
};

// donde hay que cargar la ROM (mitad alta del buffer expandido)
UINT8 *PS2GfxRawArea(PS2GfxLayout *l, INT32 num, UINT8 *buf);
// expande la ROM que esta en PS2GfxRawArea sobre el mismo buffer
void PS2GfxDecodeInPlace(PS2GfxLayout *l, INT32 num, UINT8 *buf);
// reconstruye un byte de la ROM original a partir de los pixeles expandidos
UINT8 PS2GfxReadRaw(PS2GfxLayout *l, UINT8 *exp, INT32 nexp, INT32 addr);
void PS2GfxLayoutExit(PS2GfxLayout *l);
INT32 PS2GfxSelfTest(PS2GfxLayout *l, UINT8 *rom, INT32 len);

#endif
