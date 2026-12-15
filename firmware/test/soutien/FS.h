// Un systeme de fichiers en memoire, avec les memes gestes que celui de la
// carte : ouvrir, lire, ecrire, renommer, supprimer. Il sait aussi tomber en
// panne sur commande, pour verifier ce que la boite fait d'une carte qui refuse.
#pragma once
#include <Arduino.h>
#include <map>
#include <string>

namespace fs {

class FS;

class File {
public:
  File() = default;
  explicit operator bool() const { return _ouvert; }
  size_t size() const { return _lu.size(); }
  void close() { _ouvert = false; }
  // lecture, au format qu'ArduinoJson sait consommer
  int read() { return _pos < _lu.size() ? (uint8_t)_lu[_pos++] : -1; }
  size_t readBytes(char* tampon, size_t n) {
    n = std::min(n, _lu.size() - _pos);
    memcpy(tampon, _lu.data() + _pos, n); _pos += n; return n;
  }
  // ecriture, au format qu'ArduinoJson sait produire
  size_t write(uint8_t c) { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n);

private:
  friend class FS;
  bool        _ouvert = false;
  std::string _lu;            // copie du contenu, pour la lecture
  size_t      _pos = 0;
  FS*         _fs = nullptr;  // non nul en ecriture
  std::string _chemin;
};

class FS {
public:
  std::map<std::string, std::string> fichiers;
  bool refuseEcriture  = false;    // la carte n'accepte plus un octet
  bool refuseRenommage = false;
  bool refuseOuverture = false;

  bool exists(const String& chemin) { return fichiers.count(chemin) > 0; }
  bool remove(const String& chemin) { return fichiers.erase(chemin) > 0; }
  bool mkdir(const String&) { return true; }
  bool rename(const char* de, const char* vers) {
    if (refuseRenommage || !fichiers.count(de) || fichiers.count(vers)) return false;
    fichiers[vers] = fichiers[de]; fichiers.erase(de); return true;
  }
  File open(const String& chemin, const char* mode = "r", bool = false) {
    File f;
    if (refuseOuverture) return f;
    if (mode[0] == 'w') {
      fichiers[chemin] = "";
      f._ouvert = true; f._fs = this; f._chemin = chemin;
    } else if (fichiers.count(chemin)) {
      f._ouvert = true; f._lu = fichiers[chemin];
    }
    return f;
  }
};

inline size_t File::write(const uint8_t* p, size_t n) {
  if (!_ouvert || !_fs || _fs->refuseEcriture) return 0;
  _fs->fichiers[_chemin].append((const char*)p, n);
  return n;
}

}  // namespace fs
using fs::File;
