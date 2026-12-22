# OpenIsnoClick

La colle entre les cartes Click (MikroElektronika) et les firmwares ESP-IDF d'ISNO. On branche une Click sur le connecteur mikroBUS, on la choisit dans les réglages, et elle fonctionne : sans programmer, sans nouvelle version de firmware.

Utilisé en sous-module par [OpenProfalux](https://github.com/Isno-Open/OpenProfalux), [OpenXtraflame](https://github.com/Isno-Open/OpenXtraflame) et [OpenRFTest](https://github.com/Isno-Open/OpenRFTest).

## Ce qu'on ne refait pas

- **Les pilotes de capteurs** : on s'appuie sur les composants ESP-IDF d'[esp-idf-lib](https://github.com/esp-idf-lib), qui couvrent déjà SHT4x, BME680, BMP280… On n'écrit un pilote que s'il n'existe pas, comme celui de l'écran SSD1351, ou s'il mesure faux : celui du VEML7700 (voir [veml7700.c](openisnoclick/src/veml7700.c)).

## Le principe

Tout est **entité** : une donnée qui a un nom, une nature et, pour une mesure, une classe de Home Assistant.

- **Chaque firmware déclare ses entités**, dans son propre dépôt (`entities.yaml`) : ce qu'il expose, et ce qu'il sait utiliser.
- **Chaque Click déclare les siennes**, ici, dans `clicks/<id>.yaml`, avec ses puces, ses broches et son courant.
- **L'unité vient de la classe** ([schema/vocabulary.yaml](schema/vocabulary.yaml)) : une température est en °C partout. Une autre unité est refusée.
- **À la construction, la Click est croisée avec la carte hôte** (`boards/<carte>.json` du firmware). Une broche absente, un bus non câblé ou un courant trop élevé, et elle n'est pas proposée.
- **Une Click et un firmware ne se connaissent pas** : ils se rejoignent par la classe. Rien ne se branche d'office, l'utilisateur choisit.

```yaml
# clicks/veml7700-click.yaml
id: veml7700-click
name: VEML7700 Click
mpn: MIKROE-3444
chips:
  - compatible: vishay,veml7700
    bus: i2c
    address: 0x10
    signature: { register: 0x07, mask: 0xFFFF, value: 0xC481 }
power: { rail: 3v3, max_ma: 5 }
period_s: 30
provides:
  - name: illuminance
    kind: number
    class: illuminance
    precision: 0
    label: { fr: Luminosité, en: Illuminance }
```

```yaml
# entities.yaml, dans un firmware
firmware: openxtraflame
provides:
  - name: stove.room_temp
    kind: number
    class: temperature
    precision: 1
    label: { fr: Température ambiante, en: Room temperature }
consumes:
  - name: room_temperature
    class: temperature
    label: { fr: "Sonde d'ambiance de la consigne", en: Room probe for the setpoint }
```

### La carte hôte

Le générateur lit deux blocs de la déclaration de carte : `mikrobus` (le GPIO de chaque broche), et `mikrobus_link`, ce qui arrive jusqu'au connecteur :

```json
"mikrobus_link": { "i2c": "i2c", "max_ma_3v3": 200 }
```

`i2c` nomme le bloc de la carte dont le bus est câblé jusqu'au mikroBUS ; `max_ma_3v3` et `max_ma_5v` sont les courants disponibles. Sans ce bloc, aucune Click n'est proposée.

## L'outil

```bash
python3 tools/gen_click.py check                                  # toutes les Click
python3 tools/gen_click.py entities entities.yaml carte.json      # les entités d'un firmware sur une carte
python3 tools/gen_click.py screen ecran.yaml entities.yaml carte.json veml7700-click
python3 tools/gen_click.py c entities.yaml carte.json oic.h       # les tables C, à la construction
python3 tools/gen_click.py ts vocabulary.ts                       # le vocabulaire des interfaces
```

Il ne demande que PyYAML, déjà présent dans l'environnement d'ESP-IDF. Essais : `python3 test/test_gen_click.py` et `test/mutations.sh`.

## Dans un firmware

Le dossier `openisnoclick/` est un composant ESP-IDF. Le firmware lui dit où sont ses entités et sa carte, choisit une Click, et reçoit ses mesures :

```c
#include "oic_runtime.h"

static void on_value(const oic_entity_t *e, float value, void *ctx) { /* Home Assistant, écran... ; NAN : plus de mesure */ }

oic_start(OIC_AUTO, on_value, NULL);            // reconnaît la Click branchée
oic_start("veml7700-click", on_value, NULL);    // ou celle-ci, choisie
```

Exemple complet : [test/idf-app](test/idf-app). Une Click est reconnue par la **signature** de sa puce (un registre d'identité, jamais l'adresse seule), en lecture seule. Deux Click de même signature sont refusées à la construction. Un écran comme l'OLED C, qui ne répond pas, ne se reconnaît pas : il se choisit.

**État au 22/12/2026** : le socle (déclarations, contrôles, génération) et la lecture du VEML7700, pas encore essayée sur une vraie carte. Le dessin des écrans et les plugins viennent ensuite, voir [SPEC.md](SPEC.md) § 9.

## Écrans décrits, comme les cartes de Home Assistant

Ce qu'affiche un écran se décrit en YAML, à la manière des tableaux de bord de Home Assistant : chaque élément a un `type` et se relie à une **donnée du firmware**, comme une carte HA se relie à une entité. Un moteur de dessin commun, ici, le dessine.

```yaml
screen: radio-live
size: [96, 96]
items:
  - type: text
    text: "ISNO"
    at: [2, 1]
  - type: graph
    entity: radio.433.rssi
    at: [0, 16]
    size: [96, 24]
    color: orange
    range: [-110, -30]
  - type: graph
    entity: radio.868.rssi
    at: [0, 44]
    size: [96, 24]
    color: cyan
    range: [-110, -30]
  - type: text
    text: "{rx.last.band} {rx.last.protocol}"
    at: [2, 75]
  - type: text
    text: "{rx.last.action} {rx.last.rssi} dBm"
    at: [2, 85]
```

Chaque firmware publie son dictionnaire de données (`radio.868.rssi`, `rx.last.protocol`, `shutter.{id}.opening` pour OpenProfalux ; `stove.state`, `stove.room_temp`, `stove.power` pour OpenXtraflame). Les écrans se valident contre un schéma, et aucun code n'est exécuté.

## Premiers usages

| Carte Click | OpenProfalux | OpenXtraflame | OpenRFTest |
|---|---|---|---|
| OLED C (écran) | radio en direct, volet animé après un ordre | à venir : état du poêle, températures, puissance | à venir : réception seule, coupé par défaut |
| Capteurs I2C (premier : la Click VEML7700, MIKROE-3444) | à venir : mesures dans Home Assistant | à venir : idem, plus sonde d'ambiance | non prévu |

## Plus tard

La lecture de la puce ClickID, pour reconnaître une Click branchée sans réglage.

## Licence

MIT.
