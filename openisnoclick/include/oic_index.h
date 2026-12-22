#pragma once
/* L'index des pilotes publiés, lu au fil de l'eau : une ligne par Click, jamais tout en mémoire.
 * Écrit par tools/gen_click.py (index_line). Unité pure, essayée sur PC. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OIC_ID_MAX      32
#define OIC_VERSION_MAX 16
#define OIC_NAME_MAX    40   /* 39 caractères ASCII : le schéma n'en permet pas d'autres */

typedef struct {
    char id[OIC_ID_MAX], version[OIC_VERSION_MAX], name[OIC_NAME_MAX];
    uint32_t abi, size;            /* size : le fichier signé */
    bool display;
    uint8_t i2c_address, id_register;   /* voir oic_click_t */
    uint16_t id_mask, id_value;
    bool rail_5v;
    uint16_t max_ma;
    uint32_t pins;                 /* un bit par oic_pin_t */
} oic_offer_t;

typedef void (*oic_on_offer_t)(const oic_offer_t *offer, void *ctx);

typedef struct {
    char line[192];
    size_t used;
    bool headed, bad;   /* bad : ce n'est pas un index ; une ligne illisible, elle, est seulement sautée */
    oic_on_offer_t on_offer;
    void *ctx;
} oic_index_t;

void oic_index_begin(oic_index_t *ix, oic_on_offer_t on_offer, void *ctx);
/* Le morceau suivant, de taille quelconque. Faux : inutile de continuer. */
bool oic_index_feed(oic_index_t *ix, const char *data, size_t len);
/* Vrai si c'était bien un index, lu jusqu'au bout de sa dernière ligne. */
bool oic_index_end(const oic_index_t *ix);
/* Cette Click marche-t-elle sur une carte qui a ces broches et ce courant ? */
bool oic_offer_fits(const oic_offer_t *offer, uint32_t board_pins, uint32_t max_ma_3v3, uint32_t max_ma_5v);
