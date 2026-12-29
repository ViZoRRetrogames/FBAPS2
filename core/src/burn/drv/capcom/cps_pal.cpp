#include "cps.h"
#include "bitswap.h"

// CPS (palette)

extern INT32 nCpsPalForce;
static UINT8* CpsPalSrc = NULL;			// Copy of current input palette
UINT32* CpsPal = NULL;					// Hicolor version of palette
INT32 nCpsPalCtrlReg;
INT32 bCpsUpdatePalEveryFrame = 0;		// Some of the hacks need this as they don't write to CpsReg 0x0a

INT32 CpsPalInit()
{
	INT32 nLen = 0;

	nLen = 0xc00 * sizeof(UINT16);
	CpsPalSrc = (UINT8*)BurnMalloc(nLen);
	if (CpsPalSrc == NULL) {
		return 1;
	}
	memset(CpsPalSrc, 0, nLen);
	nCpsPalForce = 1;

	nLen = 0xc00 * sizeof(UINT32);
	CpsPal = (UINT32*)BurnMalloc(nLen);
	if (CpsPal == NULL) {
		return 1;
	}

	return 0;
}

INT32 CpsPalExit()
{
	BurnFree(CpsPal);
	BurnFree(CpsPalSrc);
	return 0;
}

INT32 nCpsPalForce = 1;		// 1: recalcular todos los colores
void CpsGsColour(INT32 i, UINT32 rgb);

// Update CpsPal with the new palette at pNewPal (length 0xc00 bytes)
// PS2: solo se recalculan los colores que han cambiado, y con una tabla en vez de divisiones
INT32 CpsPalUpdate(UINT8* pNewPal)
{
	static UINT8 lut[16][16];
	static INT32 nLastCtrl = -1;
	UINT16 *ps = (UINT16*)CpsPalSrc, *pn = (UINT16*)pNewPal;
	INT32 nCtrl = CpsReg[nCpsPalCtrlReg];
	INT32 all = nCpsPalForce || nCtrl != nLastCtrl;

	if (!lut[15][15]) for (INT32 b = 0; b < 16; b++) for (INT32 c = 0; c < 16; c++) lut[b][c] = c * 0x11 * (0x0f + (b << 1)) / 0x2d;
	nLastCtrl = nCtrl;
	nCpsPalForce = 0;

	INT32 src = 0;
	for (INT32 nPage = 0; nPage < 6; nPage++) {
		if (BIT(nCtrl, nPage)) {
			for (INT32 Offset = 0; Offset < 0x200; ++Offset, src++) {
				UINT16 raw = pn[src];
				if (raw == ps[src] && !all) continue;
				INT32 Palette = BURN_ENDIAN_SWAP_INT16(raw);
				const UINT8 *l = lut[(Palette >> 12) & 15];
				INT32 r = l[(Palette >> 8) & 15], g = l[(Palette >> 4) & 15], b = l[Palette & 15];
				CpsPal[(0x200 * nPage) + (Offset ^ 15)] = BurnHighCol(r, g, b, 0);
				CpsGsColour((0x200 * nPage) + (Offset ^ 15), (r << 16) | (g << 8) | b);
			}
		} else {
			if (src) src += 0x200;
		}
	}
	memcpy(ps, pn, 0xc00 * sizeof(UINT16));

	return 0;
}
