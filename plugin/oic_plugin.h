#pragma once
/* Le contrat entre un pilote de Click et le firmware qui le charge.
 *
 * Un pilote est compilé à part, écrit en flash et exécuté sur place (ESP32-S3). Il ne connaît du firmware que
 * oic_host_t, et le firmware ne connaît de lui que oic_plugin_t. Les broches portent leur nom mikroBUS : le même
 * pilote sert sur toute carte qui a ce connecteur. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "oic_types.h"

/* À augmenter dès que oic_host_t, oic_plugin_t ou oic_image_t change : un firmware refuse un autre contrat. */
#define OIC_PLUGIN_ABI   4u
#define OIC_PLUGIN_MAGIC 0x5043494Fu   /* « OICP » */
#define OIC_CHIP_ESP32S3 9u            /* esp_chip_id_t */
#define OIC_SIGNATURE_LEN 64           /* ECDSA P-256, r puis s, à la suite de l'image */

typedef enum { OIC_PIN_AN, OIC_PIN_RST, OIC_PIN_CS, OIC_PIN_SCK, OIC_PIN_MISO, OIC_PIN_MOSI, OIC_PIN_PWM, OIC_PIN_INT,
               OIC_PIN_RX, OIC_PIN_TX, OIC_PIN_SCL, OIC_PIN_SDA, OIC_PIN_COUNT } oic_pin_t;

/* Ce que le firmware prête au pilote. Une fonction qui rend un bool dit si l'échange a eu lieu. */
/* La valeur d'une entité. Nombre : `number`. Enum et binaire : le mot dans `text` (« on », « off »). Texte : `text`. Date :
 * `text`, comme elle se dit (« 14:32 »), et dans `number` un instant qui change avec elle, jamais 0. */
#define OIC_VALUE_TEXT_MAX 64
typedef struct { float number; char text[OIC_VALUE_TEXT_MAX]; } oic_value_t;
/* Faux : pas de valeur en ce moment, ou entité inconnue de ce firmware. `out` arrive vide. */
typedef bool (*oic_source_t)(const char *entity, oic_value_t *out);
#define OIC_ON  "on"
#define OIC_OFF "off"
#define OIC_SHOW_MS 500

typedef struct {
    uint32_t abi;
    bool (*i2c)(uint8_t address, const uint8_t *tx, size_t tx_len, uint8_t *rx, size_t rx_len);
    bool (*spi_setup)(uint32_t hz, uint8_t mode);
    bool (*spi)(const uint8_t *tx, uint8_t *rx, size_t len);   /* CS n'est pas touché : le pilote le tient */
    void (*pin_output)(oic_pin_t pin, bool level);
    void (*pin_input)(oic_pin_t pin);
    bool (*pin_read)(oic_pin_t pin);
    void (*delay_us)(uint32_t us);
    bool (*pwm)(oic_pin_t pin, uint32_t hz, float duty);   /* duty de 0 à 1 ; hz 0 : arrête, broche basse */
    /* Pour un écran : quel firmware, et la valeur de ses entités. Le firmware ne sait rien de ce qui en est montré. */
    const char *firmware;             /* « firmware » de son entities.yaml */
    oic_source_t value;
    void *(*alloc)(size_t size);      /* à zéro ; NULL : plus de place */
    void (*release)(void *memory);
} oic_host_t;

/* SENSOR : une carte à entités, qui se lisent ou se commandent. DISPLAY : ses entités sont ses réglages. */
typedef enum { OIC_KIND_SENSOR = 1, OIC_KIND_DISPLAY = 2 } oic_plugin_kind_t;

/* Ce que le pilote offre. Les fonctions d'une autre nature que `kind` sont NULL. */
typedef struct {
    uint32_t kind;
    bool (*start)(void);              /* reconnaît et règle la puce, tout éteint ; faux : absente, ou une autre */
    void (*stop)(void);               /* éteint tout et la laisse au repos */
    bool (*read)(float *values);      /* une case par entité, dans l'ordre des `provides` ; celles qui se commandent sont laissées. Écran : ses réglages, juste après `start` */
    bool (*write)(uint32_t entity, float value);   /* rang dans `provides` ; 0 ou 1, ou 0 à 100. NULL : rien à commander */
    bool (*window)(uint16_t x, uint16_t y, uint16_t w, uint16_t h);   /* écran : la zone à remplir */
    bool (*pixels)(const uint8_t *rgb565_be, size_t len);             /* écran : ses points, ligne par ligne */
    bool (*brightness)(uint8_t percent);                              /* écran : 0 éteint la dalle */
    /* Écran, ajoutés à la colle par plugin/display : ce que le firmware appelle, sans connaître une seule vue. */
    bool (*show)(uint32_t now_ms);           /* relit, choisit la vue, envoie ce qui change ; toutes les OIC_SHOW_MS */
    bool (*copy)(uint8_t *rgb565_be);        /* ce que la dalle montre : 2 x largeur x hauteur octets ; faux : rien encore */
} oic_plugin_t;

typedef const oic_plugin_t *(*oic_plugin_entry_t)(const oic_host_t *host);

/* Tête de l'image. ram_* : les variables du pilote, que le firmware pose dans la zone réservée avant l'entrée. */
typedef struct {
    uint32_t magic, abi, chip, size;   /* size : l'image entière, sans la signature */
    uint32_t entry;
    uint32_t ram_src, ram_addr, ram_init, ram_total;
    uint32_t click;                    /* const oic_click_t * : la déclaration, avec ses entités */
    char id[32], version[16];
} oic_image_t;

/* Où un pilote est lié : 64 Ko en haut de la fenêtre flash (vue instructions et vue données, mêmes pages), loin de
 * ce qu'ESP-IDF attribue depuis le bas ; et 2 Ko en haut de la mémoire RTC lente, à adresse fixe. */
#define OIC_PLUGIN_IBUS     0x43FC0000u
#define OIC_PLUGIN_DBUS     0x3DFC0000u
#define OIC_PLUGIN_MAX_SIZE 0x10000u
#define OIC_PLUGIN_RAM      0x50001000u
#define OIC_PLUGIN_RAM_SIZE 0x800u
