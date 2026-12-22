# Ajouter une Click

Une PR par Click. Elle n'ajoute que les fichiers de cette Click ; les scripts et la CI la trouvent seuls. *Pull requests in English are welcome.*

## Les fichiers

| Fichier | Contenu |
|---|---|
| `clicks/<id>.yaml` | la déclaration : puce, bus, broches, alimentation, mesures, pilote officiel et son commit |
| `clicks/<id>.c` | la colle : ce qui relie le pilote officiel de MikroE à notre contrat (`plugin/oic_plugin.h`) |
| `test/plugin/<id>.c` | l'essai, avec une puce simulée d'après sa fiche technique |
| `test/plugin/<id>.mutations.sh` | des erreurs mises exprès dans le pilote, que l'essai doit voir |

`<id>` finit par `-click`. L'émulateur lance l'essai deux fois : il remet sa puce simulée à zéro au début. Modèles à suivre : `ambient6-click` pour un capteur I2C, `oled-c-click` pour un écran SPI.

## Le pilote

On reprend le pilote officiel de [mikrosdk_click_v2](https://github.com/MikroElektronika/mikrosdk_click_v2), **sans le modifier ni le recopier** : `driver` donne son dossier et son commit exact. Ce qui lui manque s'écrit dans la colle. Relisez-le contre la fiche de la puce : celui de l'Ambient 6 donnait 14 % de moins que la note du fabricant.

La passerelle (`plugin/mikrosdk/`) fournit l'I2C, le SPI, les broches et les attentes, pas encore l'UART ni les entrées analogiques. Une seule puce par Click pour l'instant.

`tested_on` nomme la vraie carte où le pilote a été essayé. Sans essai réel, on ne le met pas, et la publication l'écrit.

## Vérifier chez soi

```bash
python3 tools/gen_click.py check     # la déclaration
test/plugin/run.sh                   # l'essai et ses mutations (compilateur C du poste)
docker run --rm -v "$PWD:/w" -w /w espressif/idf:v6.1 test/emulator/run.sh /tmp/emulator   # le pilote compilé, dans l'émulateur
```

## Ensuite

1. La CI vérifie la déclaration, lance l'essai et ses mutations, compile le pilote pour l'ESP32-S3 et relance l'essai dans l'émulateur.
2. Quelqu'un du projet relit la PR et la fusionne.
3. La CI de `main` recompile, signe et publie le pilote. Un binaire apporté dans une PR n'est jamais publié.

Pour mettre à jour un pilote, changez `commit` **et** montez `version` : la CI refuse une image qui change sans changer de numéro.
