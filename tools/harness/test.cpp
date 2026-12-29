#include <malloc.h>
// Banco de pruebas nativo (x86 32 bits) del mismo nucleo que se compila para PS2.
// Uso: fbatest <juego> <carpeta_con_roms_descomprimidas> [frames]
#include "burnint.h"
#include "m68000_intf.h"
#include "z80_intf.h"
#include "ps2_gslist.h"
#ifdef GSR_NATIVE
#include "gsKit.h"
#include "gsrender.h"
void gssim_read_rt(u32 rt_block, int w, int h, u32 *out);
extern int gssim_pixels, gssim_errors;
#endif
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <signal.h>
#include <unistd.h>

TCHAR szAppEEPROMPath[MAX_PATH] = "/tmp/";
TCHAR szAppHiscorePath[MAX_PATH] = "/tmp/";
TCHAR szAppSamplesPath[MAX_PATH] = "/tmp/";
TCHAR szAppBlendPath[MAX_PATH] = "/tmp/";
bool bDoIpsPatch = false;
void IpsApplyPatches(UINT8*, char*) {}
void Reinitialise() {}
char* TCHARToANSI(const TCHAR* s, char* o, INT32 n) { if (o) { strncpy(o, s, n); return o; } return (char*)s; }
INT32 ZipLoadOneFile(char*, const char*, void**, INT32*) { return 1; }
void (*BurnTrace)(const char*) = NULL;

static unsigned int crc_table[256];
static void crc_init() { for (unsigned i = 0; i < 256; i++) { unsigned c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >> 1) : c >> 1; crc_table[i] = c; } }
static unsigned crc32b(const unsigned char* p, size_t n) { unsigned c = 0xffffffff; while (n--) c = crc_table[(c ^ *p++) & 0xff] ^ (c >> 8); return c ^ 0xffffffff; }

struct file_t { char path[512]; char name[128]; unsigned crc; long size; };
static file_t files[512]; static int nfiles = 0;

static void scan(const char* dir) {
	DIR* d = opendir(dir); struct dirent* e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		file_t& f = files[nfiles];
		snprintf(f.path, sizeof f.path, "%s/%s", dir, e->d_name);
		strncpy(f.name, e->d_name, 127);
		FILE* fp = fopen(f.path, "rb"); if (!fp) continue;
		fseek(fp, 0, SEEK_END); f.size = ftell(fp); fseek(fp, 0, SEEK_SET);
		unsigned char* b = (unsigned char*)malloc(f.size); fread(b, 1, f.size, fp); fclose(fp);
		f.crc = crc32b(b, f.size); free(b); nfiles++;
	}
	closedir(d);
}

static INT32 LoadRom(UINT8* Dest, INT32* pnWrote, INT32 i) {
	BurnRomInfo ri; memset(&ri, 0, sizeof ri); BurnDrvGetRomInfo(&ri, i);
	char* rn = NULL; BurnDrvGetRomName(&rn, i, 0);
	file_t* f = NULL;
	for (int k = 0; k < nfiles && !f; k++) if (files[k].crc == ri.nCrc) f = &files[k];
	for (int k = 0; k < nfiles && !f; k++) if (rn && !strcasecmp(files[k].name, rn)) f = &files[k];
	if (!f) {
		if (getenv("FAKE")) { /* ROM falsa: se rellena con un patron para probar el codigo del nucleo sin la ROM real */
			if (getenv("ROADSYN") && (ri.nType & 0xff) == 10) {	/* tramos largos, como una carretera */
				unsigned r = i * 7919 + 1, n = 0; UINT8 v = 0; for (unsigned k = 0; k < ri.nLen; k++) { if (n == 0) { r = r * 1103515245 + 12345; n = 1 + ((r >> 16) & 15); v = ((r >> 24) & 3) == 0 ? (r >> 20) & 0xff : ((r >> 25) & 1) ? 0xff : 0; } Dest[k] = v; n--; } }
			else if (getenv("ROADSYN")) { unsigned r = i * 7919 + 1; for (unsigned k = 0; k < ri.nLen; k++) { r = r * 1103515245 + 12345; Dest[k] = (r >> 16) & 0xff; } }
			else if (getenv("SYNTH")) { /* graficos al azar con muchos pixeles transparentes; algunas zonas vacias */
				unsigned r = i * 7919 + 1; for (unsigned k = 0; k < ri.nLen; k++) { r = r * 1103515245 + 12345; unsigned z = (k >> 7) * 2654435761u; Dest[k] = ((z >> 28) < 3) ? 0 : ((r >> 16) & (r >> 22)) & 0xff; } }
			else for (unsigned k = 0; k < ri.nLen; k++) Dest[k] = (k * 37 + i) & 0xff;
			if (pnWrote) *pnWrote = ri.nLen; return 0; }
		printf("  falta ROM %d %s %08x\n", i, rn ? rn : "?", ri.nCrc); return 1; }
	FILE* fp = fopen(f->path, "rb"); int n = fread(Dest, 1, ri.nLen ? ri.nLen : f->size, fp); fclose(fp);
	if (pnWrote) *pnWrote = n;
	return 0;
}

extern UINT32 *pBurnPS2Direct32; extern INT32 nBurnPS2DirectW, nBurnPS2DirectH;
static unsigned syn_r; static unsigned srnd() { syn_r = syn_r * 1103515245 + 12345; return syn_r >> 8; }
static INT32 __cdecl syn_acb(struct BurnArea *ba) {	/* llena de datos al azar toda la RAM de la placa */
	if (ba->nLen >= 0x100 && ba->Data) for (unsigned i = 0; i < ba->nLen; i++) ((UINT8*)ba->Data)[i] = srnd();
	if (getenv("SYNSTR") && ba->nLen > 0x2000 && ba->Data) { unsigned o, c, st, m; sscanf(getenv("SYNSTR"), "%x:%x:%x:%x", &o, &c, &st, &m); for (unsigned i = 0; i < c && o + i * st < ba->nLen; i++) ((UINT8*)ba->Data)[o + i * st] &= m; }
	if (getenv("SYNSTR2") && ba->nLen > 0x2000 && ba->Data) { unsigned o, c, st, m; sscanf(getenv("SYNSTR2"), "%x:%x:%x:%x", &o, &c, &st, &m); for (unsigned i = 0; i < c && o + i * st < ba->nLen; i++) ((UINT8*)ba->Data)[o + i * st] &= m; }
	if (getenv("SYNAND") && ba->nLen > 0x2000 && ba->Data) { const char *e = getenv("SYNAND"); unsigned o, m; while (sscanf(e, "%x:%x", &o, &m) == 2) { if (o < ba->nLen) ((UINT8*)ba->Data)[o] &= m; e = strchr(e, ','); if (!e) break; e++; } }
	if (ba->nLen == 0x400 && ba->Data) for (unsigned i = 0; i < 0x400; i++) { UINT8 *q = (UINT8*)ba->Data + i;
		if (getenv("NOSH") && (i & 7) == 3) *q &= 0x7f;
		if (getenv("NOZ") && ((i & 7) == 4 || (i & 7) == 6)) *q &= 3; }
	return 0; }
extern void K052109Write(UINT32 Offset, UINT8 Data); extern UINT32 KonamiIC_K052109InUse; extern void K053251Write(INT32 offset, INT32 data);
extern INT32 nKonamiGsAuto; extern UINT8 nBurnLayer, nSpriteEnable;
static UINT32 HighCol(INT32 r, INT32 g, INT32 b, INT32) { return 0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3); }

#include <map>
static std::map<unsigned, long> g_hist[2]; static long g_hist_n[2];
void PcHist(int cpu, unsigned pc, int cyc) { static int on = -1; if (on < 0) on = getenv("PCHIST") != 0; if (on) { g_hist[cpu][pc]++; g_hist_n[cpu]++; } }
static unsigned int dw(unsigned int a) { return SekReadWord(a); }
static unsigned int dl(unsigned int a) { return SekReadLong(a); }
int g_trace_malloc;
extern "C" int c68k_idle_on; extern "C" unsigned int c68k_idle_hits, c68k_idle_cycles; extern unsigned int z80_idle_cycles; extern int z80_idle_on; extern unsigned int z80_idle_hits;
extern "C" { unsigned int (*SekDbgFetchWordDisassembler)(unsigned int) = dw; unsigned int (*SekDbgFetchLongDisassembler)(unsigned int) = dl; }
static void PcHistDump() {
	if (!getenv("PCHIST")) return;
	for (int c = 0; c < 2; c++) {
		std::multimap<long, unsigned> r;
		for (std::map<unsigned,long>::iterator it = g_hist[c].begin(); it != g_hist[c].end(); ++it) r.insert(std::make_pair(it->second, it->first));
		printf("%s: %ld muestras, %d PCs distintos\n", c ? "Z80" : "68000", g_hist_n[c], (int)g_hist[c].size());
		int k = 0;
		for (std::multimap<long, unsigned>::reverse_iterator it = r.rbegin(); it != r.rend() && k < 12; ++it, k++)
			printf("   PC %06x  %5.1f%%\n", it->second, 100.0 * it->first / g_hist_n[c]);
	}
}
#include <stdarg.h>
#include "tiles_generic.h"
#include "ps2_gfxinplace.h"
static INT32 __cdecl myprintf(INT32, TCHAR* f, ...) { va_list ap; va_start(ap, f); vprintf(f, ap); va_end(ap); return 0; }
extern INT32 nBurnPS2SpeedHacks;
extern INT32 nTmntPS2Interleave;
extern INT32 bSekC68KEnabled;
static double now() { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec / 1e9; }
static volatile int cur_frame = -1;
static void on_alarm(int) { printf("!! ATASCADO en el frame %d\n", cur_frame); fflush(stdout); _exit(2); }

static INT32 PO[4] = { 24, 16, 8, 0 };
static INT32 TX[8] = { 0,1,2,3,4,5,6,7 }, TY[8] = { 0,32,64,96,128,160,192,224 };
static INT32 SX[16] = { 0,1,2,3,4,5,6,7,256,257,258,259,260,261,262,263 };
static INT32 SY[16] = { 0,32,64,96,128,160,192,224,512,544,576,608,640,672,704,736 };
static int gfxtest(PS2GfxLayout *l, int len, const char *name) {
	UINT8 *rom = (UINT8*)malloc(len); for (int i = 0; i < len; i++) rom[i] = rand();
	int num = len / (l->mod / 8), esz = num * l->xs * l->ys;
	UINT8 *ref = (UINT8*)malloc(esz); GfxDecode(num, l->planes, l->xs, l->ys, l->po, l->xo, l->yo, l->mod, rom, ref);
	UINT8 *buf = (UINT8*)malloc(esz); memcpy(PS2GfxRawArea(l, num, buf), rom, len); PS2GfxDecodeInPlace(l, num, buf);
	int diff = 0; for (int i = 0; i < esz; i++) diff += ref[i] != buf[i];
	int bad = 0; for (int a = 0; a < len; a++) bad += PS2GfxReadRaw(l, buf, num, a) != rom[a];
	printf("%s: %d piezas, expansion distinta en %d bytes, lectura reconstruida erronea en %d de %d bytes\n", name, num, diff, bad, len);
	return diff + bad;
}

int main(int argc, char** argv) {
	if (getenv("GFXTEST")) {
	PS2GfxLayout t = { 4, 8, 8, PO, TX, TY, 0x100, NULL }, s = { 4, 16, 16, PO, SX, SY, 0x400, NULL };
	return gfxtest(&t, 0x100000, "tiles K052109 (1 MB)") + gfxtest(&s, 0x400000, "sprites K053245 (4 MB)");
}

	if (argc < 3) { printf("uso: %s juego carpeta [frames]\n", argv[0]); return 1; }
	int nframes = argc > 3 ? atoi(argv[3]) : 600;
	crc_init(); scan(argv[2]);
	bprintf = myprintf;
	{ extern INT32 nPS2InterleaveMax; if (getenv("ILMAX")) nPS2InterleaveMax = atoi(getenv("ILMAX")); }
	if (getenv("HACKS")) nBurnPS2SpeedHacks = atoi(getenv("HACKS"));
	if (getenv("INTERLEAVE")) nTmntPS2Interleave = atoi(getenv("INTERLEAVE"));
	{ extern INT32 nPS2SndBatch; if (getenv("SNDBATCH")) nPS2SndBatch = atoi(getenv("SNDBATCH")); }
	if (getenv("C68K")) bSekC68KEnabled = atoi(getenv("C68K"));
	if (getenv("IDLE")) { int v = atoi(getenv("IDLE")); c68k_idle_on = v & 1; z80_idle_on = (v >> 1) & 1; extern int ps2cpu_idle_on; ps2cpu_idle_on = (v >> 2) & 1; }
	BurnLibInit();
	unsigned drv = ~0u;
	for (unsigned i = 0; i < nBurnDrvCount; i++) { nBurnDrvActive = i; if (!strcmp(BurnDrvGetTextA(DRV_NAME), argv[1])) { drv = i; break; } }
	if (drv == ~0u) { printf("driver no encontrado\n"); return 1; }
	nBurnDrvActive = drv;
	int w, h; BurnDrvGetVisibleSize(&w, &h);
	int vert = BurnDrvGetFlags() & BDF_ORIENTATION_VERTICAL;
	int bw = vert ? h : w, bh = vert ? w : h;
	unsigned short* fb = (unsigned short*)calloc(bw * bh, 2);
	pBurnDraw = (UINT8*)fb; nBurnPitch = bw * 2; nBurnBpp = 2; BurnHighCol = HighCol; BurnExtLoadRom = LoadRom;
	int rate = getenv("RATE") ? atoi(getenv("RATE")) : 32000;
	nBurnSoundRate = rate; nBurnSoundLen = (rate * 100 + nBurnFPS / 2) / nBurnFPS;
	short* snd = (short*)calloc(nBurnSoundLen * 4, 2); pBurnSoundOut = snd;
	{ /* DIP por defecto, igual que el frontend de PS2 */
		BurnInputInfo bii; BurnDIPInfo bdi; int off = 0;
		for (int i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++) if (bdi.nFlags == 0xF0) { off = bdi.nInput; break; }
		for (int i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++) {
			if (bdi.nFlags != 0xFF) continue;
			if (BurnDrvGetInputInfo(&bii, bdi.nInput + off) == 0 && bii.pVal) *bii.pVal = (*bii.pVal & ~bdi.nMask) | (bdi.nSetting & bdi.nMask);
		}
	}
	double t = now();
	extern void BurnPS2ArenaSetup(void *base, UINT32 size); extern UINT32 nBurnPS2ArenaPeak;
	if (getenv("ARENA")) { UINT32 sz = atoi(getenv("ARENA")) << 20; BurnPS2ArenaSetup(malloc(sz), sz); }
	struct mallinfo mi0 = mallinfo();
	if (getenv("GSREF") || getenv("GSSIM")) nPS2GsWanted = 1;
#ifdef GSR_NATIVE
	{ static GSGLOBAL g; g.CurrentPointer = 1310720; gsr_vram_setup(&g); }
#endif
	g_trace_malloc = getenv("TRACEMALLOC") != 0;
	int r = BurnDrvInit();
	if (!r && !getenv("NOREC")) BurnRecalcPal();
	g_trace_malloc = 0;
	{ struct mallinfo mi1 = mallinfo(); printf("memoria del sistema usada por el init: %d KB, zona del nucleo pico %u KB\n", (mi1.uordblks - mi0.uordblks) >> 10, nBurnPS2ArenaPeak >> 10); }
	printf("Init = %d (%.2f s), %dx%d\n", r, now() - t, bw, bh);
	if (r) return 1;
	if (getenv("SYNTH")) {	/* compara el dibujo normal y el del GS con contenido al azar (sin la ROM real) */
		int W = bw, H = bh, n = atoi(getenv("SYNTH")), bad = 0; double worst = 0, sum = 0; UINT32 *a = (UINT32*)malloc(W*H*4), *b = (UINT32*)malloc(W*H*4);
		if (!nPS2GsSupported) { printf("SYNTH: sin GS\n"); return 0; }
		for (int k = 0; k < n; k++) {
			syn_r = 1234 + k * 99991; nBurnLayer = getenv("LAY") ? atoi(getenv("LAY")) : 0xff; nSpriteEnable = getenv("SPR") ? atoi(getenv("SPR")) : 0xff;
			BurnAcb = syn_acb; INT32 mn = 0; BurnAreaScan(ACB_MEMORY_RAM | ACB_WRITE, &mn); BurnRecalcPal();
			for (int q = 0; q < 16; q++) K053251Write(q, srnd() & 0x3f);
			if (KonamiIC_K052109InUse) { static const unsigned rg[] = {0x1c80,0x1d80,0x1e80,0x1f00}; for (int q = 0; q < 4; q++) K052109Write(rg[q], (q == 0) ? ((k % 3) ? 0 : srnd()) : srnd()); }
			{ extern INT32 System16VideoEnable, System16ScreenFlip, System18VdpEnable, System16SpriteBanks[16], System16TileBanks[8], System16RowScroll, System16ColScroll;	/* placas Sega */
			  extern INT32 System16RecalcBgTileMap, System16RecalcBgAltTileMap, System16RecalcFgTileMap, System16RecalcFgAltTileMap;
			  System16VideoEnable = 1; System16ScreenFlip = 0; System18VdpEnable = 0; System16RowScroll = k & 1; System16ColScroll = (k >> 1) & 1;
			  System16RecalcBgTileMap = System16RecalcBgAltTileMap = System16RecalcFgTileMap = System16RecalcFgAltTileMap = 1;
			  for (int q = 0; q < 16; q++) System16SpriteBanks[q] = srnd() & 7; for (int q = 0; q < 8; q++) System16TileBanks[q] = srnd() & 3; }
			{ extern UINT8 *System16SpriteRam; extern UINT32 System16SpriteRamSize; if (System16SpriteRam && getenv("S16REAL")) for (unsigned q = 0; q < System16SpriteRamSize / 2; q += 8) { INT16 *w = (INT16*)System16SpriteRam + q; if (atoi(getenv("S16REAL")) == 1) w[2] = (INT8)w[2] >> 2; w[5] = 0; w[3] = (w[3] & 0xbfff) | 0x2000; } }
			if (getenv("ROADSYN")) {	/* sprites con zoom de Out Run y X-Board */
				extern UINT8 *System16SpriteRamBuff; extern UINT32 System16SpriteRamSize; extern INT32 System16RoadControl;
				static const int zz[8] = {0x200, 0x200, 0x100, 0x180, 0x2c0, 0x333, 0x400, 0x600};
				int exact = atoi(getenv("ROADSYN")) == 1, X = atoi(getenv("ROADSYN")) == 3; System16RoadControl = k & 7;
				UINT16 *w = (UINT16*)System16SpriteRamBuff; memset(w, 0xff, System16SpriteRamSize);
				for (int q = 0; q < 40; q++, w += 8) {
					int pitch = 1 + (srnd() & 15), hgt = 8 + (srnd() & 63), sh = getenv("NOSHAD") ? 0 : (srnd() & 1);
					w[0] = (0x100 + srnd() % 200) | ((srnd() & 3) << 9); w[1] = srnd(); w[2] = (pitch << 9) | (0xa0 + srnd() % 300);
					w[3] = ((srnd() & 3) << 12) | (sh << 14) | (exact ? 0x200 : zz[srnd() & 7]); w[4] = (srnd() & 0xe000) | (exact ? 0x200 : zz[srnd() & 7]);
					if (X) { w[5] = hgt; w[6] = srnd() & 0xff; } else w[5] = (hgt << 8) | (srnd() & 0x7f);
				}
			}
			if (getenv("D16SYN")) {	/* chip deco16: capas encendidas y registros al azar */
				extern UINT16 *deco16_pf_control[2]; extern UINT8 *deco16_pf_ram[4], *deco16_pf_rowscroll[4]; extern UINT16 deco16_priority;
				for (int c = 0; c < 2; c++) { for (int q = 0; q < 8; q++) deco16_pf_control[c][q] = srnd(); deco16_pf_control[c][5] |= 0x8080; }
				for (int c = 0; c < 4; c++) { if (deco16_pf_ram[c]) for (int q = 0; q < 0x2000; q++) deco16_pf_ram[c][q] = srnd(); if (deco16_pf_rowscroll[c]) for (int q = 0; q < 0x2000; q++) deco16_pf_rowscroll[c][q] = srnd(); }
				if (atoi(getenv("D16SYN")) == 2) for (int c = 0; c < 2; c++) deco16_pf_control[c][6] &= 0x9f9f;
				deco16_priority = srnd() & 3;
			}
			if (getenv("CPSSYN")) {	/* CPS1: registros con sentido, el resto al azar */
				extern UINT8 *CpsReg, *CpsSaveReg[], *CpsRam90; extern INT32 nCpsLcReg, CpsLayEn[6], MaskAddr[4], nCpsPalCtrlReg; extern INT32 CpsObjGet(); extern UINT8 CpsRecalcPal;
				UINT16 *R = (UINT16*)CpsReg; for (int q = 0; q < 0x80; q++) R[q] = srnd();
				R[0] = 0x9000; R[1] = 0x9040; R[2] = 0x9080; R[3] = 0x90c0; R[4] = 0x9100; R[5] = 0x9140; R[0x22/2] = (srnd() & 0xfffe) | (k & 1);
				for (int q = 0; q < 4; q++) *(UINT16*)(CpsReg + MaskAddr[q]) = (q == (k & 3)) ? 0 : srnd();
				if (nCpsPalCtrlReg) R[nCpsPalCtrlReg / 2] = 0x3f;
				static const int ord[6][4] = {{0,1,2,3},{1,0,2,3},{1,2,0,3},{3,2,1,0},{2,0,1,3},{3,0,1,2}}; const int *o = ord[k % 6];
				UINT16 lc = (o[0] << 12) | (o[1] << 10) | (o[2] << 8) | (o[3] << 6); for (int q = 1; q < 4; q++) lc |= CpsLayEn[q]; *(UINT16*)(CpsReg + nCpsLcReg) = lc;
				for (int q = 0; q < 0x400; q += 4) { UINT16 *ob = (UINT16*)(CpsRam90) + q; ob[3] = srnd() & 0x33ff; }
				if (k & 1) for (int q = 0; q < 0x400; q++) ((UINT16*)(CpsRam90 + 0x10000))[q] = (q / (1 + (k & 15))) & 0x3ff;
				for (int q = 0; q < 0x6000; q++) ((UINT16*)(CpsRam90 + 0x4000))[q] = (q & 1) ? srnd() & 0x1ff : srnd() & 0x3fff;
				memcpy(CpsSaveReg[0], CpsReg, 0x100); CpsRecalcPal = 1; CpsObjGet(); CpsObjGet();
			}
			nPS2GsReady = 0; pBurnPS2Direct32 = NULL; BurnDrvRedraw();
			if (!nPS2GsReady) { printf("  k%d: sin lista\n", k); continue; }
			PS2GsRefRender(a, W); memcpy(b, a, W*H*4);
#ifdef GSR_NATIVE
			gsr_render(); { GSTEXTURE t; gsr_target(&t); gssim_read_rt(t.Vram / 256, W, H, b); }
#endif
			int qn = nPS2GsCount; nPS2GsWanted = 0; nPS2GsReady = 0; pBurnPS2Direct32 = NULL; BurnDrvRedraw(); nPS2GsWanted = 1;
			if (pBurnPS2Direct32) for (int i = 0; i < W*H; i++) { UINT32 c = pBurnPS2Direct32[i]; fb[i] = 0x8000 | ((c >> 3) & 31) | ((c >> 6) & 0x3e0) | ((c >> 9) & 0x7c00); }
			int d1 = 0, d2 = 0, nz = 0; for (int i = 0; i < W*H; i++) { unsigned c = fb[i]; int r = c&31, g = (c>>5)&31, bl = (c>>10)&31; nz += c != 0x8000;
				#define DG(x) (abs((int)((x>>19)&31)-r) > 2 || abs((int)((x>>11)&31)-g) > 2 || abs((int)((x>>3)&31)-bl) > 2)
				d1 += DG(a[i]); d2 += DG(b[i]); }
			double p = 100.0 * d2 / (W*H); sum += p; if (p > 1) bad++;
			if (k < 3 || getenv("SYNV")) printf("  k%d: (desb %d) %d cuadrados, %.0f%% con color, distinto ref %.2f%% gs %.2f%%\n", k, nPS2GsOverflow, qn, 100.0*nz/(W*H), 100.0*d1/(W*H), p);
			if (p >= worst) { worst = p; FILE *o = fopen("/tmp/syn.ppm", "wb"); fprintf(o, "P6 %d %d 255\n", W*2, H);
				for (int y = 0; y < H; y++) for (int q = 0; q < 2; q++) for (int x = 0; x < W; x++) { unsigned v = b[y*W+x], c = fb[y*W+x]; unsigned char z[3]; if (!q) { z[0]=(c&31)<<3; z[1]=((c>>5)&31)<<3; z[2]=((c>>10)&31)<<3; } else { z[0]=v>>16; z[1]=v>>8; z[2]=v; } fwrite(z,1,3,o); } fclose(o); }
		}
		printf("SYNTH %s auto=%d: media %.2f%% distinto, peor %.2f%%, %d de %d con mas del 1%%\n", argv[1], nKonamiGsAuto, sum / n, worst, bad, n); return 0;
	}
	signal(SIGALRM, on_alarm);
	FILE* wav = fopen("/tmp/out.raw", "wb");
	int peak = 0; double emu = 0;
	// PLAY=1: mete moneda, pulsa start y juega (andar a la derecha y golpear)
	int play = getenv("PLAY") ? atoi(getenv("PLAY")) : 0;
	UINT8 *in_coin = NULL, *in_start = NULL, *in_right = NULL, *in_b1 = NULL, *in_b2 = NULL, *in_up = NULL, *in_down = NULL;
	if (play) {
		struct BurnInputInfo bii;
		for (int i = 0; BurnDrvGetInputInfo(&bii, i) == 0; i++) {
			if (!bii.szInfo || !bii.pVal) continue;
			if (!strcmp(bii.szInfo, "p1 coin")) in_coin = bii.pVal;
			if (!strcmp(bii.szInfo, "p1 start")) in_start = bii.pVal;
			if (!strcmp(bii.szInfo, "p1 right")) in_right = bii.pVal;
			if (!strcmp(bii.szInfo, "p1 up")) in_up = bii.pVal;
			if (!strcmp(bii.szInfo, "p1 down")) in_down = bii.pVal;
			if (!strcmp(bii.szInfo, "p1 fire 1")) in_b1 = bii.pVal;
			if (!strcmp(bii.szInfo, "p1 fire 2")) in_b2 = bii.pVal;
		}
		printf("entradas: coin %p start %p right %p b1 %p b2 %p\n", in_coin, in_start, in_right, in_b1, in_b2);
	}
	for (int f = 0; f < nframes; f++) {
		if (play) {
			int b = play > 1 ? play : 300;		// PLAY=<frame> donde se mete la moneda
			if (in_coin) *in_coin = (f >= b && f < b + 10);
			if (in_start) *in_start = (f >= b + 100 && f < b + 110);
			if (in_right) *in_right = (f >= b + 400 && (f / 90) % 3 != 2);
			if (in_b1) *in_b1 = (f >= b + 100 && (f % 20) < 4);
			if (in_b2) *in_b2 = (f >= b + 400 && (f % 150) < 3);
			if (getenv("PLAY2")) {	/* igual que simps2/bench.cpp */
				if (in_coin && f > b + 600) *in_coin = (f % 400) < 8;
				if (in_start && f > b + 600) *in_start = (f % 400) >= 60 && (f % 400) < 70;
				if (in_right) *in_right = f >= b + 400 && (f / 60) % 4 != 3;
				if (in_up) *in_up = f > b + 400 && (f / 40) % 5 == 1;
				if (in_down) *in_down = f > b + 400 && (f / 40) % 5 == 3;
			}
		}
		cur_frame = f; alarm(5);
		nPS2GsReady = 0;
		double t0 = now(); BurnDrvFrame(); emu += now() - t0;
#ifdef GSR_NATIVE
		if (getenv("GSSIM") && nPS2GsReady) gsr_render();
#endif
		if (getenv("CMPGS") && nPS2GsReady && f % atoi(getenv("CMPGS")) == 0) {	/* compara cada N frames: normal / referencia / GS simulado */
			int W = nPS2GsWidth, H = nPS2GsHeight; static UINT32 *a, *b; static double worst = 0; static int nb, nt;
			if (!a) { a = (UINT32*)malloc(W*H*4); b = (UINT32*)malloc(W*H*4); }
			if (getenv("CMPRE")) { nPS2GsReady = 0; BurnDrvRedraw(); if (getenv("GSSIM")) gsr_render(); }	/* las dos imagenes en el mismo instante */
			PS2GsRefRender(a, W); memcpy(b, a, W*H*4);
#ifdef GSR_NATIVE
			if (getenv("GSSIM")) { GSTEXTURE t; gsr_target(&t); gssim_read_rt(t.Vram / 256, W, H, b); }
#endif
			UINT32 *pd = pBurnPS2Direct32; int cnt = nPS2GsCount;
			nPS2GsWanted = 0; nPS2GsReady = 0; pBurnPS2Direct32 = NULL; BurnDrvRedraw();
			if (pBurnPS2Direct32) for (int i = 0; i < W*H; i++) { UINT32 c = pBurnPS2Direct32[i]; fb[i] = 0x8000 | ((c >> 3) & 31) | ((c >> 6) & 0x3e0) | ((c >> 9) & 0x7c00); }
			pBurnPS2Direct32 = pd; nPS2GsWanted = 1;
			int d1 = 0, d2 = 0;
			for (int i = 0; i < W*H; i++) { unsigned c = fb[i]; int r = c&31, g = (c>>5)&31, bl = (c>>10)&31;
				#define DF(x) (abs((int)((x>>19)&31)-r) > 2 || abs((int)((x>>11)&31)-g) > 2 || abs((int)((x>>3)&31)-bl) > 2)
				d1 += DF(a[i]); d2 += DF(b[i]); }
			double p1 = 100.0*d1/(W*H), p2 = 100.0*d2/(W*H); nt++; if (p1 > 0.05 || p2 > 0.05) nb++;
			if (p1 > 0.05 || p2 > 0.05) printf("CMP f%d ref %.2f%% sim %.2f%% quads %d\n", f, p1, p2, cnt);
			if ((p1 > worst || p2 > worst) ) { worst = p1 > p2 ? p1 : p2; FILE *o = fopen("/tmp/worst.ppm", "wb"); fprintf(o, "P6 %d %d 255\n", W*3, H);
				for (int y = 0; y < H; y++) for (int k = 0; k < 3; k++) for (int x = 0; x < W; x++) { unsigned v = k == 1 ? a[y*W+x] : b[y*W+x]; unsigned c = fb[y*W+x]; unsigned char q[3];
					if (k == 0) { q[0] = (c&31)<<3; q[1] = ((c>>5)&31)<<3; q[2] = ((c>>10)&31)<<3; } else { q[0] = v>>16; q[1] = v>>8; q[2] = v; } fwrite(q,1,3,o); } fclose(o); }
			if (f + atoi(getenv("CMPGS")) >= nframes) printf("CMP RESUMEN: %d de %d fotogramas distintos, peor %.2f%%\n", nb, nt, worst);
		}
		if (getenv("DUMPWIN")) { int x0, x1; sscanf(getenv("DUMPWIN"), "%d-%d", &x0, &x1); if (f >= x0 && f < x1) { char n[64]; sprintf(n, "/tmp/w_%05d.raw", f);
			if (nPS2GsReady) { nPS2GsWanted = 0; nPS2GsReady = 0; BurnDrvRedraw(); nPS2GsWanted = 1; }
			FILE *o = fopen(n, "wb"); fwrite(fb, 2, bw * bh, o); fclose(o); } }
		if (getenv("PSND")) { extern UINT8 PsndCode; static int last = -1; if (PsndCode != last) { printf("f%d PsndCode %02x\n", f, PsndCode); last = PsndCode; } }
		for (int i = 0; i < nBurnSoundLen * 2; i++) { int v = abs(snd[i]); if (v > peak) peak = v; }
		fwrite(snd, 4, nBurnSoundLen, wav);
	}
	alarm(0); fclose(wav);
	PcHistDump();
	if (getenv("DASM")) {
		extern unsigned int m68k_disassemble(char*, unsigned int, unsigned int);
		unsigned ranges[4][2] = {{0x13b0, 0x13e0}, {0x1fdb0, 0x1fe10}, {0x1190, 0x11b0}, {0x1580, 0x15a0}};
		int nr = 4;
		if (getenv("DASM68")) { nr = 0; char *e = getenv("DASM68"); while (*e && nr < 4) { unsigned a, b; if (sscanf(e, "%x-%x", &a, &b) != 2) break; ranges[nr][0] = a; ranges[nr][1] = b; nr++; e = strchr(e, ','); if (!e) break; e++; } }
		SekOpen(0);
		for (int r = 0; r < nr; r++) { printf("--- 68000 %06x\n", ranges[r][0]);
			for (unsigned pc = ranges[r][0]; pc < ranges[r][1];) { char b[256]; unsigned n = m68k_disassemble(b, pc, 1); printf("  %06x: %s\n", pc, b); pc += n; } }
		SekClose();
		unsigned z0 = 0x4c0, z1 = 0x500;
		if (getenv("DASMZ80")) sscanf(getenv("DASMZ80"), "%x-%x", &z0, &z1);
		ZetOpen(0); printf("--- Z80 bytes %04x-%04x:", z0, z1);
		for (unsigned a = z0; a < z1; a++) { if (((a - z0) & 15) == 0) printf("\n  %04x:", a); printf(" %02x", ZetReadByte(a)); }
		printf("\n"); ZetClose();
	}
	{ extern unsigned int ps2cpu_idle_cycles; if (getenv("IDLE")) printf("esperas saltadas: 68000 %u (%.1f Mciclos), Z80 %u (%.1f Mciclos), 6809/6309/Konami %.1f Mciclos\n", c68k_idle_hits, c68k_idle_cycles / 1e6, z80_idle_hits, z80_idle_cycles / 1e6, ps2cpu_idle_cycles / 1e6); }
	printf("%d frames OK, %.3f ms/frame (x86), pico de sonido %d\n", nframes, emu * 1000 / nframes, peak);
	if (getenv("DUMPQ")) for (int i = 0; i < nPS2GsCount; i++) { PS2GsQuad *q = &PS2GsList[i]; printf("Q%d b%d c%05x p%d %d,%d %dx%d f%02x z%d\n", i, q->bank, q->code, q->pal, q->x, q->y, q->w, q->h, q->flags, q->z); }
	if ((getenv("GSREF") || getenv("GSSIM")) && nPS2GsReady) {
		/* imagen de la lista del GS (pintada por software con sus reglas) y
		   despues la del dibujo normal del mismo frame, para compararlas */
		int W = nPS2GsWidth, H = nPS2GsHeight;
		UINT32 *img = (UINT32*)malloc(W * H * 4);
		PS2GsRefRender(img, W);
#ifdef GSR_NATIVE
		if (getenv("GSSIM")) {	/* en vez de la referencia, lo que ha pintado el GS simulado */
			GSTEXTURE t; gsr_target(&t);
			gssim_read_rt(t.Vram / 256, W, H, img);
			printf("GS simulado: %d pixeles, %d errores, %d casillas subidas, %d cambios de estado\n", gssim_pixels, gssim_errors, gsr_stat_uploads, gsr_stat_states);
		}
#endif
		printf("lista GS: %d cuadrados (desbordados %d)\n", nPS2GsCount, nPS2GsOverflow);
		FILE* p = fopen("/tmp/frame_gs.ppm", "wb"); fprintf(p, "P6 %d %d 255\n", W, H);
		for (int i = 0; i < W * H; i++) { unsigned char rgb[3] = { (unsigned char)(img[i] >> 16), (unsigned char)(img[i] >> 8), (unsigned char)img[i] }; fwrite(rgb, 1, 3, p); }
		fclose(p); free(img);
		nPS2GsWanted = 0; nPS2GsReady = 0;
		BurnDrvRedraw();
	}
	if (pBurnPS2Direct32) { /* simula lo que lee el GS: 0x00BBGGRR */
		FILE* p = fopen("/tmp/frame.ppm", "wb"); fprintf(p, "P6 %d %d 255\n", nBurnPS2DirectW, nBurnPS2DirectH);
		for (int i = 0; i < nBurnPS2DirectW * nBurnPS2DirectH; i++) { unsigned c = pBurnPS2Direct32[i]; unsigned char rgb[3] = { (unsigned char)(c & 0xff), (unsigned char)((c >> 8) & 0xff), (unsigned char)((c >> 16) & 0xff) }; fwrite(rgb, 1, 3, p); }
		fclose(p); printf("(imagen directa de 32 bits)\n");
	} else {
	FILE* p = fopen("/tmp/frame.ppm", "wb"); fprintf(p, "P6 %d %d 255\n", bw, bh);
	for (int i = 0; i < bw * bh; i++) { unsigned c = fb[i]; unsigned char rgb[3] = { (unsigned char)((c & 31) << 3), (unsigned char)(((c >> 5) & 31) << 3), (unsigned char)(((c >> 10) & 31) << 3) }; fwrite(rgb, 1, 3, p); }
	fclose(p);
	}
	BurnDrvExit();
	if (getenv("LEAK")) {
		int n = atoi(getenv("LEAK"));
		struct mallinfo mi = mallinfo();
		printf("memoria en uso tras salir: %d bytes\n", mi.uordblks);
		for (int k = 0; k < n; k++) {
			BurnDrvInit();
			for (int f = 0; f < 30; f++) BurnDrvFrame();
			BurnDrvExit();
			struct mallinfo m2 = mallinfo();
			printf("  ciclo %d: en uso %d bytes (+%d)\n", k + 1, m2.uordblks, m2.uordblks - mi.uordblks);
		}
	}
	return 0;
}
