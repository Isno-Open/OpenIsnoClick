#pragma once
/* Les types et les noms de mikroSDK 2 que les pilotes officiels de MikroE attendent. Écrits ici d'après leur
 * usage ; le code de MikroE n'est ni copié ni modifié, il est pris à sa source à la construction. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "delays.h"
#include "oic_plugin.h"

typedef int32_t err_t;
typedef int32_t pin_name_t;
#define HAL_PIN_NC ((pin_name_t)-1)

/* `MIKROBUS( mikrobus, MIKROBUS_CS )` : il n'y a qu'un connecteur, la broche porte son nom. */
#define MIKROBUS(bus, pin) (pin)
#define MIKROBUS_AN   OIC_PIN_AN
#define MIKROBUS_RST  OIC_PIN_RST
#define MIKROBUS_CS   OIC_PIN_CS
#define MIKROBUS_SCK  OIC_PIN_SCK
#define MIKROBUS_MISO OIC_PIN_MISO
#define MIKROBUS_MOSI OIC_PIN_MOSI
#define MIKROBUS_PWM  OIC_PIN_PWM
#define MIKROBUS_INT  OIC_PIN_INT
#define MIKROBUS_RX   OIC_PIN_RX
#define MIKROBUS_TX   OIC_PIN_TX
#define MIKROBUS_SCL  OIC_PIN_SCL
#define MIKROBUS_SDA  OIC_PIN_SDA

/* À la colle d'une Click : brancher la passerelle, puis demander si un échange a raté. Beaucoup de pilotes
 * officiels ignorent l'erreur du bus : sans cette question, une carte débranchée rendrait une fausse mesure. */
void mikrosdk_begin(const oic_host_t *host);
bool mikrosdk_failed(void);   /* depuis la dernière question */
