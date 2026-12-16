// Le volume maximum choisi par les parents.
//
// La molette garde toute sa course : on ne la bride pas, on retend l'echelle.
// En butee haute elle donne le plafond, en bas le minimum, et chaque cran entre
// les deux reste un cran. Un plafond qui se contenterait de couper laisserait
// le dernier tiers de la course sans effet, et un enfant qui tourne un bouton
// sans que rien ne change pense que la boite est cassee.
#pragma once
#include <Arduino.h>

// Le plus bas plafond accepte : en dessous, la boite deviendrait inaudible dans
// une piece ou l'on parle, et on la croirait en panne.
constexpr uint8_t PLAFOND_MIN = 8;

inline uint8_t bornerPlafond(uint8_t plafond, uint8_t maxi) {
  if (plafond < PLAFOND_MIN) return PLAFOND_MIN;
  return plafond > maxi ? maxi : plafond;
}

// niveau : ce que dit la molette, entre mini et maxi. Rend ce qu'on joue.
inline uint8_t plafonner(uint8_t niveau, uint8_t mini, uint8_t maxi, uint8_t plafond) {
  plafond = bornerPlafond(plafond, maxi);
  if (niveau <= mini || maxi <= mini) return mini;
  if (niveau >= maxi) return plafond;
  const uint16_t course = maxi - mini, portee = plafond - mini;
  return mini + (uint8_t)(((niveau - mini) * portee + course / 2) / course);
}
