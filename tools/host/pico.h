// Náhrada pico.h pro hostitelský běh. Umístění do RAM je na Picu zásadní,
// na hostiteli nedává smysl, takže se obě makra zahodí.
#ifndef HOST_PICO_H
#define HOST_PICO_H
#define __time_critical_func(x) x
#define __not_in_flash(group)
#define __not_in_flash_func(x) x
#endif
