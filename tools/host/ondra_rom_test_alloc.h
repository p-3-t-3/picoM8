#include <stdlib.h>
extern "C" void *ondra_test_calloc(size_t count, size_t size);
extern "C" void *ondra_test_realloc(void *ptr, size_t size);
#define calloc ondra_test_calloc
#define realloc ondra_test_realloc
