// La bibliotheque : quelle figurine joue quoi, et surtout ce qu'il en reste
// quand la carte refuse, quand le fichier est abime, ou quand un enfant coupe
// le courant au milieu d'une sauvegarde.
#include <unity.h>
#include "library.h"

fs::FS carte;

void setUp() { faux::raz(); carte = fs::FS(); }
void tearDown() {}

static const char* DEUX = R"({
  "version": 1, "volume": 15, "pose_requise": true,
  "figurines": {
    "04A1B2C3": { "nom": "Le loup", "pistes": ["/loup/1.mp3", "/loup/2.mp3"] },
    "04FFEE11": { "nom": "Radio", "aleatoire": true, "pistes": ["https://exemple.fr/direct"] },
    "04000000": { "nom": "Vide", "pistes": [] }
  },
  "defaut": { "nom": "Inconnue", "pistes": ["/systeme/inconnue.mp3"] }
})";

void test_lecture_d_un_fichier_complet() {
  carte.fichiers["/library.json"] = DEUX;
  Library b;
  TEST_ASSERT_TRUE(b.charger(carte));
  TEST_ASSERT_EQUAL(2, b.nombre());          // la figurine sans piste ne compte pas
  TEST_ASSERT_TRUE(b.poseRequise());
  const Figurine* loup = b.explicite("04A1B2C3");
  TEST_ASSERT_NOT_NULL(loup);
  TEST_ASSERT_EQUAL_STRING("Le loup", loup->nom.c_str());
  TEST_ASSERT_EQUAL(2, loup->pistes.size());
  TEST_ASSERT_FALSE(loup->aleatoire);
  TEST_ASSERT_TRUE(b.explicite("04FFEE11")->aleatoire);
}

void test_figurine_inconnue_et_defaut() {
  carte.fichiers["/library.json"] = DEUX;
  Library b; b.charger(carte);
  TEST_ASSERT_NULL(b.explicite("DEADBEEF"));
  const Figurine* f = b.pour("DEADBEEF");
  TEST_ASSERT_NOT_NULL(f);
  TEST_ASSERT_EQUAL_STRING("Inconnue", f->nom.c_str());

  carte.fichiers["/library.json"] = R"({"figurines": {}})";
  Library sans; sans.charger(carte);
  TEST_ASSERT_NULL(sans.pour("DEADBEEF"));   // pas de defaut : rien, pas de plantage
}

void test_volume_borne() {
  carte.fichiers["/library.json"] = R"({"volume": 200, "figurines": {}})";
  Library b; b.charger(carte);
  TEST_ASSERT_EQUAL(21, b.volume());
}

void test_fichier_absent_se_cree() {
  Library b;
  TEST_ASSERT_FALSE(b.charger(carte));
  TEST_ASSERT_TRUE(b.modifiable());          // rien a perdre, on peut ecrire
  TEST_ASSERT_TRUE(b.sauver(carte));
  TEST_ASSERT_TRUE(carte.exists("/library.json"));
  Library relue;
  TEST_ASSERT_TRUE(relue.charger(carte));
  TEST_ASSERT_EQUAL(0, relue.nombre());
}

void test_un_fichier_abime_n_est_jamais_ecrase() {
  // C'est la garde la plus importante du module : un JSON illisible contient
  // encore toutes les associations de la famille, a un caractere pres.
  const std::string abime = R"({"figurines": {"04A1B2C3": {"nom": "Le loup", "pistes": ["/a.mp3")";
  carte.fichiers["/library.json"] = abime;
  Library b;
  TEST_ASSERT_FALSE(b.charger(carte));
  TEST_ASSERT_FALSE(b.modifiable());
  b.associer("04FFEE11", "Nouvelle", {"/b.mp3"});
  TEST_ASSERT_FALSE(b.sauver(carte));
  TEST_ASSERT_EQUAL_STRING(abime.c_str(), carte.fichiers["/library.json"].c_str());
  TEST_ASSERT_FALSE(carte.exists("/library.json.tmp"));
}

void test_aller_retour() {
  Library b; b.charger(carte);
  b.associer("04A1B2C3", "Le loup", {"/loup/1.mp3", "/loup/2.mp3"});
  b.associer("04FFEE11", "", {"https://exemple.fr/direct"}, true);
  b.poseRequise(true);
  TEST_ASSERT_TRUE(b.sauver(carte));
  TEST_ASSERT_FALSE(carte.exists("/library.json.tmp"));

  Library relue;
  TEST_ASSERT_TRUE(relue.charger(carte));
  TEST_ASSERT_EQUAL(2, relue.nombre());
  TEST_ASSERT_TRUE(relue.poseRequise());
  TEST_ASSERT_EQUAL_STRING("/loup/2.mp3", relue.explicite("04A1B2C3")->pistes[1].c_str());
  TEST_ASSERT_EQUAL_STRING("sans nom", relue.explicite("04FFEE11")->nom.c_str());
  TEST_ASSERT_TRUE(relue.explicite("04FFEE11")->aleatoire);
}

void test_dissocier() {
  carte.fichiers["/library.json"] = DEUX;
  Library b; b.charger(carte);
  TEST_ASSERT_TRUE(b.dissocier("04A1B2C3"));
  TEST_ASSERT_FALSE(b.dissocier("04A1B2C3"));
  TEST_ASSERT_NULL(b.explicite("04A1B2C3"));
  TEST_ASSERT_NOT_NULL(b.pour("04A1B2C3"));  // retombe sur le defaut
}

// --- les coupures de courant

void test_coupure_avant_la_suppression_l_ancien_fait_foi() {
  // Les deux fichiers sont la : le temporaire est peut-etre tronque.
  carte.fichiers["/library.json"]     = DEUX;
  carte.fichiers["/library.json.tmp"] = R"({"figurines": {"04A1)";
  Library b;
  TEST_ASSERT_TRUE(b.charger(carte));
  TEST_ASSERT_EQUAL(2, b.nombre());
  TEST_ASSERT_FALSE(carte.exists("/library.json.tmp"));
}

void test_coupure_entre_suppression_et_renommage() {
  // Seul le temporaire reste : il a ete ferme complet avant la suppression.
  carte.fichiers["/library.json.tmp"] = DEUX;
  Library b;
  TEST_ASSERT_TRUE(b.charger(carte));
  TEST_ASSERT_EQUAL(2, b.nombre());
  TEST_ASSERT_TRUE(carte.exists("/library.json"));
  TEST_ASSERT_FALSE(carte.exists("/library.json.tmp"));
}

// --- la carte qui refuse

void test_carte_qui_refuse_l_ecriture_garde_l_ancien() {
  carte.fichiers["/library.json"] = DEUX;
  Library b; b.charger(carte);
  b.associer("04112233", "Nouvelle", {"/n.mp3"});
  carte.refuseEcriture = true;
  TEST_ASSERT_FALSE(b.sauver(carte));
  TEST_ASSERT_EQUAL_STRING(DEUX, carte.fichiers["/library.json"].c_str());
  TEST_ASSERT_FALSE(carte.exists("/library.json.tmp"));
}

void test_carte_qui_refuse_le_renommage_ne_perd_rien() {
  // Le cas mechant : l'ancien est deja supprime quand le renommage echoue. Les
  // associations ne doivent pas disparaitre pour autant : le temporaire, lui,
  // est complet, et le prochain demarrage doit le retrouver.
  carte.fichiers["/library.json"] = DEUX;
  Library b; b.charger(carte);
  b.associer("04112233", "Nouvelle", {"/n.mp3"});
  carte.refuseRenommage = true;
  TEST_ASSERT_FALSE(b.sauver(carte));
  carte.refuseRenommage = false;

  Library relue;
  TEST_ASSERT_TRUE(relue.charger(carte));
  TEST_ASSERT_EQUAL(3, relue.nombre());
}

void test_le_volume_maximum_survit_a_un_redemarrage() {
  Library b; b.charger(carte);
  TEST_ASSERT_EQUAL(21, b.volumeMax());        // par defaut, rien n'est bride
  b.volumeMax(12);
  TEST_ASSERT_TRUE(b.sauver(carte));
  Library apres;
  TEST_ASSERT_TRUE(apres.charger(carte));
  TEST_ASSERT_EQUAL(12, apres.volumeMax());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_le_volume_maximum_survit_a_un_redemarrage);
  RUN_TEST(test_lecture_d_un_fichier_complet);
  RUN_TEST(test_figurine_inconnue_et_defaut);
  RUN_TEST(test_volume_borne);
  RUN_TEST(test_fichier_absent_se_cree);
  RUN_TEST(test_un_fichier_abime_n_est_jamais_ecrase);
  RUN_TEST(test_aller_retour);
  RUN_TEST(test_dissocier);
  RUN_TEST(test_coupure_avant_la_suppression_l_ancien_fait_foi);
  RUN_TEST(test_coupure_entre_suppression_et_renommage);
  RUN_TEST(test_carte_qui_refuse_l_ecriture_garde_l_ancien);
  RUN_TEST(test_carte_qui_refuse_le_renommage_ne_perd_rien);
  return UNITY_END();
}
