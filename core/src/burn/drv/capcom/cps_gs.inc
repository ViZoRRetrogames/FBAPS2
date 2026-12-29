// FBA-PS2: dibujo por el GS para la placa CPS-1 (se incluye desde cpst.cpp).
//
// En CPS todo lo que se pinta (los tres fondos y los sprites, tambien en las
// placas bootleg) pasa por CpstOne: una casilla de 8, 16 o 32 pixeles. Aqui se
// anade a la lista del GS en vez de pintarla. Los graficos ya estan a 4 bits
// por pixel; solo hay que cambiar el orden de los pixeles.
//
// La pasada de "fondo por delante" (los colores del fondo que tapan a los
// sprites) usa paletas aparte con el resto de colores marcados transparentes.
#include "ps2_gslist.h"

#define CPSGS_HIPAL		192			// paletas de la pasada por delante: 4 grupos de 32

INT32 nCpsGsActive = 0;				// este frame se esta dibujando con el GS
static UINT32 *cpsgs_pal = NULL;	// colores de 32 bits, mismo orden que CpsPal
static UINT16 *cpsgs_pens[3] = { NULL, NULL, NULL };	// colores que usa cada casilla (bit 0 = ya mirada)
static UINT32 cpsgs_npens[3];
static INT32 cpsgs_ngroups;
static UINT32 cpsgs_group[4];
static UINT32 cpsgs_done[4];

static inline UINT32 CpsGsSwap(UINT32 b)
{
	b = (b << 24) | ((b & 0xff00) << 8) | ((b >> 8) & 0xff00) | (b >> 24);
	return ((b << 4) & 0xf0f0f0f0) | ((b >> 4) & 0x0f0f0f0f);
}

static void CpsGsFetch8(UINT32 code, UINT8 *dst)
{
	const UINT32 *s = (const UINT32*)(CpsGfx + (code << 6)); UINT32 *d = (UINT32*)dst;
	for (INT32 y = 0; y < 8; y++, s += 2) *d++ = CpsGsSwap(s[0]);
}

static void CpsGsFetch16(UINT32 code, UINT8 *dst)
{
	const UINT32 *s = (const UINT32*)(CpsGfx + (code << 7)); UINT32 *d = (UINT32*)dst;
	for (INT32 y = 0; y < 32; y++) *d++ = CpsGsSwap(*s++);
}

// cada casilla de 32x32 son cuatro trozos de 16x16
static void CpsGsFetch32(UINT32 code, UINT8 *dst)
{
	const UINT32 *s = (const UINT32*)(CpsGfx + ((code >> 2) << 9)) + (code & 1) * 2 + (code & 2) * 32;
	UINT32 *d = (UINT32*)dst;
	for (INT32 y = 0; y < 16; y++, s += 4, d += 2) { d[0] = CpsGsSwap(s[0]); d[1] = CpsGsSwap(s[1]); }
}

static UINT32 CpsGsScanPens(INT32 b, UINT32 n)
{
	const UINT32 *s = (const UINT32*)(CpsGfx + (n << (b == 0 ? 6 : b == 1 ? 7 : 9)));
	INT32 words = (b == 2) ? 128 : (b == 1) ? 32 : 16, step = b ? 1 : 2;
	UINT32 m = 1, last = 0;
	for (INT32 i = 0; i < words; i += step) {
		UINT32 w = s[i];
		if (w == last) continue;
		last = w;
		for (INT32 k = 0; k < 8; k++, w >>= 4) m |= 1 << (w & 15);
	}
	cpsgs_pens[b][n] = m;
	return m;
}

void CpsGsExit()
{
	if (cpsgs_pal == NULL) return;
	for (INT32 i = 0; i < 3; i++) { BurnFree(cpsgs_pens[i]); cpsgs_pens[i] = NULL; }
	BurnFree(cpsgs_pal); cpsgs_pal = NULL;
	nCpsGsActive = 0;
	nPS2GsPalMask = 0;
	PS2GsExit();
}

void CpsGsInit()
{
	if (Cps == 2 || !nPS2GsWanted || nCpsGfxLen < 0x200) return;
	if (PS2GsInit(8192)) return;
	cpsgs_pal = (UINT32*)BurnMalloc((CPSGS_HIPAL + 128) * 16 * sizeof(UINT32));
	INT32 ok = cpsgs_pal != NULL;
	for (INT32 i = 0; i < 3; i++) {
		cpsgs_npens[i] = nCpsGfxLen >> (i == 0 ? 6 : i == 1 ? 7 : 9);
		cpsgs_pens[i] = (UINT16*)BurnMalloc(cpsgs_npens[i] * sizeof(UINT16));
		if (cpsgs_pens[i] == NULL) ok = 0; else memset(cpsgs_pens[i], 0, cpsgs_npens[i] * sizeof(UINT16));
	}
	if (!ok) { CpsGsExit(); PS2GsExit(); return; }
	memset(cpsgs_pal, 0, (CPSGS_HIPAL + 128) * 16 * sizeof(UINT32));
	PS2GsSetBank(0, NULL, 8, 8, cpsgs_npens[0]);        PS2GsBanks[0].fetch = CpsGsFetch8;
	PS2GsSetBank(1, NULL, 16, 16, cpsgs_npens[1]);      PS2GsBanks[1].fetch = CpsGsFetch16;
	PS2GsSetBank(2, NULL, 16, 16, cpsgs_npens[2] * 4);  PS2GsBanks[2].fetch = CpsGsFetch32;
	PS2GsSetPalette(cpsgs_pal, CPSGS_HIPAL + 128, 0);
	nPS2GsPalMask = PS2GS_PAL_TRANSP;
}

void CpsGsColour(INT32 i, UINT32 rgb) { if (cpsgs_pal) cpsgs_pal[i] = rgb; }

static INT32 CpsGsOne();
static INT32 CpsGsOneBgHi();

// al empezar a dibujar: decide quien pinta. Devuelve 1 si es el GS
INT32 CpsGsBegin()
{
	nCpsGsActive = cpsgs_pal && nPS2GsWanted;
	CpstOneDoX[0] = CpstOneObjDoX[0] = nCpsGsActive ? CpsGsOne : CpstOne;
	CpstOneDoX[1] = nCpsGsActive ? CpsGsOneBgHi : CpstOneBgHi;
	if (!nCpsGsActive) return 0;
	PS2GsBegin();
	cpsgs_ngroups = 0;
	PS2GsFill(0xbff ^ 15, 0, 0, nPS2GsWidth, nPS2GsHeight);
	return 1;
}

void CpsGsStar(INT32 colour, INT32 x, INT32 y) { PS2GsFill(colour, x, y, 1, 1); }

static inline INT32 CpsGsEmit(INT32 b, UINT32 n, INT32 pal)
{
	const INT32 fl = nCpstFlip & 3;		// mismos bits que PS2GS_FLIPX / FLIPY
	if (nCpstType & CTT_ROWS) {
		// cada linea con su desplazamiento: se juntan las seguidas que lo tienen igual
		for (INT32 a = 0; a < 16; ) {
			INT32 e = a + 1, dx = CpstRowShift[a];
			while (e < 16 && CpstRowShift[e] == dx) e++;
			PS2GsAddRows(1, n, pal, nCpstX + dx, nCpstY + a, (fl & 2) ? 16 - e : a, e - a, fl);
			a = e;
		}
	} else if (b == 2) {
		for (INT32 q = 0; q < 4; q++) {
			INT32 cx = (q & 1) ^ (fl & 1), cy = (q >> 1) ^ (fl >> 1);
			PS2GsAdd(2, n * 4 + q, pal, nCpstX + cx * 16, nCpstY + cy * 16, 16, 16, fl);
		}
	} else {
		INT32 s = b ? 16 : 8;
		PS2GsAdd(b, n, pal, nCpstX, nCpstY, s, s, fl);
	}
	return 0;
}

static inline INT32 CpsGsTile(INT32 *b, UINT32 *n)
{
	const INT32 size = (nCpstType & 24) + 8;
	nCpstTile &= nCpsGfxMask;
	if (nCpstTile >= nCpsGfxLen) return 0;
	*b = (size == 32) ? 2 : (size == 16) ? 1 : 0;
	*n = nCpstTile >> (size == 32 ? 9 : size == 16 ? 7 : 6);
	UINT32 m = cpsgs_pens[*b][*n];
	if (!m) m = CpsGsScanPens(*b, *n);
	return m & 0xfffe;
}

static INT32 CpsGsOne()
{
	INT32 b; UINT32 n;
	if (!CpsGsTile(&b, &n)) return 1;	// vacia
	return CpsGsEmit(b, n, (CpstPal - CpsPal) >> 4);
}

static INT32 CpsGsOneBgHi()
{
	INT32 b, g; UINT32 n;
	INT32 pens = CpsGsTile(&b, &n);
	if (!pens) return 1;
	const UINT32 pm = CpstPmsk & 0xffff;
	if (!pm) return 0;
	for (g = 0; g < cpsgs_ngroups && cpsgs_group[g] != pm; g++) ;
	if (g == 4) return 0;
	if (g == cpsgs_ngroups) { cpsgs_group[g] = pm; cpsgs_done[g] = 0; cpsgs_ngroups++; }
	// bit c de "vis": el color c se pinta por delante
	UINT32 vis = pm; vis = ((vis >> 1) & 0x5555) | ((vis & 0x5555) << 1); vis = ((vis >> 2) & 0x3333) | ((vis & 0x3333) << 2);
	vis = ((vis >> 4) & 0x0f0f) | ((vis & 0x0f0f) << 4); vis = ((vis >> 8) & 0xff) | ((vis & 0xff) << 8);
	if (!(pens & vis)) return 0;
	const INT32 src = (CpstPal - CpsPal) >> 4, k = src & 31, pal = CPSGS_HIPAL + g * 32 + k;
	if (!(cpsgs_done[g] & (1u << k))) {
		cpsgs_done[g] |= 1u << k;
		for (INT32 c = 0; c < 16; c++) cpsgs_pal[pal * 16 + c] = (cpsgs_pal[src * 16 + c] & 0xffffff) | ((vis & (1 << c)) ? 0 : PS2GS_PAL_TRANSP);
	}
	return CpsGsEmit(b, n, pal);
}
