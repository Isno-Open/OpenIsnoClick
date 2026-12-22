#pragma once
/* Où vit le pilote téléchargé : les 64 derniers Ko de la partition du firmware qui tourne, que son image n'occupe pas.
 * La même règle sert avec la table d'OpenProfalux et avec celle du launcher, sans partition de plus. Une mise à jour du
 * firmware change de partition ou l'efface : le pilote se retélécharge. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_flash.h"

/* L'adresse en flash. Faux : l'image du firmware déborde sur cette place, ou la partition n'est pas alignée. */
bool oic_store_slot(uint32_t *flash_addr);
/* La flash telle que les pilotes la lisent et l'écrivent, voir oic_store.c. Réservée à ce composant. */
esp_flash_t *oic_store_flash(void);
/* Efface, puis écrit à la suite. Plus aucun pilote ne doit tourner. `size` : la taille annoncée, signature comprise. */
bool oic_store_begin(size_t size);
bool oic_store_write(const void *data, size_t len);
/* Vrai si la taille annoncée est là, ni plus ni moins. La signature se vérifie au chargement (oic_loader.h). */
bool oic_store_end(void);
