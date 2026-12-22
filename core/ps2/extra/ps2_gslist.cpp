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
INT32 nPS2GsShadowAlpha = 50;		// 0x9d/0x100 de Konami ~ (128-50)/128
INT32 nPS2GsWidth = 0, nPS2GsHeight = 0;
INT32 nPS2GsCurZ = 0, nPS2GsCurZFlags = 0;
INT32 (*pPS2GsSpriteZ)(INT32 pri) = NULL;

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
	nPS2GsMax = nPS2GsCount = 0;
	nPS2GsSupported = 0;
	nPS2GsReady = 0;
	pPS2GsPalette = NULL;
	pPS2GsSpriteZ = NULL;
	nKonamiGsAuto = 0;
}

void PS2GsBegin()
{
	nPS2GsCount = 0;
	nPS2GsReady = 1;
	nPS2GsCurZ = 0;
	nPS2GsCurZFlags = 0;
}

void PS2GsSetBank(INT32 n, UINT8 *gfx, INT32 tw, INT32 th, UINT32 count)
{
	PS2GsBanks[n].gfx = gfx;
	PS2GsBanks[n].tw = tw;
	PS2GsBanks[n].th = th;
	PS2GsBanks[n].count = count;
	PS2GsBanks[n].fetch = NULL;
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
		PS2GsBank *b = &PS2GsBanks[q->bank];
		if ((b->gfx == NULL && b->fetch == NULL) || q->code >= b->count) continue;
		static UINT8 cell[256];
		UINT8 *gfx = b->gfx + q->code * b->tw * b->th;
		if (b->fetch) {
			static UINT8 pk[128] __attribute__((aligned(16)));
			b->fetch(q->code, pk);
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
				switch (var) {
					case PS2GS_VAR_NORMAL: if (p) { d[sx] = ref_color(pal[p]); drawn = 1; } break;
					case PS2GS_VAR_OPAQUE: d[sx] = ref_color(pal[p]); drawn = 1; break;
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
				if (drawn && (q->flags & PS2GS_ZWRITE)) *z = q->z;
			}
		}
	}
}
