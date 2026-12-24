#pragma once
/* La carte Click du mikroBUS, de la reconnaissance aux mesures. Une seule à la fois : il n'y a qu'une place.
 *
 * Aucune Click n'est dans le firmware : il lit l'index des pilotes publiés, télécharge celui de la carte branchée, et
 * le pilote apporte sa déclaration (nom, entités, rythme). Le firmware hôte fournit le téléchargement HTTPS et décide
 * quoi faire des mesures (Home Assistant, écran, régulation). */
#include <stdbool.h>

#include "esp_err.h"
#include "oic_index.h"
#include "oic_plugin.h"
#include "oic_types.h"

typedef enum {
    OIC_STATE_OFF = 0,   /* aucune Click voulue */
    OIC_STATE_MISSING,   /* cherchée, mais rien de connu ne répond : absente, mal enfoncée, ou pas encore prise en charge */
    OIC_STATE_WAITING,   /* il faut le réseau pour la reconnaître ou prendre son pilote */
    OIC_STATE_NO_ROOM,   /* pas de place en flash pour un pilote (oic_store.h) */
    OIC_STATE_FETCHING,  /* son pilote se télécharge */
    OIC_STATE_RUNNING,   /* elle répond */
} oic_state_t;

/* À la place d'un id : reconnaître la Click branchée, par sa signature (registre d'identité), en lecture seule.
 * Jamais devinée par son adresse. Une Click sans signature n'est pas reconnue : elle se choisit. C'est toujours le cas
 * d'une Click qui commande quelque chose (relais, lumière). */
#define OIC_AUTO "auto"

/* Télécharge `url` en HTTPS, redirections suivies, et donne chaque morceau à `sink`, qui rend faux pour arrêter.
 * Rend vrai si la réponse est un succès et que tout a été donné. Appelée par la tâche de la Click et par
 * oic_each_offer, jamais sous un verrou de ce composant. */
typedef bool (*oic_sink_t)(const char *data, size_t len, void *sink_ctx);
typedef bool (*oic_get_t)(const char *url, oic_sink_t sink, void *sink_ctx);

/* Celle qui convient à un firmware qui n'a rien de particulier à faire autour (mémoire, tour de rôle du TLS). */
bool oic_https_get(const char *url, oic_sink_t sink, void *sink_ctx);

typedef struct {
    oic_get_t get;
    /* Une mesure vient d'être lue, un ordre d'être exécuté, ou l'entité n'est plus disponible (value = NAN). Appelée par la tâche de lecture : ne pas y
     * bloquer, ne pas y appeler oic_start ni oic_stop. */
    void (*on_value)(const oic_click_t *click, const oic_entity_t *entity, float value);
    /* L'état ou la Click a changé. Mêmes règles. */
    void (*on_change)(void);
    /* La valeur d'une de nos entités (entities.yaml), pour une Click à écran : enum, son rang dans `values` ; binaire, 0 ou
     * 1. Appelée par la tâche de lecture. NULL : une Click à écran n'est ni proposée ni prise. */
    oic_source_t value;
    /* Un réglage de l'écran : le retenir, et le redonner au démarrage suivant (faux : jamais changé). Appelées par la tâche
     * de lecture. NULL : les réglages repartent de ceux du pilote. Jamais pour un relais ou une lumière. */
    void (*keep)(const oic_entity_t *entity, float value);
    bool (*recall)(const oic_entity_t *entity, float *value);
} oic_host_calls_t;

/* Cherche et lit la Click `id` (ou OIC_AUTO), en arrêtant la précédente. Rend tout de suite : la suite se lit dans
 * oic_state. ESP_ERR_NOT_SUPPORTED : cette carte n'a pas de mikroBUS utilisable, ou pas la bonne puce. */
esp_err_t oic_start(const char *id, const oic_host_calls_t *calls);
/* Arrête la Click, l'endort et libère le connecteur. Attend la fin de la lecture ou du téléchargement en cours. */
void oic_stop(void);
/* Ce que montre la dalle, à libérer : width x height points RGB565 gros-boutistes. NULL : pas d'écran, ou pas de mémoire. */
uint8_t *oic_screen_copy(uint16_t *width, uint16_t *height);
/* Le réseau est là : une recherche en attente reprend aussitôt. */
void oic_network_ready(void);
/* Quelqu'un regarde : lire la Click maintenant, sans attendre son rythme (period_s, fait pour Home Assistant). Au plus une
 * lecture toutes les 1,5 s, même appelée plus souvent. Sans effet sur un écran ou un relais. Ne bloque pas. */
void oic_read_soon(void);
/* Lire le capteur à ce rythme en plus de period_s, pour ne pas manquer un changement ; 0 : period_s seul. Vaut pour la Click
 * en marche, à redire à chaque mise en marche. */
void oic_read_pace(uint32_t ms);

/* Commande l'entité de ce rang, dans la mise en marche `run` (oic_info) : un ordre préparé pour une autre est refusé. 0 ou 1 pour une marche-arrêt, 0 à 100 pour un niveau. Rend tout de suite ; le résultat
 * arrive par on_value. Le dernier ordre donné l'emporte. Faux : cette mise en marche est finie. */
bool oic_order(uint32_t run, uint32_t entity, float value);
oic_state_t oic_state(void);
/* Une copie de la déclaration de la Click en marche, sans ses entités ; faux s'il n'y en a pas. */
typedef struct {
    char id[OIC_ID_MAX], name[OIC_NAME_MAX], mpn[24];
    uint32_t run;   /* change à chaque mise en marche, donc avec la Click ou la version de son pilote ; jamais 0 */
} oic_info_t;
bool oic_info(oic_info_t *out);

/* Les Click publiées qui marchent sur cette carte, écrans compris, lues dans l'index à l'instant. Faux : index illisible. */
bool oic_each_offer(oic_get_t get, oic_on_offer_t on_offer, void *ctx);
