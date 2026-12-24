#pragma once
/* Cette carte peut-elle recevoir une Click ? Les pilotes sont compilés pour l'ESP32-S3 (oic_loader.c), et il faut un mikroBUS.
 * Sinon, ce composant ne doit rien coûter : un firmware le lie sur toutes ses cartes, et les petites n'ont pas de mémoire
 * à perdre. */
#include "sdkconfig.h"
#include "oic.h"   /* engendré : OIC_BOARD_PINS */

#define OIC_HAS_PLACE (CONFIG_IDF_TARGET_ESP32S3 && OIC_BOARD_PINS != 0)
