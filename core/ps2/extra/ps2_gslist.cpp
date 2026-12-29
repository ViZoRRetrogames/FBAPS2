// FBA-PS2: lista de dibujo para el GS (ver ps2_gslist.h)
#include "ps2_gslist.h"

INT32 nPS2GsWanted = 0;
INT32 nKonamiGsAuto = 0;
INT32 nPS2GsSupported = 0;
INT32 nPS2GsReady = 0;

PS2GsBank PS2GsBanks[PS2GS_MAX_BANKS];
PS2GsQuad *PS2GsList = NULL;
INT32 nPS2GsCount = 0, nPS2GsMax = 0, nPS2GsOverflow = 0;
UINT32 *pPS2GsPalette = NULL;
INT32 nPS2GsPalBGR = 0;
INT32 nPS2GsPalettes = 0;
UINT32 nPS2GsPalMask = 0;
INT32 nPS2GsShadowAlpha = 50;		// 0x9d/0x100 de Konami ~ (128-50)/128
INT32 nPS2GsWidth = 0, nPS2GsHeight = 0;
INT32 nPS2GsCurZ = 0, nPS2GsCurZFlags = 0, nPS2GsCurA = 0;
INT32 (*pPS2GsSpriteZ)(INT32 pri) = NULL;

void (*pPS2GsMixFetch)(UINT32 key, UINT8 *dst) = NULL;

static void PS2GsGenFree();

INT32 PS2GsInit(INT32 maxquads)
{
	PS2GsExit();
	memset(PS2GsBanks, 0, sizeof(PS2GsBanks));
	PS2GsList = (PS2GsQuad*)BurnMalloc(maxquads * sizeof(PS2GsQuad));
	if (PS2GsList == NULL) return 1;
	nPS2GsMax = maxquads;
	nPS2GsSupported = 1;
	BurnDrvGetVisibleSize(&nPS2GsWidth, &nPS2GsHeight);
	if (BurnDrvGetFlags() & BDF_ORIENTATION_VERTICAL) {	// juegos verticales: la imagen se dibuja tumbada
		INT32 t = nPS2GsWidth; nPS2GsWidth = nPS2GsHeight; nPS2GsHeight = t;
	}
	return 0;
}

void PS2GsExit()
{
	if (PS2GsList) BurnFree(PS2GsList);
	PS2GsList = NULL;
	for (INT32 i = 0; i < PS2GS_MAX_BANKS; i++) if (PS2GsBanks[i].pens) { BurnFree(PS2GsBanks[i].pens); PS2GsBanks[i].pens = NULL; }
	nPS2GsMax = nPS2GsCount = 0;
	nPS2GsSupported = 0;
	nPS2GsReady = 0;
	pPS2GsPalette = NULL;
	nPS2GsPalMask = 0;
	pPS2GsSpriteZ = NULL;
	nKonamiGsAuto = 0;
	PS2GsGenFree();
}

void PS2GsBegin()
{
	nPS2GsCount = 0;
	nPS2GsReady = 1;
	nPS2GsCurZ = 0;
	nPS2GsCurZFlags = 0;
	nPS2GsCurA = 0;
}

void PS2GsSetBank(INT32 n, UINT8 *gfx, INT32 tw, INT32 th, UINT32 count)
{
	PS2GsBanks[n].gfx = gfx;
	PS2GsBanks[n].tw = tw;
	PS2GsBanks[n].th = th;
	PS2GsBanks[n].count = count;
	PS2GsBanks[n].fetch = NULL;
	PS2GsBanks[n].packed = 0;
}

UINT32 PS2GsPens(INT32 bank, UINT32 code)
{
	PS2GsBank *b = &PS2GsBanks[bank];
	if (b->pens == NULL) {
		b->pens = (UINT16*)BurnMalloc(b->count * sizeof(UINT16));
		if (b->pens == NULL) return 0xffff;
		memset(b->pens, 0, b->count * sizeof(UINT16));	// 0 = sin mirar
	}
	if (code >= b->count) return 0;
	UINT32 m = b->pens[code];
	if (m) return m;
	const INT32 n = b->tw * b->th;
	if (b->fetch) {
		UINT8 pk[128] __attribute__((aligned(16)));
		b->fetch(code, pk);
		for (INT32 i = 0; i < n / 2; i++) m |= (1 << (pk[i] & 15)) | (1 << (pk[i] >> 4));
	} else if (b->packed) {
		const UINT8 *g = b->gfx + code * (n / 2);
		for (INT32 i = 0; i < n / 2; i++) m |= (1 << (g[i] & 15)) | (1 << (g[i] >> 4));
	} else {
		const UINT8 *g = b->gfx + code * n;
		for (INT32 i = 0; i < n; i++) m |= 1 << (g[i] & 15);
	}
	b->pens[code] = m;
	return m;
}

INT32 nPS2GsGen = 0;
#define GEN_XPAL 128
static UINT32 *gen_pal = NULL;
static UINT32 *gen_src = NULL;				// ultima paleta convertida
static INT32 gen_colours, gen_unsup, gen_run, gen_nx, gen_mix = -1;
static struct { INT32 pal; UINT32 tr; } gen_x[GEN_XPAL];		// pal: primer color

static void PS2GsGenFree()
{
	nPS2GsGen = 0;
	if (gen_pal) BurnFree(gen_pal);
	if (gen_src) BurnFree(gen_src);
	gen_pal = gen_src = NULL;
}

INT32 PS2GsGenInit(INT32 maxquads, INT32 ncolours)
{
	if (!nPS2GsWanted || PS2GsInit(maxquads)) return 1;
	gen_colours = (ncolours + 15) & ~15;
	gen_pal = (UINT32*)BurnMalloc((gen_colours + GEN_XPAL * 16) * sizeof(UINT32));
	gen_src = (UINT32*)BurnMalloc(gen_colours * sizeof(UINT32));
	if (gen_pal == NULL || gen_src == NULL) { PS2GsExit(); return 1; }
	memset(gen_pal, 0, (gen_colours + GEN_XPAL * 16) * sizeof(UINT32));
	memset(gen_src, 0, gen_colours * sizeof(UINT32));
	PS2GsSetPalette(gen_pal, gen_colours / 16 + GEN_XPAL, 0);
	nPS2GsPalMask = PS2GS_PAL_TRANSP;
	gen_unsup = 0; gen_run = -1;
	nPS2GsGen = 1;
	return 0;
}

INT32 PS2GsGenBegin()
{
	if (!nPS2GsGen || !nPS2GsWanted) return 0;
	if (gen_unsup > 0) { gen_unsup--; return 0; }
	PS2GsBegin();
	gen_run = -1; gen_nx = 0; gen_mix = -1;
	return 1;
}

void PS2GsMixPalette(INT32 pal) { gen_mix = pal * 256; }

void PS2GsGenUnsupported() { gen_unsup = 2; }

INT32 PS2GsGenPal(INT32 pal, UINT32 transp) { return PS2GsGenPalAt(pal * 16, transp); }
INT32 PS2GsGenPalAt(INT32 pal, UINT32 transp)
{
	for (INT32 i = 0; i < gen_nx; i++) if (gen_x[i].pal == pal && gen_x[i].tr == transp) return gen_colours / 16 + i;
	if (gen_nx >= GEN_XPAL) return pal / 16;
	gen_x[gen_nx].pal = pal; gen_x[gen_nx].tr = transp;
	return gen_colours / 16 + gen_nx++;
}

INT32 PS2GsGenBank(const UINT8 *gfx, INT32 size)
{
	for (INT32 i = 0; i < PS2GS_MAX_BANKS; i++) if (PS2GsBanks[i].gfx == gfx && gfx && PS2GsBanks[i].tw == size) return i;
	return -1;
}

void PS2GsGenFinish(const UINT32 *palette)
{
	PS2GsRunEnd();
	for (INT32 i = 0; i < gen_colours; i++) {
		const UINT32 c = palette[i];
		if (c == gen_src[i]) continue;
		gen_src[i] = c;
		gen_pal[i] = ((c & 0x1f) << 19) | ((c & 0x3e0) << 6) | ((c & 0x7c00) >> 7);
	}
	{	// el color 0 de la paleta de 256 no se pinta en las casillas MIX8
		static INT32 last = -1;
		if (last >= 0 && last < gen_colours) gen_pal[last] &= ~PS2GS_PAL_TRANSP;
		last = gen_mix;
		if (last >= 0 && last < gen_colours) gen_pal[last] |= PS2GS_PAL_TRANSP;
	}
	for (INT32 i = 0; i < gen_nx; i++) {
		const UINT32 *s = gen_pal + gen_x[i].pal; UINT32 *d = gen_pal + gen_colours + i * 16;
		for (INT32 k = 0; k < 16; k++) d[k] = ((gen_x[i].pal + k < gen_colours) ? s[k] : 0) | (((gen_x[i].tr >> k) & 1) ? PS2GS_PAL_TRANSP : 0);
	}
}

void PS2GsRunBegin() { if (gen_run < 0) gen_run = nPS2GsCount; }
void PS2GsRunEnd()
{
	if (gen_run < 0) return;
	for (INT32 a = gen_run, b = nPS2GsCount - 1; a < b; a++, b--) { PS2GsQuad t = PS2GsList[a]; PS2GsList[a] = PS2GsList[b]; PS2GsList[b] = t; }
	gen_run = -1;
}

// mask: color transparente, -1 si no hay
void PS2GsGenTile(INT32 size, UINT32 code, INT32 x, INT32 y, INT32 pal, INT32 depth, INT32 mask, INT32 paloff, const UINT8 *gfx, INT32 flags)
{
	const INT32 b = PS2GsGenBank(gfx, size);
	const INT32 first = (pal << depth) + paloff;	// primer color de la casilla
	if (b < 0 || depth > 4) { PS2GsGenUnsupported(); return; }
	if (x <= -size || y <= -size || x >= nPS2GsWidth || y >= nPS2GsHeight) return;
	PS2GsRunEnd();
	pal = (first & 15) ? PS2GsGenPalAt(first, 0) : first >> 4;	// las paletas de 8 colores o menos pueden caer a medias
	if (mask < 0) flags |= PS2GS_VAR_OPAQUE;
	else {
		if (!(PS2GsPens(b, code) & ~(1 << mask))) return;
		if (mask) { flags |= PS2GS_VAR_OPAQUE; pal = PS2GsGenPalAt(first, 1 << mask); }
	}
	PS2GsAdd(b, code, pal, x, y, size, size, flags);
}

void PS2GsSetPackedBank(INT32 n, UINT8 *gfx, INT32 size, UINT32 count)
{
	PS2GsSetBank(n, gfx, size, size, count);
	PS2GsBanks[n].packed = 1;
}

// 32 colores: el GS solo admite 16 por casilla, asi que cada una se pinta en hasta tres
// pasadas: colores 1-15, 17-31 y el 16 (en la paleta, el primero es siempre transparente)
static UINT8 *gen5_gfx = NULL;
static void gen5_fetch(UINT32 code, UINT8 *dst)
{
	const UINT8 *g = gen5_gfx + (code / 3) * 256;
	const INT32 pass = code % 3;
	for (INT32 i = 0; i < 128; i++, g += 2) {
		UINT32 a = g[0] & 31, b = g[1] & 31;
		if (pass == 0) { a = (a & 16) ? 0 : a; b = (b & 16) ? 0 : b; }
		else if (pass == 1) { a = (a & 16) ? a & 15 : 0; b = (b & 16) ? b & 15 : 0; }
		else { a = a == 16; b = b == 16; }
		dst[i] = a | (b << 4);
	}
}

void PS2GsSetBank5(INT32 n, UINT8 *gfx, UINT32 count)
{
	gen5_gfx = gfx;
	PS2GsSetBank(n, NULL, 16, 16, count * 3);
	PS2GsBanks[n].fetch = gen5_fetch;
}

void PS2GsAdd5(INT32 bank, UINT32 code, INT32 colour, INT32 x, INT32 y, INT32 flags)
{
	if (x <= -16 || y <= -16 || x >= nPS2GsWidth || y >= nPS2GsHeight) return;
	for (INT32 p = 0; p < 3; p++) {
		if (!(PS2GsPens(bank, code * 3 + p) & 0xfffe)) continue;
		PS2GsAdd(bank, code * 3 + p, (p == 0) ? colour >> 4 : (p == 1) ? (colour >> 4) + 1 : PS2GsGenPalAt(colour + 15, 0), x, y, 16, 16, flags);
	}
}

static void gs_scroll_rect(const PS2GsScroll *s, INT32 dx, INT32 dy, INT32 w, INT32 h, INT32 sx, INT32 sy)
{
	const INT32 size = 1 << s->size_sh, m = size - 1;
	for (INT32 y = 0; y < h; ) {
		const INT32 yy = (sy + y) & s->hmask, v = yy & m;
		INT32 hh = size - v; if (hh > h - y) hh = h - y;
		for (INT32 x = 0; x < w; ) {
			const INT32 xx = (sx + x) & s->wmask, u = xx & m;
			INT32 ww = size - u; if (ww > w - x) ww = w - x;
			PS2GsCell c; c.a = 0;
			INT32 r = s->tile(xx >> s->size_sh, yy >> s->size_sh, &c);
			if (r) {
				if (nPS2GsCount >= nPS2GsMax) { nPS2GsOverflow++; return; }
				PS2GsQuad *q = &PS2GsList[nPS2GsCount++];
				q->x = dx + x; q->y = dy + y; q->w = ww; q->h = hh; q->z = nPS2GsCurZ; q->a = (r == 2) ? 0 : c.a ? c.a : nPS2GsCurA;
				if (r == 2) {
					q->code = c.code; q->pal = 0; q->bank = PS2GS_BANK_FILL; q->flags = PS2GS_ZWRITE;
					q->u = q->v = q->su = q->sv = 0;
				} else {
					q->code = c.code; q->pal = c.pal; q->bank = c.bank; q->flags = c.flags | nPS2GsCurZFlags;
					q->u = (c.flags & PS2GS_FLIPX) ? size - u - ww : u;
					q->v = (c.flags & PS2GS_FLIPY) ? size - v - hh : v;
					q->su = ww; q->sv = hh;
				}
			}
			x += ww;
		}
		y += hh;
	}
}

void PS2GsDrawScroll(const PS2GsScroll *s)
{
	const INT32 W = nPS2GsWidth;
	for (INT32 y = s->top; y < s->bottom; ) {
		INT32 e = s->bottom, sx = s->x;
		if (s->linex) { sx = s->linex[y]; for (e = y + 1; e < s->bottom && s->linex[e] == sx; e++) ; }
		if (s->coly == NULL) gs_scroll_rect(s, 0, y, W, e - y, sx, s->y + y);
		else {
			const INT32 cw = 1 << s->coly_sh;
			for (INT32 x = 0; x < W; ) {
				INT32 xx = sx + x, x0 = x;
				const INT32 off = s->coly[(xx >> s->coly_sh) & s->coly_mask];
				do {	// columnas seguidas con el mismo desplazamiento
					x += cw - (xx & (cw - 1));
					xx = sx + x;
				} while (x < W && s->coly[(xx >> s->coly_sh) & s->coly_mask] == off);
				if (x > W) x = W;
				gs_scroll_rect(s, x0, y, x - x0, e - y, sx + x0, s->y + y + off);
			}
		}
		y = e;
	}
}

void PS2GsSetPalette(UINT32 *pal, INT32 npal16, INT32 bgr)
{
	pPS2GsPalette = pal;
	nPS2GsPalettes = npal16;
	nPS2GsPalBGR = bgr;
}

// ---------------------------------------------------------------------------
// Pintado por software con las mismas reglas que usa el frontend con el GS:
//  - colores de la paleta reducidos a 5 bits por componente (CLUT de 16 bits)
//    y ampliados a 8 como hace el GS (c << 3)
//  - muestreo: el pixel x de pantalla toma la coordenada de textura
//    interpolada en x (sin medio pixel) y se trunca
//  - volteo: se recorre la textura al reves desde 1/16 antes del borde
//  - sombra: d + ((0 - d) * a >> 7)
static inline UINT32 ref_color(UINT32 c)
{
	UINT32 r, g, b;
	if (nPS2GsPalBGR) { r = c & 0xff; g = (c >> 8) & 0xff; b = (c >> 16) & 0xff; }
	else { r = (c >> 16) & 0xff; g = (c >> 8) & 0xff; b = c & 0xff; }
	r = (r >> 3) << 3; g = (g >> 3) << 3; b = (b >> 3) << 3;
	return (r << 16) | (g << 8) | b;
}

void PS2GsRefRender(UINT32 *dst, INT32 pitch)
{
	const INT32 W = nPS2GsWidth, H = nPS2GsHeight;
	for (INT32 y = 0; y < H; y++) memset(dst + y * pitch, 0, W * 4);
	static UINT8 zb[512 * 512];
	memset(zb, 0, sizeof(zb));

	for (INT32 i = 0; i < nPS2GsCount; i++) {
		PS2GsQuad *q = &PS2GsList[i];
		if (q->bank == PS2GS_BANK_FILL) {
			UINT32 c = ref_color(PS2GsFillColor(q->code));
			for (INT32 y = q->y; y < q->y + q->h; y++) {
				if (y < 0 || y >= H) continue;
				for (INT32 x = q->x; x < q->x + q->w; x++) if (x >= 0 && x < W) { dst[y * pitch + x] = c; zb[y * W + x] = q->z; }
			}
			continue;
		}
		if (q->bank == PS2GS_BANK_MIX8) {
			static UINT8 t[256] __attribute__((aligned(16)));
			pPS2GsMixFetch(q->code, t);
			for (INT32 y = 0; y < q->h; y++) for (INT32 x = 0; x < q->w; x++) {
				const INT32 sx = q->x + x, sy = q->y + y, p = t[(q->v + y) * 16 + q->u + x];
				if (sx < 0 || sy < 0 || sx >= W || sy >= H || !p) continue;
				dst[sy * pitch + sx] = ref_color(pPS2GsPalette[q->pal * 256 + p]); zb[sy * W + sx] = q->z;
			}
			continue;
		}
		PS2GsBank *b = &PS2GsBanks[q->bank];
		if ((b->gfx == NULL && b->fetch == NULL) || q->code >= b->count) continue;
		static UINT8 cell[256];
		UINT8 *gfx = b->gfx + q->code * b->tw * b->th;
		if (b->fetch || b->packed) {
			static UINT8 pk[128] __attribute__((aligned(16)));
			if (b->packed) memcpy(pk, b->gfx + q->code * (b->tw * b->th / 2), b->tw * b->th / 2); else b->fetch(q->code, pk);
			for (INT32 k = 0; k < b->tw * b->th; k++) cell[k] = (pk[k >> 1] >> ((k & 1) * 4)) & 15;
			gfx = cell;
		}
		INT32 var = q->flags & PS2GS_VAR_MASK;
		INT32 shadowpen = 15;
		UINT32 *pal = pPS2GsPalette + q->pal * 16;

		// coordenadas de textura en 1/16 de texel, con origen desplazado 64
		// texels (en el GS la casilla nunca esta en la columna 0 de la cache)
		const INT32 O = 64 * 16;
		INT32 U0, U1, V0, V1;
		if (q->flags & PS2GS_FLIPX) { U0 = O + (q->u + q->su) * 16 - 1; U1 = O + q->u * 16 - 1; }
		else { U0 = O + q->u * 16; U1 = O + (q->u + q->su) * 16; }
		if (q->flags & PS2GS_FLIPY) { V0 = O + (q->v + q->sv) * 16 - 1; V1 = O + q->v * 16 - 1; }
		else { V0 = O + q->v * 16; V1 = O + (q->v + q->sv) * 16; }

		for (INT32 py = 0; py < q->h; py++) {
			INT32 sy = q->y + py;
			if (sy < 0 || sy >= H) continue;
			INT32 tv = ((V0 * q->h + (V1 - V0) * py) / (16 * q->h)) - 64;
			if (tv < 0) tv = 0; if (tv >= b->th) tv = b->th - 1;
			UINT8 *row = gfx + tv * b->tw;
			UINT32 *d = dst + sy * pitch;
			for (INT32 px = 0; px < q->w; px++) {
				INT32 sx = q->x + px;
				if (sx < 0 || sx >= W) continue;
				INT32 tu = ((U0 * q->w + (U1 - U0) * px) / (16 * q->w)) - 64;
				if (tu < 0) tu = 0; if (tu >= b->tw) tu = b->tw - 1;
				INT32 p = row[tu];
				UINT8 *z = &zb[sy * W + sx];
				if ((q->flags & PS2GS_ZTEST) && q->z <= *z) continue;
				INT32 drawn = 0;
				const UINT32 under = d[sx];
				switch (var) {
					case PS2GS_VAR_NORMAL: if (p && !(pal[p] & nPS2GsPalMask)) { d[sx] = ref_color(pal[p]); drawn = 1; } break;
					case PS2GS_VAR_OPAQUE: if (!(pal[p] & nPS2GsPalMask)) { d[sx] = ref_color(pal[p]); drawn = 1; } break;
					case PS2GS_VAR_NOSHADOW: if (p && p != shadowpen) {
							if (q->flags & PS2GS_SHADOWALL) {
								UINT32 c = d[sx], o = 0;
								for (INT32 k = 0; k < 24; k += 8) { INT32 ch = (c >> k) & 0xff; ch += (-ch * nPS2GsShadowAlpha) >> 7; o |= (UINT32)ch << k; }
								d[sx] = o;
							} else d[sx] = ref_color(pal[p]);
							drawn = 1;
						} break;
					case PS2GS_VAR_SHADOW:
						if (p == shadowpen) {
							UINT32 c = d[sx], o = 0;
							for (INT32 k = 0; k < 24; k += 8) {
								INT32 ch = (c >> k) & 0xff;
								ch = ch + ((-ch * nPS2GsShadowAlpha) >> 7);
								o |= (UINT32)ch << k;
							}
							d[sx] = o;
							drawn = 1;
						}
						break;
				}
				if (drawn && q->a) {	// transparente: Cd + (Cs - Cd) * a / 128
					UINT32 o = 0;
					for (INT32 k = 0; k < 24; k += 8) { INT32 cs = (d[sx] >> k) & 0xff, cd = (under >> k) & 0xff; o |= (UINT32)(cd + (((cs - cd) * q->a) >> 7)) << k; }
					d[sx] = o;
				}
				if (drawn && (q->flags & PS2GS_ZWRITE)) *z = q->z;
			}
		}
	}
}
