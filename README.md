# FBA-PS2 — FB Alpha para PlayStation 2 (BETA)

**[Español](#español) · [English](#english)**

Port de FB Alpha 0.2.97.44 (base libretro/fbalpha) a PlayStation 2 real, pensado para jugar
a los clásicos arcade **a velocidad completa y sin saltar imágenes**.

*Proyecto/idea empezada por ViZoR RetroGames y terminada con ayuda de Claude (Anthropic).*
*Project/idea started by ViZoR RetroGames and finished with the help of Claude (Anthropic).*

> ⚠️ **Versión BETA (v0.32).** Funciona bien en los juegos probados en consola real
> (TMNT, Turtles in Time, Final Fight, Prehistoric Isle, Pac-Man…). Los sistemas nuevos
> de esta versión (Sega, Taito, Data East, Irem, Toaplan, Cave, Psikyo, Atari y varios)
> compilan y arrancan, pero **todavía no se han probado juego a juego en una PS2**.
> Los informes con el archivo `fba_log.txt` son bienvenidos.

---

## Español

### Qué incluye

| ELF | Sistemas |
|---|---|
| `FBA.ELF` | Clásicos anteriores a 1990 (Pac-Man, 1942, Prehistoric Isle, SNK, Namco…) y Galaxian |
| `FBA_KONAMI.ELF` | Konami (TMNT, Turtles in Time, Sunset Riders, The Simpsons…) |
| `FBA_CPS1.ELF` | Capcom CPS1 (Final Fight, Street Fighter II, Knights of the Round…) |
| `FBA_SEGA.ELF` | Sega System 1/16/18, X/Y-Board… (Golden Axe, Altered Beast, Shinobi…) |
| `FBA_TAITO.ELF` | Taito (Bubble Bobble, Rastan, Rainbow Islands…) |
| `FBA_DATAEAST.ELF` | Data East |
| `FBA_IREM.ELF` | Irem (R-Type, In The Hunt…) |
| `FBA_TOAPLAN.ELF` | Toaplan |
| `FBA_CAVE.ELF` | Cave |
| `FBA_PSIKYO.ELF` | Psikyo |
| `FBA_VARIOS.ELF` | Arcades de los 90 de otras compañías |
| `FBA_ATARI.ELF` | Atari |

No incluye todavía **Neo-Geo ni CPS2**.

Cada familia es un ELF aparte para dejar el máximo de memoria libre a los juegos (la PS2
solo tiene 32 MB). No hace falta abrirlos a mano: **arranca siempre `FBA.ELF`**, que muestra
todos los juegos de tu USB y carga solo el ELF que toca cuando eliges un juego.

### Instalación

1. Copia la carpeta `FBA` en la raíz de un USB en FAT32 (todos los ELF deben estar juntos).
2. Pon tus ROMs en `FBA/roms/` en zip. Sirven el romset de **FB Alpha 0.2.97.44** y el romset actual
   de **FBNeo** (comparado con su lista oficial: el 94 % de los juegos cargan tal cual; el resto son
   juegos cuyas ROMs FBNeo ha vuelto a volcar). El de 0.2.97.39 también vale para casi todo, pero a
   algunos juegos (p. ej. Golden Axe) les faltan ficheros. Los clones necesitan el zip del padre.
3. Arranca `FBA.ELF` desde wLaunchELF, FMCB, OPL u otro lanzador.

No se incluye ninguna ROM. Usa solo ROMs que tengas derecho a usar.

### Controles

**Lista de juegos**

| Botón | Acción |
|---|---|
| Cruceta arriba/abajo | Moverse |
| Cruceta izquierda/derecha | Página anterior/siguiente |
| L1 / R1 | Letra anterior/siguiente |
| X | Jugar |
| START | Opciones |
| TRIÁNGULO | Volver a buscar juegos |

**Durante la partida**

| Botón | Acción |
|---|---|
| SELECT | Moneda |
| START | Start |
| CUADRADO, X, CÍRCULO, TRIÁNGULO, L1, R1 | Botones 1 a 6 |
| SELECT + START (1 segundo) | Volver a la lista |
| L1 + L2 + R1 + R2 | Volver a la lista al instante |
| L2 + TRIÁNGULO | Mostrar/ocultar velocidad |
| L2 + CUADRADO | Filtro suave on/off |
| L2 + CÍRCULO | Girar la imagen |
| L2 + X | Saltar imágenes on/off |

Se pueden usar los dos mandos (jugadores 1 y 2).

### Opciones

- **Modo de video:** PAL 50 Hz, NTSC 60 Hz o 480p (con confirmación).
- **Sonido:** frecuencia de trabajo del núcleo. 22050 Hz aligera los juegos más pesados.
- **Saltar imágenes:** solo si el juego va justo; por defecto no hace falta.
- **Dibujo por el GS:** el chip gráfico de la PS2 dibuja los juegos que lo admiten
  (de momento los de Konami). El resto dibuja por el procesador.
- **Saltar esperas CPU:** no emula los ratos en que la CPU del juego solo espera.
- **Núcleo 68000:** C68K (rápido) o Musashi (para comprobar si un juego falla).
- **Ritmo de la tele, Posición de imagen, Buscar juegos.**

La configuración se guarda en `FBA/fba.cfg` (texto legible) y el registro en
`FBA/fba_log.txt` (se añade cada sesión con fecha y hora).

### Problemas conocidos

- Turtles in Time con dibujo por GS: algún error de superposición de capas en ciertas escenas.
  Se puede desactivar *Dibujo por el GS* en Opciones.
- Los sistemas nuevos de esta BETA están sin probar en consola real.
- Al elegir un juego de otra familia se carga su ELF: tarda unos segundos más.

### Compilar

Necesitas [ps2dev](https://github.com/ps2dev/ps2dev) (ps2sdk + gsKit) con `PS2DEV`, `PS2SDK`
y las herramientas en el `PATH`, además de `perl` y `python3`.

```sh
make            # nucleo (core/) y todos los ELF (app/out/)
```

- `core/` — núcleo FB Alpha modificado (`core/src`) y las piezas propias de PS2 (`core/ps2`):
  núcleo 68000 C68K, salto de esperas, memoria en un único bloque, lista de dibujo para el GS…
- `app/` — el programa de PS2: menú, vídeo (gsKit), dibujo por GS (`gsrender.cpp`), sonido
  (audsrv), mandos y carga de ELF por familia.
- `tools/harness/` — banco de pruebas en PC usado durante el desarrollo (comparación bit a bit,
  simulador del GS).

### Licencia y créditos

- El código de FB Alpha está sujeto a su licencia, incluida **literalmente** en [`LICENSE.txt`](LICENSE.txt):
  uso no comercial, **sin donaciones**, código fuente público y sin ROMs.
- El código propio de FBA-PS2 tiene además su propia licencia, [`LICENSE-FBA-PS2.md`](LICENSE-FBA-PS2.md).
  Cualquier modificación o proyecto que lo use debe indicar que está basado en **FBA-PS2 de ViZoR RetroGames**,
  con un enlace a este repositorio.
- Ver también [`CREDITS.md`](CREDITS.md).

---

## English

### What it is

A port of FB Alpha 0.2.97.44 (libretro/fbalpha base) to real PlayStation 2 hardware, aimed at
playing classic arcade games **at full speed without frameskip**.

> ⚠️ **BETA (v0.32).** Tested on real hardware with TMNT, Turtles in Time, Final Fight,
> Prehistoric Isle, Pac-Man and others. The systems added in this release (Sega, Taito,
> Data East, Irem, Toaplan, Cave, Psikyo, Atari and misc.) build and boot but have **not yet
> been tested game by game on a PS2**. Reports with `fba_log.txt` are welcome.

### Systems

One ELF per system family (see the table above) so each game gets as much of the PS2's 32 MB as
possible. **Always launch `FBA.ELF`**: it lists every game on your USB drive and loads the right
ELF automatically. Neo-Geo and CPS2 are not included yet.

### Install

1. Copy the `FBA` folder to the root of a FAT32 USB drive (keep all ELFs together).
2. Put your zipped ROMs in `FBA/roms/`. Both the FB Alpha 0.2.97.44 romset and the current FBNeo romset
   work (checked against FBNeo's official DAT: 94 % of games load as-is; the rest were redumped by
   FBNeo). 0.2.97.39 mostly works but some games (e.g. Golden Axe) miss files. Clones need the parent zip.
3. Launch `FBA.ELF` from wLaunchELF, FMCB, OPL or any other loader.

No ROMs are included. Only use ROMs you are entitled to use.

### Controls

Game list: D-pad to move, left/right for pages, L1/R1 jump by letter, X play, START options,
TRIANGLE rescan.

In game: SELECT coin, START start, SQUARE/X/CIRCLE/TRIANGLE/L1/R1 buttons 1–6.
SELECT+START (hold 1 s) or L1+L2+R1+R2 returns to the list. L2+TRIANGLE speed display,
L2+SQUARE smooth filter, L2+CIRCLE rotate, L2+X frameskip. Two pads supported.

### Building

Requires ps2dev (ps2sdk + gsKit) with `PS2DEV`/`PS2SDK` set and the tools on `PATH`, plus `perl`
and `python3`. Run `make` at the top level; the ELFs end up in `app/out/`.

### License and credits

FB Alpha code is subject to the FB Alpha license, included **verbatim** in `LICENSE.txt` (non-commercial, no
donations, source must be public, no ROMs). The FBA-PS2 own code is additionally covered by
`LICENSE-FBA-PS2.md`: any modification or project using it must credit **FBA-PS2 by ViZoR RetroGames** with a
link to this repository. See `CREDITS.md`.
