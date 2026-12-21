# OpenIsnoClick

La colle entre les cartes Click (MikroElektronika) et les firmwares ESP-IDF d'ISNO. On branche une Click sur le connecteur mikroBUS, on la choisit dans les réglages, et elle fonctionne : sans programmer, sans nouvelle version de firmware.

Utilisé en sous-module par [OpenProfalux](https://github.com/Isno-Open/OpenProfalux), [OpenXtraflame](https://github.com/Isno-Open/OpenXtraflame) et [OpenRFTest](https://github.com/Isno-Open/OpenRFTest).

## Ce qu'on ne refait pas

- **La description matérielle des Click** : on reprend le format des **manifestes ClickID** de MikroElektronika (dérivé de Greybus), qui décrit déjà broches, bus et pilote. Une Click sans manifeste en reçoit un ici, dans le même format.
- **Les pilotes de capteurs** : on s'appuie sur les composants ESP-IDF d'[esp-idf-lib](https://github.com/esp-idf-lib) (MIT), qui couvrent déjà SHT4x, BME680, BMP280, VEML7700… On n'écrit un pilote que s'il n'existe nulle part, comme celui de l'écran SSD1351.

## Le principe

- **La carte hôte déclare son connecteur mikroBUS** (broches, bus, budget d'alimentation) dans sa propre déclaration, `boards/<carte>.json` du firmware.
- **Chaque Click a une déclaration, en YAML**, dans `clicks/<nom>.yaml` : son manifeste, et ce que **chaque firmware** en fait.
- **À la construction, la Click est croisée avec le connecteur.** Une broche absente, un bus non câblé ou un courant trop élevé, et elle est refusée.
- **Le firmware hôte ne contient aucun code propre à une Click.** Il expose ses données sous des noms, publie ce que la déclaration demande, et dessine ce qu'elle décrit.

## Usages déclarés

Une Click déclare son usage firmware par firmware. Un firmware absent de la déclaration ne propose pas la carte.

```yaml
id: sht40-click
manifest: manifests/sht40-click.mnfs
usages:
  openprofalux:
    publish: [temperature, humidity]
    period_s: 60
  openxtraflame:
    publish: [temperature, humidity]
    period_s: 60
    room_sensor: temperature   # sert aussi de sonde d'ambiance pour la consigne du poêle
```

Pour un capteur, l'usage est entièrement décrit : mesures, unités, nom dans Home Assistant, rythme. Une nouvelle Click capteur, c'est un fichier.

## Écrans décrits, comme les cartes de Home Assistant

Ce qu'affiche un écran se décrit en YAML, à la manière des tableaux de bord de Home Assistant : chaque élément a un `type` et se relie à une **donnée du firmware**, comme une carte HA se relie à une entité. Un moteur de dessin commun, ici, le dessine.

```yaml
screen: radio-live
items:
  - type: text
    text: "ISNO"
    at: [2, 1]
  - type: graph
    source: radio.433.rssi
    at: [0, 16]
    size: [96, 24]
    color: orange
    range: [-110, -30]
  - type: graph
    source: radio.868.rssi
    at: [0, 44]
    size: [96, 24]
    color: cyan
    range: [-110, -30]
  - type: text
    text: "{rx.last.band} {rx.last.protocol}"
    at: [2, 75]
  - type: text
    text: "{rx.last.button} {rx.last.rssi} dBm"
    at: [2, 85]
```

Chaque firmware publie son dictionnaire de données (`radio.868.rssi`, `rx.last.protocol`, `shutter.<nom>.position` pour OpenProfalux ; `stove.state`, `stove.room_temp`, `stove.power` pour OpenXtraflame). Les écrans se valident contre un schéma, et aucun code n'est exécuté.

## Premiers usages

| Carte Click | OpenProfalux | OpenXtraflame | OpenRFTest |
|---|---|---|---|
| OLED C (écran) | radio en direct, volet animé après un ordre | à venir : état du poêle, températures, puissance | à venir : réception seule, coupé par défaut |
| Capteurs I2C (premier : la Click VEML7700, MIKROE-3444) | à venir : mesures dans Home Assistant | à venir : idem, plus sonde d'ambiance | non prévu |

## Plus tard

La lecture de la puce ClickID, pour reconnaître une Click branchée sans réglage.

## Licence

MIT.
