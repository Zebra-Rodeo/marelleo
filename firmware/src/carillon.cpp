#include "carillon.h"
#include "adpcm.h"
#include "sons.h"
#include <driver/i2s_std.h>
#include <string.h>

namespace {
  constexpr size_t BLOC = 256;           // trames ecrites d'un coup

  // L'ampli sort de sa veille quand on leve sa broche SD : les premieres
  // millisecondes partent dans ce reveil. On les lui donne en silence, sinon
  // c'est l'attaque du son qui y passe.
  constexpr uint32_t REVEIL_AMPLI_MS = 60;

  // Les sons sont graves a un decibel et demi de la pleine echelle. Joues tels
  // quels, molette au maximum, ils seraient plus forts que les histoires.
  constexpr float NIVEAU = 0.7f;

// Joue un son du micrologiciel sur son propre canal I2S, qu'il rend en partant.
void jouer(const Son& son, uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  i2s_chan_handle_t tx = nullptr;
  i2s_chan_config_t canal = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  canal.dma_desc_num  = 4;
  canal.dma_frame_num = BLOC;
  if (i2s_new_channel(&canal, &tx, nullptr) != ESP_OK) return;

  i2s_std_config_t format = {
    .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SONS_HZ),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)bclk,
      .ws   = (gpio_num_t)lrc,
      .dout = (gpio_num_t)dout,
      .din  = I2S_GPIO_UNUSED,
      .invert_flags = {false, false, false},
    },
  };
  if (i2s_channel_init_std_mode(tx, &format) != ESP_OK) { i2s_del_channel(tx); return; }
  if (i2s_channel_enable(tx) != ESP_OK)                 { i2s_del_channel(tx); return; }

  // Le son suit la molette : une boite rallumee a trois heures du matin ne doit
  // pas reveiller la maison. Le plancher evite qu'il devienne inaudible et donc
  // inutile.
  float ampleur = volumeMax ? (float)volume / volumeMax : 1.0f;
  if (ampleur < 0.25f) ampleur = 0.25f;
  const int32_t gain = (int32_t)(ampleur * NIVEAU * 256.0f);   // en 1/256

  static int16_t tampon[BLOC * 2];
  size_t ecrits = 0;

  memset(tampon, 0, sizeof tampon);
  for (uint32_t reste = SONS_HZ * REVEIL_AMPLI_MS / 1000; reste; ) {
    const size_t trames = min((uint32_t)BLOC, reste);
    i2s_channel_write(tx, tampon, trames * 2 * sizeof(int16_t), &ecrits, 200);
    reste -= trames;
  }

  Adpcm decodeur;
  for (uint32_t n = 0; n < son.echantillons; ) {
    const size_t trames = min((uint32_t)BLOC, son.echantillons - n);
    for (size_t i = 0; i < trames; i++, n++) {
      const int16_t v = (int16_t)((decodeur.suivant(son.adpcm, n) * gain) >> 8);
      tampon[i * 2] = tampon[i * 2 + 1] = v;
    }
    i2s_channel_write(tx, tampon, trames * 2 * sizeof(int16_t), &ecrits, 200);
  }

  // Un silence final, le temps que le DMA vide ce qui reste : sans lui, couper
  // le canal tronque la fin du son et laisse un claquement.
  memset(tampon, 0, sizeof tampon);
  for (int i = 0; i < 8; i++) i2s_channel_write(tx, tampon, sizeof tampon, &ecrits, 200);

  i2s_channel_disable(tx);
  i2s_del_channel(tx);
}

void ecrire32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
void ecrire16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }

// Grave un son sur la carte, en WAV, pour que la bibliotheque audio le joue
// comme n'importe quel fichier : `fois` fois de suite, `silenceMs` entre deux.
bool ecrireWav(fs::FS& fs, const char* chemin, const Son& son, uint8_t fois, uint32_t silenceMs) {
  const uint32_t tete    = SONS_HZ * REVEIL_AMPLI_MS / 1000;
  const uint32_t silence = SONS_HZ * silenceMs / 1000;
  const uint32_t trames  = tete + son.echantillons * fois + silence * (fois - 1);
  const uint32_t octets  = trames * 2;            // mono, 16 bits

  // On compare la taille plutot que l'existence : un son qui change doit se
  // regraver sur les boites deja en service. Deux sons differents de meme
  // duree a l'echantillon pres passeraient au travers ; changer la coupe d'un
  // centieme de seconde suffit a l'eviter.
  if (fs.exists(chemin)) {
    File ancien = fs.open(chemin, "r");
    const size_t taille = ancien ? ancien.size() : 0;
    if (ancien) ancien.close();
    if (taille == octets + 44) return true;
    fs.remove(chemin);
  }
  fs.mkdir("/systeme");

  uint8_t entete[44] = {'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' '};
  ecrire32(entete + 4,  36 + octets);
  ecrire32(entete + 16, 16);                      // taille du bloc fmt
  ecrire16(entete + 20, 1);                       // PCM
  ecrire16(entete + 22, 1);                       // un canal
  ecrire32(entete + 24, SONS_HZ);
  ecrire32(entete + 28, SONS_HZ * 2);             // octets par seconde
  ecrire16(entete + 32, 2);                       // alignement de trame
  ecrire16(entete + 34, 16);                      // bits par echantillon
  memcpy(entete + 36, "data", 4);
  ecrire32(entete + 40, octets);

  File f = fs.open(chemin, "w", true);
  if (!f) return false;
  if (f.write(entete, sizeof entete) != sizeof entete) { f.close(); return false; }

  static int16_t tampon[BLOC];
  const int32_t gain = (int32_t)(NIVEAU * 256.0f);
  auto graver = [&](size_t k) { return f.write((uint8_t*)tampon, k * 2) == k * 2; };
  auto silencer = [&](uint32_t combien) {
    memset(tampon, 0, sizeof tampon);
    while (combien) {
      const size_t k = min((uint32_t)BLOC, combien);
      if (!graver(k)) return false;
      combien -= k;
    }
    return true;
  };

  bool bon = silencer(tete);
  for (uint8_t tour = 0; bon && tour < fois; tour++) {
    if (tour) bon = silencer(silence);
    Adpcm decodeur;
    for (uint32_t n = 0; bon && n < son.echantillons; ) {
      size_t k = 0;
      while (k < BLOC && n < son.echantillons) tampon[k++] = (int16_t)((decodeur.suivant(son.adpcm, n++) * gain) >> 8);
      bon = graver(k);
    }
  }
  f.close();
  if (!bon) fs.remove(chemin);
  return bon;
}
}  // namespace

bool ecrireSignal(fs::FS& fs, const char* chemin) { return ecrireWav(fs, chemin, SON_CHARGEMENT, 1, 0); }

// Deux fois, a une seconde d'ecart : une fois se prend pour un hoquet, deux
// pour une demande.
bool ecrireRappel(fs::FS& fs, const char* chemin) { return ecrireWav(fs, chemin, SON_OUBLI, 2, 950); }

void carillon(uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  jouer(SON_ACCUEIL, bclk, lrc, dout, volume, volumeMax);
}

void carillonBatterie(uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  jouer(SON_BATTERIE, bclk, lrc, dout, volume, volumeMax);
}

void carillonEfface(uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  jouer(SON_EFFACE, bclk, lrc, dout, volume, volumeMax);
}

void carillonAdieu(uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  jouer(SON_ADIEU, bclk, lrc, dout, volume, volumeMax);
}
