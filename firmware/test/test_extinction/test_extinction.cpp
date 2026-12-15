// Le geste d'extinction, et la boite qui tournait en rond.
#include <unity.h>
#include <Arduino.h>
#include "extinction.h"

constexpr uint8_t MIN = 3, REVEIL = 5;
using Geste = Extinction::Geste;

void setUp() { faux::raz(); }
void tearDown() {}

// Fait tourner la boucle pendant un temps donne et compte ce qui en sort.
struct Vu { int tenir = 0, lacher = 0, eteindre = 0; };
static Vu vivre(Extinction& e, uint8_t niveau, uint32_t ms, bool peutSaluer = true, bool secteur = false) {
  Vu vu;
  for (uint32_t t = 0; t < ms; t += 10) {
    faux::avancer(10);
    switch (e.suivre(niveau, peutSaluer, secteur, millis())) {
      case Geste::TenirVerrou:  vu.tenir++; break;
      case Geste::LacherVerrou: vu.lacher++; break;
      case Geste::Eteindre:     vu.eteindre++; break;
      default: break;
    }
  }
  return vu;
}

void test_extinction_normale() {
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(12, false);
  TEST_ASSERT_TRUE(e.doitSaluer());
  TEST_ASSERT_EQUAL(0, vivre(e, 12, 5000).eteindre);

  // la molette descend : le verrou tout de suite, l'au revoir apres 1,5 s
  Vu debut = vivre(e, MIN, 1000);
  TEST_ASSERT_EQUAL(1, debut.tenir);
  TEST_ASSERT_EQUAL(0, debut.eteindre);
  TEST_ASSERT_EQUAL(1, vivre(e, MIN, 1000).eteindre);
  TEST_ASSERT_TRUE(e.adieuDit());
}

void test_un_passage_bref_en_bas_ne_fait_rien() {
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(12, false);
  vivre(e, 12, 100);
  Vu bas = vivre(e, MIN, 800);
  TEST_ASSERT_EQUAL(1, bas.tenir);
  TEST_ASSERT_EQUAL(0, bas.eteindre);
  Vu haut = vivre(e, 12, 3000);
  TEST_ASSERT_EQUAL(1, haut.lacher);      // on rend la main a l'interrupteur
  TEST_ASSERT_EQUAL(0, haut.eteindre);
}

void test_hysteresis_entre_minimum_et_reveil() {
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(12, false);
  vivre(e, 12, 100);
  vivre(e, MIN, 500);
  // remontee d'un seul cran : pas assez pour annuler
  TEST_ASSERT_EQUAL(1, vivre(e, MIN + 1, 2000).eteindre);
}

// Le defaut d'origine. La molette est au minimum sans le declic : la boite
// salue, redemarre, retrouve la molette au meme endroit. Elle ne doit ni
// resaluer ni reprendre conge, jamais, tant qu'on n'a pas remonte la molette.
void test_pas_de_boucle_apres_un_au_revoir() {
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(12, false);
  vivre(e, 12, 100);
  TEST_ASSERT_EQUAL(1, vivre(e, MIN, 3000).eteindre);

  for (int redemarrage = 0; redemarrage < 10; redemarrage++) {
    Extinction suivant(MIN, REVEIL, 1500);
    suivant.demarrer(MIN, true);          // la memoire a tenu
    TEST_ASSERT_FALSE(suivant.doitSaluer());
    TEST_ASSERT_EQUAL(0, vivre(suivant, MIN, 60000).eteindre);
  }
}

// Le meme defaut, si la memoire n'a PAS tenu : c'etait le cas, la variable
// etait rangee dans une section que le redemarrage reinitialise. La boucle
// doit rester impossible quand meme, par construction.
void test_pas_de_boucle_meme_si_la_memoire_est_perdue() {
  int saluts = 0, adieux = 0;
  for (int redemarrage = 0; redemarrage < 10; redemarrage++) {
    Extinction e(MIN, REVEIL, 1500);
    e.demarrer(MIN, false);               // elle ne se souvient de rien
    if (e.doitSaluer()) saluts++;
    adieux += vivre(e, MIN, 60000).eteindre;
  }
  TEST_ASSERT_EQUAL(0, adieux);           // aucun au revoir, donc aucun redemarrage
  TEST_ASSERT_EQUAL(10, saluts);          // ici dix, mais dans la vraie vie un seul :
                                          // sans au revoir, rien ne la fait redemarrer
}

// Le geste qui a revele le defaut : bouton tenu, molette a peine tournee.
void test_allumee_au_minimum_elle_reste_allumee() {
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(MIN, false);
  TEST_ASSERT_TRUE(e.doitSaluer());
  Vu vu = vivre(e, MIN, 600000);          // dix minutes le temps de regler le WiFi
  TEST_ASSERT_EQUAL(0, vu.eteindre);
  TEST_ASSERT_EQUAL(0, vu.tenir);
}

void test_remonter_puis_redescendre_resalue() {
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(MIN, true);
  vivre(e, MIN, 5000);
  vivre(e, 10, 5000);                     // quelqu'un s'en sert
  TEST_ASSERT_FALSE(e.adieuDit());
  TEST_ASSERT_EQUAL(1, vivre(e, MIN, 3000).eteindre);
}

void test_prototype_sans_verrou() {
  // Le declic coupe tout avant qu'on ait pu dire quoi que ce soit.
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(12, false);
  vivre(e, 12, 100, false);
  Vu vu = vivre(e, MIN, 10000, false);
  TEST_ASSERT_EQUAL(0, vu.tenir);
  TEST_ASSERT_EQUAL(0, vu.eteindre);
}

void test_branchee_le_verrou_reste_tenu() {
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(12, false);
  vivre(e, 12, 100, true, true);
  TEST_ASSERT_EQUAL(1, vivre(e, MIN, 800, true, true).tenir);
  TEST_ASSERT_EQUAL(0, vivre(e, 12, 3000, true, true).lacher);
}

void test_posee_sur_son_chargeur_au_minimum_elle_s_endort() {
  // Allumee au minimum sur batterie, donc jamais armee, puis branchee.
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(MIN, false);
  TEST_ASSERT_EQUAL(0, vivre(e, MIN, 5000).eteindre);
  TEST_ASSERT_EQUAL(1, vivre(e, MIN, 3000, true, true).eteindre);
}

void test_le_compteur_du_temps_ne_deborde_pas() {
  // millis() repasse par zero au bout de 49 jours.
  faux::maintenant = 0xFFFFFFFF - 700;
  Extinction e(MIN, REVEIL, 1500);
  e.demarrer(12, false);
  vivre(e, 12, 100);
  TEST_ASSERT_EQUAL(1, vivre(e, MIN, 3000).eteindre);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_extinction_normale);
  RUN_TEST(test_un_passage_bref_en_bas_ne_fait_rien);
  RUN_TEST(test_hysteresis_entre_minimum_et_reveil);
  RUN_TEST(test_pas_de_boucle_apres_un_au_revoir);
  RUN_TEST(test_pas_de_boucle_meme_si_la_memoire_est_perdue);
  RUN_TEST(test_allumee_au_minimum_elle_reste_allumee);
  RUN_TEST(test_remonter_puis_redescendre_resalue);
  RUN_TEST(test_prototype_sans_verrou);
  RUN_TEST(test_branchee_le_verrou_reste_tenu);
  RUN_TEST(test_posee_sur_son_chargeur_au_minimum_elle_s_endort);
  RUN_TEST(test_le_compteur_du_temps_ne_deborde_pas);
  return UNITY_END();
}
