// (MB) Station logo: the radio finds, downloads, checks and saves station logos by itself.
// Enabled by STATION_LOGO in myoptions.h. How it works: stationlogo.cpp (top of the file).
#pragma once
#include "options.h"

#ifdef STATION_LOGO
#    include <Arduino.h>

#    ifdef LAYOUT_MB
#        define SLOGO_W 128 // (MB) layout MB: 128x128 logo (32 KB per file)
#        define SLOGO_H 128
#    else
#        define SLOGO_W 64
#        define SLOGO_H 64
#    endif
#    define SLOGO_BYTES (SLOGO_W * SLOGO_H * 2)
#    define SLOGO_DIR   "/logos"

// State of one station's logo
enum slStatus_e : uint8_t {
    SL_NONE = 0,     // not checked yet
    SL_OK = 1,       // logo downloaded by the radio
    SL_MANUAL = 2,   // manually uploaded logo (the radio does not change it)
    SL_NOTFOUND = 3, // no logo URL anywhere
    SL_REJECTED = 4, // there are URLs, but no logo met the rules
    SL_ERROR = 5     // network / memory error, retries sooner than SL_NOTFOUND
};

// Where the logo comes from
enum slSource_e : uint8_t { SLS_NONE = 0, SLS_ICY = 1, SLS_RB_URL = 2, SLS_RB_NAME = 3, SLS_USER = 4, SLS_HOME = 5, SLS_LAUTFM = 6 };

// Why the logo was rejected (last reason)
enum slReason_e : uint8_t {
    SLR_NONE = 0,
    SLR_FORMAT = 1,      // not PNG or JPG
    SLR_PROGRESSIVE = 2, // progressive JPG (the radio cannot open it)
    SLR_SMALL = 3,       // shorter side below 48 px
    SLR_ASPECT = 4,      // too elongated
    SLR_HUGE = 5,        // file or image too large
    SLR_DECODE = 6,      // could not be opened
    SLR_INVISIBLE = 7,   // barely visible on the background
    SLR_UNIFORM = 8,     // jednolita plama koloru
    SLR_DOWNLOAD = 9,    // download error
    SLR_NOSPACE = 10,    // no room in the radio memory
    SLR_MEMORY = 11      // no RAM
};

// (MB) Download from the remembered logo URL (_fromUrl)
enum slQuick_e : int8_t { SLQ_OK = 1, SLQ_NOURL = 0, SLQ_LATER = -1, SLQ_BAD = -2, SLQ_NET = -3 };
// (MB) Result of "search again" for the panel (/logos/info "res")
enum slCmdRes_e : uint8_t { SLC_NONE = 0, SLC_FOUND = 1, SLC_KEPT = 2, SLC_LATER = 3, SLC_DONE = 4 };

class StationLogo {
  public:
    void begin();

    // Logo key = hash of the station name from the playlist (without the leading dot).
    static uint32_t keyFor(const char* name);
    static void     pathFor(uint32_t key, char* out, size_t len);

    // Name and URL of station number n from the playlist (1..). Name without the leading dot.
    // The station list is kept in PSRAM (read once after each playlist change), no flash reads.
    bool     stationAt(uint16_t n, char* name, size_t nameLen, char* url, size_t urlLen);
    uint16_t stationCount();

    // Firmware or file upload: the logo task rests (about 20 s after the last data chunk).
    void holdOff();
    bool held() const;
    bool started() const { return _begun; } // (MB) false before begin() (e.g. IR wake-up check at boot)

    // Loads the logo into a SLOGO_W x SLOGO_H buffer (RGB565): first from PSRAM (downloaded while listening), then from the file. false = no logo.
    bool load(uint32_t key, uint16_t* buf);

    // Listening ranking (for /cpu): most listened stations in the last 30 days.
    void writeRankingText(String& out);

    // Change counter: grows after every new/deleted logo and after a playlist change.
    uint32_t version() const { return _version; }
    uint32_t playlistVersion() const { return _plVersion; }

    // Calls from other parts of the program
    void onIcyLogo(const char* url); // icy-logo header from the stream
    void onIcyUrl(const char* url);  // icy-url header from the stream (station home page)
    void onPlaylistChanged();        // after a new playlist is loaded

    // Commands from the web panel (non-blocking, done by the background task)
    void requestOne(uint16_t num, bool force);
    uint32_t lastChangedKey() const { return _lastChangedKey; } // 0 = general change
    bool removeLogo(uint32_t key);
    bool saveManual(uint32_t key, const uint8_t* data, size_t len, bool force = false); // RGB565; force: write to flash even during playback
    // (MB) Before a planned restart (firmware/file upload, reboot): the panel logo waiting in PSRAM goes to flash.
    void flushBeforeRestart();
    // (MB) Before deep sleep, with the sound already muted: everything waiting in RAM goes to flash (favourite logos at most maxMs).
    void flushBeforeSleep(uint32_t maxMs = 4000);

    // For the web panel
    void        writeInfoJson(Print& out); // the playing station and the 20 most listened
    const char* busyText();

  private:
    friend void stationLogoTask(void*);
    void _task();
    bool _process(uint16_t num, bool force, bool errRetry = false); // logo search for a station; true = there was work (network/write)
    uint8_t _res = SLC_NONE; // result of the last _process (SLC_*)

    struct Rec {
        uint32_t key;
        uint8_t  status;
        uint8_t  source;
        uint8_t  reason;
        uint8_t  flags;
        uint16_t day;
        uint16_t ver; // change counter of this station's logo file (image URL in the panel)
    };
    Rec* _find(uint32_t key);
    Rec* _get(uint32_t key); // find or add
    void _loadIndex();
    void _saveIndex();
    void _set(uint32_t key, uint8_t status, uint8_t source, uint8_t reason, int8_t hasFile = -1, bool saveNow = false);
    void _flushIndex(bool force);
    void _bumpVer(uint32_t key);
    bool _plEnsure(); // under _mtx: station list in PSRAM up to date

    // URL where the station logo was found (instead of the image): /logos/urls.txt.
    // Logos of stations outside the "favourites" are downloaded from it to PSRAM while listening, without a flash write.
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

    // Station listening time from exactly the last 30 days: /logos/listen.bin
  public:
    struct Listen {
        uint32_t key;
        uint16_t day;      // last day in the counters (days since 1970; 0 = date not known yet)
        uint16_t pad;
        uint32_t secs[30]; // secs[d % 30] = seconds listened on day d
    };

  private:
    static void     _roll(Listen& e, uint16_t today); // moves the counters to today (old days zeroed)
    static uint32_t _sum(const Listen& e, uint16_t today);
    Listen*  _listen = nullptr;
    uint16_t _listenCount = 0;
    bool     _listenDirty = false;
    bool     _listenUrgent = false; // RTC memory full: write to flash at the next chance
    uint32_t _listenSavedAt = 0;
    void     _loadListen();
    void     _saveListen();
    void     _addListen(uint32_t key, uint32_t secs, bool rtc = true); // rtc: also to RTC memory (survives a restart)
    uint32_t _listenSecs(uint32_t key); // suma z ostatnich 30 dni
    int      _topKeys(uint32_t* out, int maxN); // most listened stations from the playlist, from the top
    int      _topListenKeys(uint32_t* out, int maxN); // (MB) most listened by listening time alone (cleanup)
    bool     _isTop(uint32_t key);

    // Logos in PSRAM (downloaded while listening), the least recently used drops out first
    struct Cache {
        uint32_t  key;
        uint32_t  used;
        uint16_t* px;
        bool      pin; // (MB) manually uploaded logo waiting to be written to flash: never drops out of memory
    };
    Cache* _cache = nullptr;
    bool   _cacheGet(uint32_t key, uint16_t* buf);
    void   _cachePut(uint32_t key, const uint16_t* img, bool pin = false);
    void   _cacheDrop(uint32_t key);
    bool   _cacheHas(uint32_t key);

    bool _saveFile(uint32_t key, const uint16_t* img, bool hasFile, uint8_t src, uint8_t status); // writes the logo to flash
    bool _makeRoom(uint32_t forKey);  // no room: deletes the logo file of the least listened station outside the favourites
    bool _cleanOne();                 // radio not playing: deletes the logo file of one station outside the 25 most listened
    void _countFiles();               // file counters for /cpu
    uint16_t _nFiles = 0, _nManual = 0, _nClean = 0, _nWait = 0;
    void _promoteTop();               // favourite stations: writes the logo from PSRAM permanently (one per call)
    bool _quick(uint16_t num);        // station has played for 5 s: logo from the remembered URL to PSRAM
    int8_t _fromUrl(uint16_t num, const char* name, uint32_t key, uint8_t src); // one download from the remembered URL (SLQ_*)

    // station list in PSRAM: for station i: _plData + _plIdx[i] = "name\0url\0"
    char*     _plData = nullptr;
    uint32_t* _plIdx = nullptr;
    uint16_t  _plCount = 0;
    uint32_t  _plLoadedVer = 0;

    // home pages given by the stations themselves (icy-url header), remembered permanently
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
    void     _retrySoon(uint32_t key, bool alsoRejected); // station without a logo: check at the next chance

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
    volatile uint16_t _cmdResN = 0;   // (MB) station of the last finished panel command
    volatile uint8_t  _cmdRes = SLC_NONE;
    bool              _dirty = false;    // index changed, waiting for a bulk write
    uint32_t          _dirtyAt = 0;

    // icy-logo of the current station
    char     _icyUrl[512] = {0};
    uint16_t _icyNum = 0;
    char          _icyHome[256] = {0}; // icy-url of the current station
    uint16_t      _icyHomeNum = 0;
    volatile bool _icyHomeNew = false; // new icy-url / icy-logo: the background task remembers it and possibly tries again
    volatile bool _icyLogoNew = false;

    char _busy[96] = {0};
};

extern StationLogo stationLogo;

class AsyncWebServer;
void stationLogoRegisterWeb(AsyncWebServer& server);

#endif
