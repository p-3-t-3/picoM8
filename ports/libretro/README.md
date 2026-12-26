# picoM8 jako libretro jádra

Ondra SPO 186 a SORD M5 pro RetroArch. Cílové zařízení je Odroid GO Super
s ROCKNIXem (RK3326, aarch64), jádra ale běží i na Linuxu na počítači.

Emulace se bere ze sdíleného `src/` v kořeni repozitáře. Tady je jen to, co
na desce řeší menu, SD karta a USB klávesnice. Každý stroj je samostatné
jádro se společnou kostrou:

| Soubor | Co dělá |
| --- | --- |
| `libretro_core.c` | smyčka `retro_run`, obraz, zvuk, menu na Select |
| `retro_buttons.c` | tlačítka → klávesy, volby jádra, `<hra>.keys` |
| `retro_menu.c` | menu jádra (soubory, akce, stránka tlačítek) |
| `retro_es.c` | zápis systému do EmulationStation |
| `retro_audio.c` | SN76489 a vestavěný zvuk strojů |
| `retro_keyboard.c` | HID report z gamepadu a USB klávesnice |
| `retro_ondra.c` | Ondra: EPROM, BIN, uložené pozice |
| `retro_sordm5.c` | SORD M5: cartridge, monitor, PAL/NTSC, okraj, uložené pozice |
| `roms/` | EPROM ViLi v27, vestavěná jen v jádru Ondry (ne ve firmwaru desky) |

## Ovládání

- **D-pad:** joystick a/nebo kurzory (volba „D-pad“ nebo `.keys`).
- **A, B, X, Y, L1, R1, L2, R2, Start:** klávesa stroje podle voleb jádra
  nebo souboru `<hra>.keys`. Výchozí u Ondry: A = fire, B = mezera,
  Start = Enter. U SORDu: A = tlačítko 1, B = tlačítko 2, X = mezera,
  Start = Enter.
- **Select:** menu jádra. Otevírá se až puštěním samotného Selectu;
  Select + cokoli patří hotkeyům RetroArche. V menu jsou soubory
  (A = nahrát), „Tlačítka pro tuto hru“ a „Přidat … do EmulationStation“.
  Výsledky akcí se ukazují v patičce.
- **USB klávesnice:** stejné rozložení jako na desce picoM8. V RetroArchu
  zapni „Game Focus“ (Scroll Lock).

### Tlačítka pro konkrétní hru

Select → „Tlačítka pro tuto hru“ → A. Nahoru/dolů vybírá tlačítko,
vlevo/vpravo klávesu, A uloží, B odejde bez uložení. Vedle hry vznikne
`<hra>.keys`:

```
# picoM8 Ondra - tlačítka pro hru
dpad=joystick
x=5
```

Klíče jsou `dpad`, `a`, `b`, `x`, `y`, `l1`, `r1`, `l2`, `r2`, `start`; co
chybí, bere se z voleb jádra. „Vše výchozí“ = ANO soubor smaže. Klávesa
s modifikátorem (Ondra: číslice = NUMBERS + písmeno) se píše jako prsty:
nejdřív modifikátor, po třech snímcích písmeno.

### Systém v EmulationStation

Select → „Přidat … do EmulationStation“ → A, pak restart zařízení. Systém
se ukáže, jen když jeho adresář her není prázdný. Jádro zapíše svůj blok do
`es_systems.cfg` (původní obsah zálohuje jako `es_systems.cfg.picom8-orig`)
a nechá protokol `<roms>/picom8-es.log`. Po každé nové verzi jádra zápis
zopakuj, systém spouští tu verzi, která ho zapsala.

## Stroje

### Ondra SPO 186

- **Hry:** `/storage/roms/ondra/*.bin`. BIN má bloky 0x01 (adresa, délka,
  data) a volitelně start 0x02. Před spustitelným BIN proběhne
  teplý reset a 1 s náběhu EPROM, jako RESET před nahráním z kazety; RAM,
  kterou monitor nepoužívá, zůstává. Datový BIN jde do běžícího stroje.
- **EPROM:** vestavěná je ViLi v27. Další patří do `<system>/ondra/roms`
  (ROCKNIX: `/storage/roms/bios/ondra/roms`) jako `jméno_a.rom` a
  `jméno_b.rom`, 2/4/8 kB; chybějící patici doplní ViLi. Změna volby
  „EPROM“ stroj restartuje. Některé hry počítají s konkrétní verzí:
  Indiana Jones a chrám zkázy (`IJChZ`) běží s ViLi v25, s v27 jen píská.
  Volbu jde v RetroArchu uložit pro jednu hru (Game Options).
- **Klávesy:** číslice = NUMBERS + horní řada (1 = Q … 5 = T … 0 = P).
- Kazety `.tap` jádro zatím neumí.

### SORD M5

- **Hry:** `/storage/roms/sordm5/*.bin`, `*.rom` (cartridge, až 56 kB od
  2000h). Zasunutí = stav po zapnutí. Bez hry (Start Core) běží BASIC-F.
- **Monitor:** vestavěný; `<system>/sordm5/roms/monitor.rom` (přesně 8 kB)
  má přednost.
- **Obraz:** TMS9918A v plných barvách, ne RGB222 jako na desce. Volby:
  PAL 50 Hz / NTSC 60 Hz, bez okraje 256×192 / s okrajem 320×240.
- **Joystick:** port 37h nese jen směry: bity 0–3 joystick 1, 4–7
  joystick 2, v pořadí vpravo, nahoru, vlevo, dolů (stejně webulátor
  i MAME). Tlačítka jsou klávesy: 1 = „1“ (ověřeno hrou), 2 = „2“
  (předpoklad). D-pad je výchozí jen joystick, protože kurzory M5 jsou
  CTRL + znak a hry by CTRL braly jako akci.
- **Klávesnice:** numerická 8/2/4/6 = joystick (nepíše číslice),
  5 = tlačítko 1, 0 = tlačítko 2, kurzory = CTRL + znak, Tab = FUNC.

## Překlad

```sh
cd ports/libretro
make MACHINE=ondra            # Linux na počítači, pro ladění
make MACHINE=sordm5

# Odroid GO Super, z Debianu/Ubuntu
sudo apt install gcc-aarch64-linux-gnu
make MACHINE=sordm5 clean
make MACHINE=sordm5 CROSS=aarch64-linux-gnu- dist
```

Na Macu (Apple Silicon i Intel) s křížovým překladačem z Homebrew:

```sh
brew tap messense/macos-cross-toolchains
brew trust --formula messense/macos-cross-toolchains/aarch64-unknown-linux-gnu
brew install aarch64-unknown-linux-gnu
make MACHINE=ondra clean
make MACHINE=ondra CROSS=aarch64-unknown-linux-gnu- dist
make MACHINE=sordm5 clean
make MACHINE=sordm5 CROSS=aarch64-unknown-linux-gnu- dist
```

Prostý `make` na Macu udělá jádro pro macOS (ladění s `test/harness.c`).

`dist` uloží do `dist/` soubory `.so` a `.info` s verzí ve jméně. Mezi
překladem pro počítač a pro zařízení je potřeba `clean`, protože sdílejí
adresář `obj/`.

## Instalace na GO Super (ROCKNIX)

RetroArch si drží dříve načtenou verzi jádra stejného jména, proto má každá
verze své číslo ve jméně souboru.

1. Zkopíruj `.so` a `.info` do `/storage/cores/` (staré verze jde smazat).
2. Hry dej do `/storage/roms/<stroj>/`.
3. Tools → Start RetroArch 64 → Load Core → jádro → Start Core, nebo Load
   Content s hrou.
4. Select → „Přidat … do EmulationStation“ → A a restart zařízení. Od té
   doby se hry spouštějí z kolotoče.

## Testy bez RetroArchu

`make test` ověří reset Z80 a joystick SORDu. `test/harness.c` je minimální
frontend pro celé jádro:

```sh
gcc -O1 -I. -o harness test/harness.c -ldl
CORE=./picom8_ondra_libretro.so ./harness nogame
./harness state hra.bin           # determinismus uložené pozice
./harness menu hra.bin            # snímky menu do *.ppm
./harness combo hra.bin           # Select+X nesmí otevřít menu
./harness fresh dir/b.bin         # RAM/obraz po čerstvém spuštění
./harness reload dir/a.bin        # a, pak z menu b: obraz musí sedět s fresh
./harness keysmenu dir/HRA.BIN    # X v menu, uložení HRA.keys
./harness keyscancel dir/HRA.BIN  # B na stránce tlačítek nic neuloží
./harness keysreset dir/HRA.BIN   # „Vše výchozí“ soubor smaže
./harness esmenu dir/HRA.BIN      # zápis do EmulationStation
./harness typestr "" 'print 1^'   # psaní z klávesnice (^ = Enter)
```

`SVIDEO=ntsc` a `SBORDER=on` nastaví volby SORDu.
