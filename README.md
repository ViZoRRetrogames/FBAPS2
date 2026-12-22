<p align="center">
  <a href="https://youtu.be/rPpZtgroVv8">
    <img src="Preview.png" alt="FBA-PS2: ver el vídeo en YouTube / watch the video on YouTube" width="550">
  </a>
</p>

# FBA-PS2 — FB Alpha para PlayStation 2 (BETA)

**[Español](#español) · [English](#english)**

Port de FB Alpha 0.2.97.44 (base libretro/fbalpha) a PlayStation 2 real, pensado para jugar
a los clásicos arcade **a velocidad completa y sin saltar imágenes**.

🎁 **Este proyecto es un regalo de [ViZoR RetroGames](https://www.youtube.com/@ViZoRRetrogames) a la comunidad de PS2.**  
🎁 **This project is a gift from [ViZoR RetroGames](https://www.youtube.com/@ViZoRRetrogames) to the PS2 community.**

*Proyecto/idea empezada por ViZoR RetroGames y terminada con ayuda de Claude (Anthropic).*
*Project/idea started by ViZoR RetroGames and finished with the help of Claude (Anthropic).*

> ⚠️ **Versión BETA (v0.41).** No todos los sistemas van igual de rápidos: mira
> [Rendimiento](#rendimiento) antes de probar. Los informes con el archivo `fba_log.txt` son bienvenidos.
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

### Puntos fuertes

- **Dibuja el chip gráfico de la PS2 (GS).** En los juegos que lo admiten, el GS pinta fondos y sprites en
  lugar del procesador, que queda libre para emular la placa. Se puede activar o desactivar en Opciones.
  Hoy lo usan las placas de Konami y de Sega indicadas en [Rendimiento](#rendimiento).
- **Salta los tiempos de espera.** Las CPU de una placa pasan mucho rato dando vueltas esperando un aviso. El
  emulador lo detecta y no emula esa espera (68000, Z80, 6809, 6309, Konami, HuC6280 y microcontrolador 8751).
  En Golden Axe, saltar las esperas del 8751 bajó la media de 27,7 a 25,0 ms por imagen en consola, sin cambiar
  el sonido ni la imagen en las pruebas.
- **60 Hz también en consolas PAL**, incluso en las que ignoran el modo NTSC (se puede desactivar).
- **Triple imagen:** no se pierden imágenes ya dibujadas mientras se espera a la tele.
- **Sonido con prioridad:** si un juego va justo se puede optar por dibujar menos imágenes en vez de frenarlo.
- **CPU y sonido rehechos para la PS2:** 68000 C68K, CPU Konami y YM2151 adaptados al procesador de la consola.
- **Arreglos por chip, no por juego:** cada mejora beneficia a todas las placas que llevan ese chip.
- **Más memoria para los juegos:** un ELF por familia y un único bloque de memoria sin fragmentar.
- **Un solo menú para todo:** abres `FBA.ELF` y él carga el sistema que toca.
- **Registro detallado** (`fba_log.txt`) con el tiempo de cada parte, para saber qué frena un juego.

### Rendimiento

Medido en una PS2 PAL real (el límite para ir a velocidad completa es de 16,7 ms por imagen):

| Juego | Media por imagen | Resultado |
|---|---|---|
| The Simpsons (Konami) | 9,4 ms | velocidad completa |
| Asterix (Konami) | 9,8 ms | velocidad completa |
| Vendetta (Konami) | 13,5 ms | velocidad completa, con bajadas al 93-96 % en escenas cargadas |
| Golden Axe (Sega) | 8,7 ms (en modo PAL 50 Hz) | velocidad completa |
| The Ninja Kids (Taito) | 30,9 ms (v0.39) | lento (36-73 %) |

- **Konami** es el sistema más trabajado: en las placas con los chips K052109/K051960/K053245/K053247
  dibuja el chip gráfico de la PS2. Las placas Konami con otros chips (Gradius 3, 88 Games, Xexex,
  Mystic Warriors…) siguen dibujándose con el procesador y van más lentas.
- **Sega System 16A, 16B y 18** (Golden Axe, Shinobi, Altered Beast…): también dibuja el chip gráfico. En consola
  solo se ha probado Golden Axe. Las copias bootleg, los juegos de pistola y las placas de OutRun, After Burner y
  similares siguen dibujándose con el procesador.
- **El resto de sistemas** dibuja con el procesador: los juegos sencillos o antiguos pueden ir bien,
  los más cargados van lentos. La mayoría no se ha probado juego a juego en una consola.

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

**Así tiene que quedar el USB:**

```text
USB (FAT32)
└── FBA/
    ├── FBA.ELF              ← arranca siempre este
    ├── FBA_ATARI.ELF
    ├── FBA_CAVE.ELF
    ├── FBA_CPS1.ELF
    ├── FBA_DATAEAST.ELF
    ├── FBA_IREM.ELF
    ├── FBA_KONAMI.ELF
    ├── FBA_PSIKYO.ELF
    ├── FBA_SEGA.ELF
    ├── FBA_TAITO.ELF
    ├── FBA_TOAPLAN.ELF
    ├── FBA_VARIOS.ELF
    ├── fba.cfg              ← configuración (se crea sola)
    ├── fba_log.txt          ← registro (se crea solo)
    └── roms/
        ├── simpsons.zip     ← tus ROMs, en zip y sin cambiarles el nombre
        ├── goldnaxe.zip
        └── ...
```

> 📌 **De momento solo carga desde USB** (la carpeta `FBA` tiene que estar en la raíz). En el futuro se plantea
> añadir otros dispositivos: MMCE, disco duro (HDD), MX4SIO, etc.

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
| L2 + cruceta | Mover la imagen en la pantalla (se guarda al salir del juego) |

Se pueden usar los dos mandos (jugadores 1 y 2).

### Opciones

- **Modo de video:** PAL 50 Hz, NTSC 60 Hz o 480p (con confirmación). Si la consola ignora los 60 Hz
  (pasa en algunas PAL), el programa los fuerza. Si tu tele no los admite, pon `forzar_60hz = 0` en `fba.cfg`.
- **Sonido:** frecuencia de trabajo del núcleo. 22050 Hz aligera los juegos más pesados.
- **Saltar imágenes:** solo si el juego va justo; por defecto no hace falta.
- **Dibujo por el GS:** el chip gráfico de la PS2 dibuja los juegos que lo admiten
  (de momento los de Konami y Sega indicados arriba). El resto dibuja por el procesador.
- **Saltar esperas CPU:** no emula los ratos en que la CPU del juego solo espera.
- **Núcleo 68000:** C68K (rápido) o Musashi (para comprobar si un juego falla).
- **Ritmo de la tele, Posición de imagen, Buscar juegos.**

La configuración se guarda en `FBA/fba.cfg` (texto legible) y el registro en
`FBA/fba_log.txt` (se añade cada sesión con fecha y hora).

### Problemas conocidos

- Con el dibujo por GS puede haber errores de superposición de capas o de un píxel en sprites con zoom.
  Se puede desactivar *Dibujo por el GS* en Opciones.
- Con los 60 Hz forzados la imagen puede salir descolocada: muévela con L2 + cruceta durante el juego.
- Al elegir un juego de otra familia se carga su ELF: tarda unos segundos más.
- **Memoria:** la PS2 tiene 32 MB y a cada ELF le quedan entre 16 y 24 MB para el juego. Unos 660 juegos
  piden más (por ejemplo DoDonPachi, Gunbird, ESP Ra.De., Raiden DX, Gaiapolis o casi todo Taito F3) y no
  arrancan. Todos los sistemas tienen juegos que sí caben: CPS1 y los clásicos caben enteros. Lista completa
  en [`MEMORIA.md`](MEMORIA.md).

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
- `tools/eesim/` — simulador del procesador de la PS2 usado para medir y buscar los puntos lentos.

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

> ⚠️ **BETA (v0.41).** Speed varies a lot between systems: see [Performance](#performance) first.
> Reports with `fba_log.txt` are welcome.

### Systems

One ELF per system family (see the table above) so each game gets as much of the PS2's 32 MB as
possible. **Always launch `FBA.ELF`**: it lists every game on your USB drive and loads the right
ELF automatically. Neo-Geo and CPS2 are not included yet.

### Highlights

- **The PS2 graphics chip (GS) does the drawing.** In supported games the GS paints backgrounds and sprites
  instead of the CPU, which is left free to emulate the board. It can be switched on or off in Options.
  Today it is used by the Konami and Sega boards listed under [Performance](#performance).
- **Idle-loop skipping.** Arcade CPUs spend a lot of time spinning while they wait for an event. The emulator
  detects this and does not emulate the wait (68000, Z80, 6809, 6309, Konami, HuC6280 and the 8751
  microcontroller). In Golden Axe, skipping the 8751 waits cut the average from 27.7 to 25.0 ms per frame on
  the console, with identical sound and picture in our tests.
- **60 Hz on PAL consoles too**, even those that ignore the NTSC mode (can be disabled).
- **Triple buffering:** finished frames are not lost while waiting for the TV.
- **Sound first:** if a game is borderline you can choose to draw fewer frames instead of slowing it down.
- **CPU and sound cores reworked for the PS2:** C68K 68000, Konami CPU and YM2151 tuned for the console's CPU.
- **Fixes per chip, not per game:** each improvement benefits every board using that chip.
- **More memory for games:** one ELF per family and a single unfragmented memory block.
- **One menu for everything:** launch `FBA.ELF` and it loads the right system.
- **Detailed log** (`fba_log.txt`) with the time spent in each part, to find out what slows a game down.

### Performance

Measured on a real PAL PS2 (a frame must take less than 16.7 ms to run at full speed):

| Game | Average per frame | Result |
|---|---|---|
| The Simpsons (Konami) | 9.4 ms | full speed |
| Asterix (Konami) | 9.8 ms | full speed |
| Vendetta (Konami) | 13.5 ms | full speed, dropping to 93–96 % in busy scenes |
| Golden Axe (Sega) | 8.7 ms (in PAL 50 Hz mode) | full speed |
| The Ninja Kids (Taito) | 30.9 ms (v0.39) | slow (36–73 %) |

- **Konami** is the most polished system: on boards using the K052109/K051960/K053245/K053247 chips the
  PS2 graphics chip does the drawing. Konami boards with other chips (Gradius 3, 88 Games, Xexex, Mystic
  Warriors…) are still drawn by the CPU and run slower.
- **Sega System 16A, 16B and 18** (Golden Axe, Shinobi, Altered Beast…): also drawn by the graphics chip. Only
  Golden Axe has been tested on a console. Bootlegs, gun games and the OutRun, After Burner and similar boards are
  still drawn by the CPU.
- **All other systems** are drawn by the CPU: simple or older games may run fine, busy ones are slow. Most
  have not been tested game by game on a console.

### Install

1. Copy the `FBA` folder to the root of a FAT32 USB drive (keep all ELFs together).
2. Put your zipped ROMs in `FBA/roms/`. Both the FB Alpha 0.2.97.44 romset and the current FBNeo romset
   work (checked against FBNeo's official DAT: 94 % of games load as-is; the rest were redumped by
   FBNeo). 0.2.97.39 mostly works but some games (e.g. Golden Axe) miss files. Clones need the parent zip.
3. Launch `FBA.ELF` from wLaunchELF, FMCB, OPL or any other loader.

**This is how the USB drive must look:**

```text
USB (FAT32)
└── FBA/
    ├── FBA.ELF              ← always launch this one
    ├── FBA_ATARI.ELF
    ├── FBA_CAVE.ELF
    ├── FBA_CPS1.ELF
    ├── FBA_DATAEAST.ELF
    ├── FBA_IREM.ELF
    ├── FBA_KONAMI.ELF
    ├── FBA_PSIKYO.ELF
    ├── FBA_SEGA.ELF
    ├── FBA_TAITO.ELF
    ├── FBA_TOAPLAN.ELF
    ├── FBA_VARIOS.ELF
    ├── fba.cfg              ← settings (created automatically)
    ├── fba_log.txt          ← log (created automatically)
    └── roms/
        ├── simpsons.zip     ← your ROMs, zipped, keep their original names
        ├── goldnaxe.zip
        └── ...
```

> 📌 **Only USB is supported for now** (the `FBA` folder must be in the root). Other devices are being considered
> for the future: MMCE, hard drive (HDD), MX4SIO, etc.

No ROMs are included. Only use ROMs you are entitled to use.

### Controls

Game list: D-pad to move, left/right for pages, L1/R1 jump by letter, X play, START options,
TRIANGLE rescan.

In game: SELECT coin, START start, SQUARE/X/CIRCLE/TRIANGLE/L1/R1 buttons 1–6.
SELECT+START (hold 1 s) or L1+L2+R1+R2 returns to the list. L2+TRIANGLE speed display,
L2+SQUARE smooth filter, L2+CIRCLE rotate, L2+X frameskip, L2+D-pad move the picture. Two pads supported.

### Known limitations

- GS drawing can show layer-overlap or one-pixel errors on zoomed sprites (turn *GS drawing* off in Options).
- Some PAL consoles ignore the 60 Hz mode, so the program forces it. If the picture is misplaced, move it with
  L2+D-pad in game; if your TV does not accept it, set `forzar_60hz = 0` in `FBA/fba.cfg`.
- **Memory:** the PS2 has 32 MB and each ELF leaves 16–24 MB for the game. About 660 games need more
  (e.g. DoDonPachi, Gunbird, ESP Ra.De., Raiden DX, Gaiapolis, most of Taito F3) and won't start. CPS1 and the
  classics fit completely. Full list in [`MEMORIA.md`](MEMORIA.md).

### Building

Requires ps2dev (ps2sdk + gsKit) with `PS2DEV`/`PS2SDK` set and the tools on `PATH`, plus `perl`
and `python3`. Run `make` at the top level; the ELFs end up in `app/out/`.
`tools/harness/` is the PC test bench and `tools/eesim/` the PS2 CPU simulator used for profiling.

### License and credits

FB Alpha code is subject to the FB Alpha license, included **verbatim** in `LICENSE.txt` (non-commercial, no
donations, source must be public, no ROMs). The FBA-PS2 own code is additionally covered by
`LICENSE-FBA-PS2.md`: any modification or project using it must credit **FBA-PS2 by ViZoR RetroGames** with a
link to this repository. See `CREDITS.md`.
