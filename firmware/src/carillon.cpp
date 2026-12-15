#include "carillon.h"
#include <driver/i2s_std.h>
#include <math.h>
#include <string.h>

namespace {
  constexpr uint32_t ECH = 44100;        // frequence d'echantillonnage
  constexpr size_t   BLOC = 256;         // trames ecrites d'un coup

  struct Note { float hertz; uint16_t ms; };

  // Une quinte montante, courte. Assez pour etre reconnue d'une piece a cote,
  // assez breve pour ne pas agacer celui qui rallume la boite dix fois.
  const Note BONJOUR[] = {{587.33f, 110}, {880.00f, 190}};

  // La meme a l'envers : on descend la quinte, et la note longue est en bas.
  // Une phrase qui finit en descendant se lit comme une fin, sans qu'on ait
  // rien a expliquer a personne.
  const Note ADIEU[] = {{880.00f, 110}, {587.33f, 190}};

  // Quatre notes qui montent : le WiFi vient d'etre oublie. Rien a voir avec
  // les deux autres, pour qu'on sache sans regarder que le geste a pris, sur
  // une boite montee dont on ne voit pas la LED.
  const Note EFFACE[] = {{587.33f, 90}, {739.99f, 90}, {880.00f, 90}, {1174.66f, 220}};

  // Les bords d'une note doivent monter et descendre : un signal qui demarre a
  // pleine amplitude claque dans le haut-parleur.
  float enveloppe(uint32_t n, uint32_t total) {
    const uint32_t montee = ECH / 200;          // 5 ms
    const uint32_t chute  = ECH / 25;           // 40 ms
    if (n < montee)          return (float)n / montee;
    if (n + chute > total)   return (float)(total - n) / chute;
    return 1.0f;
  }
}

namespace {
void jouer(const Note* air, size_t notes,
           uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  i2s_chan_handle_t tx = nullptr;
  i2s_chan_config_t canal = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
  canal.dma_desc_num  = 4;
  canal.dma_frame_num = BLOC;
  if (i2s_new_channel(&canal, &tx, nullptr) != ESP_OK) return;

  i2s_std_config_t format = {
    .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(ECH),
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

  // Le carillon suit la molette : une boite rallumee a trois heures du matin
  // ne doit pas reveiller la maison. Le plancher evite qu'il devienne inaudible
  // et donc inutile.
  float ampleur = volumeMax ? (float)volume / volumeMax : 1.0f;
  if (ampleur < 0.25f) ampleur = 0.25f;
  const float crete = 9000.0f * ampleur;        // sur 32767

  static int16_t tampon[BLOC * 2];
  for (size_t k = 0; k < notes; k++) {
    const Note& note = air[k];
    const uint32_t total = (uint32_t)ECH * note.ms / 1000;
    const float pas = 2.0f * (float)M_PI * note.hertz / ECH;
    uint32_t n = 0;
    while (n < total) {
      size_t trames = min((uint32_t)BLOC, total - n);
      for (size_t i = 0; i < trames; i++, n++) {
        int16_t v = (int16_t)(sinf(pas * n) * enveloppe(n, total) * crete);
        tampon[i * 2] = tampon[i * 2 + 1] = v;
      }
      size_t ecrits = 0;
      i2s_channel_write(tx, tampon, trames * 2 * sizeof(int16_t), &ecrits, 200);
    }
  }

  // Un silence final, le temps que le DMA vide ce qui reste : sans lui, couper
  // le canal tronque la derniere note et laisse un claquement.
  memset(tampon, 0, sizeof tampon);
  for (int i = 0; i < 8; i++) {
    size_t ecrits = 0;
    i2s_channel_write(tx, tampon, sizeof tampon, &ecrits, 200);
  }

  i2s_channel_disable(tx);
  i2s_del_channel(tx);
}
}  // namespace

// --- le signal de chargement, ecrit une fois sur la carte

namespace {
void ecrire32(uint8_t* p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
void ecrire16(uint8_t* p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
}

namespace {
// Une phrase a graver : des notes et des silences, hertz nul valant silence.
struct Temps { float hertz; uint16_t ms; };

bool ecrireWav(fs::FS& fs, const char* chemin, const Temps* phrase, size_t n, float crete) {
  uint32_t trames = 0;
  for (size_t i = 0; i < n; i++) trames += (uint32_t)ECH * phrase[i].ms / 1000;
  const uint32_t octets = trames * 2;             // mono, 16 bits

  // On compare la taille plutot que l'existence : une phrase qui change de
  // forme doit se regraver sur les boites deja en service.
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
  ecrire32(entete + 24, ECH);
  ecrire32(entete + 28, ECH * 2);                 // octets par seconde
  ecrire16(entete + 32, 2);                       // alignement de trame
  ecrire16(entete + 34, 16);                      // bits par echantillon
  memcpy(entete + 36, "data", 4);
  ecrire32(entete + 40, octets);

  File f = fs.open(chemin, "w", true);
  if (!f) return false;
  if (f.write(entete, sizeof entete) != sizeof entete) { f.close(); return false; }

  static int16_t tampon[BLOC];
  for (size_t i = 0; i < n; i++) {
    const uint32_t total = (uint32_t)ECH * phrase[i].ms / 1000;
    const float pas = 2.0f * (float)M_PI * phrase[i].hertz / ECH;
    for (uint32_t m = 0; m < total; ) {
      size_t k = 0;
      while (k < BLOC && m < total) {
        tampon[k++] = phrase[i].hertz > 0
                    ? (int16_t)(sinf(pas * m) * enveloppe(m, total) * crete) : 0;
        m++;
      }
      if (f.write((uint8_t*)tampon, k * 2) != k * 2) { f.close(); fs.remove(chemin); return false; }
    }
  }
  f.close();
  return true;
}
}  // namespace

// Trois notes qui montent, precedees d'un silence. L'ampli sort de sa veille
// quand on leve sa broche SD : les premieres millisecondes partent dans ce
// reveil, et une note unique de 90 ms y laissait la moitie d'elle-meme.
bool ecrireSignal(fs::FS& fs, const char* chemin) {
  static const Temps PHRASE[] = {
    {0.0f, 60}, {587.33f, 110}, {0.0f, 80}, {739.99f, 110}, {0.0f, 80}, {880.00f, 150},
  };
  return ecrireWav(fs, chemin, PHRASE, sizeof PHRASE / sizeof *PHRASE, 7000.0f);
}

// L'appel de la boite qu'on a oublie d'eteindre. Une tierce mineure
// descendante, sol puis mi : c'est l'intervalle qu'on chante d'une piece a
// l'autre pour appeler quelqu'un, et il ne ressemble a aucune alarme. Repete
// deux fois pour qu'on le reconnaisse comme une demande et non comme un hoquet.
bool ecrireRappel(fs::FS& fs, const char* chemin) {
  static const Temps PHRASE[] = {
    {0.0f, 60},  {783.99f, 180}, {0.0f, 40}, {659.25f, 260},
    {0.0f, 220}, {783.99f, 180}, {0.0f, 40}, {659.25f, 320},
  };
  return ecrireWav(fs, chemin, PHRASE, sizeof PHRASE / sizeof *PHRASE, 8500.0f);
}

void carillon(uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  jouer(BONJOUR, sizeof BONJOUR / sizeof *BONJOUR, bclk, lrc, dout, volume, volumeMax);
}

void carillonEfface(uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  jouer(EFFACE, sizeof EFFACE / sizeof *EFFACE, bclk, lrc, dout, volume, volumeMax);
}

void carillonAdieu(uint8_t bclk, uint8_t lrc, uint8_t dout, uint8_t volume, uint8_t volumeMax) {
  jouer(ADIEU, sizeof ADIEU / sizeof *ADIEU, bclk, lrc, dout, volume, volumeMax);
}
