#pragma once
/* Ce qu'une Click dit à Home Assistant et à l'interface d'un firmware, en texte : topics, annonces MQTT, JSON.
 * Unité pure, essayée sur PC (test/ha). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oic_types.h"

#define OIC_TOPIC_MAX   160
#define OIC_CONFIG_MAX  2560   /* une lumière, tous les noms au plus long (test/ha) */
#define OIC_TEXT_MAX    24
#define OIC_SLUG_MAX    24
#define OIC_ITEM_MAX    32   /* « switch/relay_1 » : le composant de Home Assistant, puis le slug */

/* Le boîtier, tel que son firmware le nomme déjà dans MQTT et dans Home Assistant. */
typedef struct {
    char base[96];           /* ses topics : « openprofalux/salon ». Les mesures vont dans <base>/click/<mesure> */
    char availability[128];  /* le topic où il dit online ou offline */
    char uid[48];            /* début des identifiants uniques, sans espace ni accent : « openprofalux_salon » */
    char via_device[48];     /* l'identifiant de l'appareil auquel la Click se rattache */
    char label[64];          /* son nom affiché */
} oic_box_t;

/* Une mesure, recopiée de la déclaration que porte le pilote : celle-ci disparaît quand on en charge un autre. */
typedef struct {
    char slug[OIC_SLUG_MAX];   /* le nom sans « click. », bon pour un topic et un identifiant */
    char label[48], label_en[48], unit[12], device_class[32], state_class[20];
    uint32_t kind;             /* oic_kind_t */
    uint8_t precision;
    uint8_t category;          /* oic_category_t */
    float value;               /* NAN : pas de mesure */
} oic_measure_t;

/* Du JSON écrit au fil de l'eau. `used` va au-delà de `cap` quand ça ne tient pas. */
typedef struct { char *out; size_t cap, used; } oic_json_t;
void oic_json_raw(oic_json_t *j, const char *text);
void oic_json_str(oic_json_t *j, const char *text);                       /* entre guillemets, échappé */
void oic_json_field(oic_json_t *j, const char *key, const char *value);   /* "clef":"valeur", virgule devant s'il le faut */
bool oic_json_ok(const oic_json_t *j);

/* « click.illuminance » donne « illuminance » ; un point au milieu devient un tiret bas. */
void oic_slug(const char *entity_name, char *out, size_t cap);
/* La valeur : à la précision déclarée, ON ou OFF pour une marche-arrêt, un entier pour un niveau. */
void oic_value_text(const oic_measure_t *m, char *out, size_t cap);
/* <base>/click/<slug> ; slug NULL : <base>/click/status, où la Click dit online ou offline. Faux si ça ne tient pas. */
bool oic_ha_topic(const oic_box_t *box, const char *slug, char *out, size_t cap);
/* <base>/click/<slug>/set : où Home Assistant envoie ses ordres. */
bool oic_ha_order_topic(const oic_box_t *box, const char *slug, char *out, size_t cap);
/* Le slug d'un topic d'ordre. Faux si ce n'en est pas un de ce boîtier. */
bool oic_ha_order_slug(const oic_box_t *box, const char *topic, size_t len, char *slug, size_t cap);
/* « ON », « OFF », « 1 », « 0 » ou un nombre, borné selon la nature. Faux : ni l'un ni l'autre. */
bool oic_ha_order_value(uint32_t kind, const char *data, size_t len, float *value);
/* Le composant de Home Assistant qui montre cette nature d'entité. */
const char *oic_ha_component(uint32_t kind);
/* Le topic de découverte de Home Assistant pour cette mesure. */
bool oic_ha_config_topic(const oic_box_t *box, const char *component, const char *slug, char *out, size_t cap);
/* L'annonce. La Click est un appareil rattaché au boîtier ; la mesure est indisponible si le boîtier OU la Click ne
 * répond plus. Faux si ça ne tient pas. */
bool oic_ha_config(const oic_box_t *box, const char *click_name, const char *click_mpn, const oic_measure_t *m, char *out, size_t cap);
/* « switch/relay_1 » : ce qu'il faut retenir d'une annonce pour l'effacer. */
bool oic_item(uint32_t kind, const char *slug, char *out, size_t cap);
/* Coupe l'élément en deux ; NULL s'il n'a pas cette forme. Rend le slug, laisse le composant dans `item`. */
char *oic_item_split(char *item);
/* La liste de ce qui est annoncé, « sensor/humidity,switch/relay_1 » : Home Assistant retient les annonces, il faut savoir
 * effacer celles d'une Click partie, même après un redémarrage. */
bool oic_list_has(const char *list, const char *item);
bool oic_list_add(char *list, size_t cap, const char *item);
/* La même liste, au format d'aujourd'hui : avant les ordres, elle n'avait que des slugs, tous des mesures. */
void oic_list_upgrade(const char *stored, char *list, size_t cap);
/* Le premier de la liste à partir de *at, qui avance. Faux : fini. */
bool oic_list_next(const char **at, char *item, size_t cap);

/* Les réglages retenus, en une ligne : « off_after=5,screen=60 ». Faux : absent, ou ne tient pas. */
bool oic_setting_get(const char *list, const char *slug, float *value);
bool oic_setting_put(const char *list, const char *slug, float value, char *out, size_t cap);
