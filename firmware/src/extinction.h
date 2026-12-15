// Le geste d'extinction : molette descendue jusqu'en bas.
//
// La decision vit ici, a l'ecart du materiel, pour qu'on puisse la verifier sur
// l'ordinateur : ce fichier ne connait ni broche ni horloge, on lui donne le
// niveau de la molette et l'heure, il rend le geste a faire. C'est main.cpp qui
// tient le verrou et fait sonner le carillon.
//
// Deux regles, toutes deux payees par une boite qui tournait en rond.
//
// La premiere : on ne dit au revoir qu'apres avoir ete allumee pour de bon.
// Une boite qui demarre molette au minimum, juste apres le declic, n'a salue
// personne : elle n'a pas a prendre conge une seconde et demie plus tard, puis
// a redemarrer, retrouver la molette au meme endroit, et recommencer. Il faut
// que la molette soit montee jusqu'au cran de reveil au moins une fois.
//
// La seconde : un au revoir ne se dit qu'une fois. Quand la molette est au
// minimum sans le declic, la boite redemarre apres avoir salue et se retrouve
// exactement dans l'etat qui l'avait fait sonner. Ce qu'elle a deja dit doit
// donc lui etre rendu au demarrage, par une memoire qui survit au redemarrage,
// voir demarrer().
#pragma once
#include <stdint.h>

class Extinction {
public:
  enum class Geste : uint8_t { Rien, TenirVerrou, LacherVerrou, Eteindre };

  // reveil : le cran a partir duquel la molette est franchement remontee. Un
  // cran d'ecart au moins avec le minimum, sinon une molette posee sur la
  // limite fait basculer la decision au gre du bruit.
  constexpr Extinction(uint8_t minimum, uint8_t reveil, uint32_t stableMs)
    : _minimum(minimum), _reveil(reveil), _stableMs(stableMs) {}

  // A appeler une fois, au demarrage. adieuDejaDit : la boite vient de
  // redemarrer d'elle-meme apres avoir pris conge.
  void demarrer(uint8_t niveau, bool adieuDejaDit) {
    _adieuDit = adieuDejaDit && niveau < _reveil;   // remontee entre-temps : on resalue
    _saluer   = !_adieuDit;
    _arme = _enBas = _compte = false;
  }

  // Le carillon d'accueil : toujours, sauf pour une boite qui vient de dire au
  // revoir et dont la molette n'a pas bouge.
  bool doitSaluer() const { return _saluer; }

  // A rendre a la memoire qui survit au redemarrage, a chaque tour de boucle.
  bool adieuDit() const { return _adieuDit; }

  // peutSaluer : la boite survit au declic assez longtemps pour sonner, soit
  // par son verrou, soit parce qu'elle est branchee.
  Geste suivre(uint8_t niveau, bool peutSaluer, bool surSecteur, uint32_t maintenant) {
    if (niveau >= _reveil)               { _arme = true; _enBas = false; _adieuDit = false; }
    // Branchee, le minimum vaut extinction meme sans avoir ete armee : poser sur
    // son chargeur une boite restee au minimum doit l'endormir, et de ce cote il
    // n'y a pas de boucle possible, la mise en veille ne redemarre rien.
    else if (niveau == _minimum && (_arme || surSecteur)) _enBas = true;
    // entre les deux, on ne change pas d'avis

    if (_enBas && peutSaluer) {
      // Le verrou d'abord : c'est lui qui laisse a la boite le temps de sonner
      // si le declic suit.
      if (!_compte) { _compte = true; _basDepuis = maintenant; return Geste::TenirVerrou; }
      if (!_adieuDit && maintenant - _basDepuis > _stableMs) { _adieuDit = true; return Geste::Eteindre; }
      return Geste::Rien;
    }
    if (!_enBas && _compte) {
      _compte = false;
      // Branchee, on garde le verrou : il est sans effet molette haute, et
      // c'est lui qui laisse la charge se poursuivre.
      if (!surSecteur) return Geste::LacherVerrou;
    }
    return Geste::Rien;
  }

private:
  uint8_t  _minimum, _reveil;
  uint32_t _stableMs;
  uint32_t _basDepuis = 0;
  bool     _arme = false, _enBas = false, _compte = false;
  bool     _adieuDit = false, _saluer = true;
};
