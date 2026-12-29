// FBA-PS2: dibujo por el GS para la placa DEC0 / DEC1 (se incluye desde d_dec0.cpp).
// Mismas pasadas y mismo orden que el dibujo normal. "Capa 0" son las casillas
// de colores 8 a 15, y de ellas solo los pixeles 8 a 15: para eso hay una copia
// de esas paletas con los colores 0 a 7 marcados transparentes.
#include "ps2_gslist.h"

#define D0GS_HIPAL	64

struct Dec0GsData { UINT32 pal[(64 + 16) * 16]; UINT16 ram[0x800]; INT16 linex[256]; };
static Dec0GsData *d0gs = NULL;
static INT32 d0gs_palok, d0gs_dec1;
static struct { UINT16 *vram; INT32 bank, type, base, opaque, layer, palbase; } d0gs_l;

static void Dec0GsExit() { if (d0gs) { BurnFree(d0gs); d0gs = NULL; PS2GsExit(); nPS2GsPalMask = 0; } }

static void Dec0GsInit(INT32 nchars, INT32 ntiles1, INT32 ntiles2, INT32 nsprites)
{
	if (!nPS2GsWanted || PS2GsInit(12288)) return;
	d0gs = (Dec0GsData*)BurnMalloc(sizeof(Dec0GsData));
	if (d0gs == NULL) { PS2GsExit(); return; }
	memset(d0gs, 0, sizeof(Dec0GsData));
	PS2GsSetBank(0, DrvChars, 8, 8, nchars);
	PS2GsSetBank(1, DrvTiles1, 16, 16, ntiles1);
	PS2GsSetBank(2, DrvTiles2, 16, 16, ntiles2);
	PS2GsSetBank(3, DrvSprites, 16, 16, nsprites);
	PS2GsSetPalette(d0gs->pal, 64 + 16, 0);
	nPS2GsPalMask = PS2GS_PAL_TRANSP;
	d0gs_palok = 0;
}

static void Dec0GsPalette(INT32 dec1)
{
	const UINT16 *p1 = (UINT16*)DrvPaletteRam, *p2 = dec1 ? p1 : (UINT16*)DrvPalette2Ram;
	if (d0gs_palok && !memcmp(d0gs->ram, p1, 0x800) && !memcmp(d0gs->ram + 0x400, p2, 0x800)) return;
	memcpy(d0gs->ram, p1, 0x800); memcpy(d0gs->ram + 0x400, p2, 0x800);
	d0gs_palok = 1;
	for (INT32 i = 0; i < 0x400; i++) {
		UINT32 a = BURN_ENDIAN_SWAP_INT16(p1[i]), c;
		if (dec1) c = ((a & 15) * 0x110000) | (((a >> 4) & 15) * 0x1100) | (((a >> 8) & 15) * 0x11);
		else c = ((a & 0xff) << 16) | (a & 0xff00) | (BURN_ENDIAN_SWAP_INT16(p2[i]) & 0xff);
		d0gs->pal[i] = c;
	}
	for (INT32 l = 0; l < 2; l++) for (INT32 i = 0; i < 128; i++)
		d0gs->pal[(D0GS_HIPAL + l * 8) * 16 + i] = d0gs->pal[512 + l * 256 + 128 + i] | ((i & 8) ? 0 : PS2GS_PAL_TRANSP);
}

static INT32 Dec0GsTile(INT32 mx, INT32 my, PS2GsCell *c)
{
	INT32 t;
	if (d0gs_l.bank == 0) {
		if (d0gs_l.type == 1) t = (mx & 0x1f) + ((my & 0x1f) << 5) + ((my & 0x20) << 5) + ((mx & 0x20) << 6);
		else if (d0gs_l.type == 2) t = (mx & 0x1f) + ((my & 0x7f) << 5);
		else t = (mx & 0x1f) + ((my & 0x1f) << 5) + ((mx & 0x60) << 5);
	} else {
		if (d0gs_l.type == 1) t = (mx & 0x0f) + ((my & 0x0f) << 4) + ((my & 0x10) << 4) + ((mx & 0x10) << 5);
		else if (d0gs_l.type == 2) t = (mx & 0x0f) + ((my & 0x3f) << 4);
		else t = (mx & 0x0f) + ((my & 0x0f) << 4) + ((mx & 0x30) << 4);
	}
	const INT32 attr = BURN_ENDIAN_SWAP_INT16(d0gs_l.vram[t + d0gs_l.base]), col = attr >> 12;
	c->code = attr & 0xfff;
	if (d0gs_l.layer != TILEMAP_BOTH_LAYERS && d0gs_l.layer != (col > 7)) {
		if (!d0gs_l.opaque) return 0;
		c->code = 0;				// el dibujo normal deja aqui el color 0
		return 2;
	}
	c->bank = d0gs_l.bank;
	if (d0gs_l.opaque) c->flags = PS2GS_VAR_OPAQUE;
	else {
		const UINT32 pens = PS2GsPens(c->bank, c->code);
		if (!(pens & (d0gs_l.layer == TILEMAP_LAYER0 ? 0xff00 : 0xfffe))) return 0;
		c->flags = PS2GS_VAR_NORMAL;
	}
	c->pal = (d0gs_l.layer == TILEMAP_LAYER0) ? D0GS_HIPAL + (d0gs_l.bank - 1) * 8 + (col & 7) : d0gs_l.palbase + col;
	return 1;
}

static void Dec0GsLayer(INT32 bank, INT32 opaque, INT32 layer)
{
	static UINT8 **vr[3] = { &DrvCharRam, &DrvVideo1Ram, &DrvVideo2Ram };
	static UINT8 **c0r[3] = { &DrvCharCtrl0Ram, &DrvVideo1Ctrl0Ram, &DrvVideo2Ctrl0Ram }, **c1r[3] = { &DrvCharCtrl1Ram, &DrvVideo1Ctrl1Ram, &DrvVideo2Ctrl1Ram };
	static UINT8 **rs[3] = { &DrvCharRowScrollRam, &DrvVideo1RowScrollRam, &DrvVideo2RowScrollRam }, **cs[3] = { &DrvCharColScrollRam, &DrvVideo1ColScrollRam, &DrvVideo2ColScrollRam };
	const UINT16 *c0 = (UINT16*)*c0r[bank], *c1 = (UINT16*)*c1r[bank], *row = (UINT16*)*rs[bank];
	const INT32 type = BURN_ENDIAN_SWAP_INT16(c0[3]) & 3, ctl = BURN_ENDIAN_SWAP_INT16(c0[0]);

	d0gs_l.vram = (UINT16*)*vr[bank]; d0gs_l.bank = bank; d0gs_l.opaque = opaque; d0gs_l.layer = layer;
	d0gs_l.type = type; d0gs_l.base = (DrvTileRamBank[bank] & 1) ? 0x1000 : 0;
	d0gs_l.palbase = bank ? 16 + bank * 16 : DrvCharPalOffset >> 4;

	PS2GsScroll s;
	s.tile = Dec0GsTile;
	s.size_sh = bank ? 4 : 3;
	s.wmask = (type == 1) ? 511 : (type == 2) ? 255 : 1023;
	s.hmask = (type == 1) ? 511 : (type == 2) ? 1023 : 255;
	s.x = BURN_ENDIAN_SWAP_INT16(c1[0]) & s.wmask;
	s.y = BURN_ENDIAN_SWAP_INT16(c1[1]) + 8;
	s.linex = NULL; s.coly = NULL;
	s.top = 0; s.bottom = nScreenHeight;
	if (ctl & 4) {
		const INT32 sh = BURN_ENDIAN_SWAP_INT16(c1[3]) & 15;
		for (INT32 y = 0; y < nScreenHeight; y++) d0gs->linex[y] = (s.x + BURN_ENDIAN_SWAP_INT16(row[((s.y + y) >> sh) & (0x1ff >> sh)])) & s.wmask;
		s.linex = d0gs->linex;
	}
	if (ctl & 8) {
		const INT32 sh = BURN_ENDIAN_SWAP_INT16(c1[2]) & 15;
		s.coly = (UINT16*)*cs[bank]; s.coly_sh = 3 + sh; s.coly_mask = 0x3f >> sh;
	}
	PS2GsDrawScroll(&s);
}

static INT32 Dec0GsBegin(INT32 dec1)
{
	if (d0gs == NULL || !nPS2GsWanted || DrvFlipScreen) return 0;
	PS2GsBegin();
	Dec0GsPalette(dec1);
	PS2GsFill(0, 0, 0, nPS2GsWidth, nPS2GsHeight);
	return 1;
}
