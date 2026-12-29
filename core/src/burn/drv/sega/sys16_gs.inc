// FBA-PS2: dibujo por el GS para System 16A, 16B, 18 y las placas con carretera (Out Run,
// Super Hang-On, X-Board). Se incluye desde sys16_gfx.cpp.
//
// Los fondos y el texto son casillas de 8x8 con 8 colores. Los sprites de estas
// placas no son casillas: cada linea es una tira de pixeles de la ROM que acaba
// en un 0xf. Se parten en trozos de 16x16 que se preparan solo cuando el GS no
// los tiene ya en su cache, y se reconocen por su direccion en la ROM.
//
// El orden es el del dibujo normal (de atras a delante), sin usar profundidad.
// Las pasadas que solo sirven para volver a tapar un sprite con el fondo se
// limitan a las casillas donde hay un sprite.
#include "ps2_gslist.h"

#define S16GS_STRIPS	4096
#define S16GS_CELLS		16384
#define S16GS_HASH		8192

struct Sys16GsStrip { UINT32 addr; INT16 pitch; UINT8 mode, ncols; UINT16 first; };	// mode: bit0 volteado, bit1 16A, bit2 palabras de 32 bits
struct Sys16GsData {
	Sys16GsStrip strip[S16GS_STRIPS];
	UINT16 hash[S16GS_HASH];
	UINT16 cellstrip[S16GS_CELLS];
	UINT8 cellcol[S16GS_CELLS];
	UINT8 cellpen10[S16GS_CELLS];	// el trozo tiene algun pixel del color 10 (sombra en Out Run y X-Board)
	UINT32 pal[512 * 16];
	UINT8 palcopy[0x4000];
	UINT8 *tileflags;				// 1: toda transparente, 2: sin pixeles transparentes
	UINT8 grid[32][44];				// que prioridades de sprite hay en cada casilla de pantalla
};
static Sys16GsData *s16gs = NULL;
static INT32 s16gs_nstrips, s16gs_ncells, s16gs_palok, s16gs_nsprpal, s16gs_npal;
static INT16 s16gs_shpal[256];		// copia de cada paleta de sprites sin el color 10

// 4 palabras de la fila de un trozo, ya en el orden del GS (pixel izquierdo en los 4 bits bajos)
static inline UINT16 Sys16GsNib(UINT16 w) { w = (w << 8) | (w >> 8); return ((w << 4) & 0xf0f0) | ((w >> 4) & 0x0f0f); }

static void Sys16GsFetch(UINT32 code, UINT8 *dst)
{
	Sys16GsStrip *s = &s16gs->strip[s16gs->cellstrip[code]];
	const UINT16 *base = (const UINT16*)System16Sprites + (s->addr & ~((s->mode & 2) ? 0x7fff : 0xffff));
	const UINT32 mask = (s->mode & 2) ? 0x7fff : 0xffff;
	if (s->mode & 4) {			// 8 pixeles por palabra; se acaba cuando el penultimo es 15
		const UINT32 *b32 = (const UINT32*)System16Sprites + (s->addr & ~0xffff);
		const INT32 c0 = s16gs->cellcol[code] * 2;
		UINT32 *o = (UINT32*)dst, ad = s->addr & 0xffff;
		for (INT32 l = 0; l < 16; l++, ad += s->pitch, o += 2) {
			INT32 end = 0;
			for (INT32 i = 0; i < c0 + 2; i++) {
				UINT32 w = BURN_ENDIAN_SWAP_INT32(b32[((s->mode & 1) ? ad - i : ad + i) & 0xffff]);
				if (i >= c0) {
					UINT32 v = w;
					if (!(s->mode & 1)) { v = (w << 24) | ((w & 0xff00) << 8) | ((w >> 8) & 0xff00) | (w >> 24); v = ((v << 4) & 0xf0f0f0f0) | ((v >> 4) & 0x0f0f0f0f); }
					o[i - c0] = end ? 0 : v;
				}
				if (!end && ((s->mode & 1) ? (w & 0x0f000000) == 0x0f000000 : (w & 0xf0) == 0xf0)) end = 1;
			}
		}
		return;
	}
	const INT32 w0 = s16gs->cellcol[code] * 4;
	UINT16 *d = (UINT16*)dst;
	UINT32 a = s->addr & mask;
	for (INT32 l = 0; l < 16; l++, a += s->pitch, d += 4) {
		INT32 i = 0, end = 0;
		if (s->mode & 1) {
			for (; i < w0; i++) if ((BURN_ENDIAN_SWAP_INT16(base[(a - i) & mask]) >> 12) == 15) { end = 1; break; }
			for (i = 0; i < 4; i++) {
				if (end) { d[i] = 0; continue; }
				UINT16 w = BURN_ENDIAN_SWAP_INT16(base[(a - w0 - i) & mask]);
				d[i] = w;
				if ((w >> 12) == 15) end = 1;
			}
		} else {
			for (; i < w0; i++) if ((BURN_ENDIAN_SWAP_INT16(base[(a + i) & mask]) & 15) == 15) { end = 1; break; }
			for (i = 0; i < 4; i++) {
				if (end) { d[i] = 0; continue; }
				UINT16 w = BURN_ENDIAN_SWAP_INT16(base[(a + w0 + i) & mask]);
				d[i] = Sys16GsNib(w);
				if ((w & 15) == 15) end = 1;
			}
		}
	}
}

static void Sys16GsResetStrips()
{
	memset(s16gs->hash, 0xff, sizeof(s16gs->hash));
	s16gs_nstrips = s16gs_ncells = 0;
	PS2GsBanks[1].gen++;
}

static Sys16GsStrip *Sys16GsGetStrip(UINT32 addr, INT32 pitch, INT32 mode)
{
	UINT32 h = (addr * 2654435761u) ^ (pitch * 40503u) ^ (mode << 9);
	h = (h ^ (h >> 15)) & (S16GS_HASH - 1);
	while (s16gs->hash[h] != 0xffff) {
		Sys16GsStrip *s = &s16gs->strip[s16gs->hash[h]];
		if (s->addr == addr && s->pitch == pitch && s->mode == mode) return s;
		h = (h + 1) & (S16GS_HASH - 1);
	}
	if (s16gs_nstrips >= S16GS_STRIPS || s16gs_ncells + 32 > S16GS_CELLS) return NULL;
	if (mode & 4) {
		const UINT32 *b32 = (const UINT32*)System16Sprites + (addr & ~0xffff);
		UINT32 ad = addr & 0xffff, sh = 0;
		INT32 mw = 0;
		for (INT32 l = 0; l < 16; l++, ad += pitch) {
			INT32 n = 0;
			while (n < 64) {
				UINT32 w = BURN_ENDIAN_SWAP_INT32(b32[((mode & 1) ? ad - n : ad + n) & 0xffff]);
				UINT32 z = w ^ 0xaaaaaaaa;		// algun grupo de 4 bits a cero = color 10
				if ((z - 0x11111111) & ~z & 0x88888888) sh |= 1u << (n >> 1);
				n++;
				if ((mode & 1) ? (w & 0x0f000000) == 0x0f000000 : (w & 0xf0) == 0xf0) break;
			}
			if (n > mw) mw = n;
		}
		Sys16GsStrip *t = &s16gs->strip[s16gs_nstrips];
		t->addr = addr; t->pitch = pitch; t->mode = mode; t->ncols = (mw + 1) >> 1; t->first = s16gs_ncells;
		for (INT32 c = 0; c < t->ncols; c++) { s16gs->cellstrip[s16gs_ncells] = s16gs_nstrips; s16gs->cellpen10[s16gs_ncells] = (sh >> c) & 1; s16gs->cellcol[s16gs_ncells++] = c; }
		s16gs->hash[h] = s16gs_nstrips++;
		return t;
	}
	// ancho: la linea mas larga de las 16
	const UINT32 mask = (mode & 2) ? 0x7fff : 0xffff;
	const UINT16 *base = (const UINT16*)System16Sprites + (addr & ~mask);
	UINT32 a = addr & mask;
	INT32 maxw = 0;
	for (INT32 l = 0; l < 16; l++, a += pitch) {
		INT32 n = 0;
		if (mode & 1) { while (n < 128 && (BURN_ENDIAN_SWAP_INT16(base[(a - n) & mask]) >> 12) != 15) n++; }
		else { while (n < 128 && (BURN_ENDIAN_SWAP_INT16(base[(a + n) & mask]) & 15) != 15) n++; }
		n++;
		if (n > maxw) maxw = n;
	}
	if (maxw > 128) maxw = 128;
	Sys16GsStrip *s = &s16gs->strip[s16gs_nstrips];
	s->addr = addr; s->pitch = pitch; s->mode = mode; s->ncols = (maxw + 3) >> 2; s->first = s16gs_ncells;
	for (INT32 c = 0; c < s->ncols; c++) { s16gs->cellstrip[s16gs_ncells] = s16gs_nstrips; s16gs->cellcol[s16gs_ncells++] = c; }
	s16gs->hash[h] = s16gs_nstrips++;
	return s;
}

static void RoadGsInit();
static void RoadGsExit();

void Sys16GsInit()
{
	INT32 hw = BurnDrvGetHardwareCode() & HARDWARE_PUBLIC_MASK;
	if (!nPS2GsWanted || Lockonph || bSystem16BootlegRender || nScreenWidth != 320 || nScreenHeight != 224) return;
	const INT32 road = (hw == HARDWARE_SEGA_OUTRUN || hw == HARDWARE_SEGA_SYSTEMX);
	if (hw != HARDWARE_SEGA_SYSTEM16A && hw != HARDWARE_SEGA_SYSTEM16B && hw != HARDWARE_SEGA_SYSTEM18 && !road) return;
	if (System16NumTiles == 0) return;
	s16gs = (Sys16GsData*)BurnMalloc(sizeof(Sys16GsData) + System16NumTiles);
	if (s16gs == NULL) return;
	s16gs->tileflags = (UINT8*)(s16gs + 1);
	if (PS2GsInit(12288)) { BurnFree(s16gs); s16gs = NULL; return; }
	for (UINT32 t = 0; t < System16NumTiles; t++) {
		INT32 z = 0;
		for (INT32 i = 0; i < 64; i++) z += System16Tiles[t * 64 + i] == 0;
		s16gs->tileflags[t] = (z == 64) ? 1 : (z == 0) ? 2 : 0;
	}
	nPS2GsShadowAlpha = System16PaletteNormal[31] ? 128 - (128 * System16PaletteShadow[31] + System16PaletteNormal[31] / 2) / System16PaletteNormal[31] : 50;
	PS2GsSetBank(0, System16Tiles, 8, 8, System16NumTiles);
	PS2GsSetBank(1, NULL, 16, 16, S16GS_CELLS);
	PS2GsBanks[1].fetch = Sys16GsFetch;
	Sys16GsResetStrips();
	s16gs_palok = 0;
	s16gs_nsprpal = 64;
	if (road) RoadGsInit();
}

void Sys16GsExit()
{
	if (s16gs == NULL) return;
	RoadGsExit();
	BurnFree(s16gs);
	s16gs = NULL;
	PS2GsExit();
}

static void Sys16GsPalette()
{
	const INT32 n = System16PaletteEntries;
	UINT16 *ram = (UINT16*)System16PaletteRam, *old = (UINT16*)s16gs->palcopy;
	UINT32 *pal = s16gs->pal;
	if (!s16gs_palok) memset(pal, 0, sizeof(s16gs->pal));
	// 128 paletas de 8 colores (fondos) y las de 16 de los sprites; detras, una negra (sombras)
	const INT32 sproff = (s16gs_nsprpal == 256) ? 0 : (s16gs_nsprpal == 128) ? 0x800 : System16SpritePalOffset;
	for (INT32 g = 0; g < 128 + s16gs_nsprpal * 2; g++) {
		INT32 src = ((g < 128) ? ((g * 8) | System16TilemapColorOffset) : (sproff | ((g - 128) * 8))) & (n - 1);
		if (s16gs_palok && !memcmp(old + g * 8, ram + src, 16)) continue;
		memcpy(old + g * 8, ram + src, 16);
		UINT32 *d = (g < 128) ? pal + g * 16 : pal + 128 * 16 + (g - 128) * 8;
		for (INT32 i = 0; i < 8; i++) {
			INT32 c = BURN_ENDIAN_SWAP_INT16(ram[src + i]);
			d[i] = (System16PaletteNormal[((c >> 12) & 1) | ((c << 1) & 0x1e)] << 16) |
			       (System16PaletteNormal[((c >> 13) & 1) | ((c >> 3) & 0x1e)] << 8) |
			        System16PaletteNormal[((c >> 14) & 1) | ((c >> 7) & 0x1e)];
		}
	}
	if (!s16gs_palok && s16gs_nsprpal > 64) {	// la negra solo con el color 10, para las sombras de esas placas
		UINT32 *d = pal + (128 + s16gs_nsprpal) * 16;
		for (INT32 i = 0; i < 16; i++) d[i] = (i == 10) ? 0 : PS2GS_PAL_TRANSP;
	}
	s16gs_palok = 1;
	s16gs_npal = 129 + s16gs_nsprpal;
	memset(s16gs_shpal, 0xff, sizeof(s16gs_shpal));
	PS2GsSetPalette(pal, s16gs_npal, 0);
}

// type: 0 = 16A, 1 = 16B/18, 2 = 16B antiguo ("Alt")
static INT32 s16gs_type;

static inline void Sys16GsPart(INT32 bank, UINT32 code, INT32 pal, INT32 x, INT32 y, INT32 w, INT32 h, INT32 u, INT32 v, INT32 su, INT32 sv, INT32 flags)
{
	if (nPS2GsCount >= nPS2GsMax) { nPS2GsOverflow++; return; }
	PS2GsQuad *q = &PS2GsList[nPS2GsCount++];
	q->x = x; q->y = y; q->w = w; q->h = h; q->code = code; q->pal = pal; q->bank = bank; q->flags = flags;
	q->u = u; q->v = v; q->su = su; q->sv = sv; q->z = 0;
}

// un rectangulo de pantalla sacado del mapa de casillas a partir de (sx, sy)
static void Sys16GsRegion(UINT32 eff, INT32 pri, INT32 opaque, INT32 gridmask, INT32 x0, INT32 y0, INT32 w, INT32 h, INT32 sx, INT32 sy)
{
	const UINT16 *VideoRam = (const UINT16*)System16TileRam;
	const UINT32 codemask = System16NumTiles - 1;
	const INT32 type = s16gs_type, prishift = type ? 15 : 12, colshift = (type == 1) ? 6 : 5;
	const INT32 bs = System16TileBankSize;
	while (h > 0) {
		INT32 v = sy & 7, ty = (sy >> 3) & 63, hh = 8 - v; if (hh > h) hh = h;
		INT32 x = x0, left = w, s = sx;
		const UINT8 *g0 = s16gs->grid[y0 >> 3], *g1 = s16gs->grid[(y0 + hh - 1) >> 3];
		while (left > 0) {
			INT32 u = s & 7, tx = (s >> 3) & 127, ww = 8 - u; if (ww > left) ww = left;
			INT32 cx = x;
			x += ww; s += ww; left -= ww;
			if (gridmask) {
				INT32 a = cx >> 3, b = (cx + ww - 1) >> 3;
				if (!((g0[a] | g0[b] | g1[a] | g1[b]) & gridmask)) continue;
			}
			INT32 pg = (eff >> ((((ty >> 5) << 1) | (tx >> 6)) * 4)) & 0x0f;
			INT32 Attr = BURN_ENDIAN_SWAP_INT16(VideoRam[pg * 2048 + (ty & 31) * 64 + (tx & 63)]);
			if (!opaque && ((Attr >> prishift) & 1) != pri) continue;
			INT32 Code;
			if (type) { Code = Attr & 0x1fff; Code = System16TileBanks[Code / bs] * bs + Code % bs; }
			else Code = ((Attr >> 1) & 0x1000) | (Attr & 0xfff);
			Code &= codemask;
			INT32 f = s16gs->tileflags[Code];
			if (!opaque && (f & 1)) continue;
			Sys16GsPart(0, Code, (Attr >> colshift) & 0x7f, cx, y0, ww, hh, u, v, ww, hh, (opaque || (f & 2)) ? PS2GS_VAR_OPAQUE : PS2GS_VAR_NORMAL);
		}
		y0 += hh; sy += hh; h -= hh;
	}
}

static void Sys16GsTileLayer(INT32 Page, INT32 pri, INT32 Transparent, INT32 gridmask)
{
	const UINT16 *TextRam = (const UINT16*)System16TextRam;
	#define TR(o) BURN_ENDIAN_SWAP_INT16(TextRam[(o)])
	INT32 y = 0, opaque = !Transparent;

	if (s16gs_type == 0) {
		UINT32 eff = System16Page[Page];
		eff = ((eff >> 4) & 0x0707) | ((eff << 4) & 0x7070);
		while (y < 224) {
			INT32 h = 224;
			INT32 xs = System16ScrollX[Page];
			if (System16RowScroll) {
				xs = TR(0xf80/2 + (y >> 3) * 2 + Page) & 0x1ff;
				h = 8;
				while (y + h < 224 && (INT32)(TR(0xf80/2 + ((y + h) >> 3) * 2 + Page) & 0x1ff) == xs) h += 8;
			}
			if (System16ColScroll) {
				INT32 x = 0;
				while (x < 320) {
					INT32 ys = TR(0xf30/2 + (x >> 4) * 2 + Page) & 0xff, w = 16;
					while (x + w < 320 && (INT32)(TR(0xf30/2 + ((x + w) >> 4) * 2 + Page) & 0xff) == ys) w += 16;
					Sys16GsRegion(eff, pri, opaque, gridmask, x, y, w, h, x - xs + 200, y + ys);
					x += w;
				}
			} else Sys16GsRegion(eff, pri, opaque, gridmask, 0, y, 320, h, 200 - xs, y + System16ScrollY[Page]);
			y += h;
		}
		return;
	}

	const INT32 xScroll = System16ScrollX[Page], yScroll = System16ScrollY[Page];
	const INT32 rowbase = 0xf80/2 + 0x40/2 * Page, colbase = 0xf16/2 + 0x40/2 * Page;
	while (y < 224) {
		INT32 rs = TR(rowbase + (y >> 3)), h = 8;
		INT32 alt = rs & 0x8000;
		INT32 xs = alt ? System16ScrollX[Page + 2] : (xScroll & 0x8000) ? rs : xScroll;
		while (y + h < 224) {	// filas seguidas con el mismo desplazamiento
			INT32 rs2 = TR(rowbase + ((y + h) >> 3));
			if ((rs2 & 0x8000) != alt || (!alt && (xScroll & 0x8000) && rs2 != rs)) break;
			h += 8;
		}
		UINT32 eff = System16Page[alt ? Page + 2 : Page];
		if (alt) Sys16GsRegion(eff, pri, opaque, gridmask, 0, y, 320, h, 192 - xs, y + System16ScrollY[Page + 2]);
		else if (yScroll & 0x8000) {
			INT32 x = 0;
			while (x < 320) {
				INT32 k = (x + 9) >> 4, ys = TR(colbase + k), e = k * 16 + 7;
				while (e < 320 && (INT32)TR(colbase + ((e + 9) >> 4)) == ys) e += 16;
				if (e > 320) e = 320;
				Sys16GsRegion(eff, pri, opaque, gridmask, x, y, e - x, h, x - xs + 192, y + ys);
				x = e;
			}
		} else Sys16GsRegion(eff, pri, opaque, gridmask, 0, y, 320, h, 192 - xs, y + yScroll);
		y += h;
	}
	#undef TR
}

static void Sys16GsText(INT32 PriorityDraw)
{
	const UINT16 *t = (const UINT16*)System16TextRam;
	for (INT32 my = 0; my < 28; my++) {
		for (INT32 mx = 24; mx < 64; mx++) {
			INT32 Code = BURN_ENDIAN_SWAP_INT16(t[my * 64 + mx]), Colour;
			if (((Code >> (s16gs_type ? 15 : 11)) & 1) != PriorityDraw) continue;
			if (s16gs_type == 1) { Colour = (Code >> 9) & 7; Code = (Code & 0x1ff) + System16TileBanks[0] * System16TileBankSize; }
			else { Colour = (Code >> 8) & 7; Code &= 0xff; if (s16gs_type) Code += System16TileBanks[0] * System16TileBankSize; }
			Code &= System16NumTiles - 1;
			INT32 f = s16gs->tileflags[Code];
			if (f & 1) continue;
			Sys16GsPart(0, Code, Colour, mx * 8 - 192, my * 8, 8, 8, 0, 0, 8, 8, (f & 2) ? PS2GS_VAR_OPAQUE : PS2GS_VAR_NORMAL);
		}
	}
}

static void Sys16GsSprites(INT32 Priority)
{
	const INT32 A = (s16gs_type == 0);
	const INT32 numbanks = (UINT8)(System16SpriteRomSize / (A ? 0x10000 : 0x20000));
	const UINT16 *data = (const UINT16*)System16SpriteRam, *end = data + System16SpriteRamSize / 2;
	#define SD(i) BURN_ENDIAN_SWAP_INT16(data[i])
	for (; data < end; data += 8) {
		INT32 top, bottom, xpos, pitch, bank, color, vzoom = 0, hzoom = 0, flip = 0;
		if (A) {
			if ((SD(0) >> 8) > 0xf0) break;
			if ((1 << (SD(4) & 3)) != Priority) continue;
			bottom = (SD(0) >> 8) + 1; top = (SD(0) & 0xff) + 1;
			xpos = (SD(1) & 0x1ff) - 0xbd; pitch = (INT16)SD(2);
			color = (SD(4) >> 8) & 0x3f; bank = System16SpriteBanks[(SD(4) >> 4) & 7];
		} else {
			if (SD(2) & 0x8000) break;
			if (Priority && (1 << ((SD(4) >> 6) & 3)) != Priority) continue;
			if (SD(2) & 0x4000) continue;
			bottom = SD(0) >> 8; top = SD(0) & 0xff;
			xpos = (SD(1) & 0x1ff) - 0xb8; pitch = (INT8)(SD(2) & 0xff); flip = (SD(2) >> 8) & 1;
			color = SD(4) & 0x3f; bank = System16SpriteBanks[(SD(4) >> 8) & 0xf];
			vzoom = (SD(5) >> 5) & 0x1f; hzoom = SD(5) & 0x1f;
		}
		if (top >= bottom || bank == 255) continue;
		if (numbanks) bank %= numbanks;
		xpos += System16SpriteXOffset;
		if (xpos >= 320) continue;
		const UINT32 addr = SD(3), bankbase = bank * (A ? 0x8000 : 0x10000);
		const INT32 N = bottom - top;
		const INT32 shadow = (color == 0x3f);
		const INT32 pal = shadow ? 128 + s16gs_nsprpal : 128 + color, flags = PS2GS_VAR_NOSHADOW | (shadow ? PS2GS_SHADOWALL : 0);

		INT32 n = 1;
		while (n <= N) {
			// lineas de pantalla que caen en la misma tira de 16 filas de la ROM
			INT32 row = n + ((n * vzoom) >> 5), r = (row - 1) >> 4, n2 = n + 1, last = row;
			if (vzoom == 0) { n2 = r * 16 + 17; last = n2 - 1; }
			else while (n2 <= N) { INT32 k = n2 + ((n2 * vzoom) >> 5); if (k >= r * 16 + 17) break; last = k; n2++; }
			if (n2 > N + 1) { n2 = N + 1; if (vzoom == 0) last = N; }
			INT32 y = top + n - 1, h = n2 - n, v = row - (r * 16 + 1), sv = last - row + 1;
			n = n2;
			if (y >= 224) break;
			if (y + h <= 0) continue;

			UINT32 a = (addr + (r * 16 + 1) * pitch) & 0xffff;
			INT32 mode = flip;
			if (A) { mode = 2 | ((a >> 15) & 1); a &= 0x7fff; }
			Sys16GsStrip *s = Sys16GsGetStrip(bankbase + a, pitch, mode);
			if (s == NULL) { nPS2GsOverflow++; continue; }
			INT32 xr = xpos;
			for (INT32 c = 0; c < s->ncols; c++) {
				INT32 x = xpos + c * 16, w = 16;
				if (hzoom) {
					INT32 z = (4 * hzoom) & 63;
					x -= (z + c * 16 * hzoom) >> 6;
					w = xpos + (c + 1) * 16 - ((z + (c + 1) * 16 * hzoom) >> 6) - x;
				}
				if (x >= 320) break;
				xr = x + w;
				if (x + w <= 0) continue;
				Sys16GsPart(1, s->first + c, pal, x, y, w, h, 0, v, 16, sv, flags);
			}
			if (Priority && Priority < 4 && xr > 0) {
				INT32 gx0 = (xpos < 0 ? 0 : xpos) >> 3, gx1 = (xr > 320 ? 319 : xr - 1) >> 3;
				INT32 gy0 = (y < 0 ? 0 : y) >> 3, gy1 = (y + h > 224 ? 223 : y + h - 1) >> 3;
				for (INT32 gy = gy0; gy <= gy1; gy++) for (INT32 gx = gx0; gx <= gx1; gx++) s16gs->grid[gy][gx] |= Priority;
			}
		}
	}
	#undef SD
}

// devuelve 1 si la imagen la va a pintar el GS
static INT32 Sys16GsRender(INT32 type)
{
	if (s16gs == NULL || !nPS2GsWanted || System16ScreenFlip || nBurnGunNumPlayers || System18VdpEnable) return 0;
	if (s16gs_nstrips > S16GS_STRIPS * 3 / 4 || s16gs_ncells > S16GS_CELLS * 3 / 4) Sys16GsResetStrips();
	s16gs_type = type;
	PS2GsBegin();
	Sys16GsPalette();
	memset(s16gs->grid, 0, sizeof(s16gs->grid));

	Sys16GsTileLayer(1, 0, 0, 0);
	INT32 n0 = nPS2GsCount;
	Sys16GsSprites(1);
	INT32 n1 = nPS2GsCount;
	if (n1 != n0) Sys16GsTileLayer(1, 0, 1, 1);
	INT32 n2 = nPS2GsCount;
	Sys16GsSprites(2);
	if (n1 != n0 || nPS2GsCount != n2) Sys16GsTileLayer(1, 1, 1, 3);
	Sys16GsTileLayer(0, 0, 1, 0);
	Sys16GsSprites(4);
	Sys16GsTileLayer(0, 1, 1, 0);
	Sys16GsText(0);
	Sys16GsSprites(8);
	Sys16GsText(1);
	return 1;
}

// ---------------------------------------------------------------- placas con carretera
//
// La carretera son dos dibujos de 512 pixeles por linea con muy pocos cambios de color, asi que
// se guardan como tramos y el procesador solo rellena tramos en una imagen de 16 bits, que se
// sube de una vez. Cada linea de carretera tapa todo lo de detras o no se pinta.
#define ROAD_POOL	131072		// tope; se reserva solo lo que haga falta
struct RoadGsData {
	UINT16 img[8 + 320 * 224 + 32] __attribute__((aligned(16)));
	UINT32 first[514];				// primer tramo de cada linea de la ROM
	UINT16 run[1];					// fin del tramo << 3 | valor
};
static RoadGsData *roadgs = NULL;

static void RoadGsInit()
{
	roadgs = NULL;
	if (System16Roads == NULL) return;
	INT32 n = 0;
	for (INT32 i = 0; i < 513 * 512; i++) n += (i & 511) == 0 || System16Roads[i] != System16Roads[i - 1];
	if (n > ROAD_POOL) return;		// una ROM rara: por el camino normal
	roadgs = (RoadGsData*)BurnMalloc(sizeof(RoadGsData) + n * 2);
	if (roadgs == NULL) return;
	n = 0;
	for (INT32 y = 0; y < 513; y++) {
		const UINT8 *src = System16Roads + y * 512;
		roadgs->first[y] = n;
		for (INT32 x = 0; x < 512; ) {
			INT32 e = x + 1;
			while (e < 512 && src[e] == src[x]) e++;
			roadgs->run[n++] = (e << 3) | (src[x] & 7);
			x = e;
		}
	}
	roadgs->first[513] = n;
}

static void RoadGsExit()
{
	if (roadgs) BurnFree(roadgs);
	roadgs = NULL;
}

static inline UINT16 RoadGsColour(INT32 i)
{
	INT32 c = BURN_ENDIAN_SWAP_INT16(((UINT16*)System16PaletteRam)[i & (System16PaletteEntries - 1)]);
	return (System16PaletteNormal[((c >> 12) & 1) | ((c << 1) & 0x1e)] >> 3) |
	       ((System16PaletteNormal[((c >> 13) & 1) | ((c >> 3) & 0x1e)] >> 3) << 5) |
	       ((System16PaletteNormal[((c >> 14) & 1) | ((c >> 7) & 0x1e)] >> 3) << 10) | 0x8000;
}

static inline void RoadGsSpan(UINT16 *d, INT32 n, UINT32 c)
{
	if (((uintptr_t)d & 2) && n) { *d++ = c; n--; }
	c |= c << 16;
	UINT32 *w = (UINT32*)d;
	for (; n >= 8; n -= 8, w += 4) { w[0] = c; w[1] = c; w[2] = c; w[3] = c; }
	for (; n >= 2; n -= 2) *w++ = c;
	if (n) *(UINT16*)w = c;
}

// recorre una carretera por tramos: valor actual y cuantos pixeles quedan con el
struct RoadGsWalk { const UINT16 *r; INT32 h, val, left; };
static inline void RoadGsNext(RoadGsWalk *k)
{
	if (k->h < 0x200) { INT32 e = *k->r >> 3; k->val = *k->r++ & 7; k->left = e - k->h; k->h = e; }
	else { k->val = 3; k->left = 0x1000 - k->h; k->h = 0; k->r = NULL; }
}
static inline void RoadGsStart(RoadGsWalk *k, INT32 line, INT32 h)
{
	k->r = roadgs->run + roadgs->first[line]; k->h = h;
	if (h < 0x200) while ((*k->r >> 3) <= h) k->r++;
	RoadGsNext(k);
}

static void RoadGsBackground()
{
	const UINT16 *ram = (const UINT16*)System16RoadRam;
	const INT32 ctl = System16RoadControl & 3;
	INT32 last = -1, y0 = 0;
	for (INT32 y = 0; y <= 224; y++) {
		INT32 color = -1;
		if (y < 224) {
			INT32 d0 = BURN_ENDIAN_SWAP_INT16(ram[y]), d1 = BURN_ENDIAN_SWAP_INT16(ram[0x100 + y]);
			INT32 a = (d0 & 0x800) ? d0 & 0x7f : -1, b = (d1 & 0x800) ? d1 & 0x7f : -1;
			color = (ctl == 0) ? a : (ctl == 3) ? b : (ctl == 1) ? (a >= 0 ? a : b) : (b >= 0 ? b : a);
			if (color >= 0) color = RoadGsColour(color | System16RoadColorOffset3);
		}
		if (color == last && y < 224) continue;
		if (last >= 0) PS2GsFill(PS2GS_RAWCOLOR | ((last & 31) << 19) | (((last >> 5) & 31) << 11) | (((last >> 10) & 31) << 3), 0, y0, 320, y - y0);
		last = color; y0 = y;
	}
	nPS2GsCurZFlags = 0;
}

static void RoadGsForeground()
{
	static const UINT8 priority_map[2][8] =	{ { 0x80,0x81,0x81,0x87,0,0,0,0x00 }, { 0x81,0x81,0x81,0x8f,0,0,0,0x80 } };
	const UINT16 *ram = (const UINT16*)System16RoadRam;
	const INT32 control = System16RoadControl & 3;
	UINT16 *img = roadgs->img + 8;
	INT32 y0 = -1;
	#define RD(o) BURN_ENDIAN_SWAP_INT16(ram[o])
	for (INT32 y = 0; y <= 224; y++) {
		INT32 data0 = 0x800, data1 = 0x800, skip = 1;
		if (y < 224) {
			data0 = RD(y); data1 = RD(0x100 + y);
			skip = ((data0 & 0x800) && (data1 & 0x800)) || (control == 0 && (data0 & 0x800)) || (control == 3 && (data1 & 0x800));
		}
		if (skip) {
			if (y0 >= 0 && nPS2GsCount < nPS2GsMax) {
				PS2GsQuad *q = &PS2GsList[nPS2GsCount++];
				memset(q, 0, sizeof(*q));
				q->y = y0; q->w = 320; q->h = y - y0; q->code = (UINT32)(uintptr_t)(img + y0 * 320); q->bank = PS2GS_BANK_BITMAP;
			}
			y0 = -1;
			continue;
		}
		if (y0 < 0) y0 = y;

		const INT32 fix = System16RoadControl & 4;
		INT32 i0 = fix ? y : (data0 & 0x1ff), i1 = fix ? 0x100 + y : (data1 & 0x1ff);
		INT32 color0 = RD(0x600 + i0), color1 = RD(0x600 + i1), bg;
		UINT16 ct[2][8];
		if (control != 3) {
			ct[0][0] = RoadGsColour(System16RoadColorOffset1 ^ 0x00 ^ ((color0 >> 0) & 1));
			ct[0][1] = RoadGsColour(System16RoadColorOffset1 ^ 0x02 ^ ((color0 >> 1) & 1));
			ct[0][2] = RoadGsColour(System16RoadColorOffset1 ^ 0x04 ^ ((color0 >> 2) & 1));
			bg = (color0 >> 8) & 0xf;
			ct[0][3] = (data0 & 0x200) ? ct[0][0] : RoadGsColour(System16RoadColorOffset2 ^ 0x00 ^ bg);
			ct[0][7] = RoadGsColour(System16RoadColorOffset1 ^ 0x06 ^ ((color0 >> 3) & 1));
		}
		if (control != 0) {
			ct[1][0] = RoadGsColour(System16RoadColorOffset1 ^ 0x08 ^ ((color1 >> 4) & 1));
			ct[1][1] = RoadGsColour(System16RoadColorOffset1 ^ 0x0a ^ ((color1 >> 5) & 1));
			ct[1][2] = RoadGsColour(System16RoadColorOffset1 ^ 0x0c ^ ((color1 >> 6) & 1));
			bg = (color1 >> 8) & 0xf;
			ct[1][3] = (data1 & 0x200) ? ct[1][0] : RoadGsColour(System16RoadColorOffset2 ^ 0x10 ^ bg);
			ct[1][7] = RoadGsColour(System16RoadColorOffset1 ^ 0x0e ^ ((color1 >> 7) & 1));
		}
		RoadGsWalk a, b;
		const INT32 off = 0x5f8 + System16RoadXOffset;
		RoadGsStart(&a, (data0 & 0x800) ? 512 : (data0 >> 1) & 0xff, ((RD(0x200 + i0) & 0xfff) - off) & 0xfff);
		RoadGsStart(&b, (data1 & 0x800) ? 512 : 0x100 + ((data1 >> 1) & 0xff), ((RD(0x400 + i1) & 0xfff) - off) & 0xfff);
		UINT16 *d = img + y * 320;
		#define RSTEP(k, ln) if ((k.left -= n) == 0) { if (k.r == NULL) k.r = roadgs->run + roadgs->first[ln]; RoadGsNext(&k); }
		const INT32 l0 = (data0 & 0x800) ? 512 : (data0 >> 1) & 0xff, l1 = (data1 & 0x800) ? 512 : 0x100 + ((data1 >> 1) & 0xff);
		for (INT32 left = 320; left > 0; ) {
			INT32 n = left;
			UINT32 c;
			if (control != 3 && a.left < n) n = a.left;
			if (control != 0 && b.left < n) n = b.left;
			if (control == 0) c = ct[0][a.val];
			else if (control == 3) c = ct[1][b.val];
			else c = ((priority_map[control - 1][a.val] >> b.val) & 1) ? ct[1][b.val] : ct[0][a.val];
			RoadGsSpan(d, n, c);
			d += n; left -= n;
			if (control != 3) { RSTEP(a, l0) }
			if (control != 0) { RSTEP(b, l1) }
		}
		#undef RSTEP
	}
	#undef RD
}

static inline INT32 RoadGsShadowPal(INT32 color)
{
	if (s16gs_shpal[color] >= 0) return s16gs_shpal[color];
	if (s16gs_npal >= 512) return 128 + color;
	UINT32 *d = s16gs->pal + s16gs_npal * 16;
	memcpy(d, s16gs->pal + (128 + color) * 16, 64);
	d[10] = PS2GS_PAL_TRANSP; d[15] = PS2GS_PAL_TRANSP;
	nPS2GsPalettes = s16gs_npal + 1;
	return s16gs_shpal[color] = s16gs_npal++;
}

// sprites con zoom libre de Out Run y X-Board
static void RoadGsSprites(INT32 Priority)
{
	const INT32 X = (s16gs_nsprpal == 256), numbanks = (UINT8)(System16SpriteRomSize / 0x40000);
	const UINT16 *data = (const UINT16*)System16SpriteRamBuff, *end = data + System16SpriteRamSize / 2;
	#define SD(i) BURN_ENDIAN_SWAP_INT16(data[i])
	for (; data < end; data += 8) {
		if (SD(0) & 0x8000) break;
		if ((1 << ((SD(3) >> 12) & 3)) != Priority || (SD(0) & 0x5000)) continue;
		INT32 bank = (SD(0) >> 9) & 7, top = (SD(0) & 0x1ff) - 0x100, addr = SD(1);
		INT32 pitch = (INT16)((SD(2) >> 1) | ((SD(4) & 0x1000) << 3)) >> 8, xpos = SD(2) & 0x1ff;
		INT32 shadow = (SD(3) >> 14) & 1, vz = SD(3) & 0x7ff, down = SD(4) & 0x8000, flip = (~SD(4) >> 14) & 1, right = SD(4) & 0x2000, hz = SD(4) & 0x7ff;
		INT32 height = X ? (SD(5) & 0xfff) + 1 : (SD(5) >> 8) + 1, color = X ? SD(6) & 0xff : SD(5) & 0x7f;
		if (xpos < 0x80 && !right) xpos += 0x200;
		xpos -= 0xbe;
		if (numbanks) bank %= numbanks;
		if (vz < 0x40) vz = 0x40;
		if (hz < 0x40) hz = 0x40;
		if (right ? xpos >= 320 : xpos < 0) continue;

		const INT32 pal = 128 + color, flags = PS2GS_FRACUV | (right ? 0 : PS2GS_FLIPX) | (down ? 0 : PS2GS_FLIPY);
		for (INT32 r = 0, n0 = 0; n0 < height; r++) {
			// lineas de pantalla que salen de las filas r*16 a r*16+15
			INT32 n1 = ((r + 1) * 16 * 512 + vz - 1) / vz;
			if (n1 > height) n1 = height;
			if (n1 <= n0) continue;
			const INT32 h = n1 - n0, y = down ? top + n0 : top - n1 + 1, v = (n0 * vz - r * 8192 + 63) >> 6, sv = (h * vz + 32) >> 6;
			n0 = n1;
			if (y >= 224) { if (down) break; continue; }
			if (y + h <= 0) { if (!down) break; continue; }
			Sys16GsStrip *s = Sys16GsGetStrip(bank * 0x10000 + ((addr + r * 16 * pitch) & 0xffff), pitch, 4 | flip);
			if (s == NULL) { nPS2GsOverflow++; continue; }
			for (INT32 c = 0, x0 = 0; c < s->ncols; c++) {
				INT32 x1 = ((c + 1) * 16 * 512 + hz - 1) / hz, w = x1 - x0;
				if (w <= 0) continue;
				INT32 x = right ? xpos + x0 : xpos - x1 + 1, u = (x0 * hz - c * 8192 + 63) >> 6, su = (w * hz + 32) >> 6;
				x0 = x1;
				if (right ? x >= 320 : x + w <= 0) break;
				if (right ? x + w <= 0 : x >= 320) continue;
				if (su > 255) su = 255;
				const INT32 cell = s->first + c, sh = shadow && s16gs->cellpen10[cell];
				Sys16GsPart(1, cell, sh ? RoadGsShadowPal(color) : pal, x, y, w, h, u, v, su, sv > 255 ? 255 : sv, flags | (sh ? PS2GS_VAR_NORMAL : PS2GS_VAR_NOSHADOW));
				if (sh) Sys16GsPart(1, cell, 128 + s16gs_nsprpal, x, y, w, h, u, v, su, sv > 255 ? 255 : sv, flags | PS2GS_VAR_NORMAL | PS2GS_SHADOWALL);
			}
		}
	}
	#undef SD
}

// board: 0 Out Run, 1 X-Board, 2 Super Hang-On. Devuelve 1 si la imagen la va a pintar el GS
static INT32 RoadGsRender(INT32 board)
{
	if (s16gs == NULL || roadgs == NULL || !nPS2GsWanted || System16ScreenFlip || nBurnGunNumPlayers) return 0;
	if (s16gs_nstrips > S16GS_STRIPS * 3 / 4 || s16gs_ncells > S16GS_CELLS * 3 / 4) Sys16GsResetStrips();
	s16gs_type = (board == 2) ? 2 : 1;
	if (!s16gs_palok) s16gs_nsprpal = (board == 2) ? 64 : board ? 256 : 128;
	PS2GsBegin();
	Sys16GsPalette();
	nPS2GsPalMask = PS2GS_PAL_TRANSP;

	RoadGsBackground();
	if (board == 1 && !System16RoadPriority) RoadGsForeground();
	if (board != 2) RoadGsSprites(1);
	Sys16GsTileLayer(1, 0, 1, 0);
	if (board != 2) RoadGsSprites(2);
	Sys16GsTileLayer(1, 1, 1, 0);
	Sys16GsTileLayer(0, 0, 1, 0);
	if (board != 2) RoadGsSprites(4);
	Sys16GsTileLayer(0, 1, 1, 0);
	if (board != 1 || System16RoadPriority) RoadGsForeground();
	if (board == 2) Sys16GsSprites(0);
	Sys16GsText(0);
	if (board != 2) RoadGsSprites(8);
	Sys16GsText(1);
	return 1;
}
