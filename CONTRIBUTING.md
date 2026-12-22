# Ajouter une Click

**Un fichier, une PR.** *Pull requests in English are welcome.*

1. Ajoutez `clicks/<nom>-click.yaml`, sur le modèle ci-dessous.
2. Ouvrez la PR. La CI vérifie la déclaration, engendre le code, compile le pilote officiel de MikroE et l'essaie, sur PC puis dans l'émulateur de l'ESP32-S3.
3. Le contrôle **Fusion OK** est vert : on fusionne, et le pilote est signé et publié tout seul.

```yaml
id: exemple-click                # le nom du fichier
name: Exemple Click
mpn: MIKROE-0000
driver:                          # le pilote officiel, à un commit exact de mikrosdk_click_v2
  version: 1.0.0
  repo: MikroElektronika/mikrosdk_click_v2
  path: clicks/exemple/lib_exemple
  commit: 5ba6a0493bebab00f9ec135eca3d885e6af70438
  read:                          # ses fonctions à appeler, et les mesures qu'elles rendent, dans l'ordre
    - { call: exemple_get_data, gives: [temperature, humidity] }
chips:
  - { compatible: "fabricant,puce", bus: i2c, address: 0x44 }
power: { rail: 3v3, max_ma: 5 }  # d'après la fiche de la puce
period_s: 60
provides:
  - { name: temperature, kind: number, class: temperature, precision: 1, label: { fr: Température, en: Temperature } }
  - { name: humidity, kind: number, class: humidity, precision: 0, label: { fr: Humidité, en: Humidity } }
```

Selon le pilote, `read` prend aussi `args` (les paramètres entre le contexte et les résultats) et `scale` (pour passer à l'unité imposée, comme les hPa pour une pression).

**Une carte qui commande** (relais, lumière, sortie) remplace `read` par `write`, ou a les deux. Ses entités sont des `switch` (marche, arrêt), des `light` ou des `level` (0 à 100 %) :

```yaml
driver:
  # version, repo, path, commit : comme plus haut
  write:
    - sets: relay_1                          # marche et arrêt : deux appels
      on:  { call: relay_set_state, args: [RELAY_NUM_1, RELAY_STATE_ON] }
      off: { call: relay_set_state, args: [RELAY_NUM_1, RELAY_STATE_OFF] }
    - { sets: lamp, level: { call: exemple_set_duty_cycle, args: [VALUE] }, max: 1 }   # VALUE va de 0 à max
chips:
  - { compatible: "fabricant,puce", bus: pins }   # pins : pas de bus, seulement les broches ci-dessous
pins:
  pwm: { role: relay_1, initial: low }
provides:
  - { name: relay_1, kind: switch, label: { fr: Relais 1, en: Relay 1 } }
  - { name: lamp, kind: light, label: { fr: Lampe, en: Lamp } }
```

Tout s'éteint au démarrage et à l'arrêt, et la CI le vérifie. Une carte qui commande quelque chose se choisit toujours à la main : elle n'a pas de `signature`. Vérifiez sur une vraie carte que « marche » allume bien : la CI voit que les deux ordres diffèrent, pas lequel ferme le contact.

**Ce que la CI ne voit pas** : elle n'a pas la carte. Elle vérifie que le pilote parle à la bonne adresse, se tait quand la carte manque et ne bloque rien, pas que la mesure est juste. Après un essai réel, ajoutez `tested_on: "votre carte"` ; sans lui, la publication écrit « pas encore essayé sur une vraie carte ».

**Mettre à jour un pilote** : changez `commit` et montez `version`.

**Cas particuliers** : un écran, ou un capteur dont le pilote officiel ne suffit pas, apporte sa propre colle `clicks/<id>.c`, avec `test/plugin/<id>.c` et `test/plugin/<id>.mutations.sh`. Modèles : `oled-c-click` et `ambient6-click`. L'UART, l'analogique, le 1-Wire et les Click à plusieurs puces ne sont pas encore pris en charge.
