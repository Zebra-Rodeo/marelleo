// La boite oubliee : quand elle appelle, et quand elle se tait.
#include <unity.h>
#include <Arduino.h>
#include "rappel.h"

void setUp() { faux::raz(); }
void tearDown() {}

// Fait tourner la boucle et compte les appels.
static int vivre(Rappel& r, uint32_t ms, bool auRepos = true, bool secteur = false, bool occupee = false) {
  int appels = 0;
  for (uint32_t t = 0; t < ms; t += 100) {
    faux::avancer(100);
    if (r.suivre(auRepos, secteur, occupee, millis())) appels++;
  }
  return appels;
}

void test_premier_appel_apres_trois_minutes() {
  Rappel r(180000, 45000, 20);
  r.reveiller(millis());
  TEST_ASSERT_EQUAL(0, vivre(r, 179000));
  TEST_ASSERT_EQUAL(1, vivre(r, 2000));
}

void test_puis_toutes_les_quarante_cinq_secondes() {
  Rappel r(180000, 45000, 20);
  r.reveiller(millis());
  vivre(r, 181000);
  TEST_ASSERT_EQUAL(4, vivre(r, 4 * 45000));
}

void test_elle_se_tait_apres_vingt_appels() {
  Rappel r(180000, 45000, 20);
  r.reveiller(millis());
  TEST_ASSERT_EQUAL(20, vivre(r, 24 * 3600 * 1000));   // une journee entiere
}

void test_elle_ne_coupe_pas_une_histoire() {
  Rappel r(180000, 45000, 20);
  TEST_ASSERT_EQUAL(0, vivre(r, 3600000, false));
  // l'histoire finit : le delai repart de la, pas du demarrage
  TEST_ASSERT_EQUAL(0, vivre(r, 179000));
  TEST_ASSERT_EQUAL(1, vivre(r, 2000));
}

void test_branchee_elle_n_appelle_pas() {
  Rappel r(180000, 45000, 20);
  TEST_ASSERT_EQUAL(0, vivre(r, 3600000, true, true));
}

void test_pendant_une_mise_a_jour_elle_se_tait() {
  Rappel r(180000, 45000, 20);
  TEST_ASSERT_EQUAL(0, vivre(r, 600000, true, false, true));
}

void test_une_main_dans_la_piece_repart_de_zero() {
  Rappel r(180000, 45000, 20);
  r.reveiller(millis());
  vivre(r, 181000 + 3 * 45000);
  TEST_ASSERT_EQUAL(4, r.faits());
  r.reveiller(millis());                  // on touche la molette
  TEST_ASSERT_EQUAL(0, vivre(r, 179000));
  TEST_ASSERT_EQUAL(1, vivre(r, 2000));
  // et elle a de nouveau droit a ses vingt appels
  TEST_ASSERT_EQUAL(19, vivre(r, 3600000));
}

void test_le_compteur_du_temps_ne_deborde_pas() {
  faux::maintenant = 0xFFFFFFFF - 90000;
  Rappel r(180000, 45000, 20);
  r.reveiller(millis());
  TEST_ASSERT_EQUAL(0, vivre(r, 179000));
  TEST_ASSERT_EQUAL(1, vivre(r, 2000));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_premier_appel_apres_trois_minutes);
  RUN_TEST(test_puis_toutes_les_quarante_cinq_secondes);
  RUN_TEST(test_elle_se_tait_apres_vingt_appels);
  RUN_TEST(test_elle_ne_coupe_pas_une_histoire);
  RUN_TEST(test_branchee_elle_n_appelle_pas);
  RUN_TEST(test_pendant_une_mise_a_jour_elle_se_tait);
  RUN_TEST(test_une_main_dans_la_piece_repart_de_zero);
  RUN_TEST(test_le_compteur_du_temps_ne_deborde_pas);
  return UNITY_END();
}
