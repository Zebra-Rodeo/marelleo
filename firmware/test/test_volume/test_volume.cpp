// Le volume maximum : la molette garde sa course, l'echelle se retend.
#include <unity.h>
#include "volume.h"

constexpr uint8_t MIN = 3, MAX = 21;

void setUp() {}
void tearDown() {}

void test_sans_plafond_rien_ne_change() {
  for (uint8_t n = MIN; n <= MAX; n++) TEST_ASSERT_EQUAL(n, plafonner(n, MIN, MAX, MAX));
}

void test_les_butees() {
  for (uint8_t p = PLAFOND_MIN; p <= MAX; p++) {
    TEST_ASSERT_EQUAL(MIN, plafonner(MIN, MIN, MAX, p));   // en bas, toujours le minimum
    TEST_ASSERT_EQUAL(p,   plafonner(MAX, MIN, MAX, p));   // en haut, exactement le plafond
  }
}

void test_jamais_au_dessus_du_plafond_et_jamais_en_reculant() {
  for (uint8_t p = PLAFOND_MIN; p <= MAX; p++) {
    uint8_t avant = MIN;
    for (uint8_t n = MIN; n <= MAX; n++) {
      const uint8_t v = plafonner(n, MIN, MAX, p);
      TEST_ASSERT_LESS_OR_EQUAL(p, v);
      TEST_ASSERT_GREATER_OR_EQUAL(avant, v);   // monter la molette ne baisse jamais le son
      avant = v;
    }
  }
}

void test_un_plafond_absurde_est_ramene_dans_les_bornes() {
  TEST_ASSERT_EQUAL(PLAFOND_MIN, plafonner(MAX, MIN, MAX, 0));   // jamais une boite muette
  TEST_ASSERT_EQUAL(MAX, plafonner(MAX, MIN, MAX, 200));
  TEST_ASSERT_EQUAL(PLAFOND_MIN, bornerPlafond(2, MAX));
  TEST_ASSERT_EQUAL(MAX, bornerPlafond(99, MAX));
}

void test_a_mi_course_on_est_a_mi_chemin() {
  TEST_ASSERT_EQUAL(8, plafonner(12, MIN, MAX, 13));   // (12-3)/18 de (13-3) = 5, plus 3
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_sans_plafond_rien_ne_change);
  RUN_TEST(test_les_butees);
  RUN_TEST(test_jamais_au_dessus_du_plafond_et_jamais_en_reculant);
  RUN_TEST(test_un_plafond_absurde_est_ramene_dans_les_bornes);
  RUN_TEST(test_a_mi_course_on_est_a_mi_chemin);
  return UNITY_END();
}
