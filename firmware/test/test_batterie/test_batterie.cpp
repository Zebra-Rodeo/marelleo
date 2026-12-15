// La jauge : ce que la boite dit de sa batterie, et ce qu'elle en retient.
#include <unity.h>
#include "batterie.h"
#include <Preferences.h>

constexpr int MESURE = 1, USB = 2;

void setUp() { faux::raz(); faux::nvs.clear(); faux::ecrituresNvs = 0; }
void tearDown() {}

// Le pont divise par deux : la broche voit la moitie de la tension.
static void tension(float volts) { faux::millivolts[MESURE] = (int)(volts * 500); }
static void secteur(bool present) { faux::numerique[USB] = present ? LOW : HIGH; }

// Laisse passer du temps, une mesure toutes les deux secondes.
static void vivre(Batterie& b, int mesures) {
  for (int i = 0; i < mesures; i++) { faux::avancer(2000); b.lire(); }
}

void test_prototype_sans_jauge() {
  Batterie b; b.begin(255, 255);
  TEST_ASSERT_FALSE(b.presente());
  TEST_ASSERT_FALSE(b.chargeConnue());
  TEST_ASSERT_FALSE(b.surSecteur());
}

void test_courbe_aux_points_releves() {
  struct { float volts; int pourcent; } points[] = {
    {4.10f, 100}, {4.03f, 100}, {3.66f, 50}, {3.28f, 7}, {2.88f, 0}, {2.50f, 0},
  };
  for (auto& pt : points) {
    faux::raz(); faux::nvs.clear();
    secteur(false); tension(pt.volts);
    Batterie b; b.begin(MESURE, USB);
    TEST_ASSERT_EQUAL(pt.pourcent, b.pourcent());
  }
}

void test_la_jauge_ne_remonte_pas_sur_batterie() {
  secteur(false); tension(3.66f);
  Batterie b; b.begin(MESURE, USB);
  vivre(b, 5);
  TEST_ASSERT_EQUAL(50, b.pourcent());
  // la boite se tait, la cellule respire et remonte de quelques centiemes
  tension(3.73f); vivre(b, 20);
  TEST_ASSERT_EQUAL(50, b.pourcent());
  // elle redescend plus bas : la, la jauge suit
  tension(3.50f); vivre(b, 20);
  TEST_ASSERT_EQUAL(25, b.pourcent());
}

void test_sur_secteur_la_charge_est_inconnue() {
  secteur(true); tension(5.01f);
  Batterie b; b.begin(MESURE, USB);
  vivre(b, 5);
  TEST_ASSERT_TRUE(b.surSecteur());
  TEST_ASSERT_FALSE(b.chargeConnue());   // 5 V ne disent rien de la cellule
  TEST_ASSERT_EQUAL(255, b.dernierConnu());
}

void test_au_debranchement_on_n_enregistre_pas_cent_pour_cent() {
  // La cellule est a 3,10 V, presque vide, et la boite etait au mur.
  secteur(true); tension(5.01f);
  Batterie b; b.begin(MESURE, USB);
  vivre(b, 5);
  secteur(false); tension(3.10f);
  vivre(b, 10);
  TEST_ASSERT_TRUE(b.chargeConnue());
  TEST_ASSERT_LESS_THAN(10, b.pourcent());
  TEST_ASSERT_LESS_THAN(10, b.dernierConnu());
}

void test_le_dernier_niveau_survit_au_redemarrage() {
  secteur(false); tension(3.66f);
  { Batterie b; b.begin(MESURE, USB); vivre(b, 5); TEST_ASSERT_EQUAL(50, b.dernierConnu()); }
  // nouvelle mise sous tension, cette fois sur le chargeur
  secteur(true); tension(5.01f);
  Batterie b; b.begin(MESURE, USB);
  TEST_ASSERT_EQUAL(50, b.dernierConnu());
}

void test_la_memoire_ne_s_use_pas() {
  // Une decharge complete, de 4,03 V a 2,88 V, une mesure toutes les deux
  // secondes pendant six heures : la flash ne doit etre ecrite que par pas de
  // cinq points, soit une vingtaine de fois et non dix mille.
  secteur(false); tension(4.03f);
  Batterie b; b.begin(MESURE, USB);
  const int mesures = 6 * 3600 / 2;
  for (int i = 0; i < mesures; i++) {
    tension(4.03f - (4.03f - 2.88f) * i / mesures);
    faux::avancer(2000); b.lire();
  }
  TEST_ASSERT_LESS_OR_EQUAL(25, faux::ecrituresNvs);
  TEST_ASSERT_GREATER_OR_EQUAL(15, faux::ecrituresNvs);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_prototype_sans_jauge);
  RUN_TEST(test_courbe_aux_points_releves);
  RUN_TEST(test_la_jauge_ne_remonte_pas_sur_batterie);
  RUN_TEST(test_sur_secteur_la_charge_est_inconnue);
  RUN_TEST(test_au_debranchement_on_n_enregistre_pas_cent_pour_cent);
  RUN_TEST(test_le_dernier_niveau_survit_au_redemarrage);
  RUN_TEST(test_la_memoire_ne_s_use_pas);
  return UNITY_END();
}
