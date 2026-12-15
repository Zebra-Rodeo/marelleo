// La trace du dernier redemarrage voulu.
//
// Le journal dit si un demarrage etait un accident. Quand il ne l'etait pas,
// c'est que le micrologiciel a lui-meme decide de repartir, et sur une boite
// montee rien ne dit pourquoi. Avant chaque ESP.restart(), on note donc la
// raison et ce que la boite voyait a cet instant : la molette, le secteur, la
// batterie, depuis combien de temps elle tournait.
//
// La trace vit en memoire RTC non initialisee : elle survit a un redemarrage
// logiciel, ne coute aucune ecriture en flash, et disparait quand
// l'alimentation tombe, ce qui est tres bien, on ne cherche que les boucles.
#pragma once
#include <Arduino.h>

struct Trace {
  uint32_t marque;         // valide seulement si elle vaut TRACE_VALIDE
  uint32_t redemarrages;   // voulus, depuis la derniere mise sous tension
  uint32_t apresMs;        // duree de vie avant le dernier
  uint16_t molette;        // lecture brute
  uint16_t millivolts;     // batterie
  uint8_t  niveau;
  uint8_t  secteur;
  char     raison[28];
};
constexpr uint32_t TRACE_VALIDE = 0x7ACE0001;

// A appeler juste avant tout ESP.restart(). Defini dans main.cpp, qui seul
// connait la molette et la batterie.
void noterRedemarrage(const char* raison);
