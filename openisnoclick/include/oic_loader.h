#pragma once
/* Charge un pilote déjà écrit en flash : le contrôle, le rend visible, pose ses variables, l'appelle. ESP32-S3. */
#include "esp_err.h"
#include "oic_plugin.h"

/* L'image et sa signature commencent à flash_addr, un multiple de 64 Ko, et tiennent dans les 64 Ko suivants.
 *
 * Rien n'est exécuté avant que tout soit vérifié : contrat, puce, taille, puis signature de l'image entière.
 * id : la Click attendue ; un pilote valide mais prévu pour une autre est refusé. NULL : celle qui est là.
 * click : la déclaration que le pilote porte, lisible tant qu'aucun autre n'est chargé.
 *
 * ESP_ERR_NOT_FOUND : pas de pilote ici. ESP_ERR_INVALID_VERSION : autre contrat ou autre puce.
 * ESP_ERR_INVALID_SIZE, ESP_ERR_INVALID_ARG : tête incohérente, ou autre Click. ESP_ERR_INVALID_CRC : signature
 * refusée. ESP_ERR_NOT_SUPPORTED : cette carte ne sait pas charger de pilote.
 *
 * Un seul pilote à la fois : le précédent doit être arrêté, et plus personne ne doit l'appeler. */
esp_err_t oic_loader_open(uint32_t flash_addr, const char *id, const oic_host_t *host, const oic_plugin_t **plugin,
                          const oic_click_t **click);
