// La boite oubliee allumee.
//
// Rien ne dit de l'exterieur qu'elle est allumee : pas d'ecran, et la LED est
// dans le boitier. Sur batterie, une boite oubliee se vide en une journee. Elle
// appelle donc tant qu'elle ne joue rien et qu'elle n'est pas branchee.
//
// Et elle se tait au bout d'un quart d'heure. Si personne n'est venu en vingt
// appels, personne ne viendra, et un carillon toutes les quarante-cinq secondes
// dans une chambre la nuit est pire que la batterie vide.
//
// Le premier appel se fait attendre : une histoire qui vient de finir n'est pas
// une boite oubliee, c'est souvent un enfant parti chercher une autre figurine.
//
// La decision vit ici, sans broche ni horloge, pour etre verifiee sur
// l'ordinateur : cette fonction-la n'avait jamais sonne chez personne, et rien
// ne permettait de dire pourquoi.
#pragma once
#include <stdint.h>

class Rappel {
public:
  constexpr Rappel(uint32_t premierMs, uint32_t suivantMs, uint8_t maximum)
    : _premierMs(premierMs), _suivantMs(suivantMs), _maximum(maximum) {}

  // Quelqu'un s'occupe de la boite : on repart de zero, et elle a de nouveau
  // le droit d'appeler plus tard.
  void reveiller(uint32_t maintenant) { _dernier = maintenant; _faits = 0; }

  // Rend vrai quand il faut appeler, et l'appel est alors compte.
  // auRepos : rien ne joue et rien ne s'ouvre. Une pause compte comme du repos.
  bool suivre(bool auRepos, bool surSecteur, bool occupee, uint32_t maintenant) {
    if (!auRepos || surSecteur || occupee) { reveiller(maintenant); return false; }
    if (_faits >= _maximum) return false;
    if (maintenant - _dernier < (_faits ? _suivantMs : _premierMs)) return false;
    _dernier = maintenant;
    _faits++;
    return true;
  }

  uint8_t faits() const   { return _faits; }
  uint8_t maximum() const { return _maximum; }

private:
  uint32_t _premierMs, _suivantMs;
  uint8_t  _maximum;
  uint32_t _dernier = 0;
  uint8_t  _faits = 0;
};
