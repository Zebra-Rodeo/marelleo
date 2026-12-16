// Le decodeur ADPCM IMA : quatre bits par echantillon au lieu de seize.
//
// Les sons de la boite, accueil, au revoir, rappel, vivent dans le
// micrologiciel pour ne pas dependre de la carte SD. En PCM ils peseraient
// quatre cents kilo-octets, pris sur la place qu'il reste pour les mises a
// jour ; ainsi compresses, cent. Le codeur est dans tools/fabriquer-sons.py et
// fait exactement le meme calcul, ce que le test verifie au bit pres.
#pragma once
#include <Arduino.h>

class Adpcm {
public:
  // Un quartet entre, un echantillon sort.
  int16_t suivant(uint8_t quartet) {
    static const uint16_t PAS[89] = {
      7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
      97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
      724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
      4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
      18500, 20350, 22385, 24623, 27086, 29794, 32767};
    static const int8_t SAUT[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    const int32_t pas = PAS[_index];
    int32_t ecart = pas >> 3;
    if (quartet & 1) ecart += pas >> 2;
    if (quartet & 2) ecart += pas >> 1;
    if (quartet & 4) ecart += pas;
    _valeur += (quartet & 8) ? -ecart : ecart;
    if (_valeur > 32767)  _valeur = 32767;
    if (_valeur < -32768) _valeur = -32768;
    _index += SAUT[quartet & 7];
    if (_index < 0)  _index = 0;
    if (_index > 88) _index = 88;
    return (int16_t)_valeur;
  }

  // L'echantillon numero n d'un son range a deux par octet, le premier dans
  // les quatre bits de poids faible. A appeler dans l'ordre, depuis zero.
  int16_t suivant(const uint8_t* adpcm, uint32_t n) {
    const uint8_t octet = pgm_read_byte(adpcm + n / 2);
    return suivant((n & 1) ? (uint8_t)(octet >> 4) : (uint8_t)(octet & 0x0F));
  }

private:
  int32_t _valeur = 0;
  int8_t  _index = 0;
};
