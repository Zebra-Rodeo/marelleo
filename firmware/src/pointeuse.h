// La lecture, en mode pointeuse.
//
// On badge une figurine et sa liste de pistes joue jusqu'au bout, meme figurine
// retiree. Badger une autre figurine remplace la lecture. Badger la meme reprend
// si elle etait en pause, et ne fait rien si elle joue deja : un enfant qui la
// repose dix fois ne doit pas relancer dix fois le debut. Le bouton est la
// commande principale, pause et reprise en appui court, piste suivante en long.
//
// Tout l'etat de lecture vit ici, et rien d'autre : ni broche, ni reseau, ni
// bibliotheque audio. Ce que la pointeuse veut du monde, elle le demande a
// travers SortiesAudio ; ce que le monde lui apprend, une ouverture reussie,
// une fin de piste, un silence, lui arrive par resultatOuverture() et suivre().
// C'est ce qui permet de la verifier sur l'ordinateur, la ou se sont loges
// tous les etats incoherents qu'on a vus : « en lecture » sur un silence, une
// piste sautee sans raison, une radio qui ne revient pas.
#pragma once
#include <Arduino.h>
#include <atomic>
#include <vector>
#include "library.h"

enum class Lecture : uint8_t { Arret, Joue, Pause, Chargement };

// Ce que la pointeuse demande. Dans la boite, ces appels deviennent des ordres
// postes a la tache audio ; dans les tests, ils sont simplement notes.
struct SortiesAudio {
  // Chaque ouverture porte un numero, et arreter() en porte un aussi : tout ce
  // qui revient d'une ouverture plus ancienne que le dernier numero annonce est
  // perime et doit etre jete, par la tache comme par la pointeuse.
  virtual void ouvrir(const String& piste, uint32_t numero) = 0;
  virtual void arreter(uint32_t numero) = 0;
  virtual void pause() = 0;
  virtual void reprise() = 0;
  virtual void ampli(bool reveille) = 0;
  virtual uint32_t hasard() = 0;
  virtual ~SortiesAudio() = default;
};

class Pointeuse {
public:
  // Un direct ne se termine pas, il tombe. On le rattrape, mais une adresse
  // morte ne doit pas faire tourner la boite en rond : cinq reprises, et on
  // passe a la suite. Un flux qui a tenu ses trente secondes a fait ses
  // preuves, son compteur repart de zero.
  static constexpr uint8_t  REPRISES_FLUX_MAX = 5;
  static constexpr uint32_t FLUX_TENU_MS = 30000;
  // Entre deux reprises qui echouent. Un WiFi qui hoquete met quelques secondes
  // a revenir : reessayer dans la milliseconde brulait les cinq reprises avant
  // qu'il soit la, et la radio s'arretait pour de bon.
  static constexpr uint32_t ATTENTE_REPRISE_MS = 2000;

  Pointeuse(Library& biblio, SortiesAudio& sorties) : _biblio(biblio), _s(sorties) {}

  // Une piste est soit un fichier de la carte, soit une adresse a suivre en
  // direct. Une figurine « radio » n'est pas un cas particulier : c'est une
  // figurine dont la liste contient une adresse au lieu d'un nom de fichier.
  static bool estUnFlux(const String& piste) {
    return piste.startsWith("http://") || piste.startsWith("https://");
  }

  // --- ce qui arrive a la boite
  void surPose(const String& uid);
  void surRetrait();
  bool lancerOuReprendre();          // appui court hors lecture, ou bouton de la page
  void mettreEnPause();
  bool pisteSuivante();              // appui long : reboucle, parce que c'est volontaire
  void arreter(const char* raison);
  void jouerLibre(const String& piste);   // sans figurine, outil de developpement
  bool commander(const String& action, const String& uid, String& erreur);
  void surModification(const String& uid);

  // --- ce que la tache audio rapporte
  // Le resultat d'une ouverture demandee par SortiesAudio::ouvrir().
  void resultatOuverture(uint32_t numero, bool ouverte, uint32_t maintenant);
  // A chaque tour de boucle. Les deux drapeaux sont leves par la tache audio :
  // une fin de piste annoncee, ou une lecture qui s'est tue sans rien dire.
  // Ils ne sont consommes qu'en lecture, voir le commentaire dans le .cpp.
  void suivre(std::atomic<bool>& finDePiste, std::atomic<bool>& silence, uint32_t maintenant);

  // --- ce qu'on peut lui demander
  Lecture       lecture() const        { return _lecture; }
  const char*   nomLecture() const;
  const String& fichierOuvert() const  { return _fichierOuvert; }
  const String& uidCharge() const      { return _uidCharge; }
  const String& uidPose() const        { return _uidPose; }
  const String& dernierBadge() const   { return _dernierBadge; }
  size_t        pisteCourante() const  { return _pisteCourante; }

private:
  void preparerOrdre(const Figurine& f);
  void jouerDepuis(const Figurine& f, size_t depart);
  void demanderOuverture(const String& piste, bool reprise = false);
  void reprendre();
  const Figurine* chargee() const {
    return _uidCharge.length() ? _biblio.pour(_uidCharge) : nullptr;
  }

  Library&      _biblio;
  SortiesAudio& _s;

  Lecture  _lecture = Lecture::Arret;
  String   _fichierOuvert;   // ce que le lecteur tient ouvert, vide sinon
  String   _uidCharge;       // figurine dont la liste est chargee, meme retiree
  String   _uidPose;         // figurine physiquement posee, vide sinon
  String   _dernierBadge;    // derniere figurine badgee, connue ou non
  String   _pisteDemandee;
  size_t   _pisteCourante = 0;   // index de la piste jouee, dans la liste

  // L'ordre dans lequel on parcourt la liste : 0,1,2... ou une permutation en
  // lecture aleatoire. La liste elle-meme ne bouge jamais.
  std::vector<uint16_t> _ordre;
  size_t   _position = 0;    // ou l'on en est dans cet ordre
  size_t   _essai = 0;       // position tentee par l'ouverture en cours

  uint32_t _numero = 0;      // de la derniere ouverture, ou du dernier arret
  uint32_t _debutFlux = 0;
  uint8_t  _reprisesFlux = 0;
  bool     _enReprise = false;        // l'ouverture en cours rattrape un flux
  bool     _repriseEnAttente = false; // une reprise a echoue, la suivante attend
  uint32_t _repriseA = 0;
};
