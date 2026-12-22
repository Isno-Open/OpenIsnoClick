#pragma once
/* La carte Click choisie, en marche : une tâche la lit au rythme de sa déclaration et rend ses mesures.
 * Le firmware hôte décide quoi en faire (Home Assistant, écran, régulation). Une seule Click à la fois : le
 * mikroBUS n'a qu'une place. */
#include <stdbool.h>

#include "esp_err.h"
#include "oic.h"   /* engendré : OIC_CLICKS, OIC_FIRMWARE_ENTITIES... */

typedef enum {
    OIC_STATE_OFF = 0,   /* aucune Click choisie */
    OIC_STATE_MISSING,   /* choisie, mais elle ne répond pas : absente, mal enfoncée, ou une autre carte */
    OIC_STATE_RUNNING,   /* elle répond */
} oic_state_t;

/* Une mesure vient d'être lue, ou n'est plus disponible (value = NAN : la Click ne répond plus). Appelée depuis
 * la tâche de lecture : ne pas y bloquer, ne pas y appeler oic_start ni oic_stop. */
typedef void (*oic_on_value_t)(const oic_entity_t *entity, float value, void *ctx);

/* Les Click proposées sur cette carte (oic.h), par leur id ; NULL si aucune n'a cet id. */
const oic_click_t *oic_click_find(const char *id);
/* Met en marche la Click `id`, en arrêtant la précédente. ESP_ERR_NOT_FOUND : pas proposée sur cette carte.
 * Rend ESP_OK même si la Click ne répond pas encore : elle est cherchée à chaque période (OIC_STATE_MISSING). */
esp_err_t oic_start(const char *id, oic_on_value_t on_value, void *ctx);
/* Arrête la Click, endort sa puce et libère le bus. Attend la fin de la lecture en cours. */
void oic_stop(void);
oic_state_t oic_state(void);
