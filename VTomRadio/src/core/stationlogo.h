// (MB) Logo stacji: radio samo szuka, pobiera, sprawdza i zapisuje logo stacji (64x64).
// Włączane przez STATION_LOGO w myoptions.h. Opis działania: stationlogo.cpp (na górze pliku).
#pragma once
#include "options.h"

#ifdef STATION_LOGO
#    include <Arduino.h>

#    ifdef LAYOUT_F
#        define SLOGO_W 128 // (MB) uklad F: logo 128x128 (32 KB na plik)
#        define SLOGO_H 128
#    else
#        define SLOGO_W 64
#        define SLOGO_H 64
#    endif
#    define SLOGO_BYTES (SLOGO_W * SLOGO_H * 2)
#    define SLOGO_DIR   "/logos"

// Stan logo jednej stacji
enum slStatus_e : uint8_t {
    SL_NONE = 0,     // jeszcze nie sprawdzano
    SL_OK = 1,       // jest logo pobrane przez radio
    SL_MANUAL = 2,   // logo wgrane ręcznie (radio go nie zmienia)
    SL_NOTFOUND = 3, // nigdzie nie ma adresu logo
    SL_REJECTED = 4, // są adresy, ale żadne logo nie spełniło zasad
    SL_ERROR = 5     // błąd sieci / pamięci, spróbuje wcześniej niż przy SL_NOTFOUND
};

// Skąd jest logo
enum slSource_e : uint8_t { SLS_NONE = 0, SLS_ICY = 1, SLS_RB_URL = 2, SLS_RB_NAME = 3, SLS_USER = 4, SLS_HOME = 5, SLS_LAUTFM = 6 };

// Dlaczego logo odrzucono (ostatni powód)
enum slReason_e : uint8_t {
    SLR_NONE = 0,
    SLR_FORMAT = 1,      // nie PNG ani JPG
    SLR_PROGRESSIVE = 2, // JPG progresywny (radio go nie otworzy)
    SLR_SMALL = 3,       // krótszy bok poniżej 48 px
    SLR_ASPECT = 4,      // zbyt wydłużone
    SLR_HUGE = 5,        // plik albo obraz za duży
    SLR_DECODE = 6,      // nie dało się otworzyć
    SLR_INVISIBLE = 7,   // prawie nie widać na tle
    SLR_UNIFORM = 8,     // jednolita plama koloru
    SLR_DOWNLOAD = 9,    // błąd pobierania
    SLR_NOSPACE = 10,    // brak miejsca w pamięci radia
    SLR_MEMORY = 11      // brak RAM
};

class StationLogo {
  public:
    void begin();

    // Klucz logo = skrót nazwy stacji z listy (bez kropki na początku).
    static uint32_t keyFor(const char* name);
    static void     pathFor(uint32_t key, char* out, size_t len);

    // Nazwa i adres stacji o numerze n z listy (1..). Nazwa bez kropki na początku.
    // Lista stacji jest trzymana w PSRAM (wczytana raz po każdej zmianie listy), bez czytania flash.
    bool     stationAt(uint16_t n, char* name, size_t nameLen, char* url, size_t urlLen);
    uint16_t stationCount();

    // Wgrywanie programu lub plików: zadanie logo odpoczywa (ok. 20 s od ostatniego kawałka danych).
    void holdOff();
    bool held() const;

    // Wczytuje logo do bufora 64x64 (RGB565): najpierw z PSRAM (logo pobrane przy słuchaniu), potem z pliku. false = brak logo.
    bool load(uint32_t key, uint16_t* buf);

    // Ranking słuchania (dla /cpu): najczęściej słuchane stacje w ostatnich 30 dniach.
    void writeRankingText(String& out);

    // Licznik zmian: rośnie po każdym nowym/usuniętym logo i po zmianie listy stacji.
    uint32_t version() const { return _version; }
    uint32_t playlistVersion() const { return _plVersion; }

    // Wywołania z innych miejsc programu
    void onIcyLogo(const char* url); // nagłówek icy-logo ze strumienia
    void onIcyUrl(const char* url);  // nagłówek icy-url ze strumienia (strona domowa stacji)
    void onPlaylistChanged();        // po wczytaniu nowej listy stacji

    // Polecenia z panelu WWW (nie blokują, wykonuje je zadanie w tle)
    void requestOne(uint16_t num, bool force);
    uint32_t lastChangedKey() const { return _lastChangedKey; } // 0 = zmiana ogólna
    bool removeLogo(uint32_t key);
    bool saveManual(uint32_t key, const uint8_t* data, size_t len, bool force = false); // RGB565; force: zapis na flash nawet w czasie grania
    // (MB) Przed zaplanowanym restartem (wgranie programu/plików, reboot): logo z panelu czekające w PSRAM idzie na flash.
    void flushBeforeRestart();

    // Dla panelu WWW
    void        writeInfoJson(Print& out); // grająca stacja i 20 najczęściej słuchanych
    const char* busyText();

  private:
    friend void stationLogoTask(void*);
    void _task();
    bool _process(uint16_t num, bool force); // szukanie logo stacji; true = była praca (sieć/zapis)

    struct Rec {
        uint32_t key;
        uint8_t  status;
        uint8_t  source;
        uint8_t  reason;
        uint8_t  flags;
        uint16_t day;
        uint16_t ver; // licznik zmian pliku logo tej stacji (adres obrazka w panelu)
    };
    Rec* _find(uint32_t key);
    Rec* _get(uint32_t key); // znajdź albo dodaj
    void _loadIndex();
    void _saveIndex();
    void _set(uint32_t key, uint8_t status, uint8_t source, uint8_t reason, int8_t hasFile = -1, bool saveNow = false);
    void _flushIndex(bool force);
    void _bumpVer(uint32_t key);
    bool _plEnsure(); // pod _mtx: lista stacji w PSRAM aktualna

    // Adres, pod którym znaleziono logo stacji (zamiast obrazka): /logos/urls.txt.
    // Logo stacji spoza "ulubionych" pobiera się z niego przy słuchaniu do PSRAM, bez zapisu na flash.
    struct Url {
        uint32_t key;
        char     url[400];
    };
    Url*     _urls = nullptr;
    uint16_t _urlCount = 0;
    bool     _urlsDirty = false;
    uint32_t _urlsAt = 0;
    void     _loadUrls();
    void     _saveUrls();
    void     _setUrl(uint32_t key, const char* url);
    bool     _urlFor(uint32_t key, char* out, size_t len);
    void     _dropUrl(uint32_t key);

    // Czas słuchania stacji z dokładnie ostatnich 30 dni: /logos/listen.bin
  public:
    struct Listen {
        uint32_t key;
        uint16_t day;      // ostatni dzień w licznikach (dni od 1970; 0 = data jeszcze nieznana)
        uint16_t pad;
        uint32_t secs[30]; // secs[d % 30] = sekundy słuchania w dniu d
    };

  private:
    static void     _roll(Listen& e, uint16_t today); // przesuwa liczniki do dziś (stare dni zerowane)
    static uint32_t _sum(const Listen& e, uint16_t today);
    Listen*  _listen = nullptr;
    uint16_t _listenCount = 0;
    bool     _listenDirty = false;
    bool     _listenUrgent = false; // pamięć RTC pełna: zapis na flash przy najbliższej okazji
    uint32_t _listenSavedAt = 0;
    void     _loadListen();
    void     _saveListen();
    void     _addListen(uint32_t key, uint32_t secs, bool rtc = true); // rtc: też do pamięci RTC (przeżywa restart)
    uint32_t _listenSecs(uint32_t key); // suma z ostatnich 30 dni
    int      _topKeys(uint32_t* out, int maxN); // najczęściej słuchane stacje z listy, od góry
    bool     _isTop(uint32_t key);

    // Logo w PSRAM (pobrane przy słuchaniu), najdłużej nieużywane wypada pierwsze
    struct Cache {
        uint32_t  key;
        uint32_t  used;
        uint16_t* px;
        bool      pin; // (MB) logo wgrane ręcznie, czeka na zapis na flash: nie wypada z pamięci
    };
    Cache* _cache = nullptr;
    bool   _cacheGet(uint32_t key, uint16_t* buf);
    void   _cachePut(uint32_t key, const uint16_t* img, bool pin = false);
    void   _cacheDrop(uint32_t key);
    bool   _cacheHas(uint32_t key);

    bool _saveFile(uint32_t key, const uint16_t* img, bool hasFile, uint8_t src, uint8_t status); // zapis logo na flash
    bool _makeRoom(uint32_t forKey);  // brak miejsca: usuwa plik logo najrzadziej słuchanej stacji spoza ulubionych
    bool _cleanOne();                 // radio nie gra: usuwa plik logo jednej stacji spoza 25 najczęściej słuchanych
    void _countFiles();               // liczniki plików dla /cpu
    uint16_t _nFiles = 0, _nManual = 0, _nClean = 0, _nWait = 0;
    void _promoteTop();               // ulubione stacje: logo z PSRAM zapisuje na stałe (jedno na wywołanie)
    bool _quick(uint16_t num);        // stacja gra 5 s: logo z zapamiętanego adresu do PSRAM

    // lista stacji w PSRAM: dla stacji i: _plData + _plIdx[i] = "nazwa\0adres\0"
    char*     _plData = nullptr;
    uint32_t* _plIdx = nullptr;
    uint16_t  _plCount = 0;
    uint32_t  _plLoadedVer = 0;

    // strony domowe podane przez same stacje (nagłówek icy-url), zapamiętane na stałe
    struct Home {
        uint32_t key;
        char     url[124];
    };
    Home*    _homes = nullptr;
    uint16_t _homeCount = 0;
    bool     _homesDirty = false;
    uint32_t _homesAt = 0;
    void     _loadHomes();
    void     _saveHomes();
    bool     _setHome(uint32_t key, const char* url); // true = nowa/zmieniona
    bool     _homeFor(uint32_t key, char* out, size_t len);
    void     _retrySoon(uint32_t key, bool alsoRejected); // stacja bez logo: sprawdzić przy najbliższej okazji

    Rec*              _recs = nullptr;
    uint16_t          _count = 0;
    uint16_t          _cap = 0;
    bool              _begun = false;
    volatile uint32_t _version = 1;
    volatile uint32_t _plVersion = 1;
    volatile uint32_t _lastChangedKey = 0;
    SemaphoreHandle_t _mtx = nullptr;

    // polecenia
    volatile uint16_t _cmdOne = 0;
    volatile bool     _cmdOneForce = false;
    bool              _dirty = false;    // spis zmieniony, czeka na zapis zbiorczy
    uint32_t          _dirtyAt = 0;

    // icy-logo bieżącej stacji
    char     _icyUrl[512] = {0};
    uint16_t _icyNum = 0;
    char          _icyHome[256] = {0}; // icy-url bieżącej stacji
    uint16_t      _icyHomeNum = 0;
    volatile bool _icyHomeNew = false; // nowe icy-url / icy-logo: zadanie w tle zapamięta i ewentualnie spróbuje od nowa
    volatile bool _icyLogoNew = false;

    char _busy[96] = {0};
};

extern StationLogo stationLogo;

class AsyncWebServer;
void stationLogoRegisterWeb(AsyncWebServer& server);

#endif
