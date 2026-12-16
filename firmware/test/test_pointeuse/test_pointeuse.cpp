// L'etat de lecture : ce que la boite croit jouer, et ce qu'elle joue vraiment.
//
// La tache audio est remplacee par un carnet : chaque demande y est notee, et
// le test repond a sa place, quand il veut et dans l'ordre qu'il veut. C'est
// tout l'interet : les defauts de ce module etaient des reponses arrivees trop
// tard, ou a la place d'une autre.
#include <unity.h>
#include <string>
#include <vector>
#include "pointeuse.h"

struct Carnet : SortiesAudio {
  struct Ouverture { std::string piste; uint32_t numero; uint32_t depuis; };
  std::vector<Ouverture> ouvertures;
  int arrets = 0, pauses = 0, reprises = 0;
  bool ampli_ = false;
  uint32_t dernierNumero = 0;   // ce que la tache tient pour « le dernier »
  uint32_t graine = 1;

  uint32_t pos = 0;             // ou le lecteur dit en etre, en secondes
  void ouvrir(const String& piste, uint32_t numero, uint32_t depuis) override { ouvertures.push_back({piste, numero, depuis}); dernierNumero = numero; }
  uint32_t position() override { return pos; }
  void arreter(uint32_t numero) override { arrets++; dernierNumero = numero; }
  void pause() override   { pauses++; }
  void reprise() override { reprises++; }
  void ampli(bool reveille) override { ampli_ = reveille; }
  uint32_t hasard() override { graine = graine * 1664525u + 1013904223u; return graine >> 8; }

  const Ouverture& derniere() const { return ouvertures.back(); }
};

Library* biblio;
Carnet*  carnet;
Pointeuse* p;
std::atomic<bool> fin{false}, silence{false};

constexpr const char* LOUP = "04A1", *RADIO = "04B2", *SEULE = "04C3", *MELANGE = "04D4", *MIXTE = "04E5";

void setUp() {
  faux::raz();
  fin = false; silence = false;
  biblio = new Library();
  biblio->associer(LOUP,    "Le loup", {"/loup/1.mp3", "/loup/2.mp3", "/loup/3.mp3"});
  biblio->associer(RADIO,   "Radio",   {"https://radio.exemple/direct"});
  biblio->associer(SEULE,   "Seule",   {"/seule.mp3"});
  biblio->associer(MELANGE, "Melange", {"/m/0.mp3", "/m/1.mp3", "/m/2.mp3", "/m/3.mp3", "/m/4.mp3", "/m/5.mp3"}, true);
  biblio->associer(MIXTE,   "Mixte",   {"https://radio.exemple/direct", "/apres.mp3"});
  carnet = new Carnet();
  p = new Pointeuse(*biblio, *carnet);
}
void tearDown() { delete p; delete carnet; delete biblio; }

// La tache repond a la derniere ouverture demandee.
static void repondre(bool ouverte) { p->resultatOuverture(carnet->derniere().numero, ouverte, millis()); }
static void tour() { p->suivre(fin, silence, millis()); }
static void finDePiste() { fin = true; tour(); }
static void seTait()     { silence = true; tour(); }
static void attendre(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 50) { faux::avancer(50); tour(); } }
#define ETAT(e) TEST_ASSERT_EQUAL_MESSAGE((int)(e), (int)p->lecture(), p->nomLecture())

// --- le parcours ordinaire

void test_une_liste_joue_jusqu_au_bout_puis_s_arrete() {
  p->surPose(LOUP);
  ETAT(Lecture::Chargement);
  TEST_ASSERT_EQUAL_STRING("/loup/1.mp3", carnet->derniere().piste.c_str());
  TEST_ASSERT_TRUE(carnet->ampli_);
  repondre(true);
  ETAT(Lecture::Joue);
  TEST_ASSERT_EQUAL_STRING("/loup/1.mp3", p->fichierOuvert().c_str());
  TEST_ASSERT_EQUAL(0, p->pisteCourante());

  finDePiste(); repondre(true);
  TEST_ASSERT_EQUAL(1, p->pisteCourante());
  finDePiste(); repondre(true);
  TEST_ASSERT_EQUAL(2, p->pisteCourante());

  finDePiste();                       // c'etait la derniere
  ETAT(Lecture::Arret);
  TEST_ASSERT_FALSE(carnet->ampli_);  // l'ampli dort, pas de souffle la nuit
  TEST_ASSERT_EQUAL_STRING("", p->fichierOuvert().c_str());
  TEST_ASSERT_EQUAL(3, carnet->ouvertures.size());   // et elle ne reboucle pas
}

void test_une_piste_illisible_est_sautee() {
  p->surPose(LOUP);
  repondre(false);                    // la premiere ne s'ouvre pas
  TEST_ASSERT_EQUAL_STRING("/loup/2.mp3", carnet->derniere().piste.c_str());
  repondre(true);
  ETAT(Lecture::Joue);
  TEST_ASSERT_EQUAL(1, p->pisteCourante());
}

void test_une_liste_entierement_illisible_s_arrete() {
  p->surPose(LOUP);
  repondre(false); repondre(false); repondre(false);
  ETAT(Lecture::Arret);
  TEST_ASSERT_EQUAL(3, carnet->ouvertures.size());   // trois essais, pas un de plus
}

void test_reposer_la_meme_figurine() {
  p->surPose(LOUP); repondre(true);
  p->surRetrait();
  ETAT(Lecture::Joue);                // pointeuse : la retirer ne change rien
  p->surPose(LOUP);                   // un enfant qui la repose dix fois
  p->surPose(LOUP);
  TEST_ASSERT_EQUAL(1, carnet->ouvertures.size());   // ne relance pas le debut

  finDePiste(); repondre(true); finDePiste(); repondre(true); finDePiste();
  ETAT(Lecture::Arret);
  p->surPose(LOUP);                   // liste finie : la reposer recommence
  TEST_ASSERT_EQUAL_STRING("/loup/1.mp3", carnet->derniere().piste.c_str());
}

void test_une_autre_figurine_remplace() {
  p->surPose(LOUP); repondre(true);
  p->surPose(SEULE);
  TEST_ASSERT_EQUAL_STRING("/seule.mp3", carnet->derniere().piste.c_str());
  repondre(true);
  TEST_ASSERT_EQUAL_STRING(SEULE, p->uidCharge().c_str());
  finDePiste();
  ETAT(Lecture::Arret);               // et la suite n'est pas celle du loup
}

void test_figurine_inconnue_n_interrompt_rien() {
  p->surPose(LOUP); repondre(true);
  p->surPose("DEADBEEF");
  ETAT(Lecture::Joue);
  TEST_ASSERT_EQUAL(1, carnet->ouvertures.size());
  TEST_ASSERT_EQUAL_STRING("DEADBEEF", p->dernierBadge().c_str());   // la page peut la configurer
  TEST_ASSERT_EQUAL_STRING(LOUP, p->uidCharge().c_str());
}

// --- pause et reprise

void test_pause_et_reprise_d_un_fichier() {
  p->surPose(LOUP); repondre(true);
  p->mettreEnPause();
  ETAT(Lecture::Pause);
  TEST_ASSERT_EQUAL(1, carnet->pauses);
  TEST_ASSERT_FALSE(carnet->ampli_);
  TEST_ASSERT_TRUE(p->lancerOuReprendre());
  ETAT(Lecture::Joue);
  TEST_ASSERT_EQUAL(1, carnet->reprises);
  TEST_ASSERT_TRUE(carnet->ampli_);
  TEST_ASSERT_EQUAL(1, carnet->ouvertures.size());   // on reprend, on ne rouvre pas
}

void test_une_radio_ne_se_met_pas_en_pause_elle_se_ferme() {
  p->surPose(RADIO); repondre(true);
  p->mettreEnPause();
  ETAT(Lecture::Pause);
  TEST_ASSERT_EQUAL(0, carnet->pauses);
  TEST_ASSERT_EQUAL(1, carnet->arrets);
  p->surPose(RADIO);                  // reposer la figurine reprend
  ETAT(Lecture::Chargement);
  TEST_ASSERT_EQUAL(2, carnet->ouvertures.size());
  repondre(true);
  ETAT(Lecture::Joue);
}

void test_pause_sans_lecture_ne_fait_rien() {
  p->mettreEnPause();
  ETAT(Lecture::Arret);
  p->surPose(LOUP);                   // en cours d'ouverture
  p->mettreEnPause();
  ETAT(Lecture::Chargement);
  TEST_ASSERT_EQUAL(0, carnet->pauses);
}

void test_la_figurine_doit_rester_posee() {
  biblio->poseRequise(true);
  p->surPose(LOUP); repondre(true);
  p->surRetrait();
  ETAT(Lecture::Pause);
  p->surPose(LOUP);
  ETAT(Lecture::Joue);
}

// --- les reponses qui arrivent trop tard

// Arreter pendant qu'une radio se connecte. La tache finissait son ouverture,
// rendait « ouverte », et la boite affichait « joue » devant un silence.
void test_arret_pendant_une_ouverture() {
  p->surPose(RADIO);
  const uint32_t ancienne = carnet->derniere().numero;
  String erreur;
  TEST_ASSERT_TRUE(p->commander("arreter", "", erreur));
  ETAT(Lecture::Arret);
  p->resultatOuverture(ancienne, true, millis());    // la connexion aboutit enfin
  ETAT(Lecture::Arret);
  TEST_ASSERT_EQUAL_STRING("", p->fichierOuvert().c_str());
  TEST_ASSERT_GREATER_THAN(ancienne, carnet->dernierNumero);   // la tache sait que c'est perime
}

// Deux figurines coup sur coup. L'echec de la premiere ouverture, arrive apres,
// faisait sauter la premiere piste de la seconde figurine.
void test_l_echec_d_une_ouverture_perimee_ne_saute_rien() {
  p->surPose(RADIO);
  const uint32_t ancienne = carnet->derniere().numero;
  p->surPose(LOUP);
  p->resultatOuverture(ancienne, false, millis());
  ETAT(Lecture::Chargement);
  TEST_ASSERT_EQUAL_STRING("/loup/1.mp3", carnet->derniere().piste.c_str());
  repondre(true);
  TEST_ASSERT_EQUAL(0, p->pisteCourante());
}

// Et sa reussite faisait afficher « joue » sur une piste pas encore ouverte.
void test_la_reussite_d_une_ouverture_perimee_ne_compte_pas() {
  p->surPose(RADIO);
  const uint32_t ancienne = carnet->derniere().numero;
  p->surPose(LOUP);
  p->resultatOuverture(ancienne, true, millis());
  ETAT(Lecture::Chargement);
  TEST_ASSERT_EQUAL_STRING("", p->fichierOuvert().c_str());
}

void test_une_pause_de_radio_perime_aussi_l_ouverture() {
  p->surPose(RADIO); repondre(true);
  p->mettreEnPause();
  TEST_ASSERT_GREATER_THAN(carnet->derniere().numero, carnet->dernierNumero);
}

// --- les flux

void test_une_radio_qui_se_tait_revient_toute_seule() {
  p->surPose(RADIO); repondre(true);
  seTait();
  ETAT(Lecture::Chargement);
  TEST_ASSERT_EQUAL(2, carnet->ouvertures.size());
  repondre(true);
  ETAT(Lecture::Joue);
}

// Le WiFi hoquete : la radio se tait ET la reconnexion echoue, parce que le
// reseau n'est pas encore revenu. C'etait compte comme une piste illisible, et
// la radio s'arretait pour de bon au premier hoquet.
void test_le_reseau_met_quelques_secondes_a_revenir() {
  p->surPose(RADIO); repondre(true);
  seTait();
  repondre(false);                    // pas encore de reseau
  ETAT(Lecture::Chargement);          // elle n'abandonne pas
  const size_t avant = carnet->ouvertures.size();
  attendre(1000);
  TEST_ASSERT_EQUAL(avant, carnet->ouvertures.size());   // elle attend avant de reessayer
  attendre(5000);
  TEST_ASSERT_EQUAL(avant + 1, carnet->ouvertures.size());
  repondre(true);                     // le reseau est revenu
  ETAT(Lecture::Joue);
}

void test_une_adresse_morte_ne_fait_pas_tourner_en_rond() {
  p->surPose(RADIO); repondre(true);
  seTait();
  for (int i = 0; i < 100 && p->lecture() == Lecture::Chargement; i++) { repondre(false); attendre(15000); }
  ETAT(Lecture::Arret);
  // une ouverture, puis au plus cinq reprises
  TEST_ASSERT_LESS_OR_EQUAL(1 + Pointeuse::REPRISES_FLUX_MAX, carnet->ouvertures.size());
}

void test_une_radio_perdue_laisse_la_place_a_la_piste_suivante() {
  p->surPose(MIXTE); repondre(true);
  seTait();
  for (int i = 0; i < 100 && carnet->derniere().piste != "/apres.mp3"; i++) { repondre(false); attendre(15000); }
  TEST_ASSERT_EQUAL_STRING("/apres.mp3", carnet->derniere().piste.c_str());
  repondre(true);
  ETAT(Lecture::Joue);
}

void test_un_flux_qui_a_tenu_retrouve_ses_reprises() {
  p->surPose(RADIO); repondre(true);
  // une coupure toutes les minutes, pendant deux heures : elle doit tenir
  for (int i = 0; i < 120; i++) {
    faux::avancer(60000);
    seTait(); repondre(true);
    ETAT(Lecture::Joue);
  }
}

void test_des_coupures_rapprochees_finissent_par_lasser() {
  p->surPose(RADIO); repondre(true);
  int reprises = 0;
  while (p->lecture() != Lecture::Arret && reprises < 50) {
    faux::avancer(1000);              // jamais trente secondes de tenue
    seTait();
    if (p->lecture() == Lecture::Chargement) { repondre(true); reprises++; }
  }
  ETAT(Lecture::Arret);
  TEST_ASSERT_EQUAL(Pointeuse::REPRISES_FLUX_MAX, reprises);
}

// Une meditation, un episode : l'adresse annonce sa fin. La reprendre la
// rejouait en boucle.
void test_un_flux_qui_annonce_sa_fin_est_une_piste_finie() {
  p->surPose(MIXTE); repondre(true);
  finDePiste();
  TEST_ASSERT_EQUAL_STRING("/apres.mp3", carnet->derniere().piste.c_str());
}

void test_fin_et_silence_ensemble_valent_une_fin() {
  p->surPose(MIXTE); repondre(true);
  fin = true; silence = true; tour();
  TEST_ASSERT_EQUAL_STRING("/apres.mp3", carnet->derniere().piste.c_str());
}

// Entre l'ouverture reussie et le passage en lecture, le flux peut deja s'etre
// tu. Le drapeau ne doit pas etre jete pendant qu'on charge.
void test_un_silence_survenu_pendant_le_chargement_n_est_pas_perdu() {
  p->surPose(RADIO);
  silence = true; tour();             // trop tot : on charge encore
  TEST_ASSERT_TRUE(silence.load());
  repondre(true);
  tour();
  ETAT(Lecture::Chargement);          // le silence est vu, la reprise part
  TEST_ASSERT_EQUAL(2, carnet->ouvertures.size());
}

void test_un_fichier_qui_s_arrete_sans_prevenir() {
  p->surPose(LOUP); repondre(true);
  seTait();                           // carte arrachee, fichier abime
  TEST_ASSERT_EQUAL_STRING("/loup/2.mp3", carnet->derniere().piste.c_str());
}

void test_reprendre_une_radio_quand_le_reseau_tarde() {
  p->surPose(RADIO); repondre(true);
  p->mettreEnPause();
  p->lancerOuReprendre();
  repondre(false);
  ETAT(Lecture::Chargement);          // meme patience qu'apres un silence
  attendre(5000);
  repondre(true);
  ETAT(Lecture::Joue);
}

void test_arreter_annule_une_reprise_en_attente() {
  p->surPose(RADIO); repondre(true);
  seTait(); repondre(false);
  p->arreter("test");
  const size_t avant = carnet->ouvertures.size();
  attendre(60000);
  ETAT(Lecture::Arret);
  TEST_ASSERT_EQUAL(avant, carnet->ouvertures.size());
}

// --- le bouton et la page

void test_piste_suivante_reboucle() {
  p->surPose(LOUP); repondre(true);
  TEST_ASSERT_TRUE(p->pisteSuivante()); repondre(true);
  TEST_ASSERT_TRUE(p->pisteSuivante()); repondre(true);
  TEST_ASSERT_EQUAL(2, p->pisteCourante());
  TEST_ASSERT_TRUE(p->pisteSuivante()); repondre(true);
  TEST_ASSERT_EQUAL(0, p->pisteCourante());   // appui long : volontaire, donc on reboucle
}

void test_pas_de_piste_suivante() {
  TEST_ASSERT_FALSE(p->pisteSuivante());       // rien de charge
}

// --- la reprise

// Ecouter : le lecteur avance, et le temps aussi.
static void ecouter(uint32_t secondes) { carnet->pos += secondes; faux::avancer(secondes * 1000); p->rafraichirReprise(); }

void test_changer_de_figurine_puis_revenir_reprend_ou_l_on_en_etait() {
  p->surPose(LOUP); repondre(true);
  finDePiste(); repondre(true);       // deuxieme piste
  carnet->pos = 0; ecouter(125);
  p->surPose(SEULE); repondre(true);  // une autre figurine prend la place
  carnet->pos = 0; ecouter(30);
  p->surPose(LOUP);
  TEST_ASSERT_EQUAL_STRING("/loup/2.mp3", carnet->derniere().piste.c_str());
  TEST_ASSERT_EQUAL(125 - Pointeuse::REPRISE_RECUL_S, carnet->derniere().depuis);
  repondre(true);
  TEST_ASSERT_EQUAL(1, p->pisteCourante());
  finDePiste();                       // et la suite s'enchaine normalement
  TEST_ASSERT_EQUAL_STRING("/loup/3.mp3", carnet->derniere().piste.c_str());
  TEST_ASSERT_EQUAL(0, carnet->derniere().depuis);
}

// Eteindre la boite, la rallumer le lendemain : la pointeuse est neuve, seules
// les reprises ecrites sur la carte reviennent.
void test_la_reprise_survit_a_l_extinction() {
  p->surPose(SEULE); repondre(true);
  ecouter(600);
  p->arreter("extinction");
  TEST_ASSERT_TRUE(p->reprisesAEcrire());
  const std::vector<Reprise> surLaCarte = p->reprises();

  Carnet c2; Pointeuse lendemain(*biblio, c2);
  lendemain.chargerReprises(surLaCarte);
  lendemain.surPose(SEULE);
  TEST_ASSERT_EQUAL_STRING("/seule.mp3", c2.derniere().piste.c_str());
  TEST_ASSERT_EQUAL(600 - Pointeuse::REPRISE_RECUL_S, c2.derniere().depuis);
}

void test_une_histoire_finie_recommence_au_debut() {
  p->surPose(SEULE); repondre(true);
  ecouter(600);
  finDePiste();
  ETAT(Lecture::Arret);
  TEST_ASSERT_EQUAL(0, p->reprises().size());
  p->surPose(SEULE);
  TEST_ASSERT_EQUAL(0, carnet->derniere().depuis);
}

void test_une_histoire_a_peine_commencee_n_a_rien_a_reprendre() {
  p->surPose(SEULE); repondre(true);
  ecouter(7);
  p->arreter("extinction");
  TEST_ASSERT_EQUAL(0, p->reprises().size());
}

void test_un_direct_ne_se_reprend_pas() {
  p->surPose(RADIO); repondre(true);
  ecouter(600);
  p->arreter("extinction");
  TEST_ASSERT_EQUAL(0, p->reprises().size());
}

void test_la_pause_retient_la_position() {
  p->surPose(SEULE); repondre(true);
  carnet->pos = 300; faux::avancer(300000);
  p->mettreEnPause();
  TEST_ASSERT_TRUE(p->reprisesAEcrire());
  TEST_ASSERT_EQUAL(300, p->reprises()[0].secondes);
  TEST_ASSERT_FALSE(p->reprisesAEcrire());   // une seule fois par changement
}

void test_une_liste_modifiee_fait_oublier_la_reprise() {
  p->surPose(LOUP); repondre(true); finDePiste(); repondre(true);
  carnet->pos = 0; ecouter(200);
  p->arreter("extinction");
  TEST_ASSERT_EQUAL(1, p->reprises().size());
  biblio->associer(LOUP, "Le loup", {"/autre.mp3", "/encore.mp3"});
  p->surModification(LOUP);
  TEST_ASSERT_EQUAL(0, p->reprises().size());
}

// La liste a change sans que la pointeuse en soit prevenue, par une ecriture
// directe de library.json : la deuxieme piste n'est plus la meme histoire.
void test_une_piste_remplacee_ne_se_reprend_pas_au_milieu() {
  p->surPose(LOUP); repondre(true); finDePiste(); repondre(true);
  carnet->pos = 0; ecouter(200);
  p->arreter("extinction");
  biblio->associer(LOUP, "Le loup", {"/loup/1.mp3", "/nouvelle.mp3", "/loup/3.mp3"});
  p->surPose(LOUP);
  TEST_ASSERT_EQUAL_STRING("/loup/1.mp3", carnet->derniere().piste.c_str());
  TEST_ASSERT_EQUAL(0, carnet->derniere().depuis);
}

// Poser une figurine qui reprend a la vingtieme minute, puis une autre une
// seconde plus tard : le lecteur annonce encore zero, et la reprise de la
// premiere ne doit pas etre effacee pour autant.
void test_deux_figurines_coup_sur_coup_n_effacent_pas_la_reprise() {
  p->surPose(SEULE); repondre(true);
  ecouter(1200);
  p->surPose(LOUP); repondre(true);
  carnet->pos = 0; ecouter(60);
  p->surPose(SEULE); repondre(true);  // reprend a vingt minutes
  carnet->pos = 0;                    // le lecteur n'a pas encore saute
  faux::avancer(1000);
  p->surPose(LOUP);                   // l'enfant change d'avis aussitot
  bool trouvee = false;
  for (const Reprise& r : p->reprises())
    if (r.uid == SEULE) { trouvee = true; TEST_ASSERT_EQUAL(1200, r.secondes); }
  TEST_ASSERT_TRUE(trouvee);
}

void test_en_melange_la_piste_reprise_passe_en_tete_et_les_autres_suivent() {
  p->surPose(MELANGE); repondre(true);
  finDePiste(); repondre(true);
  const size_t enCours = p->pisteCourante();
  carnet->pos = 0; ecouter(90);
  p->arreter("extinction");
  p->surPose(MELANGE);
  TEST_ASSERT_EQUAL(87, carnet->derniere().depuis);
  bool vues[6] = {false};
  for (int i = 0; i < 6; i++) {
    repondre(true);
    if (i == 0) TEST_ASSERT_EQUAL(enCours, p->pisteCourante());
    TEST_ASSERT_FALSE(vues[p->pisteCourante()]);
    vues[p->pisteCourante()] = true;
    faux::avancer(10000);
    finDePiste();
  }
  ETAT(Lecture::Arret);
}

// Sans ce geste, une histoire que la boite reprend au milieu ne pourrait plus
// jamais etre reecoutee depuis le debut.
void test_appui_long_sur_une_piste_unique_recommence_au_debut() {
  p->surPose(SEULE); repondre(true);
  ecouter(600);
  TEST_ASSERT_TRUE(p->pisteSuivante());
  TEST_ASSERT_EQUAL_STRING("/seule.mp3", carnet->derniere().piste.c_str());
  TEST_ASSERT_EQUAL(0, carnet->derniere().depuis);
}

void test_le_bouton_reprend_aussi_apres_un_arret() {
  p->surPose(SEULE); repondre(true);
  ecouter(600);
  String e;
  p->commander("arreter", "", e);
  TEST_ASSERT_TRUE(p->lancerOuReprendre());
  TEST_ASSERT_EQUAL(597, carnet->derniere().depuis);
}

void test_on_ne_retient_pas_plus_de_vingt_quatre_reprises() {
  for (int i = 0; i < 40; i++) {
    String uid = String("F") + String(std::to_string(i));
    biblio->associer(uid, "x", {String("/") + String(std::to_string(i)) + ".mp3"});
    p->surPose(uid); repondre(true);
    carnet->pos = 0; ecouter(100);
  }
  p->arreter("extinction");
  TEST_ASSERT_EQUAL(Pointeuse::REPRISES_MAX, p->reprises().size());
  TEST_ASSERT_EQUAL_STRING("F39", p->reprises().back().uid.c_str());   // les plus recentes restent
}

void test_appui_court_relance_une_liste_finie() {
  TEST_ASSERT_FALSE(p->lancerOuReprendre());   // aucune figurine badgee
  p->surPose(SEULE); repondre(true); finDePiste();
  ETAT(Lecture::Arret);
  TEST_ASSERT_TRUE(p->lancerOuReprendre());
  TEST_ASSERT_EQUAL(2, carnet->ouvertures.size());
}

void test_commandes_de_la_page() {
  String e;
  TEST_ASSERT_FALSE(p->commander("pause", "", e));
  TEST_ASSERT_FALSE(p->commander("arreter", "", e));
  TEST_ASSERT_FALSE(p->commander("lecture", "", e));
  TEST_ASSERT_FALSE(p->commander("lire", "INCONNUE", e));
  TEST_ASSERT_FALSE(p->commander("danser", "", e));
  TEST_ASSERT_TRUE(p->commander("lire", LOUP, e));
  repondre(true);
  TEST_ASSERT_TRUE(p->commander("pause", "", e));
  TEST_ASSERT_TRUE(p->commander("lecture", "", e));
  TEST_ASSERT_TRUE(p->commander("suivante", "", e));
  TEST_ASSERT_TRUE(p->commander("arreter", "", e));
  ETAT(Lecture::Arret);
}

void test_liste_modifiee_pendant_la_lecture() {
  p->surPose(LOUP); repondre(true); finDePiste(); repondre(true);
  biblio->associer(LOUP, "Le loup", {"/nouveau.mp3"});
  p->surModification(LOUP);
  TEST_ASSERT_EQUAL_STRING("/nouveau.mp3", carnet->derniere().piste.c_str());
}

void test_liste_modifiee_pendant_une_pause() {
  p->surPose(LOUP); repondre(true);
  p->mettreEnPause();
  biblio->associer(LOUP, "Le loup", {"/nouveau.mp3"});
  p->surModification(LOUP);
  ETAT(Lecture::Arret);               // la reprise ne doit pas rejouer l'ancien fichier
  p->surModification(SEULE);          // une autre figurine : rien
  ETAT(Lecture::Arret);
}

// Cinq pistes, on en est a la quatrieme, et la liste tombe a deux sans que la
// pointeuse en soit prevenue. L'appui long calculait la suite sur l'ancienne
// taille, tombait hors liste, et arretait tout en disant que c'etait fait.
void test_liste_raccourcie_puis_appui_long() {
  biblio->associer(LOUP, "Le loup", {"/1.mp3", "/2.mp3", "/3.mp3", "/4.mp3", "/5.mp3"});
  p->surPose(LOUP); repondre(true);
  for (int i = 0; i < 3; i++) { finDePiste(); repondre(true); }
  TEST_ASSERT_EQUAL(3, p->pisteCourante());
  biblio->associer(LOUP, "Le loup", {"/a.mp3", "/b.mp3"});
  TEST_ASSERT_TRUE(p->pisteSuivante());
  ETAT(Lecture::Chargement);
  repondre(true);
  TEST_ASSERT_LESS_THAN(2, p->pisteCourante());
}

void test_figurine_supprimee_pendant_la_lecture() {
  p->surPose(LOUP); repondre(true);
  biblio->dissocier(LOUP);
  finDePiste();                       // plus de liste a suivre
  ETAT(Lecture::Arret);
  TEST_ASSERT_FALSE(p->pisteSuivante());
}

// --- la lecture aleatoire

void test_le_melange_joue_chaque_piste_une_fois() {
  p->surPose(MELANGE);
  bool vues[6] = {false};
  for (int i = 0; i < 6; i++) {
    repondre(true);
    TEST_ASSERT_FALSE_MESSAGE(vues[p->pisteCourante()], "piste jouee deux fois");
    vues[p->pisteCourante()] = true;
    finDePiste();
  }
  ETAT(Lecture::Arret);
  for (bool v : vues) TEST_ASSERT_TRUE(v);
}

void test_deux_ecoutes_ne_donnent_pas_le_meme_desordre() {
  std::vector<size_t> premiere, seconde;
  p->surPose(MELANGE);
  for (int i = 0; i < 6; i++) { repondre(true); premiere.push_back(p->pisteCourante()); finDePiste(); }
  p->surPose(MELANGE);
  for (int i = 0; i < 6; i++) { repondre(true); seconde.push_back(p->pisteCourante()); finDePiste(); }
  TEST_ASSERT_TRUE(premiere != seconde);
}

// --- n'importe quoi, dans n'importe quel ordre

// Dix mille gestes au hasard, avec une tache audio qui repond quand elle veut,
// y compris a des questions perimees. Quoi qu'il arrive, l'etat annonce doit
// rester coherent avec ce qui a ete demande au lecteur.
void test_dix_mille_gestes_au_hasard() {
  uint32_t g = 2026;
  auto hasard = [&](uint32_t n) { g = g * 1664525u + 1013904223u; return (g >> 10) % n; };
  const char* uids[] = {LOUP, RADIO, SEULE, MELANGE, MIXTE, "INCONNUE"};
  std::vector<uint32_t> enRoute;      // ouvertures auxquelles la tache n'a pas repondu
  size_t vues = 0;

  for (int i = 0; i < 10000; i++) {
    for (; vues < carnet->ouvertures.size(); vues++) enRoute.push_back(carnet->ouvertures[vues].numero);
    String e;
    switch (hasard(13)) {
      case 0: p->surPose(uids[hasard(6)]); break;
      case 1: p->surRetrait(); break;
      case 2: p->mettreEnPause(); break;
      case 3: p->lancerOuReprendre(); break;
      case 4: p->pisteSuivante(); break;
      case 5: p->commander("arreter", "", e); break;
      case 6: fin = true; break;
      case 7: silence = true; break;
      case 8: case 9: case 10:        // la tache repond, pas forcement a la derniere
        if (!enRoute.empty()) {
          size_t k = hasard(enRoute.size());
          p->resultatOuverture(enRoute[k], hasard(4) != 0, millis());
          enRoute.erase(enRoute.begin() + k);
        }
        break;
      case 11: biblio->poseRequise(hasard(2)); break;
      default: faux::avancer(hasard(8000)); break;
    }
    tour();

    // Les invariants.
    const Lecture l = p->lecture();
    if (l == Lecture::Arret) TEST_ASSERT_EQUAL_STRING_MESSAGE("", p->fichierOuvert().c_str(), "arretee mais un fichier ouvert");
    if (l == Lecture::Joue)  TEST_ASSERT_TRUE_MESSAGE(p->fichierOuvert().length() > 0, "en lecture sans fichier");
    if (l == Lecture::Joue || l == Lecture::Chargement)
      TEST_ASSERT_TRUE_MESSAGE(carnet->ampli_, "lecture ou chargement, ampli endormi");
    if (l == Lecture::Arret || l == Lecture::Pause)
      TEST_ASSERT_FALSE_MESSAGE(carnet->ampli_, "ampli reveille sans lecture");
    // En lecture d'un flux, la derniere chose dite a la tache est l'ouverture
    // de ce flux : sinon elle a recu un arret depuis, et on affiche « joue »
    // sur un silence.
    if (l == Lecture::Joue && Pointeuse::estUnFlux(p->fichierOuvert())) {
      TEST_ASSERT_EQUAL_MESSAGE(carnet->derniere().numero, carnet->dernierNumero, "joue, mais la tache a ete arretee depuis");
      TEST_ASSERT_EQUAL_STRING_MESSAGE(carnet->derniere().piste.c_str(), p->fichierOuvert().c_str(), "joue une piste, en affiche une autre");
    }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_une_liste_joue_jusqu_au_bout_puis_s_arrete);
  RUN_TEST(test_une_piste_illisible_est_sautee);
  RUN_TEST(test_une_liste_entierement_illisible_s_arrete);
  RUN_TEST(test_reposer_la_meme_figurine);
  RUN_TEST(test_une_autre_figurine_remplace);
  RUN_TEST(test_figurine_inconnue_n_interrompt_rien);
  RUN_TEST(test_pause_et_reprise_d_un_fichier);
  RUN_TEST(test_une_radio_ne_se_met_pas_en_pause_elle_se_ferme);
  RUN_TEST(test_pause_sans_lecture_ne_fait_rien);
  RUN_TEST(test_la_figurine_doit_rester_posee);
  RUN_TEST(test_arret_pendant_une_ouverture);
  RUN_TEST(test_l_echec_d_une_ouverture_perimee_ne_saute_rien);
  RUN_TEST(test_la_reussite_d_une_ouverture_perimee_ne_compte_pas);
  RUN_TEST(test_une_pause_de_radio_perime_aussi_l_ouverture);
  RUN_TEST(test_une_radio_qui_se_tait_revient_toute_seule);
  RUN_TEST(test_le_reseau_met_quelques_secondes_a_revenir);
  RUN_TEST(test_une_adresse_morte_ne_fait_pas_tourner_en_rond);
  RUN_TEST(test_une_radio_perdue_laisse_la_place_a_la_piste_suivante);
  RUN_TEST(test_un_flux_qui_a_tenu_retrouve_ses_reprises);
  RUN_TEST(test_des_coupures_rapprochees_finissent_par_lasser);
  RUN_TEST(test_un_flux_qui_annonce_sa_fin_est_une_piste_finie);
  RUN_TEST(test_fin_et_silence_ensemble_valent_une_fin);
  RUN_TEST(test_un_silence_survenu_pendant_le_chargement_n_est_pas_perdu);
  RUN_TEST(test_un_fichier_qui_s_arrete_sans_prevenir);
  RUN_TEST(test_reprendre_une_radio_quand_le_reseau_tarde);
  RUN_TEST(test_arreter_annule_une_reprise_en_attente);
  RUN_TEST(test_piste_suivante_reboucle);
  RUN_TEST(test_pas_de_piste_suivante);
  RUN_TEST(test_appui_court_relance_une_liste_finie);
  RUN_TEST(test_commandes_de_la_page);
  RUN_TEST(test_liste_modifiee_pendant_la_lecture);
  RUN_TEST(test_liste_modifiee_pendant_une_pause);
  RUN_TEST(test_liste_raccourcie_puis_appui_long);
  RUN_TEST(test_figurine_supprimee_pendant_la_lecture);
  RUN_TEST(test_le_melange_joue_chaque_piste_une_fois);
  RUN_TEST(test_deux_ecoutes_ne_donnent_pas_le_meme_desordre);
  RUN_TEST(test_changer_de_figurine_puis_revenir_reprend_ou_l_on_en_etait);
  RUN_TEST(test_la_reprise_survit_a_l_extinction);
  RUN_TEST(test_une_histoire_finie_recommence_au_debut);
  RUN_TEST(test_une_histoire_a_peine_commencee_n_a_rien_a_reprendre);
  RUN_TEST(test_un_direct_ne_se_reprend_pas);
  RUN_TEST(test_la_pause_retient_la_position);
  RUN_TEST(test_une_liste_modifiee_fait_oublier_la_reprise);
  RUN_TEST(test_une_piste_remplacee_ne_se_reprend_pas_au_milieu);
  RUN_TEST(test_deux_figurines_coup_sur_coup_n_effacent_pas_la_reprise);
  RUN_TEST(test_en_melange_la_piste_reprise_passe_en_tete_et_les_autres_suivent);
  RUN_TEST(test_appui_long_sur_une_piste_unique_recommence_au_debut);
  RUN_TEST(test_le_bouton_reprend_aussi_apres_un_arret);
  RUN_TEST(test_on_ne_retient_pas_plus_de_vingt_quatre_reprises);
  RUN_TEST(test_dix_mille_gestes_au_hasard);
  return UNITY_END();
}
