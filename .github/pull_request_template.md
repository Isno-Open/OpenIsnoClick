<!-- Une PR = une Click. Guide : CONTRIBUTING.md. Français ou anglais. / One PR = one Click. French or English. -->

## La Click / The Click

- Nom et référence / Name and part number (MIKROE-xxxx) :
- Page du produit / Product page :
- Fiche technique de la puce / Chip datasheet (titre, révision / title, revision) :
- Pilote officiel / Official driver (dossier dans / folder in `mikrosdk_click_v2`) :

## Essai réel / Real hardware test

<!-- « Pas encore essayée » est une réponse acceptée : ne mettez pas `tested_on`, la publication le dira. -->
<!-- "Not tested yet" is a valid answer: leave out `tested_on`, the release will say so. -->

- [ ] Essayée sur une vraie carte / Tested on real hardware
- Carte hôte et valeurs lues / Host board and readings :

## À vérifier / Checklist

- [ ] Le pilote officiel est repris sans modification, à un commit précis / The official driver is used unmodified, at an exact commit
- [ ] Je l'ai relu contre la fiche de la puce (formules, unités, délais) ; écarts notés dans le `.c` / I checked it against the datasheet (formulas, units, delays); differences are noted in the `.c`
- [ ] L'alimentation (3,3 V ou 5 V) vient de la fiche ; `max_ma` dit s'il est relevé ou choisi / The supply rail comes from the datasheet; `max_ma` says whether it is measured or chosen
- [ ] La signature lit un registre d'identité ; sans registre d'identité, pas de signature / The signature reads an ID register; no ID register, no signature
- [ ] L'essai simule la puce d'après sa fiche, panne du bus comprise / The test simulates the chip from its datasheet, including a bus failure
- [ ] Aucun binaire dans la PR / No binary in the PR
