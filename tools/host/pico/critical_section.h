// Náhrada pico/critical_section.h pro hostitelský běh. Harness je
// jednovláknový, takže zámek nic nedělá — jde jen o to, aby se sdílený
// kód přeložil beze změny.
#ifndef HOST_CRITICAL_SECTION_H
#define HOST_CRITICAL_SECTION_H

typedef struct { int dummy; } critical_section_t;

static inline void critical_section_init(critical_section_t *c) { (void)c; }
static inline void critical_section_enter_blocking(critical_section_t *c) { (void)c; }
static inline void critical_section_exit(critical_section_t *c) { (void)c; }

#endif
