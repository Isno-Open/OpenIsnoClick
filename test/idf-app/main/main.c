/* La plus petite application : lire la Click et écrire ses mesures dans le journal. Un vrai firmware appelle
 * oic_network_ready quand il a une adresse. */
#include <stdio.h>

#include "oic_runtime.h"

static void on_value(const oic_click_t *click, const oic_entity_t *e, float value) {
    printf("%s, %s = %.*f %s\n", click->name, e->name, e->precision, value, e->unit);
}

void app_main(void) {
    static const oic_host_calls_t CALLS = { .get = oic_https_get, .on_value = on_value };
    if (oic_start(OIC_AUTO, &CALLS) != ESP_OK) puts("pas de mikroBUS utilisable sur cette carte");
}
