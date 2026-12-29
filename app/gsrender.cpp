/* FBA-PS2: el GS dibuja los juegos que lo soportan.
 *
 * El driver deja en PS2GsList una lista de cuadrados (casillas y trozos de
 * sprite, ver core2/ps2/extra/ps2_gslist.h). Aqui se convierte en primitivas
 * SPRITE del GS que se pintan en una imagen del tamano del juego (RT) en la
 * memoria de video; despues el frontend la muestra escalada como siempre.
 *
 * Graficos: los del juego no caben enteros en los 4 MB de VRAM, asi que hay
 * dos caches de casillas en formato de 4 bits (8x8 y 16x16). Cada casilla que
 * hace falta y no esta se sube al vuelo; si no queda sitio se reutiliza la que
 * lleve mas tiempo sin usarse. Los colores van en una tabla (CLUT) de 16 bits
 * con 4 variantes por paleta: normal, opaca, solo sombra y sin sombra.
 *
 * Todo se manda por DMA al GIF usando el contexto 2 del GS, que gsKit no usa,
 * asi que no se toca nada de su estado.
 */
#include <kernel.h>
#include <string.h>
#include <stdlib.h>
#include <gsKit.h>
#include "burnint.h"
#include "ps2_gslist.h"
#include "gsrender.h"

#ifndef GSR_NATIVE
#define D2_CHCR ((volatile u32 *)0x1000A000)
#define D2_MADR ((volatile u32 *)0x1000A010)
#define D2_QWC  ((volatile u32 *)0x1000A020)
#endif

/* ----------------------------------------------------------- VRAM ----- */
#define RT_MAXW   512
#define RT_MAXH   256
#define CLUT_ROWS 128                  /* 4 variantes x 32 filas x 16 paletas = 512 paletas */
static u32 rt_vram, clut_vram, zb_vram;

typedef struct {
    u32 vram;               /* direccion en bytes */
    int tw, th;             /* tamano de casilla */
    int texh_log2;          /* alto de la textura (log2) */
    int cols, rows;         /* casillas utiles (sin la fila/columna 0 ni la ultima) */
    int nslots;
    u32 *owner;             /* (banco+1) << 24 | codigo, 0 = libre */
    u32 *stamp;             /* ultimo frame en que se uso */
    int hand;
    u32 *pos;               /* esquina de cada casilla en la textura (x | y << 16), en 1/16 */
} gs_cache_t;
static gs_cache_t cache8, cache16;
static u16 *bank_map[PS2GS_MAX_BANKS];   /* codigo -> casilla de la cache (0xffff = no esta) */
static u32 bank_map_n[PS2GS_MAX_BANKS];
static u32 bank_gen[PS2GS_MAX_BANKS];
static u32 frame_no = 1;
static int gsr_ready = 0;
/* copia de la paleta ya subida: si no cambia, no se vuelve a convertir ni subir */
static u32 pal_copy[512 * 16];
static int pal_copy_n = -1, pal_copy_bgr = -1;


/* casillas de 256 colores hechas con dos de 16 (PS2GS_BANK_MIX8): van en lo que sobra de
   la zona de la imagen del juego (320 x 256 en 32 bits usa 40 paginas de las 64) */
#define MIX_COLS 32
#define MIX_ROWS 24
#define MIX_N    (MIX_COLS * MIX_ROWS)
#define MIX_HASH 1024
static u32 mix_key[MIX_N], mix_stamp[MIX_N];
static u16 mix_next[MIX_N], mix_head[MIX_HASH];
static int mix_hand, mix_used;
static inline u32 mix_h(u32 k) { return (k ^ (k >> 13) ^ (k >> 21)) & (MIX_HASH - 1); }
static void mix_reset(void) { mix_hand = mix_used = 0; memset(mix_head, 0xff, sizeof(mix_head)); memset(mix_stamp, 0, sizeof(mix_stamp)); }

/* estadisticas para el log */
int gsr_stat_quads, gsr_stat_uploads, gsr_stat_states, gsr_stat_flushes;

u32 gsr_vram_setup(GSGLOBAL *g)
{
    u32 p = (g->CurrentPointer + 8191) & ~8191u;
    rt_vram = p;   p += RT_MAXW * RT_MAXH * 4;          /* imagen del juego, 32 bits */
    zb_vram = p;   p += RT_MAXW * RT_MAXH * 4;          /* profundidad, 32 bits: el GS real no admite Z de 16 bits con imagen de 32 */
    clut_vram = p; p += 256 * CLUT_ROWS * 2;            /* paletas CT16, 256 de ancho */
    p = (p + 8191) & ~8191u;
    cache8.vram = p;  p += 1024 * 512 / 2;              /* PSMT4 1024x512: casillas 8x8 */
    cache16.vram = p; p += 1024 * 1024 / 2;             /* PSMT4 1024x1024: casillas 16x16 */
    g->CurrentPointer = p;
    /* la cache de VRAM ya no vale (el modo de video la ha borrado) */
    gsr_ready = 0;
    pal_copy_n = -1;
    return p;
}

static int cache_init(gs_cache_t *c, int tw, int th, int texh_log2)
{
    c->tw = tw; c->th = th; c->texh_log2 = texh_log2;
    /* sin la columna/fila 0 (las coordenadas de volteo quedarian negativas) ni
       la ultima (la coordenada final no cabe en los 14 bits del GS) */
    c->cols = 1024 / tw - 2;
    c->rows = (1 << texh_log2) / th - 2;
    c->nslots = c->cols * c->rows;
    free(c->owner); free(c->stamp);
    c->owner = (u32 *)calloc(c->nslots, 4);
    c->stamp = (u32 *)calloc(c->nslots, 4);
    c->hand = 0;
    free(c->pos);
    c->pos = (u32 *)malloc(c->nslots * 4);
    if (c->pos) for (int i = 0; i < c->nslots; i++) c->pos[i] = (((i % c->cols + 1) * tw) << 4) | (((i / c->cols + 1) * th) << 20);
    return c->owner && c->stamp && c->pos;
}

void gsr_game_end(void)
{
    for (int i = 0; i < PS2GS_MAX_BANKS; i++) { free(bank_map[i]); bank_map[i] = NULL; bank_map_n[i] = 0; }
    free(cache8.owner); free(cache8.stamp); free(cache8.pos); cache8.pos = NULL; cache8.owner = NULL; cache8.stamp = NULL;
    free(cache16.owner); free(cache16.stamp); free(cache16.pos); cache16.pos = NULL; cache16.owner = NULL; cache16.stamp = NULL;
    gsr_ready = 0;
    pal_copy_n = -1;
}

static int gsr_prepare(void)
{
    if (!cache_init(&cache8, 8, 8, 9)) return 0;
    if (!cache_init(&cache16, 16, 16, 10)) return 0;
    for (int i = 0; i < PS2GS_MAX_BANKS; i++) {
        free(bank_map[i]); bank_map[i] = NULL; bank_map_n[i] = 0;
        bank_gen[i] = PS2GsBanks[i].gen;
        if ((PS2GsBanks[i].gfx || PS2GsBanks[i].fetch) && PS2GsBanks[i].count) {
            bank_map_n[i] = PS2GsBanks[i].count;
            bank_map[i] = (u16 *)malloc(bank_map_n[i] * 2);
            if (!bank_map[i]) return 0;
            memset(bank_map[i], 0xff, bank_map_n[i] * 2);
        }
    }
    mix_reset();
    gsr_ready = 1;
    return 1;
}

/* --------------------------------------------------------- paquetes --- */
#define PK_QW 16384                                     /* 256 KB */
static u64 pk[PK_QW * 2] __attribute__((aligned(64)));
static u64 *pp;
static u64 *run_tag;                                    /* etiqueta REGLIST abierta */
static int run_n;
static int need_texflush;

#define GIFTAG(nloop, eop, pre, prim, flg, nreg) \
    ((u64)(nloop) | ((u64)(eop) << 15) | ((u64)(pre) << 46) | ((u64)(prim) << 47) | ((u64)(flg) << 58) | ((u64)(nreg) << 60))
#define FLG_PACKED 0
#define FLG_REGLIST 1
#define FLG_IMAGE 2
#define AD_REG 0xe

#ifdef GSR_NATIVE
void gsr_native_dma(void *data, int qwc);       /* simulador del GS del banco de pruebas */
#endif
static void dma_send(void *data, int qwc)
{
    if (qwc <= 0) return;
#ifdef GSR_NATIVE
    gsr_native_dma(data, qwc);
#else
    SyncDCache(data, (u8 *)data + qwc * 16);
    while (*D2_CHCR & 0x100) ;              /* que termine lo que este enviando gsKit */
    *D2_MADR = (u32)data & 0x0fffffff;
    *D2_QWC = qwc;
    *D2_CHCR = 0x101;                       /* desde memoria, modo normal, arrancar */
    while (*D2_CHCR & 0x100) ;              /* hay que esperar: gsKit no vigila los envios hechos por fuera */
#endif
}

static void run_close(void)
{
    if (run_tag) {
        run_tag[0] = GIFTAG(run_n, 0, 0, 0, FLG_REGLIST, 4);
        run_tag = NULL;
        run_n = 0;
    }
}

static void pk_flush(int eop)
{
    run_close();
    if (eop) {
        pp[0] = GIFTAG(0, 1, 0, 0, FLG_PACKED, 1);
        pp[1] = AD_REG;
        pp += 2;
    }
    dma_send(pk, (int)(pp - pk) / 2);
    pp = pk;
    gsr_stat_flushes++;
}

static inline void pk_need(int qw)
{
    if ((pp - pk) / 2 + qw + 2 > PK_QW) pk_flush(0);
}

/* bloque de registros con A+D: se escriben con ad() despues de ad_begin(n) */
static inline void ad_begin(int n)
{
    run_close();
    pk_need(n + 1);
    pp[0] = GIFTAG(n, 0, 0, 0, FLG_PACKED, 1);
    pp[1] = AD_REG;
    pp += 2;
}
static inline void ad(int reg, u64 v) { pp[0] = v; pp[1] = reg; pp += 2; }

/* ----------------------------------------------------- casillas -------- */
static void upload_tile(gs_cache_t *c, int slot, PS2GsBank *b, u32 code)
{
    int col = slot % c->cols + 1, row = slot / c->cols + 1;
    int bytes = c->tw * c->th / 2, qw = bytes / 16;
    ad_begin(4);
    ad(GS_BITBLTBUF, GS_SETREG_BITBLTBUF(0, 0, 0, c->vram / 256, 1024 / 64, GS_PSM_T4));
    ad(GS_TRXPOS, GS_SETREG_TRXPOS(0, 0, col * c->tw, row * c->th, 0));
    ad(GS_TRXREG, GS_SETREG_TRXREG(c->tw, c->th));
    ad(GS_TRXDIR, 0);
    pk_need(qw + 1);
    pp[0] = GIFTAG(qw, 0, 0, 0, FLG_IMAGE, 0);
    pp[1] = 0;
    pp += 2;
    /* 1 byte por pixel -> 2 pixeles por byte (el de la izquierda en los 4 bits bajos) */
    u8 *dst = (u8 *)pp;
    if (b->fetch) b->fetch(code, dst);
    else if (b->packed) memcpy(dst, b->gfx + code * bytes, bytes);
    else { const u8 *src = b->gfx + code * c->tw * c->th;
    for (int i = 0; i < bytes; i++) dst[i] = (src[2 * i] & 15) | ((src[2 * i + 1] & 15) << 4); }
    pp += qw * 2;
    need_texflush = 1;
    gsr_stat_uploads++;
}

static int get_slot(gs_cache_t *c, int bank, u32 code)
{
    u16 *map = bank_map[bank];
    u16 s = map[code];
    if (s != 0xffff) { c->stamp[s] = frame_no; return s; }
    int h = c->hand;
    for (int t = 0; t < c->nslots; t++) {
        h = c->hand;
        c->hand = (h + 1 == c->nslots) ? 0 : h + 1;
        if (c->stamp[h] != frame_no) break;
        /* si todas se han usado en este frame se reutiliza igual: lo que ya se
           ha pintado con ella esta antes en la lista y no cambia */
    }
    u32 o = c->owner[h];
    if (o) bank_map[(o >> 24) - 1][o & 0xffffff] = 0xffff;
    c->owner[h] = ((u32)(bank + 1) << 24) | code;
    c->stamp[h] = frame_no;
    map[code] = h;
    upload_tile(c, h, &PS2GsBanks[bank], code);
    return h;
}

static int mix_slot(u32 key)
{
    u32 h = mix_h(key); int s;
    for (s = mix_head[h]; s != 0xffff; s = mix_next[s]) if (mix_key[s] == key) { mix_stamp[s] = frame_no; return s; }
    if (mix_used < MIX_N) s = mix_used++;
    else {
        for (int t = 0; t < MIX_N; t++) {
            s = mix_hand; mix_hand = (s + 1 == MIX_N) ? 0 : s + 1;
            if (mix_stamp[s] != frame_no) break;
        }
        u16 *p = &mix_head[mix_h(mix_key[s])];          /* se quita de su lista */
        while (*p != 0xffff && *p != s) p = &mix_next[*p];
        if (*p == s) *p = mix_next[s];
    }
    mix_key[s] = key; mix_stamp[s] = frame_no; mix_next[s] = mix_head[h]; mix_head[h] = s;
    ad_begin(4);
    ad(GS_BITBLTBUF, GS_SETREG_BITBLTBUF(0, 0, 0, (rt_vram + 40 * 8192) / 256, 512 / 64, GS_PSM_T8));
    ad(GS_TRXPOS, GS_SETREG_TRXPOS(0, 0, (s % MIX_COLS) * 16, (s / MIX_COLS) * 16, 0));
    ad(GS_TRXREG, GS_SETREG_TRXREG(16, 16));
    ad(GS_TRXDIR, 0);
    pk_need(16 + 1);
    pp[0] = GIFTAG(16, 0, 0, 0, FLG_IMAGE, 0);
    pp[1] = 0;
    pp += 2;
    pPS2GsMixFetch(key, (u8 *)pp);
    pp += 32;
    need_texflush = 1;
    gsr_stat_uploads++;
    return s;
}

/* ------------------------------------------------------- paletas ------- */
static void upload_palettes(int *rows_per_var)
{
    int npal = nPS2GsPalettes;
    if (npal > 512) npal = 512;
    int R = (npal + 15) / 16;
    if (R < 1) R = 1;
    *rows_per_var = R;
    /* se convierten y suben solo las filas (16 paletas) que han cambiado */
    int all = pal_copy_n != npal || pal_copy_bgr != nPS2GsPalBGR;
    pal_copy_n = npal; pal_copy_bgr = nPS2GsPalBGR;
    int bgr = nPS2GsPalBGR;
    for (int row = 0; row < R; row++) {
        int n = (npal - row * 16) * 16; if (n > 256) n = 256;
        const u32 *pal = pPS2GsPalette + row * 256;
        if (!all && !memcmp(pal_copy + row * 256, pal, n * 4)) continue;
        memcpy(pal_copy + row * 256, pal, n * 4);
        static u16 conv[4][256] __attribute__((aligned(16)));
        memset(conv, 0, sizeof(conv));
        for (int i = 0; i < n; i++) {
            u32 c = pal[i], c16;
            if (bgr) c16 = ((c >> 3) & 0x1f) | ((c >> 6) & 0x3e0) | ((c >> 9) & 0x7c00);
            else c16 = ((c >> 19) & 0x1f) | ((c >> 6) & 0x3e0) | ((c << 7) & 0x7c00);
            c16 |= 0x8000;
            int k = i & 15;
            conv[0][i] = (k && !(c & nPS2GsPalMask)) ? c16 : 0;                   /* normal */
            conv[1][i] = (c & nPS2GsPalMask) ? 0 : c16;                           /* opaca */
            conv[2][i] = (k == 15) ? 0x8000 : 0;        /* solo sombra (negro) */
            conv[3][i] = (k == 0 || k == 15) ? 0 : c16; /* sin sombra */
        }
        for (int v = 0; v < 4; v++) {
            ad_begin(4);
            ad(GS_BITBLTBUF, GS_SETREG_BITBLTBUF(0, 0, 0, clut_vram / 256, 256 / 64, GS_PSM_CT16));
            ad(GS_TRXPOS, GS_SETREG_TRXPOS(0, 0, 0, v * R + row, 0));
            ad(GS_TRXREG, GS_SETREG_TRXREG(256, 1));
            ad(GS_TRXDIR, 0);
            pk_need(32 + 1);
            pp[0] = GIFTAG(32, 0, 0, 0, FLG_IMAGE, 0);
            pp[1] = 0;
            pp += 2;
            memcpy(pp, conv[v], 512);
            pp += 64;
        }
        need_texflush = 1;
    }
}

/* ------------------------------------------------------- frame --------- */
int gsr_render(void)
{
    if (!nPS2GsReady || !PS2GsList || !pPS2GsPalette) return 0;
    if (!gsr_ready && !gsr_prepare()) return 0;
    int W = nPS2GsWidth, H = nPS2GsHeight;
    if (W > RT_MAXW || H > RT_MAXH) return 0;
    int fbw = (W + 63) / 64;

    frame_no++;
    for (int i = 0; i < PS2GS_MAX_BANKS; i++) if (bank_map[i] && bank_gen[i] != PS2GsBanks[i].gen) {
        /* los codigos de este banco ya no valen lo mismo: olvidar sus casillas */
        bank_gen[i] = PS2GsBanks[i].gen;
        memset(bank_map[i], 0xff, bank_map_n[i] * 2);
        for (int k = 0; k < 2; k++) {
            gs_cache_t *c = k ? &cache16 : &cache8;
            for (int s = 0; s < c->nslots; s++) if ((c->owner[s] >> 24) == (u32)i + 1) c->owner[s] = 0;
        }
    }
    gsr_stat_quads += nPS2GsCount;
    pp = pk; run_tag = NULL; run_n = 0; need_texflush = 0;

    /* estado del contexto 2 */
    ad_begin(15);
    ad(GS_FRAME_2, GS_SETREG_FRAME(rt_vram / 8192, fbw, GS_PSM_CT32, 0));
    ad(GS_SCISSOR_2, GS_SETREG_SCISSOR(0, W - 1, 0, H - 1));
    ad(GS_XYOFFSET_2, GS_SETREG_XYOFFSET(2048 << 4, 2048 << 4));
    ad(GS_ZBUF_2, GS_SETREG_ZBUF(zb_vram / 8192, GS_PSMZ_32, 0));   /* el fondo pone z = 0 */
    ad(GS_TEST_2, GS_SETREG_TEST(1, 7, 0, 0, 0, 0, 1, 1));       /* alfa != 0, Z siempre */
    ad(GS_ALPHA_2, GS_SETREG_ALPHA(0, 1, 0, 1, 0));              /* (Cs-Cd)*As/128 + Cd */
    ad(GS_TEX1_2, GS_SETREG_TEX1(0, 0, 0, 0, 0, 0, 0));          /* sin filtro */
    ad(GS_CLAMP_2, GS_SETREG_CLAMP(0, 0, 0, 0, 0, 0));
    ad(GS_FBA_2, 0);
    ad(GS_PABE, 0);
    ad(GS_COLCLAMP, 1);
    ad(GS_DTHE, 0);
    ad(GS_PRMODECONT, 1);
    ad(GS_TEXA, GS_SETREG_TEXA(0, 0, 0x80));
    ad(GS_RGBAQ, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));

    /* fondo negro (y profundidad 0) */
    ad_begin(6);
    ad(GS_TEST_2, GS_SETREG_TEST(1, 7, 0, 0, 0, 0, 1, 1));
    ad(GS_PRIM, GS_SETREG_PRIM(GS_PRIM_PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 1, 0));
    ad(GS_RGBAQ, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
    ad(GS_XYZ2, GS_SETREG_XYZ2(2048 << 4, 2048 << 4, 0));
    ad(GS_XYZ2, GS_SETREG_XYZ2((2048 + W) << 4, (2048 + H) << 4, 0));
    ad(GS_ZBUF_2, GS_SETREG_ZBUF(zb_vram / 8192, GS_PSMZ_32, 1));

    int R;
    upload_palettes(&R);

    ad_begin(2);
    ad(GS_RGBAQ, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
    ad(GS_PRIM, GS_SETREG_PRIM(GS_PRIM_PRIM_SPRITE, 0, 1, 0, 1, 0, 1, 1, 0));

    int cur_cache = -1, cur_pal = -1, cur_var = -1, cur_ta = 0x80, cur_zmode = 0;
    int npal = nPS2GsPalettes > 512 ? 512 : nPS2GsPalettes;

    for (int i = 0; i < nPS2GsCount; i++) {
        PS2GsQuad *q = &PS2GsList[i];
        int bank = q->bank;
        /* modo de profundidad: 0 siempre sin apuntar, 1 siempre apuntando, 2 solo si es mayor */
        int zmode = ((q->flags & PS2GS_ZTEST) ? 2 : 0) | ((q->flags & PS2GS_ZWRITE) ? 1 : 0);     /* 3: compara y apunta */
        if (zmode != cur_zmode) {
            ad_begin(2);
            ad(GS_TEST_2, GS_SETREG_TEST(1, 7, 0, 0, 0, 0, 1, (zmode & 2) ? 3 : 1));
            ad(GS_ZBUF_2, GS_SETREG_ZBUF(zb_vram / 8192, GS_PSMZ_32, (zmode & 1) ? 0 : 1));
            cur_zmode = zmode;
        }
        if (bank == PS2GS_BANK_FILL) {
            /* rectangulo de un color (fondo) */
            u32 c = PS2GsFillColor(q->code), r, g, b;
            if (nPS2GsPalBGR) { r = c & 0xff; g = (c >> 8) & 0xff; b = (c >> 16) & 0xff; }
            else { r = (c >> 16) & 0xff; g = (c >> 8) & 0xff; b = c & 0xff; }
            ad_begin(6);
            ad(GS_PRIM, GS_SETREG_PRIM(GS_PRIM_PRIM_SPRITE, 0, 0, 0, 0, 0, 0, 1, 0));
            ad(GS_RGBAQ, GS_SETREG_RGBAQ((r >> 3) << 3, (g >> 3) << 3, (b >> 3) << 3, 0x80, 0));
            ad(GS_XYZ2, GS_SETREG_XYZ2((2048 + q->x) << 4, (2048 + q->y) << 4, q->z));
            ad(GS_XYZ2, GS_SETREG_XYZ2((2048 + q->x + q->w) << 4, (2048 + q->y + q->h) << 4, q->z));
            ad(GS_RGBAQ, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
            ad(GS_PRIM, GS_SETREG_PRIM(GS_PRIM_PRIM_SPRITE, 0, 1, 0, 1, 0, 1, 1, 0));
            continue;
        }
        if (bank == PS2GS_BANK_MIX8) {
            if (W > 320 || !pPS2GsMixFetch) continue;
            int s = mix_slot(q->code);
            if (need_texflush) { ad_begin(1); ad(GS_TEXFLUSH, 0); need_texflush = 0; }
            if (cur_cache != 2 || q->pal != cur_pal || cur_ta != 0x80) {
                ad_begin(3);
                ad(GS_TEXA, GS_SETREG_TEXA(0, 0, 0x80));
                ad(GS_TEXCLUT, GS_SETREG_TEXCLUT(256 / 64, 0, 1 * R + q->pal));      /* variante opaca */
                ad(GS_TEX0_2, GS_SETREG_TEX0((rt_vram + 40 * 8192) / 256, 512 / 64, GS_PSM_T8, 9, 9, 1, 1,
                                             clut_vram / 256, GS_PSM_CT16, 1, 0, 1));
                cur_cache = 2; cur_pal = q->pal; cur_var = -1; cur_ta = 0x80;
                gsr_stat_states++;
            }
            u32 tx = (s % MIX_COLS) * 16 + q->u, ty = (s / MIX_COLS) * 16 + q->v;
            ad_begin(4);
            ad(GS_UV, GS_SETREG_UV(tx << 4, ty << 4));
            ad(GS_XYZ2, GS_SETREG_XYZ2((2048 + q->x) << 4, (2048 + q->y) << 4, q->z));
            ad(GS_UV, GS_SETREG_UV((tx + q->w) << 4, (ty + q->h) << 4));
            ad(GS_XYZ2, GS_SETREG_XYZ2((2048 + q->x + q->w) << 4, (2048 + q->y + q->h) << 4, q->z));
            continue;
        }
        if (bank == PS2GS_BANK_BITMAP) {
            /* lineas pintadas por el procesador: se suben a la parte de la zona de la
               imagen del juego que sobra (320 x 224 solo usa 35 paginas de las 64) */
            u64 *tag = (u64 *)(uintptr_t)q->code - 2;
            u32 bm = rt_vram + 35 * 8192;
            int qw = q->w * q->h / 8;
            if (W != 320 || q->w != 320 || q->y + q->h > 224) continue;
            ad_begin(4);
            ad(GS_BITBLTBUF, GS_SETREG_BITBLTBUF(0, 0, 0, bm / 256, 320 / 64, GS_PSM_CT16));
            ad(GS_TRXPOS, GS_SETREG_TRXPOS(0, 0, 0, q->y, 0));
            ad(GS_TRXREG, GS_SETREG_TRXREG(q->w, q->h));
            ad(GS_TRXDIR, 0);
            pk_flush(0);
            tag[0] = GIFTAG(qw, 0, 0, 0, FLG_IMAGE, 0); tag[1] = 0;
            dma_send(tag, qw + 1);
            ad_begin(5);
            ad(GS_TEXFLUSH, 0);
            ad(GS_TEXA, GS_SETREG_TEXA(0, 0, 0x80));
            ad(GS_TEX0_2, GS_SETREG_TEX0(bm / 256, 320 / 64, GS_PSM_CT16, 9, 8, 1, 1, 0, 0, 0, 0, 0));
            ad(GS_UV, GS_SETREG_UV(0, q->y << 4));
            ad(GS_XYZ2, GS_SETREG_XYZ2(2048 << 4, (2048 + q->y) << 4, q->z));
            ad_begin(2);
            ad(GS_UV, GS_SETREG_UV(q->w << 4, (q->y + q->h) << 4));
            ad(GS_XYZ2, GS_SETREG_XYZ2((2048 + q->w) << 4, (2048 + q->y + q->h) << 4, q->z));
            cur_cache = -1; cur_ta = 0x80;
            need_texflush = 0;
            continue;
        }
        PS2GsBank *b = &PS2GsBanks[bank];
        if (!bank_map[bank] || q->code >= bank_map_n[bank]) continue;
        gs_cache_t *c = (b->tw == 16) ? &cache16 : &cache8;
        if (b->tw != c->tw || b->th != c->th) continue;      /* tamano no soportado */
        int slot = get_slot(c, bank, q->code);
        int pal = q->pal;
        if (pal >= npal) pal %= (npal ? npal : 1);
        int var = (q->flags & PS2GS_VAR_MASK) >> 2;
        int ci = (c == &cache16);

        if (need_texflush) { ad_begin(1); ad(GS_TEXFLUSH, 0); need_texflush = 0; }
        /* alfa de los colores: 0x80 opaco; menos, transparente (o sombra) */
        int ta = ((var == 2) || (q->flags & PS2GS_SHADOWALL)) ? nPS2GsShadowAlpha : q->a ? q->a : 0x80;
        if (ci != cur_cache || pal != cur_pal || var != cur_var || ta != cur_ta) {
            int n = 2 + (ta != cur_ta);
            ad_begin(n);
            if (ta != cur_ta) {
                ad(GS_TEXA, GS_SETREG_TEXA(0, 0, ta));
                cur_ta = ta;
            }
            ad(GS_TEXCLUT, GS_SETREG_TEXCLUT(256 / 64, pal & 15, var * R + (pal >> 4)));
            ad(GS_TEX0_2, GS_SETREG_TEX0(c->vram / 256, 1024 / 64, GS_PSM_T4, 10, c->texh_log2, 1, 1,
                                         clut_vram / 256, GS_PSM_CT16, 1, 0, 1));
            cur_cache = ci; cur_pal = pal; cur_var = var;
            gsr_stat_states++;
        }

        u32 pos = c->pos[slot], ox = pos & 0xffff, oy = pos >> 16;      /* en 1/16 de texel */
        u32 U0 = ox + q->u * 16, U1 = U0 + q->su * 16, V0 = oy + q->v * 16, V1 = V0 + q->sv * 16;
        if (q->flags & PS2GS_FRACUV) {
            U0 = ox + q->u * 2; U1 = U0 + q->su * 2; V0 = oy + q->v * 2; V1 = V0 + q->sv * 2;
            if (q->flags & PS2GS_FLIPX) { u32 t = U0, d = (U1 - U0) / q->w; U0 = U1 - d; U1 = t - d; }
            if (q->flags & PS2GS_FLIPY) { u32 t = V0, d = (V1 - V0) / q->h; V0 = V1 - d; V1 = t - d; }
        } else {
            if (q->flags & PS2GS_FLIPX) { u32 t = U0; U0 = U1 - 1; U1 = t - 1; }
            if (q->flags & PS2GS_FLIPY) { u32 t = V0; V0 = V1 - 1; V1 = t - 1; }
        }
        u32 X0 = (2048 + q->x) << 4, Y0 = (2048 + q->y) << 4;
        u32 X1 = (2048 + q->x + q->w) << 4, Y1 = (2048 + q->y + q->h) << 4;

        if (!run_tag || run_n >= 32000) {
            run_close();
            pk_need(1 + 2 * 64);
            run_tag = pp;
            pp[1] = 0x5353;                 /* UV, XYZ2, UV, XYZ2 */
            pp += 2;
        } else if ((pp - pk) / 2 + 2 + 2 > PK_QW) {
            pk_flush(0);                    /* cierra la etiqueta y empieza otra */
            run_tag = pp;
            pp[1] = 0x5353;
            pp += 2;
        }
        pp[0] = GS_SETREG_UV(U0, V0);
        pp[1] = GS_SETREG_XYZ2(X0, Y0, q->z);
        pp[2] = GS_SETREG_UV(U1, V1);
        pp[3] = GS_SETREG_XYZ2(X1, Y1, q->z);
        pp += 4;
        run_n++;
    }
    /* la imagen se va a usar como textura: vaciar la cache de texturas; y
       dejar TEXA como lo tiene gsKit */
    ad_begin(2);
    ad(GS_TEXFLUSH, 0);
    ad(GS_TEXA, GS_SETREG_TEXA(0, 0, 0x80));
    pk_flush(1);
    return 1;
}

void gsr_target(GSTEXTURE *t)
{
    memset(t, 0, sizeof(*t));
    t->Width = nPS2GsWidth;
    t->Height = nPS2GsHeight;
    t->PSM = GS_PSM_CT32;
    t->Vram = rt_vram;
    t->TBW = (nPS2GsWidth + 63) / 64;
}

/* primera direccion de la zona del GS: libre cuando dibuja el procesador */
u32 gsr_vram_base(void) { return rt_vram; }
