// FBA-PS2: dibujo por el GS para System 16A, 16B y 18 (se incluye desde sys16_gfx.cpp).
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

struct Sys16GsStrip { UINT32 addr; INT16 pitch; UINT8 mode, ncols; UINT16 first; };	// mode: bit0 volteado, bit1 16A
struct Sys16GsData {
	Sys16GsStrip strip[S16GS_STRIPS];
	UINT16 hash[S16GS_HASH];
	UINT16 cellstrip[S16GS_CELLS];
	UINT8 cellcol[S16GS_CELLS];
	UINT32 pal[193 * 16];
	UINT8 palcopy[0x1000];
	UINT8 *tileflags;				// 1: toda transparente, 2: sin pixeles transparentes
	UINT8 grid[32][44];				// que prioridades de sprite hay en cada casilla de pantalla
};
static Sys16GsData *s16gs = NULL;
static INT32 s16gs_nstrips, s16gs_ncells, s16gs_palok;

// 4 palabras de la fila de un trozo, ya en el orden del GS (pixel izquierdo en los 4 bits bajos)
static inline UINT16 Sys16GsNib(UINT16 w) { w = (w << 8) | (w >> 8); return ((w << 4) & 0xf0f0) | ((w >> 4) & 0x0f0f); }

static void Sys16GsFetch(UINT32 code, UINT8 *dst)
{
	Sys16GsStrip *s = &s16gs->strip[s16gs->cellstrip[code]];
	const UINT16 *base = (const UINT16*)System16Sprites + (s->addr & ~((s->mode & 2) ? 0x7fff : 0xffff));
	const UINT32 mask = (s->mode & 2) ? 0x7fff : 0xffff;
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

void Sys16GsInit()
{
	INT32 hw = BurnDrvGetHardwareCode() & HARDWARE_PUBLIC_MASK;
	if (!nPS2GsWanted || Lockonph || bSystem16BootlegRender || nScreenWidth != 320 || nScreenHeight != 224) return;
	if (hw != HARDWARE_SEGA_SYSTEM16A && hw != HARDWARE_SEGA_SYSTEM16B && hw != HARDWARE_SEGA_SYSTEM18) return;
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
}

void Sys16GsExit()
{
	if (s16gs == NULL) return;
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
	// 128 paletas de 8 colores (fondos) y 64 de 16 (sprites); la 192 es negra (sombras)
	for (INT32 g = 0; g < 256; g++) {
		INT32 src = ((g < 128) ? ((g * 8) | System16TilemapColorOffset) : (System16SpritePalOffset | ((g - 128) * 8))) & (n - 1);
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
	s16gs_palok = 1;
	PS2GsSetPalette(pal, 193, 0);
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
			if ((1 << ((SD(4) >> 6) & 3)) != Priority) continue;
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
		const INT32 pal = shadow ? 192 : 128 + color, flags = PS2GS_VAR_NOSHADOW | (shadow ? PS2GS_SHADOWALL : 0);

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
			if (Priority < 4 && xr > 0) {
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
