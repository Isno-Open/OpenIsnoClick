/* La mémoire du système, là où un pilote prend celle du firmware (plugin/display/oic_display.c). */
#include <stdlib.h>

#include "oic_view.h"

void *oic_alloc(size_t size) { return calloc(1, size); }
void oic_release(void *memory) { free(memory); }
