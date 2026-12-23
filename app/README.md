# L'application OpenIsnoClick

**Choisir une carte Click, voir ce qu'elle donnera dans Home Assistant, et proposer son fichier sans connaître le dépôt.** Même chose pour une vue d'écran, à la souris. À l'essai, pas encore publiée.

## Cinq pages, cinq composants (et deux petits : `ClickPhoto.astro`, l'image d'une carte, `ClickShop.astro`, le lien vers la boutique)

| Composant | Ce qu'on y fait | Ce qui part vers GitHub |
|---|---|---|
| `ClickList.astro` | chercher parmi les cartes prises en charge (lues dans `clicks/`) | rien |
| `ClickCard.astro` | une carte : ce qu'elle donne, son écran à essayer | rien |
| `ClickMount.astro` | monter une carte sur l'ISNO Super, debout ou à plat | rien |
| `ClickAdd.astro` | choisir parmi toutes les cartes de MikroE, compléter, proposer | `clicks/<id>.yaml`, ou une demande si la page ne sait pas préparer le fichier |
| `ClickScreen.astro` | dessiner une vue de l'OLED C, à la souris ou dans le texte | `screens/<firmware>/<vue>.yaml` |

Les photos des cartes ne sont pas dans ce dépôt : c'est au site d'en avoir le droit, et de donner leur adresse (`src/lib/photos.ts`), et le dessin de la carte remplace celles qui manquent.

Un site Astro prend ce dépôt en sous-module et pose ces composants dans ses pages : il apporte l'en-tête, le pied, les couleurs et les adresses. Rien n'est recopié. Les pages avec l'écran ont besoin de `'wasm-unsafe-eval'` dans leur `script-src`.

**Rien ne part d'ici** : GitHub s'ouvre avec le fichier déjà rempli, sur le compte de la personne. Nous ne stockons ni jeton ni mot de passe. Quand le fichier est trop long pour une adresse, ou qu'il existe déjà, il passe par le presse-papiers.

## Ce qui tient l'ensemble

- **« Prête » veut dire acceptée.** La page applique les schémas de `schema/` et les règles de `tools/gen_screen.py`. `test/verdicts.py` abîme les vues de plus de mille façons, et la page doit rendre le même verdict que l'outil. Elle refuse en plus quelques écritures ambiguës, jamais l'inverse.
- **L'écran est le vrai.** Le moteur du pilote (`plugin/display`) est compilé en WebAssembly ; un essai compare ses points à ceux du pilote entier.
- **Le texte fait foi.** Un geste à la souris réécrit le champ touché et rien d'autre (`src/lib/edit.ts`). Dans quelques écritures rares (tout le fichier entre accolades, une liste `[ ]` sur plusieurs lignes qu'on allonge), la liste entière est réécrite et ses commentaires partent.

## Construire et essayer

```bash
python3 tools/gen_app.py     # couleurs, icônes, données et vues : src/generated/kit.json
app/wasm/build.sh            # le programme de l'écran (Docker) : src/generated/screen.wasm
cd app && npm ci && npm run types && npm test
```

## Les catalogues

Engendrés, jamais modifiés à la main, dans cet ordre, les trois premiers depuis la même version de MikroE :

```bash
python3 tools/index_drivers.py <copie de mikrosdk_click_v2>   # drivers.json : les capteurs dont un seul fichier suffit
python3 tools/index_cards.py <copie de mikrosdk_click_v2>     # cards.json : les 1 887 cartes, leur liaison et leur sorte
python3 tools/index_relays.py <copie de mikrosdk_click_v2>    # relays.json : les cartes à relais, et leurs commandes
python3 tools/index_chips.py                                # chips.json : la puce de ces cartes, d'après TME (jeton d'API)
```

`index_drivers.py` et `index_relays.py` essaient chaque pilote officiel comme le ferait la CI et ne gardent que ceux qui passent. Pour un relais, l'essai voit que « marche » et « arrêt » diffèrent, pas lequel ferme le contact : la page demande de le vérifier. `chips.json` est une proposition : la page demande de la vérifier, et le fichier proposé le dit. La sorte d'une carte est déduite de son nom : elle sert à chercher, elle peut se tromper.

## Ce qui n'y est pas encore

- le formulaire des lampes, des moteurs et des sorties réglables : elles s'écrivent à la main, voir [CONTRIBUTING.md](../CONTRIBUTING.md) ;
- l'allemand, l'anglais et l'italien ;
- se servir autrement d'une Click déjà intégrée, et en combiner plusieurs : à définir avec les firmwares.
