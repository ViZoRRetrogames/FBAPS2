/*
 * FBA-PS2 - Fase 2
 * Frontend de PS2 para el nucleo FinalBurn Alpha (base FBA4PSP, FB Alpha 0.2.96.86)
 *
 *  - Menu con los juegos soportados que hay en mass:/FBA/roms
 *  - Carga de ROMs desde .zip (con padre) por CRC
 *  - Video: framebuffer RGB1555 del nucleo -> textura GS, con rotacion para juegos verticales
 *  - Mando 1 y 2, sonido con audsrv
 */

#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopcontrol.h>
#include <sbv_patches.h>
#include <libpad.h>
#include <audsrv.h>
#include <libcdvd.h>
#include <osd_config.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <gsToolkit.h>
#include <gsTexManager.h>
#include "gsrender.h"
#include "ps2_gslist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <malloc.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <ctype.h>
#include <math.h>

#include <zlib.h>
#include <unzip.h>

#include "burnint.h"
#include "font8x8_basic.h"
#include <elf-loader.h>

/* lista de todos los juegos de todas las familias (cada familia es un ELF) */
struct AllGame { const char *name, *parent, *board, *full, *year, *manu, *sys; unsigned char fam, working; };
#include "allgames.h"
extern "C" const int app_family;        /* familia de este ELF (fam_*.c) */
static char app_dir[256] = "mass:/FBA/";
static const char *autostart_game = NULL;

#define APP_VER_SHORT "v0.46"                      /* unico sitio donde se cambia la version */
#define APP_VERSION APP_VER_SHORT " BETA (FBA 0.2.97.44)"

#define ROM_DIR "mass:/FBA/roms"

/* ================================================================ IRX === */

#define IRX_DECL(name) extern "C" unsigned char name##_irx[]; extern "C" unsigned int size_##name##_irx;
IRX_DECL(iomanX) IRX_DECL(fileXio) IRX_DECL(sio2man) IRX_DECL(padman)
IRX_DECL(usbd) IRX_DECL(bdm) IRX_DECL(bdmfs_fatfs) IRX_DECL(usbmass_bd)
IRX_DECL(libsd) IRX_DECL(audsrv)

extern "C" { int __iomanX_id = -1; int __fileXio_id = -1; int fileXioInit(void); }

struct irx_status_t { const char *name; int id; };
static irx_status_t g_irx[12];
static int g_irx_count = 0;

static int load_irx(const char *name, unsigned char *buf, unsigned int size)
{
    int res = 0;
    int id = SifExecModuleBuffer(buf, size, 0, NULL, &res);
    g_irx[g_irx_count].name = name;
    g_irx[g_irx_count].id = id;
    g_irx_count++;
    return id;
}

static void reset_iop(void)
{
    SifInitRpc(0);
    while (!SifIopReset(NULL, 0)) {}
    while (!SifIopSync()) {}
    SifInitRpc(0);
    sbv_patch_enable_lmb();
    sbv_patch_disable_prefix_check();
}

static void load_modules(void)
{
    __iomanX_id = load_irx("iomanX", iomanX_irx, size_iomanX_irx);
    __fileXio_id = load_irx("fileXio", fileXio_irx, size_fileXio_irx);
    if (__fileXio_id >= 0) fileXioInit();
    load_irx("sio2man", sio2man_irx, size_sio2man_irx);
    load_irx("padman", padman_irx, size_padman_irx);
    load_irx("bdm", bdm_irx, size_bdm_irx);
    load_irx("bdmfs_fatfs", bdmfs_fatfs_irx, size_bdmfs_fatfs_irx);
    load_irx("usbd", usbd_irx, size_usbd_irx);
    load_irx("usbmass_bd", usbmass_bd_irx, size_usbmass_bd_irx);
    load_irx("libsd", libsd_irx, size_libsd_irx);
    load_irx("audsrv", audsrv_irx, size_audsrv_irx);
}

/* ================================================================ LOG === */

/* Fecha y hora de la consola (el reloj de la PS2 guarda la hora de Japon,
   UTC+9; se convierte con la zona horaria configurada en el menu del sistema) */
static void ps2_datetime(char *out, int n)
{
    sceCdCLOCK c;
    memset(&c, 0, sizeof(c));
    if (!sceCdReadClock(&c)) { snprintf(out, n, "(sin hora)"); return; }
#define BCD(x) ((((x) >> 4) & 0xf) * 10 + ((x) & 0xf))
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = BCD(c.year) + 100;
    t.tm_mon = BCD(c.month & 0x1f) - 1;
    t.tm_mday = BCD(c.day);
    t.tm_hour = BCD(c.hour);
    t.tm_min = BCD(c.minute);
    t.tm_sec = BCD(c.second);
#undef BCD
    time_t tt = mktime(&t);                       /* newlib sin TZ: se trata como UTC */
    tt -= 9 * 3600;                               /* JST -> UTC */
    tt += configGetTimezone() * 60;               /* zona horaria del sistema */
    if (configIsDaylightSavingEnabled()) tt += 3600;
    struct tm *l = gmtime(&tt);
    strftime(out, n, "%d/%m/%Y %H:%M:%S", l);
}

/* El log ya no se borra al arrancar: cada sesion se anade al final con su
   fecha y hora. Si pasa de 512 KB se empieza de nuevo. El archivo se abre y
   se cierra en cada escritura para que quede guardado aunque se apague la
   consola sin salir del programa. */
static int g_log_ok = 0;
static void log_open(void)
{
    mkdir("mass:/FBA", 0777);
    struct stat st;
    const char *mode = "a";
    if (stat("mass:/FBA/fba_log.txt", &st) == 0 && st.st_size > 512 * 1024) mode = "w";
    FILE *f = fopen("mass:/FBA/fba_log.txt", mode);
    if (!f) return;
    char dt[40];
    ps2_datetime(dt, sizeof(dt));
    fprintf(f, "\n==================== %s ====================\n", dt);
    fclose(f);
    g_log_ok = 1;
}
/* Durante la partida el log se guarda en memoria y se escribe al salir del
   juego: escribir en el USB en mitad de la partida provoca tirones. */
static char g_logbuf[48 * 1024];
static int g_loglen = 0;
static int g_log_buffered = 0;

static void log_flush(void)
{
    if (!g_loglen) return;
    FILE *f = fopen("mass:/FBA/fba_log.txt", "a");
    if (f) { fwrite(g_logbuf, 1, g_loglen, f); fclose(f); }
    g_loglen = 0;
}

static void logf_(const char *fmt, ...)
{
    if (!g_log_ok) return;
    va_list ap;
    va_start(ap, fmt);
    if (g_log_buffered) {
        int room = (int)sizeof(g_logbuf) - g_loglen;
        if (room > 256) {
            int n = vsnprintf(g_logbuf + g_loglen, room, fmt, ap);
            if (n > 0) g_loglen += (n < room) ? n : room - 1;
        }
        va_end(ap);
        return;
    }
    FILE *f = fopen("mass:/FBA/fba_log.txt", "a");
    if (f) { vfprintf(f, fmt, ap); fclose(f); }
    va_end(ap);
}

/* ============================================================== VIDEO === */

static GSGLOBAL *gsGlobal;

struct vmode_t { const char *name; s16 mode; s16 interlace; s16 field; int w, h; };
static const vmode_t vmodes[] = {
    {"PAL 50Hz",  GS_MODE_PAL,      GS_INTERLACED,    GS_FIELD, 640, 512},
    {"NTSC 60Hz", GS_MODE_NTSC,     GS_INTERLACED,    GS_FIELD, 640, 480},
    {"480p 60Hz", GS_MODE_DTV_480P, GS_NONINTERLACED, GS_FRAME, 640, 480},
    /* sin entrelazar, como las placas y consolas de la epoca (teles de tubo) */
    {"240p 60Hz", GS_MODE_NTSC,     GS_NONINTERLACED, GS_FRAME, 640, 240},
    {"288p 50Hz", GS_MODE_PAL,      GS_NONINTERLACED, GS_FRAME, 640, 256},
};
#define NUM_VMODES 5
/* 240p / 288p: la mitad de lineas */
static int video_lowres(void) { return gsGlobal->Interlace == GS_NONINTERLACED && gsGlobal->Mode != GS_MODE_DTV_480P; }
static int cur_vmode = 0;
static int video_full = 0;              /* la ventana ocupa toda la zona visible (imagen "Completa") */
static int measure_hz_pending = 1;
static void measure_hz(void);

static int cfg_offx = 0, cfg_offy = 0;   /* ajuste de posicion de la imagen */

/* Con los 60 Hz forzados la tele coloca la imagen en otro sitio que a 50 Hz:
   ese modo lleva su propia posicion. */
#define OFF_NONE -999
static int cfg_offx60 = OFF_NONE, cfg_offy60 = OFF_NONE;
static int g_forced60 = 0;
static volatile int disp_dby = 0;        /* lineas de arriba de la imagen que no se muestran */
static int *cur_offx(void) { return g_forced60 ? &cfg_offx60 : &cfg_offx; }
static int *cur_offy(void) { return g_forced60 ? &cfg_offy60 : &cfg_offy; }

/* Imagen expandida: el lienzo ocupa toda la senal y la imagen se estira entre
   cuatro bordes que ajusta el usuario, porque cada tele esconde un trozo
   distinto por cada lado. En 1/576 del lienzo: izquierda, arriba, derecha, abajo.
   Un juego de bordes por forma de salida: 0 normal, 1 con 60 Hz forzados, 2 480p */
static int cfg_edge[3][4] = { { 14, 14, 14, 14 }, { 14, 14, 14, 14 }, { 0, 0, 0, 0 } };
static int cfg_edge_ok[3];               /* ya los ha ajustado el usuario */
static int edge_set(void) { return cur_vmode == 2 ? 2 : g_forced60 ? 1 : 0; }
static void edge_move(int corner, int dx, int dy)
{
    int *e = cfg_edge[edge_set()], *x = &e[corner * 2], *y = &e[corner * 2 + 1];
    *x += corner ? -dx : dx; *y += corner ? -dy : dy;
    if (*x < 0) *x = 0; if (*x > 110) *x = 110;
    if (*y < 0) *y = 0; if (*y > 110) *y = 110;
    cfg_edge_ok[edge_set()] = 1;
}
static void edge_rect(float *x0, float *y0, float *x1, float *y1)
{
    const int *e = cfg_edge[edge_set()];
    float kx = gsGlobal->Width / 576.0f, ky = gsGlobal->Height / 576.0f;
    *x0 = (float)(int)(e[0] * kx + 0.5f); *y0 = (float)(int)(e[1] * ky + 0.5f);
    *x1 = gsGlobal->Width - (float)(int)(e[2] * kx + 0.5f); *y1 = gsGlobal->Height - (float)(int)(e[3] * ky + 0.5f);
}

static void video_apply_offset(void)
{
    if (g_forced60) {
        if (cfg_offx60 == OFF_NONE) cfg_offx60 = cfg_offx;
        if (cfg_offy60 == OFF_NONE) cfg_offy60 = cfg_offy - 20;   /* medido en una consola PAL por RGB */
    }
    int ox = *cur_offx() * 8, oy = *cur_offy() * (video_lowres() ? 1 : 2), crop = 0;
    if (video_full) { ox = 0; oy = g_forced60 ? (video_lowres() ? -20 : -40) : 0; }   /* expandida: se colocan los bordes, no la ventana */
    if (gsGlobal->StartX + ox < 0) ox = -gsGlobal->StartX;
    if (gsGlobal->StartY + oy < 0) {
        /* no se puede empezar antes de la linea 0: lo que falta se quita del
           borde negro de arriba de la imagen */
        crop = -(gsGlobal->StartY + oy) & ~1;
        if (crop > 48) crop = 48;
        oy = -gsGlobal->StartY;
    }
    gsKit_set_display_offset(gsGlobal, ox, oy);
    disp_dby = crop;
    if (crop) {
        int dx = gsGlobal->StartX + gsGlobal->StartXOffset, dy = gsGlobal->StartY + gsGlobal->StartYOffset;
        GS_SET_DISPLAY1(dx, dy, gsGlobal->MagH, gsGlobal->MagV, gsGlobal->DW - 1, gsGlobal->DH - 1 - crop);
        GS_SET_DISPLAY2(dx, dy, gsGlobal->MagH, gsGlobal->MagV, gsGlobal->DW - 1, gsGlobal->DH - 1 - crop);
    }
}

/* Cambio de modo reiniciando gsKit desde cero (cambiar los campos en caliente
   dejaba la imagen descolocada al volver de 60 a 50 Hz) */
static int cfg_size = 1;     /* 1: normal (4:3), 2: expandida hasta los bordes que marca el usuario */
static void video_set_mode(int m)
{
    /* Se reutiliza la misma estructura de gsKit: destruirla y crearla de nuevo
       fragmentaba la memoria (se perdian ~11 MB y los juegos grandes ya no
       cabian). gsKit_init_screen reprograma el modo y reparte la VRAM desde 0. */
    cur_vmode = m;
    gsKit_queue_exec(gsGlobal);
    gsGlobal->ActiveBuffer = 1;
    gsGlobal->EvenOrOdd = 0;
    gsGlobal->PSM = GS_PSM_CT16S;     /* 16 bits: deja VRAM para que el GS dibuje los juegos */
    gsGlobal->PSMZ = GS_PSMZ_16S;
    gsGlobal->ZBuffering = GS_SETTING_OFF;
    gsGlobal->DoubleBuffering = GS_SETTING_ON;
    gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
    gsGlobal->Mode = vmodes[m].mode;
    gsGlobal->Interlace = vmodes[m].interlace;
    gsGlobal->Field = vmodes[m].field;
    gsGlobal->Width = vmodes[m].w;
    gsGlobal->Height = vmodes[m].h;
    video_full = cfg_size == 2 && m != 2;
    if (video_full) {
        /* 640 x 512 no llena la tele: quedaba siempre un marco negro. 576 puntos
           cinco veces mas anchos son justo los 2880 de una linea entera, y el alto
           pasa a ser el de toda la zona visible. Ocupa casi la misma VRAM. */
        gsGlobal->Width = 576;
        gsGlobal->Height = (m == 0) ? 576 : (m == 4) ? 288 : vmodes[m].h;
    }
    gsKit_init_screen(gsGlobal);
    gsr_vram_setup(gsGlobal);         /* imagen del juego, paletas y graficos para el GS */
    gsKit_TexManager_init(gsGlobal);
    gsKit_mode_switch(gsGlobal, GS_ONESHOT);
    g_forced60 = 0;
    video_apply_offset();
    measure_hz_pending = 1;
}

/* contadores del propio EE: fallos de cache de codigo (0) y de datos (1).
   Se ponen a cero cada segundo para que nunca lleguen al bit 31 (excepcion). */
static inline void hwperf_start(void)
{
    u32 off = 0, z = 0, on = 0x80000000u | (6u << 15) | (0xFu << 11) | (6u << 5) | (0xFu << 1);
    __asm__ __volatile__("mtps %0, 0\n sync.p\n mtpc %1, 0\n mtpc %1, 1\n sync.p\n mtps %2, 0\n sync.p\n" :: "r"(off), "r"(z), "r"(on));
}
static inline void hwperf_stop(u32 *i, u32 *d)
{
    u32 off = 0, a, b;
    __asm__ __volatile__("mtps %2, 0\n sync.p\n mfpc %0, 0\n mfpc %1, 1\n sync.p\n" : "=&r"(a), "=&r"(b) : "r"(off));
    *i = a & 0x7fffffff; *d = b & 0x7fffffff;
}
static int cfg_rate_idx = 1;
static int cfg_autoskip = 0;     /* el objetivo es que vaya fluido sin saltarse nada: solo si el usuario lo pide */
extern "C++" INT32 bSekC68KEnabled;
/* esperas activas (ver c68k.c y z80.cpp) */
extern "C" int c68k_idle_on; extern "C" unsigned int c68k_idle_cycles;
extern "C++" int z80_idle_on; extern "C++" unsigned int z80_idle_cycles;
extern "C++" int ps2cpu_idle_on; extern "C++" unsigned int ps2cpu_idle_cycles;   /* 6809, HD6309, Konami, HuC6280 */
static int cfg_idle = 1;
static int cfg_gs = 1;          /* el GS dibuja los juegos que lo soportan */
extern "C" void C68KPreInitPS2(void);
static int cfg_60 = 1;       /* 60 Hz escribiendo en el GS si la consola ignora el modo NTSC */
static int cfg_tvsync = 0;   /* 1: un frame de juego por refresco (en PAL el juego va al 83%) */
static const int core_rates_cfg[] = {22050, 32000, 44100, 48000};

/* Configuracion legible: una linea "clave = valor" por ajuste, con comentarios */
static void video_save_mode(void)
{
    FILE *f = fopen("mass:/FBA/fba.cfg", "w");
    if (!f) return;
    fprintf(f, "# Configuracion de FBA-PS2 (se puede editar a mano)\n");
    fprintf(f, "# modo_video: 0 = PAL 50Hz, 1 = NTSC 60Hz, 2 = 480p 60Hz, 3 = 240p 60Hz, 4 = 288p 50Hz\n");
    fprintf(f, "modo_video = %d\n", cur_vmode);
    fprintf(f, "# forzar_60hz: 1 = si la consola ignora el modo NTSC, poner 60 Hz a la fuerza (0 si la tele no lo admite)\n");
    fprintf(f, "forzar_60hz = %d\n", cfg_60);
    fprintf(f, "# sonido_hz: 22050, 32000, 44100 o 48000 (mas alto = mejor sonido pero mas lento)\n");
    fprintf(f, "sonido_hz = %d\n", core_rates_cfg[cfg_rate_idx]);
    fprintf(f, "# saltar_frames: 0 = se dibuja todo; 1 = si va justo se saltan imagenes\n");
    fprintf(f, "saltar_frames = %d\n", cfg_autoskip);
    fprintf(f, "# posicion de la imagen en la tele (L2 + cruceta durante el juego)\n");
    fprintf(f, "desplazamiento_x = %d\n", cfg_offx);
    fprintf(f, "desplazamiento_y = %d\n", cfg_offy);
    if (cfg_offy60 != OFF_NONE) {
        fprintf(f, "# posicion de la imagen con los 60 Hz forzados\n");
        fprintf(f, "desplazamiento60_x = %d\n", cfg_offx60);
        fprintf(f, "desplazamiento60_y = %d\n", cfg_offy60);
    }
    fprintf(f, "# imagen: normal (4:3) o expandida (estirada hasta los bordes de la tele)\n");
    fprintf(f, "imagen = %s\n", cfg_size == 2 ? "expandida" : "normal");
    fprintf(f, "# bordes de la imagen expandida (izquierda, arriba, derecha, abajo); se ajustan en Opciones > Ajustar bordes\n");
    for (int i = 0; i < 3; i++) if (cfg_edge_ok[i]) fprintf(f, "bordes%d = %d,%d,%d,%d\n", i, cfg_edge[i][0], cfg_edge[i][1], cfg_edge[i][2], cfg_edge[i][3]);
    fprintf(f, "# ritmo_tele: 1 = un frame por refresco (solo NTSC/480p)\n");
    fprintf(f, "ritmo_tele = %d\n", cfg_tvsync);
    fprintf(f, "# nucleo_68000: c68k (rapido) o musashi\n");
    fprintf(f, "nucleo_68000 = %s\n", bSekC68KEnabled ? "c68k" : "musashi");
    fprintf(f, "# saltar_esperas: 1 = no emular los ratos en que la CPU del juego solo espera (mucho mas rapido)\n");
    fprintf(f, "saltar_esperas = %d\n", cfg_idle);
    fprintf(f, "# dibujo_gs: 1 = el chip grafico dibuja los juegos que lo soportan (mucho mas rapido)\n");
    fprintf(f, "dibujo_gs = %d\n", cfg_gs);
    fclose(f);
}

static int video_load_mode(void)
{
    int m = -1;
    FILE *f = fopen("mass:/FBA/fba.cfg", "r");
    if (!f) return -1;
    char line[160];
    while (fgets(line, sizeof(line), f)) {
        char *h = strchr(line, '#'); if (h) *h = 0;
        char *eq = strchr(line, '=');
        if (!eq) {
            /* formato antiguo: numeros en una sola linea */
            int mm, r, a, ox, oy, ts = 0, mus = 0;
            if (sscanf(line, "%d %d %d %d %d %d %d", &mm, &r, &a, &ox, &oy, &ts, &mus) >= 5) {
                m = mm; if (r >= 0 && r < 4) cfg_rate_idx = r;
                cfg_autoskip = a ? 1 : 0; cfg_offx = ox; cfg_offy = oy;
                cfg_tvsync = ts ? 1 : 0; bSekC68KEnabled = mus ? 0 : 1;
            }
            continue;
        }
        *eq = 0;
        char key[64], val[64];
        if (sscanf(line, " %63s", key) != 1 || sscanf(eq + 1, " %63s", val) != 1) continue;
        int iv = atoi(val);
        if (!strcmp(key, "modo_video")) m = iv;
        else if (!strcmp(key, "sonido_hz")) { for (int i = 0; i < 4; i++) if (core_rates_cfg[i] == iv) cfg_rate_idx = i; }
        else if (!strcmp(key, "saltar_frames")) cfg_autoskip = iv ? 1 : 0;
        else if (!strcmp(key, "desplazamiento_x")) { if (iv > -60 && iv < 60) cfg_offx = iv; }
        else if (!strcmp(key, "desplazamiento_y")) { if (iv > -60 && iv < 60) cfg_offy = iv; }
        else if (!strcmp(key, "desplazamiento60_x")) { if (iv > -60 && iv < 60) cfg_offx60 = iv; }
        else if (!strcmp(key, "desplazamiento60_y")) { if (iv > -60 && iv < 60) cfg_offy60 = iv; }
        else if (!strcmp(key, "forzar_60hz")) cfg_60 = iv ? 1 : 0;
        else if (!strcmp(key, "tamano_imagen")) cfg_size = iv == 2 ? 2 : 1;       /* versiones anteriores */
        else if (!strcmp(key, "imagen")) cfg_size = strcasecmp(val, "expandida") ? 1 : 2;
        else if (!strncmp(key, "bordes", 6) && key[6] >= '0' && key[6] <= '2') {
            int e[4], k = key[6] - '0', ok = sscanf(eq + 1, " %d , %d , %d , %d", &e[0], &e[1], &e[2], &e[3]) == 4;
            for (int i = 0; i < 4 && ok; i++) if (e[i] < 0 || e[i] > 110) ok = 0;
            if (ok) { memcpy(cfg_edge[k], e, sizeof(e)); cfg_edge_ok[k] = 1; }
        }
        else if (!strcmp(key, "ritmo_tele")) cfg_tvsync = iv ? 1 : 0;
        else if (!strcmp(key, "nucleo_68000")) bSekC68KEnabled = strcasecmp(val, "musashi") ? 1 : 0;
        else if (!strcmp(key, "saltar_esperas")) cfg_idle = iv ? 1 : 0;
        else if (!strcmp(key, "dibujo_gs")) cfg_gs = iv ? 1 : 0;
    }
    fclose(f);
    return (m >= 0 && m < NUM_VMODES) ? m : -1;
}

/* Zona de memoria para el nucleo: se reserva una vez al arrancar el bloque
   libre mas grande menos un margen para el sistema. Todos los juegos sacan su
   memoria de ahi y al salir queda entera, asi no se fragmenta nunca. */
extern "C++" void BurnPS2ArenaSetup(void *base, UINT32 size);
extern UINT32 nBurnPS2ArenaPeak;
static unsigned int arena_bytes = 0;
/* Bloque libre mas grande (aproximado): lo que queda entre el final del
   monton que ya usa malloc y EndOfHeap(), mas el trozo libre de arriba.
   No se prueba con malloc: al arrancar, malloc llega a dar bloques que se
   salen del monton (se meterian en la pila). */
static unsigned int largest_free_block(void)
{
    unsigned int heap_end = (unsigned int)EndOfHeap();
    unsigned int brk = (unsigned int)sbrk(0);
    struct mallinfo mi = mallinfo();
    unsigned int top = heap_end > brk ? heap_end - brk : 0;
    return top + (unsigned int)mi.keepcost;
}
static void arena_reserve(void)
{
    const unsigned int margin = 1536u << 10;   /* para el sistema: Z80/68000, ficheros, textura, sonido */
    unsigned int big = largest_free_block();
    unsigned int heap_end = (unsigned int)EndOfHeap();
    if (big > margin + (4u << 20)) {
        /* si el bloque no cabe (o se sale del monton), se prueba algo mas pequeno */
        for (arena_bytes = big - margin; arena_bytes > (4u << 20); arena_bytes -= 256u << 10) {
            void *p = malloc(arena_bytes);
            if (p && (unsigned int)p + arena_bytes <= heap_end) { BurnPS2ArenaSetup(p, arena_bytes); break; }
            if (p) free(p);
        }
        if (arena_bytes <= (4u << 20)) arena_bytes = 0;
    }
    logf_("Memoria: zona para juegos %.1f MB (bloque libre era %.1f MB)\n", arena_bytes / 1048576.0, big / 1048576.0);
}

static void video_init(void)
{
    /* colas de dibujo pequenas: solo se dibuja una textura y el texto del menu
       (las de serie ocupan 2.25 MB que hacen falta para los juegos) */
    gsGlobal = gsKit_init_global_custom(256 * 1024, 32 * 1024);
    gsGlobal->PSM = GS_PSM_CT16S;     /* 16 bits: deja VRAM para que el GS dibuje los juegos */
    gsGlobal->PSMZ = GS_PSMZ_16S;
    gsGlobal->ZBuffering = GS_SETTING_OFF;
    gsGlobal->DoubleBuffering = GS_SETTING_ON;
    gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gsGlobal);
    gsr_vram_setup(gsGlobal);         /* imagen del juego, paletas y graficos para el GS */
    gsKit_TexManager_init(gsGlobal);
    gsKit_mode_switch(gsGlobal, GS_ONESHOT);
    cur_vmode = (gsGlobal->Mode == GS_MODE_NTSC) ? 1 : 0;
    if (cur_vmode == 1) video_set_mode(1);   /* NTSC a 640x480 sin franja negra */
}

/* Dibuja una textura en pantalla.
 * rot: 0 normal, 1 girar 90 a la derecha, 2 girar 90 a la izquierda
 * dst_aspect: relacion de aspecto de la imagen final (4:3 = 1.333, vertical 3:4 = 0.75) */
static int draw_is_game = 0;     /* el tamano elegido solo se aplica a los juegos, no al menu */
static void draw_texture_ex(GSTEXTURE *tex, int src_w, int src_h, int rot, float dst_aspect, int filter, int managed);
static void draw_texture(GSTEXTURE *tex, int src_w, int src_h, int rot, float dst_aspect, int filter)
{
    draw_texture_ex(tex, src_w, src_h, rot, dst_aspect, filter, 1);
}
/* managed = 0: la textura ya esta en la VRAM (la imagen que pinta el GS) */
static void draw_texture_ex(GSTEXTURE *tex, int src_w, int src_h, int rot, float dst_aspect, int filter, int managed)
{
    float sw = gsGlobal->Width, sh = gsGlobal->Height;
    float mx = sw * 0.05f, my = sh * 0.05f;          /* margen de overscan */
    float aw = sw - 2 * mx, ah = sh - 2 * my;          /* area util, que en la tele es 4:3 */
    float w = aw, h = ah;
    float screen_aspect = 4.0f / 3.0f;
    if (dst_aspect < screen_aspect) w = aw * dst_aspect / screen_aspect;
    else if (dst_aspect > screen_aspect) h = ah * screen_aspect / dst_aspect;
    if (draw_is_game) {
        if (cfg_size != 2) { w = w * sw / aw; h = h * sh / ah; }   /* sin el margen de los bordes */
        if (cfg_size != 2 && rot == 0 && video_lowres()) {
            /* 240p / 288p: cada linea del juego es una linea de la tele, sin escalar */
            w = sw;
            if (src_h <= sh) h = src_h;
        }
    }
    float x0 = (sw - w) / 2, y0 = (float)(int)((sh - h) / 2), x1 = x0 + w, y1 = y0 + h;
    if (draw_is_game && cfg_size == 2) { edge_rect(&x0, &y0, &x1, &y1); w = x1 - x0; h = y1 - y0; }

    tex->Filter = filter ? GS_FILTER_LINEAR : GS_FILTER_NEAREST;
    if (managed) {
        gsKit_TexManager_invalidate(gsGlobal, tex);
        gsKit_TexManager_bind(gsGlobal, tex);
    }
    u64 col = GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0);
    float U = src_w, V = src_h;
    if (rot == 0) {
        /* con filtro, el centro de cada pixel de pantalla cae en el centro del suyo */
        float hu = filter ? 0.5f * src_w / w : 0.0f, hv = filter ? 0.5f * src_h / h : 0.0f;
        gsKit_prim_sprite_texture(gsGlobal, tex, x0, y0, hu, hv, x1, y1, U + hu, V + hv, 2, col);
    } else if (rot == 1) {
        /* 90 grados horario: la esquina sup-izq de pantalla muestra la inf-izq del origen */
        gsKit_prim_quad_texture(gsGlobal, tex,
                                x0, y0, 0.0f, V,
                                x1, y0, 0.0f, 0.0f,
                                x0, y1, U, V,
                                x1, y1, U, 0.0f, 2, col);
    } else {
        /* 90 grados antihorario */
        gsKit_prim_quad_texture(gsGlobal, tex,
                                x0, y0, U, 0.0f,
                                x1, y0, U, V,
                                x0, y1, 0.0f, 0.0f,
                                x1, y1, 0.0f, V, 2, col);
    }
}

static void video_flip(void)
{
    gsKit_queue_exec(gsGlobal);
    gsKit_sync_flip(gsGlobal);
    gsKit_TexManager_nextFrame(gsGlobal);
}


/* ============================================================ TIMER ===== */

/* Contador de ciclos del EE (294.912 MHz). Se acumula en 64 bits. */
static inline u32 cpu_ticks(void) { u32 c; __asm__ __volatile__("mfc0 %0, $9" : "=r"(c)); return c; }
static u64 g_tick_acc = 0;
static u32 g_tick_last = 0;
static u64 ticks64(void)
{
    u32 t = cpu_ticks();
    g_tick_acc += (u32)(t - g_tick_last);
    g_tick_last = t;
    return g_tick_acc;
}
#define TICKS_PER_SEC 294912000.0
static double now_sec(void) { return ticks64() / TICKS_PER_SEC; }

/* frecuencia real medida de la tele (Hz) */
static float g_hz = 60.0f;

/* ---- cambio de imagen en la interrupcion de vsync (durante el juego) ----
   El bucle dibuja en el buffer oculto, pide el cambio y sigue trabajando; la
   interrupcion lo muestra en el siguiente refresco (sin cortes ni esperas). */
static volatile int vs_count = 0;      /* refrescos contados */
static volatile int flip_req = -1;     /* buffer que hay que mostrar, o -1 */
static int vs_handler_id = -1;

static volatile u32 vs_tick = 0;      /* contador de ciclos en el ultimo vsync */
static volatile int vs_shown = 0;     /* imagenes nuevas que han salido en la tele */

/* Tres imagenes: la que se ve, la que espera su turno y la que se dibuja. Con
   dos, si la anterior aun no habia salido no se podia dibujar la siguiente y se
   perdia casi la mitad de las imagenes. */
static u32 tb_addr[3];                /* direccion en VRAM (tb_addr[2] = 0: no hay tercera) */
static u32 tb_orig[2];
static int tb_draw = 0;
static volatile int tb_show = 0;

static int vsync_isr(int cause)
{
    (void)cause;
    u32 c; __asm__ __volatile__("mfc0 %0, $9" : "=r"(c));
    vs_tick = c;
    vs_count++;
    if (flip_req >= 0) {
        GS_SET_DISPFB2(tb_addr[flip_req] / 8192, gsGlobal->Width / 64, gsGlobal->PSM, 0, disp_dby);
        tb_show = flip_req;
        flip_req = -1;
        vs_shown++;
    }
    ExitHandler();
    return 0;
}

static void vsync_async_begin(u32 third)
{
    flip_req = -1;
    tb_addr[0] = tb_orig[0] = gsGlobal->ScreenBuffer[0];
    tb_addr[1] = tb_orig[1] = gsGlobal->ScreenBuffer[1];
    tb_addr[2] = third;
    tb_draw = gsGlobal->ActiveBuffer & 1;
    tb_show = tb_draw ^ 1;
    if (vs_handler_id < 0) vs_handler_id = gsKit_add_vsync_handler(vsync_isr);
    if (vs_handler_id < 0) logf_("Aviso: no se pudo instalar la interrupcion de vsync\n");
}

/* refrescos transcurridos; sin interrupcion se calculan por tiempo */
static int cur_vs(void)
{
    if (vs_handler_id >= 0) return vs_count;
    return (int)(now_sec() * g_hz);
}

static void vsync_async_end(void)
{
    if (vs_handler_id >= 0) {
        int t = vs_count;
        while (flip_req >= 0 && vs_count - t < 3) ;
        gsKit_remove_vsync_handler(vs_handler_id);
        vs_handler_id = -1;
        /* dejar gsKit como estaba: se ve la 0 y se dibuja en la 1 */
        gsGlobal->ScreenBuffer[0] = tb_orig[0];
        gsGlobal->ScreenBuffer[1] = tb_orig[1];
        GS_SET_DISPFB2(tb_orig[0] / 8192, gsGlobal->Width / 64, gsGlobal->PSM, 0, 0);
        gsGlobal->ActiveBuffer = 1;
        gsKit_setactive(gsGlobal);
    }
    flip_req = -1;
}

/* antes de dibujar: con dos imagenes hay que esperar a que salga la pendiente */
static void video_wait_free(void)
{
    if (vs_handler_id < 0 || tb_addr[2]) return;
    double tw = now_sec();
    while (flip_req >= 0 && now_sec() - tw < 0.1) ;
}

static void video_flip_async(void)
{
    if (vs_handler_id < 0) { video_flip(); return; }
    gsKit_queue_exec(gsGlobal);
    int d = tb_draw, next;
    DIntr();
    if (tb_addr[2]) next = (flip_req >= 0) ? flip_req      /* la que esperaba ya no hace falta: esta es mas nueva */
                                           : 3 - d - tb_show;
    else next = d ^ 1;
    flip_req = d;
    EIntr();
    tb_draw = next;
    gsGlobal->ScreenBuffer[gsGlobal->ActiveBuffer & 1] = tb_addr[next];
    gsKit_setactive(gsGlobal);
    gsKit_TexManager_nextFrame(gsGlobal);
}
static volatile int mh_count = 0;
static volatile u32 mh_first = 0, mh_last = 0;
static int mh_isr(int cause)
{
    (void)cause;
    u32 c; __asm__ __volatile__("mfc0 %0, $9" : "=r"(c));
    if (!mh_count) mh_first = c;
    mh_last = c; mh_count++;
    ExitHandler(); return 0;
}

/* refrescos por segundo contados con la interrupcion de vsync del GS (no depende
   de lo que tarde en dibujar) */
static float measure_hz_irq(void)
{
    int id = gsKit_add_vsync_handler(mh_isr);
    if (id < 0) return 0;
    double t0 = now_sec();
    while (now_sec() - t0 < 0.05) ;
    DIntr(); mh_count = 0; EIntr();
    t0 = now_sec();
    while (now_sec() - t0 < 0.5) ;
    gsKit_remove_vsync_handler(id);
    /* tiempo exacto entre el primer aviso y el ultimo (contarlos en medio
       segundo daba 58 o 60 cuando eran 59.94, y se perdian imagenes) */
    int n = mh_count - 1; u32 dt = mh_last - mh_first;
    return (n > 0 && dt) ? (float)(n * 294912000.0 / dt) : 0;
}

static void measure_hz(void)
{
    for (int i = 0; i < 3; i++) gsKit_sync_flip(gsGlobal);
    double t0 = now_sec();
    for (int i = 0; i < 30; i++) {
        gsKit_clear(gsGlobal, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
        gsKit_queue_exec(gsGlobal);
        gsKit_sync_flip(gsGlobal);
    }
    double el = now_sec() - t0;
    float hz_flip = el > 0.1 ? (float)(30.0 / el) : 0;
    float hz_irq = measure_hz_irq();
    logf_("Tele: modo pedido %s (SetGsCrt %d, %d, %d), medido %.2f Hz (cambios de imagen) / %.2f Hz (interrupciones)\n",
          vmodes[cur_vmode].name, gsGlobal->Interlace, gsGlobal->Mode, gsGlobal->Field, hz_flip, hz_irq);
    if (vmodes[cur_vmode].mode != GS_MODE_PAL && hz_irq > 1 && hz_irq < 55) {
        /* Se ha pedido 60 Hz y el GS sigue a 50: se repite la orden una vez por si
           algo la deshizo (se apunta en el registro para saber que pasa) */
        SetGsCrt(gsGlobal->Interlace, gsGlobal->Mode, gsGlobal->Field);
        float hz2 = measure_hz_irq();
        logf_("Tele: AVISO, se pidio 60 Hz y sale a %.2f Hz; repetido SetGsCrt -> %.2f Hz\n", hz_irq, hz2);
        if (hz2 < 55 && vmodes[cur_vmode].mode == GS_MODE_NTSC && cfg_60) {
            /* la consola no hace caso: se escribe el tiempo vertical de 525 lineas
               directamente en el GS (SYNCV), como hace GSM / Open PS2 Loader para
               sacar 60 Hz en consolas PAL */
            *(volatile u64 *)0x12000060 = ((u64)6 << 53) | ((u64)480 << 42) | ((u64)6 << 32) | ((u64)26 << 20) | ((u64)6 << 10) | (video_lowres() ? 2 : 1);   /* 525 medias lineas entrelazado; 526 sin entrelazar */
            __asm__ __volatile__("sync.l; sync.p;");
            hz2 = measure_hz_irq();
            g_forced60 = hz2 > 55;
            video_apply_offset();
            logf_("Tele: SYNCV directo -> %.2f Hz | posicion 50 Hz %d,%d / 60 Hz %d,%d, recorte %d\n",
                  hz2, cfg_offx, cfg_offy, cfg_offx60, cfg_offy60, disp_dby);
        }
        hz_irq = hz2;
        if (hz2 > 1) hz_irq = hz2;
    }
    g_hz = hz_irq > 1 ? hz_irq : hz_flip;
}

/* ======================================================= UI framebuffer === */

#define FB_W 320
#define FB_H 240
static GSTEXTURE uiTex;
static u16 *fb;

#define RGB(r, g, b) (u16)(0x8000 | (((b) >> 3) << 10) | (((g) >> 3) << 5) | ((r) >> 3))
#define C_WHITE  RGB(255, 255, 255)
#define C_GREY   RGB(150, 150, 150)
#define C_DGREY  RGB(60, 60, 70)
#define C_YELLOW RGB(255, 220, 0)
#define C_GREEN  RGB(80, 230, 80)
#define C_RED    RGB(255, 80, 80)
#define C_CYAN   RGB(80, 220, 255)
#define C_BLUEBG RGB(16, 24, 56)
/* estilo de la interfaz (colores del logo) */
#define C_BG     RGB(10, 10, 18)
#define C_PANEL  RGB(24, 26, 42)
#define C_LINE   RGB(44, 48, 72)
#define C_ACC1   RGB(0, 170, 235)     /* cian */
#define C_ACC2   RGB(225, 0, 130)     /* magenta */
#define C_SELBG  RGB(0, 92, 150)
#include "logo_data.h"
static GSTEXTURE logoTex;
static int logo_x = 0, logo_y = 0, logo_w = 0, logo_h = 0;   /* donde va el logo (pixeles de la interfaz) */

static void ui_init(void)
{
    memset(&logoTex, 0, sizeof(logoTex));
    logoTex.Width = LOGO_W;
    logoTex.Height = LOGO_H;
    logoTex.PSM = GS_PSM_CT32;
    logoTex.Mem = (u32 *)logo_rgba;
    logoTex.Filter = GS_FILTER_LINEAR;
    memset(&uiTex, 0, sizeof(uiTex));
    uiTex.Width = FB_W;
    uiTex.Height = FB_H;
    uiTex.PSM = GS_PSM_CT16;
    uiTex.Mem = (u32 *)memalign(128, gsKit_texture_size_ee(FB_W, FB_H, GS_PSM_CT16));
    fb = (u16 *)uiTex.Mem;
}

static void fill_rect(int x, int y, int w, int h, u16 c)
{
    for (int j = y; j < y + h; j++) {
        if (j < 0 || j >= FB_H) continue;
        u16 *p = fb + j * FB_W;
        for (int i = x; i < x + w; i++)
            if (i >= 0 && i < FB_W) p[i] = c;
    }
}

static void draw_char(int x, int y, char ch, u16 c)
{
    unsigned char uc = (unsigned char)ch;
    if (uc >= 128) uc = '?';
    for (int row = 0; row < 8; row++) {
        int yy = y + row;
        if (yy < 0 || yy >= FB_H) continue;
        unsigned char bits = (unsigned char)font8x8_basic[uc][row];
        for (int col = 0; col < 8; col++) {
            int xx = x + col;
            if (xx < 0 || xx >= FB_W) continue;
            if (bits & (1 << col)) fb[yy * FB_W + xx] = c;
        }
    }
}

static void draw_text(int col, int row, u16 c, const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    int x = col * 8, y = row * 8;
    for (const char *s = buf; *s; s++, x += 8) {
        if (x >= FB_W) break;
        draw_char(x, y, *s, c);
    }
}

/* texto en pixeles, cortado con "..." si pasa de maxch caracteres */
static void draw_str(int x, int y, u16 c, int maxch, const char *s)
{
    int n = (int)strlen(s);
    for (int i = 0; i < n && i < maxch; i++) {
        char ch = s[i];
        if (n > maxch && i >= maxch - 3) ch = '.';
        draw_char(x + i * 8, y, ch, c);
    }
}
static void draw_strf(int x, int y, u16 c, int maxch, const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    draw_str(x, y, c, maxch, buf);
}
static void draw_str_center(int y, u16 c, const char *s)
{
    int n = (int)strlen(s);
    if (n > FB_W / 8) n = FB_W / 8;
    draw_str((FB_W - n * 8) / 2, y, c, FB_W / 8, s);
}
/* texto en varias lineas cortando por espacios; devuelve las lineas usadas */
static int draw_wrap(int x, int y, u16 c, int maxch, int maxlines, const char *s)
{
    int line = 0;
    while (*s && line < maxlines) {
        int n = (int)strlen(s);
        int take = n;
        if (n > maxch) {
            take = maxch;
            for (int k = maxch; k > maxch / 2; k--) if (s[k] == ' ') { take = k; break; }
        }
        char buf[64];
        if (take > 63) take = 63;
        memcpy(buf, s, take); buf[take] = 0;
        if (line == maxlines - 1 && n > take) draw_str(x, y + line * 10, c, maxch, s);
        else draw_str(x, y + line * 10, c, maxch, buf);
        s += take;
        while (*s == ' ') s++;
        line++;
    }
    return line;
}
static void ui_logo(int x, int y, int w, int h) { logo_x = x; logo_y = y; logo_w = w; logo_h = h; }

static void ui_present(void)
{
    gsKit_clear(gsGlobal, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
    draw_texture(&uiTex, FB_W, FB_H, 0, 4.0f / 3.0f, video_lowres());   /* a 240 lineas, con filtro para no perder trozos de letra */
    if (logo_w > 0) {
        /* el logo va aparte, a la resolucion de la tele y con transparencia */
        float sw = gsGlobal->Width, sh = gsGlobal->Height;
        float mx = sw * 0.05f, my = sh * 0.05f;
        float kx = (sw - 2 * mx) / FB_W, ky = (sh - 2 * my) / FB_H;
        gsKit_TexManager_bind(gsGlobal, &logoTex);
        gsGlobal->PrimAlphaEnable = GS_SETTING_ON;
        gsKit_set_primalpha(gsGlobal, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
        gsKit_prim_sprite_texture(gsGlobal, &logoTex,
                                  mx + logo_x * kx, my + logo_y * ky, 0.0f, 0.0f,
                                  mx + (logo_x + logo_w) * kx, my + (logo_y + logo_h) * ky, LOGO_W, LOGO_H,
                                  3, GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
        gsGlobal->PrimAlphaEnable = GS_SETTING_OFF;
    }
    video_flip();
}

/* pantalla de arranque: logo grande y un mensaje */
static void ui_splash(const char *msg, u16 c)
{
    fill_rect(0, 0, FB_W, FB_H, C_BG);
    ui_logo(100, 30, 120, 120);
    draw_str_center(162, C_WHITE, "FBA-PS2  " APP_VERSION);
    fill_rect(110, 176, 100, 1, C_ACC2);
    draw_str_center(186, c, msg);
    ui_present();
}

/* ================================================================ PAD === */

static char padBuf[2][256] __attribute__((aligned(64)));
static int pad_ok[2] = {0, 0};
static u32 pad_now[2] = {0, 0}, pad_prev[2] = {0, 0};

static void pad_init(void)
{
    padInit(0);
    for (int p = 0; p < 2; p++)
        pad_ok[p] = padPortOpen(p, 0, padBuf[p]) != 0;
}

static void pad_update(void)
{
    for (int p = 0; p < 2; p++) {
        pad_prev[p] = pad_now[p];
        pad_now[p] = 0;
        if (!pad_ok[p]) continue;
        int s = padGetState(p, 0);
        if (s != PAD_STATE_STABLE && s != PAD_STATE_FINDCTP1) continue;
        struct padButtonStatus st;
        if (padRead(p, 0, &st) != 0) {
            u32 b = 0xffff ^ st.btns;
            /* stick izquierdo como cruceta (si el mando es analogico) */
            if (st.mode >> 4 == 0x7) {
                if (st.ljoy_h < 0x40) b |= PAD_LEFT;
                if (st.ljoy_h > 0xC0) b |= PAD_RIGHT;
                if (st.ljoy_v < 0x40) b |= PAD_UP;
                if (st.ljoy_v > 0xC0) b |= PAD_DOWN;
            }
            pad_now[p] = b;
        }
    }
}
#define PRESSED(b) ((pad_now[0] & (b)) && !(pad_prev[0] & (b)))

/* =============================================================== AUDIO === */

#define SND_RATE 48000          /* salida a audsrv (nativa de la PS2) */
static const int core_rates[] = {22050, 32000, 44100, 48000};
#define NUM_CORE_RATES 4
static float g_game_hz = 60.0f;
static int audio_ok = 0;
static short *snd_buf = NULL;
static short *snd_out = NULL;
static int snd_out_cap = 0;


/* Remuestreo del audio del nucleo a 48 kHz.
   - Interpolacion cubica (Catmull-Rom) con la fase continua entre frames:
     sin escalones ni "chirridos" metalicos de la interpolacion lineal.
   - La velocidad se corrige muy suavemente (max. 0.5 %, con la cola promediada)
     para que la cola de audsrv no se vacie ni crezca, sin que se note el tono.
   El audio de cada frame se manda a la IOP de una sola vez. */
static int snd_out_pos = 0;   /* muestras acumuladas en snd_out */
static int snd_queued = 0;
static int snd_ring = 0;       /* tamano de la cola de audsrv */
static float snd_q_avg = -1.0f;
static short *rs_tmp = NULL;  /* 3 muestras del frame anterior + frame actual */
static int rs_tmp_cap = 0;
static short rs_hist[6] = {0, 0, 0, 0, 0, 0};
static unsigned int rs_pos = 1 << 16;
#define SND_TARGET_FRAMES 5

static void audio_reset_resampler(void)
{
    memset(rs_hist, 0, sizeof(rs_hist));
    rs_pos = 1 << 16;
    snd_q_avg = -1.0f;
}

static void audio_begin(void)
{
    snd_out_pos = 0;
    snd_queued = audsrv_queued();
}

static inline int cr_clip(float x) { int v = (int)x; return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

static void audio_push(const short *in, int in_len)
{
    if (in_len <= 0) return;
    float frame_bytes = SND_RATE / g_game_hz * 4.0f;
    float target = frame_bytes * SND_TARGET_FRAMES;
    if (snd_q_avg < 0) snd_q_avg = (float)snd_queued;
    snd_q_avg += 0.05f * ((float)snd_queued - snd_q_avg);
    float adj = 1.0f + 0.005f * (target - snd_q_avg) / target;
    if (adj < 0.995f) adj = 0.995f;
    if (adj > 1.005f) adj = 1.005f;

    /* muestras del nucleo por muestra de salida */
    float in_rate = (float)in_len * g_game_hz;
    unsigned int step = (unsigned int)(in_rate / (SND_RATE * adj) * 65536.0f);

    if (in_len + 3 > rs_tmp_cap) {
        free(rs_tmp);
        rs_tmp_cap = in_len + 64;
        rs_tmp = (short *)malloc(rs_tmp_cap * 4);
        if (!rs_tmp) { rs_tmp_cap = 0; return; }
    }
    memcpy(rs_tmp, rs_hist, 12);
    memcpy(rs_tmp + 6, in, in_len * 4);

    short *o = snd_out + snd_out_pos * 2;
    int n = 0, maxn = snd_out_cap - snd_out_pos;
    unsigned int pos = rs_pos;
    unsigned int end = (unsigned int)in_len << 16;
    /* se interpola entre las muestras i e i+1 (usa i-1..i+2); i llega hasta in_len */
    while (pos < end + 65536 && n < maxn) {
        int i = pos >> 16;
        float f = (pos & 0xffff) * (1.0f / 65536.0f);
        const short *t = rs_tmp + (i - 1) * 2;
        /* pesos Catmull-Rom, comunes a los dos canales */
        float f2 = f * f, f3 = f2 * f;
        float w0 = -0.5f * f3 + f2 - 0.5f * f, w1 = 1.5f * f3 - 2.5f * f2 + 1.0f;
        float w2 = -1.5f * f3 + 2.0f * f2 + 0.5f * f, w3 = 0.5f * f3 - 0.5f * f2;
        o[n * 2]     = (short)cr_clip(t[0] * w0 + t[2] * w1 + t[4] * w2 + t[6] * w3);
        o[n * 2 + 1] = (short)cr_clip(t[1] * w0 + t[3] * w1 + t[5] * w2 + t[7] * w3);
        n++;
        pos += step;
    }
    rs_pos = pos - end;                            /* queda entre 1.0 y 2.0 */
    if (rs_pos < (1u << 16) || rs_pos >= (2u << 16)) rs_pos = 1 << 16;   /* por seguridad */
    memcpy(rs_hist, rs_tmp + in_len * 2, 12);     /* ultimas 3 muestras */
    snd_out_pos += n;
    snd_queued += n * 4;
}

static void audio_flush(void)
{
    if (!snd_out_pos) return;
    int bytes = snd_out_pos * 4;
    /* lo que hay en cola ya se ha preguntado en audio_begin: el hueco es el resto
       (cada pregunta a la IOP cuesta tiempo) */
    if (snd_ring - (snd_queued - bytes) >= bytes)
        audsrv_play_audio((const char *)snd_out, bytes);
    snd_out_pos = 0;
}

static void audio_prefill(int frames)
{
    int n = (int)(SND_RATE / g_game_hz) + 1;
    if (n > snd_out_cap) n = snd_out_cap;
    memset(snd_out, 0, n * 4);
    for (int i = 0; i < frames; i++)
        if (audsrv_available() >= n * 4) audsrv_play_audio((const char *)snd_out, n * 4);
}

/* audsrv desde cero: formato de nuevo (vacia su cola y vuelve a poner en
   marcha la reproduccion) */
static void audio_restart(void)
{
    if (!audio_ok) return;
    audsrv_stop_audio();
    struct audsrv_fmt_t fmt;
    fmt.freq = SND_RATE;
    fmt.bits = 16;
    fmt.channels = 2;
    audsrv_set_format(&fmt);
    audsrv_set_volume(MAX_VOLUME);
    snd_ring = audsrv_available() + audsrv_queued();
}

static void audio_init(void)
{
    if (audsrv_init() != 0) { logf_("audsrv_init fallo: %s\n", audsrv_get_error_string()); return; }
    struct audsrv_fmt_t fmt;
    fmt.freq = SND_RATE;
    fmt.bits = 16;
    fmt.channels = 2;
    if (audsrv_set_format(&fmt) != 0) { logf_("audsrv_set_format fallo\n"); return; }
    audsrv_set_volume(MAX_VOLUME);
    audio_ok = 1;
}

/* ============================================================ ROM LIST === */

struct zip_entry_t { char name[40]; };
static zip_entry_t *zips = NULL;
static int zip_count = 0;
static int dir_ok = 0, dir_files = 0;      /* la carpeta existe / archivos que hay dentro */

static int cmp_zip(const void *a, const void *b)
{
    return strcasecmp(((const zip_entry_t *)a)->name, ((const zip_entry_t *)b)->name);
}

static void scan_zips(void)
{
    zip_count = 0;
    int cap = 0;
    dir_ok = dir_files = 0;
    DIR *d = opendir(ROM_DIR);
    if (!d) return;
    dir_ok = 1;
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *n = e->d_name;
        size_t l = strlen(n);
        if (n[0] != '.') dir_files++;
        if (l < 5 || l > 39 || strcasecmp(n + l - 4, ".zip") != 0) continue;
        if (zip_count >= cap) {
            cap = cap ? cap * 2 : 1024;
            zip_entry_t *nz = (zip_entry_t *)realloc(zips, cap * sizeof(zip_entry_t));
            if (!nz) break;
            zips = nz;
        }
        strncpy(zips[zip_count].name, n, l - 4);   /* sin .zip */
        zips[zip_count].name[l - 4] = 0;
        for (char *c = zips[zip_count].name; *c; c++) *c = tolower((unsigned char)*c);
        zip_count++;
    }
    closedir(d);
    qsort(zips, zip_count, sizeof(zip_entry_t), cmp_zip);
}

static int zip_exists(const char *name)
{
    zip_entry_t key;
    strncpy(key.name, name, 39);
    key.name[39] = 0;
    return bsearch(&key, zips, zip_count, sizeof(zip_entry_t), cmp_zip) != NULL;
}

struct game_t { int ag; int working; int parent_ok; };
static game_t *games = NULL;
static int game_count = 0;
#define GAME(i) (all_games[games[i].ag])

/* la tabla ya viene ordenada por nombre completo */
static void build_game_list(void)
{
    free(games);
    games = (game_t *)malloc(sizeof(game_t) * (zip_count + 1));
    game_count = 0;
    if (!games) return;
    for (int i = 0; i < ALL_GAME_COUNT && game_count < zip_count; i++) {
        const AllGame &g = all_games[i];
        if (!zip_exists(g.name)) continue;
        games[game_count].ag = i;
        games[game_count].working = g.working;
        games[game_count].parent_ok = (!g.parent[0] || zip_exists(g.parent));
        game_count++;
    }
}

static const char *fam_elf_name(int fam, char *buf, int n)
{
    if (fam == 0) snprintf(buf, n, "%sFBA.ELF", app_dir);
    else {
        char up[16];
        int k = 0;
        for (const char *c = all_fam_names[fam]; *c && k < 15; c++) up[k++] = toupper((unsigned char)*c);
        up[k] = 0;
        snprintf(buf, n, "%sFBA_%s.ELF", app_dir, up);
    }
    return buf;
}

static int find_driver(const char *name)
{
    for (unsigned int i = 0; i < nBurnDrvCount; i++) {
        nBurnDrvActive = i;
        const char *n = BurnDrvGetTextA(DRV_NAME);
        if (n && !strcmp(n, name)) return (int)i;
    }
    return -1;
}

/* ============================================================ ROM LOAD === */

#define MAX_ZIPS 4
static unzFile open_zip[MAX_ZIPS];
static int open_zip_n = 0;
static char load_err[96];

static void close_zips(void)
{
    for (int i = 0; i < open_zip_n; i++) unzClose(open_zip[i]);
    open_zip_n = 0;
}

static int open_game_zips(void)
{
    close_zips();
    char *name = NULL;
    for (int i = 0; i < MAX_ZIPS; i++) {
        if (BurnDrvGetZipName(&name, i)) break;
        char path[256];
        /* el nucleo ya devuelve el nombre con ".zip" */
        size_t nl = strlen(name);
        if (nl > 4 && strcasecmp(name + nl - 4, ".zip") == 0)
            snprintf(path, sizeof(path), ROM_DIR "/%s", name);
        else
            snprintf(path, sizeof(path), ROM_DIR "/%s.zip", name);
        unzFile f = unzOpen(path);
        logf_("zip[%d] %s -> %s\n", i, path, f ? "ok" : "NO");
        if (f) open_zip[open_zip_n++] = f;
    }
    return open_zip_n;
}

/* busca un archivo por CRC (o por nombre) en los zips abiertos y lo deja como actual */
static unzFile locate_rom(const char *rname, unsigned int crc)
{
    for (int pass = 0; pass < 2; pass++)
        for (int z = 0; z < open_zip_n; z++) {
            unzFile uf = open_zip[z];
            int r = unzGoToFirstFile(uf);
            while (r == UNZ_OK) {
                unz_file_info info;
                char fname[128];
                unzGetCurrentFileInfo(uf, &info, fname, sizeof(fname), NULL, 0, NULL, 0);
                if (pass == 0 && crc && info.crc == crc) return uf;
                if (pass == 1 && rname && strcasecmp(fname, rname) == 0) return uf;
                r = unzGoToNextFile(uf);
            }
        }
    return NULL;
}

static INT32 __cdecl LoadRomCallback(UINT8 *Dest, INT32 *pnWrote, INT32 i)
{
    struct BurnRomInfo ri;
    memset(&ri, 0, sizeof(ri));
    BurnDrvGetRomInfo(&ri, i);
    char *rname = NULL;
    BurnDrvGetRomName(&rname, i, 0);

    unzFile uf = locate_rom(rname, ri.nCrc);
    if (!uf) {
        logf_("  ROM %d %s (%08x) NO ENCONTRADA\n", i, rname ? rname : "?", ri.nCrc);
        if (!(ri.nType & BRF_OPT))
            snprintf(load_err, sizeof(load_err), "Falta %s", rname ? rname : "?");
        return 1;
    }
    unz_file_info info;
    unzGetCurrentFileInfo(uf, &info, NULL, 0, NULL, 0, NULL, 0);
    if (unzOpenCurrentFile(uf) != UNZ_OK) return 1;
    int want = ri.nLen ? (int)ri.nLen : (int)info.uncompressed_size;
    if ((int)info.uncompressed_size < want) want = info.uncompressed_size;
    int got = unzReadCurrentFile(uf, Dest, want);
    unzCloseCurrentFile(uf);
    if (pnWrote) *pnWrote = got > 0 ? got : 0;
    if (got != want) {
        logf_("  ROM %d %s lectura corta %d/%d\n", i, rname, got, want);
        return 1;
    }
    return 0;
}

/* ============================================================== INPUT === */

/* asignacion de botones arcade -> mando PS2 */
struct inp_map_t { unsigned char *pVal; int player; u32 mask; };
static inp_map_t inp_map[128];
static int inp_n = 0;

static u32 button_for(const char *info)
{
    /* info tipo "p1 up", "p1 fire 1", "p1 coin", "p1 start" */
    const char *s = info + 3;
    if (!strcmp(s, "coin")) return PAD_SELECT;
    if (!strcmp(s, "start")) return PAD_START;
    if (!strcmp(s, "up")) return PAD_UP;
    if (!strcmp(s, "down")) return PAD_DOWN;
    if (!strcmp(s, "left")) return PAD_LEFT;
    if (!strcmp(s, "right")) return PAD_RIGHT;
    if (!strcmp(s, "fire 1")) return PAD_SQUARE;
    if (!strcmp(s, "fire 2")) return PAD_CROSS;
    if (!strcmp(s, "fire 3")) return PAD_CIRCLE;
    if (!strcmp(s, "fire 4")) return PAD_TRIANGLE;
    if (!strcmp(s, "fire 5")) return PAD_L1;
    if (!strcmp(s, "fire 6")) return PAD_R1;
    return 0;
}

static void input_setup(void)
{
    inp_n = 0;
    struct BurnInputInfo bii;
    unsigned int n;
    for (n = 0; BurnDrvGetInputInfo(&bii, n) == 0; n++) {
        if (!bii.pVal) continue;
        if (bii.nType == BIT_DIGITAL && bii.szInfo && bii.szInfo[0] == 'p' && bii.szInfo[2] == ' ') {
            int pl = bii.szInfo[1] - '1';
            u32 m = button_for(bii.szInfo);
            if (pl >= 0 && pl < 2 && m && inp_n < 128) {
                inp_map[inp_n].pVal = bii.pVal;
                inp_map[inp_n].player = pl;
                inp_map[inp_n].mask = m;
                inp_n++;
            }
            *bii.pVal = 0;
        }
    }
    logf_("Entradas: %u, mapeadas %d\n", n, inp_n);

    /* DIP switches por defecto */
    struct BurnDIPInfo bdi;
    int off = 0;
    for (int i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++)
        if (bdi.nFlags == 0xF0) { off = bdi.nInput; break; }
    for (int i = 0; BurnDrvGetDIPInfo(&bdi, i) == 0; i++) {
        if (bdi.nFlags != 0xFF) continue;
        if (BurnDrvGetInputInfo(&bii, bdi.nInput + off) == 0 && bii.pVal) {
            *bii.pVal = (*bii.pVal & ~bdi.nMask) | (bdi.nSetting & bdi.nMask);
        }
    }
}

static void input_apply(void)
{
    for (int i = 0; i < inp_n; i++)
        *inp_map[i].pVal = (pad_now[inp_map[i].player] & inp_map[i].mask) ? 1 : 0;
}

extern void (*BurnTrace)(const char *msg);
extern "C++" { extern uint32_t nProfSekTicks, nProfZetTicks; extern uint32_t nProfSlot[12]; extern INT32 nPS2InterleaveMax;
                extern UINT32 *pBurnPS2Direct32; extern INT32 nBurnPS2DirectW, nBurnPS2DirectH; }
static GSTEXTURE directTex;
static void trace_fn(const char *m) { logf_("    %s\n", m); }

/* mensajes del nucleo (bprintf): solo se registran durante la carga y el
   primer frame, para no escribir en el USB en mitad de la partida */
static INT32 (__cdecl *bprintf_orig)(INT32, TCHAR*, ...) = NULL;
static INT32 __cdecl bprintf_log(INT32, TCHAR *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    size_t l = strlen(buf);
    while (l && (buf[l - 1] == '\n' || buf[l - 1] == '\r')) buf[--l] = 0;
    logf_("  [nucleo] %s\n", buf);
    return 0;
}

/* ============================================================== COLOR === */

static UINT32 __cdecl HighCol15(INT32 r, INT32 g, INT32 b, INT32 /*i*/)
{
    return 0x8000 | ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3);
}

/* =============================================================== GAME === */

static GSTEXTURE gameTex;
static int show_fps = 0;
static int bilinear = 0;

static void ui_message(const char *title, const char *msg, u16 c)
{
    fill_rect(0, 0, FB_W, FB_H, C_BG);
    ui_logo(120, 24, 80, 80);
    fill_rect(16, 116, FB_W - 32, 76, C_PANEL);
    fill_rect(16, 116, FB_W - 32, 2, C_ACC1);
    int n = draw_wrap(24, 126, C_YELLOW, 34, 3, title);
    draw_wrap(24, 130 + n * 10, c, 34, 3, msg);
    ui_present();
}

static void wait_any_button(void)
{
    for (int i = 0; i < 10; i++) { pad_update(); ui_present(); }
    while (1) {
        pad_update();
        if (pad_now[0] && !pad_prev[0]) break;
        gsKit_sync_flip(gsGlobal);
    }
}

/* tercera imagen: con el GS dibujando, detras de sus graficos; si dibuja el
   procesador, en el sitio que usaria el GS */
static u32 game_video_begin(void)
{
    u32 third = 0, cp_saved = gsGlobal->CurrentPointer;
    {
        u32 sz = gsKit_texture_size(gsGlobal->Width, gsGlobal->Height, gsGlobal->PSM);
        if (nPS2GsSupported) {
            u32 a = (gsGlobal->CurrentPointer + 8191) & ~8191u;
            if (a + sz + 256 * 1024 <= 4 * 1024 * 1024) {
                third = a;
                gsGlobal->CurrentPointer = a + sz;
                gsKit_TexManager_init(gsGlobal);
            }
        } else third = gsr_vram_base();
        logf_("Imagenes en memoria de video: %d\n", third ? 3 : 2);
    }
    vsync_async_begin(third);
    return cp_saved;
}

/* aviso corto en pantalla durante la partida */
static char toast[48];
static double toast_end = 0;
static void toast_show(const char *t) { snprintf(toast, sizeof(toast), "%s", t); toast_end = now_sec() + 2.0; }

static void run_game(int drv)
{
    if (measure_hz_pending) { measure_hz(); measure_hz_pending = 0; }
    nBurnDrvActive = drv;
    char title[64];
    snprintf(title, sizeof(title), "%.39s", BurnDrvGetTextA(DRV_FULLNAME));
    {
        char dt[40];
        ps2_datetime(dt, sizeof(dt));
        logf_("\n=== %s (%s) - %s ===\n", BurnDrvGetTextA(DRV_FULLNAME), BurnDrvGetTextA(DRV_NAME), dt);
    }

    ui_message(title, "Cargando... (" APP_VERSION ")", C_WHITE);

    if (!open_game_zips()) {
        ui_message(title, "No se pudo abrir el zip", C_RED);
        wait_any_button();
        return;
    }

    int vw, vh;
    BurnDrvGetVisibleSize(&vw, &vh);
    int flags = BurnDrvGetFlags();
    int vertical = (flags & BDF_ORIENTATION_VERTICAL) != 0;
    int bw = vertical ? vh : vw;     /* tamano del buffer tal como lo dibuja el nucleo */
    int bh = vertical ? vw : vh;
    logf_("Tamano %dx%d, buffer %dx%d, flags %08x\n", vw, vh, bw, bh, flags);

    memset(&gameTex, 0, sizeof(gameTex));
    memset(&directTex, 0, sizeof(directTex));
    gameTex.Width = bw;
    gameTex.Height = bh;
    gameTex.PSM = GS_PSM_CT16;
    gameTex.Mem = (u32 *)memalign(128, gsKit_texture_size_ee(bw, bh, GS_PSM_CT16));
    memset(gameTex.Mem, 0, bw * bh * 2);

    pBurnDraw = (unsigned char *)gameTex.Mem;
    nBurnPitch = bw * 2;
    nBurnBpp = 2;
    BurnHighCol = HighCol15;
    BurnExtLoadRom = LoadRomCallback;

    /* El sonido tiene que estar configurado ANTES de iniciar el driver:
       algunos chips (K007232 de TMNT, SegaPCM...) reservan sus buffers
       con nBurnSoundLen durante la inicializacion. */
    nBurnSoundRate = audio_ok ? core_rates[cfg_rate_idx] : 0;
    nBurnSoundLen = 0;
    pBurnSoundOut = NULL;
    int snd_len_init = 0;
    if (audio_ok) {
        snd_len_init = (nBurnSoundRate * 100 + nBurnFPS / 2) / nBurnFPS;
        nBurnSoundLen = snd_len_init;
        snd_buf = (short *)memalign(64, snd_len_init * 4 * 2 + 64);
        memset(snd_buf, 0, snd_len_init * 4 * 2);
        pBurnSoundOut = snd_buf;
    }
    load_err[0] = 0;
    input_setup();      /* DIP switches por defecto antes del reset del driver */

    clock_t t0 = clock();
    if (!bprintf_orig) bprintf_orig = bprintf;
    bprintf = bprintf_log;
    {
        /* memoria libre del sistema (fuera de la zona de juegos) */
        logf_("Memoria: zona de juegos %.1f MB, sistema libre %.0f KB\n", arena_bytes / 1048576.0, largest_free_block() / 1024.0);
        nBurnPS2ArenaPeak = 0;
    }
    c68k_idle_on = z80_idle_on = ps2cpu_idle_on = cfg_idle;
    nPS2GsWanted = cfg_gs; nPS2GsSupported = 0; nPS2GsReady = 0; PS2GsList = NULL;
    int ret = BurnDrvInit();
    close_zips();
    logf_("BurnDrvInit = %d (%.2f s), memoria del juego %.1f MB\n", ret, (float)(clock() - t0) / CLOCKS_PER_SEC, nBurnPS2ArenaPeak / 1048576.0);
    if (ret == 0) BurnRecalcPal();       /* muchos drivers solo calculan sus colores si se les pide */
    if (ret != 0) {
        bprintf = bprintf_orig;
        BurnDrvExit();
        gsr_game_end();
        nPS2GsSupported = 0; PS2GsList = NULL;
        /* si falta algo, decir de verdad que archivo es y donde suele estar */
        static char msg[160];
        const char *par = BurnDrvGetTextA(DRV_PARENT);
        if (load_err[0] && par && !zip_exists(par)) snprintf(msg, sizeof(msg), "%s. Suele estar en %s.zip, que no esta en FBA/roms", load_err, par);
        else snprintf(msg, sizeof(msg), "%s", load_err[0] ? load_err : "Error al iniciar el juego");
        ui_message(title, msg, C_RED);
        free(gameTex.Mem);
        free(snd_buf); snd_buf = NULL; pBurnSoundOut = NULL;
        wait_any_button();
        return;
    }

    if (audio_ok) {
        int l = (nBurnSoundRate * 100 + nBurnFPS / 2) / nBurnFPS;   /* el driver puede cambiar nBurnFPS */
        if (l <= snd_len_init) nBurnSoundLen = l;
        snd_out_cap = (SND_RATE / 45) * 5;   /* margen de sobra para un frame */
        snd_out = (short *)memalign(64, snd_out_cap * 4 + 64);
        audio_restart();          /* cada juego empieza con audsrv limpio */
        audio_reset_resampler();
        audio_prefill(SND_TARGET_FRAMES);
    }
    g_game_hz = nBurnFPS / 100.0f;
    logf_("nBurnFPS %d, sonido %d Hz, %d muestras/frame, tele %.2f Hz\n", nBurnFPS, nBurnSoundRate, nBurnSoundLen, g_hz);

    input_setup();
    /* primer frame, con registro para localizar cuelgues */
    logf_("Ejecutando el primer frame...\n");
    BurnTrace = trace_fn;
    ui_message(title, "Primer frame...", C_WHITE);
    {
        double t = now_sec();
        if (pBurnSoundOut) memset(pBurnSoundOut, 0, nBurnSoundLen * 4);   /* algunas placas suman sobre lo que haya */
        BurnDrvFrame();
        logf_("Primer frame OK (%.1f ms)\n", (now_sec() - t) * 1000.0);
        for (int i = 0; i < 4; i++) {
            t = now_sec();
            BurnDrvFrame();
            logf_("Frame %d OK (%.1f ms)\n", i + 2, (now_sec() - t) * 1000.0);
            if (i == 0) BurnTrace = NULL;
        }
        BurnTrace = NULL;
        bprintf = bprintf_orig;
    }

    /* rotacion: vertical -> 90 antihorario, vertical+flipped -> 90 horario
       (comprobado con 1942 en hardware real) */
    int rot = vertical ? ((flags & BDF_ORIENTATION_FLIPPED) ? 1 : 2) : 0;
    float aspect = (rot == 0) ? 4.0f / 3.0f : 3.0f / 4.0f;

    /* Ritmo del juego, contado en refrescos reales de la tele (interrupcion de
       vsync): por cada refresco el juego debe avanzar game_hz/tele_hz frames.
       En NTSC (59.94 frente a 60) se usa 1:1 para que vaya perfectamente fluido;
       en PAL son 6 frames de juego cada 5 refrescos.
       La imagen se cambia en la propia interrupcion, asi que el bucle nunca se
       queda parado esperando al vsync: si va retrasado sigue emulando (sin
       dibujar) y el sonido no se corta. */
    float ratio = g_game_hz / g_hz;
    /* "fluido a la tele" solo se permite si la tele va casi a la velocidad del
       juego (NTSC/480p); en PAL haria que el juego fuera al 83% (musica lenta) */
    if (fabsf(ratio - 1.0f) < 0.015f || (cfg_tvsync && fabsf(ratio - 1.0f) < 0.05f)) ratio = 1.0f;
    logf_("68000: %s, saltar esperas: %s, dibuja: %s\n", bSekC68KEnabled ? "C68K" : "Musashi", cfg_idle ? "si" : "no",
          nPS2GsSupported ? "GS" : "procesador");
    logf_("Opciones: saltar frames %s, imagen %s (%dx%d), bordes %d,%d,%d,%d%s\n", cfg_autoskip ? "SI" : "NO", cfg_size == 2 ? "expandida" : "normal", gsGlobal->Width, gsGlobal->Height,
          cfg_edge[edge_set()][0], cfg_edge[edge_set()][1], cfg_edge[edge_set()][2], cfg_edge[edge_set()][3], cfg_edge_ok[edge_set()] ? "" : " (sin ajustar)");
    logf_("Ritmo: juego %.2f Hz, tele %.2f Hz -> %s\n", g_game_hz, g_hz,
          ratio == 1.0f ? "un frame por refresco" : "velocidad real (reloj)");
    /* tercera imagen: con el GS dibujando, detras de sus graficos; si dibuja el
       procesador, en el sitio que usaria el GS */
    u32 cp_saved = game_video_begin();
    if (ratio == 1.0f) g_game_hz = g_hz;       /* un frame por refresco: velocidad real (59.5-60) */
    /* reloj del juego en frames: en NTSC (1:1) lo marcan los refrescos de la
       tele; en PAL, el tiempo real (60 frames por segundo exactos) */
    int lock = (ratio == 1.0f) && vs_handler_id >= 0;
    int v0 = vs_count;
    double clk_t0 = now_sec();
    double clk_base = 0.0;                 /* frames descartados (se suman al reloj) */
    int done = 0;          /* frames emulados */
    int skip_run = 0;      /* frames seguidos sin dibujar */
    float est_draw = 1.0f, est_nodraw = 0.6f;   /* coste medio, en frames */
    float tv_ratio = (ratio > 1.0f) ? 1.0f / ratio : 1.0f;   /* parte de los frames que la tele puede mostrar */
    float draw_f = tv_ratio, draw_acc = 0;

    /* estadisticas */
    int frames = 0, drawn = 0, skipped_total = 0;
    float fps = 0, emu_ms = 0, speed = 0;
    int snd_peak = 0, snd_peak_show = 0;
    float sek_ms = 0, zet_ms = 0;
    double t_draw = 0, t_nodraw = 0; int n_draw = 0, n_nodraw = 0;
    nProfSekTicks = nProfZetTicks = 0;
    double emu_acc = 0, stat_t0 = now_sec();
    int pos_hold = 0, pos_moved = 0;            /* mover la imagen con L2 + cruceta */
    int stat_emu = 0, stat_vs0 = vs_count, stat_sh0 = vs_shown;
    double all_emu = 0; int all_frames = 0, all_skips = 0, all_drops = 0, drops = 0;
    int underruns = 0, log_secs = 0;
    u32 gs_ticks = 0; int gs_frames = 0;
    float late_max = 0, q_sum = 0; int q_n = 0;

    clock_t exit_t0 = 0;
    int exit_holding = 0;
    log_flush();
    g_log_buffered = 1;

    while (1) {
        /* reloj del juego (en frames) */
        double clk;
        if (lock) {
            int c1, c2; u32 tk;
            do { c1 = vs_count; tk = vs_tick; c2 = vs_count; } while (c1 != c2);
            u32 now_t; __asm__ __volatile__("mfc0 %0, $9" : "=r"(now_t));
            double frac = (double)(u32)(now_t - tk) / TICKS_PER_SEC * g_hz;
            if (frac > 1.0) frac = 1.0;
            clk = (c1 - v0) + frac + clk_base;
        } else {
            clk = (now_sec() - clk_t0) * g_game_hz + clk_base;
        }
        int k = done + 1;                 /* frame que toca: debe estar listo cuando clk llegue a k */
        if (k - clk > 1.0) continue;      /* vamos adelantados: esperar */
        double late = clk - (k - 1);      /* 0 = empezamos a tiempo; >0 = vamos tarde */
        if (late > 8.0) {                 /* demasiado retraso (carga, etc.): se descarta */
            int d = (int)late;
            drops += d;
            clk_base -= d;
            late -= d;
        }
        if (late > late_max) late_max = (float)late;
        double t_iter = now_sec();

        pad_update();

        /* SELECT+START mantenidos 1 s (tiempo real): volver al menu */
        if ((pad_now[0] & PAD_SELECT) && (pad_now[0] & PAD_START)) {
            if (!exit_holding) { exit_holding = 1; exit_t0 = clock(); }
            else if ((float)(clock() - exit_t0) / CLOCKS_PER_SEC >= 1.0f) break;
        } else exit_holding = 0;
        /* salida inmediata alternativa: L1+L2+R1+R2 */
        if ((pad_now[0] & (PAD_L1 | PAD_L2 | PAD_R1 | PAD_R2)) == (PAD_L1 | PAD_L2 | PAD_R1 | PAD_R2)) break;

        /* atajos con L2 pulsado + otro boton */
        if (pad_now[0] & PAD_L2) {
            if (PRESSED(PAD_R3) || PRESSED(PAD_TRIANGLE)) show_fps ^= 1;
            if (PRESSED(PAD_SQUARE)) bilinear ^= 1;
            if (PRESSED(PAD_R1)) {                       /* tamano de la imagen */
                cfg_size = 3 - cfg_size; pos_moved = 1;
                if ((cfg_size == 2 && cur_vmode != 2) != video_full) {      /* cambia la ventana de la tele */
                    int f60 = g_forced60;
                    vsync_async_end();
                    gsGlobal->CurrentPointer = cp_saved;
                    video_set_mode(cur_vmode);
                    if (f60) measure_hz();
                    measure_hz_pending = 0;
                    cp_saved = game_video_begin();
                }
                toast_show(cfg_size == 2 ? "Imagen expandida" : "Imagen normal");
            }
            if (PRESSED(PAD_CIRCLE)) { rot = (rot + 1) % 3; aspect = (rot == 0) ? 4.0f / 3.0f : 3.0f / 4.0f; }
            if (PRESSED(PAD_CROSS)) { cfg_autoskip ^= 1; pos_moved = 1; toast_show(cfg_autoskip ? "Saltar frames: SI" : "Saltar frames: NO"); }
            /* L2 + cruceta: mover la imagen (mantener para seguir moviendo) */
            if (pad_now[0] & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) {
                if (pos_hold == 0 || (pos_hold > 20 && (pos_hold & 3) == 0)) {
                    if (cfg_size == 2) {        /* expandida: L2 mueve la esquina de arriba-izquierda; con L1 ademas, la de abajo-derecha */
                        edge_move((pad_now[0] & PAD_L1) ? 1 : 0, !!(pad_now[0] & PAD_RIGHT) - !!(pad_now[0] & PAD_LEFT), !!(pad_now[0] & PAD_DOWN) - !!(pad_now[0] & PAD_UP));
                    } else {
                    int *ox = cur_offx(), *oy = cur_offy();
                    if ((pad_now[0] & PAD_LEFT) && *ox > -59) (*ox)--;
                    if ((pad_now[0] & PAD_RIGHT) && *ox < 59) (*ox)++;
                    if ((pad_now[0] & PAD_UP) && *oy > -59) (*oy)--;
                    if ((pad_now[0] & PAD_DOWN) && *oy < 59) (*oy)++;
                    video_apply_offset();
                    }
                    pos_moved = 1;
                }
                pos_hold++;
            } else pos_hold = 0;
            u32 save = pad_now[0];
            pad_now[0] = 0;              /* no pasar los botones al juego */
            input_apply();
            pad_now[0] = save;
        } else {
            input_apply();
        }

        /* Que parte de los frames se dibuja: todos los que la tele puede mostrar
           (tele/juego: 50 de cada 60, o 60 de 60) si da tiempo; si no, los mas
           que quepan, repartidos por igual. */
        {
            float maxf = tv_ratio, den = est_draw - est_nodraw;
            float want = maxf;
            if (est_draw > 0.97f) want = (den > 0.02f) ? (0.97f - est_nodraw) / den : 0.25f;
            if (late > 0.7) want -= 0.15f;              /* recuperar el retraso poco a poco */
            if (want > maxf) want = maxf;
            if (want < 0.25f) want = 0.25f;
            draw_f += (want - draw_f) * ((want < draw_f) ? 0.10f : 0.03f);
            if (maxf - draw_f < 0.02f && want == maxf) draw_f = maxf;
        }
        int draw;
        draw_acc += cfg_autoskip ? draw_f : tv_ratio;
        if (draw_acc > 1.5f) draw_acc = 1.5f;
        /* si la imagen anterior sigue esperando y no va a salir antes de que esta
           este lista, dibujar seria tirar una de las dos: se deja para el siguiente */
        int room = 1;
        if (flip_req >= 0) {
            u32 nt; __asm__ __volatile__("mfc0 %0, $9" : "=r"(nt));
            float to_vs = 1.0f / g_hz - (float)(u32)(nt - vs_tick) / 294912000.0f;
            room = to_vs < est_draw / g_game_hz * 0.97f;
        }
        draw = room && ((cfg_autoskip && draw_f < tv_ratio) ? draw_acc >= 0.9999f : 1);
        if (cfg_autoskip && draw && late > 2.0 && skip_run < 8) draw = 0;
        if (draw) { draw_acc -= 1.0f; if (draw_acc < 0) draw_acc = 0; }
        skip_run = draw ? 0 : skip_run + 1;

        pBurnPS2Direct32 = NULL;
        nPS2GsReady = 0;
        pBurnDraw = draw ? (unsigned char *)gameTex.Mem : NULL;
        double t = now_sec();
        if (pBurnSoundOut) memset(pBurnSoundOut, 0, nBurnSoundLen * 4);
        BurnDrvFrame();
        double dt = now_sec() - t;
        done++;
        emu_acc += dt; stat_emu++;
        if (draw) { t_draw += dt; n_draw++; } else { t_nodraw += dt; n_nodraw++; }
        if (audio_ok && pBurnSoundOut) {
            audio_begin();
            if (snd_queued == 0) underruns++;
            /* si la cola de audsrv no se mueve en 1 segundo, la reproduccion se
               ha quedado parada: se reinicia */
            {
                static int last_q = -1, stuck = 0;
                if (snd_queued == last_q) stuck++; else stuck = 0;
                last_q = snd_queued;
                if (stuck >= 60) {
                    logf_("Aviso: el audio se habia parado (cola fija en %d bytes), se reinicia\n", snd_queued);
                    audio_restart();
                    audio_reset_resampler();
                    audio_prefill(SND_TARGET_FRAMES);
                    stuck = 0;
                    snd_queued = audsrv_queued();
                }
            }
            q_sum += snd_queued / (SND_RATE / g_game_hz * 4.0f); q_n++;
            for (int i = 0; i < nBurnSoundLen * 2; i += 4) {
                int v = pBurnSoundOut[i]; if (v < 0) v = -v;
                if (v > snd_peak) snd_peak = v;
            }
            audio_push(pBurnSoundOut, nBurnSoundLen);
            audio_flush();
        }
        frames++;
        if (!draw) {
            skipped_total++;
            est_nodraw += 0.1f * ((float)((now_sec() - t_iter) * g_game_hz) - est_nodraw);
            continue;
        }
        drawn++;

        /* el buffer de dibujo sigue en pantalla hasta que la interrupcion
           cambie al que acabamos de pedir: esperar si hace falta (casi nunca) */
        video_wait_free();

        /* juegos que dibuja el GS: la lista del driver se pinta en la VRAM */
        int gs_done = 0;
        if (nPS2GsReady) {
            u32 tg0; __asm__ __volatile__("mfc0 %0, $9" : "=r"(tg0));
            gs_done = gsr_render();
            u32 tg1; __asm__ __volatile__("mfc0 %0, $9" : "=r"(tg1));
            gs_ticks += tg1 - tg0; gs_frames++;
        }
        gsKit_clear(gsGlobal, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
        draw_is_game = 1;
        if (gs_done) {
            GSTEXTURE rt;
            gsr_target(&rt);
            draw_texture_ex(&rt, rt.Width, rt.Height, rot, aspect, bilinear, 0);
        } else if (pBurnPS2Direct32) {
            /* el driver deja su imagen de 32 bits lista para el GS: sin conversion */
            directTex.Width = nBurnPS2DirectW;
            directTex.Height = nBurnPS2DirectH;
            directTex.PSM = GS_PSM_CT32;
            directTex.Mem = (u32 *)pBurnPS2Direct32;
            draw_texture(&directTex, nBurnPS2DirectW, nBurnPS2DirectH, rot, aspect, bilinear);
        } else
            draw_texture(&gameTex, bw, bh, rot, aspect, bilinear);
        draw_is_game = 0;
        int toast_on = toast_end > 0 && now_sec() < toast_end;
        if (show_fps || toast_on) {
            fill_rect(0, 0, 300, 10, RGB(0, 0, 0));
            if (toast_on) draw_text(0, 0, C_WHITE, "%s", toast);
            else draw_text(0, 0, C_YELLOW, "%3.0f%% %2.0ffps %4.1fms 68k%4.1f z80%4.1f", speed, fps, emu_ms, sek_ms, zet_ms);
            gsKit_TexManager_invalidate(gsGlobal, &uiTex);
            gsKit_TexManager_bind(gsGlobal, &uiTex);
            float sx = gsGlobal->Width / (float)FB_W, sy = gsGlobal->Height / (float)FB_H;
            float oy = gsGlobal->Height * 0.90f;   /* abajo, donde la tele no recorta */
            gsKit_prim_sprite_texture(gsGlobal, &uiTex, 20.0f, oy, 0.0f, 0.0f,
                                      20.0f + 300 * sx, oy + 10 * sy, 300.0f, 10.0f, 3,
                                      GS_SETREG_RGBAQ(0x80, 0x80, 0x80, 0x80, 0));
        }
        video_flip_async();
        est_draw += 0.1f * ((float)((now_sec() - t_iter) * g_game_hz) - est_draw);

        double el = now_sec() - stat_t0;
        if (el >= 1.0) {
            fps = (vs_handler_id >= 0 ? vs_shown - stat_sh0 : drawn) / el;   /* imagenes que han salido en la tele */
            stat_sh0 = vs_shown;
            speed = 100.0f * (float)(frames / el) / g_game_hz; /* velocidad del juego */
            emu_ms = stat_emu ? (float)(emu_acc * 1000.0 / stat_emu) : 0;
            sek_ms = stat_emu ? (float)(nProfSekTicks / 294912.0 / stat_emu) : 0;
            zet_ms = stat_emu ? (float)(nProfZetTicks / 294912.0 / stat_emu) : 0;
            if (all_frames < 3600) {
                float dm = (n_draw && n_nodraw) ? (float)((t_draw / n_draw - t_nodraw / n_nodraw) * 1000.0) : -1.0f;
                logf_("Perfil: frame %.1f ms (68000 %.1f, Z80 %.1f, resto %.1f; dibujo ~%.1f) | velocidad %.0f%%, %.0f imagenes/s\n", emu_ms, sek_ms, zet_ms,
                      emu_ms - sek_ms - zet_ms, dm, speed, fps);
            }
            {
                uint32_t tot = 0;
                for (int k = 0; k < 8; k++) tot += nProfSlot[k];
                if (tot && all_frames < 3600) {
                    float e = stat_emu ? 294912.0f * stat_emu : 1, d = n_draw ? 294912.0f * n_draw : 1;
                    logf_("  Desglose: YM2151 %.1f, K007232 %.1f, UPD7759 %.1f, titulo %.1f | dibujo: capas %.1f, sprites %.1f, mezcla %.1f, paleta %.1f\n",
                          nProfSlot[0] / e, nProfSlot[1] / e, nProfSlot[2] / e, nProfSlot[3] / e,
                          nProfSlot[4] / d, nProfSlot[5] / d, nProfSlot[6] / d, nProfSlot[7] / d);
                }
                {
                    u32 im, dm2; hwperf_stop(&im, &dm2);
                    float e = stat_emu ? 294912.0f * stat_emu : 1;
                    if (log_secs < 90 && stat_emu)
                        logf_("  Medido: CPU Konami %.1f ms, YM2151 %.1f ms, K053260 %.1f ms | fallos de cache por frame: codigo %u, datos %u | trozos max %d\n",
                              nProfSlot[8] / e, nProfSlot[9] / e, nProfSlot[10] / e, im / stat_emu, dm2 / stat_emu, (int)nPS2InterleaveMax);
                    hwperf_start();
                }
                memset(nProfSlot, 0, sizeof(nProfSlot));
            }
            t_draw = t_nodraw = 0; n_draw = n_nodraw = 0;
            nProfSekTicks = nProfZetTicks = 0;
            {
                static unsigned int i68 = 0, iz = 0, io = 0;
                if (log_secs < 90 && cfg_idle)
                    logf_("  Esperas saltadas: 68000 %.2f Mciclos/s, Z80 %.2f Mciclos/s, 6809/6309/Konami/HuC6280 %.2f Mciclos/s\n", (c68k_idle_cycles - i68) / 1e6, (z80_idle_cycles - iz) / 1e6, (ps2cpu_idle_cycles - io) / 1e6);
                i68 = c68k_idle_cycles; iz = z80_idle_cycles; io = ps2cpu_idle_cycles;
            }
            if (gs_frames && log_secs < 90) {
                logf_("  GS: %d imagenes, %.1f ms cada una en preparar, %d cuadrados, %d casillas subidas, %d cambios de paleta, %d envios\n",
                      gs_frames, gs_ticks / 294912.0f / gs_frames, gsr_stat_quads / gs_frames, gsr_stat_uploads, gsr_stat_states / gs_frames, gsr_stat_flushes);
            }
            gs_ticks = 0; gs_frames = 0; gsr_stat_quads = gsr_stat_uploads = gsr_stat_states = gsr_stat_flushes = 0;
            if (log_secs++ < 90)
                logf_("  Ritmo: dibuja %.0f%% | %d frames, %d dibujados, %d vsync | coste %.2f/%.2f frames (con/sin dibujo) | retraso max %.2f | cola %.1f frames | descartados %d, sin sonido %d\n",
                      draw_f * 100.0f, stat_emu, drawn, vs_count - stat_vs0, est_draw, est_nodraw, late_max,
                      q_n ? q_sum / q_n : 0.0f, drops, underruns);
            stat_vs0 = vs_count; late_max = 0; q_sum = 0; q_n = 0;
            all_emu += emu_acc; all_frames += stat_emu; all_skips += skipped_total; all_drops += drops;
            drops = underruns = 0;
            static int silent_warn = 0;
            if (snd_peak == 0 && audio_ok && silent_warn++ < 3) logf_("Aviso: el nucleo no ha generado sonido en el ultimo segundo\n");
            snd_peak_show = snd_peak; snd_peak = 0;
            frames = drawn = stat_emu = skipped_total = 0;
            emu_acc = 0;
            stat_t0 = now_sec();
        }
    }

    { u32 a, b; hwperf_stop(&a, &b); }
    vsync_async_end();
    if (pos_moved) {                            /* se guarda al salir: el USB daria un tiron en la partida */
        video_save_mode();
        logf_("Posicion de la imagen: %d,%d (60 Hz forzados: %s)\n", *cur_offx(), *cur_offy(), g_forced60 ? "si" : "no");
    }
    if (gsGlobal->CurrentPointer != cp_saved) { gsGlobal->CurrentPointer = cp_saved; gsKit_TexManager_init(gsGlobal); }
    g_log_buffered = 0;
    log_flush();
    if (all_frames)
        logf_("Media: %.2f ms por frame emulado (presupuesto %.2f ms), %d frames, %d sin dibujar, %d descartados\n",
              all_emu * 1000.0 / all_frames, 1000.0 / g_game_hz, all_frames, all_skips, all_drops);
    logf_("Salida del juego\n");
    BurnDrvExit();
    gsr_game_end();
    nPS2GsSupported = 0; PS2GsList = NULL;
    pBurnSoundOut = NULL;
    free(snd_buf);
    snd_buf = NULL;
    free(snd_out);
    snd_out = NULL;
    free(gameTex.Mem);
    gameTex.Mem = NULL;
    if (audio_ok) audsrv_stop_audio();
    /* esperar a que se suelten los botones */
    do { pad_update(); gsKit_sync_flip(gsGlobal); } while (pad_now[0]);
}

/* =============================================================== MENU === */

static int sel = 0, top = 0;

static void change_video_mode(void)
{
    int old = cur_vmode;
    int m = (cur_vmode + 1) % NUM_VMODES;
    video_set_mode(m);
    clock_t t0 = clock();
    int keep = 0;
    pad_now[0] = pad_prev[0] = 0xffff;
    while (1) {
        float el = (float)(clock() - t0) / CLOCKS_PER_SEC;
        if (el >= 10.0f) break;
        pad_update();
        if (PRESSED(PAD_CROSS)) { keep = 1; break; }
        if (PRESSED(PAD_CIRCLE)) break;
        fill_rect(0, 0, FB_W, FB_H, C_BG);
        ui_logo(120, 24, 80, 80);
        fill_rect(24, 116, 272, 60, C_PANEL);
        fill_rect(24, 116, 272, 2, C_ACC1);
        draw_strf(36, 126, C_YELLOW, 32, "Modo de video: %s", vmodes[m].name);
        draw_str(36, 142, C_WHITE, 32, "X: mantener   O: volver");
        draw_strf(36, 158, C_GREY, 32, "Se deshace en %d s", 10 - (int)el);
        ui_present();
    }
    if (!keep) video_set_mode(old);
    else video_save_mode();
}

/* lanza un juego: si es de otra familia, carga su ELF con el juego como argumento */
static void launch_game(int idx)
{
    const AllGame &g = GAME(idx);
    if (g.fam == app_family) {
        int drv = find_driver(g.name);
        if (drv < 0) { ui_message(g.full, "Driver no encontrado", C_RED); wait_any_button(); return; }
        run_game(drv);
        return;
    }
    char path[300];
    fam_elf_name(g.fam, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) {
        char msg[340];
        snprintf(msg, sizeof(msg), "Falta %s en la carpeta del emulador", strrchr(path, '/') ? strrchr(path, '/') + 1 : path);
        ui_message(g.full, msg, C_RED);
        wait_any_button();
        return;
    }
    fclose(f);
    logf_("Cargando %s para %s\n", path, g.name);
    ui_message(g.full, "Cargando el sistema...", C_WHITE);
    log_flush();
    if (audio_ok) audsrv_stop_audio();
    padPortClose(0, 0);
    padEnd();
    static char a0[300], a2[40];
    strncpy(a0, path, sizeof(a0) - 1);
    strncpy(a2, g.name, sizeof(a2) - 1);
    char *args[3] = { a0, (char *)"-juego", a2 };
    sbv_patch_disable_prefix_check();
    LoadELFFromFile(a0, 3, args);
    /* si vuelve, ha fallado */
    pad_init();
    logf_("No se pudo cargar %s\n", path);
    ui_message(g.full, "No se pudo cargar el sistema", C_RED);
    wait_any_button();
}

/* ================================================================ MENU == */

#define LIST_X    100
#define LIST_Y    22
#define LIST_ROWH 11
#define LIST_ROWS 15
#define LIST_W    (FB_W - LIST_X - 10)

static int ui_screen = 0;      /* 0 lista de juegos, 1 opciones */
static int opt_sel = 0;
static int pos_adjust = 0;     /* ajustando la posicion de la imagen */

static void ui_header(const char *right)
{
    fill_rect(0, 0, FB_W, 15, C_PANEL);
    fill_rect(0, 15, FB_W / 2, 1, C_ACC1);
    fill_rect(FB_W / 2, 15, FB_W / 2, 1, C_ACC2);
    draw_str(6, 4, C_WHITE, 8, "FBA-PS2");
    draw_str(70, 4, C_ACC1, 12, APP_VER_SHORT);
    int n = (int)strlen(right);
    draw_str(FB_W - 6 - n * 8, 4, C_GREY, 20, right);
}

static void ui_footer(const char *keys)
{
    fill_rect(0, FB_H - 13, FB_W, 13, C_PANEL);
    draw_str(6, FB_H - 10, C_GREY, 38, keys);
}

static void menu_draw_list(void)
{
    char right[32];
    snprintf(right, sizeof(right), "%d juegos", game_count);
    fill_rect(0, 0, FB_W, FB_H, C_BG);
    ui_header(right);

    /* panel izquierdo: logo y datos del juego elegido */
    fill_rect(0, 16, LIST_X - 6, FB_H - 16 - 13 - 40, C_PANEL);
    ui_logo(7, 21, 80, 80);
    if (game_count) {
        const char *year = GAME(sel).year;
        const char *manu = GAME(sel).manu;
        const char *sys = GAME(sel).sys;
        int y = 108;
        draw_str(6, y, C_ACC1, 11, "Ano");          y += 9;
        draw_str(6, y, C_WHITE, 11, year ? year : "?"); y += 12;
        draw_str(6, y, C_ACC1, 11, "Fabricante");   y += 9;
        draw_str(6, y, C_WHITE, 11, manu ? manu : "?"); y += 12;
        draw_str(6, y, C_ACC1, 11, "Sistema");      y += 9;
        draw_str(6, y, C_WHITE, 11, sys ? sys : "?"); y += 12;
        if (!games[sel].parent_ok) draw_str(6, y, C_YELLOW, 11, "Sin padre");
        else if (!games[sel].working) draw_str(6, y, C_GREY, 11, "No funciona");
        else draw_str(6, y, C_GREEN, 11, "Funciona");
    }

    /* lista */
    if (sel < top) top = sel;
    if (sel >= top + LIST_ROWS) top = sel - LIST_ROWS + 1;
    if (top < 0) top = 0;
    int maxch = LIST_W / 8 - 1;
    for (int i = 0; i < LIST_ROWS && top + i < game_count; i++) {
        int idx = top + i;
        int y = LIST_Y + i * LIST_ROWH;
        u16 c = games[idx].working ? C_WHITE : C_GREY;
        if (idx == sel) {
            fill_rect(LIST_X - 2, y - 2, LIST_W + 2, LIST_ROWH, C_SELBG);
            fill_rect(LIST_X - 2, y - 2, 2, LIST_ROWH, C_ACC2);
            if (c == C_WHITE) c = C_YELLOW;
        }
        draw_str(LIST_X + 4, y, c, maxch, GAME(idx).full);
    }
    if (game_count == 0) {
        /* decir que ha pasado de verdad: sin carpeta, vacia o con nombres que no conoce */
        int y = LIST_Y;
        if (!dir_ok) {
            y += 10 * draw_wrap(LIST_X, y, C_YELLOW, maxch, 3, "No existe la carpeta FBA/roms en el USB.") + 6;
            draw_wrap(LIST_X, y, C_GREY, maxch, 5, "Tiene que estar en la raiz: FBA, dentro roms, y ahi los .zip.");
        } else if (!zip_count) {
            y += 10 * draw_wrap(LIST_X, y, C_YELLOW, maxch, 3, "No hay ningun .zip en FBA/roms.") + 6;
            draw_strf(LIST_X, y, C_GREY, maxch, "Archivos vistos: %d", dir_files); y += 14;
            draw_wrap(LIST_X, y, C_GREY, maxch, 5, "Los juegos van en .zip, sin descomprimir y sin subcarpetas.");
        } else {
            draw_strf(LIST_X, y, C_YELLOW, maxch, "%d zip, ninguno sirve:", zip_count); y += 14;
            for (int i = 0; i < zip_count && i < 5; i++, y += 10) draw_strf(LIST_X, y, C_WHITE, maxch, " %s.zip", zips[i].name);
            draw_wrap(LIST_X, y + 6, C_GREY, maxch, 6, "O el nombre no es el de FBA 0.2.97.44, o ese sistema no esta incluido. Lista completa en fba_log.txt.");
        }
    }

    /* barra de desplazamiento */
    int tx = FB_W - 7, ty = LIST_Y - 2, th = LIST_ROWS * LIST_ROWH;
    fill_rect(tx, ty, 4, th, C_LINE);
    if (game_count > LIST_ROWS) {
        int hh = th * LIST_ROWS / game_count;
        if (hh < 8) hh = 8;
        int yy = ty + (th - hh) * top / (game_count - LIST_ROWS);
        fill_rect(tx, yy, 4, hh, C_ACC1);
    } else if (game_count) fill_rect(tx, ty, 4, th, C_ACC1);

    /* nombre completo del juego elegido */
    fill_rect(0, FB_H - 13 - 38, FB_W, 1, C_LINE);
    if (game_count) {
        draw_strf(6, FB_H - 13 - 33, C_ACC1, 38, "%d/%d  %s.zip", sel + 1, game_count, GAME(sel).name);
        draw_wrap(6, FB_H - 13 - 22, C_YELLOW, 38, 2, GAME(sel).full);
    }
    ui_footer("X Jugar  START Opciones  L1/R1 Letra");
}

/* --- opciones --- */
enum { OPT_VIDEO, OPT_SIZE, OPT_SOUND, OPT_SKIP, OPT_GS, OPT_IDLE, OPT_68K, OPT_TVSYNC, OPT_POS, OPT_RESCAN, OPT_BACK, OPT_COUNT };

static const char *opt_label(int i)
{
    static const char *l[OPT_COUNT] = {
        "Modo de video", "Imagen", "Sonido", "Saltar frames", "Dibujo por el GS", "Saltar esperas CPU",
        "Nucleo 68000", "Ritmo de la tele", "Posicion imagen", "Buscar juegos", "Volver"
    };
    return l[i];
}

static void opt_value(int i, char *buf, int n)
{
    buf[0] = 0;
    switch (i) {
        case OPT_VIDEO:  snprintf(buf, n, "%s", vmodes[cur_vmode].name); break;
        case OPT_SIZE:   snprintf(buf, n, "%s", cfg_size == 2 ? "Expandida" : "Normal"); break;
        case OPT_SOUND:  snprintf(buf, n, "%d Hz", core_rates[cfg_rate_idx]); break;
        case OPT_SKIP:   snprintf(buf, n, "%s", cfg_autoskip ? "Si" : "No"); break;
        case OPT_GS:     snprintf(buf, n, "%s", cfg_gs ? "Si" : "No"); break;
        case OPT_IDLE:   snprintf(buf, n, "%s", cfg_idle ? "Si" : "No"); break;
        case OPT_68K:    snprintf(buf, n, "%s", bSekC68KEnabled ? "C68K" : "Musashi"); break;
        case OPT_TVSYNC: snprintf(buf, n, "%s", g_hz < 55.0f ? "solo 60Hz" : (cfg_tvsync ? "Si" : "No")); break;
        case OPT_POS:    if (cfg_size == 2) snprintf(buf, n, "%s", cfg_edge_ok[edge_set()] ? "Ajustado" : "Sin hacer"); else snprintf(buf, n, "%d, %d", *cur_offx(), *cur_offy()); break;
    }
}

static const char *opt_help(int i)
{
    switch (i) {
        case OPT_VIDEO:  return "240p/288p: teles de tubo. 480p: por componentes. Pide confirmacion.";
        case OPT_SIZE:   return "Estira la imagen. Si hay franjas a los lados, pon la tele en 16:9. L2 + R1.";
        case OPT_SOUND:  return "Menos Hz = menos trabajo para la consola. 22050 ayuda en los juegos pesados.";
        case OPT_SKIP:   return "No: se dibuja todo. Si: si va justo se salta imagenes. En el juego: L2 + X.";
        case OPT_GS:     return "El chip grafico dibuja los juegos que lo admiten (mucho mas rapido).";
        case OPT_IDLE:   return "No emula los ratos en que la CPU del juego solo espera.";
        case OPT_68K:    return "C68K es mas rapido. Musashi solo para probar si un juego falla.";
        case OPT_TVSYNC: return "A 60 Hz, un frame del juego por cada refresco de la tele.";
        case OPT_POS:    return cfg_size == 2 ? "X: marcar los bordes de tu tele para que no sobre ni falte imagen." : "X para ajustar con la cruceta. CUADRADO centra.";
        case OPT_RESCAN: return "Vuelve a leer la carpeta FBA/roms del USB.";
        default:         return "Volver a la lista de juegos.";
    }
}

static void menu_draw_options(void)
{
    fill_rect(0, 0, FB_W, FB_H, C_BG);
    ui_header("Opciones");
    fill_rect(0, 16, LIST_X - 6, FB_H - 16 - 13, C_PANEL);
    ui_logo(7, 21, 80, 80);
    char v[32];
    for (int i = 0; i < OPT_COUNT; i++) {
        int y = LIST_Y + i * (LIST_ROWH + 2);
        u16 c = C_WHITE;
        if (i == opt_sel) {
            fill_rect(LIST_X - 2, y - 2, LIST_W + 8, LIST_ROWH, C_SELBG);
            fill_rect(LIST_X - 2, y - 2, 2, LIST_ROWH, C_ACC2);
            c = C_YELLOW;
        }
        draw_str(LIST_X + 4, y, c, 18, i == OPT_POS && cfg_size == 2 ? "Ajustar bordes" : opt_label(i));
        opt_value(i, v, sizeof(v));
        if (v[0]) draw_str(LIST_X + 4 + 18 * 8, y, C_ACC1, 9, v);
    }
    fill_rect(0, FB_H - 13 - 26, FB_W, 1, C_LINE);
    if (pos_adjust)
        draw_wrap(6, FB_H - 13 - 22, C_YELLOW, 38, 2, "Cruceta: mover la imagen. CUADRADO: centrar. X u O: terminar.");
    else
        draw_wrap(6, FB_H - 13 - 22, C_GREY, 38, 2, opt_help(opt_sel));
    ui_footer("Cruceta elegir/cambiar  X Aceptar  O Volver");
}

static void menu_draw(void)
{
    if (ui_screen == 1) menu_draw_options();
    else menu_draw_list();
}

/* Pantalla para marcar los bordes: dos esquinas que se llevan con la cruceta
   hasta que se ven justo en el borde de la tele */
static void adjust_edges(void)
{
    int corner = 0, hold = 0;
    int old[4]; memcpy(old, cfg_edge[edge_set()], sizeof(old));
    pad_now[0] = pad_prev[0] = 0xffff;
    while (1) {
        pad_update();
        if (PRESSED(PAD_CIRCLE)) { memcpy(cfg_edge[edge_set()], old, sizeof(old)); return; }
        if (PRESSED(PAD_CROSS)) { if (corner) break; corner = 1; }
        if (PRESSED(PAD_SQUARE)) corner ^= 1;
        if (pad_now[0] & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)) {
            if (hold == 0 || (hold > 15 && (hold & 1) == 0))
                edge_move(corner, !!(pad_now[0] & PAD_RIGHT) - !!(pad_now[0] & PAD_LEFT), !!(pad_now[0] & PAD_DOWN) - !!(pad_now[0] & PAD_UP));
            hold++;
        } else hold = 0;

        fill_rect(0, 0, FB_W, FB_H, C_BG);
        logo_w = 0;
        draw_str(40, 70, C_YELLOW, 32, "Ajustar los bordes de la tele");
        draw_wrap(40, 90, C_WHITE, 30, 5, corner ? "Paso 2 de 2: con la cruceta, lleva la esquina de ABAJO a la DERECHA justo al borde de la tele."
                                                : "Paso 1 de 2: con la cruceta, lleva la esquina de ARRIBA a la IZQUIERDA justo al borde de la tele.");
        draw_wrap(40, 140, C_GREY, 30, 3, "La linea amarilla debe verse entera y pegada al marco de la tele.");
        draw_str(40, 176, C_ACC1, 32, corner ? "X: guardar   CUADRADO: otra esquina" : "X: siguiente   O: cancelar");

        gsKit_clear(gsGlobal, GS_SETREG_RGBAQ(0, 0, 0, 0x80, 0));
        draw_texture(&uiTex, FB_W, FB_H, 0, 4.0f / 3.0f, video_lowres());
        float x0, y0, x1, y1, th = video_lowres() ? 2 : 4;
        edge_rect(&x0, &y0, &x1, &y1);
        u64 dim = GS_SETREG_RGBAQ(0x30, 0x60, 0x90, 0x80, 0), on = GS_SETREG_RGBAQ(0xff, 0xd0, 0x00, 0x80, 0);
        u64 a = corner ? dim : on, b = corner ? on : dim;
        gsKit_prim_sprite(gsGlobal, x0, y0, x1, y0 + th, 3, a);          /* arriba e izquierda */
        gsKit_prim_sprite(gsGlobal, x0, y0, x0 + 5, y1, 3, a);
        gsKit_prim_sprite(gsGlobal, x0, y1 - th, x1, y1, 3, b);          /* abajo y derecha */
        gsKit_prim_sprite(gsGlobal, x1 - 5, y0, x1, y1, 3, b);
        video_flip();
    }
    cfg_edge_ok[edge_set()] = 1;
}

/* cambia el valor de una opcion: dir = +1/-1 (derecha/izquierda), 0 = X */
static void opt_change(int i, int dir)
{
    int d = dir ? dir : 1;
    switch (i) {
        case OPT_VIDEO:  change_video_mode(); break;
        case OPT_SIZE:
            cfg_size = 3 - cfg_size;
            if ((cfg_size == 2 && cur_vmode != 2) != video_full) {
                video_set_mode(cur_vmode);
                measure_hz(); measure_hz_pending = 0;      /* aqui se sabe si hay que forzar los 60 Hz */
            }
            if (cfg_size == 2 && !cfg_edge_ok[edge_set()]) adjust_edges();       /* la primera vez */
            video_save_mode();
            break;
        case OPT_SOUND:  cfg_rate_idx = (cfg_rate_idx + NUM_CORE_RATES + d) % NUM_CORE_RATES; video_save_mode(); break;
        case OPT_SKIP:   cfg_autoskip ^= 1; video_save_mode(); break;
        case OPT_GS:     cfg_gs ^= 1; video_save_mode(); break;
        case OPT_IDLE:   cfg_idle ^= 1; video_save_mode(); break;
        case OPT_68K:    bSekC68KEnabled ^= 1; video_save_mode(); break;
        case OPT_TVSYNC: cfg_tvsync ^= 1; video_save_mode(); break;
        case OPT_POS:    if (!dir) { if (cfg_size == 2) { adjust_edges(); video_save_mode(); } else pos_adjust = 1; } break;
        case OPT_RESCAN:
            if (!dir) {
                ui_message("Buscando juegos", "Leyendo mass:/FBA/roms ...", C_WHITE);
                scan_zips(); build_game_list(); sel = top = 0; ui_screen = 0;
            }
            break;
        case OPT_BACK:   if (!dir) ui_screen = 0; break;
    }
}

int main(int argc, char *argv[])
{
    /* carpeta de los ELF (de argv[0]) y juego a arrancar directamente */
    if (argc > 0 && argv[0] && (strncmp(argv[0], "mass", 4) == 0)) {
        strncpy(app_dir, argv[0], sizeof(app_dir) - 1);
        char *sl = strrchr(app_dir, '/');
        if (!sl) sl = strrchr(app_dir, ':');
        if (sl) sl[1] = 0; else strcpy(app_dir, "mass:/FBA/");
    }
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "-juego")) autostart_game = argv[i + 1];
    reset_iop();
    load_modules();
    video_init();
    ui_init();
    pad_init();

    int usb_ready = 0;
    clock_t t0 = clock();
    while ((float)(clock() - t0) / CLOCKS_PER_SEC < 8.0f) {
        DIR *d = opendir("mass:/");
        if (d) { closedir(d); usb_ready = 1; break; }
        ui_splash("Esperando al USB...", C_YELLOW);
    }
    if (!usb_ready) {
        ui_message("FBA-PS2", "No se detecta el USB", C_RED);
        while (1) gsKit_sync_flip(gsGlobal);
    }

    sceCdInit(SCECdINoD);
    log_open();
    logf_("FBA-PS2 %s [%s] desde %s\n", APP_VERSION, all_fam_names[app_family], app_dir);
    for (int i = 0; i < g_irx_count; i++) logf_("IRX %-12s %d\n", g_irx[i].name, g_irx[i].id);

    int m = video_load_mode();
    if ((m >= 0 && m != cur_vmode) || (cfg_size == 2 && !video_full && cur_vmode != 2)) video_set_mode(m >= 0 ? m : cur_vmode);
    else video_apply_offset();

    audio_init();
    logf_("Audio: %s\n", audio_ok ? "ok" : "NO");

    BurnLibInit();
    C68KPreInitPS2();
    rs_tmp_cap = 4096 + 64;                    /* buffer de remuestreo: tambien al arrancar */
    rs_tmp = (short *)malloc(rs_tmp_cap * 4);
    logf_("Drivers en el nucleo: %u\n", nBurnDrvCount);

    ui_splash("Buscando juegos...", C_YELLOW);
    scan_zips();
    build_game_list();
    logf_("zips %d, juegos soportados %d\n", zip_count, game_count);
    /* zips que no son ningun juego de los sistemas incluidos (ni padre de uno) */
    for (int z = 0; z < zip_count; z++) {
        int found = 0;
        for (int i = 0; i < ALL_GAME_COUNT && !found; i++) {
            const AllGame &g = all_games[i];
            if (!strcmp(g.name, zips[z].name) || !strcmp(g.parent, zips[z].name) || !strcmp(g.board, zips[z].name)) found = 1;
        }
        if (!found) logf_("  %s.zip: no es ningun juego de los sistemas incluidos\n", zips[z].name);
    }
    arena_reserve();

    if (autostart_game) {
        for (int i = 0; i < game_count; i++)
            if (!strcmp(GAME(i).name, autostart_game)) { sel = i; launch_game(sel); break; }
        autostart_game = NULL;
    }

    while (1) {
        pad_update();
        if (ui_screen == 1) {
            /* opciones */
            if (pos_adjust) {
                int ch = 0;
                if (PRESSED(PAD_LEFT))  { (*cur_offx())--; ch = 1; }
                if (PRESSED(PAD_RIGHT)) { (*cur_offx())++; ch = 1; }
                if (PRESSED(PAD_UP))    { (*cur_offy())--; ch = 1; }
                if (PRESSED(PAD_DOWN))  { (*cur_offy())++; ch = 1; }
                if (PRESSED(PAD_SQUARE)) { if (g_forced60) cfg_offx60 = cfg_offy60 = OFF_NONE; else cfg_offx = cfg_offy = 0; ch = 1; }
                if (ch) { video_apply_offset(); video_save_mode(); }
                if (PRESSED(PAD_CROSS) || PRESSED(PAD_CIRCLE)) pos_adjust = 0;
            } else {
                if (PRESSED(PAD_DOWN)) opt_sel = (opt_sel + 1) % OPT_COUNT;
                if (PRESSED(PAD_UP)) opt_sel = (opt_sel + OPT_COUNT - 1) % OPT_COUNT;
                if (PRESSED(PAD_RIGHT)) opt_change(opt_sel, 1);
                if (PRESSED(PAD_LEFT)) opt_change(opt_sel, -1);
                if (PRESSED(PAD_CROSS)) opt_change(opt_sel, 0);
                if (PRESSED(PAD_CIRCLE) || PRESSED(PAD_START) || PRESSED(PAD_TRIANGLE)) ui_screen = 0;
            }
        } else if (game_count) {
            /* lista de juegos */
            if (PRESSED(PAD_DOWN) && sel < game_count - 1) sel++;
            if (PRESSED(PAD_UP) && sel > 0) sel--;
            if (PRESSED(PAD_RIGHT)) { sel += LIST_ROWS; if (sel >= game_count) sel = game_count - 1; }
            if (PRESSED(PAD_LEFT)) { sel -= LIST_ROWS; if (sel < 0) sel = 0; }
            if (PRESSED(PAD_R1)) {
                char c0 = tolower((unsigned char)GAME(sel).full[0]);
                while (sel < game_count - 1) {
                    if (tolower((unsigned char)GAME(sel).full[0]) != c0) break;
                    sel++;
                }
            }
            if (PRESSED(PAD_L1)) {
                if (sel > 0) sel--;
                char c0 = tolower((unsigned char)GAME(sel).full[0]);
                while (sel > 0) {
                    if (tolower((unsigned char)GAME(sel - 1).full[0]) != c0) break;
                    sel--;
                }
            }
            if (PRESSED(PAD_CROSS)) launch_game(sel);
            if (PRESSED(PAD_START)) { ui_screen = 1; opt_sel = 0; }
            if (PRESSED(PAD_TRIANGLE)) { opt_sel = OPT_RESCAN; opt_change(OPT_RESCAN, 0); }
        } else {
            if (PRESSED(PAD_START)) { ui_screen = 1; opt_sel = 0; }
            if (PRESSED(PAD_TRIANGLE)) { opt_change(OPT_RESCAN, 0); }
        }
        if (measure_hz_pending) { measure_hz(); measure_hz_pending = 0; logf_("Tele medida: %.2f Hz\n", g_hz); }

        menu_draw();
        ui_present();
    }
    return 0;
}
