// Le journal des demarrages.
//
// Une boite montee n'a plus de port serie : si elle redemarre toute seule,
// plante ou manque de tension, personne ne le voit, on constate seulement
// qu'« elle fait des trucs bizarres ». Ce journal garde le compte des
// demarrages qui n'auraient pas du avoir lieu, et la cause du dernier, pour
// que la page puisse les montrer.
//
// Un demarrage normal n'ecrit rien : la memoire flash s'use, et une boite
// s'allume plusieurs fois par jour pendant des annees.
#pragma once
#include <Arduino.h>
#include <Preferences.h>

class Journal {
public:
  enum Cause : uint8_t {
    Inconnue, Allumage, Logiciel, Reveil,          // rien a signaler
    Panique, ChienDeGarde, SousTension             // n'aurait pas du arriver
  };

  static bool anormale(Cause c) { return c >= Panique; }

  static const char* nom(Cause c) {
    switch (c) {
      case Allumage:     return "allumage";
      case Logiciel:     return "redemarrage voulu";
      case Reveil:       return "reveil";
      case Panique:      return "plantage";
      case ChienDeGarde: return "blocage";
      case SousTension:  return "tension trop basse";
      default:           return "inconnue";
    }
  }

  // Une fois, au demarrage, avec la cause que donne le processeur.
  void noter(Cause cause) {
    _cause = cause;
    Preferences nvs;
    nvs.begin("journal", false);
    _anomalies = nvs.getUChar("anomalies", 0);
    _derniere  = (Cause)nvs.getUChar("derniere", Inconnue);
    if (anormale(cause)) {
      if (_anomalies < 255) nvs.putUChar("anomalies", ++_anomalies);   // plafonne, ne reboucle pas
      if (_derniere != cause) nvs.putUChar("derniere", _derniere = cause);
    }
    nvs.end();
  }

  // Depuis la page, une fois le probleme compris.
  void effacer() {
    Preferences nvs;
    nvs.begin("journal", false);
    if (_anomalies) nvs.putUChar("anomalies", _anomalies = 0);
    nvs.end();
  }

  Cause   cause() const     { return _cause; }      // de ce demarrage-ci
  uint8_t anomalies() const { return _anomalies; }  // depuis toujours, ou le dernier effacement
  Cause   derniere() const  { return _derniere; }   // cause de la derniere anomalie

private:
  Cause   _cause = Inconnue;
  Cause   _derniere = Inconnue;
  uint8_t _anomalies = 0;
};
