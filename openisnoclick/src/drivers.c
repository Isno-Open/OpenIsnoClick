/* Les pilotes compilés dans l'image. test/driver vérifie que chaque puce I2C déclarée en a un. */
#include <stddef.h>
#include <string.h>

#include "oic_driver.h"
#include "veml7700.h"

static const oic_driver_t *const DRIVERS[] = { &VEML7700_DRIVER };

const oic_driver_t *oic_driver_find(const char *compatible) {
    for (size_t i = 0; i < sizeof DRIVERS / sizeof DRIVERS[0]; i++)
        if (strcmp(DRIVERS[i]->compatible, compatible) == 0) return DRIVERS[i];
    return NULL;
}
