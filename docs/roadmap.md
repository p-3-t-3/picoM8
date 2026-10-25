# Omezení a další práce

Základní funkce všech čtyř strojů jsou ověřené na Picu: start, klávesnice,
runtime menu, výběr souborů ze SD, obraz, zvuk a reset. Následující seznam
popisuje otevřená omezení a další vývoj.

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

- Raspberry Pi joystick: validate the passive Atari/C64 connector on hardware
  with SORD M5 and MSX1. Second fire, powered autofire and joystick-to-key
  mappings for Ondra/PMD 85 remain future work.
- MSX1: vestavěný C-BIOS neobsahuje BASIC a vyžaduje cartridge ze SD.
  Pro běh bez SD by byla potřeba vhodně licencovaná vestavěná cartridge.
- PMD 85: doplnit ukládání na pásku (`MGSV`).
- PMD 85: porovnat odstíny barev se skutečným počítačem.
- Rozšířit ověřování kompatibility delších TAP kazet, SORD cartridge
  a MSX MegaROM her včetně zápisu do cache za běhu.

## Obraz a paměť

TMS9918 zabere 16 kB VRAM. Na Picu se kreslí přímo z živé instance VDP
(`tms9918_video.c`); publikování snímku neobsahuje kopii VRAM. Při souběhu
zápisu do VRAM a kreslení může vzniknout trhání obrazu.

## Procesory a hostitelské nástroje

- Doplnit automatické ověření i8080 testy 8080PRE a 8080EXM.
- Doplnit obecné hostitelské nástroje pro diferenciální trasování jader,
  cílené testy instrukcí a měření výkonu.
- Vyhodnotit optimalizace reprezentace příznaků a registrů, vazby sběrnice
  a šířky čítačů taktů na základě měření na Picu.

Hostitelské měření času na instrukci nepostihuje náklady XIP flash ani
nepřímých skoků na Cortex-M0+, proto je pro optimalizaci rozhodující výkon
na cílovém hardwaru. Rychlost a zátěž emulace ukazuje patička runtime menu.
