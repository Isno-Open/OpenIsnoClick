# OpenIsnoClick : spécification

21/12/2026, mise à jour le 22/12. Les capteurs et les ordres sont codés, de la reconnaissance au téléchargement ; l'écran aussi, entièrement dans son pilote. Où ce texte et le code diffèrent, le code et le README disent vrai.

## 1. Le but

On branche une carte Click sur le connecteur mikroBUS d'une carte ISNO (la Super), on la choisit dans les réglages, et elle fonctionne dans le firmware qui tourne : ses mesures arrivent dans Home Assistant, son écran affiche ce qu'on a décrit. Sans écrire de code propre à la carte, sans nouvelle version du firmware pour une nouvelle Click.

Firmwares concernés : OpenProfalux (volets, portails), OpenXtraflame (poêles), OpenRFTest (banc radio, écran seulement, coupé par défaut).

## 2. Ce qui existe déjà, et ce qu'on en reprend

| Projet | Ce qu'on reprend | Ce qu'on écarte |
|---|---|---|
| **Zephyr** (devicetree, 44 « shields » mikroe) | La séparation en trois couches : connecteur de la carte hôte, assemblage de la Click, pilote de puce. Une Click n'a pas de code, elle référence des pilotes. L'OLED C Click y est déjà décrite valeur par valeur. Une unité imposée par canal de mesure. | L'outil lui-même (devicetree, Kconfig) : nos firmwares sont en ESP-IDF. |
| **ESPHome** | Tout valider à la construction, puis engendrer le code. Les dépendances déclarées. Le vocabulaire Home Assistant en liste fermée. L'idée de `SensorKind` : un nom qui fixe classe, unité et précision. | La lambda C++ dans le YAML (du code par carte), l'unité en texte libre, le firmware entièrement engendré. |
| **Home Assistant** | Le modèle d'entité (`device_class`, `state_class`, unité), la découverte MQTT par appareil, la forme des cartes de tableau de bord (un `type` fixe le rendu, seul le contenu varie). | Jinja (non embarquable) ; la tolérance aux unités hors classe (chez HA un avertissement, chez nous une erreur de construction). |
| **Tasmota** | Le descripteur d'écran déclaratif (uDisplay) ; la liaison déclarative widget vers valeur avec un format. | La détection par adresse I2C, ambiguë ; les numéros magiques des modèles GPIO ; la logique à l'exécution sans validation ; Berry. |
| **LVGL** | Sa liaison de données libre (`lv_subject`, observateurs) comme jonction entité vers élément d'écran. | Le moteur XML, retiré du dépôt libre en 9.5.0 (février 2026), désormais payant. |
| **ClickID / manifestes mikroBUS** | L'identification matérielle quand la Click porte la puce ; la description de l'état des broches. | Le manifeste comme source de vérité : il ne décrit aucune entité, seulement un pilote Linux. Projet peu actif. |
| **WLED** (usermods) | L'enregistrement d'un module sans liste centrale à modifier ; des réglages rangés sous le nom du module. | Ses données sans schéma ni type. |
| **OpenMQTTGateway** | Rien, sinon la découverte HA active par défaut. | Les entités recopiées dans un fichier central, 28 paramètres positionnels : l'anti-modèle de « une définition, un seul endroit ». |

Ce qui n'existe nulle part et qu'on écrit : un composant ESP-IDF qui **s'ajoute à un firmware existant**, croise la carte hôte et la Click, et branche les entités par correspondance.

## 3. Le modèle : tout est entité

### 3.1 Chaque firmware déclare ses entités

Dans son propre dépôt, un fichier `entities.yaml` validé par le schéma d'OpenIsnoClick :

- **ce qu'il expose** : `radio.868.rssi`, `rx.last.protocol`, `shutter.{id}.opening` pour OpenProfalux ; `stove.state`, `stove.room_temp`, `stove.power` pour OpenXtraflame ;
- **ce qu'il sait consommer** : une entrée typée, par exemple pour OpenXtraflame `room_temperature` (classe `temperature`) qui peut servir de sonde d'ambiance à la consigne ; pour OpenProfalux, plus tard, une luminosité (`illuminance`) pour fermer au soleil.

Cette déclaration est aussi la documentation du firmware : la boutique peut en tirer « compatible avec ».

### 3.2 Chaque Click déclare ses entités

Dans OpenIsnoClick, `clicks/<id>.yaml` :

- **l'assemblage matériel** : les puces (`compatible` du pilote, adresse I2C ou CS SPI), les broches par **nom mikroBUS** (`PWM`, `RST`, `INT`…), la tension, le courant, l'état initial des broches ;
- **les entités fournies** par un capteur : nom, classe, précision ;
- **les entités consommées** par un écran : aucune en propre, c'est l'écran YAML qui les désigne (§ 5).

```yaml
id: sht40-click
name: SHT40 Click
mpn: MIKROE-4496
chips:
  - { compatible: "sensirion,sht4x", bus: i2c, address: 0x44 }
power: { rail: 3v3, max_ma: 5 }
period_s: 60
provides:
  - { name: temperature, kind: number, class: temperature, precision: 1, label: { fr: Température, en: Temperature } }
  - { name: humidity, kind: number, class: humidity, precision: 0, label: { fr: Humidité, en: Humidity } }
```

### 3.3 Le branchement se fait par correspondance

- Une entité fournie par une Click **rejoint les entités du firmware** : elle part dans Home Assistant et peut s'afficher sur l'écran.
- Si le firmware déclare une **entrée de la même classe**, il la propose dans ses réglages : « Utiliser la température du SHT40 comme sonde d'ambiance ? ». Jamais de branchement d'office d'une entrée qui agit sur un appareil.
- Une Click et un firmware ne se connaissent pas. Une nouvelle Click marche dans tous les firmwares qui ont l'entrée correspondante ; un nouveau firmware profite de toutes les Click déclarées.

## 4. Le vocabulaire et les unités

- **Le vocabulaire est celui de Home Assistant** : `device_class`, `state_class`. Il vit **une seule fois**, dans `schema/vocabulary.yaml`, et un générateur en tire les énumérations C (firmwares) et TypeScript (interfaces). Aucune chaîne `"temperature"` écrite à la main.
- **Une unité canonique par classe, imposée** (comme les canaux de Zephyr) : `temperature` en °C, `humidity` en %, `pressure` en hPa, `illuminance` en lx, `carbon_dioxide` en ppm. Une Click qui déclarerait une autre unité est **refusée à la construction**, ou passe par un convertisseur unique déclaré. La correspondance se fait alors sur la classe seule, sans risque de mélanger °C et °F.
- La conversion d'affichage, si un utilisateur la veut, reste à Home Assistant.

## 5. Les écrans, en YAML comme les cartes de Home Assistant

Fait le 22/12 : le format, le générateur et le moteur. Le mode d'emploi est dans le [README](README.md). Les choix :

- **Peu de types**, chacun dessiné par une seule fonction. Seul le contenu varie, jamais la forme (règle « un composant »).
- **Pas de langage** : un format fixe, des `{entité}` dans les textes, deux conditions simples (`when`, `color_if`). Une condition de plus se discute ; une expression, non.
- **Validé à la construction**, puis engendré en tables C. Rien n'est interprété à l'exécution.
- **Notre moteur, pas LVGL** : il dessine par bandes, l'image entière n'est jamais en mémoire, et la Super n'a pas de PSRAM. Il fige d'abord les valeurs, puis dessine : toutes les bandes montrent le même instant. Pur, il tourne aussi sur PC (l'aperçu) et, plus tard, dans le navigateur.
- **Tout l'écran est dans son pilote** (décision d'Olivier, 23/12) : la puce, le moteur, les vues de chaque firmware et le choix de la vue (`screens/<firmware>/`). Un firmware n'a qu'une fonction, la valeur d'une entité. Avant, le moteur et les vues étaient dans chaque firmware, et corriger une vue demandait d'en sortir une version.
- **Les réglages d'un écran sont des entités qui se commandent**, comme un relais : déclarés une fois pour tous les écrans (`settings` de `schema/screen.yaml`), portés par le pilote, retenus par le boîtier. Les données affichées, elles, ne partent pas vers Home Assistant par l'écran : le firmware les publie déjà lui-même.
- **Des mots, pas des rangs** : le pilote compare « opening », jamais « 1 ». Un firmware qui ajoute un état ne décale rien.

## 6. Ce qui se passe au branchement

1. **À la construction** : le générateur lit `boards/<carte>.json` (le connecteur mikroBUS), les `clicks/*.yaml` et les écrans YAML, vérifie chaque Click contre le connecteur (broche présente, bus câblé, courant dans le budget, unité canonique) et engendre les tables C. Tous les pilotes déclarés sont compilés dans l'image.
2. **Dans l'interface** : « Carte sur le mikroBUS : aucune / OLED C / SHT40 / … », la liste venant des Click compatibles avec la carte. Plus tard, la puce ClickID la reconnaît seule ; jamais de détection par adresse I2C.
3. **Au démarrage** : le composant initialise la Click choisie, la lit au rythme déclaré, publie ses entités.
4. **Vers Home Assistant** : découverte MQTT par appareil ; la Click apparaît comme sous-appareil du boîtier, ses entités comme composants. Une Click retirée est effacée.

## 7. Les pilotes

- **On prend les pilotes officiels de MikroE** (décision d'Olivier, 22/12), non modifiés, à un commit précis donné par la déclaration (`driver`). Le 22/12, leur dépôt compte 2036 pilotes, qui passent tous par une centaine de fonctions de mikroSDK ; notre passerelle en fournit l'I2C, le SPI, les broches et les attentes. Elle retient aussi les erreurs du bus, que beaucoup de ces pilotes ignorent.
- **On relit quand même chaque pilote contre la fiche de la puce.** Celui de l'Ambient 6 part d'une ancienne résolution (14 % de moins que la note Vishay de 2025) et ne règle pas sa sensibilité : notre colle lit ses pas bruts et fait le calcul.
- **Une Click = un fichier YAML** (décision d'Olivier, 22/12) : `driver.read` nomme les fonctions officielles à appeler, la colle et l'essai sont engendrés, et la CI rend un seul verdict, « Fusion OK ». Mesuré le 22/12 sur les 357 pilotes officiels I2C ou SPI qui rendent des mesures sans autre réglage : 114 lisent ainsi une puce simulée, 55 de plus compilent mais refusent ses réponses. Une colle écrite à la main reste possible (écrans, Ambient 6).
- On écrit un pilote seulement s'il n'existe nulle part (l'écran SSD1351, déjà écrit dans OpenProfalux, qui déménage ici).
- Chaque pilote déclare ses entités **avec lui**, une seule fois ; découverte HA, écran, journal et interface en sont tirés.

## 7 bis. Livraison des pilotes : des plugins chargés à la demande, depuis le catalogue du hub

Décision d'Olivier, 21/12 : on n'embarque pas tous les pilotes dans le firmware, et on ne fait pas une image par combinaison carte + Click. Le pilote d'une Click est un **plugin**, chargé quand on la choisit (ou quand ClickID la reconnaît).

- **Le format** : un module compilé à part, **exécuté depuis la flash**, à une adresse fixe, sans être recopié en mémoire vive. Ses variables vont dans 2 Ko réservés d'avance, à adresse fixe, en mémoire RTC lente : les pilotes officiels qui en ont passent donc tels quels. Il n'appelle le firmware que par une table de fonctions versionnée. Essayé le 22/12 dans l'émulateur de l'ESP32-S3 : code, constantes, calcul et rappels du firmware fonctionnent, y compris après une écriture en flash. Pas encore sur une vraie carte.
  Écarté : `elf_loader` d'Espressif, prévu d'abord. Sans PSRAM, il met le code en mémoire vive, qui manque déjà, et oblige à couper la protection mémoire (`ESP_SYSTEM_MEMPROT`).
- **La distribution** : les releases de ce dépôt, avec un `catalog.json` (la Click, la version, le contrat, la puce, l'empreinte, la source). Le hub pourra l'afficher plus tard.
- **La confiance** (décision d'Olivier, 22/12) : n'importe qui peut écrire un pilote. Ce qui l'autorise, c'est d'être dans ce dépôt, **par une PR relue et fusionnée**. Après la fusion, et seulement là, la CI de `main` le compile depuis les sources, le **signe** et le publie. Un binaire apporté par un contributeur n'est jamais publié, et une PR n'a pas accès à la clef.
- **Le contrôle** : le firmware porte la clef publique et refuse un plugin non signé, modifié, ou prévu pour une autre puce. La signature veut dire « relu et fusionné ici », pas « écrit par ISNO ».
- **La compatibilité** : chaque firmware expose une **interface de plugin versionnée** (les fonctions qu'un plugin peut appeler : bus, publication d'entités, journal) ; le catalogue ne propose que les plugins compatibles avec la version installée.
- **L'expérience** : « Carte sur le mikroBUS : RJ45 » → le boîtier télécharge le plugin depuis le hub, le vérifie, le charge, et la carte fonctionne. Sans réinstaller le firmware.
- **Détection automatique, seulement pour une Click connue** (déclarée dans OpenIsnoClick), jamais devinée :
  1. ClickID si la carte porte la puce d'identification ;
  2. sinon la **signature** déclarée de chaque Click connue : bus, adresse, registre d'identification et valeur attendue (par exemple le registre de version de la W5500, ou l'identifiant 0x60 d'un BME280), lus **en lecture seule** au démarrage ; jamais l'adresse I2C seule, que plusieurs puces partagent ;
  3. sinon le choix manuel.

  Une Click reconnue : le boîtier télécharge son plugin depuis le catalogue du hub, vérifie sa signature et le charge ; un pilote qui change le fonctionnement (l'Ethernet coupe le Wi-Fi) demande une confirmation d'un clic. Une carte présente mais **inconnue** est signalée comme telle (« carte non reconnue »), avec un renvoi vers la façon de la déclarer : rien n'est chargé.
- **Pas d'étape intermédiaire** (décision d'Olivier, 22/12) : aucun pilote dans l'image, ni capteur, ni écran. L'écran OLED C devient un plugin lui aussi. Premier essai visé le jeudi 24/12.

## 8. Organisation

- Dépôt public `Isno-Open/OpenIsnoClick`, licence MIT, intégré en sous-module par chaque firmware (comme `isno-ui`).
- Il est **propriétaire** du schéma d'entités, du vocabulaire, des déclarations de Click, du moteur d'écran et du générateur. Les firmwares ne recopient rien.
- La CI refuse : une Click invalide, une unité non canonique, un écran qui désigne une entité inexistante, une divergence du vocabulaire. Chaque contrôle a son témoin de mutation.

## 9. Ordre de travail proposé

Le plus simple d'abord (décision d'Olivier, 21/12) : capteurs et Ethernet n'ont besoin que d'une déclaration et d'un pilote qui existe déjà ; l'écran demande un moteur de dessin et des descriptions, il vient en dernier.

1. Le schéma d'entités, le vocabulaire et le générateur ; `entities.yaml` d'OpenProfalux et d'OpenXtraflame.
2. **Ethernet par une Click RJ45** (pilote `esp_eth` d'ESP-IDF, puce SPI) : la Super passe sur le câble, le Wi-Fi s'efface. Annoncé « bientôt » sur la page de la Super le 21/12.
3. Le premier capteur I2C (SHT40, pilote esp-idf-lib) et la découverte HA.
4. OpenXtraflame (sonde d'ambiance).
5. Le déménagement de l'écran OLED C (pilote SSD1351, moteur par bandes) depuis OpenProfalux, les écrans actuels réécrits en YAML, puis la vue de réception d'OpenRFTest (coupée par défaut).
6. ClickID.

## 10. Questions ouvertes

1. **Tranché le 21/12 : des plugins chargés à la demande depuis le catalogue du hub (§ 7 bis).** Ancienne question, gardée pour mémoire : tous les pilotes dans l'image, sélection dans les réglages. Un pilote de capteur pèse 2 à 6 Ko, vingt capteurs environ 100 Ko. **Prérequis** : l'image d'OpenProfalux fait 1,38 Mo pour une partition d'application de 1,5 Mo, parce que la Super est construite avec la table 4 Mo commune (`partitions.csv`) au lieu de sa table 8 Mo déclarée (`isno-8mb.csv`, ignorée par `gen_board.py`). Passer la Super sur sa table 8 Mo, en vérifiant comment le launcher réécrit la table sur une carte déjà en service, avant d'ajouter des pilotes.
2. **Tranché le 22/12 : notre moteur par bandes**, pas LVGL (§ 5).
3. **Entités d'action.** Fait le 22/12 dans un sens : une Click reçoit des ordres (relais, lumière, niveau), par `driver.write`. Mesuré le même jour sur les pilotes officiels sans UART, analogique ni 1-Wire dont une commande se reconnaît à son nom (498) : 326 passent l'essai commun avec un seul YAML. C'est un maximum : l'essai dit que l'ordre passe, pas qu'il est utile. Reste l'autre sens, un bouton sur une Click qui commande un volet.
4. **Plusieurs fournisseurs de la même classe** (deux températures) : règle de choix déclarée, ou choix obligatoire dans les réglages ? Proposé : choix dans les réglages, jamais deviné.
5. **Licences** : le vocabulaire HA et les descriptions Zephyr sont sous Apache 2.0, nos firmwares en GPL-3.0 ou MIT : vérifier qu'on peut reprendre la liste des classes (des faits, a priori sans problème) et s'inspirer des descriptions.
6. **Tranché le 22/12 : tout ce qu'on écrit à la main est en YAML** (Click, entités, écrans), validé par des schémas JSON. Seules les cartes (`boards/*.json`) gardent leur format, partagé avec le launcher.
