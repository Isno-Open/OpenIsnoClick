#pragma once
/* ClickID : la puce d'identification que portent les Click récentes (DS28E36 derrière un multiplexeur).
 *
 * RST tenue à 0, la broche CS de la Click passe de sa puce à cette mémoire, lue en 1-Wire. Sa page 0, écrite en usine
 * par MikroE, porte la référence (« MIKROE-1585 » : 1585) et le nom de la carte. RST relâchée, la Click redevient normale.
 * Format et commandes : pilote officiel lib_clickid (mikrosdk_click_v2) et MikroElektronika/click_id.
 *
 * Le protocole est PUR (essayé sur l'ordinateur, test/clickid.c) ; le fil vient de l'appelant. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OIC_CLICKID_PAGE 32
#define OIC_CLICKID_NAME 21   /* 20 octets et le zéro */

typedef struct {
    uint16_t mpn;                  /* « MIKROE-<mpn> » ; jamais 0 */
    uint8_t rev_major, rev_minor;
    char name[OIC_CLICKID_NAME];   /* sans le mot « Click » : « OLED C » ; peut être vide */
} oic_clickid_t;

/* Le fil 1-Wire. `reset` rend vrai si une puce répond ; `wait_ms` rend la main au moins ce temps. */
typedef struct {
    bool (*reset)(void);
    void (*write)(uint8_t byte);
    uint8_t (*read)(void);
    void (*wait_ms)(uint32_t ms);
} oic_wire_t;

/* Lit la page 0. Faux : pas de puce, pas celle-là, ou une somme fausse. `out` n'est écrit qu'en cas de succès. */
bool oic_clickid_read(const oic_wire_t *wire, oic_clickid_t *out);
