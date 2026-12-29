// Simulador minimo del GS para el banco de pruebas: interpreta los paquetes
// GIF que genera app2/gsrender.cpp (las mismas funciones compiladas en el PC)
// y pinta la imagen, para comprobar las etiquetas, las subidas de casillas,
// las paletas, las coordenadas de textura, el volteo, el zoom, la
// transparencia y la sombra sin tener la consola delante.
//
// La memoria de video se modela por "superficies" (direccion base + formato)
// sin el entrelazado real de la VRAM: gsrender siempre escribe y lee cada zona
// con la misma base, ancho y formato, que es lo que importa aqui.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <vector>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;

struct Surf { std::vector<u32> px; Surf() : px(2048 * 2048, 0) {} };
static std::map<u64, Surf> surfs;
static Surf &surf(u32 block, int psm) { return surfs[((u64)block << 8) | psm]; }

static u64 r_bitbltbuf, r_trxpos, r_trxreg;
static int xfer_x, xfer_y, xfer_left;
static u64 r_zbuf, r_prim, r_rgbaq, r_uv, r_frame, r_scissor, r_xyoff, r_test, r_alpha, r_tex0, r_texa, r_texclut;
static u16 clut[256];
static int nvert; static u64 vxyz[2], vuv[2];
int gssim_pixels = 0, gssim_errors = 0;

static void image_data(const u64 *q, int nqw)
{
	int dbp = (r_bitbltbuf >> 32) & 0x3fff, dpsm = (r_bitbltbuf >> 56) & 0x3f;
	int dsax = (r_trxpos >> 32) & 0x7ff, dsay = (r_trxpos >> 48) & 0x7ff;
	int rrw = r_trxreg & 0xfff;
	Surf &s = surf(dbp, dpsm);
	const u8 *b = (const u8 *)q;
	int nbytes = nqw * 16;
	auto put = [&](u32 v) {
		if (xfer_left <= 0) { gssim_errors++; return; }
		s.px[(dsay + xfer_y) * 2048 + dsax + xfer_x] = v;
		if (++xfer_x == rrw) { xfer_x = 0; xfer_y++; }
		xfer_left--;
	};
	if (dpsm == 0x14) for (int i = 0; i < nbytes; i++) { put(b[i] & 15); put(b[i] >> 4); }
	else if (dpsm == 0x13) for (int i = 0; i < nbytes; i++) put(b[i]);
	else if (dpsm == 0x02) for (int i = 0; i < nbytes; i += 2) put(b[i] | (b[i + 1] << 8));
	else if (dpsm == 0x00) for (int i = 0; i < nbytes; i += 4) put(*(const u32 *)(b + i));
	else gssim_errors++;
}

static void draw_sprite()
{
	int prim = r_prim & 7, tme = (r_prim >> 4) & 1, abe = (r_prim >> 6) & 1, fst = (r_prim >> 8) & 1, ctxt = (r_prim >> 9) & 1;
	if (prim != 6 || !ctxt) { gssim_errors++; return; }
	if (tme && !fst) { gssim_errors++; return; }
	int ofx = r_xyoff & 0xffffffff, ofy = r_xyoff >> 32;
	int X0 = (vxyz[0] & 0xffff) - ofx, Y0 = ((vxyz[0] >> 16) & 0xffff) - ofy;
	int X1 = (vxyz[1] & 0xffff) - ofx, Y1 = ((vxyz[1] >> 16) & 0xffff) - ofy;
	if ((X0 | Y0 | X1 | Y1) & 15) gssim_errors++;		// gsrender siempre usa pixeles enteros
	int x0 = X0 >> 4, y0 = Y0 >> 4, x1 = X1 >> 4, y1 = Y1 >> 4;
	int sx0 = r_scissor & 0x7ff, sx1 = (r_scissor >> 16) & 0x7ff, sy0 = (r_scissor >> 32) & 0x7ff, sy1 = (r_scissor >> 48) & 0x7ff;
	int fbp = r_frame & 0x1ff, fpsm = (r_frame >> 24) & 0x3f;
	Surf &fb = surf(fbp * 32, fpsm);
	int zte = (r_test >> 16) & 1, ztst = (r_test >> 17) & 3, zmsk = (r_zbuf >> 32) & 1;
	int zbp = r_zbuf & 0x1ff;
	if (!zte) gssim_errors++;		// ZTE=0 no se debe usar en la consola
	int zpsm = (r_zbuf >> 24) & 0xf, fpsm_ = (r_frame >> 24) & 0x3f;
	if ((fpsm_ < 2) != (zpsm < 2)) gssim_errors++;	/* combinacion que el GS real no admite */
	Surf &zb = surf(zbp * 32, 0x32);
	u32 vz = (u32)(vxyz[1] >> 32);
	int ate = r_test & 1, atst = (r_test >> 1) & 7, aref = (r_test >> 4) & 0xff;
	int tbp = r_tex0 & 0x3fff, tpsm = (r_tex0 >> 20) & 0x3f, tcc = (r_tex0 >> 34) & 1, tfx = (r_tex0 >> 35) & 3;
	int ta0 = r_texa & 0xff, aem = (r_texa >> 15) & 1, ta1 = (r_texa >> 32) & 0xff;
	int U0 = vuv[0] & 0x3fff, V0 = (vuv[0] >> 16) & 0x3fff, U1 = vuv[1] & 0x3fff, V1 = (vuv[1] >> 16) & 0x3fff;
	if (tme && ((tpsm != 0x14 && tpsm != 0x13 && tpsm != 0x02) || tfx != 1 || !tcc || aem)) gssim_errors++;
	if (abe && (r_alpha & 0xff) != 0x44) gssim_errors++;	// A=Cs B=Cd C=As D=Cd
	Surf *tex = tme ? &surf(tbp, tpsm) : NULL;
	for (int y = y0; y < y1; y++) {
		if (y < sy0 || y > sy1) continue;
		for (int x = x0; x < x1; x++) {
			if (x < sx0 || x > sx1) continue;
			u32 r, g, b, a;
			if (tme) {
				long long nu = (long long)U0 * (x1 - x0) + (long long)(U1 - U0) * (x - x0);
				long long nv = (long long)V0 * (y1 - y0) + (long long)(V1 - V0) * (y - y0);
				int tu = (int)(nu / ((x1 - x0) * 16)), tv = (int)(nv / ((y1 - y0) * 16));
				u32 idx = tex->px[tv * 2048 + tu];
				u16 c = (tpsm == 0x02) ? (u16)idx : clut[tpsm == 0x13 ? idx & 255 : idx & 15];
				r = (c & 31) << 3; g = ((c >> 5) & 31) << 3; b = ((c >> 10) & 31) << 3;
				a = (c & 0x8000) ? ta1 : ta0;
			} else {
				r = r_rgbaq & 0xff; g = (r_rgbaq >> 8) & 0xff; b = (r_rgbaq >> 16) & 0xff; a = (r_rgbaq >> 24) & 0xff;
			}
			if (ate) {
				int pass = 1;
				if (atst == 7) pass = (int)a != aref; else if (atst != 1) gssim_errors++;
				if (!pass) continue;
			}
			u32 &zz = zb.px[y * 2048 + x];
			if (ztst == 0) continue;
			if (ztst == 2 && !(vz >= zz)) continue;
			if (ztst == 3 && !(vz > zz)) continue;
			if (!zmsk) zz = vz;
			u32 &d = fb.px[y * 2048 + x];
			if (abe) {
				int dc[3] = { (int)(d & 0xff), (int)((d >> 8) & 0xff), (int)((d >> 16) & 0xff) }, sc[3] = { (int)r, (int)g, (int)b };
				u32 o = 0;
				for (int k = 0; k < 3; k++) {
					int v = (((sc[k] - dc[k]) * (int)a) >> 7) + dc[k];
					if (v < 0) v = 0; if (v > 255) v = 255;
					o |= (u32)v << (8 * k);
				}
				d = o | (a << 24);
			} else d = r | (g << 8) | (b << 16) | (a << 24);
			gssim_pixels++;
		}
	}
}

static void write_reg(int reg, u64 v)
{
	switch (reg) {
		case 0x00: r_prim = v; nvert = 0; break;
		case 0x01: r_rgbaq = v; break;
		case 0x03: r_uv = v; break;
		case 0x05:
			vxyz[nvert] = v; vuv[nvert] = r_uv; nvert++;
			if (nvert == 2) { draw_sprite(); nvert = 0; }
			break;
		case 0x07:
			r_tex0 = v;
			if (((v >> 61) & 7) == 1) {		// cargar la CLUT
				int cbp = (v >> 37) & 0x3fff, cpsm = (v >> 51) & 0xf, csm = (v >> 55) & 1;
				if (cpsm != 2 || csm != 1) { gssim_errors++; break; }
				int cbw = r_texclut & 0x3f, cou = (r_texclut >> 6) & 0x3f, cov = (r_texclut >> 12) & 0x3ff;
				if (cbw != 4) gssim_errors++;
				Surf &cs = surf(cbp, 0x02);
				if (((v >> 20) & 0x3f) == 0x13 && cou) gssim_errors++;
				for (int i = 0; i < (((v >> 20) & 0x3f) == 0x13 ? 256 : 16); i++) clut[i] = (u16)cs.px[cov * 2048 + cou * 16 + i];
			}
			break;
		case 0x19: r_xyoff = v; break;
		case 0x1c: r_texclut = v; break;
		case 0x3b: r_texa = v; break;
		case 0x41: r_scissor = v; break;
		case 0x43: r_alpha = v; break;
		case 0x48: r_test = v; break;
		case 0x4d: r_frame = v; break;
		case 0x4f: r_zbuf = v; break;
		case 0x50: r_bitbltbuf = v; break;
		case 0x51: r_trxpos = v; break;
		case 0x52: r_trxreg = v; break;
		case 0x53: xfer_x = xfer_y = 0; xfer_left = (int)(r_trxreg & 0xfff) * (int)((r_trxreg >> 32) & 0xfff); break;
		default: break;		// registros que no afectan a esta prueba
	}
}

void gsr_native_dma(void *data, int qwc)
{
	const u64 *q = (const u64 *)data, *end = q + qwc * 2;
	while (q < end) {
		u64 t0 = q[0], regs = q[1];
		q += 2;
		int nloop = t0 & 0x7fff, flg = (t0 >> 58) & 3, nreg = (t0 >> 60) & 15;
		if (nreg == 0) nreg = 16;
		if (flg == 0) {				// PACKED (solo A+D)
			for (int i = 0; i < nloop; i++)
				for (int r = 0; r < nreg; r++) {
					int rd = (regs >> (4 * r)) & 15;
					if (rd != 0xe) { gssim_errors++; }
					else write_reg(q[1] & 0xff, q[0]);
					q += 2;
				}
		} else if (flg == 1) {		// REGLIST
			const u64 *w = q;
			for (int i = 0; i < nloop; i++)
				for (int r = 0; r < nreg; r++) write_reg((regs >> (4 * r)) & 15, *w++);
			int n64 = nloop * nreg;
			q += ((n64 + 1) / 2) * 2;
		} else if (flg == 2) {		// IMAGE
			image_data(q, nloop);
			q += nloop * 2;
		} else gssim_errors++;
	}
	if (q != end) gssim_errors++;
}

// imagen que ha quedado en la RT (CT32) -> 0x00RRGGBB
void gssim_read_rt(u32 rt_block, int w, int h, u32 *out)
{
	Surf &s = surf(rt_block, 0);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			u32 c = s.px[y * 2048 + x];
			out[y * w + x] = ((c & 0xff) << 16) | (c & 0xff00) | ((c >> 16) & 0xff);
		}
}
