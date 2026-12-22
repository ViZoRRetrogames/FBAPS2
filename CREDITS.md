# Créditos / Credits

**[Español](#español) · [English](#english)**

## Español

- **FBA-PS2** — Proyecto/idea empezada por [ViZoR RetroGames](https://www.youtube.com/@ViZoRRetrogames) y terminada con ayuda de Claude (Anthropic).
  Es un regalo de ViZoR RetroGames a la comunidad de PS2.
- **FB Alpha** — FB Alpha Team (https://www.fbalpha.com), basado en Final Burn de Dave.
  Núcleo tomado de **libretro/fbalpha** (0.2.97.44).
- **MAME** — MAMEdev y colaboradores: gran parte de los drivers, CPUs y chips de sonido de FB Alpha
  vienen de MAME (lista completa en `LICENSE.txt`).
- **C68K** — núcleo 68000 de Stéphane Dallongeville (modificado por NJ), tomado de **FBA4PSPmod**;
  tiene sus propias condiciones de licencia.
- **ps2dev** — ps2sdk, gsKit, audsrv, libpad, BDM/USB y la toolchain (https://github.com/ps2dev).
- **font8x8** — Daniel Hepper (dominio público).
- **Logo** — ViZoR RetroGames ("HACKS & RETRO").

Cambios propios de esta versión de PS2 (todos publicados en este repositorio): núcleo 68000 C68K
integrado en el interfaz Sek con Musashi de reserva, salto genérico de esperas para 68000 y Z80, accesos
rápidos a memoria, reserva de memoria en un único bloque, dibujo por el GS para los chips de Konami
(K052109/K051960/K053245/K053247/K056832) y para Sega System 16/18, CPU Konami y YM2151 reescritos para la PS2, 60 Hz forzados en
consolas PAL, triple imagen, sonido por bloques, remuestreo a 48 kHz, menú nuevo y un ELF por familia de
sistemas.

## English

- **FBA-PS2** — Project/idea started by [ViZoR RetroGames](https://www.youtube.com/@ViZoRRetrogames) and finished with the help of Claude (Anthropic).
  It is a gift from ViZoR RetroGames to the PS2 community.
- **FB Alpha** — FB Alpha Team (https://www.fbalpha.com), based on Final Burn by Dave.
  Core taken from **libretro/fbalpha** (0.2.97.44).
- **MAME** — MAMEdev and contributors: many of FB Alpha's drivers, CPUs and sound chips come from MAME
  (full list in `LICENSE.txt`).
- **C68K** — 68000 core by Stéphane Dallongeville (modified by NJ), taken from **FBA4PSPmod**;
  it has its own license terms.
- **ps2dev** — ps2sdk, gsKit, audsrv, libpad, BDM/USB and the toolchain (https://github.com/ps2dev).
- **font8x8** — Daniel Hepper (public domain).
- **Logo** — ViZoR RetroGames ("HACKS & RETRO").

PS2-specific changes in this version (all published in this repository): C68K 68000 core integrated into
the Sek interface with Musashi as fallback, generic idle-loop skipping for 68000 and Z80, fast memory
access paths, a single pre-reserved memory block for games, GS (graphics chip) rendering for the Konami
chips (K052109/K051960/K053245/K053247/K056832) and Sega System 16/18, Konami CPU and YM2151 rewritten for the PS2, forced 60 Hz on
PAL consoles, triple buffering, batched sound, 48 kHz resampling, a new menu and one ELF per system
family.
