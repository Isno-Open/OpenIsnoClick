/* La plus petite application : lire la Click et écrire ses mesures dans le journal. */
#include <stdio.h>

#include "oic_runtime.h"

static void on_value(const oic_entity_t *e, float value, void *ctx) {
    (void)ctx;
    printf("%s = %.*f %s\n", e->name, e->precision, value, e->unit);
}

void app_main(void) {
    ESP_ERROR_CHECK(oic_start(OIC_CLICKS[0].id, on_value, NULL));
}
