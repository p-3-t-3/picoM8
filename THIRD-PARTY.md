# Cizí kód a jeho licence

Emulované stroje, obvody i celá VGA/USB/zvuková základna picoM8 jsou vlastní
práce pod licencí MIT (viz `LICENSE`). Odjinud pochází jen to, co je níž.
Každá položka je permisivní licence, která vyžaduje, aby se s programem
šířilo i její znění — proto tenhle soubor.

| Co | Kde v repozitáři | Licence |
|---|---|---|
| Z80.js (Molly Howell) | `src/cpu/z80/` | MIT |
| Pico-PIO-USB (sekigon-gonnoc) | `patches/pio_usb/`, `lib_deps` | MIT |
| TinyUSB (Ha Thach) | `src/platform/tinyusb_*`, framework | MIT |
| C-BIOS | `src/machines/msx1/rom_cbios_msx1.c` | BSD 2-clause |
| libretro API (The RetroArch team) | `ports/libretro/libretro.h` (znění licence v hlavičce) | MIT |
| Raspberry Pi Pico SDK | jen při překladu (framework) | BSD 3-clause |
| arduino-pico (Earle F. Philhower III) | jen při překladu (framework) | LGPL-2.1 |

Font 5x7 v `src/platform/fb_draw.c` je běžná veřejná tabulka tvarů znaků,
ne cizí kód.

arduino-pico je LGPL-2.1, ale picoM8 se šíří jako zdroj, takže si každý může
jádro vyměnit a přeložit znovu — tím je požadavek LGPL na relinkování
splněný. Kdyby se někdy rozdávaly hotové `.uf2` bez zdrojů, musel by se
přiložit způsob, jak je znovu složit s jiným jádrem.

Obrazy ROM zabudované ve firmwaru nejsou cizí kód v tomhle smyslu; jejich
původ a svolení řeší `docs/roms.md`.

The SAPI-1 port follows the same author's SAPI-1 webulator 1.0 RC1:
ARB-1/JPR-1, MH 3214, AND-1, ANK-1/Consul, REM-1, RAM-1 and DSM-1 behavior.
The AND-1 5×7 font approximation is imported from its display renderer.
Historical MicroBASIC/MIKOS firmware images have separate provenance and
checksums in [docs/roms.md](docs/roms.md); the asset importer preserves their
bytes. The SAPI port shares picoM8's existing 8080 implementation.

## Z80.js — MIT

`src/cpu/z80/` je port jádra [Z80.js](https://github.com/DrGoldfire/Z80.js):
`z80_core.c` je ruční přepis, `z80_tables.c` a `z80_cycles.c` vznikly
transpilací.

Atribuce a celé znění licence jádra jsou uvedené zde a šíří se s projektem.

```
The MIT License (MIT)

Copyright (c) Molly Howell

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Pico-PIO-USB — MIT

`patches/pio_usb/pio_usb.c` a `pio_usb_host.c` jsou upravené kopie souborů
z [Pico-PIO-USB](https://github.com/sekigon-gonnoc/Pico-PIO-USB); zbytek
knihovny se stahuje přes `lib_deps`.

```
The MIT License (MIT)

Copyright (c) 2021 sekigon-gonnoc

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## TinyUSB — MIT

`src/platform/tinyusb_*_source.c` jsou obálky, které vtahují zdroje TinyUSB
z frameworku; `src/platform/tinyusb_patches/usbh_patched.inc` je upravená
kopie `usbh.c` a svoji hlavičku s licencí si nese sama.

```
The MIT License (MIT)

Copyright (c) 2019 Ha Thach (tinyusb.org)

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## C-BIOS — BSD 2-clause

`src/machines/msx1/rom_cbios_msx1.c` je `roms/cbios_main_msx1_eu.rom`
z [C-BIOS](http://cbios.sourceforge.net/) 0.29a (PAL varianta), převedený
do C pole. C-BIOS je otevřená náhrada MSX BIOSu napsaná od nuly a přesně
proto se smí šířit s emulátory.

```
Copyright (c) 2002-2005 BouKiCHi.  All rights reserved.
Copyright (c) 2003 Reikan.  All rights reserved.
Copyright (c) 2004-2006,2008-2010 Maarten ter Huurne.  All rights reserved.
Copyright (c) 2004-2006,2008-2011 Albert Beevendorp.  All rights reserved.
Copyright (c) 2004-2005 Patrick van Arkel.  All rights reserved.
Copyright (c) 2004,2010-2011 Manuel Bilderbeek.  All rights reserved.
Copyright (c) 2004-2006 Joost Yervante Damad.  All rights reserved.
Copyright (c) 2004-2006 Jussi Pitkänen.  All rights reserved.
Copyright (c) 2004-2007 Eric Boon.  All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions
are met:
1. Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
