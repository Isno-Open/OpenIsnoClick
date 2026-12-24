#pragma once
/* Quand envoyer une mesure à Home Assistant : au moins toutes les N secondes, et dès qu'elle change d'assez. Lire le capteur
 * ne coûte rien, c'est l'envoi qui remplit l'historique : la page du boîtier peut lire plus souvent sans rien envoyer.
 * L'utilisateur règle les deux. Unité pure, essayée sur PC (test/send). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oic_ha.h"
#include "oic_index.h"

#define OIC_SEND_MAX       8        /* les mesures d'une Click : le schéma en refuse davantage */
#define OIC_SEND_EVERY_MIN 2        /* secondes */
#define OIC_SEND_EVERY_MAX 3600
#define OIC_SEND_CHANGE_MIN 0.001f  /* un seuil plus fin ne se retiendrait pas */
#define OIC_SEND_CHANGE_MAX 1000000
#define OIC_SEND_WATCH_MS  2000     /* le rythme de lecture dès que l'utilisateur a réglé quelque chose */
#define OIC_SEND_TEXT_MAX  (OIC_ID_MAX + 8 + OIC_SEND_MAX * (OIC_SLUG_MAX + 16))

typedef struct {
    char id[OIC_ID_MAX];            /* la Click réglée : une autre repart de ses propres valeurs */
    uint32_t every_s;
    int count;
    struct { char slug[OIC_SLUG_MAX]; float change; } by[OIC_SEND_MAX];   /* dans l'unité de la mesure ; absente ou 0 : pas de seuil */
} oic_send_t;

/* Le dernier envoi d'une mesure. */
typedef struct { float value; int64_t at_ms; bool ever; } oic_sent_t;

/* Sans réglage : le rythme du pilote, aucun seuil. */
void oic_send_default(oic_send_t *s, const char *id, uint32_t period_s);
float oic_send_change(const oic_send_t *s, const char *slug);
/* Faux : hors des bornes, ou pas un nombre ; rien ne change alors. */
bool oic_send_set_every(oic_send_t *s, const char *text);
bool oic_send_set_change(oic_send_t *s, const char *slug, const char *text);
/* Faut-il envoyer cette valeur maintenant ? Ce qui n'est pas un nombre (mouvement, porte) part à chaque changement. */
bool oic_send_due(const oic_send_t *s, const char *slug, uint32_t kind, const oic_sent_t *last, float value, int64_t now_ms);
/* Le rythme de lecture qu'il faut pour tenir ces réglages ; 0 : celui du pilote suffit. Autre que le sien, un rythme d'envoi
 * ne tomberait juste que s'il en est un multiple : on lit alors souvent, et l'envoi part à deux secondes près. */
uint32_t oic_send_pace_ms(const oic_send_t *s, uint32_t period_s);
/* « ambient6-click;30;illuminance=100 ». Relu, un texte abîmé est refusé en entier. */
bool oic_send_print(const oic_send_t *s, char *out, size_t cap);
bool oic_send_parse(oic_send_t *s, const char *text);
