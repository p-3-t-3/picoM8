// Seznam strojů v binárce.
//
// Nový stroj se přidá jedním řádkem: jeho adresář exportuje
// `const machine_iface_t <stroj>_machine` a sem přibude ukazatel.
#include "machine.h"

extern const machine_iface_t ondra_machine;
extern const machine_iface_t pmd85_machine;
extern const machine_iface_t mato_machine;
extern const machine_iface_t sordm5_machine;
extern const machine_iface_t msx1_machine;
extern const machine_iface_t sapi1_machine;
extern const machine_iface_t mz800_machine;

const machine_iface_t *const machine_list[] = {
    &ondra_machine,
    &pmd85_machine,
    &mato_machine,
    &sordm5_machine,
    &msx1_machine,
    &sapi1_machine,
    &mz800_machine,
};

const int machine_count = (int)(sizeof machine_list / sizeof machine_list[0]);
