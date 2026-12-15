// La boite noire : les huit derniers demarrages, graves en memoire non volatile.
//
// Une boite montee s'est mise a se couper net sur batterie, une seconde et demie
// apres chaque allumage, en boucle. Ni le journal ni la trace ne pouvaient le
// voir : le courant tombait. Ici chaque demarrage ecrit en flash jusqu'ou il
// est alle et ce qu'il voyait : cause, etape atteinte, duree de vie, molette,
// secteur, tension de la cellule, verrou. L'etat publie les huit derniers.
//
// Elle sert aussi a la boite elle-meme : un demarrage qui suit une mort
// prematuree part en douceur, voir precedentMortJeune() et setup().
//
// Sept ecritures par demarrage au plus, puis plus rien apres une minute.
#pragma once
#include <Arduino.h>
#include <Preferences.h>

class BoiteNoire {
public:
  enum Etape : uint8_t { Depart, Stockage, Commandes, Nfc, Carillon, Audio, Reseau, Boucle, Connectee };

  struct Vol {
    uint8_t  cause;      // esp_reset_reason(), brut
    uint8_t  etape;
    uint8_t  niveau;     // de la molette
    uint8_t  secteur;
    uint8_t  verrou;
    uint8_t  phase;      // 1 : depart en douceur
    uint16_t millivolts; // de la cellule
    uint16_t molette;    // lecture brute
    uint16_t dixiemes;   // duree de vie, en dixiemes de seconde, plafonnee
    char     raison[20]; // si le micrologiciel a choisi de redemarrer
  };
  static constexpr uint8_t VOLS = 8;

  static const char* nomEtape(uint8_t e) {
    static const char* noms[] = {"depart", "stockage monte", "molette et batterie lues", "lecteur NFC pret",
                                 "carillon joue", "audio pret", "reseau lance", "boucle principale", "wifi connecte"};
    return e < sizeof noms / sizeof *noms ? noms[e] : "?";
  }

  void ouvrir(uint8_t cause) {
    Preferences nvs;
    nvs.begin("noire", false);
    if (nvs.getBytes("vols", &_m, sizeof _m) != sizeof _m || _m.version != VERSION) {
      memset(&_m, 0, sizeof _m);
      _m.version = VERSION;
    }
    nvs.end();
    _m.suivant = (_m.suivant + 1) % VOLS;
    _m.total++;
    Vol& v = _m.vols[_m.suivant];
    memset(&v, 0, sizeof v);
    v.cause = cause;
    graver();
  }

  // Ce que la boite voit, a l'instant ou elle le note.
  void noter(uint8_t etape, uint8_t niveau, uint16_t molette, bool secteur, uint16_t millivolts, bool verrou,
             uint8_t phase = 0) {
    Vol& v = _m.vols[_m.suivant];
    v.phase = phase;
    v.etape = etape; v.niveau = niveau; v.molette = molette;
    v.secteur = secteur; v.millivolts = millivolts; v.verrou = verrou;
    const uint32_t d = millis() / 100;
    v.dixiemes = d > 65535 ? 65535 : (uint16_t)d;
    graver();
  }

  void raison(const char* texte) {
    strlcpy(_m.vols[_m.suivant].raison, texte, sizeof _m.vols[0].raison);
    graver();
  }

  // Le demarrage d'avant est-il mort sans prevenir, sur batterie, avant d'avoir
  // vecu dix secondes ? Une extinction voulue laisse une raison, celle-la non.
  bool precedentMortJeune() const {
    const Vol& v = vol(VOLS - 2);
    return v.cause && !v.raison[0] && !v.secteur && v.dixiemes < 100;
  }

  uint8_t  etape() const { return _m.vols[_m.suivant].etape; }
  uint32_t total() const { return _m.total; }
  // i = 0 pour le plus ancien, VOLS - 1 pour celui en cours.
  const Vol& vol(uint8_t i) const { return _m.vols[(_m.suivant + 1 + i) % VOLS]; }

private:
  static constexpr uint8_t VERSION = 1;
  struct Memoire { uint8_t version; uint8_t suivant; uint16_t libre; uint32_t total; Vol vols[VOLS]; } _m = {};

  void graver() {
    Preferences nvs;
    nvs.begin("noire", false);
    nvs.putBytes("vols", &_m, sizeof _m);
    nvs.end();
  }
};
