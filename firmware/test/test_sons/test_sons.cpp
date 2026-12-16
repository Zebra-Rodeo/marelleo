// Les sons graves dans le micrologiciel : le decodeur de la boite doit rendre,
// au bit pres, ce que l'outil a entendu en les fabriquant.
#include <unity.h>
#include "adpcm.h"
#include "sons.h"

void setUp() {}
void tearDown() {}

static const Son* TOUS[] = {&SON_ACCUEIL, &SON_ADIEU, &SON_EFFACE, &SON_OUBLI, &SON_CHARGEMENT, &SON_BATTERIE};

void test_le_decodeur_rend_ce_que_l_outil_a_code() {
  for (const Son* s : TOUS) {
    Adpcm d;
    uint32_t somme = 0;
    for (uint32_t n = 0; n < s->echantillons; n++) somme += (uint16_t)d.suivant(s->adpcm, n);
    TEST_ASSERT_EQUAL_UINT32(s->somme, somme);
  }
}

// Un son qui commence ou finit en pleine amplitude claque dans le haut-parleur.
void test_chaque_son_commence_et_finit_dans_le_silence() {
  for (const Son* s : TOUS) {
    Adpcm d;
    int16_t premier = 0, dernier = 0;
    for (uint32_t n = 0; n < s->echantillons; n++) {
      const int16_t e = d.suivant(s->adpcm, n);
      if (n == 0) premier = e;
      dernier = e;
    }
    TEST_ASSERT_INT_WITHIN(600, 0, premier);
    TEST_ASSERT_INT_WITHIN(600, 0, dernier);
  }
}

void test_aucun_son_ne_sature_ni_ne_se_tait() {
  for (const Son* s : TOUS) {
    Adpcm d;
    int32_t crete = 0;
    for (uint32_t n = 0; n < s->echantillons; n++) {
      int32_t e = d.suivant(s->adpcm, n);
      if (e < 0) e = -e;
      if (e > crete) crete = e;
    }
    TEST_ASSERT_GREATER_THAN(20000, crete);   // assez fort pour etre entendu
    TEST_ASSERT_LESS_THAN(32767, crete);      // sans jamais toucher le plafond
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_le_decodeur_rend_ce_que_l_outil_a_code);
  RUN_TEST(test_chaque_son_commence_et_finit_dans_le_silence);
  RUN_TEST(test_aucun_son_ne_sature_ni_ne_se_tait);
  return UNITY_END();
}
