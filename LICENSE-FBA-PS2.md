# Licencia de las partes propias de FBA-PS2 / FBA-PS2 own-code license

Copyright (c) 2026 ViZoR RetroGames — https://www.youtube.com/@ViZoRRetrogames

Repositorio original / original repository: https://github.com/ViZoRRetrogames/FBAPS2

## Español

FBA-PS2 tiene dos tipos de código:

1. **El código de FB Alpha** (casi todo `core/src`). Está sujeto **solo** a la licencia de FB Alpha
   ([`LICENSE.txt`](LICENSE.txt)).
2. **El código propio de FBA-PS2**: `app/` (menú, vídeo, dibujo por el GS, sonido, mandos, carga de ELF),
   `core/ps2/` (salvo `core/ps2/c68k`, que es de Stéphane Dallongeville), `core/Makefile`,
   `core/ps2/mkallgames.py`, `tools/`, el logo (`app/logo_data.h`) y los cambios para PS2 hechos dentro de
   `core/src`.

El código propio puede usarse, modificarse y redistribuirse con estas condiciones, **además** de las de la
licencia de FB Alpha:

- **Reconocimiento obligatorio.** Cualquier versión modificada, o cualquier proyecto que use todo o parte de este
  código, debe decir de forma clara que está basado en **FBA-PS2 de ViZoR RetroGames** e incluir un enlace al
  repositorio original:
  - en su README o documentación principal, y
  - en la pantalla de inicio o de información del programa.
- **Mantener este aviso.** Hay que conservar este archivo sin cambios.
- **Logo y nombre.** No se puede usar el logo de ViZoR ni presentar una versión modificada como oficial de
  ViZoR RetroGames sin permiso.

Como el proyecto usa el código de FB Alpha, **también se aplica siempre su licencia**:

- no se puede vender ni sacar beneficio económico;
- no se pueden pedir donaciones para el trabajo en un proyecto que use ese código;
- los cambios al código tienen que publicarse;
- no se pueden distribuir ROMs.

## English

The FB Alpha code (most of `core/src`) is subject **only** to the FB Alpha license (`LICENSE.txt`). The FBA-PS2
own code (`app/`, `core/ps2/` except `core/ps2/c68k`, `core/Makefile`, `tools/`, the logo and the PS2 changes
inside `core/src`) may be used, modified and redistributed provided that, **in addition** to the FB Alpha
license:

- **Attribution is mandatory.** Any modified version or project using all or part of this code must clearly
  state that it is based on **FBA-PS2 by ViZoR RetroGames**, with a link to the original repository, both in
  its README/main documentation and on the program's start or about screen.
- **Keep this notice** unchanged.
- **Logo and name.** The ViZoR logo may not be used, nor a modified version presented as an official
  ViZoR RetroGames release, without permission.

The FB Alpha license always applies too: no selling or profit, no donations for work on any project using that
code, source changes must be public, no ROM distribution.
