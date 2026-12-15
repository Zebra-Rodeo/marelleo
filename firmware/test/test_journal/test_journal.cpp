// Le journal des demarrages : ce qu'il retient, et ce qu'il coute en ecritures.
#include <unity.h>
#include "journal.h"

void setUp() { faux::nvs.clear(); faux::ecrituresNvs = 0; }
void tearDown() {}

// Chaque demarrage est un objet neuf : seule la memoire non volatile reste.
static Journal demarrer(Journal::Cause c) { Journal j; j.noter(c); return j; }

void test_une_boite_neuve_n_a_rien_a_signaler() {
  Journal j = demarrer(Journal::Allumage);
  TEST_ASSERT_EQUAL(0, j.anomalies());
  TEST_ASSERT_EQUAL(Journal::Allumage, j.cause());
}

void test_un_demarrage_normal_n_use_pas_la_memoire() {
  for (int i = 0; i < 1000; i++) {
    demarrer(Journal::Allumage); demarrer(Journal::Logiciel); demarrer(Journal::Reveil); demarrer(Journal::Inconnue);
  }
  TEST_ASSERT_EQUAL(0, faux::ecrituresNvs);
}

void test_les_anomalies_se_comptent_et_survivent() {
  demarrer(Journal::Panique);
  demarrer(Journal::Allumage);
  demarrer(Journal::SousTension);
  Journal j = demarrer(Journal::Allumage);      // des jours plus tard
  TEST_ASSERT_EQUAL(2, j.anomalies());
  TEST_ASSERT_EQUAL(Journal::SousTension, j.derniere());
  TEST_ASSERT_EQUAL_STRING("tension trop basse", Journal::nom(j.derniere()));
  TEST_ASSERT_EQUAL(Journal::Allumage, j.cause());
}

// Une boite qui plante en boucle ne doit ni reboucler son compteur a zero, ni
// graver la flash sans fin.
void test_un_plantage_en_boucle_plafonne() {
  for (int i = 0; i < 5000; i++) demarrer(Journal::ChienDeGarde);
  Journal j = demarrer(Journal::Allumage);
  TEST_ASSERT_EQUAL(255, j.anomalies());
  TEST_ASSERT_LESS_OR_EQUAL(256, faux::ecrituresNvs);
}

void test_effacer_repart_de_zero() {
  demarrer(Journal::Panique);
  Journal j = demarrer(Journal::Allumage);
  j.effacer();
  TEST_ASSERT_EQUAL(0, demarrer(Journal::Allumage).anomalies());
  const unsigned avant = faux::ecrituresNvs;
  j.effacer();                                   // deja vide : rien a ecrire
  TEST_ASSERT_EQUAL(avant, faux::ecrituresNvs);
}

void test_ce_qui_est_anormal() {
  TEST_ASSERT_FALSE(Journal::anormale(Journal::Inconnue));
  TEST_ASSERT_FALSE(Journal::anormale(Journal::Allumage));
  TEST_ASSERT_FALSE(Journal::anormale(Journal::Logiciel));
  TEST_ASSERT_FALSE(Journal::anormale(Journal::Reveil));
  TEST_ASSERT_TRUE(Journal::anormale(Journal::Panique));
  TEST_ASSERT_TRUE(Journal::anormale(Journal::ChienDeGarde));
  TEST_ASSERT_TRUE(Journal::anormale(Journal::SousTension));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_une_boite_neuve_n_a_rien_a_signaler);
  RUN_TEST(test_un_demarrage_normal_n_use_pas_la_memoire);
  RUN_TEST(test_les_anomalies_se_comptent_et_survivent);
  RUN_TEST(test_un_plantage_en_boucle_plafonne);
  RUN_TEST(test_effacer_repart_de_zero);
  RUN_TEST(test_ce_qui_est_anormal);
  return UNITY_END();
}
