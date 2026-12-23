// =====================================================================
// retro_es.h — zápis systému stroje do EmulationStation.
// ---------------------------------------------------------------------
// Na ROCKNIXu (a příbuzných LibreELEC odnožích) je seznam systémů
// ~/.config/emulationstation/es_systems.cfg, ve výchozím stavu symlink
// do systémového oddílu jen pro čtení. Jádro ho na požádání (volba jádra)
// nahradí vlastní kopií s přidaným systémem, který spouští právě toto
// jádro. Nic dalšího k tomu není potřeba — ani SSH, ani počítač.
// =====================================================================
#ifndef PICOM8_RETRO_ES_H
#define PICOM8_RETRO_ES_H

#include <stddef.h>
#include "libretro.h"
#include "retro_machine.h"

#ifdef __cplusplus
extern "C" {
#endif

// install = 1 přidá/aktualizuje, 0 odebere. Do msg zapíše výsledek pro
// uživatele. Vrací 1 při úspěchu.
int retro_es_install(retro_environment_t env, const retro_es_info_t *es,
                     int install, char *msg, size_t msg_size);

#ifdef __cplusplus
}
#endif

#endif
