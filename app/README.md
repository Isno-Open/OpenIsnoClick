# L'application OpenIsnoClick

Document de conception, 22/12/2026. **Rien n'est encore codé**, sauf la liste des capteurs (`drivers.json`).

## Le but

**Permettre à n'importe qui d'intégrer une carte Click et d'ouvrir la PR, sans écrire de YAML ni connaître le dépôt.** On choisit, on voit ce que ça donnera, on envoie. Capteur, écran ou autre : l'application n'est réservée à aucune sorte de Click. Affichée sur isno.fr, elle montre aussi ce qu'on peut brancher sur une carte ISNO.

## Ce qu'on peut y faire

| On veut | L'application | Le fichier de la PR |
|---|---|---|
| **Intégrer une Click qui ne l'est pas encore** | formulaire prérempli si elle est dans la liste, guidé sinon | `clicks/<id>.yaml` |
| **Se servir autrement d'une Click déjà intégrée** : une autre vue sur l'écran, une mesure qui sert à fermer les volets | on part de la Click et on choisit ce qu'elle fait | à définir avec les firmwares |
| **Combiner plusieurs Click** : un capteur et un écran | on les ajoute l'une après l'autre | à définir avec les firmwares |

La première ligne se construit d'abord : tout ce qu'il lui faut existe déjà. Les deux autres attendent que les firmwares sachent exécuter ces fichiers. La combinaison attend aussi le matériel : l'adaptateur ne porte qu'une Click aujourd'hui, donc l'application n'en propose qu'une.

## Intégrer une Click, pas à pas

| Étape | Ce que voit la personne | D'où viennent les données |
|---|---|---|
| 1. Choisir | les capteurs reconnus, à chercher par nom ou par référence (MIKROE-xxxx) | `app/drivers.json` |
| 2. Compléter | les mesures, déjà reconnues quand c'est possible ; la puce et le courant, à lire dans sa fiche | le pilote officiel, `schema/vocabulary.yaml` |
| 3. Voir | l'aperçu, qui suit chaque changement | la déclaration en cours |
| 4. Proposer | GitHub s'ouvre, le fichier déjà rempli | la déclaration en YAML |

Ensuite, la CI essaie la Click et affiche « Fusion OK ».

**Sa Click n'est pas dans la liste ?** La personne donne sa référence, et l'application dit où elle en est :

- **son pilote officiel rend des mesures, mais demande un réglage** : le formulaire montre ses fonctions, on choisit celle à appeler et ses paramètres (`args`) ;
- **il lui faut du code** (un écran, une Click dont le pilote ne rend pas de nombre) : l'application prépare la déclaration, dit ce qui manque et ouvre une demande avec tout ce qui est déjà rempli, pour que quelqu'un prenne la suite ;
- **son bus n'est pas encore pris en charge** (UART, analogique) : elle le dit tout de suite, au lieu de laisser remplir pour rien.

## L'aperçu

- **Un capteur** : une carte comme dans Home Assistant, avec le nom, l'icône, la valeur et l'unité. Un curseur par mesure fait varier la valeur. Ce sont des exemples, et la page le dit.
- **Un écran** : la dalle à sa taille réelle, agrandie, avec les vues décrites en YAML (radio en direct, volet). Le dessin vient du moteur du firmware, compilé pour le navigateur (WebAssembly) : ce qu'on voit est ce que la dalle affichera. Ce moteur existe et tourne sur PC (`tools/preview_screen.py`) ; reste à le compiler pour le navigateur.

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

L'outil essaie chaque pilote officiel comme le ferait la CI et ne garde que ceux qui passent : **168 capteurs** le 22/12 (114 en I2C, 54 en SPI). Le nom et la référence viennent de MikroE, l'adresse I2C de ce que le pilote envoie. Une Click absente de la liste s'intègre aussi, voir plus haut, ou à la main ([CONTRIBUTING.md](../CONTRIBUTING.md)).

## Ce que la CI de l'application vérifiera

- le YAML produit pour **chacun** des 168 capteurs est accepté par `tools/gen_click.py` ;
- l'adresse GitHub reste sous la longueur permise ;
- `drivers.json` correspond au commit de MikroE qu'il annonce.

## L'ordre

1. Intégrer un capteur de la liste : formulaire, aperçu Home Assistant, PR.
2. Intégrer une Click hors de la liste.
3. Les pages sur isno.fr, en français et en anglais.
4. Les écrans, dessinés par leur moteur, puis les autres usages et les combinaisons.

## À décider

1. **Le nom et l'adresse** : `/click` sur isno.fr, ou autre chose ? « Click » est une marque de MikroE : attendre leur réponse avant de le mettre en avant.
2. **Le lien vers la boutique** quand la carte y est vendue : proposé, oui.
