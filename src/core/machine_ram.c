// Operační paměť sdílená stroji; viz machine.h. Samostatný soubor, aby ji
// hostitelský běh přilinkoval bez seznamu všech strojů.
#include "machine.h"

uint8_t machine_ram[MACHINE_RAM_SIZE];
