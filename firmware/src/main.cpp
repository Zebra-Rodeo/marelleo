// Boite a histoires
// Badger une figurine lance sa liste de pistes, qui continue figurine retiree.
// Une autre figurine remplace la lecture. Bouton : pause et piste suivante.
// Potentiometre pour le volume.
// Une page web servie par la boite associe les histoires aux figurines.
#include <Arduino.h>
#include <Audio.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <atomic>
#include <vector>
#include <esp_system.h>
#include "pn532_hsu.h"
#include "pointeuse.h"
#include "batterie.h"
#include "carillon.h"
#include "library.h"
#include "commandes.h"
#include "extinction.h"
#include "journal.h"
#include "trace.h"
#include "boitenoire.h"
#include "volume.h"
#include <ArduinoJson.h>
#include <WiFi.h>
#include "maj.h"
#include "rappel.h"
#include "reseau.h"
#include "serveur.h"
#include "version.h"

// --- le stockage
// Deux systemes de fichiers, deux roles. La memoire flash porte ce qui fait
// partie du reglage de CETTE boite : la configuration WiFi, envoyee avec
// `pio run -t uploadfs`. La carte SD porte le contenu : les histoires et la
// bibliotheque, alimentees par la page de configuration. La page elle-meme est
// compilee dans le micrologiciel, voir page.h.
//
// Si la carte ne monte pas, le contenu retombe sur la memoire flash, qui garde
// les histoires de test : la boite continue de jouer au lieu de rester muette.
//
// Les GPIO 11 a 14 sont sur l'ADC2, que le WiFi rend muet. Sans importance ici :
// le bus SPI s'en sert en numerique, jamais en analogique.
#ifdef CARTE_IMPRIMEE
constexpr uint8_t PIN_SD_CS = 11, PIN_SD_CLK = 13, PIN_SD_MOSI = 12, PIN_SD_MISO = 14;
#else
constexpr uint8_t PIN_SD_CS = 11, PIN_SD_CLK = 12, PIN_SD_MOSI = 13, PIN_SD_MISO = 14;
#endif
SPIClass spiSD(FSPI);
fs::FS*  contenu = nullptr;
bool     contenuSurSD = false;

bool monterStockage() {
  bool flash = LittleFS.begin();
  spiSD.begin(PIN_SD_CLK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  // 4 MHz, 1 MHz en repli pour monter. Des ecritures echouent au hasard :
  // `sdCommand(): token error [13] 0x33`, une reponse corrompue a SEND_STATUS
  // juste apres l'ecriture des secteurs. Un bit se retourne sur le fil, le
  // pilote et la carte ne sont plus d'accord, et tout echoue ensuite jusqu'au
  // remontage : voir reparerStockage(). Monter la carte ne prouve rien sur la
  // fiabilite des ecritures.
  // Trois tentatives : le montage echoue une fois sur deux ou trois au
  // demarrage, et la boite repartait alors sur sa memoire interne, sans aucune
  // histoire. Couper l'alimentation logique de la carte entre deux essais la
  // remet dans son etat de depart, ce qu'une simple nouvelle tentative ne fait
  // pas.
  bool monte = false;
  for (int essai = 1; essai <= 3 && !monte; essai++) {
    monte = SD.begin(PIN_SD_CS, spiSD, 4000000) || SD.begin(PIN_SD_CS, spiSD, 1000000);
    if (monte) break;
    Serial.printf("carte SD : montage refuse, essai %d sur 3\n", essai);
    SD.end();
    spiSD.end();
    delay(200);
    spiSD.begin(PIN_SD_CLK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  }
  if (monte) {
    contenu = &SD;       contenuSurSD = true;
  } else if (flash) {
    contenu = &LittleFS; contenuSurSD = false;
  }
  return contenu != nullptr;
}

// Deux cartes, deux brochages. Le prototype cable a la main garde le sien. La
// carte imprimee permute cinq signaux, audio et carte SD, pour que leurs pistes
// ne se croisent pas : le choix a ete calcule sur la geometrie reelle des
// pastilles. On l'active par -DCARTE_IMPRIMEE, voir l'environnement "carte"
// dans platformio.ini.
#ifdef CARTE_IMPRIMEE
constexpr uint8_t PIN_I2S_BCLK = 6, PIN_I2S_LRC = 7, PIN_I2S_DOUT = 5;
#else
constexpr uint8_t PIN_I2S_BCLK = 5, PIN_I2S_LRC = 6, PIN_I2S_DOUT = 7;
#endif
constexpr uint8_t PIN_AMP_SD   = 4;
constexpr uint8_t PIN_NFC_RX   = 8, PIN_NFC_TX = 9;
// La jauge n'existe que sur la carte imprimee : IO1 voit VSYS a travers un pont
// de deux 100 k, et IO2 recoit PGOOD du chargeur. Le prototype n'a ni l'un ni
// l'autre, d'ou 255, qui veut dire « pas de mesure » plutot qu'un chiffre faux.
#ifdef CARTE_IMPRIMEE
constexpr uint8_t PIN_BATTERIE = 1, PIN_USB = 2;
// Le verrou d'extinction : la grille de Q1, qui tire SYSOFF a la masse en
// parallele de l'interrupteur du potentiometre. Haut maintient la boite
// alimentee, bas la laisse s'eteindre.
constexpr uint8_t PIN_ARRET = 21;
#else
constexpr uint8_t PIN_BATTERIE = 255, PIN_USB = 255, PIN_ARRET = 255;
#endif
// Le potentiometre doit etre sur l'ADC1 (GPIO 1 a 10) : l'ADC2 de l'ESP32-S3
// devient muet des que le WiFi est actif.
constexpr uint8_t PIN_POT = 10, PIN_BOUTON = 18;   // GPIO 15, 16 et 17 libres
constexpr uint8_t PIN_LED      = 48;

// La mise en veille se decide sur le NIVEAU de volume, pas sur la valeur brute
// de l'ADC. En butee basse celle-ci flotte entre 0 et 80 selon la position
// exacte de la molette, mesure sur la carte : un seuil brut serre ne se
// declenche jamais, un seuil large mord sur le premier cran utile. Le niveau,
// lui, est deja stabilise par Potentiometre, qui exige trois echantillons
// d'accord avant de changer de cran.
//
// Molette au minimum vaut donc extinction, ce qui est deja le comportement du
// materiel sur batterie : l'interrupteur du potentiometre est juste au-dela.
constexpr uint32_t VEILLE_STABLE_MS = 1500;

// Trace continue de la valeur brute, pour recalibrer ADC_BAS et ADC_HAUT si le
// potentiometre change un jour. Bavarde : cinq lignes par seconde.
constexpr bool     TRACE_POT = false;
constexpr uint32_t POLL_MS = 250;
constexpr uint8_t  MISSES_BEFORE_REMOVED = 3;
constexpr uint8_t  VOLUME_MIN = 3, VOLUME_MAX = 21;  // 21 = plafond de la lib (gain unite)

// Un cran d'ecart entre descendre et remonter. Sans cela, une molette laissee
// pile sur la limite bascule entre deux niveaux au gre du bruit de l'ADC, et
// chaque bascule declenche une extinction puis un reveil : la boite s'allume et
// s'eteint en boucle sans que personne n'y touche. Pour revenir, il faut
// maintenant remonter franchement.
constexpr uint8_t  VOLUME_REVEIL = VOLUME_MIN + 2;

void modeCharge(bool materielDemarre);   // defini plus bas, appele des le demarrage
void verrou(bool tenu);
void reveillerRappel();                  // defini avec le rappel, appele avant

// Sert a ne pas saluer une boite qui vient de prendre conge : quand la molette
// etait seulement au minimum, et non au declic, la boite repart et se retrouve
// exactement dans l'etat qui l'avait fait sonner.
//
// RTC_NOINIT_ATTR, et pas RTC_DATA_ATTR comme avant. La seconde ne tient qu'a
// travers un sommeil profond : a chaque ESP.restart() le chargeur d'amorcage
// recharge la section et la variable repartait a faux. La boite saluait donc,
// prenait conge, redemarrait, et recommencait, sans fin, carillon compris.
//
// Le revers de NOINIT est que la valeur est quelconque a la mise sous tension.
// D'ou une marque et non un booleen, et on ne la croit que si le demarrage est
// bien un redemarrage logiciel.
RTC_NOINIT_ATTR uint32_t adieuMarque;
RTC_NOINIT_ATTR Trace trace;
BoiteNoire noire;
bool verrouTenu = false;
uint8_t phaseExperience = 0;   // 1 : depart en douceur, voir setup(), juste avant le reseau
void jalon(uint8_t etape);   // note dans la boite noire ou en est le demarrage
constexpr uint32_t ADIEU_DIT = 0xAD1E0D17;

// La decision elle-meme, verifiee sur l'ordinateur : voir extinction.h.
Extinction extinction(VOLUME_MIN, VOLUME_REVEIL, VEILLE_STABLE_MS);

Audio      audio;
Pn532Hsu   nfc(Serial1, PIN_NFC_RX, PIN_NFC_TX);
Library    biblio;
Commandes  commandes;
Batterie   batterie;
Reseau     reseau;
Serveur    serveur;

// --- la lecture
// L'etat de lecture, quelle figurine, quelle piste, en pause ou non, vit dans
// pointeuse.cpp, a l'ecart du materiel et sous test. Ne restent ici que les
// deux drapeaux que la tache audio leve et que la pointeuse consomme.

// Leve par la tache audio en fin de fichier, lu par la boucle principale. On ne
// relance rien depuis le rappel : il s'execute dans audio.loop(), et y appeler
// connecttoFS() rentrerait dans l'objet audio en pleine boucle.
std::atomic<bool> finDePiste{false};

// Leve par la tache audio quand une lecture s'est tue sans fin de piste.
// connecttohost() rend vrai des que la connexion est ouverte, avant d'avoir lu
// un seul en-tete : si le serveur met plus de cinq secondes a repondre, la
// bibliotheque abandonne dans son loop(), coupe tout, et ne dit rien. La boite
// restait alors « en lecture » sur un silence, jusqu'a ce qu'on rebadge. Meme
// silence quand une reconnexion interne de la bibliotheque echoue en plein
// direct, ou quand un fichier abime s'arrete au milieu.
std::atomic<bool> fluxMuet{false};
bool lectureAttendue = false;   // la tache seule : ce qui est ouvert doit tourner

bool     figurinePosee = false;
uint8_t  absences = 0;
uint32_t derniereScrutation = 0;
uint8_t  volume = 0;     // toujours dicte par la position du potentiometre

// Ce qu'on joue vraiment : la position de la molette, ramenee sous le volume
// maximum choisi par les parents. `volume` reste la position brute, c'est elle
// qui decide de l'extinction.
uint8_t son() { return plafonner(volume, VOLUME_MIN, VOLUME_MAX, biblio.volumeMax()); }

String enHex(const uint8_t* uid, uint8_t len) {
  char b[16] = {0};
  for (uint8_t i = 0; i < len && i < 7; i++) sprintf(b + i * 2, "%02X", uid[i]);
  return String(b);
}
void led(uint8_t r, uint8_t g, uint8_t b) { rgbLedWrite(PIN_LED, r, g, b); }
// --- l'objet audio n'a qu'un seul maitre
//
// Ouvrir un flux resout un nom, ouvre une connexion et negocie le chiffrement :
// plusieurs secondes, et jusqu'a la temporisation du systeme quand l'hote ne
// repond pas. Appele depuis la boucle principale, cela gelait tout, serveur web
// et scrutation NFC compris. Pire : la bibliotheque audio ne protege pas son
// loop() contre connecttohost(). La boucle principale entrait donc dans l'objet
// pendant que la tache audio y tournait, sur les memes tampons et la meme
// machine a etats. D'ou des flux qui ne demarraient pas, une boite sourde a
// tout, et un etat dont elle ne se remettait qu'en redemarrant.
//
// Desormais la boucle demande, la tache execute, et elle seule touche a l'objet.
enum class Demande  : uint8_t { Ouvrir, Arreter, Pause, Reprise, Volume, Rappel };

struct OrdreAudio {
  Demande  quoi;
  uint8_t  valeur;
  uint32_t secondes;    // ou reprendre dans un fichier, zero pour le debut
  uint32_t numero;      // voir plus bas : les ouvertures perimees se jettent
  char     piste[256];  // une adresse de flux est bien plus longue qu'un chemin
};

// Badger deux figurines coup sur coup empilait deux ouvertures, et la seconde
// attendait que la premiere ait fini de se connecter a une radio dont plus
// personne ne voulait. Chaque demande porte donc un numero, et la tache jette
// celles qui ne sont plus la derniere. C'est la pointeuse qui numerote ; elle
// annonce aussi un numero a chaque arret, pour perimer ce qui est en route.
std::atomic<uint32_t> numeroOuverture{0};

// Ce que la tache repond a une ouverture. Le numero revient avec : la reponse
// a une question qu'on ne pose plus est reconnue et jetee par la pointeuse.
struct ResultatAudio { uint32_t numero; bool ouverte; };

QueueHandle_t ordresAudio = nullptr;
QueueHandle_t resultatsAudio = nullptr;

// Ou en est le fichier ouvert, en secondes : tenu a jour par la tache audio, lu
// par la pointeuse pour retenir ou reprendre.
std::atomic<uint32_t> positionLue{0};

void poster(Demande quoi, const String& piste = String(), uint8_t valeur = 0, uint32_t secondes = 0) {
  OrdreAudio o{};
  o.quoi = quoi;
  o.valeur = valeur;
  o.secondes = secondes;
  o.numero = numeroOuverture.load();
  strlcpy(o.piste, piste.c_str(), sizeof o.piste);
  if (ordresAudio) xQueueSend(ordresAudio, &o, pdMS_TO_TICKS(50));
}

// Le temps que la tache ait fini ce qu'on vient de lui demander. Sert avant de
// prendre le bus I2S pour le carillon, et avant de s'eteindre.
void attendreAudio(uint32_t limite = 3000) {
  const uint32_t debut = millis();
  while (ordresAudio && uxQueueMessagesWaiting(ordresAudio) && millis() - debut < limite) delay(5);
  delay(40);
}

// La pointeuse parle a la tache audio par cette porte, et par elle seule.
struct SortiesBoite : SortiesAudio {
  void ouvrir(const String& piste, uint32_t numero, uint32_t depuisSecondes) override {
    numeroOuverture = numero;
    poster(Demande::Ouvrir, piste, 0, depuisSecondes);
  }
  uint32_t position() override { return positionLue.load(); }
  void arreter(uint32_t numero) override {
    numeroOuverture = numero;
    poster(Demande::Arreter);
  }
  void pause() override   { poster(Demande::Pause); }
  void reprise() override { poster(Demande::Reprise); }
  void ampli(bool reveille) override { digitalWrite(PIN_AMP_SD, reveille ? HIGH : LOW); }
  // esp_random() tire du bruit materiel, la ou random() non initialise rendrait
  // la meme suite a chaque demarrage.
  uint32_t hasard() override { return esp_random(); }
} sorties;

Pointeuse pointeuse(biblio, sorties);
void chargerReprises();   // definies plus bas, avec l'extinction
void ecrireReprises();

// Une seule ecriture ratee condamne toutes les suivantes : la reponse corrompue
// a SEND_STATUS desynchronise le pilote et la carte, et rien ne les resynchronise
// tant que la carte n'est pas remontee. Mesure avant ce correctif, en envois de
// 1,3 Mo : 8 echecs sur 12, dont les six derniers d'affilee, puis dix d'affilee
// a la serie suivante. Les echecs ne sont donc pas independants, et toute mesure
// faite sans remonter entre deux essais surestime le taux d'erreur reel.
//
// Le remontage ferme le systeme de fichiers sous la tache audio : on arrete la
// lecture avant, sinon elle continue de lire dans un descripteur mort.
bool reparerStockage() {
  if (!contenuSurSD) return false;
  if (pointeuse.lecture() != Lecture::Arret) pointeuse.arreter("carte remontee, lecture arretee");
  SD.end();
  spiSD.end();
  delay(20);
  spiSD.begin(PIN_SD_CLK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  bool ok = SD.begin(PIN_SD_CS, spiSD, 4000000) || SD.begin(PIN_SD_CS, spiSD, 1000000);
  Serial.printf("carte SD : remontage %s\n", ok ? "reussi" : "echoue");
  return ok;
}

constexpr const char* CHEMIN_SIGNAL = "/systeme/chargement.wav";
constexpr const char* CHEMIN_RAPPEL = "/systeme/rappel.wav";
constexpr const char* CHEMIN_REPRISES = "/systeme/reprises.json";
constexpr uint8_t BATTERIE_BASSE = 15;   // pour cent : en dessous, la boite previent a l'allumage

// Ouvrir un direct prend une a trois secondes, pendant lesquelles la boite est
// silencieuse. Un enfant de deux ans en conclut qu'elle est cassee et repose sa
// figurine, ce qui n'arrange rien. Une note breve dit « j'ai entendu », avant
// le silence. Elle est jouee jusqu'au bout : la bibliotheque ne fait qu'une
// chose a la fois, et la connexion coupe net ce qui joue.
void signalerChargement() {
  if (!contenu || !contenu->exists(CHEMIN_SIGNAL)) return;
  if (!audio.connecttoFS(*contenu, CHEMIN_SIGNAL)) return;
  const uint32_t debut = millis();
  while (!finDePiste.load() && millis() - debut < 1800) { audio.loop(); vTaskDelay(1); }
  finDePiste = false;   // c'etait la fin du signal, pas celle d'une histoire
}

// Ce que la tache fait quand elle recoit un ordre. Tout ce qui entre dans
// l'objet audio passe par ici, et par nulle part ailleurs.
// Ce que la tache retient d'un fichier en pause, pour le cas ou l'appel de la
// boite oubliee passe par-dessus : la bibliotheque audio ne tient qu'un fichier
// ouvert a la fois, jouer le rappel ferme donc l'histoire en pause. On note ou
// elle en etait, a la seconde pres, et la reprise la rouvre a cet endroit.
String  pisteTache;            // le dernier fichier ou flux ouvert avec succes
bool    fichierEnPause = false;
int32_t repriseSecondes = -1;  // >= 0 : le rappel a ferme le fichier en pause

void executerOrdre(const OrdreAudio& o) {
  switch (o.quoi) {
    case Demande::Ouvrir: {
      if (o.numero != numeroOuverture.load()) {
        Serial.println("  ouverture perimee, ignoree");
        return;
      }
      // La piste d'avant finit ici, quoi qu'il arrive ensuite. Ses drapeaux
      // partent avec elle : une fin de piste annoncee pendant que l'ordre
      // attendait dans la file aurait ete prise pour la fin de la nouvelle.
      lectureAttendue = false;
      finDePiste = false;
      fluxMuet = false;
      fichierEnPause = false;
      repriseSecondes = -1;
      const String piste = o.piste;
      bool ouvert;
      if (Pointeuse::estUnFlux(piste)) {
        // Sans reseau, inutile d'attendre le temps mort d'une resolution DNS.
        if (!reseau.connecte()) { Serial.println("  flux : pas de reseau"); ouvert = false; }
        else { signalerChargement(); ouvert = audio.connecttohost(piste.c_str()); }
      } else {
        // La bibliotheque audio sait partir d'un instant donne : c'est ainsi
        // qu'une figurine reprend ou on l'avait laissee.
        positionLue = o.secondes;
        ouvert = contenu && audio.connecttoFS(*contenu, piste.c_str(),
                                              o.secondes ? (int32_t)o.secondes : -1);
      }
      // Ouvrir une radio prend des secondes : on a pu arreter, ou badger autre
      // chose, pendant ce temps. Ce qui vient de s'ouvrir n'interesse alors
      // plus personne, on le referme et on ne repond rien.
      if (o.numero != numeroOuverture.load()) {
        Serial.println("  ouverture perimee, refermee");
        audio.stopSong();
        return;
      }
      lectureAttendue = ouvert;
      if (ouvert) pisteTache = piste;
      ResultatAudio r{o.numero, ouvert};
      xQueueSend(resultatsAudio, &r, 0);
      break;
    }
    // L'appel de la boite oubliee. Il ne passe pas par l'ouverture d'une piste :
    // ce n'est pas de la lecture, rien ne doit changer d'etat, et la page ne
    // doit rien en voir.
    case Demande::Rappel: {
      if (!contenu || !contenu->exists(CHEMIN_RAPPEL)) break;
      lectureAttendue = false;
      // Une histoire en pause : on retient ou elle en est avant de la fermer.
      // Au deuxieme rappel elle est deja fermee, la position notee reste.
      if (fichierEnPause && repriseSecondes < 0)
        repriseSecondes = (int32_t)audio.getAudioCurrentTime();
      digitalWrite(PIN_AMP_SD, HIGH);
      if (audio.connecttoFS(*contenu, CHEMIN_RAPPEL)) {
        const uint32_t debut = millis();
        while (!finDePiste.load() && millis() - debut < 4500) { audio.loop(); vTaskDelay(1); }
        finDePiste = false;
      }
      digitalWrite(PIN_AMP_SD, LOW);
      break;
    }
    case Demande::Arreter:
      lectureAttendue = false;
      fichierEnPause = false;
      repriseSecondes = -1;
      audio.stopSong();
      break;
    // pauseResume() est une bascule : un ordre perdu, ou donne deux fois, et la
    // boite jouait quand on la croyait en pause. On regarde donc ou en est le
    // lecteur avant de basculer, et pause comme reprise deviennent sans effet
    // quand elles sont deja faites.
    case Demande::Pause:
      lectureAttendue = false;
      if (audio.isRunning()) { audio.pauseResume(); fichierEnPause = true; }
      break;
    case Demande::Reprise:
      if (repriseSecondes >= 0) {
        // Le rappel est passe par la : le fichier est ferme, on le rouvre ou il
        // en etait. S'il ne se rouvre pas, c'est un silence comme un autre, et
        // la pointeuse passera a la piste suivante.
        finDePiste = false;
        const bool rouvert = contenu &&
            audio.connecttoFS(*contenu, pisteTache.c_str(), repriseSecondes);
        Serial.printf("  reprise a %d s apres un rappel%s\n",
                      (int)repriseSecondes, rouvert ? "" : " : fichier illisible");
        lectureAttendue = rouvert;
        if (!rouvert) fluxMuet = true;
      } else {
        if (!audio.isRunning()) audio.pauseResume();
        lectureAttendue = audio.isRunning();
      }
      fichierEnPause = false;
      repriseSecondes = -1;
      break;
    case Demande::Volume:  audio.setVolume(o.valeur);   break;
  }
}

void tacheAudio(void*) {
  OrdreAudio o;
  for (;;) {
    if (xQueueReceive(ordresAudio, &o, 0) == pdTRUE) executerOrdre(o);
    audio.loop();
    // La position ne se lit que pendant qu'un fichier tourne : en pause elle
    // garde sa derniere valeur, et apres un rappel qui a ferme le fichier en
    // pause c'est la position notee a ce moment qui fait foi.
    if (lectureAttendue)           positionLue = audio.getAudioCurrentTime();
    else if (repriseSecondes >= 0) positionLue = (uint32_t)repriseSecondes;
    // Une fin de piste arrete aussi la bibliotheque : ce n'est un silence que si
    // elle s'est arretee sans le dire. Le test suit immediatement loop(), sans
    // point de relache, et cette tache est prioritaire sur la boucle principale :
    // personne ne peut consommer finDePiste entre les deux. Abaisser sa priorite
    // ou glisser un delai ici rendrait le faux positif possible.
    if (lectureAttendue && !audio.isRunning()) {
      lectureAttendue = false;
      if (!finDePiste.load()) fluxMuet = true;
    }
    vTaskDelay(1);
  }
}


Journal journal;

// Ce que le processeur dit de son propre demarrage, ramene a ce qui nous
// interesse : c'etait voulu, ou ca ne l'etait pas.
Journal::Cause causeDuDemarrage() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return Journal::Allumage;
    case ESP_RST_SW:        return Journal::Logiciel;
    case ESP_RST_DEEPSLEEP: return Journal::Reveil;
    case ESP_RST_PANIC:     return Journal::Panique;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return Journal::ChienDeGarde;
    case ESP_RST_BROWNOUT:  return Journal::SousTension;
    default:                return Journal::Inconnue;
  }
}

void surPose(const String& uid) {
  reveillerRappel();   // quelqu'un est la, la boite n'a plus a appeler
  pointeuse.surPose(uid);
}

// --- la boite oubliee allumee
//
// Rien ne dit de l'exterieur qu'elle est allumee : pas d'ecran, et la LED est
// dans le boitier. Sur batterie, une boite oubliee se vide en une journee.
// Elle appelle donc, toutes les quarante-cinq secondes, tant qu'elle ne joue
// rien et qu'elle n'est pas branchee.
//
// Et elle se tait au bout d'un quart d'heure. Si personne n'est venu en vingt
// appels, personne ne viendra, et un carillon toutes les quarante-cinq
// secondes dans une chambre la nuit est pire que la batterie vide.
// Le premier appel se fait attendre : une histoire qui vient de finir n'est pas
// une boite oubliee, c'est souvent un enfant parti chercher une autre figurine.
// Trois minutes avant le premier appel, quarante-cinq secondes entre les
// suivants, vingt appels en tout. La decision est dans rappel.h.
Rappel rappel(180000, 45000, 20);

// Quelqu'un s'occupe de la boite : on repart de zero, et elle a de nouveau le
// droit d'appeler plus tard.
void reveillerRappel() { rappel.reveiller(millis()); }

void rappelerSiOubliee() {
  // En pause aussi : une boite oubliee en pause est une boite oubliee. Seules
  // la lecture et l'ouverture d'une piste la tiennent eveillee.
  const Lecture l = pointeuse.lecture();
  const bool auRepos = l == Lecture::Arret || l == Lecture::Pause;
  if (!rappel.suivre(auRepos, batterie.surSecteur(), maj.occupee(), millis())) return;
  Serial.printf("rappel : toujours allumee (%u sur %u)\n",
                (unsigned)rappel.faits(), (unsigned)rappel.maximum());
  poster(Demande::Rappel);
}

// Outils de developpement sur le port serie :
//   jouer /chemin.m4a   lit un fichier sans figurine, pour valider un format
//   jouer https://...   suit un flux en direct, pour valider une radio
//   badger <uid>        simule un badge, par le meme chemin que le lecteur NFC
//   retirer             simule le retrait de la figurine
//   wifi <res> <mdp>    enregistre un reseau et redemarre, secours sans l'app
// Ils permettent de tester la lecture de bout en bout sans poser de figurine.
// Banc d'essai d'ecriture, sans reseau. Un envoi HTTP fait ecrire la carte
// pendant que la radio WiFi recoit ; ce banc la fait ecrire seule, par blocs de
// 8 Ko. Si la carte n'a aucun refus ici alors qu'elle en a par le reseau, le
// fautif n'est ni la carte ni le module, mais ce que la radio fait a
// l'alimentation ou aux fils du bus. Le fichier d'essai est efface a la fin.
void bancSD(int mo) {
  if (!contenu || mo <= 0) { Serial.println("banc : usage, bancsd <Mo>"); return; }
  static uint8_t bloc[8192];
  for (size_t i = 0; i < sizeof bloc; i++) bloc[i] = (uint8_t)i;
  File f = contenu->open("/banc.bin", "w", true);
  if (!f) { Serial.println("banc : creation impossible"); return; }
  const int blocs = mo * 128;
  int refus = 0;
  uint32_t debut = millis();
  for (int i = 0; i < blocs; i++)
    if (f.write(bloc, sizeof bloc) != sizeof bloc) refus++;
  f.close();
  contenu->remove("/banc.bin");
  uint32_t duree = millis() - debut;
  Serial.printf("banc : %d Mo, %d blocs refuses sur %d, %lu ms, %lu Ko/s\n",
                mo, refus, blocs, (unsigned long)duree,
                duree ? (unsigned long)((uint64_t)blocs * 8 * 1000 / duree) : 0UL);
}

void lireCommandeSerie() {
  static String ligne;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') { if (ligne.length() < 160) ligne += c; continue; }
    ligne.trim();
    if (ligne.startsWith("jouer ")) {
      String chemin = ligne.substring(6);
      Serial.printf("serie : jouer %s\n", chemin.c_str());
      pointeuse.jouerLibre(chemin);   // la pointeuse dira si elle s'est ouverte
    } else if (ligne.startsWith("badger ")) {
      Serial.printf("serie : badge %s\n", ligne.substring(7).c_str());
      surPose(ligne.substring(7));
    } else if (ligne == "retirer") {
      Serial.println("serie : retrait");
      pointeuse.surRetrait();
    } else if (ligne.startsWith("bancsd ")) {
      bancSD(ligne.substring(7).toInt());
    } else if (ligne == "radio off") {
      // Couper la radio pour isoler le bus SPI ; elle revient au redemarrage.
      WiFi.disconnect(true, false);
      WiFi.mode(WIFI_OFF);
      Serial.println("serie : radio coupee, redemarre pour la retrouver");
    } else if (ligne.startsWith("wifi ")) {
      // wifi <reseau> <mot de passe> : secours sans l'app, reseau sans espace
      int espace = ligne.indexOf(' ', 5);
      if (espace < 0) Serial.println("serie : usage, wifi <reseau> <mot de passe>");
      else reseau.forcer(ligne.substring(5, espace), ligne.substring(espace + 1));
    }
    ligne = "";
  }
}

// connue dit si la figurine est explicitement associee ; f est ce qu'elle joue,
// eventuellement la figurine par defaut.
void publierFigurine(JsonObject o, const String& uid, const Figurine* f) {
  o["uid"] = uid;
  o["connue"] = biblio.explicite(uid) != nullptr;
  if (!f) return;
  o["nom"] = f->nom;
  o["aleatoire"] = f->aleatoire;
  JsonArray pistes = o["pistes"].to<JsonArray>();
  for (const String& p : f->pistes) pistes.add(p);
}

// Ce que la page voit de la boite. La lire ne change rien a son comportement.
void publierEtat(JsonDocument& d) {
  JsonObject l = d["lecture"].to<JsonObject>();
  l["etat"] = pointeuse.nomLecture();
  const String& uidCharge = pointeuse.uidCharge();
  if (uidCharge.length()) {
    publierFigurine(l["figurine"].to<JsonObject>(), uidCharge, biblio.pour(uidCharge));
    l["piste"] = pointeuse.pisteCourante();
  }
  if (pointeuse.fichierOuvert().length()) l["fichier"] = pointeuse.fichierOuvert();

  const String& dernierBadge = pointeuse.dernierBadge();
  if (dernierBadge.length()) {
    JsonObject b = d["badge"].to<JsonObject>();
    publierFigurine(b, dernierBadge, biblio.explicite(dernierBadge));
    b["posee"] = dernierBadge == pointeuse.uidPose();
  } else {
    d["badge"] = nullptr;
  }

  // Pour les boites montees, qui n'ont plus de port serie : la cause de ce
  // demarrage, et le compte de ceux qui n'auraient pas du avoir lieu.
  JsonObject j = d["demarrage"].to<JsonObject>();
  j["cause"] = Journal::nom(journal.cause());
  j["anomalies"] = journal.anomalies();
  if (journal.anomalies()) j["derniere"] = Journal::nom(journal.derniere());
  // Les huit derniers demarrages, du plus ancien a celui en cours.
  JsonArray vols = j["vols"].to<JsonArray>();
  j["demarrages"] = noire.total();
  for (uint8_t i = 0; i < BoiteNoire::VOLS; i++) {
    const BoiteNoire::Vol& v = noire.vol(i);
    if (!v.cause) continue;
    JsonObject o = vols.add<JsonObject>();
    o["cause"]   = v.cause;          // 1 allumage, 3 logiciel, 4 plantage, 5-7 chien de garde, 9 sous-tension
    o["etape"]   = BoiteNoire::nomEtape(v.etape);
    if (v.phase) o["doux"] = true;       // parti en douceur apres une mort prematuree
    o["s"]       = v.dixiemes / 10.0f;
    o["niveau"]  = v.niveau;
    o["molette"] = v.molette;
    o["secteur"] = (bool)v.secteur;
    o["mV"]      = v.millivolts;
    o["verrou"]  = (bool)v.verrou;
    if (v.raison[0]) o["raison"] = v.raison;
  }
  if (trace.marque == TRACE_VALIDE) {
    trace.raison[sizeof trace.raison - 1] = 0;
    JsonObject t = j["redemarrage"].to<JsonObject>();
    t["raison"]     = trace.raison;
    t["combien"]    = trace.redemarrages;
    t["apresMs"]    = trace.apresMs;
    t["molette"]    = trace.molette;
    t["niveau"]     = trace.niveau;
    t["secteur"]    = (bool)trace.secteur;
    t["millivolts"] = trace.millivolts;
  }

  // Combien de fois la boite a appele depuis qu'on l'a touchee : de quoi
  // verifier depuis la page que le rappel part bien, sans tendre l'oreille.
  d["rappels"] = rappel.faits();

  d["poseRequise"] = biblio.poseRequise();
  d["volumeMax"] = biblio.volumeMax();
  d["molette"]  = commandes.potBrut();   // brut, pour regler les seuils de veille
  d["stockage"] = contenuSurSD ? "carte SD" : "mémoire flash";
  d["reseau"]   = reseau.description();
  // en Ko : ArduinoJson ne garantit pas les entiers 64 bits sur toutes les cibles
  uint64_t total   = contenuSurSD ? SD.totalBytes() : LittleFS.totalBytes();
  uint64_t utilise = contenuSurSD ? SD.usedBytes()  : LittleFS.usedBytes();
  d["libre"] = (uint32_t)((total - utilise) / 1024);
  d["total"] = (uint32_t)(total / 1024);

  // Absente sur le prototype, qui n'a pas de pont diviseur : la page n'affiche
  // alors rien, ce qui vaut mieux qu'une jauge inventee.
  if (batterie.presente()) {
    JsonObject b = d["batterie"].to<JsonObject>();
    b["volts"]   = roundf(batterie.volts() * 100) / 100.0f;
    b["secteur"] = batterie.surSecteur();
    if (batterie.chargeConnue()) {
      b["pourcent"] = batterie.pourcent();
    } else {
      b["pourcent"] = nullptr;
      // Faute de mieux : le dernier niveau vu sur batterie, clairement annonce
      // comme tel. La cellule n'est mesurable sur aucune broche pendant la charge.
      if (batterie.dernierConnu() != 255) b["dernier"] = batterie.dernierConnu();
    }
  } else {
    d["batterie"] = nullptr;
  }
}

const char* nomEvenement(Evenement e) {
  switch (e) {
    case Evenement::Volume:       return "molette";
    case Evenement::LecturePause: return "appui court";
    case Evenement::Suivant:      return "appui long";
    default:                      return "?";
  }
}

void surCommande(Evenement e) {
  Serial.printf("[%s] ", nomEvenement(e));
  switch (e) {
    case Evenement::Volume:
      reveillerRappel();   // une main sur la molette, c'est quelqu'un dans la piece
      volume = commandes.volume();
      poster(Demande::Volume, String(), son());
      // La valeur brute reste affichee : c'est elle qui sert a caler ADC_BAS et
      // ADC_HAUT dans commandes.cpp, en butee basse puis en butee haute.
      Serial.printf("volume %u  [%u-%u]  brut %u\n",
                    volume, VOLUME_MIN, VOLUME_MAX, commandes.potBrut());
      break;
    case Evenement::LecturePause:
      if (pointeuse.lecture() == Lecture::Joue) { pointeuse.mettreEnPause(); Serial.println("pause"); }
      else if (pointeuse.lancerOuReprendre())  Serial.println("lecture");
      else                           Serial.println("aucune figurine badgee");
      break;
    case Evenement::Suivant:
      if (pointeuse.pisteSuivante()) Serial.println("piste suivante");
      else                 Serial.println("pas de piste suivante");
      break;
    default: break;
  }
}

// Diagnostic de cablage. On force tour a tour un tirage interne au haut puis au
// bas et on mesure : une broche en l'air suit docilement le tirage, une broche
// reliee au curseur reste ou le potentiometre la tient. Deux mesures opposees
// qui se ressemblent prouvent donc que le fil du curseur est bon, et evitent de
// confondre un cablage absent avec une piste usee.
void sonderPot() {
  pinMode(PIN_POT, INPUT_PULLUP);   delay(20);
  int haut = analogReadMilliVolts(PIN_POT);
  pinMode(PIN_POT, INPUT_PULLDOWN); delay(20);
  int bas  = analogReadMilliVolts(PIN_POT);
  pinMode(PIN_POT, INPUT);          delay(20);
  Serial.printf("sonde curseur : tirage haut %d mV, tirage bas %d mV -> %s\n",
                haut, bas,
                (haut - bas > 800) ? "BROCHE EN L'AIR, curseur non relie"
                                   : "curseur relie");
}

void setup() {
  Serial.begin(115200); delay(700);
  journal.noter(causeDuDemarrage());
  noire.ouvrir((uint8_t)esp_reset_reason());
  // Une mise sous tension laisse n'importe quoi dans la memoire RTC : la trace
  // ne vaut que si le demarrage est bien un redemarrage logiciel.
  if (esp_reset_reason() != ESP_RST_SW) trace.marque = 0;
  Serial.printf("demarrage : %s, %u anomalie(s) au journal\n",
                Journal::nom(journal.cause()), (unsigned)journal.anomalies());
  Serial.printf("\n=== boite a histoires %s ===\n", MARELLEO_VERSION);
  sonderPot();   // toujours : deux liaisons coupees ont deja ete trouvees ainsi
  pinMode(PIN_AMP_SD, OUTPUT); digitalWrite(PIN_AMP_SD, LOW);

  // Le bouton se lit ici, au plus tot : c'est « tenu a l'allumage » qu'on veut
  // savoir, et la suite, carte SD, lecteur NFC, peut prendre deux secondes.
  pinMode(PIN_BOUTON, INPUT_PULLUP);
  delay(5);
  const bool boutonAuDepart = digitalRead(PIN_BOUTON) == LOW;

  if (!monterStockage()) {
    Serial.println("stockage : aucun systeme de fichiers");
  } else if (contenuSurSD) {
    Serial.printf("stockage : carte SD, %u Mo libres sur %u\n",
                  (unsigned)((SD.totalBytes() - SD.usedBytes()) >> 20),
                  (unsigned)(SD.totalBytes() >> 20));
  } else {
    Serial.printf("stockage : carte SD absente, repli sur la memoire flash (%u Ko sur %u)\n",
                  (unsigned)(LittleFS.usedBytes() / 1024),
                  (unsigned)(LittleFS.totalBytes() / 1024));
  }

  if (contenu) {
    if (biblio.charger(*contenu)) {
      Serial.printf("bibliotheque : %u figurine(s)\n", (unsigned)biblio.nombre());
    } else {
      Serial.printf("bibliotheque : %s\n", biblio.erreur().c_str());
      // On ne cree un fichier vide que s'il est ABSENT. Un JSON invalide reste
      // intact : l'ecraser detruirait des associations qu'on peut encore sauver.
      if (!contenu->exists("/library.json") && biblio.sauver(*contenu))
        Serial.println("bibliotheque : fichier vide cree, a remplir par la page de configuration");
    }
    chargerReprises();
  }

  commandes.begin(PIN_POT, PIN_BOUTON, VOLUME_MIN, VOLUME_MAX);
  volume = commandes.volume();
  Serial.printf("volume : %u  [%u-%u]  brut %u\n",
                volume, VOLUME_MIN, VOLUME_MAX, commandes.potBrut());

  batterie.begin(PIN_BATTERIE, PIN_USB);
  if (batterie.presente()) {
    if (batterie.chargeConnue())
      Serial.printf("batterie : %.2f V, %u %%\n", batterie.volts(), batterie.pourcent());
    else
      Serial.printf("batterie : %.2f V, sur secteur, charge inconnue\n", batterie.volts());
  }

  // Branchee alors qu'elle est eteinte : elle n'a aucune raison de s'allumer
  // pour s'eteindre deux secondes plus tard. On decide avant d'avoir reveille
  // le lecteur, sonne le carillon et demarre la radio, sinon brancher un
  // chargeur sur une boite eteinte la fait chanter et clignoter pour rien.
  if (batterie.surSecteur() && volume == VOLUME_MIN) modeCharge(false);

  jalon(BoiteNoire::Commandes);
  if (!nfc.begin()) Serial.println("PN532 injoignable");
  else              Serial.println("PN532 pret");

  // Le carillon apres : il installe son propre canal I2S et le rend, ce que la
  // bibliotheque audio ne permettrait plus une fois setPinout() appele.
  // L'amplificateur doit etre reveille pour qu'on l'entende, et rendormi apres.
  // Molette remontee : le dernier adieu ne compte plus. Toujours en bas : la
  // boite vient de saluer et de repartir, elle ne va pas dire bonjour par
  // dessus.
  extinction.demarrer(volume, esp_reset_reason() == ESP_RST_SW && adieuMarque == ADIEU_DIT);
  adieuMarque = extinction.adieuDit() ? ADIEU_DIT : 0;

  // Bouton tenu trois secondes a l'allumage : on oublie le WiFi et la boite
  // rouvre son portail de configuration.
  //
  // Les trois secondes se comptent depuis l'allumage. Avant, elles partaient
  // d'ici, deux secondes plus tard : il fallait en realite tenir cinq secondes,
  // personne ne le faisait, et le geste ne prenait jamais. Un bouton enfonce
  // seulement maintenant, et pas des l'allumage, doit en revanche faire ses
  // trois secondes entieres : on n'efface pas sur un effleurement.
  //
  // La reponse est un son, quatre notes montantes a la place de l'accueil : sur
  // une boite montee on ne voit pas la LED. Elle passe quand meme au bleu
  // pendant l'attente, puis au blanc.
  bool effacer = false;
  if (digitalRead(PIN_BOUTON) == LOW) {
    led(0, 0, 30);
    const uint32_t echeance = boutonAuDepart ? 3000 : millis() + 3000;
    while (digitalRead(PIN_BOUTON) == LOW && millis() < echeance) delay(20);
    effacer = digitalRead(PIN_BOUTON) == LOW;
    led(effacer ? 20 : 0, effacer ? 20 : 0, effacer ? 20 : 0);
  }
  if (effacer) {
    Serial.println("bouton tenu a l'allumage : le WiFi va etre oublie");
    // Assez fort pour etre entendu meme molette au minimum.
    const uint8_t fort = volume > VOLUME_MAX / 2 ? volume : VOLUME_MAX / 2;
    digitalWrite(PIN_AMP_SD, HIGH);
    carillonEfface(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT, fort, VOLUME_MAX);
    digitalWrite(PIN_AMP_SD, LOW);
  } else if (extinction.doitSaluer()) {
    digitalWrite(PIN_AMP_SD, HIGH);
    carillon(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT, son(), VOLUME_MAX);
    // Batterie presque vide : on le dit tout de suite, plutot que de laisser
    // la boite s'eteindre au milieu de l'histoire. La mesure est faite a vide,
    // donc plutot optimiste : en dessous du seuil, il reste vraiment peu.
    if (batterie.chargeConnue() && batterie.pourcent() <= BATTERIE_BASSE) {
      Serial.printf("batterie basse : %u %%\n", (unsigned)batterie.pourcent());
      delay(350);
      carillonBatterie(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT, son(), VOLUME_MAX);
    }
    digitalWrite(PIN_AMP_SD, LOW);
  }

  Audio::audio_info_callback = [](Audio::msg_t m) {
    if (m.e == Audio::evt_eof) finDePiste = true;
    // Les informations de format ne sortent qu'au demarrage d'une piste : utiles
    // pour verifier qu'un fichier est bien decode, sans bavarder le reste du temps.
    else if (m.e == Audio::evt_info && m.msg) Serial.printf("audio : %s\n", m.msg);
  };
  audio.setPinout(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT);
  audio.setVolume(son());
  if (contenu && !ecrireSignal(*contenu, CHEMIN_SIGNAL))
    Serial.println("signal de chargement : ecriture impossible");
  if (contenu && !ecrireRappel(*contenu, CHEMIN_RAPPEL))
    Serial.println("rappel : ecriture impossible");
  ordresAudio = xQueueCreate(6, sizeof(OrdreAudio));
  resultatsAudio = xQueueCreate(6, sizeof(ResultatAudio));
  xTaskCreatePinnedToCore(tacheAudio, "audio", 8192, nullptr, 4, nullptr, 1);

  // Avant le reseau : si on tourne sur une version fraichement gravee qui n'a
  // jamais reussi a se connecter, c'est ici qu'on fait demi-tour.
  maj.begin();
  // Le depart en douceur. Sur batterie, une boite montee s'est mise a se couper
  // net une seconde et demie apres l'allumage, quand la radio demarre, et a
  // recommencer sans fin : cinq demarrages sur cinq, cellule a 3,98 V. La meme
  // boite, minutes plus tard, a tenu des qu'on a laisse cinq secondes aux
  // alimentations avant d'allumer la radio, et qu'on s'est connecte a puissance
  // reduite. La cause exacte n'est pas etablie ; le remede, lui, a ete mesure.
  // On ne l'impose pas a tout le monde : seul un allumage qui suit une mort
  // prematuree part ainsi, ce qui suffit a casser la boucle.
  if (PIN_USB != 255 && !batterie.surSecteur() &&
      esp_reset_reason() == ESP_RST_POWERON && noire.precedentMortJeune()) {
    phaseExperience = 1;
    Serial.println("depart en douceur : le demarrage precedent est mort trop tot");
    for (uint32_t fin = millis() + 5000; millis() < fin; delay(1000)) { batterie.lire(); jalon(BoiteNoire::Audio); }
  }
  reseau.begin(effacer);
  if (phaseExperience == 1) WiFi.setTxPower(WIFI_POWER_8_5dBm);
  jalon(BoiteNoire::Reseau);
  Lecteur lecteur;
  lecteur.etat      = publierEtat;
  // Commandes venues de la page ou de l'app. Elles passent par la boucle
  // principale, comme le lecteur NFC et le bouton : aucun partage entre taches.
  lecteur.commander = [](const String& action, const String& uid, String& erreur) {
    return pointeuse.commander(action, uid, erreur);
  };
  lecteur.modifiee  = [](const String& uid) { pointeuse.surModification(uid); };
  lecteur.espaceLibre = []() -> uint64_t {
    return contenuSurSD ? SD.totalBytes() - SD.usedBytes() : LittleFS.totalBytes() - LittleFS.usedBytes();
  };
  lecteur.liberer   = [](const String& chemin) {
    if (chemin == pointeuse.fichierOuvert()) pointeuse.arreter("fichier remplace ou supprime, lecture arretee");
  };
  lecteur.reparer   = []() { reparerStockage(); };
  serveur.begin(contenu, biblio, lecteur, reseau);
  Serial.println("Pose une figurine.\n");
}

// --- Mode charge -----------------------------------------------------------
//
// Eteindre au potentiometre ne coupe rien tant que l'USB alimente la carte :
// SYSOFF ne commande que le transistor de la batterie, et l'entree continue
// d'alimenter le systeme par un chemin que cet interrupteur ne touche pas. La
// boite reste donc allumee, elle consomme, et la moitie du courant de charge
// part dans le WiFi au lieu d'aller dans la cellule.
//
// Faute de pouvoir couper le materiel, on imite l'extinction : molette en butee
// basse et USB present veulent dire « l'utilisateur a eteint, et elle est au
// mur ». On arrete la lecture, on eteint la LED, on coupe la radio et on ralentit
// le processeur. Ne reste qu'une boucle qui surveille la molette.
//
// Le revers est assume : une boite en charge ne repond plus sur le reseau. C'est
// coherent avec le geste qui vient de l'eteindre.
// Le verrou d'extinction : Q1 tient SYSOFF a la masse en parallele de
// l'interrupteur de la molette. Tenu, la boite reste alimentee par la batterie
// meme apres le declic, ce qui lui laisse le temps de sonner. Lache, elle rend
// la main a l'interrupteur, et s'eteint donc pour de bon s'il est ouvert.
void jalon(uint8_t etape) {
  noire.noter(etape, commandes.volume(), commandes.potBrut(), batterie.surSecteur(),
              (uint16_t)(batterie.volts() * 1000), verrouTenu, phaseExperience);
}

void noterRedemarrage(const char* raison) {
  noire.raison(raison);
  jalon(noire.etape());
  if (trace.marque != TRACE_VALIDE) { trace = Trace{}; trace.marque = TRACE_VALIDE; }
  trace.redemarrages++;
  trace.apresMs    = millis();
  trace.molette    = commandes.potBrut();
  trace.niveau     = commandes.volume();
  trace.secteur    = batterie.surSecteur();
  trace.millivolts = (uint16_t)(batterie.volts() * 1000);
  strlcpy(trace.raison, raison, sizeof trace.raison);
}

void verrou(bool tenu) {
  if (PIN_ARRET == 255) return;
  pinMode(PIN_ARRET, OUTPUT);
  digitalWrite(PIN_ARRET, tenu ? HIGH : LOW);
  verrouTenu = tenu;
}

// Le geste d'extinction, entendu. L'amplificateur dort entre deux lectures : on
// le reveille le temps de la phrase, sinon elle part dans le vide.
// Les reprises vivent sur la carte, a cote des sons du systeme, pour survivre a
// l'extinction : c'est le lendemain qu'on veut retrouver l'histoire. Un fichier
// tronque par une coupure se lit comme « aucune reprise », ce qui est sans
// gravite : on ecrit a cote puis on renomme quand meme, pour ne pas perdre les
// autres figurines.
void chargerReprises() {
  if (!contenu) return;
  File f = contenu->open(CHEMIN_REPRISES, "r");
  if (!f) return;
  JsonDocument d;
  const bool lu = !deserializeJson(d, f);
  f.close();
  if (!lu) return;
  std::vector<Reprise> liste;
  for (JsonObjectConst o : d["reprises"].as<JsonArrayConst>()) {
    Reprise r;
    r.uid      = o["uid"] | "";
    r.piste    = o["piste"] | 0;
    r.secondes = o["secondes"] | 0;
    r.chemin   = o["chemin"] | "";
    if (r.uid.length() && r.chemin.length()) liste.push_back(r);
  }
  pointeuse.chargerReprises(liste);
  Serial.printf("reprises : %u figurine(s) a reprendre\n", (unsigned)liste.size());
}

void ecrireReprises() {
  if (!contenu || !pointeuse.reprisesAEcrire()) return;
  JsonDocument d;
  JsonArray a = d["reprises"].to<JsonArray>();
  for (const Reprise& r : pointeuse.reprises()) {
    JsonObject o = a.add<JsonObject>();
    o["uid"] = r.uid; o["piste"] = r.piste; o["secondes"] = r.secondes; o["chemin"] = r.chemin;
  }
  const String tmp = String(CHEMIN_REPRISES) + ".tmp";
  File f = contenu->open(tmp, "w");
  if (!f) return;
  const bool ecrit = serializeJson(d, f) > 0;
  f.close();
  if (!ecrit) { contenu->remove(tmp); return; }
  contenu->remove(CHEMIN_REPRISES);
  contenu->rename(tmp, CHEMIN_REPRISES);
}

void adieu() {
  if (pointeuse.lecture() != Lecture::Arret) pointeuse.arreter("extinction");
  ecrireReprises();     // maintenant : apres le carillon, le courant peut tomber
  attendreAudio();      // le carillon prend le bus, la tache doit en avoir fini
  digitalWrite(PIN_AMP_SD, HIGH);
  carillonAdieu(PIN_I2S_BCLK, PIN_I2S_LRC, PIN_I2S_DOUT, son(), VOLUME_MAX);
  digitalWrite(PIN_AMP_SD, LOW);
}

// Molette descendue jusqu'en bas : la boite dit au revoir, puis rend la main a
// l'interrupteur. Si celui-ci est ouvert, le courant tombe ici meme, ce qui est
// exactement ce que le geste voulait dire. Sinon la molette n'etait qu'au
// minimum sans le declic, et la boite repart propre plutot que de tourner avec
// un bus audio dont le carillon a emporte le routage.
void eteindre() {
  adieu();
  if (batterie.surSecteur()) { modeCharge(true); return; }   // ne revient jamais
  Serial.println("extinction : verrou lache");
  noterRedemarrage("molette au minimum");
  verrou(false);
  delay(2000);
  ESP.restart();
}

void modeCharge(bool materielDemarre) {
  Serial.println("charge : molette en butee basse et USB present, mise en veille");
  led(0, 0, 0);
  // Appelee depuis le demarrage, rien n'est encore allume : l'audio n'existe
  // pas, et le PN532 dort deja puisqu'il sort de sa mise sous tension sans
  // qu'on lui ait parle. Il n'y a donc rien a eteindre.
  if (materielDemarre) {
    if (pointeuse.lecture() != Lecture::Arret) pointeuse.arreter("mise en veille");
    ecrireReprises();
    // Le lecteur NFC ne sert a rien ici et consomme une dizaine de milliamperes
    // au repos. On l'endort. Sa LED, elle, restera probablement allumee : sur
    // ces modules elle est cablee sur l'alimentation, que la carte ne peut pas
    // couper.
    Serial.println(nfc.dormir() ? "charge : lecteur NFC endormi"
                                : "charge : le lecteur NFC n'a pas repondu");
    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);
  }

  // Le verrou d'extinction, enfin utilise. En butee basse, l'interrupteur lache
  // SYSOFF, et le chargeur suspend la charge en meme temps qu'il deconnecte la
  // batterie du systeme : mesure sur la carte, USB branche, 3,29 V molette haute
  // contre 3,11 V molette basse. On tient donc SYSOFF a la masse par Q1 tant que
  // l'USB est la, pour que la charge reprenne alors meme que la boite est
  // eteinte du point de vue de celui qui s'en sert.
  verrou(true);
  Serial.println("charge : verrou tenu, la charge peut reprendre");
  setCpuFrequencyMhz(80);

  uint32_t hautDepuis = 0;
  for (;;) {
    delay(50);
    commandes.lire();
    batterie.lire();   // se limite elle-meme a une mesure toutes les deux secondes

    // L'USB est parti : on lache le verrou et la boite s'eteint pour de bon,
    // ce que descendre la molette voulait dire. Sans cette ligne, une boite
    // debranchee resterait allumee jusqu'a vider sa cellule.
    if (!batterie.surSecteur()) {
      Serial.println("charge : USB retire, extinction");
      noterRedemarrage("en charge, cable retire");
      verrou(false);
      delay(2000);        // le temps que l'alimentation tombe
      ESP.restart();      // si elle n'est pas tombee, on repart proprement
    }

    // Meme hysteresis qu'au reveil sur batterie : remonter d'un demi-cran ne
    // doit pas rallumer une boite qu'on vient de poser sur son chargeur.
    if (commandes.volume() < VOLUME_REVEIL) { hautDepuis = 0; continue; }
    if (!hautDepuis) { hautDepuis = millis(); continue; }
    if (millis() - hautDepuis < 300) continue;

    // On redemarre au lieu de rallumer piece par piece. C'est exactement ce que
    // fait la boite sur batterie quand on remonte la molette, donc le
    // comportement devient le meme avec et sans USB. Et ca evite de remonter a
    // la main le WiFi, le mDNS, le serveur et le portail, chacun avec ses pieges.
    Serial.println("charge : reveil");
    noterRedemarrage("en charge, molette remontee");
    verrou(false);                                        // l'interrupteur reprend la main
    delay(100);
    ESP.restart();
  }
}

void loop() {
  // La boite noire suit la boucle : a la connexion, puis a 3, 10 et 60 secondes.
  // Apres quoi elle se tait, pour menager la flash.
  {
    static uint8_t rang = 0;
    static bool connectee = false, pleinePuissance = false;
    static const uint32_t ECHEANCES[] = {3000, 10000, 60000};
    const uint32_t m = millis();
    if (!connectee && reseau.connecte()) { connectee = true; jalon(BoiteNoire::Connectee); }
    if (rang < 3 && m >= ECHEANCES[rang]) {
      rang++;
      jalon(connectee ? BoiteNoire::Connectee : BoiteNoire::Boucle);
    }
    // Un depart en douceur retrouve sa pleine portee une fois installe.
    if (phaseExperience == 1 && m > 35000 && !pleinePuissance) {
      pleinePuissance = true;
      WiFi.setTxPower(WIFI_POWER_19_5dBm);
    }
  }
  // Avant tout le reste : si la boite doit s'eteindre, rien d'autre n'a de sens.
  //
  // Le verrou est tenu des que la molette touche le bas, et lache une seconde
  // et demie plus tard, le carillon passe. C'est la seule fenetre ou la boite
  // peut survivre au declic de l'interrupteur, et elle est courte a dessein :
  // un micrologiciel bloque pendant qu'elle est ouverte garderait la batterie
  // connectee, molette eteinte.
  //
  // Sans verrou, sur le prototype, le declic coupe tout avant qu'on ait pu
  // dire quoi que ce soit : on laisse alors la boite tranquille.
  const bool peutSaluer = PIN_ARRET != 255 || batterie.surSecteur();
  switch (extinction.suivre(commandes.volume(), peutSaluer, batterie.surSecteur(), millis())) {
    case Extinction::Geste::TenirVerrou:  verrou(true);  break;
    case Extinction::Geste::LacherVerrou: verrou(false); break;
    case Extinction::Geste::Eteindre:
      adieuMarque = ADIEU_DIT;   // avant de sonner : eteindre() ne revient pas
      eteindre();
      break;
    default: break;
  }
  adieuMarque = extinction.adieuDit() ? ADIEU_DIT : 0;

  // Le reseau passe avant la scrutation NFC, qui ne tourne que toutes les
  // 250 ms : place apres, chaque requete web attendrait jusqu'a ce delai.
  reseau.loop();
  serveur.loop();
  batterie.lire();   // se limite elle-meme a une mesure toutes les deux secondes

  // Une version a l'essai est declaree bonne des qu'elle voit le reseau : c'est
  // la seule chose qu'on lui demande de prouver, parce que c'est la seule dont
  // depend la possibilite de la corriger.
  if (maj.enEssai() && reseau.connecte()) maj.valider();

  // Graver le micrologiciel pendant qu'une histoire joue, c'est demander a la
  // meme puce flash de servir deux maitres. On coupe le son, poliment.
  if (maj.occupee() && pointeuse.lecture() != Lecture::Arret) pointeuse.arreter("mise a jour en cours");

  ResultatAudio r;
  while (xQueueReceive(resultatsAudio, &r, 0) == pdTRUE)
    pointeuse.resultatOuverture(r.numero, r.ouverte, millis());
  pointeuse.suivre(finDePiste, fluxMuet, millis());
  rappelerSiOubliee();

  // Les reprises : la position se rafraichit toutes les trente secondes pendant
  // la lecture, pour une boite dont la batterie tomberait sans prevenir, et
  // tout changement s'ecrit sur la carte.
  {
    static uint32_t dernierRafraichi = 0;
    if (millis() - dernierRafraichi >= 30000) { dernierRafraichi = millis(); pointeuse.rafraichirReprise(); }
    ecrireReprises();
    // Le volume maximum vient d'etre change depuis la page : on l'applique.
    static uint8_t plafondApplique = 255;
    if (plafondApplique != biblio.volumeMax()) {
      plafondApplique = biblio.volumeMax();
      poster(Demande::Volume, String(), son());
    }
  }
  lireCommandeSerie();

  Evenement e = commandes.lire();
  if (e != Evenement::Rien) surCommande(e);

  if (TRACE_POT) {
    // Cadence fixe et inconditionnelle : c'est la seule facon de distinguer un
    // balayage regulier de la main d'un faux contact sur la piste. Une trace
    // declenchee par le changement melange les deux.
    static uint32_t trace = 0;
    if (millis() - trace > 200) {
      trace = millis();
      Serial.printf("brut %u\n", commandes.potBrut());
    }
  }
  if (millis() - derniereScrutation < POLL_MS) return;
  derniereScrutation = millis();

  uint8_t uid[7], len = 0;
  bool vue = nfc.lireTag(uid, len);
  if (vue) {
    absences = 0;
    if (!figurinePosee) { figurinePosee = true; surPose(enHex(uid, len)); }
  } else if (figurinePosee && ++absences >= MISSES_BEFORE_REMOVED) {
    figurinePosee = false; absences = 0; pointeuse.surRetrait();
  }

  const Lecture lecture = pointeuse.lecture();
  if (lecture == Lecture::Joue)             led(0, 30, 0);
  else if (lecture == Lecture::Chargement) led(0, 12, 30);
  else if (lecture == Lecture::Pause)      led(25, 12, 0);
  else if (figurinePosee)       led(0, 0, 25);
  else                          led(6, 0, 0);
}
