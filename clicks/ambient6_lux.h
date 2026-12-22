#pragma once
/* Le calcul des lux de l'Ambient 6 Click, à part pour être éprouvé seul (test/plugin). */
#include <stdint.h>

#define AMBIENT6_LUX_MAX 140000.0f   /* haut de la plage de la puce (fiche 84286, rév. 1.8) */

/* Réglages, du moins sensible (plein soleil) au plus sensible (nuit). */
int ambient6_step_count(void);
/* Le réglage à essayer après cette lecture : `step` lui-même quand la lecture est bonne. */
int ambient6_next_step(int step, uint16_t counts);
float ambient6_lux(int step, uint16_t counts);
