# L'application « Ajouter une Click »

Document de conception, 22/12/2026. **Rien n'est encore codé**, sauf la liste des capteurs (`drivers.json`).

## Le but

On choisit sa carte Click, on voit ce qu'elle donnera, on clique : la PR est prête. Sans écrire de YAML, sans connaître le dépôt. Affichée sur isno.fr, elle montre ce qu'on peut brancher sur une carte ISNO.

## Le parcours

| Étape | Ce que voit la personne | D'où viennent les données |
|---|---|---|
| 1. Choisir | les capteurs reconnus, à chercher par nom ou par référence (MIKROE-xxxx) | `app/drivers.json` |
| 2. Compléter | les mesures, déjà reconnues quand c'est possible ; la puce et le courant, à lire dans sa fiche | le pilote officiel, `schema/vocabulary.yaml` |
| 3. Voir | l'aperçu, qui suit chaque changement | la déclaration en cours |
| 4. Proposer | GitHub s'ouvre, le fichier déjà rempli | la déclaration en YAML |

Ensuite, la CI essaie la Click et affiche « Fusion OK ».

## L'aperçu

- **Un capteur** : une carte comme dans Home Assistant, avec le nom, l'icône, la valeur et l'unité. Un curseur par mesure fait varier la valeur. Ce sont des exemples, et la page le dit.
- **Un écran** : la dalle à sa taille réelle, agrandie, avec les vues décrites en YAML (radio en direct, volet). Le dessin vient du moteur du firmware, compilé pour le navigateur (WebAssembly) : ce qu'on voit est ce que la dalle affichera. **Ce moteur n'existe pas encore**, il se fait avec l'écran de la Super.

## Comment c'est fait

- **Le code est ici**, dans `app/`, sous la même licence que le dépôt : des composants Astro et du TypeScript. isno.fr prend ce dépôt en sous-module et affiche les composants ; rien n'est recopié.
- **Rendu par le serveur (SSR)** : la liste et une page par Click arrivent complètes, lisibles sans JavaScript et par les moteurs de recherche. Le navigateur n'anime que le formulaire et l'aperçu.
- **Les pages** : `/click` (la liste, les Click publiées en premier), `/click/<nom>` (une Click : ses mesures, son aperçu, ou le formulaire si personne ne l'a encore ajoutée). Même chose en anglais. Seules les pages des Click publiées sont proposées aux moteurs de recherche : 168 formulaires vides n'apprennent rien à personne.
- **La PR** passe par la page « nouveau fichier » de GitHub, que l'adresse remplit d'avance. La personne garde son compte, GitHub copie le dépôt pour elle, et nous ne stockons ni jeton ni mot de passe.
- **Une seule vérité** : les types viennent des schémas de `schema/`, les classes et les unités de `schema/vocabulary.yaml`.

## La liste des capteurs

`drivers.json` est engendré, jamais modifié à la main :

```bash
python3 tools/index_drivers.py <copie de mikrosdk_click_v2>
```

L'outil essaie chaque pilote officiel comme le ferait la CI et ne garde que ceux qui passent : **168 capteurs** le 22/12 (114 en I2C, 54 en SPI). Le nom et la référence viennent de MikroE, l'adresse I2C de ce que le pilote envoie. Un capteur absent peut toujours s'ajouter à la main, voir [CONTRIBUTING.md](../CONTRIBUTING.md).

## Ce que la CI de l'application vérifiera

- le YAML produit pour **chacun** des 168 capteurs est accepté par `tools/gen_click.py` ;
- l'adresse GitHub reste sous la longueur permise ;
- `drivers.json` correspond au commit de MikroE qu'il annonce.

## L'ordre

1. Les capteurs : liste, formulaire, aperçu Home Assistant, PR.
2. Les pages sur isno.fr, en français et en anglais.
3. L'aperçu des écrans, quand le moteur existe.

## À décider

1. **Le nom et l'adresse** : `/click` sur isno.fr, ou autre chose ? « Click » est une marque de MikroE : attendre leur réponse avant de le mettre en avant.
2. **Le lien vers la boutique** quand la carte y est vendue : proposé, oui.
