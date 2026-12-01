// Le corps, repris : la prise USB-C de panneau, et les plots du lecteur NFC.
//
// L'ouverture d'origine est un ovale de 9 x 3,5 mm, taille pour laisser passer
// une fiche. Une prise de panneau demande autre chose : une decoupe cotee par
// le fabricant, et surtout une epaisseur de paroi precise, celle que sa gorge
// vient pincer. Au droit de l'ancienne ouverture la paroi avait ete creusee a
// 1 mm, trop mince pour tenir quoi que ce soit ; ailleurs elle fait 4 mm, trop
// epais pour que les clips atteignent le fond.
//
// Ce fichier remet donc la paroi a une epaisseur choisie sur la surface que
// couvre le collet, et y perce la decoupe du fabricant.
//
//   openscad -o marelleo-corps-usb.stl corps-prise-usb.scad
//
// EPAISSEUR est le seul chiffre a revoir : c'est la largeur de la gorge de la
// prise, a mesurer au pied a coulisse sur la piece recue. La fiche produit ne
// la donne pas clairement.

// 2,0, et c'est verifie : la gorge de la prise prend sur le gabarit imprime a
// cette epaisseur. On a essaye 1,8, qui tenait moins bien. Ne pas redescendre
// en pensant gagner quelque chose, le raisonnement sur les perimetres du
// trancheur dit le contraire de ce que fait la piece.
EPAISSEUR = 2.0;      // paroi au droit de la gorge

DECOUPE_L = 13.6;     // decoupe cotee par le fabricant, coins R1,3
DECOUPE_H = 6.3;
DECOUPE_R = 1.3;

// Deux jeux, et non un seul. En hauteur, 0,3 mm suffit : le PLA imprime se
// retracte et une decoupe nue serre. En largeur il faut davantage, parce que
// ce ne sont pas les cotes du corps de la prise qui passent la, mais ses deux
// clips lateraux, qui debordent. Mesure sur le gabarit imprime : 0,5 mm de
// plus de chaque cote.
JEU_L = 0.3 + 2 * 0.5;
JEU_H = 0.3;

// Centre de l'ouverture. Releve sur le maillage : l'ancienne fenetre est
// centree sur x = 230, et montee a z = 7 pour que le collet de 10,3 mm de haut
// tombe entierement sur la paroi, sans mordre sur le bas du corps.
CX = 230;
CZ = 7.0;

Y_EXT = 120;          // face exterieure de la paroi arriere

PANNEAU_L = 21;       // surface ramenee a l'epaisseur voulue, un peu plus
PANNEAU_H = 12;       // grande que le collet de 16,7 x 10,3

// 21 et non 19 : la decoupe elargie pour les clips ne laissait plus que 2 mm
// de matiere de chaque cote, en 2 mm d'epaisseur. On elargit le panneau
// d'autant, ce qui ne coute rien : l'ancienne poche fait deja 27 mm de large,
// donc tout ce qui reste en dessous etait creux de toute facon.

// L'ancienne poche, relevee sur le maillage : 24 x 9 mm ramenes a 1 mm. Elle
// deborde du nouveau panneau, et ce qui depasse resterait a 1 mm, une bande
// fragile juste a cote de la prise. On la comble entierement.
POCHE_X = [216, 243];
POCHE_Z = [0, 9.5];

// Prisme a coins arrondis, couche le long de Y.
module prisme_arrondi(l, h, r, prof) {
  hull()
    for (sx = [-1, 1]) for (sz = [-1, 1])
      translate([sx * (l / 2 - r), 0, sz * (h / 2 - r)])
        rotate([-90, 0, 0])
          cylinder(h = prof, r = r, $fn = 64);
}

module corps_repris() {
  difference() {
    union() {
      import("marelleo-corps.stl", convexity = 10);
      // Combler la poche d'origine, et la surface du collet, a l'epaisseur voulue.
      translate([POCHE_X[0], Y_EXT - EPAISSEUR, POCHE_Z[0]])
        cube([POCHE_X[1] - POCHE_X[0], EPAISSEUR, POCHE_Z[1] - POCHE_Z[0]]);
      translate([CX - PANNEAU_L / 2, Y_EXT - EPAISSEUR, CZ - PANNEAU_H / 2])
        cube([PANNEAU_L, EPAISSEUR, PANNEAU_H]);
      plots_nfc();     // allonges si l'insert choisi est plus long que 3 mm
    }

    // Degager l'interieur pour que la paroi fasse exactement EPAISSEUR sur toute
    // la surface du collet. Six millimetres suffisent : au-dela c'est deja creux,
    // et creuser plus loin risquerait de manger une nervure qu'on ne voit pas.
    translate([CX - PANNEAU_L / 2, Y_EXT - 6, CZ - PANNEAU_H / 2])
      cube([PANNEAU_L, 6 - EPAISSEUR, PANNEAU_H]);

    // La decoupe, traversante.
    translate([CX, Y_EXT - 20, CZ])
      prisme_arrondi(DECOUPE_L + JEU_L, DECOUPE_H + JEU_H, DECOUPE_R, 25);

    percages_nfc();
  }
}

// Les gabarits sont des tranches du corps repris : meme epaisseur, memes cotes,
// meme sens d'impression. Dix minutes de PLA pour verifier une piece avant d'en
// lancer dix heures.
//
//   openscad -D GABARIT=\"usb\" --export-format binstl -o gabarit-usb.stl corps-reprise.scad
//   openscad -D GABARIT=\"nfc\" --export-format binstl -o gabarit-nfc.stl corps-reprise.scad
//
// Celui du NFC porte les deux plots a leur entraxe exact : on y presente le
// module, et on sait si les trous tombent en face avant d'imprimer le boitier.
GABARIT = "";

// --- les plots du lecteur NFC
//
// Releves dans le maillage : deux paves de 12 x 12 mm qui pendent du plafond,
// hauts de 3 mm, et **pleins**. Aucun avant-trou, d'ou la matiere qui part
// partout quand on y fond un insert, et 3 mm de prise pour un insert qui en
// fait 5.
//
// On perce donc, et on allonge le plot juste ce qu'il faut pour que l'insert
// tienne entier dedans. Attention : allonger le plot descend le module
// d'autant, donc eloigne l'antenne de la figurine. Avec INSERT_L = 3 on garde
// la geometrie d'aujourd'hui, celle dont on sait qu'elle lit a travers les
// 4 mm du plafond. Avec 5, le module descend de 3,5 mm et il faut verifier la
// portee avant de refermer.
INSERT_L  = 3;                       // longueur de l'insert choisi
INSERT_D  = 3.5;                     // diametre exterieur
PERCAGE_D = INSERT_D - 0.3;          // un peu plus petit : le laiton s'y ancre

// Entraxe recalcule sur le module mesure au pied a coulisse, et non plus
// releve sur le maillage d'origine. Circuit de 43 x 41, trous de 3 mm dont le
// centre est a 7,5 mm de chacun des deux bords voisins :
//
//   43 - 2 x 7,5 = 28     41 - 2 x 7,5 = 26
//
// Le modele d'origine avait suppose 8,5 mm de retrait, d'ou 26 x 24, soit
// 1 mm de trop par cote. C'est pour cela que les inserts fondus a la main
// tombent vers l'exterieur des plots plutot qu'en leur centre.
//
// On garde le milieu du module exactement ou il etait, en (210, 60) : c'est
// lui qui place l'antenne sous le cercle grave, et il n'y a aucune raison de
// le deplacer. Seul l'ecart entre les deux plots change.
PLOTS_NFC = [[210 - 14, 60 - 13], [210 + 14, 60 + 13]];
PLOT_Z    = 73;                      // dessous des plots d'origine
PLAFOND_Z = 76;                      // dessous du plafond
PERCAGE_P = INSERT_L + 1;            // la reserve recoit la matiere repoussee
// Le percage a le droit de mordre 1,5 mm dans le plafond, qui en fait 4 : au
// dela on allonge le plot plutot que d'amincir la zone ou la figurine se pose.
PLOT_H    = max(3, PERCAGE_P - 1.5);

module plots_nfc() {
  for (p = PLOTS_NFC)
    translate([p[0] - 6, p[1] - 6, PLAFOND_Z - PLOT_H])
      cube([12, 12, PLOT_H]);
}

module percages_nfc() {
  for (p = PLOTS_NFC)
    translate([p[0], p[1], PLAFOND_Z - PLOT_H - 0.1])
      cylinder(h = PERCAGE_P + 0.1, d = PERCAGE_D, $fn = 48);
}

if (GABARIT == "usb")
  intersection() {
    corps_repris();
    translate([CX - 17, Y_EXT - 7, CZ - 11]) cube([34, 8, 22]);
  }
else if (GABARIT == "nfc")
  // Pose a plat, les plots vers le haut. C'est un demi-tour autour de X, le
  // geste qu'on ferait avec la piece dans la main, et surtout PAS une
  // symetrie.
  //
  // La difference n'est pas academique. Sur le corps, le module se visse par
  // en dessous, face antenne vers le plafond. Sur le gabarit il se pose par
  // au-dessus, donc retourne. Un demi-tour retourne le gabarit avec lui et
  // les deux se correspondent. Une symetrie, elle, ne retourne rien : elle
  // produit l'image dans un miroir, que le module ne peut rejoindre qu'en
  // pivotant. L'entraxe a l'air bon, les deux vis entrent, et la carte est
  // de biais. C'est exactement ce qu'on a observe avec la version precedente.
  translate([0, 2 * (PLOTS_NFC[0][1] - 20) + 64, PLAFOND_Z + 2]) rotate([180, 0, 0])
    intersection() {
      corps_repris();
      translate([PLOTS_NFC[0][0] - 20, PLOTS_NFC[0][1] - 20, PLAFOND_Z - PLOT_H])
        cube([66, 64, 2 + PLOT_H]);
    }
else
  corps_repris();
