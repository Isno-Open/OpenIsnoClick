#pragma once
/* Le calcul des lux du VEML7700, à part pour être éprouvé seul. Voir veml7700.c. */
#include <stdint.h>

#include "oic_driver.h"

#define VEML7700_COMPATIBLE "vishay,veml7700"
/* Haut de la plage de la puce (fiche 84286, rév. 1.8). */
#define VEML7700_LUX_MAX 140000.0f

/* Réglages, du moins sensible (plein soleil) au plus sensible (nuit). */
int veml7700_step_count(void);
/* Le réglage à essayer après cette lecture : `step` lui-même quand la lecture est bonne. */
int veml7700_next_step(int step, uint16_t counts);
float veml7700_lux(int step, uint16_t counts);

extern const oic_driver_t VEML7700_DRIVER;
