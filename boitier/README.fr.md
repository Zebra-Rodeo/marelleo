# Le boitier

[English](README.md) · **Français**

Trois pieces, PLA, imprimees sur une Bambu Lab A1.

| Fichier | Taille | Reglages |
|---|---|---|
| `marelleo-corps.stl` | 120 x 120 x 80 mm | face ouverte vers le haut, aucun support |
| `marelleo-base.stl` | 120 x 120 x 29 mm | a plat |
| `marelleo-molette.stl` | 24 x 24 x 13 mm | a plat, 100 % de remplissage |

Buse 0,4 mm, couches de 0,2 mm, trois parois, 15 % de remplissage.

Le cercle grave sur le dessus dit ou poser la figurine, parce que l'antenne du
lecteur NFC est juste dessous. Sa portee traverse sans difficulte 3 mm de PLA.

**Inserts en laiton M3**, pas de vis autoforeuses. Visser dans du plastique
imprime tient une fois ou deux, puis la matiere se fend le long des couches.
L'insert se pose sur le trou, on vient dessus avec la panne du fer a souder, le
laiton chauffe, fond le plastique autour de lui et s'y noie. En refroidissant,
on a un pas de vis metal pris dans la piece.

Le modele a ete dessine sur Fusion 360 en licence loisir, qui est gratuite.

## Les reprises

Deux scripts OpenSCAD reprennent les pieces a partir des STL d'origine, sans
repasser par Fusion. Les cotes qu'ils utilisent ont toutes ete relevees dans
le maillage ou mesurees au pied a coulisse sur les pieces produites, jamais
retrouvees de memoire.

**Les STL du tableau ci-dessus sont le resultat de ces scripts.** On les
regenere en place :

```sh
openscad --export-format binstl -o marelleo-corps.stl corps-reprise.scad
openscad --export-format binstl -o marelleo-base.stl  base-reprise.scad
```

Et les deux gabarits, qui ne sont pas versionnes parce qu'ils se jettent apres
usage :

```sh
openscad -D GABARIT="usb" --export-format binstl -o gabarit-usb.stl corps-reprise.scad
openscad -D GABARIT="nfc" --export-format binstl -o gabarit-nfc.stl corps-reprise.scad
```

> **Ces deux pieces n'ont pas encore ete imprimees en entier.** Les gabarits
> ont valide separement l'entraxe du lecteur et la decoupe de la prise, mais
> le corps complet sort d'ici sans avoir ete monte. Et la fixation du
> haut-parleur n'est pas reprise : c'est le dernier point ouvert.

**`base-reprise.scad` : les quatre trous du raft.** Ils faisaient 0,95 mm pour
des inserts M2,5 de 3,5 mm de diametre exterieur. L'insert devait deplacer
presque toute la matiere qu'il rencontrait, et elle remontait dans le pas de
vis. Perces a 3,2 mm, profondeur d'origine conservee, 6,5 mm pour un insert de
5 : le millimetre et demi du fond sert de reserve a la matiere repoussee.

**`corps-reprise.scad` : la prise USB-C et les plots du lecteur NFC.**

L'ouverture USB d'origine est un ovale de 9 x 3,5 mm taille pour laisser passer
une fiche. Une prise de panneau demande une decoupe cotee, 13,6 x 6,3 a coins
R1,3, et une epaisseur de paroi precise, celle que sa gorge pince. Au droit de
l'ancienne ouverture la paroi avait ete creusee a 1 mm, ailleurs elle fait
4 mm : le script comble la poche, ramene toute la surface du collet a
`EPAISSEUR`, et perce la decoupe.

La decoupe est elargie de 0,5 mm de chaque cote par rapport a la cote du
fabricant. Ce ne sont pas les flancs de la prise qui passent la, mais ses deux
clips lateraux, qui debordent : mesure faite sur le gabarit imprime.

Les deux plots du lecteur NFC, 12 x 12 x 3 mm, etaient pleins : aucun
avant-trou, d'ou la matiere qui part partout quand on y fond un insert. Ils
sont maintenant perces a 3,2 mm sur 4 mm de profondeur, 3 mm de plot plus
1 mm dans le plafond qui sert de reserve a la matiere repoussee.

Leur entraxe a ete corrige aussi. Le module mesure 43 x 41 mm et ses deux vis
sont a 7,5 mm de chacun des deux bords voisins, soit **28 x 26 mm** entre
centres. Le modele d'origine supposait 8,5 mm de retrait, donc 26 x 24 : un
millimetre de trop par cote. Ca se voit sur une boite deja montee, aux inserts
fondus vers l'exterieur des plots plutot qu'en leur centre. Le milieu du
module, lui, ne bouge pas : c'est lui qui place l'antenne sous le cercle
grave.

`INSERT_L` vaut 3 par defaut, ce qui laisse le module exactement ou il est. Un
insert de 5 mm depasse alors de 1 mm sous le plot et le module repose sur son
bord, ce qui est voulu : allonger les plots pour l'avaler entierement
eloignerait l'antenne de la figurine, et c'est la portee du lecteur qui paie.

`EPAISSEUR` et `INSERT_L` sont les deux chiffres a revoir selon les pieces que
tu as. L'epaisseur est a 2,0 mm, mesure faite : c'est la que la gorge de la
prise prend sur le gabarit imprime.

## Les gabarits

Des tranches du corps, meme epaisseur et meme sens d'impression. Dix minutes
de PLA pour savoir si une piece entre, au lieu de dix heures de boitier.

Celui du NFC porte les deux plots a leur entraxe. Il est pose **par un
demi-tour autour de X, pas par une symetrie**, et la nuance a coute un essai.
Dans la boite le module se visse par en dessous ; sur le gabarit il se pose
par au-dessus, donc retourne. Un demi-tour retourne le gabarit avec lui et les
deux se correspondent. Une symetrie, elle, produit l'image dans un miroir, que
le module ne peut rejoindre qu'en pivotant : les deux vis entrent, l'entraxe a
l'air juste, et la carte est de biais.
