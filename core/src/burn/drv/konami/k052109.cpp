// license:BSD-3-Clause
// copyright-holders:Fabio Priuli,Acho A. Tang, R. Belmont

// K052109

#include "tiles_generic.h"
#include "konamiic.h"

static UINT8 *K052109Ram = NULL;

typedef void (*K052109_Callback)(INT32 Layer, INT32 Bank, INT32 *Code, INT32 *Colour, INT32 *xFlip, INT32 *Priority);
static K052109_Callback K052109Callback;
static INT32 K052109ScrollX[3];
static INT32 K052109ScrollY[3];
static UINT8 K052109ScrollCtrl;
static UINT8 K052109CharRomBank[4];
static UINT8 K052109CharRomBank2[4];
INT32 K052109RMRDLine;
static UINT8 K052109RomSubBank;
static UINT32 K052109RomMask;
static UINT8 *K052109Rom;
static UINT32 K052109RomExpMask;
static UINT8 *K052109RomExp;
#ifdef BUILD_PS2
#include "ps2_gfxinplace.h"
#include "ps2_gslist.h"
static PS2GfxLayout *K052109RawLayout = NULL;	// ROM original reconstruida desde la expandida
static INT32 K052109RawNum = 0;
void K052109SetRawFromExpanded(PS2GfxLayout *l, INT32 num) { K052109RawLayout = l; K052109RawNum = num; K052109Rom = NULL; }
#endif

static INT32 K052109FlipEnable;
INT32 K052109_irq_enabled;

static INT32 K052109ScrollXOff[3];
static INT32 K052109ScrollYOff[3];

static INT32 K052109EnableRows[3];
static INT32 K052109EnableLine[3];
static INT32 K052109ScrollRows[3][256];
static INT32 K052109EnableCols[3];
static INT32 K052109ScrollCols[3][64];

static INT32 has_extra_video_ram = 0; // xmen kludge

static void update_scroll_one(INT32 nLayer, INT32 control, INT32 ram_offset)
{
	K052109EnableLine[nLayer] = 0;
	K052109EnableRows[nLayer] = 1;
	K052109EnableCols[nLayer] = 1;

	UINT8 *sourceram = K052109Ram + ram_offset;

	if ((control & 0x03) == 0x02 || (control & 0x03) == 0x03)
	{
		K052109EnableLine[nLayer] = 1;

		K052109EnableRows[nLayer] = 256;

		INT32 andval = ((control & 0x03) == 0x02) ? 0xfff8 : 0xffff;
		UINT8 *scrollram = &sourceram[0x1a00];
		INT32 yscroll = sourceram[0x180c];

		for (INT32 offs = 0; offs < 256; offs++)
		{
			INT32 xscroll = scrollram[2 * (offs & andval) + 0] + 256 * scrollram[2 * (offs & andval) + 1];
			K052109ScrollRows[nLayer][(offs + yscroll)&0xff] = xscroll - 6;
		}

		K052109EnableCols[nLayer] = 1;
		K052109ScrollCols[nLayer][0] = yscroll;
	}
	else if ((control & 0x04) == 0x04)
	{
	//	K052109EnableLine[nLayer] = 1;

		UINT8 *scrollram = &sourceram[0x1800];
		INT32 xscroll = (sourceram[0x1a00] + 256 * sourceram[0x1a01]) - 6;

		K052109EnableCols[nLayer] = 64;
		for (INT32 offs = 0; offs < 512/8; offs++)
		{
			K052109ScrollCols[nLayer][(((offs*8)+xscroll)&0x1f8)/8] = scrollram[offs];
		}

		K052109EnableRows[nLayer] = 1;
		K052109ScrollRows[nLayer][0] = K052109ScrollX[nLayer] = xscroll;
	}
	else
	{
		K052109EnableRows[nLayer] = K052109EnableCols[nLayer] = 1;
		K052109ScrollX[nLayer] = (sourceram[0x1a00] + 256 * sourceram[0x1a01]) - 6;
		K052109ScrollY[nLayer] = sourceram[0x180c];
	}
}

void K052109UpdateScroll()
{
	update_scroll_one(1, K052109ScrollCtrl >> 0, 0x0000);
	update_scroll_one(2, K052109ScrollCtrl >> 3, 0x2000);
#if defined(BUILD_PS2)
	KonamiGsFrame();
#endif
}

void K052109AdjustScroll(INT32 x, INT32 y)
{
	for (INT32 i = 0; i < 3; i++) {
		K052109ScrollXOff[i] = x;
		K052109ScrollYOff[i] = y;
	}
}

extern INT32 konami_priority_used;

// Banderas por casilla: bit0 = totalmente transparente, bit1 = sin transparencias.
// Se calculan la primera vez que se dibuja (los graficos ya estan decodificados).
static UINT8 *K052109TileFlags = NULL;

static void K052109BuildTileFlags()
{
	INT32 n = K052109RomExpMask + 1;
	K052109TileFlags = (UINT8*)BurnMalloc(n);
	for (INT32 t = 0; t < n; t++) {
		UINT8 *g = K052109RomExp + t * 0x40;
		INT32 zeros = 0;
		for (INT32 i = 0; i < 0x40; i++) if (g[i] == 0) zeros++;
		K052109TileFlags[t] = (zeros == 0x40 ? 1 : 0) | (zeros == 0 ? 2 : 0);
	}
}

#if defined(BUILD_PS2)
// Lista para el GS con desplazamiento por lineas: las lineas seguidas que
// tienen el mismo desplazamiento (y no cambian de fila de casillas) forman una
// franja, y cada casilla de la franja es un solo cuadrado con esas filas.
static void K052109ListLineScroll(INT32 nLayer, INT32 Flags)
{
	INT32 Category = Flags & 0xff;
	INT32 Opaque = (Flags >> 16) & 1;
	INT32 ram_offset = nLayer * 0x800;
	INT32 rowdiv = 256 / K052109EnableRows[nLayer];
	if (K052109TileFlags == NULL) K052109BuildTileFlags();

	INT32 y = 0;
	while (y < nScreenHeight) {
		INT32 yy = (y + (K052109ScrollCols[nLayer][0] + K052109ScrollYOff[nLayer] + 16)) & 0xff;
		INT32 sxs = K052109ScrollRows[nLayer][yy / rowdiv];
		INT32 n = 1;
		while (y + n < nScreenHeight) {
			INT32 yy2 = (yy + n) & 0xff;
			if ((yy2 & 7) == 0) break;	// otra fila de casillas
			if (K052109ScrollRows[nLayer][yy2 / rowdiv] != sxs) break;
			n++;
		}
		INT32 r0 = yy & 7;
		INT32 xx0 = (sxs + K052109ScrollXOff[nLayer] + 104) & 0x1ff;
		for (INT32 c = 0; c <= (nScreenWidth >> 3) + 1; c++) {
			INT32 xx = (xx0 + c * 8) & 0x1ff;
			INT32 x = c * 8 - (xx0 & 7);
			if (x >= nScreenWidth) break;
			INT32 TileIndex = (xx >> 3) + ((yy >> 3) * 64);

			INT32 Colour = K052109Ram[TileIndex + ram_offset];
			INT32 Code = K052109Ram[TileIndex + 0x2000 + ram_offset] + (K052109Ram[TileIndex + 0x4000 + ram_offset] << 8);
			INT32 Bank = K052109CharRomBank[(Colour & 0x0c) >> 2];
			if (has_extra_video_ram) Bank = (Colour & 0x0c) >> 2;
			Colour = (Colour & 0xf3) | ((Bank & 0x03) << 2);
			Bank >>= 2;
			INT32 yFlip = Colour & 0x02;
			INT32 xFlip = 0, Prio = 0;
			K052109Callback(nLayer, Bank, &Code, &Colour, &xFlip, &Prio);
			if (Prio != Category && Category) continue;
			if (xFlip && !(K052109FlipEnable & 1)) xFlip = 0;
			if (yFlip && !(K052109FlipEnable & 2)) yFlip = 0;

			INT32 tile = Code & K052109RomExpMask;
			UINT8 tflags = K052109TileFlags[tile];
			if (!Opaque && (tflags & 1)) continue;
			INT32 fl = (xFlip ? PS2GS_FLIPX : 0) | ((Opaque || (tflags & 2)) ? PS2GS_VAR_OPAQUE : PS2GS_VAR_NORMAL);
			// filas r0..r0+n-1 de la casilla (con volteo vertical, las de abajo)
			if (yFlip) PS2GsAddRows(0, tile, Colour, x, y, 8 - r0 - n, n, fl | PS2GS_FLIPY);
			else PS2GsAddRows(0, tile, Colour, x, y, r0, n, fl);
		}
		y += n;
	}
}
#endif

void K052109RenderLayerLineScroll(INT32 nLayer, INT32 Flags, INT32 Priority)
{
#if defined(BUILD_PS2)
	if (PS2GsListing()) { K052109ListLineScroll(nLayer, Flags); return; }
#endif
	INT32 Category = Flags & 0xff;
	INT32 Opaque = (Flags >> 16) & 1;

	UINT32 *dst = konami_bitmap32;
	UINT8 *pdst = konami_priority_bitmap;

	INT32 ram_offset = nLayer * 0x800;

	INT32 rowdiv = 256 / K052109EnableRows[nLayer];

	for (INT32 y = 0; y < nScreenHeight; y++)
	{
		for (INT32 x = 0; x < nScreenWidth + 8; x+=8)
		{
			INT32 yy = (y + (K052109ScrollCols[nLayer][0] + K052109ScrollYOff[nLayer] + 16)) & 0xff;
			INT32 xx = (x + (K052109ScrollRows[nLayer][yy/rowdiv] + K052109ScrollXOff[nLayer] + 104)) & 0x1ff;

			INT32 TileIndex = (xx/8) + ((yy/8)*64);

			INT32 Colour = K052109Ram[TileIndex + ram_offset];
			INT32 Code = K052109Ram[TileIndex + 0x2000 + ram_offset] + (K052109Ram[TileIndex + 0x4000 + ram_offset] << 8);

			INT32 Bank = K052109CharRomBank[(Colour & 0x0c) >> 2];
			if (has_extra_video_ram) Bank = (Colour & 0x0c) >> 2;	// kludge for X-Men

			Colour = (Colour & 0xf3) | ((Bank & 0x03) << 2);
			Bank >>= 2;

			INT32 yFlip = Colour & 0x02;
			INT32 xFlip = 0;
			INT32 Prio = 0;

			K052109Callback(nLayer, Bank, &Code, &Colour, &xFlip, &Prio);

			if (Prio != Category && Category) continue;

			if (xFlip && !(K052109FlipEnable & 1)) xFlip = 0;
			if (yFlip && !(K052109FlipEnable & 2)) yFlip = 0;

			UINT8 *src = K052109RomExp + ((Code & K052109RomExpMask) * 0x40) + ((yFlip ? (~yy & 7) : (yy & 7)) * 8);
			UINT32 *pal = konami_palette32 + (Colour * 16);

			if (xFlip) xFlip = 0x07;

			INT32 xv = xx & 0x07;

			for (INT32 dx = 0; dx < 8; dx++)
			{
				if ((x+dx-xv) < 0 || (x+dx-xv) >= nScreenWidth) continue;

				INT32 pxl = src[dx^xFlip];
				if (!Opaque && !pxl) continue;

				dst[x+dx-xv] = pal[pxl];
				pdst[x+dx-xv] = Priority;
			}
		}

		pdst += nScreenWidth;
		dst += nScreenWidth;
	}
}

void K052109RenderLayer(INT32 nLayer, INT32 Flags, INT32 Priority)
{
	nLayer &= 0x03;

#if defined(BUILD_PS2)
	if (nKonamiGsAuto && PS2GsListing()) KonamiGsLayer((Flags & 0x100) ? (Flags & 0xff) : Priority);
#endif

	// Row and line scroll.
	if (K052109EnableLine[nLayer]) {
		K052109RenderLayerLineScroll(nLayer, Flags, Priority);
		return;
	}

	INT32 EnableCategory = Flags & 0x100;
	INT32 Category = Flags & 0xff;

	Priority = (EnableCategory) ? Category : Priority;

	if (K052109TileFlags == NULL) K052109BuildTileFlags();

	INT32 Opaque = (Flags >> 16) & 1;
	INT32 ram_offset = nLayer * 0x800;

	INT32 mx, my, Bank, Code, Colour, x, y, xFlip = 0, yFlip, TileIndex = 0;

#if defined(BUILD_PS2)
	// PS2: la posicion de cada casilla se calcula primero y las que caen fuera
	// de la pantalla (casi la mitad del mapa de 64x32) se saltan sin leer la
	// RAM ni llamar al callback del driver.
	INT32 scrollx = K052109ScrollX[nLayer] + K052109ScrollXOff[nLayer];
	INT32 sx = (scrollx + 104) & 0x1ff;
	INT32 colscroll = (K052109EnableCols[nLayer] == 64);
	INT32 sy0 = K052109ScrollYOff[nLayer] + K052109ScrollY[nLayer];

	// columnas visibles y su desplazamiento vertical (se recorre fila a fila:
	// las 8 lineas de una fila de casillas caben casi en la cache de datos)
	INT32 col_mx[64], col_x[64], col_sy[64], ncols = 0;
	for (mx = 0; mx < 64; mx++) {
		x = 8 * mx - sx;
		if (x < -7) x += 512;
		if (x >= nScreenWidth) continue;
		INT32 scrolly = colscroll ? (K052109ScrollYOff[nLayer] + K052109ScrollCols[nLayer][((mx*8)&0x1ff)/8]) : sy0;
		col_mx[ncols] = mx; col_x[ncols] = x; col_sy[ncols] = (scrolly + 16) & 0xff;
		ncols++;
	}

	// Los tres bytes de cada casilla estan a 0x2000 unos de otros: caen en el mismo
	// sitio de la cache de datos (8 KB, 2 vias) y se expulsaban entre si en cada
	// lectura. Se copia la fila entera (3 lineas de cache) y se lee de la copia.
	UINT8 rCol[64] __attribute__((aligned(64))), rLo[64], rHi[64];

	for (my = 0; my < 32; my++) {
		{
			const UINT8 *r = K052109Ram + ram_offset + (my << 6);
			memcpy(rCol, r, 64); memcpy(rLo, r + 0x2000, 64); memcpy(rHi, r + 0x4000, 64);
		}
		for (INT32 c = 0; c < ncols; c++) {
			mx = col_mx[c];
			x = col_x[c];
			y = 8 * my - col_sy[c];
			if (y < -7) y += 256;
			if (y >= nScreenHeight) continue;

			TileIndex = (my << 6) | mx;

			Colour = rCol[mx];
			Code = rLo[mx] + (rHi[mx] << 8);

			Bank = K052109CharRomBank[(Colour & 0x0c) >> 2];
			if (has_extra_video_ram) Bank = (Colour & 0x0c) >> 2;	// kludge for X-Men
		
			Colour = (Colour & 0xf3) | ((Bank & 0x03) << 2);
			Bank >>= 2;
			
			yFlip = Colour & 0x02;

			INT32 Prio = 0;
			xFlip = 0;

			K052109Callback(nLayer, Bank, &Code, &Colour, &xFlip, &Prio);

			if (Prio != Category && EnableCategory) continue;

			if (xFlip && !(K052109FlipEnable & 1)) xFlip = 0;
			if (yFlip && !(K052109FlipEnable & 2)) yFlip = 0;

#else
	for (my = 0; my < 32; my++) {
		for (mx = 0; mx < 64; mx++) {
			TileIndex = (my << 6) | mx;

			Colour = K052109Ram[TileIndex + ram_offset];
			Code = K052109Ram[TileIndex + 0x2000 + ram_offset] + (K052109Ram[TileIndex + 0x4000 + ram_offset] << 8);

			Bank = K052109CharRomBank[(Colour & 0x0c) >> 2];
			if (has_extra_video_ram) Bank = (Colour & 0x0c) >> 2;	// kludge for X-Men
		
			Colour = (Colour & 0xf3) | ((Bank & 0x03) << 2);
			Bank >>= 2;
			
			yFlip = Colour & 0x02;

			INT32 Prio = 0;

			K052109Callback(nLayer, Bank, &Code, &Colour, &xFlip, &Prio);

			if (Prio != Category && EnableCategory) continue;

			if (xFlip && !(K052109FlipEnable & 1)) xFlip = 0;
			if (yFlip && !(K052109FlipEnable & 2)) yFlip = 0;

			x = 8 * mx;
			y = 8 * my;

			INT32 scrollx = K052109ScrollX[nLayer] + K052109ScrollXOff[nLayer];
			INT32 scrolly = K052109ScrollYOff[nLayer];

			x -= (scrollx + 104) & 0x1ff;
			if (x < -7) x += 512;

			if (K052109EnableCols[nLayer] == 64) {
				scrolly += K052109ScrollCols[nLayer][((mx*8)&0x1ff)/8];
			} else {
				scrolly += K052109ScrollY[nLayer];
			}

			y -= (scrolly + 16) & 0xff;
			if (y < -7) y += 256;

			if (x >= nScreenWidth || y >= nScreenHeight) continue;
#endif

			{
				INT32 tile = Code & K052109RomExpMask;
				UINT8 tflags = K052109TileFlags[tile];
				if (!Opaque && (tflags & 1)) continue;		// casilla totalmente transparente
#if defined(BUILD_PS2)
				if (PS2GsListing()) {
					// la pinta el GS
					PS2GsAdd(0, tile, Colour, x, y, 8, 8, (xFlip ? PS2GS_FLIPX : 0) | (yFlip ? PS2GS_FLIPY : 0) |
					         ((Opaque || (tflags & 2)) ? PS2GS_VAR_OPAQUE : PS2GS_VAR_NORMAL));
					continue;
				}
#endif

				UINT8 *gfx = K052109RomExp + tile * 0x40;
				UINT32 *pal = konami_palette32 + (Colour * 16);

				INT32 flip = 0;
				if (xFlip) flip |= 0x07;
				if (yFlip) flip |= 0x38;

				if (x >= 0 && y >= 0 && x <= nScreenWidth - 8 && y <= nScreenHeight - 8)
				{
					// Caso rapido: la casilla entera cae dentro de la pantalla
					UINT32 *dst = konami_bitmap32 + y * nScreenWidth + x;
					UINT8 *pri = konami_priority_bitmap + y * nScreenWidth + x;

					if (Opaque || (tflags & 2)) {
						for (INT32 yy = 0; yy < 8; yy++, dst += nScreenWidth, pri += nScreenWidth) {
							UINT8 *g = gfx + ((yy * 8) ^ (flip & 0x38));
							INT32 fx = flip & 7;
							dst[0] = pal[g[0 ^ fx]]; dst[1] = pal[g[1 ^ fx]];
							dst[2] = pal[g[2 ^ fx]]; dst[3] = pal[g[3 ^ fx]];
							dst[4] = pal[g[4 ^ fx]]; dst[5] = pal[g[5 ^ fx]];
							dst[6] = pal[g[6 ^ fx]]; dst[7] = pal[g[7 ^ fx]];
							if (konami_priority_used) memset(pri, Priority, 8);
						}
					} else {
						for (INT32 yy = 0; yy < 8; yy++, dst += nScreenWidth, pri += nScreenWidth) {
							UINT8 *g = gfx + ((yy * 8) ^ (flip & 0x38));
							INT32 fx = flip & 7;
							for (INT32 xx = 0; xx < 8; xx++) {
								INT32 pxl = g[xx ^ fx];
								if (pxl) { dst[xx] = pal[pxl]; if (konami_priority_used) pri[xx] = Priority; }
							}
						}
					}
					continue;
				}

				// Caso general (casilla en el borde): comprobacion por pixel
				UINT32 *dst = konami_bitmap32 + y * nScreenWidth + x;
				UINT8 *pri = konami_priority_bitmap + y * nScreenWidth + x;
				INT32 trans = (Opaque) ? 0xffff : 0;

				for (INT32 yy = 0; yy < 8; yy++, y++)
				{
					if (y >= 0 && y < nScreenHeight)
					{
						for (INT32 xx = 0; xx < 8; xx++)
						{
							if ((x+xx) >= 0 && (x+xx) < nScreenWidth)
							{
								INT32 pxl = gfx[((yy*8)+xx)^flip];
	
								if (pxl != trans)
								{
									dst[xx] = pal[pxl];
									pri[xx] = Priority;
								}
							}
						}
					}

					dst += nScreenWidth;
					pri += nScreenWidth;
				}
			}
		}
	}
}

UINT8 K052109Read(UINT32 Offset)
{
	if (Offset > 0x5fff) return 0;

	if (K052109RMRDLine) {
		INT32 Flags = 0;
		INT32 Code = (Offset & 0x1fff) >> 5;
		INT32 Colour = K052109RomSubBank;
		INT32 Bank  =  K052109CharRomBank[(Colour & 0x0c) >> 2] >> 2;
		    Bank |= (K052109CharRomBank2[(Colour & 0x0c) >> 2] >> 2);

		if (has_extra_video_ram)
			Code |= Colour << 8;	/* kludge for X-Men */
		else
			K052109Callback(0, Bank, &Code, &Colour, &Flags, &Flags /*actually priority*/);

		INT32 Addr = (Code << 5) + (Offset & 0x1f);
		Addr &= K052109RomMask;

#ifdef BUILD_PS2
		if (!K052109Rom && K052109RawLayout) return PS2GfxReadRaw(K052109RawLayout, K052109RomExp, K052109RawNum, Addr);
#endif
		return K052109Rom[Addr];
	}

	return K052109Ram[Offset];
}

void K052109Write(UINT32 Offset, UINT8 Data)
{
	if (Offset > 0x5fff) return;

	K052109Ram[Offset] = Data;

	if (Offset >= 0x4000) has_extra_video_ram = 1;  /* kludge for X-Men */

	if ((Offset & 0x1fff) >= 0x1800) {
		switch (Offset) {
			case 0x1c80: {
				K052109ScrollCtrl = Data;
				return;
			}

			case 0x1d00: {
				K052109_irq_enabled = Data & 0x04;
				return;
			}

			case 0x1d80: {
				K052109CharRomBank[0] = Data & 0x0f;
				K052109CharRomBank[1] = (Data >> 4) & 0x0f;
				return;
			}
			
			case 0x1e00: // Normal..
			case 0x3e00: // Suprise Attack
			{
				K052109RomSubBank = Data;
				return;
			}
			
			case 0x1e80: {
				// flip
				K052109FlipEnable = ((Data & 0x06) >> 1);
				return;
			}
			
			case 0x1f00: {
				K052109CharRomBank[2] = Data & 0x0f;
				K052109CharRomBank[3] = (Data >> 4) & 0x0f;
				return;
			}

			case 0x3d80: // Surprise Attack (rom test)
			{
//				K052109CharRomBank2[0];
//				K052109CharRomBank2[1];
				return;
			}

			case 0x3f00: // Surprise Attack (rom test)
			{
//				K052109CharRomBank2[2];
//				K052109CharRomBank2[3];
				return;
			}

			case 0x180c:
			case 0x180d:
			case 0x1a00:
			case 0x1a01:
			case 0x380c:
			case 0x380d:
			case 0x3a00:
			case 0x3a01: {
				// Scroll Writes
				return;
			}
			
			case 0x1c00: {
				//???
				return;
			}
		}
	}
}

void K052109SetCallback(void (*Callback)(INT32 Layer, INT32 Bank, INT32 *Code, INT32 *Colour, INT32 *xFlip, INT32 *Priority))
{
	K052109Callback = Callback;
}

void K052109Reset()
{
	memset(K052109ScrollX, 0, 3 * sizeof(INT32));
	memset(K052109ScrollY, 0, 3 * sizeof(INT32));
	K052109ScrollCtrl = 0;
	memset(K052109CharRomBank, 0, 4);
	memset(K052109CharRomBank2,0, 4);
	K052109RMRDLine = 0;
	K052109RomSubBank = 0;
	K052109_irq_enabled = 0;
	memset (K052109Ram, 0, 0x6000);

	memset (K052109EnableRows, 0, 3 * sizeof(INT32));
	memset (K052109EnableLine, 0, 3 * sizeof(INT32));
	memset (K052109ScrollRows, 0, 256 * 3 * sizeof(INT32));
	memset (K052109EnableCols, 0, 3 * sizeof(INT32));
	memset (K052109ScrollCols, 0, 64 * 3 * sizeof(INT32));
}

void K052109GfxDecode(UINT8 *src, UINT8 *dst, INT32 nLen)
{
	INT32 Plane[4] = { STEP4(24, -8) };
	INT32 XOffs[8] = { STEP8(0, 1) };
	INT32 YOffs[8] = { STEP8(0, 32) };

	GfxDecode((nLen * 2) / (8 * 8), 4, 8, 8, Plane, XOffs, YOffs, 0x100, src, dst);
}

void K052109Init(UINT8 *pRomSrc, UINT8 *pRomSrcExp, UINT32 RomMask)
{
	K052109Ram = (UINT8*)BurnMalloc(0x6000);
	
	K052109RomMask = RomMask;
	K052109RomExpMask = (RomMask * 2) / (8 * 8);
	
	K052109Rom = pRomSrc;
	K052109RomExp = pRomSrcExp;
	
	KonamiIC_K052109InUse = 1;

	for (INT32 i = 0; i < 3; i++) {
		K052109ScrollXOff[i]=0;
		K052109ScrollYOff[i]=0;
	}

	KonamiAllocateBitmaps();

	has_extra_video_ram = 0;
#if defined(BUILD_PS2)
	KonamiGsTryAuto();
#endif
}

void K052109Exit()
{
	BurnFree(K052109Ram);
	BurnFree(K052109TileFlags);
	K052109TileFlags = NULL;
	
	K052109Callback = NULL;
	K052109RomMask = 0;
	K052109Rom = NULL;
#ifdef BUILD_PS2
	K052109RawLayout = NULL; K052109RawNum = 0;
#endif
	
	memset(K052109ScrollX, 0, sizeof(K052109ScrollX));
	memset(K052109ScrollY, 0, sizeof(K052109ScrollY));
	K052109ScrollCtrl = 0;
	memset(K052109CharRomBank, 0, 4);
	K052109RMRDLine = 0;
	K052109RomSubBank = 0;
	K052109FlipEnable = 0;
	K052109_irq_enabled = 0;

	has_extra_video_ram = 0;
}

void K052109Scan(INT32 nAction)
{
	struct BurnArea ba;
	
	if (nAction & ACB_MEMORY_RAM) {
		memset(&ba, 0, sizeof(ba));
		ba.Data	  = K052109Ram;
		ba.nLen	  = 0x6000;
		ba.szName = "K052109 Ram";
		BurnAcb(&ba);
	}

	if (nAction & ACB_DRIVER_DATA) {
		SCAN_VAR(K052109ScrollX[0]);
		SCAN_VAR(K052109ScrollX[1]);
		SCAN_VAR(K052109ScrollX[2]);
		SCAN_VAR(K052109ScrollY[0]);
		SCAN_VAR(K052109ScrollY[1]);
		SCAN_VAR(K052109ScrollY[2]);
		SCAN_VAR(K052109ScrollCtrl);
		SCAN_VAR(K052109ScrollCtrl);
		SCAN_VAR(K052109CharRomBank[0]);
		SCAN_VAR(K052109CharRomBank[1]);
		SCAN_VAR(K052109CharRomBank[2]);
		SCAN_VAR(K052109CharRomBank[3]);
		SCAN_VAR(K052109CharRomBank2[0]);
		SCAN_VAR(K052109CharRomBank2[1]);
		SCAN_VAR(K052109CharRomBank2[2]);
		SCAN_VAR(K052109CharRomBank2[3]);
		SCAN_VAR(K052109RMRDLine);
		SCAN_VAR(K052109RomSubBank);
		SCAN_VAR(K052109FlipEnable);
		SCAN_VAR(K052109_irq_enabled);
		SCAN_VAR(has_extra_video_ram);
	}
}

#if defined(BUILD_PS2)
void K052109PS2GsBank() { PS2GsSetBank(0, K052109RomExp, 8, 8, K052109RomExpMask + 1); }
#endif
