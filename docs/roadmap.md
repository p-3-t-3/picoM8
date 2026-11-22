# Omezení a další práce

Základní funkce všech čtyř původních strojů jsou ověřené na Picu: start,
klávesnice, runtime menu, výběr souborů ze SD, obraz, zvuk a reset.
Následující seznam popisuje otevřená omezení a další vývoj.

## Sharp MZ-800 hardware verification and phase 2

- Phase 1 (see [Sharp MZ-800](mz800.md)) passes the host test with the real
  ROMs and matches the webulator on its tapes. Verified on Pico: tape
  loading in all three modes (okamžité, zrychlený běh, vypnuto). Still to
  validate: speed at 3.547 MHz, keyboard, SN76489 and 8253 sound pitch, SW1
  switching, and the RGB222/RGB332 palettes.
- Phase 2: 640×200 has a real 640-pixel scanout on Pico (pixel pairs of
  2 + 1 XGA pixels, lines rendered by the scanout interrupt); verified on
  the RGB222 board with 80-column BASIC, RGB332 still to try. The 32 kB VRAM expansion stays out: the
  webulator does not have it and it would not fit the Pico's heap.
- Follow-up: joystick, ESNAP snapshots, tape recording.

## SAPI-1 hardware verification and follow-up

- Initial SAPI-1 support includes editable slots, ZPS-1/ZPS-2 presets,
  MicroBASIC, ANK-1/Consul, DSM-1 S1T playback and saved SD configurations.
  See [setup, supported boards and controls](sapi1.md).
- Validate startup, typing, nested menus, apply/reset, saved setup after
  power cycling, cassette playback and beeper on Pico and Pi HDMI/RGB222.
  Host firmware flows pass; physical hardware verification remains pending.
- Follow-up: cassette recording, WAV input, DSM-1 virtual terminal, ESNAP
  exchange and Consul key repeat. PMI-80 and Hvězda remain deferred.

## Pi HDMI: věrnost barev VDP

Barvy TMS9918 na Pi HDMI nejsou hardwarově ověřené a neodpovídají správně
očekávané paletě; světle žlutá se na displeji jeví narůžověle. Softwarové
testy palety a mapování procházejí. Ladění HDMI barev je odložené.

- Prověřit společnou cestu VDP → HDMI pro SORD M5 i MSX1.
- Použít `docs/TMS9918.pdf`, tabulku 2-3 (strana PDF 26), jako technickou
  referenci a ověřit všech 16 barev na skutečném HDMI displeji.
- Zachovat Pico RGB222 jako hlavní hardwarovou referenci. RGB332 není
  referenční výstup; funkční paletu RGB222 při ladění HDMI neměnit.

## Stroje a média

- Joystick work is on hold until the DE9 connector arrives. Keep the existing
  Raspberry Pi passive Atari/C64 support; validate it with SORD M5 and MSX1
  when hardware is available. Second fire, powered autofire and joystick-to-key
  mappings for Ondra/PMD 85 remain future work.
- MSX1: vestavěný C-BIOS neobsahuje BASIC a vyžaduje cartridge ze SD.
  Pro běh bez SD by byla potřeba vhodně licencovaná vestavěná cartridge.
- PMD 85: doplnit ukládání na pásku (`MGSV`).
- PMD 85: porovnat odstíny barev se skutečným počítačem.
- Rozšířit ověřování kompatibility delších TAP kazet, SORD cartridge
  a MSX MegaROM her včetně zápisu do cache za běhu.

## Ondra snapshots: future tape-state support

- Compatibility target: ESNAP 1.0 (`EMUSNAP\0`, `.esnap`), Ondra schema 1,
  machine `ondra-spo186`, variant `default`. Snapshots live in `/ondra/esnaps/`.
  This replaces the previous OSN format; OSN import/export is not retained.
- The current components store CPU, RAM, embedded ROM, memory mapping,
  video/sound latches, 64-bit timing and fixed-point SN76489 state. Neither
  ESNAP's Ondra schema 1 nor the previous OSN layout captures mounted tape
  identity, playback position, transport state or tape decoder timing.
  `MACH.cassetteOut` is only an output level.
- A future optional tape component should capture tape identity (path plus
  content checksum), block/byte/bit position, playback and motor state, and
  decoder timing needed to resume without duplicating or losing a pulse/byte.
- Define component instance/schema versions and embedded/external media rules.
  Preserve existing ESNAP schema 1 loading and test webulator/Pico/Pi interchange.
  Mark any component required if faithful continuation depends on supporting it.
