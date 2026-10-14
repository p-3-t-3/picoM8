# picoM8

Jedna deska, mnoho emulovaných osmibitů:
Ondra SPO 186, PMD 85, SORD M5, MSX1 a další budou přibývat.
Procesory, paměti, cartridge, zvukové čipy, obrazové procesory, periferie,
obrazová pipeline a menu jsou sdílené "součástky";
každý stroj definuje jejich propojení. Firmware běží na RP2040 s VGA
nebo na Raspberry Pi s HDMI či RGB222 VGA
(viz [raspiM8](ports/raspi/README.md)).

Všechny stroje jsou v jedné binárce. Po zapnutí se zobrazí úvodní
animace picoM8, pak menu nabídne dostupné počítače (Ondra SPO 186,
PMD 85.1, SORD M5 a MSX1) a teprve vybraný stroj se spustí.
Jiný stroj se vybere položkou „Restart picoM8“ v menu emulátoru;
naposledy vybraný stroj zůstává předvolený.

<p>
  <img src="docs/img/picom8_logo.png" width="320" alt="Úvodní animace picoM8">
  <img src="docs/img/picom8_vyber_pocitace.png" width="320" alt="Výběr počítače">
</p>

## Funkce

- kontrakt procesoru `src/cpu/cpu.h`, Z80 i i8080 pod ním;
- obrazová pipeline snapshot → Core 1 (`src/core/video.*`);
- rozhraní stroje `src/core/machine.h` a seznam strojů `src/core/machines.c`;
- Ondra SPO 186: sběrnice, porty, klávesnicová matice, obraz;
- PMD 85.1: sběrnice, klávesnice, obraz, monitor a BASIC modul ze SD;
- SORD M5: sběrnice, klávesnice, joystick, Z80 CTC, vestavěný BASIC-F,
  cartridge ze SD a přepínač PAL 50 Hz / NTSC 60 Hz;
- MSX1 (PAL): sloty přes 8255, klávesnice, zvuk AY-3-8910, vestavěný
  [C-BIOS](http://cbios.sourceforge.net/) a cartridge ze SD včetně MegaROM
  mapperů (Konami, SCC, ASCII8/16). MSX BASIC C-BIOS neobsahuje a původní
  MSX BIOS se šířit nesmí, takže kdo má vlastní stroj, položí si jeho BIOS
  na kartu do `/msx1/roms/bios.rom` — viz `docs/roms.md`;
- 8255 PPI, Z80 CTC, TMS9918A a AY-3-8910 jako samostatné periferie;
- SVGA výstup a USB HID klávesnice,
  RGB222 i RGB332 zapojení podle desky;
- PWM zvuk (GP7, u desky s CSYNC GP9): vestavěný tón Ondry, cassette OUT,
  Melodik/SN76489 a dvoutónový PMD 85 beeper; AY-3-8910 pro MSX1 (tři
  kanály, šum, obálka) jde do stejného mixéru;
- vestavěná EPROM Tesla V5, takže stroj naběhne i bez SD karty;
- sdílené menu na VGA: úvodní animace, výběr stroje, runtime menu
  (Scroll Lock) s položkami stroje a společným resetem a restartem;
- Ondra: výběr EPROM profilu, BIN souboru a TAP kazety;
- PMD 85: výběr monitoru, ROM modulu a kazety ze SD v runtime menu; ROM
  MEGAmodul (stránky po 32 kB přes port 6Fh, obraz až 8 MiB), kazeta
  `.pmd`/`.ptp` přes USART 8251 a barevné atributy obrazu, vše podle
  webového emulátoru `pmd85`;
- sdílená SD vrstva (`src/platform/sd_files.*`) pro `/ondra/roms`,
  `/ondra/bins`, `/ondra/tapes`, `/pmd85/roms`, `/pmd85/modules` a
  `/pmd85/tapes`, `/sordm5/roms`, `/sordm5/carts`, `/msx1/roms` a `/msx1/carts`, včetně cache obrazů ve
  flash (EPROM Ondry, MegaROM MSX1);
- hostitelský běh `tools/host`, který projde celou cestou stroj → CPU →
  snapshot → framebuffer i překlad HID reportu do matice.

Co ještě chybí, je v [docs/roadmap.md](docs/roadmap.md).

## Struktura

```
src/core/       rozhraní stroje, seznam strojů, sdílená RAM, obrazová pipeline
src/cpu/        jeden adresář na procesor (z80, i8080) + inline adaptér
src/devices/    periferie sdílené mezi stroji (i8255, SN76489 a zvuk)
src/machines/   jeden adresář na stroj, včetně jeho položek menu
src/platform/   RP2040: smyčka a jádra, VGA, USB, SD, menu, zkratky
tools/host/     běh strojové vrstvy na počítači
```

## Tři rozhodnutí, na kterých to stojí

**Procesor se váže při překladu stroje.** V binárce je Z80 i i8080, ale
soubory stroje includují adaptér svého procesoru
(`cpu/z80/z80_adapter.h`, `cpu/i8080/i8080_adapter.h`), který dodá funkce
kontraktu `cpu.h` jako `static inline`. Z `cpu_step()` tak v horké smyčce
zbude přímé volání jádra. Běhová tabulka ukazatelů na funkce by stála
nepřímé volání na každou instrukci, a právě to dělá z Cortexu-M0+ úzké
hrdlo. Ukazatel na funkci je jen jednou za snímek (`run_frame`).

**Běží vždy jen jeden stroj.** Proto mají všechny stroje jednu 64 kB
`machine_ram`, jedno FIFO vzorků zvuku a jeden framebuffer. Paměť, kterou
potřebuje jen jeden stroj (seznamy souborů na SD, ROM modul PMD 85,
snapshot buffery obrazu), se alokuje až po výběru stroje. Jiný stroj
znamená restart Pica, takže halda se nefragmentuje.

**Emulace a kreslení jsou oddělené.** Na Picu Core 0 ohlašuje dokončený
snímek přes `video_publish()` a Core 1 jej kreslí přes `video_consume()`.
Ondra a PMD 85 používají snapshoty obrazového stavu. TMS9918 pro SORD M5
a MSX1 se kvůli RAM kreslí přímo z živé instance VDP; publikování snímku
slouží jen jako signál. Emulace na renderer nečeká a nevyzvednuté snímky
se zahazují. Rozdělení jader na Pi popisuje [raspiM8](ports/raspi/README.md).

Pozor při psaní `render()` pro nový stroj: framebuffer je jen jeden a VGA DMA
z něj čte průběžně, i zatímco se do něj kreslí. Každý pixel se proto smí za
snímek zapsat **jen jednou** — nejdřív smazat řádek (`memset`) a pak do něj
nakreslit obsah nejde. Rozsvícené body by na okamžik zhasly, a když DMA
takový řádek zrovna čte, obraz drobně „zajiskří“ jako rušená televize
při souběhu kreslení a scanoutu. Okraje mimo obraz stroje se kreslí zvlášť,
obsah se zapisuje rovnou.

## Překlad

Zapojení obrazu, zvuku i klávesnice je věc desky a vybírá se prostředím.

| prostředí | barva | sync | zvuk | klávesnice |
| --- | --- | --- | --- | --- |
| `picom8` | RGB222 na GP0–5 | kombinovaný GP6 (VGA 13) | PWM GP7 | PIO-USB GP14/15 |
| `picom8_usb_native` | totéž | totéž | totéž | microUSB Pica |
| `picom8_rgb332` | RGB332: B GP0–1, G GP2–4, R GP5–7 | CSYNC GP8 | PWM GP9 | matice na desce |
| `picom8_rgb332_usb` | totéž | totéž | totéž | PIO-USB GP14/15 |

RGB222 používá dvoubitové kanály. Deska RGB332 má osmibitový rezistorový
DAC se třemi bity pro červenou a zelenou, dvěma pro modrou a jedním
pinem pro sync. Palety strojů jsou na profilu nezávislé — píšou se
ve 24 bitech přes `VGA_RGB()` a kvantizaci řeší `src/platform/vga_color.h`. Když monitor kombinovaný sync nechytí, zkus v profilu `PICOM8_VGA_SYNC_INVERT=1` — na 800x600 je sync podle normy aktivní v jedničce, ale deska s CSYNC je odzkoušená na aktivní nule.

Deska s CSYNC odpovídá cíli `PICOMPUTER` + `USE_VGA` projektu
[MCUME](https://github.com/Jean-MarcHarvengt/MCUME), odkud je přebrané
rozložení maticové klávesnice: 36 kláves, sloupce GP20, GP21, GP22, GP26,
GP27, GP28, řádky GP14–GP19. Matice si bere GP14/GP15, takže s PIO-USB
nejde zapnout současně; `picom8_rgb332_usb` je pro desku s neosazenou
maticí. Profil `picom8_rgb332` používá matici a TinyUSB je v něm vypnutý.

Číslice ani F-klávesy na klávesnici nejsou, proto má tři vrstvy:

| vrstva | jak | co dává |
| --- | --- | --- |
| základní | — | písmena, `.`, Enter, Backspace, mezera, kurzory |
| FN | drží se ALT | číslice na horní řadě, symboly pod nimi |
| F | dlouhý stisk ALT přepne (svítí LED) | F1–F12, Esc, Tab, `;`, `=`, M = Scroll Lock/menu |

In the F layer, `M` opens the emulator menu (Scroll Lock), without SHIFT.
SHIFT acts as Ctrl for the emulated machine.

SD karta používá SPI1: SCK GP10, MOSI GP11, MISO GP12, CS GP13. ROM profily
Ondry patří do `/ondra/roms` jako dvojice `jmeno_a.rom`/`jmeno_b.rom`; BIN
soubory patří do `/ondra/bins`; TAP kazety patří do `/ondra/tapes`. Po výběru
Ondry firmware ukáže výběr EPROM a po deseti sekundách bez klávesy pokračuje
s výchozí volbou. PMD 85 si při startu vezme `/pmd85/roms/monit1.rom` a
`/pmd85/modules/basic1.rmm`, pokud na kartě jsou; jinak jede s vestavěným
monitorem. Jiný monitor (`*.rom`, přesně 4 kB, např. `monit2.rom` pro
PMD 85-2) nebo ROM modul (`*.rmm`, MEGAmodul `*.mrm`) se vybere v menu
emulátoru a platí po „Uložit změny“; výměna monitoru obnoví stav po
zapnutí, modul se vymění bez resetu. Modul se do RAM nenačítá, čte se ze
SD po 4 kB oknech, až si o něj monitor řekne. Kazeta (`/pmd85/tapes`,
surová `.pmd` nebo kontejner `.ptp`) se vloží hned; nahrává se v monitoru
příkazem `MGLD XX` a spouští `JUMP ADDR`. Reset pásku převine na začátek.

Emulator hotkeys are shared by every machine. Scroll Lock opens the menu
without a modifier. Reset is available in the menu, and Ondra has a menu
NMI action. Esc, Ctrl and
F1–F12 remain available to the machines (PMD 85 uses F1–F12 as K0–K11).

| Zkratka  | Akce                                         |
|----------|----------------------------------------------|
| Scroll Lock | menu emulátoru (v menu Esc = zpět)           |

Stroj zkratky nevidí; filtruje je `usb_keyboard_input_get_machine_report()`.
To trigger Ondra's NMI, open the menu and select `NMI`; emulation resumes
with one NMI request. The common Reset menu offers a single confirmed machine
reset, without requesting power-on RAM initialization. Firmware may change
memory during its reset/startup routine, depending on the machine.
All interactive menus use the same compact, scrolling viewport, including
runtime menus, file/firmware selectors and reset/restart confirmations.
Long menus show the visible item range and keep the selection on screen.
Pause/Break and Print Screen map to MSX STOP. Scroll Lock is
consumed until release, while Esc remains the menu's back/close key.
Reset restores the machine's CPU/peripheral state; boot and firmware
replacement retain their separate power-on memory initialization.

Bity 6-7 každého bajtu videoRAM PMD 85 jsou barevný atribut šestice
pixelů. Položka „Obraz“ v menu přepíná, jak se atribut zobrazí — stejně
jako barva monitoru u Ondry: Barva 85-1/2 (zelená, žlutá, tyrkysová,
bílá), Barva 85-3 (zelená, červená, modrá, fialová) a monofosforové
Mono zelená / Mono šedá, kde atributy 2 a 3 místo barvy blikají.

```sh
pio run -e picom8                      # firmware
cd tools/host && make
./picoM8host wait:100 shot:boot.pgm             # vestavěná EPROM jako ve firmware
./picoM8host /path/to/Ondra_ViLi_v27_a.rom \
             /path/to/Ondra_ViLi_v27_b.rom \
             hid:05,02,8 hid:04,02,8 wait:20 shot:typed.pgm
python3 pgm2png.py boot.pgm typed.pgm
make docs-img                          # obrázky menu do docs/img
```

`tools/host/menushot` překládá skutečný `src/platform/menu.c` nad náhradou
VGA a USB a uloží obrazovku menu jako PPM (`./menushot logo|machines
soubor.ppm`); `pgm2png.py` převádí šedé PGM i barevné PPM.

Takt se nastavuje na jediném místě v `platformio.ini`
(`custom_picom8_sys_clock_khz`), pro jednorázový test ho přebije proměnná prostředí
`PICOM8_SYS_CLOCK_KHZ`. Musí být násobek 12 MHz kvůli PIO-USB; skript
`scripts/sys_clock.py` to hlídá.

## Sdílené jádro Z80

Sdílené jádro Z80 používá prefix `PICOM8_` a nastavení umístění horkého
kódu v `src/core/picom8_sections.h`. Jádro pochází ze
[Z80.js](https://github.com/DrGoldfire/Z80.js) (MIT, Copyright (c) Molly
Howell); atribuce je v `THIRD-PARTY.md`.

## Licence

Vlastní kód picoM8 je pod **MIT** (`LICENSE`). Cizí kód a znění jeho licencí
shrnuje `THIRD-PARTY.md`; původ obrazů ROM ve firmwaru, svolení k nim a
výměnu systémové ROM za soubor ze SD karty `docs/roms.md`.

Vestavěné systémové ROM slouží jako záloha, když na SD není použitelný obraz.
Každý stroj umí systémovou ROM vzít ze SD: MSX1 `/msx1/roms/bios.rom`,
SORD M5 `/sordm5/roms/monitor.rom`, PMD 85 `/pmd85/roms/monit1.rom`, Ondra
`/ondra/roms/*_a.rom` + `*_b.rom`. Ondra, MSX1 a SORD M5 nabízejí výběr ROM při startu. ROM lze vybrat také
v runtime menu (Scroll Lock). MSX1 s C-BIOS vyžaduje cartridge ze SD;
SORD M5 má jako vestavěnou cartridge BASIC-F.
