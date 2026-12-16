#include "pointeuse.h"

const char* Pointeuse::nomLecture() const {
  switch (_lecture) {
    case Lecture::Joue:       return "joue";
    case Lecture::Pause:      return "pause";
    case Lecture::Chargement: return "chargement";
    default:                  return "arret";
  }
}

// Arreter perime tout ce qui est en route. Sans le numero, une ouverture encore
// en cours dans la tache, une radio qui met trois secondes a repondre, rendait
// son resultat apres l'arret : la boite repassait « en lecture », la tache
// executait ensuite l'ordre d'arret, et l'etat restait sur « joue » devant un
// silence que plus rien ne surveillait.
void Pointeuse::arreter(const char* raison, bool noter) {
  if (noter) noterReprise();   // avant d'oublier ce qui jouait
  _numero++;
  _s.arreter(_numero);
  _s.ampli(false);
  _lecture = Lecture::Arret;
  _fichierOuvert = "";
  _enReprise = _repriseEnAttente = false;
  Serial.printf("  %s\n", raison);
}

// Demande l'ouverture d'une piste. Rend la main tout de suite : c'est
// resultatOuverture() qui apprendra si elle s'est ouverte.
void Pointeuse::demanderOuverture(const String& piste, bool reprise, uint32_t depuisSecondes) {
  _s.ampli(true);
  _pisteDemandee = piste;
  _enReprise = reprise;
  _repriseEnAttente = false;
  _numero++;
  _lecture = Lecture::Chargement;
  _s.ouvrir(piste, _numero, depuisSecondes);
}

// Retient ou en est la figurine chargee. Une adresse suivie en direct n'a pas
// de position, et une histoire a peine commencee n'a rien a reprendre.
void Pointeuse::noterReprise() {
  if (!_uidCharge.length()) return;
  if (_lecture != Lecture::Joue && _lecture != Lecture::Pause) return;
  if (!_fichierOuvert.length() || estUnFlux(_fichierOuvert)) return;
  // Tout de suite apres une ouverture, le lecteur annonce encore zero, meme
  // s'il vient de reprendre a la vingtieme minute. Poser une figurine puis une
  // autre dans la foulee effacait la reprise de la premiere.
  if (millis() - _ouvertDepuis < REPRISE_FIABLE_MS) return;

  const uint32_t secondes = _s.position();
  if (_pisteCourante == 0 && secondes < REPRISE_MIN_S) { oublierReprise(_uidCharge); return; }

  for (Reprise& r : _reprises) {
    if (r.uid != _uidCharge) continue;
    if (r.piste == _pisteCourante && r.secondes == secondes && r.chemin == _fichierOuvert) return;
    r.piste = (uint16_t)_pisteCourante; r.secondes = secondes; r.chemin = _fichierOuvert;
    _reprisesSales = true;
    return;
  }
  if (_reprises.size() >= REPRISES_MAX) _reprises.erase(_reprises.begin());   // la plus ancienne
  Reprise r;
  r.uid = _uidCharge; r.piste = (uint16_t)_pisteCourante; r.secondes = secondes; r.chemin = _fichierOuvert;
  _reprises.push_back(r);
  _reprisesSales = true;
}

void Pointeuse::oublierReprise(const String& uid) {
  for (size_t i = 0; i < _reprises.size(); i++) {
    if (_reprises[i].uid != uid) continue;
    _reprises.erase(_reprises.begin() + i);
    _reprisesSales = true;
    return;
  }
}

// Lance la figurine chargee : la ou on l'avait laissee si on s'en souvient et
// que la piste est toujours la meme, depuis le debut sinon.
void Pointeuse::lancer(const Figurine& f) {
  preparerOrdre(f);
  for (const Reprise& r : _reprises) {
    if (r.uid != _uidCharge) continue;
    if (r.piste >= f.pistes.size() || f.pistes[r.piste] != r.chemin || estUnFlux(r.chemin)) break;
    size_t p = 0;
    while (p < _ordre.size() && _ordre[p] != r.piste) p++;
    if (p >= _ordre.size()) break;
    // En lecture aleatoire, la piste reprise passe en tete du nouveau desordre :
    // toutes les autres suivront.
    if (f.aleatoire) { std::swap(_ordre[0], _ordre[p]); p = 0; }
    _departSecondes = r.secondes > REPRISE_RECUL_S ? r.secondes - REPRISE_RECUL_S : 0;
    Serial.printf("  reprise a %u s\n", (unsigned)_departSecondes);
    jouerDepuis(f, p);
    return;
  }
  jouerDepuis(f, 0);
}

// A appeler chaque fois qu'une figurine est chargee, ou rechargee apres une
// liste terminee : deux ecoutes de suite ne doivent pas donner le meme desordre.
void Pointeuse::preparerOrdre(const Figurine& f) {
  _ordre.resize(f.pistes.size());
  for (size_t i = 0; i < _ordre.size(); i++) _ordre[i] = (uint16_t)i;
  if (!f.aleatoire || _ordre.size() < 2) return;
  // Melange de Fisher-Yates.
  for (size_t i = _ordre.size() - 1; i > 0; i--) {
    size_t j = _s.hasard() % (i + 1);
    std::swap(_ordre[i], _ordre[j]);
  }
}

// Joue la liste a partir d'une position dans l'ordre, pas d'un index de piste :
// les deux se confondent hors lecture aleatoire. Une position hors liste
// termine la liste.
void Pointeuse::jouerDepuis(const Figurine& f, size_t depart) {
  if (_ordre.size() != f.pistes.size()) preparerOrdre(f);
  for (size_t p = depart; p < _ordre.size(); p++) {
    size_t i = _ordre[p];
    if (i >= f.pistes.size()) continue;
    Serial.printf("  %s [%u/%u]%s -> %s\n", f.nom.c_str(),
                  (unsigned)p + 1, (unsigned)f.pistes.size(),
                  f.aleatoire ? " melange" : "", f.pistes[i].c_str());
    _essai = p;
    _reprisesFlux = 0;         // piste neuve : le compteur de reprises repart
    const uint32_t depuis = _departSecondes;
    _departSecondes = 0;       // ne vaut que pour cette ouverture
    demanderOuverture(f.pistes[i], false, depuis);
    return;
  }
  // Une liste ecoutee jusqu'au bout n'a plus rien a reprendre.
  _departSecondes = 0;
  oublierReprise(_uidCharge);
  arreter("fin de la liste", false);
}

// La tache a repondu : la piste joue, ou elle est illisible et on passe a la
// suivante. Une liste entierement illisible s'arrete, elle ne tourne pas en rond.
void Pointeuse::resultatOuverture(uint32_t numero, bool ouverte, uint32_t maintenant) {
  // Une reponse a une question qu'on ne pose plus. Badger deux figurines coup
  // sur coup, ou arreter pendant qu'une radio se connecte, laissait la premiere
  // ouverture repondre a la place de la seconde : sa reussite donnait « joue »
  // sur la mauvaise piste, son echec faisait sauter une piste qui n'avait
  // meme pas ete essayee.
  if (numero != _numero || _lecture != Lecture::Chargement || _repriseEnAttente) return;

  if (ouverte) {
    _position = _essai;
    _pisteCourante = _essai < _ordre.size() ? _ordre[_essai] : 0;
    _lecture = Lecture::Joue;
    _fichierOuvert = _pisteDemandee;
    _enReprise = false;
    _ouvertDepuis = maintenant;
    if (estUnFlux(_fichierOuvert)) _debutFlux = maintenant;
    return;
  }

  // Une reprise qui echoue n'est pas une piste illisible : c'est le reseau qui
  // n'est pas encore revenu. On attend un peu, de plus en plus, et on reessaie.
  if (_enReprise && _reprisesFlux < REPRISES_FLUX_MAX) {
    _reprisesFlux++;
    _repriseEnAttente = true;
    _repriseA = maintenant + ATTENTE_REPRISE_MS * _reprisesFlux;
    Serial.printf("  flux injoignable, reprise %u sur %u dans %u s\n",
                  (unsigned)_reprisesFlux, (unsigned)REPRISES_FLUX_MAX,
                  (unsigned)(ATTENTE_REPRISE_MS * _reprisesFlux / 1000));
    return;
  }

  Serial.println("  illisible, piste suivante");
  const Figurine* f = chargee();
  if (f && _essai + 1 < _ordre.size()) jouerDepuis(*f, _essai + 1);
  else { oublierReprise(_uidCharge);   arreter("fin de la liste", false); }
}

// Un direct ne se met pas en pause. Mettre en pause un flux laisse la connexion
// ouverte sur une source qu'on ne consomme plus : le tampon se remplit, le
// serveur finit par fermer, et la reprise joue du son perime ou rien du tout.
// On ferme donc, et on rouvrira. Vu de l'enfant, c'est la meme pause ; vu de la
// radio, c'est un depart propre.
void Pointeuse::mettreEnPause() {
  if (_lecture != Lecture::Joue) return;
  _s.ampli(false);
  if (estUnFlux(_fichierOuvert)) { _numero++; _s.arreter(_numero); }
  else                           _s.pause();
  _lecture = Lecture::Pause;
  noterReprise();   // une boite laissee en pause peut s'eteindre sans prevenir
}

void Pointeuse::reprendre() {
  if (_lecture != Lecture::Pause) return;
  _s.ampli(true);
  if (estUnFlux(_fichierOuvert)) {
    _essai = _position;
    _reprisesFlux = 0;
    demanderOuverture(_fichierOuvert, true);   // une radio se reprend en se rouvrant
    return;
  }
  _s.reprise();
  _lecture = Lecture::Joue;
}

void Pointeuse::surPose(const String& uid) {
  _uidPose = uid;
  _dernierBadge = uid;
  // Une figurine inconnue joue la figurine par defaut si library.json en definit
  // une, typiquement un message « pas encore d'histoire » : c'est un geste
  // volontaire de l'enfant, qui merite une reponse. Sans defaut, elle
  // n'interrompt pas l'histoire en cours.
  const Figurine* f = _biblio.pour(uid);
  if (!f) { Serial.printf("  figurine inconnue : %s\n", uid.c_str()); return; }

  if (uid == _uidCharge) {
    if (_lecture == Lecture::Pause)           { Serial.println("  reprise"); reprendre(); }
    else if (_lecture == Lecture::Joue)       { Serial.println("  deja en lecture"); }
    else if (_lecture == Lecture::Chargement) { Serial.println("  deja en cours d'ouverture"); }
    else lancer(*f);   // arretee : on reprend ou on en etait, ou du debut si elle etait finie
    return;
  }
  noterReprise();      // celle qu'on quitte, pour y revenir
  _uidCharge = uid;
  lancer(*f);
}

// En mode pointeuse, retirer la figurine ne touche pas a la lecture.
void Pointeuse::surRetrait() {
  _uidPose = "";
  Serial.println("  retiree");
  // En mode « la figurine doit rester posee », retirer la figurine met en
  // pause plutot que d'arreter : la reposer reprend ou l'on en etait, ce que
  // surPose() fait deja.
  if (_biblio.poseRequise() && _lecture == Lecture::Joue) {
    Serial.println("  pause, la figurine doit rester posee");
    mettreEnPause();
  }
}

// Reprend une pause, et relance la liste de la figurine chargee si elle est
// finie ou arretee.
bool Pointeuse::lancerOuReprendre() {
  if (_lecture == Lecture::Pause)      { reprendre(); return true; }
  if (_lecture == Lecture::Joue)       return true;
  if (_lecture == Lecture::Chargement) return true;
  const Figurine* f = chargee();
  if (!f) return false;
  lancer(*f);
  return true;
}

bool Pointeuse::pisteSuivante() {
  const Figurine* f = chargee();
  if (!f) return false;
  // Une seule piste : l'appui long la reprend du debut. C'est le seul geste qui
  // permette de recommencer une histoire que la boite veut reprendre au milieu.
  if (f->pistes.size() == 1) {
    oublierReprise(_uidCharge);
    preparerOrdre(*f);
    jouerDepuis(*f, 0);
    return true;
  }
  if (f->pistes.empty()) return false;
  // L'ordre se prepare avant le modulo : une liste modifiee depuis la page
  // n'a plus la taille de l'ordre qu'on tenait.
  if (_ordre.size() != f->pistes.size()) { preparerOrdre(*f); _position = 0; }
  jouerDepuis(*f, (_position + 1) % _ordre.size());
  return true;
}

void Pointeuse::jouerLibre(const String& piste) {
  _uidCharge = "";   // hors figurine : rien a enchainer derriere
  _ordre.assign(1, 0);
  _essai = 0;
  _reprisesFlux = 0;
  demanderOuverture(piste);
}

// Commandes venues de la page ou de l'app.
bool Pointeuse::commander(const String& action, const String& uid, String& erreur) {
  Serial.printf("commande : %s %s\n", action.c_str(), uid.c_str());
  if (action == "pause") {
    if (_lecture != Lecture::Joue) { erreur = "rien ne joue"; return false; }
    mettreEnPause();
    return true;
  }
  if (action == "lecture") {
    if (!lancerOuReprendre()) { erreur = "aucune figurine chargee"; return false; }
    return true;
  }
  if (action == "suivante") {
    if (!pisteSuivante()) { erreur = "pas de piste suivante"; return false; }
    return true;
  }
  if (action == "arreter") {
    if (_lecture == Lecture::Arret) { erreur = "deja arretee"; return false; }
    arreter("arretee depuis la page");
    return true;
  }
  if (action == "lire") {
    const Figurine* f = _biblio.explicite(uid);
    if (!f) { erreur = "figurine inconnue"; return false; }
    noterReprise();   // ce qui jouait, que ce soit elle ou une autre
    _uidCharge = uid;
    lancer(*f);
    return true;
  }
  erreur = "action inconnue : " + action;
  return false;
}

// La liste d'une figurine vient de changer. Si c'est celle qui est chargee, on
// ne continue pas l'ancien contenu : on relance le nouveau si elle jouait, et
// on l'arrete sinon, pour que la prochaine lecture parte bien de la nouvelle
// liste plutot que de reprendre un fichier qui n'en fait plus partie.
void Pointeuse::surModification(const String& uid) {
  oublierReprise(uid);   // l'ancienne position ne designe plus forcement la meme piste
  if (uid != _uidCharge) return;
  const Figurine* f = _biblio.explicite(uid);
  if (f && _lecture == Lecture::Joue) {
    Serial.println("  liste modifiee, on relance");
    preparerOrdre(*f);
    jouerDepuis(*f, 0);
  }
  else if (_lecture != Lecture::Arret) arreter("liste modifiee, lecture arretee", false);
}

// Fin de piste, silence, et reprises en attente.
//
// Une liste qui s'acheve s'arrete, elle ne reboucle pas : c'est souvent l'heure
// du coucher. L'appui long, lui, reboucle, parce qu'il est volontaire.
//
// Une adresse qui annonce sa fin est une piste finie, comme un fichier : une
// meditation, un episode. Une radio n'en annonce jamais, elle tombe, et la
// bibliotheque audio la rattrape seule ; quand elle n'y arrive pas, c'est le
// silence, et c'est lui qu'on reprend. Reprendre aussi les fins annoncees
// relancait l'adresse en boucle.
void Pointeuse::suivre(std::atomic<bool>& finDePiste, std::atomic<bool>& silence, uint32_t maintenant) {
  if (_repriseEnAttente && _lecture == Lecture::Chargement &&
      (int32_t)(maintenant - _repriseA) >= 0) {
    demanderOuverture(_pisteDemandee, true);
    return;
  }

  // L'etat se teste avant de consommer : entre l'ouverture reussie et le
  // passage en lecture, il y a quelques millisecondes ou un flux peut deja se
  // taire. Consommer le drapeau la aurait jete le silence, et la boite serait
  // restee « en lecture » sur rien.
  if (_lecture != Lecture::Joue) return;
  const bool muet = silence.exchange(false);
  const bool fin  = finDePiste.exchange(false);
  if (!muet && !fin) return;
  const String piste = _fichierOuvert;
  _fichierOuvert = "";   // la bibliotheque audio l'a deja ferme

  // Une radio qui se tait parce que le WiFi a hoquete doit revenir toute seule.
  if (muet && !fin && estUnFlux(piste)) {
    if (maintenant - _debutFlux >= FLUX_TENU_MS) _reprisesFlux = 0;
    if (_reprisesFlux < REPRISES_FLUX_MAX) {
      _reprisesFlux++;
      Serial.printf("  flux muet, reprise %u sur %u\n",
                    (unsigned)_reprisesFlux, (unsigned)REPRISES_FLUX_MAX);
      demanderOuverture(piste, true);   // meme piste : le compteur de reprises tient
      return;
    }
    Serial.println("  flux perdu, on passe a la suite");
  } else if (muet && !fin) {
    // Un fichier qui s'arrete sans annoncer sa fin : carte arrachee, fichier
    // abime. Rien ne le rattrapera, on passe a la suite plutot que de rester
    // « en lecture » devant rien.
    Serial.println("  lecture interrompue, on passe a la suite");
  }

  const Figurine* f = chargee();
  if (f) jouerDepuis(*f, _position + 1);
  else   arreter("fin de la piste");
}
