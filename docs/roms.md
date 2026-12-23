# Obrazy ROM ve firmwaru

picoM8 nese pár obrazů ROM přímo v binárce, aby stroj naběhl i bez SD karty.
Nejsou to autorská díla picoM8 a licence MIT se na ně nevztahuje — tenhle
soubor je záznam, odkud jsou a na základě čeho se šíří.

| Stroj | Soubor | Obsah | Na základě čeho |
|---|---|---|---|
| MSX1 | `src/machines/msx1/rom_cbios_msx1.c` | C-BIOS 0.29a, PAL | BSD 2-clause, viz `THIRD-PARTY.md` |
| Ondra SPO-186 | `src/machines/ondra/rom_tesla_v5_{a,b}.c` | monitor Tesla V5 | níž |
| Ondra SPO-186 (jen libretro) | `ports/libretro/roms/rom_vili_v27_{a,b}.c` | ViLi v27 | shodná s `roms/` webulátoru Ondry |
| PMD 85-1 | `src/machines/pmd85/rom_monit1.c` | monitor `monit1.rom` | svolení, níž |
| Maťo | `src/machines/pmd85/rom_mato.c` | monitor, BASIC-G V2.1 and DEMO (16 kB) | provenance below |
| SORD M5 | `src/machines/sordm5/rom_sord_monitor.c` | monitor M5 | níž |
| SORD M5 | `src/machines/sordm5/rom_sord_basic.c` | cartridge BASIC-F | níž |
| Sharp MZ-800 | `src/machines/mz800/rom_mz800_{monitor,ipl,cg}.c` | ROM 9Z-504M: MZ-700 monitor, IPL, CGROM | provenance below |
| SAPI-1 | `src/machines/sapi1/sapi1_roms.c` | MicroBASIC 2.4 (REM-1/2K and JPR-1/1K), Monitor V4.0F + MIKOS V4.0H | provenance below |

## MSX1 — C-BIOS

Původní MSX BIOS ve firmwaru **není a nesmí být**. Práva k němu drží MSX
Licensing Corp. a aktivně je vymáhají; picoM8 proto obsahuje pouze
C-BIOS, otevřenou náhradu napsanou od nuly. Cartridge ze
SD karty na C-BIOSu běží.

C-BIOS neobsahuje MSX BASIC. Kdo má vlastní MSX, vyčte si z něj BIOS a uloží
ho na kartu do `/msx1/roms/` — viz tabulka systémových ROM níž. Takový obraz
se s projektem nešíří.

## Ondra SPO-186 — monitor Tesla V5

Autoři Ondry, bratři Smutní, už nežijí. Z jejich práce i z toho, jak se o
Ondru starala komunita kolem nich, je zřejmý zájem držet počítač živý —
například Tomášova výuková aktivita „Edova cesta". Obraz monitoru se v
československé retro komunitě dlouhodobě volně šíří a picoM8 ho nese ve
stejném duchu. Pokud by kdokoliv s právy k obrazu chtěl, aby ve firmwaru
nebyl, stačí napsat a vypadne — stroj umí monitor načíst i ze SD karty
(`/ondra/roms/*_a.rom` + `*_b.rom`).

## PMD 85-1 — monitor monit1

Roman Kišš dal v týdnu od 22. září 2026 ústní svolení stavět emulátory PMD a
PMI, tedy i šířit picoM8 s obrazem monitoru PMD 85-1. Monitor lze stejně jako
u Ondry nahradit souborem ze SD karty (`/pmd85/roms/monit1.rom`), takže
firmware na vestavěném obrazu nestojí.

## SORD M5 — monitor a BASIC-F

Sord Computer Corporation zanikla a k obrazům se nikdo nehlásí; v retro
komunitě se volně šíří. Stejné jako u Ondry: kdyby se držitel práv ozval,
obrazy z firmwaru vypadnou.

## Sharp MZ-800 — ROM 9Z-504M

The three images (MZ-700 monitor 4 kB, IPL 8 kB, CGROM 4 kB) are the
`roms/` files of the MZ-800 webulator, which embeds them the same way.
Unlike Sord, Sharp Corporation still exists; no permission is recorded
here yet. The MZ-800 has no SD replacement for its ROM yet, so removing
the built-in images would leave it without firmware.

## Maťo — monitor and BASIC-G

The 16 kB image is `roms/Mato-BASIC-G.rom` of the Maťo webulator, which
ships it the same way (its `THIRD_PARTY.md`: Štátny majetok Závadka and the
authors of Maťo's software). No permission is recorded here yet; as with
Ondra, it goes if a rights holder asks. Maťo takes its ROM from the SD card
too (`/mato/roms`), so the firmware does not depend on the built-in image.

## Systémová ROM ze SD karty

Každý stroj bere systémovou ROM stejně: vestavěný obraz je jen záloha, aby
počítač naběhl bez karty, a kdykoliv ho přebije soubor ze SD. V runtime menu
(Scroll Lock) na to má každý stroj svou položku.

| Stroj | Položka v menu | Adresář na SD | Výchozí soubor | Velikost |
|---|---|---|---|---|
| MSX1 | „BIOS" | `/msx1/roms` | `bios.rom` | přesně 32 kB |
| SORD M5 | „Monitor ROM" | `/sordm5/roms` | `monitor.rom` | přesně 8 kB |
| PMD 85-1 | „Monitor" | `/pmd85/roms` | `monit1.rom` | přesně 4 kB |
| PMD 85-2 | Monitor | `/pmd85/roms` | `monit2.rom` | exactly 4 KB |
| PMD 85-2A | Monitor | `/pmd85/roms` | `monit2A.rom` | exactly 4 KB |
| PMD 85-3 | Monitor | `/pmd85/roms` | `monit3.rom` | exactly 8 KB |
| Maťo | ROM | `/mato/roms` | `mato.rom` | exactly 16 KB |
| Ondra SPO-186 | „EPROM" | `/ondra/roms` | první profil | dvojice 2–8 kB |

MSX1 and SORD M5 select their system ROM before selecting a cartridge at
boot, on both Pico and Pi. If usable SD images exist, the selector prefers
the default filename above, otherwise the first usable image. The built-in
ROM remains selectable; with no usable SD images it is used automatically.
Invalid sizes or overlong paths are marked with `!`. A failed boot-time load
reports the error and restores the built-in fallback.

C-BIOS has no BASIC, so MSX1 requires an SD cartridge when using it. A valid
cartridge is selected by default; Esc returns to machine selection before
emulation starts. Missing or failed cartridge loads never start empty
C-BIOS. With an owner-supplied BIOS, "no cartridge — boot BIOS" is allowed;
the selected BIOS determines whether BASIC is available. Firmware and
cartridge choices use the common browser and retain selected paths, not
indices. A fully usable MSX fallback without SD media would need a separate,
appropriately licensed built-in starter cartridge (not included).

SORD M5 offers SD cartridges and built-in BASIC-F. BASIC-F remains the safe
default, is used automatically with no usable SD cartridges, and is restored
after a failed boot-time cartridge load.

Kam se obraz nahraje, je u každého stroje jinak, protože tomu odpovídá i
hardware:

- MSX1 čte BIOS ve slotu 0 přes XIP z **systémové přihrádky flash**
  (`cart_flash`, 32 kB) — 32 kB v RAM není a cartridge má svou přihrádku,
  takže si navzájem nepřekáží;
- SORD M5 má monitor i cartridge taky ve **flash** (systémová a cartridge
  přihrádka) a čte je přes XIP. `machine_ram` je u něj proto celých 64 kB
  RAM i pod ROM — bez toho by nešel udělat přepínač RAM/ROM, který stroj
  s rozšířením umí;
- PMD 85 SD monitors own a **4/8 KB heap image**; the built-in 85-1 monitor
  remains in flash. The four models share `/pmd85/roms` and `/pmd85/modules`,
  with `basic1.rmm`, `basic2.rmm`, `basic2A.rmm` and `basic3.rmm` as their
  matching default modules. Only 85-1 has a built-in fallback;
- Ondra má dvojici EPROM ve **přihrádce cartridge**.

Výměna systémové ROM obnoví stav po zapnutí, stejně jako výměna ROM
ve vypnutém počítači.

## SAPI-1 — MicroBASIC and MIKOS

`src/machines/sapi1/sapi1_roms.c` contains three unchanged 4096-byte images
from the SAPI-1 webulator's `eprom/` directory:

| Image | SHA-256 |
| --- | --- |
| MicroBASIC 2.4, REM-1/2K | `5b8e99a9e1f54e2543672716fbca44002c3afd2205fc92a0503418714ddeef6f` |
| MicroBASIC 2.4, JPR-1/1K | `21f5164fa60963b60c082be8beb7b6e98fc0a41906de341ee4c5d6186beba3d5` |
| Monitor V4.0F + MIKOS V4.0H | `db4871bc09c96d77e4ef62c17056ac22e02d996b87d288da6072ddf438172028` |

The webulator documents the MicroBASIC images as reconstructions of the
published [standard Intel HEX](https://www.sapi.cz/sapi/data/mb_24_hex.php)
and [1K variant Intel HEX](https://www.sapi.cz/sapi/data/mb_24_1k_hex.php).
Its `SOURCES.md` and `src/rom.js` record the historical firmware provenance
and hashes. These firmware images retain their original authorship and are
not covered by picoM8's MIT license.

`tools/import_sapi1_assets.py` verifies the pinned hashes before generating
the C arrays. It also imports the webulator's 5×7 AND-1 font approximation.
All ROM selections can be replaced by user-supplied `.rom`/`.bin` files in
`/sapi1/roms`; see [SAPI-1 configuration](sapi1.md) for decoded windows and
the difference between the two MicroBASIC RAM variants.

## Generating other ROM arrays

Vestavěné obrazy jsou v `src/machines/*/rom_*.c`. Skript `scripts/bin2c.py`
převede `.rom` soubor na C pole pro vlastní sestavení firmwaru. Bez vestavěné
zálohy musí být odpovídající ROM na SD kartě.
