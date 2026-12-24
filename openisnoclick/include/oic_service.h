#pragma once
/* Tout ce qu'un firmware fait d'une Click, une fois pour tous les firmwares : la mettre en service selon le réglage,
 * l'annoncer à Home Assistant, dire son état à l'interface. Le firmware prête sa connexion MQTT, son téléchargement et
 * ses noms ; il garde le réglage dans sa propre configuration. */
#include "oic_ha.h"
#include "oic_runtime.h"

/* Le réglage : OIC_AUTO, OIC_NONE, ou l'id d'une Click. */
#define OIC_NONE "none"

typedef struct {
    oic_get_t get;
    /* Publie en « retain ». Appelée par la tâche de la Click et par oic_service_announce. Rend faux si rien n'est parti
     * (MQTT pas connecté) : ce qui devait être effacé le sera à la prochaine annonce. */
    bool (*publish)(const char *topic, const char *payload);
    /* Demande au firmware d'appeler bientôt oic_service_announce, depuis une tâche qui a 3 Ko de pile libre. Ne bloque pas. */
    void (*announce_soon)(void);
    /* Les noms du boîtier. Faux : pas encore connus. */
    bool (*box)(oic_box_t *out);
    oic_source_t value;   /* la valeur de nos entités (oic_runtime.h) ; NULL : aucune Click à écran */
    const char *nvs_namespace;   /* où retenir ce que Home Assistant connaît (clef « click_ha ») */
} oic_service_host_t;

bool oic_choice_ok(const char *choice);
/* Met le réglage en service. `place_taken` : le mikroBUS sert à autre chose, aucune Click n'est cherchée.
 * Peut attendre la fin d'une lecture ou d'un téléchargement. `host` reste lu ensuite : le garder en mémoire. */
void oic_service_apply(const oic_service_host_t *host, const char *choice, bool place_taken);
/* Dit tout à Home Assistant : à chaque connexion MQTT, et après announce_soon. */
void oic_service_announce(void);
/* Un message MQTT reçu : s'il est un ordre pour la Click (<base>/click/<entité>/set, à quoi le firmware s'abonne), il est
 * exécuté. Faux : pas pour elle. Ne bloque pas. */
bool oic_service_message(const char *topic, size_t topic_len, const char *data, size_t len);
/* Le même ordre, venu de l'interface : `value` comme dans MQTT. Faux : entité inconnue, ou valeur refusée. */
bool oic_service_order(const char *slug, const char *value);
/* Quand envoyer les mesures à Home Assistant (oic_send.h). `slug` vide : au moins toutes les `value` secondes ; sinon, dès que
 * cette mesure change de `value`, dans son unité (0 : pas de seuil). Retenu pour cette Click. Faux : aucune mesure en marche,
 * mesure inconnue, ou valeur refusée. */
bool oic_service_send(const char *slug, const char *value);
/* {"choice","state","id","name","values":[{"label","label_en","value","unit"}]} ; une entité qui se commande a en plus
 * "order" (son nom, pour oic_service_order) et "kind" (switch, number ou light). Une Click qui mesure a "send_every", et ses
 * mesures en nombre "slug" et "send_change" (oic_service_send). À libérer ; NULL sans mémoire. */
char *oic_service_status_json(void);
/* {"clicks":[{"id","name"}]} : les Click publiées qui marchent sur cette carte, lues à l'instant. À libérer ; NULL si
 * l'index n'a pas pu être lu. Prend quelques secondes, dans une tâche à elle : la pile de l'appelant ne compte pas. */
char *oic_service_catalog_json(void);
/* La même liste, retenue depuis sa dernière lecture : lue seulement si elle ne l'a jamais été. Peut donc attendre. */
char *oic_service_catalog(void);
/* La liste retenue, sans attendre ; NULL si elle n'a jamais été lue. */
char *oic_service_catalog_known(void);
