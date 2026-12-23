# OpenIsnoClick

La colle entre les cartes Click (MikroElektronika) et les firmwares ESP-IDF d'ISNO. On branche une Click sur le connecteur mikroBUS, on la choisit dans les réglages, et elle fonctionne : sans programmer, sans nouvelle version de firmware.

Utilisé en sous-module par [OpenProfalux](https://github.com/Isno-Open/OpenProfalux), [OpenXtraflame](https://github.com/Isno-Open/OpenXtraflame) et [OpenRFTest](https://github.com/Isno-Open/OpenRFTest).

## Ce qu'on ne refait pas

- **Les pilotes** : on prend les [pilotes officiels de MikroE](https://github.com/MikroElektronika/mikrosdk_click_v2) (licence MIT), **sans en modifier une ligne**. La déclaration d'une Click pointe sur leur dépôt, à un commit précis ; une petite passerelle ([plugin/mikrosdk](plugin/mikrosdk)) leur fournit ce qu'ils attendent. Quelques lignes de colle relient chaque pilote à nos mesures ou à nos écrans.

## Le principe

Tout est **entité** : une donnée qui a un nom, une nature et, pour une mesure, une classe de Home Assistant.

- **Chaque firmware déclare ses entités**, dans son propre dépôt (`entities.yaml`) : ce qu'il expose, et ce qu'il sait utiliser.
- **Chaque Click déclare les siennes**, ici, dans `clicks/<id>.yaml`, avec ses puces, ses broches et son courant.
- **L'unité vient de la classe** ([schema/vocabulary.yaml](schema/vocabulary.yaml)) : une température est en °C partout. Une autre unité est refusée.
- **À la construction, la Click est croisée avec la carte hôte** (`boards/<carte>.json` du firmware). Une broche absente, un bus non câblé ou un courant trop élevé, et elle n'est pas proposée.
- **Une Click et un firmware ne se connaissent pas** : ils se rejoignent par la classe. Rien ne se branche d'office, l'utilisateur choisit.

```yaml
# clicks/ambient6-click.yaml
id: ambient6-click
name: Ambient 6 Click
mpn: MIKROE-3444
driver:   # le pilote officiel de MikroE, à une version exacte
  version: 1.0.0
  repo: MikroElektronika/mikrosdk_click_v2
  path: clicks/ambient6/lib_ambient6
  commit: 5ba6a0493bebab00f9ec135eca3d885e6af70438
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
python3 tools/gen_click.py c entities.yaml carte.json oic.h       # les tables C, à la construction
python3 tools/gen_click.py ts vocabulary.ts                       # le vocabulaire des interfaces
```

Il ne demande que PyYAML, déjà présent dans l'environnement d'ESP-IDF. Essais : `python3 test/test_gen_click.py`, `test/mutations.sh`, et `test/screen.sh` pour les écrans.

## Dans un firmware

Le dossier `openisnoclick/` est un composant ESP-IDF, pour l'ESP32-S3. Le firmware lui dit où sont ses entités et sa carte (`OIC_ENTITIES`, `OIC_BOARD`), et reçoit les mesures de la Click branchée :

```c
#include "oic_runtime.h"

static void on_value(const oic_click_t *click, const oic_entity_t *e, float value) { /* Home Assistant, écran... ; NAN : plus de mesure */ }

static const oic_host_calls_t CALLS = { .get = oic_https_get, .on_value = on_value };
oic_start(OIC_AUTO, &CALLS);           // reconnaît la Click branchée
oic_start("ambient6-click", &CALLS);   // ou celle-ci, choisie
oic_network_ready();                   // quand le boîtier a une adresse
```

Exemple complet : [test/idf-app](test/idf-app). Un firmware qui parle à Home Assistant prend plutôt `oic_service.h` : réglage, annonces MQTT, état et liste des cartes pour l'interface sont déjà faits ; il prête sa connexion et ses noms. **Le firmware ne connaît aucune Click** : il lit l'index publié, reconnaît la carte, télécharge son pilote, et le pilote apporte son nom, ses entités et son rythme. Une Click nouvelle ne demande donc pas de nouveau firmware.

- **Reconnaître** : par la **signature** de la puce (un registre d'identité, jamais l'adresse seule), en lecture seule. Deux Click de même signature sont refusées par la CI. Une Click sans signature se choisit dans la liste.
- **Commander** : un relais ou une lumière reçoit ses ordres de Home Assistant ou de l'interface (`oic_order`, `oic_service_message`). Tout est éteint au démarrage et à l'arrêt, et une telle carte ne se met jamais en marche sans avoir été choisie.
- **Ranger** : le pilote occupe les 64 derniers Ko de la partition du firmware qui tourne. Déjà là, il démarre sans réseau.
- **Mettre à jour** : l'index se relit une fois par jour, et un pilote plus récent est pris aussitôt.

## Les pilotes se téléchargent

Aucun pilote n'est dans le firmware. À chaque fusion sur `main`, la CI compile les pilotes, les essaie dans l'émulateur de l'ESP32-S3, les signe et les publie dans les [releases](https://github.com/Isno-Open/OpenIsnoClick/releases), avec un `catalog.json`. Le firmware ne charge qu'un pilote signé, prévu pour sa puce et pour la Click trouvée.

Un pilote s'exécute depuis la flash : il ne coûte en mémoire vive que ses variables (44 octets pour l'Ambient 6), et la protection de la mémoire reste active.

La liste est dans [clicks/](clicks), et celle des pilotes publiés dans la [dernière release](https://github.com/Isno-Open/OpenIsnoClick/releases/latest). Pour en ajouter une : [CONTRIBUTING.md](CONTRIBUTING.md). Une application le fera sans écrire de YAML : [app/README.md](app/README.md).

**État au 23/12/2026** : l'**Ambient 6 est reconnue sur une vraie ISNO Super**, qui a téléchargé son pilote et l'exécute ; la justesse de sa mesure n'est pas encore vérifiée. L'OLED C passe ses essais sur PC et dans l'émulateur, pas encore sur une vraie dalle.

## Écrans décrits, comme les cartes de Home Assistant

Un écran est **un fichier YAML**, à la manière des tableaux de bord de Home Assistant : chaque élément a un `type` et se relie à une **donnée du firmware**. **Les vues et le dessin voyagent avec le pilote de l'écran** ([plugin/display](plugin/display)) : le firmware ne sait rien de ce qui est montré, il répond quand on lui demande la valeur d'une donnée. Corriger ou ajouter une vue ne demande donc pas de nouveau firmware.

![Radio en direct, volet qui descend, poêle : trois écrans de 96 x 96 points](docs/screens.png)

Ces trois images sortent du moteur, avec des valeurs d'exemple. Le poêle, en raccourci :

```yaml
screen: stove
size: [96, 96]
items:
  - { type: entity, entity: stove.room_temp, at: [48, 13], align: center, scale: 3, format: "%.1f°" }
  - { type: gauge, entity: stove.smoke_temp, at: [2, 40], size: [44, 22], range: [0, 300], color: orange, color_if: { stove.alarm.active: red } }
  - { type: icon, icon: flame, at: [88, 0], color: orange, when: { stove.state: [work] } }
  - { type: entity, entity: stove.state, at: [48, 87], align: center, words: { work: EN MARCHE, standby: VEILLE } }
```

| `type` | Ce qu'il montre | En plus de `at` |
|---|---|---|
| `text` | un texte, avec des valeurs : `"{rx.last.band} {rx.last.rssi} dBm"` | `text` |
| `entity` | une valeur et son unité | `entity`, et au choix `format` (`"%.1f°"`) |
| `graph` | une courbe qui défile, le plus fort de chaque instant | `entity`, `size`, `range`, et au choix `span_s`, la durée montrée |
| `gauge`, `bar` | un demi-cadran, une barre couchée ou debout | `entity`, `size`, `range` |
| `shutter` | un volet dans sa fenêtre | `entity` (une ouverture en %), `size` |
| `icon`, `box` | une icône, un rectangle plein | `icon`, ou `size` |

- **Une condition** : `when: { stove.state: [work] }` ne montre l'élément que dans ces états (`missing` : pas de valeur en ce moment). Un nombre se compare : `when: { stove.room_temp: ["> 22"] }`, `["< 18"]` ou `["18..22"]` ; `color_if: { stove.alarm.active: red }` change sa couleur.
- **Des mots** : `words` traduit les états, `empty` remplace le texte quand une valeur manque (sinon `--`).
- **Un texte** se cale avec `align` (`left`, `center`, `right`), s'agrandit avec `scale`, et se coupe avec `..` au-delà de `width`. La police n'a pas d'accents : « É » s'écrit « E ».
- **Les couleurs et les icônes** sont dans [schema/screen.yaml](schema/screen.yaml). Une icône s'y dessine en huit lignes de `#` et de `.`, sans code.

### Quelle vue, et quand

Les vues d'un firmware sont dans [screens/](screens), un dossier par firmware. **Une vue = un fichier**, qui dit aussi quand elle se montre :

```yaml
screen: shutter
size: [96, 96]
show:
  - { priority: 20, when: { order.move: [opening, closing] }, changed: [order.time], for_s: 10 }
items: [...]
```

Une vue a son tour tant que `when` est vrai, ou quand une donnée de `changed` change, et le garde encore `for_s` secondes. Si plusieurs y ont droit, la plus petite `priority` l'emporte. Une seule vue est sans condition, la dernière : celle du reste du temps.

À côté, `display.yaml` dit d'où viennent les données du firmware, et quand la dalle se met en veille :

```yaml
sleep:   # vive après un changement, puis atténuée, puis éteinte : un OLED garde la trace d'une image fixe
  wake: [order.time, rx.last.time]
  dim_after: 1
  dim: 20
  off_after: 10
```

- **`bright`** garde la dalle vive tant qu'une condition est vraie (une alarme) ; **`lit`** l'empêche de s'éteindre (un poêle en marche).
- **L'utilisateur règle** la luminosité, le délai avant l'atténuation, la luminosité atténuée et le délai avant l'extinction (0 : jamais), dans l'interface du boîtier et dans Home Assistant, où l'écran apparaît comme une lampe. Le boîtier les retient. `dim_after`, `dim` et `off_after` ne sont que les valeurs de départ, en minutes et en %.
- **`source`** désigne les données du firmware, dans son dépôt, à un commit précis. Une vue qui demande une donnée que le firmware n'a pas est refusée. Sur un boîtier plus ancien, une donnée inconnue est simplement sans valeur.

Tout est vérifié à la construction (données, place, états, couleurs), et rien n'est interprété dans le boîtier. **Voir une vue sans boîtier**, dessinée par le vrai moteur :

```bash
python3 tools/gen_screen.py check                       # toutes les vues, contre les données publiées de chaque firmware
python3 tools/preview_screen.py vue.png entities.yaml carte.json valeurs.yaml screens/openprofalux/shutter.yaml
```

### Dans un firmware

Une seule fonction, la même pour toutes les vues et toutes les dalles : la valeur d'une donnée de son `entities.yaml`.

```c
static bool value(const char *entity, oic_value_t *out) { /* un nombre, le rang d'un état, un texte ; faux : pas de valeur */ }

static const oic_host_calls_t CALLS = { .get = oic_https_get, .on_value = on_value, .value = value };
oic_start("oled-c-click", &CALLS);   // un écran ne se reconnaît pas seul : il se choisit
```

Toutes les vues restent à jour, même cachées : une courbe n'a pas de trou quand on y revient. Seules les bandes qui ont changé partent vers la dalle. En mémoire vive, il faut une bande de 1,5 Ko et l'état des vues ; l'image entière n'y est jamais.

## Premiers usages

| Carte Click | OpenProfalux | OpenXtraflame | OpenRFTest |
|---|---|---|---|
| OLED C (écran) | radio en direct, volet animé après un ordre | état du poêle, températures, puissance | à venir : réception seule, coupé par défaut |
| Capteurs I2C (premier : la Click Ambient 6, MIKROE-3444) | à venir : mesures dans Home Assistant | à venir : idem, plus sonde d'ambiance | non prévu |

## Plus tard

La lecture de la puce ClickID, pour reconnaître une Click branchée sans réglage.

## Licence

MIT.
