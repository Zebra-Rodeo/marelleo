// La memoire non volatile, en memoire vive. Elle est commune a toutes les
// instances, comme la vraie : ce qu'un objet y grave, le suivant le relit, et
// c'est ce qui permet de simuler un redemarrage. Elle compte ses ecritures,
// parce que l'usure de la flash est une des choses qu'on veut tenir.
#pragma once
#include <Arduino.h>
#include <map>
#include <string>

namespace faux {
  inline std::map<std::string, uint8_t> nvs;
  inline unsigned ecrituresNvs = 0;
}

class Preferences {
public:
  bool begin(const char* espace, bool = false) { _espace = espace; return true; }
  void end() {}
  uint8_t getUChar(const char* cle, uint8_t defaut = 0) {
    auto i = faux::nvs.find(_espace + "/" + cle);
    return i == faux::nvs.end() ? defaut : i->second;
  }
  size_t putUChar(const char* cle, uint8_t v) {
    faux::nvs[_espace + "/" + cle] = v; faux::ecrituresNvs++; return 1;
  }
private:
  std::string _espace;
};
