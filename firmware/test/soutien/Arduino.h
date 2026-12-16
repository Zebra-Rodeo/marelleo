// Un faux Arduino, pour compiler la logique de la boite sur l'ordinateur.
//
// Les tests ne verifient pas le materiel : ils verifient les decisions. Tout ce
// que le code demande au monde, l'heure, une broche, une tension, passe par
// ici, et le test le regle a la main. Le temps n'avance que si on l'avance.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

constexpr int INPUT = 0, OUTPUT = 1, INPUT_PULLUP = 2, INPUT_PULLDOWN = 3;
constexpr int LOW = 0, HIGH = 1;
constexpr int ADC_11db = 3;

namespace faux {
  inline uint32_t maintenant = 0;                 // millis(), regle par le test
  inline std::map<int, int> numerique;            // digitalRead par broche
  inline std::map<int, int> ecrit;                // dernier digitalWrite par broche
  inline std::map<int, int> analogique;           // analogRead par broche
  inline std::map<int, int> millivolts;           // analogReadMilliVolts par broche
  inline void raz() {
    maintenant = 0; numerique.clear(); ecrit.clear(); analogique.clear(); millivolts.clear();
  }
  inline void avancer(uint32_t ms) { maintenant += ms; }
}

inline uint32_t millis() { return faux::maintenant; }
inline void delay(uint32_t ms) { faux::maintenant += ms; }
inline void pinMode(int, int) {}
inline int  digitalRead(int pin) { auto i = faux::numerique.find(pin); return i == faux::numerique.end() ? HIGH : i->second; }
inline void digitalWrite(int pin, int v) { faux::ecrit[pin] = v; }
inline int  analogRead(int pin) { return faux::analogique[pin]; }
inline int  analogReadMilliVolts(int pin) { return faux::millivolts[pin]; }
inline void analogSetPinAttenuation(int, int) {}

template <typename T, typename A, typename B>
constexpr T constrain(T v, A bas, B haut) { return v < (T)bas ? (T)bas : (v > (T)haut ? (T)haut : v); }
using std::abs;
using std::min;
using std::max;

// La chaine d'Arduino, reduite a ce que le code de la boite en demande.
class String : public std::string {
public:
  String() = default;
  String(const char* s) : std::string(s ? s : "") {}
  String(const std::string& s) : std::string(s) {}
  String(char c) : std::string(1, c) {}
  explicit String(int v) : std::string(std::to_string(v)) {}
  explicit String(unsigned v) : std::string(std::to_string(v)) {}
  explicit String(long v) : std::string(std::to_string(v)) {}
  explicit String(unsigned long v) : std::string(std::to_string(v)) {}

  bool startsWith(const String& p) const { return rfind(p, 0) == 0; }
  bool endsWith(const String& p) const {
    return size() >= p.size() && compare(size() - p.size(), p.size(), p) == 0;
  }
  int indexOf(char c, size_t de = 0) const { auto p = find(c, de); return p == npos ? -1 : (int)p; }
  int indexOf(const String& s, size_t de = 0) const { auto p = find(s, de); return p == npos ? -1 : (int)p; }
  String substring(size_t de) const { return de >= size() ? String() : String(substr(de)); }
  String substring(size_t de, size_t a) const { return de >= size() || a <= de ? String() : String(substr(de, a - de)); }
  long toInt() const { return atol(c_str()); }
  void trim() {
    const char* blancs = " \t\r\n";
    erase(0, find_first_not_of(blancs));
    auto f = find_last_not_of(blancs);
    if (f == npos) clear(); else erase(f + 1);
  }
  String& operator+=(const String& s) { append(s); return *this; }
  String& operator+=(const char* s) { append(s ? s : ""); return *this; }
  String& operator+=(char c) { push_back(c); return *this; }
};
inline String operator+(const String& a, const String& b) { String r(a); r.append(b); return r; }
inline String operator+(const String& a, const char* b) { String r(a); r.append(b ? b : ""); return r; }
inline String operator+(const char* a, const String& b) { String r(a); r.append(b); return r; }

// Le port serie : ce que la boite raconte est garde, un test peut le relire.
struct FauxSerie {
  std::string journal;
  void begin(unsigned long) {}
  int  available() { return 0; }
  int  read() { return -1; }
  void printf(const char* format, ...) {
    char tampon[512];
    va_list a; va_start(a, format); vsnprintf(tampon, sizeof tampon, format, a); va_end(a);
    journal += tampon;
  }
  void println(const char* s = "") { journal += s; journal += '\n'; }
  void println(const String& s) { journal += s; journal += '\n'; }
  void print(const char* s) { journal += s; }
};
inline FauxSerie Serial;

// La memoire programme : sur l'ordinateur, c'est de la memoire comme une autre.
#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#endif
