// Le bouton et la molette : ce que la main fait, et ce que la boite en comprend.
#include <unity.h>
#include "commandes.h"

constexpr int POT = 10, BOUTON = 18;

void setUp() { faux::raz(); }
void tearDown() {}

// Fait vivre la boucle pendant un temps donne, a la cadence de la vraie.
static Bouton::Appui tourner(Bouton& b, uint32_t ms) {
  Bouton::Appui vu = Bouton::Appui::Aucun;
  for (uint32_t t = 0; t < ms; t++) {
    faux::avancer(1);
    Bouton::Appui a = b.lire();
    if (a != Bouton::Appui::Aucun) vu = a;
  }
  return vu;
}

void test_appui_court() {
  Bouton b; b.begin(BOUTON);
  faux::numerique[BOUTON] = LOW;
  TEST_ASSERT_TRUE(tourner(b, 200) == Bouton::Appui::Aucun);   // rien tant qu'il est tenu
  faux::numerique[BOUTON] = HIGH;
  TEST_ASSERT_TRUE(tourner(b, 100) == Bouton::Appui::Court);
}

void test_appui_long_annonce_des_le_seuil() {
  Bouton b; b.begin(BOUTON);
  faux::numerique[BOUTON] = LOW;
  TEST_ASSERT_TRUE(tourner(b, 700) == Bouton::Appui::Long);
  // le relachement d'un long ne doit pas compter comme un court en plus
  faux::numerique[BOUTON] = HIGH;
  TEST_ASSERT_TRUE(tourner(b, 100) == Bouton::Appui::Aucun);
}

void test_rebond_ignore() {
  Bouton b; b.begin(BOUTON);
  // dix millisecondes de contact, moins que la stabilite exigee
  faux::numerique[BOUTON] = LOW;
  tourner(b, 10);
  faux::numerique[BOUTON] = HIGH;
  TEST_ASSERT_TRUE(tourner(b, 200) == Bouton::Appui::Aucun);
}

void test_rebonds_au_relachement() {
  Bouton b; b.begin(BOUTON);
  faux::numerique[BOUTON] = LOW;  tourner(b, 200);
  int courts = 0;
  // le contact rebondit cinq fois en s'ouvrant
  for (int i = 0; i < 5; i++) {
    faux::numerique[BOUTON] = HIGH; if (tourner(b, 5) == Bouton::Appui::Court) courts++;
    faux::numerique[BOUTON] = LOW;  if (tourner(b, 5) == Bouton::Appui::Court) courts++;
  }
  faux::numerique[BOUTON] = HIGH;
  if (tourner(b, 200) == Bouton::Appui::Court) courts++;
  TEST_ASSERT_EQUAL(1, courts);
}

// --- la molette

static void stabiliser(Potentiometre& p, uint32_t ms = 400) {
  for (uint32_t t = 0; t < ms; t++) { faux::avancer(1); p.lire(); }
}

void test_bornes_du_volume() {
  Potentiometre p;
  faux::analogique[POT] = 0;    p.begin(POT, 3, 21);
  TEST_ASSERT_EQUAL(3, p.niveau());
  faux::analogique[POT] = 4095; stabiliser(p);
  TEST_ASSERT_EQUAL(21, p.niveau());
  faux::analogique[POT] = 2048; stabiliser(p);
  TEST_ASSERT_EQUAL(12, p.niveau());
}

void test_butee_basse_reste_au_minimum() {
  // Mesure sur la carte : en butee basse la valeur brute flotte entre 0 et 80.
  Potentiometre p;
  faux::analogique[POT] = 0; p.begin(POT, 3, 21);
  for (int brut : {0, 80, 15, 60, 0, 80, 40}) {
    faux::analogique[POT] = brut; stabiliser(p, 100);
    TEST_ASSERT_EQUAL(3, p.niveau());
  }
}

void test_un_changement_bref_ne_compte_pas() {
  Potentiometre p;
  faux::analogique[POT] = 2048; p.begin(POT, 3, 21);
  faux::analogique[POT] = 4095; stabiliser(p, 30);    // moins que la stabilite exigee
  faux::analogique[POT] = 2048; stabiliser(p, 200);
  TEST_ASSERT_EQUAL(12, p.niveau());
}

// Une molette au repos ne doit rien dire. Posee pile entre deux crans, le bruit
// de l'ADC la faisait changer de niveau toute seule : chaque bascule passait
// pour une main sur la molette, et remettait a zero le delai de la boite
// oubliee, qui n'appelait donc jamais.
static int basculesAuRepos(int centre, int bruit, uint32_t ms) {
  Potentiometre p;
  faux::analogique[POT] = centre; p.begin(POT, 3, 21);
  stabiliser(p);
  uint32_t graine = 12345;
  int bascules = 0;
  for (uint32_t t = 0; t < ms; t++) {
    faux::avancer(1);
    if (t % 20 == 0) {       // une valeur neuve par echantillon de la molette
      graine = graine * 1664525u + 1013904223u;
      faux::analogique[POT] = centre + (int)((graine >> 16) % (2 * bruit + 1)) - bruit;
    }
    if (p.lire()) bascules++;
  }
  return bascules;
}

void test_molette_immobile_sur_une_frontiere() {
  // 2161 : la frontiere exacte entre les niveaux 12 et 13
  TEST_ASSERT_EQUAL(0, basculesAuRepos(2161, 12, 60000));
}

void test_molette_immobile_partout() {
  for (int centre = 150; centre < 4000; centre += 37)
    TEST_ASSERT_EQUAL_MESSAGE(0, basculesAuRepos(centre, 12, 5000), "molette immobile");
}

void test_chaque_niveau_reste_atteignable() {
  Potentiometre p;
  faux::analogique[POT] = 0; p.begin(POT, 3, 21);
  // montee lente puis descente lente : on doit passer par tous les crans
  bool vus[22] = {false};
  for (int brut = 0; brut <= 4095; brut += 5) { faux::analogique[POT] = brut; stabiliser(p, 100); vus[p.niveau()] = true; }
  TEST_ASSERT_EQUAL(21, p.niveau());
  for (int n = 3; n <= 21; n++) TEST_ASSERT_TRUE_MESSAGE(vus[n], "niveau saute a la montee");
  for (int brut = 4095; brut >= 0; brut -= 5) { faux::analogique[POT] = brut; stabiliser(p, 100); }
  TEST_ASSERT_EQUAL(3, p.niveau());
}

void test_le_minimum_se_retrouve_en_butee_basse() {
  // L'extinction se decide sur le niveau minimum, et la butee basse flotte
  // jusqu'a 80. Une molette descendue jusque-la doit rendre le minimum, quoi
  // que fasse l'hysteresis : sinon la boite ne s'eteint plus.
  for (int butee : {0, 40, 80}) {
    Potentiometre p;
    faux::analogique[POT] = 2000; p.begin(POT, 3, 21);
    for (int brut = 2000; brut >= butee; brut -= 20) { faux::analogique[POT] = brut; stabiliser(p, 60); }
    faux::analogique[POT] = butee; stabiliser(p, 200);
    TEST_ASSERT_EQUAL(3, p.niveau());
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_appui_court);
  RUN_TEST(test_appui_long_annonce_des_le_seuil);
  RUN_TEST(test_rebond_ignore);
  RUN_TEST(test_rebonds_au_relachement);
  RUN_TEST(test_bornes_du_volume);
  RUN_TEST(test_butee_basse_reste_au_minimum);
  RUN_TEST(test_un_changement_bref_ne_compte_pas);
  RUN_TEST(test_molette_immobile_sur_une_frontiere);
  RUN_TEST(test_molette_immobile_partout);
  RUN_TEST(test_chaque_niveau_reste_atteignable);
  RUN_TEST(test_le_minimum_se_retrouve_en_butee_basse);
  return UNITY_END();
}
