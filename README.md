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

> ⚠️ **Versión BETA (v0.46).** No todos los sistemas van igual de rápidos: mira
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
  Hoy lo usan placas de Konami, Sega, CPS1 y Data East: ver [Rendimiento](#rendimiento).
- **Salta los tiempos de espera.** Las CPU de una placa pasan mucho rato dando vueltas esperando un aviso. El
  emulador lo detecta y no emula esa espera (68000, Z80, 6809, 6309, Konami, HuC6280 y microcontrolador 8751).
  En Golden Axe, saltar las esperas del 8751 bajó la media de 27,7 a 25,0 ms por imagen en consola, sin cambiar
  el sonido ni la imagen en las pruebas.
- **60 Hz también en consolas PAL**, incluso en las que ignoran el modo NTSC (se puede desactivar).
- **Triple imagen:** no se pierden imágenes ya dibujadas mientras se espera a la tele.
- **Sin saltar frames por defecto.** Si un juego va justo, se puede activar a mano para que no se frene.
- **Imagen normal o expandida:** la expandida se estira hasta los bordes de la tele, que marcas tú una sola vez.
- **CPU y sonido rehechos para la PS2:** 68000 C68K, CPU Konami, ARM, YM2151 y YM2612/YM3438 adaptados al
  procesador de la consola.
- **Arreglos por chip, no por juego:** cada mejora beneficia a todas las placas que llevan ese chip.
- **Más memoria para los juegos:** un ELF por familia y un único bloque de memoria sin fragmentar.
- **Un solo menú para todo:** abres `FBA.ELF` y él carga el sistema que toca.
- **Registro detallado** (`fba_log.txt`) con el tiempo de cada parte, para saber qué frena un juego.

### Rendimiento

**El objetivo es que todo vaya fluido sin saltarse frames, y todavía no está cumplido.** Esto es lo medido en una
PS2 PAL real. Un juego de 60 Hz necesita bajar de 16,7 ms por imagen:

| Juego | Versión | Media por imagen | Resultado |
|---|---|---|---|
| The Simpsons (Konami) | v0.41 | 9,4 ms | velocidad completa |
| Asterix (Konami) | v0.41 | 9,8 ms | velocidad completa |
| Vendetta (Konami) | v0.41 | 13,5 ms | velocidad completa, con bajadas al 93-96 % |
| Golden Axe (Sega) | v0.41 | 8,7 ms * | velocidad completa |
| Karnov (Data East) | v0.43 | 4-9,6 ms * | velocidad completa |
| Bad Dudes (Data East) | v0.44 | 12,8 ms * | velocidad completa |
| Robocop 2 (Data East) | v0.44 | 11,9 ms * | velocidad completa jugando; 69 % en una pantalla de la intro |
| Cabal (clásicos) | v0.44 | 14,1 ms * | 96-100 % |
| Night Slashers (Data East) | v0.46 | 12,0 ms * | casi siempre 94-100 %, con bajadas al 68 % en las peleas más cargadas |
| Shadow Dancer (Sega) | v0.46 | 8,8 ms * | velocidad completa |
| Out Run (Sega) | v0.46 | 15,9 ms * | lento conduciendo (74-84 %) |
| The Ninja Kids (Taito) | v0.39 | 30,9 ms | lento (36-73 %) |

\* En modo PAL 50 Hz. A 50 Hz la tele enseña 50 imágenes por segundo: un juego de 60 pierde 10 aunque vaya sobrado.
Para verlas todas, elige NTSC 60 Hz en Opciones.

**Quién dibuja en cada sistema.** Que dibuje el chip gráfico ayuda mucho, pero no garantiza la velocidad completa:

| Sistema | Dibujo |
|---|---|
| Konami | Chip gráfico en las placas con K052109, K051960, K053245 y K053247. El resto (Gradius 3, 88 Games…), procesador |
| CPS1 | Chip gráfico |
| Sega | Chip gráfico en System 16A, 16B y 18, Out Run, Turbo Out Run, Super Hang-On y X-Board (After Burner, Thunder Blade). Procesador en Hang-On, Space Harrier, Enduro Racer, Y-Board, bootlegs y juegos de pistola |
| Data East | Chip gráfico en unos 99 juegos de 287 (Robocop, Bad Dudes, Karnov, Caveman Ninja, Robocop 2, Night Slashers…) |
| Taito, Irem, Toaplan, Cave, Psikyo, Atari, clásicos y varios | Procesador: los juegos sencillos o antiguos pueden ir bien, los cargados van lentos |

La mayoría de juegos no se ha probado uno a uno en una consola.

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
| L2 + X | Saltar frames on/off |
| L2 + R1 | Imagen normal / expandida |
| L2 + cruceta | Imagen normal: moverla. Expandida: mover el borde de arriba y la izquierda |
| L1 + L2 + cruceta | Expandida: mover el borde de abajo y la derecha |

Se pueden usar los dos mandos (jugadores 1 y 2).

### Opciones

- **Modo de video:** PAL 50 Hz, NTSC 60 Hz, 480p, 240p o 288p (con confirmación). Si la consola ignora los 60 Hz
  (pasa en algunas PAL), el programa los fuerza. Si tu tele no los admite, pon `forzar_60hz = 0` en `fba.cfg`.
- **Sonido:** frecuencia de trabajo del núcleo. 22050 Hz aligera los juegos más pesados.
- **Imagen:** *Normal* (4:3) o *Expandida* (se estira hasta los bordes de la tele). La primera vez se marcan las
  dos esquinas con la cruceta, y se guarda.
- **Saltar frames:** apagado por defecto. Encendido, si el juego va justo se dibujan menos imágenes.
- **Dibujo por el GS:** el chip gráfico de la PS2 dibuja los juegos que lo admiten
  (ver [Rendimiento](#rendimiento)). El resto dibuja por el procesador.
- **Saltar esperas CPU:** no emula los ratos en que la CPU del juego solo espera.
- **Núcleo 68000:** C68K (rápido) o Musashi (para comprobar si un juego falla).
- **Ritmo de la tele, Posición de imagen, Buscar juegos.**

La configuración se guarda en `FBA/fba.cfg` (texto legible) y el registro en
`FBA/fba_log.txt` (se añade cada sesión con fecha y hora).

### Problemas conocidos

- Con el dibujo por GS puede haber errores de superposición de capas o de un píxel en sprites con zoom.
  Se puede desactivar *Dibujo por el GS* en Opciones.
- Con los 60 Hz forzados la imagen puede salir descolocada: muévela con L2 + cruceta durante el juego.
- **Franjas negras a los lados en una pantalla 16:9:** la PS2 envía una señal 4:3 y es la pantalla la que añade las
  franjas. El emulador no puede dibujar ahí. Pon el formato de la tele o del monitor en 16:9, Completo o Ancho.
- Al elegir un juego de otra familia se carga su ELF: tarda unos segundos más.
- **Memoria:** la PS2 tiene 32 MB y a cada ELF le quedan entre 16 y 24 MB para el juego. Unos 660 juegos
  piden más (por ejemplo DoDonPachi, Gunbird, ESP Ra.De., Raiden DX, Gaiapolis, Bucky O'Hare o casi todo Taito F3) y
  no arrancan. CPS1 cabe entero. Lista completa en [`MEMORIA.md`](MEMORIA.md).

### Plan a futuro

Por orden de prioridad, sin fechas. El objetivo de todo es el mismo: **velocidad completa sin saltarse frames**.

1. **Conectar al chip gráfico las funciones de dibujo comunes de FB Alpha**, las que comparten muchos juegos de
   Taito, Irem, Toaplan, Atari, Psikyo y varios. Así la mejora llega a todos los que las usan y no juego a juego.
2. **Los que dibujan con código propio**, sistema a sistema.
3. **Lo pendiente de Sega y Data East:** Hang-On, Space Harrier, Enduro Racer, Y-Board, Rohga, Boogie Wings, Desert Assault…
4. **Chips de sonido y CPU** que siguen frenando placas concretas.
5. **Memoria:** guardar los gráficos comprimidos para que quepan juegos que hoy no arrancan.
6. **Más dispositivos:** MMCE, disco duro (HDD) y MX4SIO.
7. **Neo-Geo y CPS2:** más adelante, si la memoria de la consola lo permite.

Un sistema solo se dará por terminado cuando se haya medido en una consola real. El archivo `fba_log.txt` de tus
juegos ayuda a decidir por dónde seguir.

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

> ⚠️ **BETA (v0.46).** Speed varies a lot between systems: see [Performance](#performance) first.
> Reports with `fba_log.txt` are welcome.

### Systems

One ELF per system family (see the table above) so each game gets as much of the PS2's 32 MB as
possible. **Always launch `FBA.ELF`**: it lists every game on your USB drive and loads the right
ELF automatically. Neo-Geo and CPS2 are not included yet.

### Highlights

- **The PS2 graphics chip (GS) does the drawing.** In supported games the GS paints backgrounds and sprites
  instead of the CPU, which is left free to emulate the board. It can be switched on or off in Options.
  Today it is used by Konami, Sega, CPS1 and Data East boards: see [Performance](#performance).
- **Idle-loop skipping.** Arcade CPUs spend a lot of time spinning while they wait for an event. The emulator
  detects this and does not emulate the wait (68000, Z80, 6809, 6309, Konami, HuC6280 and the 8751
  microcontroller). In Golden Axe, skipping the 8751 waits cut the average from 27.7 to 25.0 ms per frame on
  the console, with identical sound and picture in our tests.
- **60 Hz on PAL consoles too**, even those that ignore the NTSC mode (can be disabled).
- **Triple buffering:** finished frames are not lost while waiting for the TV.
- **No frameskip by default.** If a game is borderline you can turn it on by hand so it does not slow down.
- **Normal or stretched picture:** the stretched one fills the screen up to the TV edges, which you set once.
- **CPU and sound cores reworked for the PS2:** C68K 68000, Konami CPU, ARM, YM2151 and YM2612/YM3438 tuned for
  the console's CPU.
- **Fixes per chip, not per game:** each improvement benefits every board using that chip.
- **More memory for games:** one ELF per family and a single unfragmented memory block.
- **One menu for everything:** launch `FBA.ELF` and it loads the right system.
- **Detailed log** (`fba_log.txt`) with the time spent in each part, to find out what slows a game down.

### Performance

**The goal is for everything to run smoothly without frameskip, and we are not there yet.** These figures come from
a real PAL PS2. A 60 Hz game needs less than 16.7 ms per frame:

| Game | Version | Average per frame | Result |
|---|---|---|---|
| The Simpsons (Konami) | v0.41 | 9.4 ms | full speed |
| Asterix (Konami) | v0.41 | 9.8 ms | full speed |
| Vendetta (Konami) | v0.41 | 13.5 ms | full speed, dropping to 93–96 % |
| Golden Axe (Sega) | v0.41 | 8.7 ms * | full speed |
| Karnov (Data East) | v0.43 | 4–9.6 ms * | full speed |
| Bad Dudes (Data East) | v0.44 | 12.8 ms * | full speed |
| Robocop 2 (Data East) | v0.44 | 11.9 ms * | full speed in game; 69 % on one intro screen |
| Cabal (classics) | v0.44 | 14.1 ms * | 96–100 % |
| Night Slashers (Data East) | v0.46 | 12.0 ms * | mostly 94–100 %, dropping to 68 % in the busiest fights |
| Shadow Dancer (Sega) | v0.46 | 8.8 ms * | full speed |
| Out Run (Sega) | v0.46 | 15.9 ms * | slow while driving (74–84 %) |
| The Ninja Kids (Taito) | v0.39 | 30.9 ms | slow (36–73 %) |

\* In PAL 50 Hz mode. At 50 Hz the TV shows 50 frames per second, so a 60 Hz game loses 10 of them even with time to
spare. Choose NTSC 60 Hz in Options to see them all.

**What does the drawing on each system.** Using the graphics chip helps a lot but does not guarantee full speed:

| System | Drawing |
|---|---|
| Konami | Graphics chip on boards with K052109, K051960, K053245 and K053247. The rest (Gradius 3, 88 Games…), CPU |
| CPS1 | Graphics chip |
| Sega | Graphics chip on System 16A, 16B and 18, Out Run, Turbo Out Run, Super Hang-On and X-Board (After Burner, Thunder Blade). CPU on Hang-On, Space Harrier, Enduro Racer, Y-Board, bootlegs and gun games |
| Data East | Graphics chip on about 99 of 287 games (Robocop, Bad Dudes, Karnov, Caveman Ninja, Robocop 2, Night Slashers…) |
| Taito, Irem, Toaplan, Cave, Psikyo, Atari, classics and misc | CPU: simple or older games may run fine, busy ones are slow |

Most games have not been tested one by one on a console.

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
L2+SQUARE smooth filter, L2+CIRCLE rotate, L2+X frameskip on/off, L2+R1 normal/stretched picture. L2+D-pad moves the
picture, or the top-left corner when stretched; L1+L2+D-pad moves the bottom-right corner. Two pads supported.

### Known limitations

- GS drawing can show layer-overlap or one-pixel errors on zoomed sprites (turn *GS drawing* off in Options).
- Some PAL consoles ignore the 60 Hz mode, so the program forces it. If the picture is misplaced, move it with
  L2+D-pad in game; if your TV does not accept it, set `forzar_60hz = 0` in `FBA/fba.cfg`.
- **Black bars at the sides on a 16:9 screen:** the PS2 sends a 4:3 signal and the screen itself adds the bars, so the
  emulator cannot draw there. Set your TV or monitor aspect to 16:9, Full or Wide.
- **Memory:** the PS2 has 32 MB and each ELF leaves 16–24 MB for the game. About 660 games need more
  (e.g. DoDonPachi, Gunbird, ESP Ra.De., Raiden DX, Gaiapolis, Bucky O'Hare, most of Taito F3) and won't start.
  CPS1 fits completely. Full list in [`MEMORIA.md`](MEMORIA.md).

### Roadmap

In order of priority, no dates. Everything serves the same goal: **full speed without frameskip**.

1. **Move FB Alpha's shared drawing functions to the graphics chip.** Many Taito, Irem, Toaplan, Atari, Psikyo and
   misc games use them, so every one of those games benefits instead of going game by game.
2. **Games that draw with their own code**, system by system.
3. **What is left of Sega and Data East:** Hang-On, Space Harrier, Enduro Racer, Y-Board, Rohga, Boogie Wings, Desert Assault…
4. **Sound chips and CPUs** that still slow specific boards down.
5. **Memory:** keep graphics packed so that games that don't start today can fit.
6. **More devices:** MMCE, hard drive (HDD) and MX4SIO.
7. **Neo-Geo and CPS2:** later on, if the console's memory allows it.

A system will only be called finished once it has been measured on a real console. The `fba_log.txt` from your games
helps decide what comes next.

### Building

Requires ps2dev (ps2sdk + gsKit) with `PS2DEV`/`PS2SDK` set and the tools on `PATH`, plus `perl`
and `python3`. Run `make` at the top level; the ELFs end up in `app/out/`.
`tools/harness/` is the PC test bench and `tools/eesim/` the PS2 CPU simulator used for profiling.

### License and credits

FB Alpha code is subject to the FB Alpha license, included **verbatim** in `LICENSE.txt` (non-commercial, no
donations, source must be public, no ROMs). The FBA-PS2 own code is additionally covered by
`LICENSE-FBA-PS2.md`: any modification or project using it must credit **FBA-PS2 by ViZoR RetroGames** with a
link to this repository. See `CREDITS.md`.
