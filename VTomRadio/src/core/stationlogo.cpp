/* (MB) Station logo - the radio finds, downloads, checks and saves logos by itself (no computer needed).

   How it works:
   - The logo belongs to the station NAME from the playlist (FNV-1a hash, file /logos/xxxxxxxx.565).
     Reordering stations breaks nothing; renaming = a new station.
   - Background task (core 0, lowest priority):
       * station plays for 5 s -> the logo from the remembered URL (urls.txt) is downloaded to PSRAM (no flash write),
       * station plays steadily for 15 s -> if there is no logo and no URL, it searches for one,
       * commands from the web panel (/logos.html): search again, upload a file, delete (for the playing station and the top 20).
     The radio does NOT scan the whole playlist (since 2026-12-04): a series of flash writes/reads made the audio stutter.
     It only works on the station being listened to; flash writes one at a time, with pauses.
   - Order of sources: icy-logo header from the stream, radio-browser by stream URL,
     radio-browser by identical name, laut.fm API (laut.fm stations), station home page
     (from radio-browser or from the icy-url header): apple-touch-icon, large icon, og:image.
     A manually uploaded logo always wins.
   - Downloads only with a full audio buffer (at least 3 s of audio), one file at a time.
   - Rules (otherwise the logo is not shown): PNG (also inside ICO) or baseline JPG, shorter side >= 48 px,
     aspect ratio up to 2.5:1, file up to 1 MB, image visible on the background and not uniform.
   - Permanently (file on flash) it keeps the logos of the 20 most listened stations (listening time from the last
     30 days, a station counts after 2 min of playback; listen.bin) and manually uploaded logos.
     Others: only the URL, the image in PSRAM (last 40), downloaded while listening.
     When the radio has not played for 2 min: deletes logo files of stations outside the top 25 (one per minute, URL kept).
   - A flash write stalls both cores for 50-500 ms (measured 2026-12-04, /logos directory with 100 files: 535 ms
     = about 0.5 s of silence), while the I2S output has only about 70 ms of reserve. A full input buffer does NOT help.
     So all writes of the logo task (files, indexes, listening time) only when the radio has not played for 2 min,
     and with non-stop playback once a night (3:00-3:30). Until then a new logo waits in PSRAM (slFlashOk).
   - Result: 64x64 RGB565 (8 KB; 128x128 = 32 KB in layout MB) on the theme background. No logo / rejected: retry after 30 days
     (network error: after 1 day).
*/
#include "stationlogo.h"
#ifdef STATION_LOGO
#    include <LittleFS.h>
#    include <HTTPClient.h>
#    include <NetworkClient.h>
#    include <NetworkClientSecure.h>
#    include <LovyanGFX.hpp>
#    include <time.h>
#    include <stddef.h>
#    include "esp_attr.h"
#    include "config.h"
#    include "player.h"
#    include "network.h"
#    include "stationlogo_html.h"
#    include "../AsyncWebServer/ESPAsyncWebServer.h"

StationLogo stationLogo;

#    define SL_INDEX_PATH    SLOGO_DIR "/index.bin"
#    define SL_INDEX_TMP     SLOGO_DIR "/index.tmp"
#    define SL_MAGIC         0x31474C53u // "SLG1"
#    define SL_MIN_SIDE      48
#    define SL_MAX_ASPECT    2.5f
#    define SL_MAX_FILE      (1024 * 1024)
#    define SL_MAX_DIM       2000 // image downloaded directly (without wsrv.nl): a larger JPG takes seconds to decode
#    define SL_DECODE_MAX    256       // image decoded to at most 256 px, then averaged down to the logo size
#    define SL_MAX_PNG_PIX   1500000   // a larger PNG takes too long to decode in one go (core 0 watchdog)
#    define SL_RETRY_DAYS    30
#    define SL_RETRY_ERRDAYS 1
#    define SL_MIN_FREE_FS   (256 * 1024)
#    define SL_SETTLE_MS     15000
#    define SL_ERR_RETRY_MS  600000 // (MB) network error: search again after 10, 20, 30 min of listening the same station
#    define SL_ERR_TRIES     3
#    define SL_BUF_SECONDS   3
#    define SL_BUF_MAX_PCT   40 // but at most 40% of the buffer (FLAC: 3 s is more than the buffer usually holds)
#    define SL_MAX_CANDS     10
#    define SL_MAX_HOMES     3            // at most 3 home pages per station
#    define SL_HTML_MAX      (192 * 1024) // only the beginning of the home page is read
#    define SL_ALGO          5            // search method version: after a change the radio searches again where it found nothing
#    define SL_URL_LEN       512 // logo URLs can be long (e.g. Mediaset ~270 characters)
#    define SL_UA            "Mozilla/5.0 (compatible; VTomRadio-logo/1.0)" // some sites reject unknown programs
#    define SL_MAX_RECS      1000
#    define SL_INDEX_SAVE_MS 30000 // index saved in bulk at most every 30 s
#    define SL_MIN_INT_RAM   50000 // free internal RAM needed for any work
#    define SL_HOLD_MS       20000 // after the last chunk of an uploaded file/firmware
#    define SL_HOMES_PATH    SLOGO_DIR "/homes.txt"
#    define SL_MAX_HOMESAVE  400
#    define SLF_FILE         0x01  // Rec.flags: logo file exists
#    define SLF_PEND         0x02  // Rec.flags: manually uploaded logo waits in PSRAM to be written to flash
#    define SL_URLS_PATH     SLOGO_DIR "/urls.txt"
#    define SL_LISTEN_PATH   SLOGO_DIR "/listen.bin"
#    define SL_LISTEN_TMP    SLOGO_DIR "/listen.tmp"
#    define SL_LISTEN_MAGIC1 0x314E534Cu // "LSN1": dawny zapis z wygaszaniem
#    define SL_LISTEN_MAGIC  0x324E534Cu // "LSN2": 30 daily counters per station
#    define SL_LISTEN_DAYS   30
#    define SL_MAX_URLS      400
#    define SL_MAX_LISTEN    400
#    define SL_CACHE_N       40     // logos in PSRAM (SLOGO_BYTES each: 8 KB, 32 KB in layout MB)
#    define SL_TOP_N         20     // this many most listened stations keep their logo permanently
#    define SL_KEEP_N        25     // logo files of stations outside this many most listened are deleted (5 spare places)
#    define SL_IDLE_MS       120000 // "radio not playing": for 2 min (a station change alone does not count)
#    define SL_QUICK_MS      5000   // logo from the remembered URL: after 5 s of playback
#    define SL_LISTEN_MIN_S  120    // a station counts as listened after 2 min of playback
#    define SL_IDLE_STEP_MS  5000   // radio not playing: favourite logo write / cleanup every 5 s
#    define SL_NIGHT_HOUR    3      // with non-stop playback flash writes at night, from 3:00 to 3:30
#    define SLS_GUESS        0x80  // candidate marker: guessed URL (a missing file is not an error)

static const char* const RB_HOSTS[] = {"all.api.radio-browser.info", "de1.api.radio-browser.info", "de2.api.radio-browser.info", "fi1.api.radio-browser.info"};

/* ------------------------------------------------------------------ tools */

// Firmware upload (player lock) or file upload (holdOff from netserver): the logo task waits.
static volatile uint32_t s_holdUntil = 0;
static bool              slHeld() {
    if (player.updateLocked()) return true;
    uint32_t h = s_holdUntil;
    return h && (int32_t)(millis() - h) < 0;
}
void StationLogo::holdOff() {
    uint32_t t = millis() + SL_HOLD_MS;
    s_holdUntil = t ? t : 1;
}
bool StationLogo::held() const { return slHeld(); }

struct SlLock {
    SemaphoreHandle_t m;
    explicit SlLock(SemaphoreHandle_t mm) : m(mm) {
        if (m) xSemaphoreTakeRecursive(m, portMAX_DELAY);
    }
    ~SlLock() {
        if (m) xSemaphoreGiveRecursive(m);
    }
};

// Flash write statistics (for /cpu): count, longest, longest during playback, postponed, deleted files.
static volatile uint32_t s_fwN = 0, s_fwMaxMs = 0, s_fwMaxPlayMs = 0, s_fwPlayN = 0, s_fwClean = 0;
static void              slFwStat(uint32_t t0) {
    const uint32_t ms = millis() - t0;
    s_fwN++;
    if (ms > s_fwMaxMs) s_fwMaxMs = ms;
    if (player.isRunning()) {
        s_fwPlayN++;
        if (ms > s_fwMaxPlayMs) s_fwMaxPlayMs = ms;
    }
}

// How many bytes in the audio buffer mean "calm": `seconds` s of audio, but at most SL_BUF_MAX_PCT % of the buffer.
static uint32_t slBufNeed(uint8_t seconds) {
    const uint32_t kbps = config.station.bitrate;
    uint32_t       need = kbps ? kbps * 1000 / 8 * seconds : 48 * 1024;
    if (need < 32 * 1024) need = 32 * 1024;
    const uint32_t size = player.inBufferFilled() + player.inBufferFree();
    if (size && need > size / 100 * SL_BUF_MAX_PCT) need = size / 100 * SL_BUF_MAX_PCT;
    return need;
}

// A flash write/delete stalls both cores (audio too): only when the radio has not played for 2 min
// or in the night window (radio playing non-stop). s_playedAt and s_night are set by the logo task every second.
static volatile uint32_t s_playedAt = 0;
static volatile bool     s_night = false;
static bool              slIdle() { return !player.isRunning() && millis() - s_playedAt >= SL_IDLE_MS; }
static bool              slFlashOk() {
    if (slHeld()) return false;
    return s_night || slIdle();
}

static uint16_t slToday() {
    time_t t = time(nullptr);
    if (t < 1700000000) return 0; // time not known yet
    return (uint16_t)(t / 86400);
}

// Listening minutes not yet on flash, kept in RTC memory: survives a firmware upload, restart and hang,
// not a power cut (then at most 30 min is lost). Writing RTC memory does not touch flash, so the audio does not stutter.
#    define SL_RTC_MAGIC 0x31435452u // "RTC1"
#    define SL_RTC_N     32
struct SlRtc {
    uint32_t magic;
    uint32_t n;
    struct {
        uint32_t key, secs;
    } e[SL_RTC_N];
    uint32_t sum;
};
RTC_NOINIT_ATTR static SlRtc s_rtc;
static uint32_t slRtcSum() {
    uint32_t       h = 2166136261u;
    const uint8_t* p = (const uint8_t*)&s_rtc;
    for (size_t i = 0; i < offsetof(SlRtc, sum); i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}
static bool slRtcValid() { return s_rtc.magic == SL_RTC_MAGIC && s_rtc.n <= SL_RTC_N && s_rtc.sum == slRtcSum(); }
static void slRtcClear() {
    s_rtc.magic = SL_RTC_MAGIC;
    s_rtc.n = 0;
    s_rtc.sum = slRtcSum();
}
static bool slRtcAdd(uint32_t key, uint32_t secs) { // false = no room
    if (!slRtcValid()) slRtcClear();
    for (uint32_t i = 0; i < s_rtc.n; i++)
        if (s_rtc.e[i].key == key) {
            s_rtc.e[i].secs += secs;
            s_rtc.sum = slRtcSum();
            return true;
        }
    if (s_rtc.n >= SL_RTC_N) return false;
    s_rtc.e[s_rtc.n].key = key;
    s_rtc.e[s_rtc.n].secs = secs;
    s_rtc.n++;
    s_rtc.sum = slRtcSum();
    return true;
}

uint32_t StationLogo::keyFor(const char* name) {
    if (!name) return 0;
    while (*name == '.' || *name == ' ') name++;
    size_t n = strlen(name);
    while (n && name[n - 1] == ' ') n--;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= (uint8_t)name[i];
        h *= 16777619u;
    }
    return h ? h : 1;
}

void StationLogo::pathFor(uint32_t key, char* out, size_t len) { snprintf(out, len, SLOGO_DIR "/%08lx.565", (unsigned long)key); }

static void slStripDot(char* s) {
    if (s[0] == '.') memmove(s, s + 1, strlen(s));
}

// Station list in PSRAM: read from flash once after each playlist change (onPlaylistChanged).
// Before, every station query (scan: about 20 per second) read flash, which stalls both cores.
// Numbering as in config.indexPlaylist(): station n = the n-th valid line of playlist.csv.
bool StationLogo::_plEnsure() {
    if (_plData && _plLoadedVer == _plVersion) return true;
    free(_plData);
    free(_plIdx);
    _plData = nullptr;
    _plIdx = nullptr;
    _plCount = 0;
    const uint32_t ver = _plVersion;
    File           pl = LittleFS.open(PLAYLIST_PATH, "r");
    if (!pl) return false;
    size_t len = pl.size();
    char*  raw = (char*)ps_malloc(len + 1);
    if (!raw) {
        pl.close();
        return false;
    }
    len = pl.read((uint8_t*)raw, len);
    pl.close();
    raw[len] = 0;
    uint32_t lines = 1;
    for (size_t i = 0; i < len; i++)
        if (raw[i] == '\n') lines++;
    _plIdx = (uint32_t*)ps_malloc(lines * sizeof(uint32_t));
    _plData = (char*)ps_malloc(len + 2 * lines + 1); // name and URL are parts of the line: they always fit
    if (!_plIdx || !_plData) {
        free(raw);
        free(_plIdx);
        free(_plData);
        _plIdx = nullptr;
        _plData = nullptr;
        return false;
    }
    char   name[BUFLEN], url[BUFLEN];
    int    ovol;
    size_t w = 0;
    for (char* line = raw; line && *line;) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char* cur = line;
        line = nl ? nl + 1 : nullptr;
        if (!config.parseCSV(cur, name, sizeof(name), url, sizeof(url), ovol)) continue;
        slStripDot(name);
        if (_plCount == 0xFFFF) break;
        _plIdx[_plCount++] = w;
        size_t a = strlen(name) + 1, b = strlen(url) + 1;
        memcpy(_plData + w, name, a);
        memcpy(_plData + w + a, url, b);
        w += a + b;
    }
    free(raw);
    _plLoadedVer = ver;
    return true;
}

uint16_t StationLogo::stationCount() {
    SlLock l(_mtx);
    return _plEnsure() ? _plCount : 0;
}

bool StationLogo::stationAt(uint16_t n, char* name, size_t nameLen, char* url, size_t urlLen) {
    SlLock l(_mtx);
    if (n == 0 || !_plEnsure() || n > _plCount) return false;
    const char* nm = _plData + _plIdx[n - 1];
    strlcpy(name, nm, nameLen);
    if (url && urlLen) strlcpy(url, nm + strlen(nm) + 1, urlLen);
    return true;
}

bool StationLogo::load(uint32_t key, uint16_t* buf) {
    if (!key || !buf) return false;
    if (_cacheGet(key, buf)) return true;
    char path[32];
    pathFor(key, path, sizeof(path));
    if (!LittleFS.exists(path)) return false;
    File f = LittleFS.open(path, "r");
    if (!f) return false;
    bool ok = f.size() == SLOGO_BYTES && f.read((uint8_t*)buf, SLOGO_BYTES) == SLOGO_BYTES;
    f.close();
    return ok;
}

/* ------------------------------------------------------------------ spis (index.bin) */

StationLogo::Rec* StationLogo::_find(uint32_t key) {
    for (uint16_t i = 0; i < _count; i++)
        if (_recs[i].key == key) return &_recs[i];
    return nullptr;
}

StationLogo::Rec* StationLogo::_get(uint32_t key) {
    Rec* r = _find(key);
    if (r) return r;
    if (_count >= _cap) {
        uint16_t newCap = _cap ? _cap * 2 : 256;
        if (newCap > SL_MAX_RECS) newCap = SL_MAX_RECS;
        if (newCap <= _cap) return nullptr;
        Rec* n = (Rec*)ps_realloc(_recs, sizeof(Rec) * newCap);
        if (!n) return nullptr;
        _recs = n;
        _cap = newCap;
    }
    r = &_recs[_count++];
    memset(r, 0, sizeof(Rec));
    r->key = key;
    return r;
}

void StationLogo::_loadIndex() {
    SlLock l(_mtx);
    _count = 0;
    File f = LittleFS.open(SL_INDEX_PATH, "r");
    if (!f) return;
    uint32_t hdr[2] = {0, 0}; // magic, (count | auto<<16)
    if (f.read((uint8_t*)hdr, sizeof(hdr)) != sizeof(hdr) || hdr[0] != SL_MAGIC) {
        f.close();
        return;
    }
    uint16_t cnt = hdr[1] & 0xFFFF;
    const uint8_t algo = hdr[1] >> 24;   // search method version this index was made with
    for (uint16_t i = 0; i < cnt; i++) {
        Rec r;
        if (f.read((uint8_t*)&r, sizeof(r)) != sizeof(r)) break;
        // new logo sources: check stations without a logo right away, not after 30 days
        if (algo < SL_ALGO && (r.status == SL_NOTFOUND || r.status == SL_REJECTED || r.status == SL_ERROR)) r.day = 0;
        Rec* d = _get(r.key);
        if (!d) break;
        *d = r;
    }
    f.close();
    if (algo < SL_ALGO) {
        _dirty = true;
        _dirtyAt = millis();
    }
}

void StationLogo::_saveIndex() {
    SlLock         l(_mtx);
    const uint32_t t0 = millis();
    File           f = LittleFS.open(SL_INDEX_TMP, "w");
    if (!f) return;
    uint32_t hdr[2] = {SL_MAGIC, (uint32_t)_count | ((uint32_t)SL_ALGO << 24)};
    f.write((const uint8_t*)hdr, sizeof(hdr));
    if (_count) f.write((const uint8_t*)_recs, sizeof(Rec) * _count);
    f.close();
    LittleFS.remove(SL_INDEX_PATH);
    LittleFS.rename(SL_INDEX_TMP, SL_INDEX_PATH);
    slFwStat(t0);
}

// Change an entry. Written to flash in bulk (every SL_INDEX_SAVE_MS), because every write briefly stalls
// both cores (audio decoding too). saveNow: changes from the panel (rare).
void StationLogo::_set(uint32_t key, uint8_t status, uint8_t source, uint8_t reason, int8_t hasFile, bool saveNow) {
    SlLock l(_mtx);
    Rec* r = _get(key);
    if (!r) return;
    r->status = status;
    r->source = source;
    r->reason = reason;
    r->day = slToday();
    if (hasFile >= 0) r->flags = hasFile ? (r->flags | SLF_FILE) : (r->flags & ~SLF_FILE);
    if (saveNow) {
        _saveIndex();
        _dirty = false;
    } else if (!_dirty) {
        _dirty = true;
        _dirtyAt = millis();
    }
}

void StationLogo::_flushIndex(bool force) {
    SlLock l(_mtx);
    if (!force) {
        const uint32_t now = millis();
        const bool     due = (_homesDirty && now - _homesAt >= SL_INDEX_SAVE_MS) || (_urlsDirty && now - _urlsAt >= SL_INDEX_SAVE_MS) ||
                         (_dirty && now - _dirtyAt >= SL_INDEX_SAVE_MS);
        if (!due || !slFlashOk()) return; // radio playing: write once it stops
    }
    if (_homesDirty && (force || millis() - _homesAt >= SL_INDEX_SAVE_MS)) _saveHomes();
    if (_urlsDirty && (force || millis() - _urlsAt >= SL_INDEX_SAVE_MS)) _saveUrls();
    if (_dirty && (force || millis() - _dirtyAt >= SL_INDEX_SAVE_MS)) {
        _saveIndex();
        _dirty = false;
    }
}

/* ------------------------------------------------------------------ strony podane przez stacje (icy-url) */

void StationLogo::_loadHomes() {
    SlLock l(_mtx);
    if (!_homes) _homes = (Home*)ps_calloc(SL_MAX_HOMESAVE, sizeof(Home));
    _homeCount = 0;
    if (!_homes) return;
    File f = LittleFS.open(SL_HOMES_PATH, "r");
    if (!f) return;
    size_t len = f.size();
    char*  buf = (char*)ps_malloc(len + 1);
    if (buf) {
        len = f.read((uint8_t*)buf, len);
        buf[len] = 0;
    }
    f.close();
    if (!buf) return;
    for (char* line = buf; line && *line && _homeCount < SL_MAX_HOMESAVE;) { // line: "key url"
        char* nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char* sp = strchr(line, ' ');
        if (sp && sp - line == 8 && strlen(sp + 1) < sizeof(Home::url)) {
            _homes[_homeCount].key = strtoul(line, nullptr, 16);
            strlcpy(_homes[_homeCount].url, sp + 1, sizeof(Home::url));
            _homeCount++;
        }
        line = nl ? nl + 1 : nullptr;
    }
    free(buf);
}

void StationLogo::_saveHomes() { // through a temporary file: a power loss during the write does not wipe the list
    SlLock         l(_mtx);
    const uint32_t t0 = millis();
    File           f = LittleFS.open(SL_HOMES_PATH ".tmp", "w");
    if (!f) return;
    for (uint16_t i = 0; i < _homeCount; i++) f.printf("%08lx %s\n", (unsigned long)_homes[i].key, _homes[i].url);
    f.close();
    LittleFS.remove(SL_HOMES_PATH);
    LittleFS.rename(SL_HOMES_PATH ".tmp", SL_HOMES_PATH);
    _homesDirty = false;
    slFwStat(t0);
}

bool StationLogo::_setHome(uint32_t key, const char* url) {
    SlLock l(_mtx);
    if (!_homes || strlen(url) >= sizeof(Home::url)) return false;
    Home* h = nullptr;
    for (uint16_t i = 0; i < _homeCount; i++)
        if (_homes[i].key == key) h = &_homes[i];
    if (h && strcmp(h->url, url) == 0) return false;
    if (!h) {
        if (_homeCount >= SL_MAX_HOMESAVE) return false;
        h = &_homes[_homeCount++];
        h->key = key;
    }
    strlcpy(h->url, url, sizeof(h->url));
    if (!_homesDirty) {
        _homesDirty = true;
        _homesAt = millis();
    }
    return true;
}

bool StationLogo::_homeFor(uint32_t key, char* out, size_t len) {
    SlLock l(_mtx);
    for (uint16_t i = 0; i < _homeCount; i++)
        if (_homes[i].key == key) {
            strlcpy(out, _homes[i].url, len);
            return true;
        }
    return false;
}

// A station without a logo got a new source: check again at the next chance (15 s of playback, scan).
// alsoRejected = false: a logo from the station header that was already rejected does not come back every time the station starts.
void StationLogo::_retrySoon(uint32_t key, bool alsoRejected) {
    SlLock l(_mtx);
    Rec*   r = _find(key);
    if (r && (r->status == SL_NOTFOUND || r->status == SL_ERROR || (alsoRejected && r->status == SL_REJECTED))) r->day = 0; // "dawno sprawdzane"
}

void StationLogo::_bumpVer(uint32_t key) {
    SlLock l(_mtx);
    Rec*   r = _find(key);
    if (!r) return;
    r->ver++;
    if (!_dirty) { // saved together with the index
        _dirty = true;
        _dirtyAt = millis();
    }
}

/* ------------------------------------------------------------------ adresy logo (urls.txt) */

void StationLogo::_loadUrls() {
    SlLock l(_mtx);
    if (!_urls) _urls = (Url*)ps_calloc(SL_MAX_URLS, sizeof(Url));
    _urlCount = 0;
    if (!_urls) return;
    File f = LittleFS.open(SL_URLS_PATH, "r");
    if (!f) return;
    size_t len = f.size();
    char*  buf = (char*)ps_malloc(len + 1);
    if (buf) {
        len = f.read((uint8_t*)buf, len);
        buf[len] = 0;
    }
    f.close();
    if (!buf) return;
    for (char* line = buf; line && *line && _urlCount < SL_MAX_URLS;) { // line: "key url"
        char* nl = strchr(line, '\n');
        if (nl) *nl = 0;
        char* sp = strchr(line, ' ');
        if (sp && sp - line == 8 && strlen(sp + 1) < sizeof(Url::url)) {
            _urls[_urlCount].key = strtoul(line, nullptr, 16);
            strlcpy(_urls[_urlCount].url, sp + 1, sizeof(Url::url));
            _urlCount++;
        }
        line = nl ? nl + 1 : nullptr;
    }
    free(buf);
}

void StationLogo::_saveUrls() { // through a temporary file: a power loss during the write does not wipe the list
    SlLock         l(_mtx);
    const uint32_t t0 = millis();
    File           f = LittleFS.open(SL_URLS_PATH ".tmp", "w");
    if (!f) return;
    for (uint16_t i = 0; i < _urlCount; i++) f.printf("%08lx %s\n", (unsigned long)_urls[i].key, _urls[i].url);
    f.close();
    LittleFS.remove(SL_URLS_PATH);
    LittleFS.rename(SL_URLS_PATH ".tmp", SL_URLS_PATH);
    _urlsDirty = false;
    slFwStat(t0);
}

void StationLogo::_setUrl(uint32_t key, const char* url) {
    SlLock l(_mtx);
    if (!_urls || !url || strlen(url) >= sizeof(Url::url) || strchr(url, '\n')) return;
    Url* u = nullptr;
    for (uint16_t i = 0; i < _urlCount; i++)
        if (_urls[i].key == key) u = &_urls[i];
    if (u && strcmp(u->url, url) == 0) return;
    if (!u) {
        if (_urlCount >= SL_MAX_URLS) return;
        u = &_urls[_urlCount++];
        u->key = key;
    }
    strlcpy(u->url, url, sizeof(u->url));
    if (!_urlsDirty) {
        _urlsDirty = true;
        _urlsAt = millis();
    }
}

bool StationLogo::_urlFor(uint32_t key, char* out, size_t len) { // out = nullptr: only check whether it exists
    SlLock l(_mtx);
    for (uint16_t i = 0; i < _urlCount; i++)
        if (_urls[i].key == key) {
            if (out) strlcpy(out, _urls[i].url, len);
            return true;
        }
    return false;
}

void StationLogo::_dropUrl(uint32_t key) {
    SlLock l(_mtx);
    for (uint16_t i = 0; i < _urlCount; i++)
        if (_urls[i].key == key) {
            _urls[i] = _urls[--_urlCount];
            if (!_urlsDirty) {
                _urlsDirty = true;
                _urlsAt = millis();
            }
            return;
        }
}

/* ------------------------------------------------------------------ listening time (listen.bin) */

// Listening time from exactly the last 30 days: each station has 30 counters (seconds on a given day),
// secs[d % 30] = day d. A day from 31 days ago drops out entirely.
void StationLogo::_roll(Listen& e, uint16_t today) {
    if (!today) return; // time not known yet: counts towards the last known day
    if (!e.day) {       // seconds saved before the radio knew the date: counted to today
        const uint32_t v = e.secs[0];
        memset(e.secs, 0, sizeof(e.secs));
        e.secs[today % SL_LISTEN_DAYS] = v;
        e.day = today;
        return;
    }
    if (today <= e.day) return;
    const uint16_t gap = today - e.day;
    if (gap >= SL_LISTEN_DAYS) memset(e.secs, 0, sizeof(e.secs));
    else
        for (uint16_t k = 1; k <= gap; k++) e.secs[(e.day + k) % SL_LISTEN_DAYS] = 0;
    e.day = today;
}

uint32_t StationLogo::_sum(const Listen& e, uint16_t today) {
    if (!e.day) return e.secs[0];
    uint32_t s = 0;
    for (int d = 0; d < SL_LISTEN_DAYS; d++) {
        const int day = (int)e.day - d;
        if (day <= 0) break;
        if (today && (int)today - day >= SL_LISTEN_DAYS) continue; // older than 30 days
        s += e.secs[day % SL_LISTEN_DAYS];
    }
    return s;
}

void StationLogo::_loadListen() {
    SlLock l(_mtx);
    if (!_listen) _listen = (Listen*)ps_calloc(SL_MAX_LISTEN, sizeof(Listen));
    _listenCount = 0;
    if (!_listen) return;
    File f = LittleFS.open(SL_LISTEN_PATH, "r");
    if (!f) return;
    uint32_t hdr[2] = {0, 0};
    if (f.read((uint8_t*)hdr, sizeof(hdr)) == sizeof(hdr)) {
        const uint32_t n = hdr[1] > SL_MAX_LISTEN ? SL_MAX_LISTEN : hdr[1];
        if (hdr[0] == SL_LISTEN_MAGIC) {
            _listenCount = f.read((uint8_t*)_listen, n * sizeof(Listen)) / sizeof(Listen);
        } else if (hdr[0] == SL_LISTEN_MAGIC1) { // old format (one number with decay): seconds counted to the save day
            struct {
                uint32_t key, secs;
                uint16_t day, pad;
            } o;
            for (uint32_t i = 0; i < n && f.read((uint8_t*)&o, sizeof(o)) == sizeof(o); i++) {
                Listen& e = _listen[_listenCount++];
                memset(&e, 0, sizeof(e));
                e.key = o.key;
                e.day = o.day;
                e.secs[o.day % SL_LISTEN_DAYS] = o.secs;
            }
            _listenDirty = true;
        }
    }
    f.close();
}

void StationLogo::_saveListen() {
    SlLock l(_mtx);
    _listenDirty = false;
    _listenUrgent = false;
    _listenSavedAt = millis();
    const uint32_t t0 = millis();
    if (!_listen) return;
    const uint16_t today = slToday();
    uint16_t       n = 0; // on flash only stations listened to in the last 30 days
    for (uint16_t i = 0; i < _listenCount; i++)
        if (_sum(_listen[i], today)) _listen[n++] = _listen[i];
    _listenCount = n;
    File f = LittleFS.open(SL_LISTEN_TMP, "w");
    if (!f) return;
    uint32_t hdr[2] = {SL_LISTEN_MAGIC, _listenCount};
    f.write((const uint8_t*)hdr, sizeof(hdr));
    if (_listenCount) f.write((const uint8_t*)_listen, _listenCount * sizeof(Listen));
    f.close();
    LittleFS.remove(SL_LISTEN_PATH);
    LittleFS.rename(SL_LISTEN_TMP, SL_LISTEN_PATH);
    slFwStat(t0);
    slRtcClear(); // everything is already on flash
}

void StationLogo::_addListen(uint32_t key, uint32_t secs, bool rtc) {
    SlLock l(_mtx);
    if (!_listen || !key) return;
    Listen* e = nullptr;
    for (uint16_t i = 0; i < _listenCount; i++)
        if (_listen[i].key == key) e = &_listen[i];
    const uint16_t today = slToday();
    if (!e) {
        if (_listenCount >= SL_MAX_LISTEN) { // full: replace the least listened station
            uint16_t mi = 0;
            for (uint16_t i = 1; i < _listenCount; i++)
                if (_sum(_listen[i], today) < _sum(_listen[mi], today)) mi = i;
            e = &_listen[mi];
        } else {
            e = &_listen[_listenCount++];
        }
        memset(e, 0, sizeof(Listen));
        e->key = key;
        e->day = today;
    }
    _roll(*e, today);
    e->secs[e->day % SL_LISTEN_DAYS] += secs;
    _listenDirty = true;
    if (rtc && !slRtcAdd(key, secs)) _listenUrgent = true; // RTC memory full: write to flash at the next chance
}

uint32_t StationLogo::_listenSecs(uint32_t key) {
    SlLock l(_mtx);
    const uint16_t today = slToday();
    for (uint16_t i = 0; i < _listenCount; i++)
        if (_listen[i].key == key) return _sum(_listen[i], today);
    return 0;
}

// Most listened stations from the current playlist (a station not on the playlist takes no place).
int StationLogo::_topKeys(uint32_t* out, int maxN) {
    SlLock   l(_mtx);
    uint32_t sc[SL_KEEP_N];
    int      n = 0;
    if (maxN > SL_KEEP_N) maxN = SL_KEEP_N;
    if (!_listenCount || !_plEnsure()) return 0;
    for (uint16_t i = 0; i < _plCount; i++) {
        const uint32_t k = keyFor(_plData + _plIdx[i]);
        const uint32_t v = _listenSecs(k);
        if (!v) continue;
        bool dup = false;
        for (int j = 0; j < n; j++)
            if (out[j] == k) dup = true;
        if (dup) continue;
        int pos = n;
        while (pos > 0 && sc[pos - 1] < v) pos--;
        if (pos >= maxN) continue;
        if (n < maxN) n++;
        for (int j = n - 1; j > pos; j--) {
            out[j] = out[j - 1];
            sc[j] = sc[j - 1];
        }
        out[pos] = k;
        sc[pos] = v;
    }
    return n;
}

// (MB) Most listened stations from the listening time alone (also stations that are not on the playlist now,
// e.g. after loading another playlist for a while). For the cleanup only.
int StationLogo::_topListenKeys(uint32_t* out, int maxN) {
    SlLock   l(_mtx);
    uint32_t sc[SL_KEEP_N];
    int      n = 0;
    if (maxN > SL_KEEP_N) maxN = SL_KEEP_N;
    const uint16_t today = slToday();
    for (uint16_t i = 0; i < _listenCount; i++) {
        const uint32_t v = _sum(_listen[i], today);
        if (!v) continue;
        int pos = n;
        while (pos > 0 && sc[pos - 1] < v) pos--;
        if (pos >= maxN) continue;
        if (n < maxN) n++;
        for (int j = n - 1; j > pos; j--) {
            out[j] = out[j - 1];
            sc[j] = sc[j - 1];
        }
        out[pos] = _listen[i].key;
        sc[pos] = v;
    }
    return n;
}

bool StationLogo::_isTop(uint32_t key) {
    uint32_t t[SL_TOP_N];
    int      n = _topKeys(t, SL_TOP_N);
    for (int i = 0; i < n; i++)
        if (t[i] == key) return true;
    return false;
}

/* ------------------------------------------------------------------ logo w PSRAM */

bool StationLogo::_cacheGet(uint32_t key, uint16_t* buf) {
    SlLock l(_mtx);
    if (!_cache) return false;
    for (int i = 0; i < SL_CACHE_N; i++)
        if (_cache[i].key == key && _cache[i].px) {
            memcpy(buf, _cache[i].px, SLOGO_BYTES);
            _cache[i].used = millis();
            return true;
        }
    return false;
}

bool StationLogo::_cacheHas(uint32_t key) {
    SlLock l(_mtx);
    if (!_cache) return false;
    for (int i = 0; i < SL_CACHE_N; i++)
        if (_cache[i].key == key && _cache[i].px) return true;
    return false;
}

void StationLogo::_cachePut(uint32_t key, const uint16_t* img, bool pin) {
    SlLock l(_mtx);
    if (!_cache) _cache = (Cache*)ps_calloc(SL_CACHE_N, sizeof(Cache));
    if (!_cache) return;
    Cache* c = nullptr;
    for (int i = 0; i < SL_CACHE_N && !c; i++)
        if (_cache[i].key == key) c = &_cache[i];
    for (int i = 0; i < SL_CACHE_N && !c; i++)
        if (_cache[i].key == 0) c = &_cache[i];
    if (!c) { // full: drop the least recently used (but not manual ones waiting to be written)
        for (int i = 0; i < SL_CACHE_N; i++)
            if (!_cache[i].pin && (!c || millis() - _cache[i].used > millis() - c->used)) c = &_cache[i];
        if (!c) return;
    }
    if (!c->px) c->px = (uint16_t*)ps_malloc(SLOGO_BYTES);
    if (!c->px) {
        c->key = 0;
        return;
    }
    memcpy(c->px, img, SLOGO_BYTES);
    c->key = key;
    c->used = millis();
    c->pin = pin;
}

void StationLogo::_cacheDrop(uint32_t key) {
    SlLock l(_mtx);
    if (!_cache) return;
    for (int i = 0; i < SL_CACHE_N; i++)
        if (_cache[i].key == key) {
            _cache[i].key = 0;
            _cache[i].pin = false;
        }
}

/* ------------------------------------------------------------------ HTTP */

// PSRAM buffer that HTTPClient::writeToStream writes the response to (also handles "chunked").
class SlBufStream : public Stream {
  public:
    explicit SlBufStream(size_t maxLen) : _limit(maxLen) {}
    ~SlBufStream() {
        if (_buf) free(_buf);
    }
    size_t write(uint8_t c) override { return write(&c, 1); }
    size_t write(const uint8_t* d, size_t n) override {
        if (slHeld()) { // upload in progress: stop downloading right away (the upload needs RAM and Wi-Fi)
            _aborted = true;
            return 0;
        }
        if (_len + n + 1 > _limit) {
            _overflow = true;
            return 0;
        }
        if (_len + n + 1 > _cap) {
            size_t nc = _cap ? _cap : 16384;
            while (nc < _len + n + 1) nc *= 2;
            if (nc > _limit) nc = _limit;
            uint8_t* nb = (uint8_t*)ps_realloc(_buf, nc);
            if (!nb) {
                _overflow = true;
                return 0;
            }
            _buf = nb;
            _cap = nc;
        }
        memcpy(_buf + _len, d, n);
        _len += n;
        _buf[_len] = 0;
        return n;
    }
    int      available() override { return 0; }
    int      read() override { return -1; }
    int      peek() override { return -1; }
    void     flush() override {}
    uint8_t* data() { return _buf; }
    size_t   length() const { return _len; }
    bool     overflow() const { return _overflow; }
    bool     aborted() const { return _aborted; }

  private:
    uint8_t* _buf = nullptr;
    size_t   _len = 0, _cap = 0, _limit;
    bool     _overflow = false;
    bool     _aborted = false;
};

static String slResolve(const String& base, const String& loc) {
    if (loc.startsWith("http://") || loc.startsWith("https://")) return loc;
    int    se = base.indexOf("://");
    String scheme = se > 0 ? base.substring(0, se) : String("http");
    if (loc.startsWith("//")) return scheme + ":" + loc;
    int    hs = se > 0 ? se + 3 : 0;
    int    pe = base.indexOf('/', hs);
    String root = pe > 0 ? base.substring(0, pe) : base;
    if (loc.startsWith("/")) return root + loc;
    int ls = base.lastIndexOf('/');
    return (ls >= hs ? base.substring(0, ls + 1) : root + "/") + loc;
}

// Result: HTTP code 200 or a negative error. -1000 = too large, -1001 = other content type (stream, page instead of an image),
// SL_ERR_HELD = interrupted by an upload. html: the beginning of the response is enough (home page), finalUrl: URL after redirects.
#    define SL_ERR_HELD -6
// (MB) Response body with time limits. HTTPClient::writeToStream waits forever when the server keeps the connection
// open and sends nothing (seen 2026-12-08: a shoutcast FLAC server stopped the logo task for good).
// The request goes as HTTP/1.0 (useHTTP10), so the body is never chunked: plain bytes until the length or the end.
#    define SL_READ_IDLE_MS  8000  // no data for this long: give up
#    define SL_READ_TOTAL_MS 30000 // whole body at most this long
static int slReadBody(HTTPClient& http, SlBufStream& out) {
    NetworkClient* s = http.getStreamPtr();
    if (!s) return -3;
    int            left = http.getSize(); // -1 = unknown: until the server closes the connection
    uint8_t        buf[1024];
    const uint32_t t0 = millis();
    uint32_t       last = t0;
    int            total = 0;
    while (left != 0) {
        const int av = s->available();
        if (av > 0) {
            int n = av < (int)sizeof(buf) ? av : (int)sizeof(buf);
            if (left > 0 && n > left) n = left;
            n = s->read(buf, n);
            if (n > 0) {
                if (out.write(buf, n) != (size_t)n) return total; // limit (overflow) or upload (aborted): caller checks
                total += n;
                if (left > 0) left -= n;
                last = millis();
                continue;
            }
        } else if (!s->connected()) {
            break;
        }
        const uint32_t now = millis();
        if (now - last > SL_READ_IDLE_MS || now - t0 > SL_READ_TOTAL_MS) {
            Serial.printf("[LOGO]   przerwane: %s (%d B)\n", now - last > SL_READ_IDLE_MS ? "brak danych 8 s" : "ponad 30 s", total);
            return HTTPC_ERROR_READ_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return total;
}

static int slHttpGet(const String& url0, SlBufStream& out, bool html = false, String* finalUrl = nullptr) {
    String url = url0;
    for (int hop = 0; hop < 5; hop++) {
        const bool https = url.startsWith("https://");
        if (slHeld()) return SL_ERR_HELD;
        NetworkClient       plain;
        NetworkClientSecure sec;
        if (https) {
            sec.setInsecure();
            sec.setHandshakeTimeout(10);
        }
        HTTPClient http;
        http.setReuse(false);
        http.setTimeout(8000);
        http.setConnectTimeout(6000);
        http.setUserAgent(SL_UA);
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        http.useHTTP10(true); // (MB) no chunked body: slReadBody reads plain bytes
        const char* hk[] = {"Location", "Content-Type"};
        http.collectHeaders(hk, 2);
        bool began = https ? http.begin(sec, url) : http.begin(plain, url);
        if (!began) return -1;
        int code = http.GET();
        if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
            String loc = http.header("Location");
            http.end();
            if (!loc.length()) return -2;
            url = slResolve(url, loc);
            continue;
        }
        if (code != 200) {
            http.end();
            return code < 0 ? code : -code;
        }
        if (finalUrl) *finalUrl = url;
        if (html) {
            String ct = http.header("Content-Type");
            ct.toLowerCase();
            if (ct.indexOf("html") < 0) { // e.g. a stream URL given as the home page
                http.end();
                return -1001;
            }
            int w = slReadBody(http, out); // stops after SL_HTML_MAX, the beginning of the page is enough
            http.end();
            if (out.aborted()) return SL_ERR_HELD;
            if (out.length() == 0) return w < 0 ? w : -3;
            return 200;
        }
        {   // radio stream or a page instead of an image: do not download (a stream would run up to the 1 MB limit)
            String ct = http.header("Content-Type");
            ct.toLowerCase();
            if (ct.startsWith("audio/") || ct.startsWith("video/") || ct.indexOf("ogg") >= 0 || ct.indexOf("html") >= 0 || ct.indexOf("mpegurl") >= 0) {
                http.end();
                return -1001;
            }
        }
        int size = http.getSize();
        if (size > SL_MAX_FILE) {
            http.end();
            return -1000;
        }
        int w = slReadBody(http, out);
        http.end();
        if (out.aborted()) return SL_ERR_HELD;
        if (out.overflow()) return -1000;
        if (w < 0 || out.length() == 0) return -3;
        return 200;
    }
    return -4; // too many redirects
}

static String slUrlEncode(const char* s) {
    static const char* hex = "0123456789ABCDEF";
    String             o;
    o.reserve(strlen(s) * 3);
    for (const uint8_t* p = (const uint8_t*)s; *p; p++) {
        uint8_t c = *p;
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            o += (char)c;
        } else {
            o += '%';
            o += hex[c >> 4];
            o += hex[c & 15];
        }
    }
    return o;
}

// Image URL through wsrv.nl (free image resizing service), over plain http.
// fit=outside: aspect ratio kept, shorter side 256 px (the radio cuts a square from it); we: no enlarging (a small icon stays small and the 48 px rule works as before)
// SVG has no pixel size of its own, so no "we".
static bool slEndsWithExt(const char* url, const char* ext);
static String slWsrvUrl(const char* src) {
    String u = String("http://wsrv.nl/?url=") + slUrlEncode(src) + "&w=256&h=256&fit=outside&output=png";
    if (!slEndsWithExt(src, ".svg")) u += "&we";
    return u;
}

// Returns successive values of field `field` (http/https URLs) from a JSON response, e.g. "favicon".
static int slParseJsonUrls(const char* json, const char* field, char (*out)[SL_URL_LEN], int maxOut) {
    int         n = 0;
    const char* p = json;
    char        tag[40];
    snprintf(tag, sizeof(tag), "\"%s\":\"", field);
    while (n < maxOut && (p = strstr(p, tag)) != nullptr) {
        p += strlen(tag);
        char*  o = out[n];
        size_t ol = 0;
        while (*p && *p != '"' && ol < SL_URL_LEN - 1) {
            if (*p == '\\' && p[1]) {
                p++;
                if (*p == 'u' && isxdigit((uint8_t)p[1]) && isxdigit((uint8_t)p[2]) && isxdigit((uint8_t)p[3]) && isxdigit((uint8_t)p[4])) {
                    char hx[5] = {p[1], p[2], p[3], p[4], 0};
                    long v = strtol(hx, nullptr, 16);
                    if (v > 0 && v < 0x80) o[ol++] = (char)v;
                    p += 5;
                    continue;
                }
                o[ol++] = *p++; // \/ \\ \"
                continue;
            }
            o[ol++] = *p++;
        }
        o[ol] = 0;
        const bool cut = *p && *p != '"'; // za długi adres: nie używamy uciętego
        while (*p && *p != '"') p++;
        if (!cut && ol && (strncmp(o, "http://", 7) == 0 || strncmp(o, "https://", 8) == 0)) n++;
    }
    return n;
}

// Adds the URL to the list if it is not there yet and there is room.
static void slAddUrl(char (*list)[SL_URL_LEN], uint8_t* srcs, int& n, int maxN, const char* url, uint8_t src) {
    if (!url || !url[0] || n >= maxN) return;
    for (int j = 0; j < n; j++)
        if (strcmp(list[j], url) == 0) return;
    strlcpy(list[n], url, SL_URL_LEN);
    if (srcs) srcs[n] = src;
    n++;
}

// Server name from the URL (without "www."), lower case.
static void slHostOf(const char* url, char* out, size_t len) {
    out[0] = 0;
    const char* p = strstr(url, "://");
    p = p ? p + 3 : url;
    if (strncasecmp(p, "www.", 4) == 0) p += 4;
    size_t i = 0;
    while (*p && *p != '/' && *p != ':' && *p != '?' && *p != '#' && i < len - 1) out[i++] = tolower((uint8_t)*p++);
    out[i] = 0;
}

static bool slHostIs(const char* host, const char* domain) { // host == domain or its subdomain
    size_t hl = strlen(host), dl = strlen(domain);
    if (hl < dl || strcmp(host + hl - dl, domain) != 0) return false;
    return hl == dl || host[hl - dl - 1] == '.';
}

// Sites whose icon is NOT the station logo (portals, social networks, radio directories).
static bool slForeignHome(const char* url) {
    static const char* const bad[] = {"laut.fm",     "facebook.com",     "fb.com",   "instagram.com",     "twitter.com", "x.com",
                                      "youtube.com", "tunein.com",       "radio.de", "radio.net",         "radio.pl",    "onlineradiobox.com",
                                      "streema.com", "mytuner-radio.com", "google.com", "radio-browser.info", "linktr.ee",  "shoutcast.com"};
    char host[96];
    slHostOf(url, host, sizeof(host));
    if (!host[0]) return true;
    for (const char* d : bad)
        if (slHostIs(host, d)) return true;
    return false;
}

// Query to radio-browser; adds logo URLs to the candidate list and home pages to homes.
// false = no database server answered (then "no logo" would be untrue).
static bool slRadioBrowser(const String& path, char (*cands)[SL_URL_LEN], uint8_t* srcs, int& nc, uint8_t src, char (*homes)[SL_URL_LEN], int& nh) {
    for (const char* host : RB_HOSTS) {
        SlBufStream out(64 * 1024);
        int         code = slHttpGet(String("http://") + host + path, out);
        if (code != 200 || !out.data()) continue;
        char(*found)[SL_URL_LEN] = (char(*)[SL_URL_LEN])ps_malloc(SL_MAX_CANDS * SL_URL_LEN);
        if (!found) return true;
        int nf = slParseJsonUrls((const char*)out.data(), "favicon", found, SL_MAX_CANDS);
        for (int i = 0; i < nf; i++) slAddUrl(cands, srcs, nc, SL_MAX_CANDS, found[i], src);
        nf = slParseJsonUrls((const char*)out.data(), "homepage", found, SL_MAX_CANDS);
        for (int i = 0; i < nf; i++)
            if (!slForeignHome(found[i])) slAddUrl(homes, nullptr, nh, SL_MAX_HOMES, found[i], 0);
        free(found);
        return true; // the server answered: do not ask the next one
    }
    return false;
}

// radio-browser: stations whose name CONTAINS our name, but only those streaming from the same server
// (e.g. "EMAUS" -> "Radio Emaus" with another stream on stream.radioemaus.pl). The name alone is not enough.
static void slRadioBrowserSameHost(const char* name, const char* streamUrl, char (*cands)[SL_URL_LEN], uint8_t* srcs, int& nc, char (*homes)[SL_URL_LEN], int& nh) {
    char host[96];
    slHostOf(streamUrl, host, sizeof(host));
    if (!host[0]) return;
    const String path = String("/json/stations/search?limit=30&hidebroken=false&name=") + slUrlEncode(name);
    for (const char* rb : RB_HOSTS) {
        SlBufStream out(160 * 1024);
        if (slHttpGet(String("http://") + rb + path, out) != 200 || !out.data()) continue;
        char(*f)[SL_URL_LEN] = (char(*)[SL_URL_LEN])ps_malloc(2 * SL_URL_LEN);
        if (!f) return;
        char* p = (char*)out.data();
        char  h2[96];
        while ((p = strchr(p, '{')) != nullptr) { // one object = one station (no nesting)
            char* e = strchr(p, '}');
            if (!e) break;
            *e = 0;
            bool same = false;
            if (slParseJsonUrls(p, "url", f, 1) == 1) {
                slHostOf(f[0], h2, sizeof(h2));
                same = strcmp(h2, host) == 0;
            }
            if (!same && slParseJsonUrls(p, "url_resolved", f, 1) == 1) {
                slHostOf(f[0], h2, sizeof(h2));
                same = strcmp(h2, host) == 0;
            }
            if (same) {
                if (slParseJsonUrls(p, "favicon", f, 1) == 1) slAddUrl(cands, srcs, nc, SL_MAX_CANDS, f[0], SLS_RB_NAME);
                if (slParseJsonUrls(p, "homepage", f, 1) == 1 && !slForeignHome(f[0])) slAddUrl(homes, nullptr, nh, SL_MAX_HOMES, f[0], 0);
            }
            *e = '}';
            p = e + 1;
        }
        free(f);
        return;
    }
}

// Home page guessed from the stream URL: the server domain (e.g. streams.radiobob.de -> radiobob.de),
// but ONLY when its name appears in the station name ("RADIO BOB! ..." contains "radiobob").
// This way a hosting company domain (e.g. stream24.net, unitedradio.it) does not give someone else's logo.
static void slNormName(const char* in, char* out, size_t len) { // lower-case letters and digits, nothing else
    size_t o = 0;
    for (const uint8_t* p = (const uint8_t*)in; *p && o < len - 1; p++)
        if (isalnum(*p)) out[o++] = tolower(*p);
    out[o] = 0;
}
static void slAddGuessedHome(const char* name, const char* streamUrl, char (*homes)[SL_URL_LEN], int& nh) {
    char host[96];
    slHostOf(streamUrl, host, sizeof(host));
    if (!host[0] || isdigit((uint8_t)host[strlen(host) - 1])) return; // IP address
    const char* lab[12];
    int         nl = 0;
    lab[nl++] = host;
    for (char* c = host; *c && nl < 12; c++)
        if (*c == '.') lab[nl++] = c + 1;
    if (nl < 2) return;
    // domain: last two parts, three for e.g. .co.uk / .com.pl
    int b = nl - 2;
    if (nl >= 3 && strlen(lab[nl - 1]) == 2 && (strncmp(lab[nl - 2], "co.", 3) == 0 || strncmp(lab[nl - 2], "com.", 4) == 0 ||
                                                strncmp(lab[nl - 2], "org.", 4) == 0 || strncmp(lab[nl - 2], "net.", 4) == 0))
        b = nl - 3;
    char brand[64], nm[BUFLEN];
    size_t bl = strcspn(lab[b], ".");
    if (bl < 4 || bl >= sizeof(brand)) return;
    memcpy(brand, lab[b], bl);
    brand[bl] = 0;
    char bn[64];
    slNormName(brand, bn, sizeof(bn));
    slNormName(name, nm, sizeof(nm));
    if (strlen(bn) < 4 || !strstr(nm, bn)) return;
    char url[128];
    snprintf(url, sizeof(url), "https://%s/", lab[b]);
    if (slForeignHome(url)) return;
    for (int j = 0; j < nh; j++) { // the same page is already there (e.g. from radio-browser)
        char h2[96];
        slHostOf(homes[j], h2, sizeof(h2));
        if (strcmp(h2, lab[b]) == 0) return;
    }
    slAddUrl(homes, nullptr, nh, SL_MAX_HOMES, url, 0);
}

// laut.fm stations: the station picture from the laut.fm API (the laut.fm page has the service icon, not the station's).
static void slLautFm(const char* streamUrl, char (*cands)[SL_URL_LEN], uint8_t* srcs, int& nc) {
    char host[96];
    slHostOf(streamUrl, host, sizeof(host));
    if (!slHostIs(host, "laut.fm")) return;
    // station name = last path part: stream.laut.fm/<name> or <name>.stream.laut.fm/<name>
    const char* p = strstr(streamUrl, "://");
    p = p ? strchr(p + 3, '/') : nullptr;
    if (!p) return;
    const char* last = p + 1;
    for (const char* q = p; *q && *q != '?' && *q != '#'; q++)
        if (*q == '/' && q[1] && q[1] != '?') last = q + 1;
    char st[64];
    size_t i = 0;
    while (last[i] && last[i] != '/' && last[i] != '?' && last[i] != '#' && last[i] != ';' && i < sizeof(st) - 1) {
        st[i] = last[i];
        i++;
    }
    st[i] = 0;
    if (!st[0]) return;
    SlBufStream out(32 * 1024);
    if (slHttpGet(String("https://api.laut.fm/station/") + slUrlEncode(st), out) != 200 || !out.data()) return;
    char(*found)[SL_URL_LEN] = (char(*)[SL_URL_LEN])ps_malloc(SL_URL_LEN);
    if (!found) return;
    if (slParseJsonUrls((const char*)out.data(), "station_120x120", found, 1) == 1) slAddUrl(cands, srcs, nc, SL_MAX_CANDS, found[0], SLS_LAUTFM);
    free(found);
}

// Value of attribute `name` in an HTML tag [t, e). false = none.
static bool slAttr(const char* t, const char* e, const char* name, char* out, size_t len) {
    const size_t nl = strlen(name);
    for (const char* p = t; p + nl < e; p++) {
        if (strncasecmp(p, name, nl) != 0) continue;
        if (p > t && !isspace((uint8_t)p[-1])) continue; // e.g. "data-href" is not "href"
        const char* q = p + nl;
        while (q < e && isspace((uint8_t)*q)) q++;
        if (q >= e || *q != '=') continue;
        q++;
        while (q < e && isspace((uint8_t)*q)) q++;
        char quote = (q < e && (*q == '"' || *q == '\'')) ? *q++ : 0;
        size_t i = 0;
        while (q < e && (quote ? *q != quote : (!isspace((uint8_t)*q) && *q != '>')) && i < len - 1) out[i++] = *q++;
        out[i] = 0;
        // encje w adresach (np. &amp;)
        for (char* a = strstr(out, "&amp;"); a; a = strstr(a + 1, "&amp;")) memmove(a + 1, a + 5, strlen(a + 5) + 1);
        return true;
    }
    return false;
}

static bool slEndsWithExt(const char* url, const char* ext) { // extension before ?/#, case-insensitive
    size_t n = strcspn(url, "?#"), el = strlen(ext);
    return n >= el && strncasecmp(url + n - el, ext, el) == 0;
}

struct SlFound {
    int  score;
    char url[SL_URL_LEN];
};

// Puts the URL in place of the weakest of n results (if better).
static void slKeepBest(SlFound* f, int n, int score, const char* url) {
    int worst = 0;
    for (int i = 1; i < n; i++)
        if (f[i].score < f[worst].score) worst = i;
    if (score > f[worst].score) {
        f[worst].score = score;
        strlcpy(f[worst].url, url, SL_URL_LEN);
    }
}

// Text value of field "field" in JSON within [p, e): no escapes except \/.
static bool slJsonField(const char* p, const char* e, const char* field, char* out, size_t len) {
    char tag[24];
    snprintf(tag, sizeof(tag), "\"%s\"", field);
    const size_t tl = strlen(tag);
    for (; p + tl < e; p++) {
        if (memcmp(p, tag, tl) != 0) continue;
        const char* q = p + tl;
        while (q < e && (isspace((uint8_t)*q) || *q == ':')) q++;
        if (q >= e || *q != '"') return false;
        q++;
        size_t o = 0;
        while (q < e && *q != '"' && o < len - 1) {
            if (*q == '\\' && q + 1 < e) q++;
            out[o++] = *q++;
        }
        out[o] = 0;
        return true;
    }
    return false;
}

// The site's manifest.json (phone app icons, usually PNG 192/512 px): adds the best ones to f.
static void slManifestIcons(const String& murl, SlFound* f, int n) {
    SlBufStream m(48 * 1024);
    String      base;
    int         code = slHttpGet(murl, m, false, &base);
    Serial.printf("[LOGO]   manifest %s -> %d\n", murl.c_str(), code);
    if (code != 200 || !m.data()) return;
    const char* j = (const char*)m.data();
    const char* icons = strstr(j, "\"icons\"");
    if (!icons) return;
    const char* end = strchr(icons, ']');
    if (!end) end = j + m.length();
    char* src = (char*)ps_malloc(SL_URL_LEN);
    if (!src) return;
    char sz[32], pu[32];
    for (const char* p = strchr(icons, '{'); p && p < end; p = strchr(p + 1, '{')) {
        const char* e = strchr(p, '}');
        if (!e || e > end) break;
        if (!slJsonField(p, e, "src", src, SL_URL_LEN)) continue;
        int size = slJsonField(p, e, "sizes", sz, sizeof(sz)) ? atoi(sz) : 0;
        if (slJsonField(p, e, "purpose", pu, sizeof(pu)) && strstr(pu, "monochrome")) continue;
        if (strncmp(src, "data:", 5) == 0) continue;
        if (!size && slEndsWithExt(src, ".svg")) size = 256; // SVG ("sizes":"any") can be enlarged
        if (size < 96) continue;
        slKeepBest(f, n, 900 + (size > 512 ? 512 : size), slResolve(base, String(src)).c_str()); // after apple-touch-icon
    }
    free(src);
}

// Station home page: looks for icons (apple-touch-icon, large icons, manifest.json) and og:image, adds the best to the candidates.
static void slHomeIcons(const char* home, char (*cands)[SL_URL_LEN], uint8_t* srcs, int& nc) {
    SlBufStream page(SL_HTML_MAX);
    String      base;
    int         code = slHttpGet(String(home), page, true, &base);
    Serial.printf("[LOGO]   strona %s -> %d (%u B)\n", home, code, (unsigned)page.length());
    if (code != 200 || !page.data()) return;
    const char* h = (const char*)page.data();
    const char* end = h + page.length();
    const char* headEnd = strcasestr(h, "</head>"); // icons are in the page header
    if (headEnd) end = headEnd;

    SlFound* f = (SlFound*)ps_calloc(4, sizeof(SlFound)); // 4 najlepsze
    char*  v = (char*)ps_malloc(SL_URL_LEN);
    char   rel[64], sz[24], prop[24];
    if (!f || !v) {
        free(f);
        free(v);
        return;
    }
    bool hasApple = false;
    char manifest[SL_URL_LEN] = {0};
    for (const char* p = h; p < end; p++) {
        if (*p != '<') continue;
        const bool isLink = strncasecmp(p, "<link", 5) == 0, isMeta = strncasecmp(p, "<meta", 5) == 0;
        if (!isLink && !isMeta) continue;
        const char* e = (const char*)memchr(p, '>', end - p);
        if (!e) break;
        int score = 0;
        if (isLink && slAttr(p, e, "rel", rel, sizeof(rel)) && slAttr(p, e, "href", v, SL_URL_LEN)) {
            for (char* c = rel; *c; c++) *c = tolower((uint8_t)*c);
            int size = 0;
            if (slAttr(p, e, "sizes", sz, sizeof(sz))) size = atoi(sz);
            if (strstr(rel, "manifest")) {
                if (!manifest[0]) strlcpy(manifest, v, sizeof(manifest)); // app icons (PWA), checked below
            } else if (strstr(rel, "apple-touch-icon")) {
                score = 1000 + (size ? size : 180);
                hasApple = true;
            } else if (strstr(rel, "icon") && !strstr(rel, "mask")) {
                if (!size && slEndsWithExt(v, ".svg")) size = 256; // SVG icon: wsrv.nl makes any size from it
                score = size >= 64 ? size : 0; // small browser tab icons (16/32 px) are too small
            }
        } else if (isMeta && (slAttr(p, e, "property", prop, sizeof(prop)) || slAttr(p, e, "name", prop, sizeof(prop))) &&
                   strcasecmp(prop, "og:image") == 0 && slAttr(p, e, "content", v, SL_URL_LEN)) {
            score = 50; // sharing image: often the logo, sometimes a banner (the aspect check rejects it)
        }
        p = e;
        if (score <= 0 || strncmp(v, "data:", 5) == 0) continue;
        slKeepBest(f, 4, score, slResolve(base, String(v)).c_str());
    }
    free(v);
    if (manifest[0] && strncmp(manifest, "data:", 5) != 0) slManifestIcons(slResolve(base, String(manifest)), f, 4);
    for (;;) { // best first
        int best = -1;
        for (int i = 0; i < 4; i++)
            if (f[i].score > 0 && (best < 0 || f[i].score > f[best].score)) best = i;
        if (best < 0) break;
        slAddUrl(cands, srcs, nc, SL_MAX_CANDS, f[best].url, SLS_HOME);
        f[best].score = 0;
    }
    free(f);
    if (!hasApple) slAddUrl(cands, srcs, nc, SL_MAX_CANDS, slResolve(base, "/apple-touch-icon.png").c_str(), SLS_HOME | SLS_GUESS); // the usual place
}

/* ------------------------------------------------------------------ obraz */

static uint16_t be16(const uint8_t* p) { return (p[0] << 8) | p[1]; }
static uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint32_t le32(const uint8_t* p) { return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0]; }

// ICO file (site icon) with PNG images inside: points to the largest PNG. false = not an ICO with PNG.
// Only reads the header in the file, no decoding: costs practically nothing.
static bool slIcoPng(const uint8_t*& d, size_t& len) {
    static const uint8_t pngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (len < 22 || d[0] != 0 || d[1] != 0 || d[2] != 1 || d[3] != 0) return false;
    const uint16_t cnt = d[4] | (d[5] << 8);
    const uint8_t* best = nullptr;
    size_t         bestLen = 0;
    uint32_t       bestW = 0;
    for (uint16_t i = 0; i < cnt && 6 + 16 * (size_t)(i + 1) <= len; i++) {
        const uint8_t* e = d + 6 + 16 * i;
        const uint32_t sz = le32(e + 8), off = le32(e + 12);
        if (off >= len || sz > len - off || sz < 24 || memcmp(d + off, pngSig, 8) != 0) continue; // BMP images are skipped
        const uint32_t w = be32(d + off + 16);
        if (w > bestW) {
            bestW = w;
            best = d + off;
            bestLen = sz;
        }
    }
    if (!best) return false;
    d = best;
    len = bestLen;
    return true;
}

// Detects the format and size. Returns SLR_NONE or the rejection reason.
static uint8_t slProbe(const uint8_t* d, size_t len, bool& isPng, uint32_t& w, uint32_t& h) {
    static const uint8_t pngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    w = h = 0;
    if (len >= 24 && memcmp(d, pngSig, 8) == 0 && memcmp(d + 12, "IHDR", 4) == 0) {
        isPng = true;
        w = be32(d + 16);
        h = be32(d + 20);
        return SLR_NONE;
    }
    if (len >= 4 && d[0] == 0xFF && d[1] == 0xD8) {
        isPng = false;
        size_t i = 2;
        while (i + 9 < len) {
            if (d[i] != 0xFF) {
                i++;
                continue;
            }
            uint8_t m = d[i + 1];
            if (m == 0xFF) {
                i++;
                continue;
            }
            if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) {
                i += 2;
                continue;
            }
            if (m == 0xC0 || m == 0xC1) {
                h = be16(d + i + 5);
                w = be16(d + i + 7);
                return SLR_NONE;
            }
            if (m == 0xC2 || m == 0xC6 || m == 0xCA || m == 0xCE) return SLR_PROGRESSIVE;
            if ((m >= 0xC3 && m <= 0xCF) && m != 0xC4 && m != 0xC8 && m != 0xCC) return SLR_FORMAT;
            if (m == 0xDA || m == 0xD9) break;
            i += 2 + be16(d + i + 2);
        }
        return SLR_DECODE;
    }
    return SLR_FORMAT; // ICO without PNG inside, GIF, WebP, SVG, HTML...
}

static inline void rgbOf(uint16_t c, int& r, int& g, int& b) {
    r = ((c >> 11) & 0x1F) * 255 / 31;
    g = ((c >> 5) & 0x3F) * 255 / 63;
    b = (c & 0x1F) * 255 / 31;
}

// Decodes, scales to SLOGO_W x SLOGO_H (averaging), checks visibility. out: SLOGO_W*SLOGO_H RGB565.
// (MB) An image smaller than the field (e.g. 64 px for a 128 logo) is enlarged (each source pixel covers several cells).
static uint8_t slConvert(const uint8_t* d, size_t len, uint16_t bg, uint16_t* out) {
    slIcoPng(d, len); // ICO with PNG inside: continue as a normal PNG
    bool     isPng = false;
    uint32_t w, h;
    uint8_t  r = slProbe(d, len, isPng, w, h);
    if (r != SLR_NONE) return r;
    if (!w || !h) return SLR_DECODE;
    if (w > SL_MAX_DIM || h > SL_MAX_DIM) return SLR_HUGE;
    if (isPng && (uint64_t)w * h > SL_MAX_PNG_PIX) return SLR_HUGE; // a PNG is decoded in one go, without pauses
    if (min(w, h) < SL_MIN_SIDE) return SLR_SMALL;
    if ((float)max(w, h) / (float)min(w, h) > SL_MAX_ASPECT) return SLR_ASPECT;

    const float s = min(1.0f, (float)SL_DECODE_MAX / (float)min(w, h)); // (MB) shorter side: the square is cut from it
    const int   dw = max(1, (int)(w * s + 0.5f));
    const int   dh = max(1, (int)(h * s + 0.5f));

    LGFX_Sprite spr;
    spr.setPsram(true);
    spr.setColorDepth(16);
    if (!spr.createSprite(dw, dh)) return SLR_MEMORY;
    spr.fillSprite(bg);
    bool ok = isPng ? spr.drawPng(d, len, 0, 0, dw, dh, 0, 0, s, s) : spr.drawJpg(d, len, 0, 0, dw, dh, 0, 0, s, s);
    if (!ok) {
        spr.deleteSprite();
        return SLR_DECODE;
    }

    // (MB) non-square logo: cut the center square (the excess on the sides or top and bottom is dropped), whole field filled
    const int tw = SLOGO_W, th = SLOGO_H;
    const int cs = min(dw, dh);                         // side of the cut square in the decoded image
    const int cx0 = (dw - cs) / 2, cy0 = (dh - cs) / 2; // its top left corner

    const size_t accN = (size_t)tw * th;
    uint32_t*    acc = (uint32_t*)ps_calloc(accN * 4, sizeof(uint32_t)); // r,g,b,n
    uint16_t*    row = (uint16_t*)ps_malloc(dw * sizeof(uint16_t));
    if (!acc || !row) {
        free(acc);
        free(row);
        spr.deleteSprite();
        return SLR_MEMORY;
    }
    // (MB) each target cell = average of a source rectangle; when enlarging the rectangle is 1 pixel
    for (int sy = 0; sy < cs; sy++) {
        spr.readRect(cx0, cy0 + sy, cs, 1, row); // LovyanGFX oddaje tu bajty zamienione (swap565)
        const int ty0 = sy * th / cs, ty1 = max(ty0 + 1, (sy + 1) * th / cs);
        for (int sx = 0; sx < cs; sx++) {
            const int tx0 = sx * tw / cs, tx1 = max(tx0 + 1, (sx + 1) * tw / cs);
            int       pr, pg, pb;
            rgbOf(__builtin_bswap16(row[sx]), pr, pg, pb);
            for (int ty = ty0; ty < ty1 && ty < th; ty++)
                for (int tx = tx0; tx < tx1 && tx < tw; tx++) {
                    uint32_t* a = &acc[(ty * tw + tx) * 4];
                    a[0] += pr;
                    a[1] += pg;
                    a[2] += pb;
                    a[3]++;
                }
        }
    }
    spr.deleteSprite();
    free(row);

    for (int i = 0; i < SLOGO_W * SLOGO_H; i++) out[i] = bg;
    const int ox = (SLOGO_W - tw) / 2, oy = (SLOGO_H - th) / 2;
    int       br, bgc, bb;
    rgbOf(bg, br, bgc, bb);
    uint32_t visible = 0;
    uint64_t sr = 0, sg = 0, sb = 0;
    for (int ty = 0; ty < th; ty++) {
        for (int tx = 0; tx < tw; tx++) {
            uint32_t* a = &acc[(ty * tw + tx) * 4];
            uint32_t  n = a[3] ? a[3] : 1;
            int       pr = a[0] / n, pg = a[1] / n, pb = a[2] / n;
            a[0] = pr;
            a[1] = pg;
            a[2] = pb;
            sr += pr;
            sg += pg;
            sb += pb;
            if (abs(pr - br) + abs(pg - bgc) + abs(pb - bb) > 60) visible++;
            out[(oy + ty) * SLOGO_W + ox + tx] = (uint16_t)(((pr & 0xF8) << 8) | ((pg & 0xFC) << 3) | (pb >> 3));
        }
    }
    const int mr = sr / accN, mg = sg / accN, mb = sb / accN;
    uint32_t  uniform = 0;
    for (size_t i = 0; i < accN; i++) {
        uint32_t* a = &acc[i * 4];
        if (abs((int)a[0] - mr) + abs((int)a[1] - mg) + abs((int)a[2] - mb) < 30) uniform++;
    }
    free(acc);
    if (visible * 100 < accN * 6) return SLR_INVISIBLE;
    if (uniform * 100 >= accN * 97) return SLR_UNIFORM;
    return SLR_NONE;
}

/* ------------------------------------------------------------------ praca w tle */

// Waits until the audio buffer is full. false = not now (abort).
static bool slAudioCalm(uint32_t maxWaitMs, uint8_t seconds = SL_BUF_SECONDS) {
    const uint32_t t0 = millis();
    for (;;) {
        if (network.status != CONNECTED) return false;
        if (slHeld()) return false;
        const bool ramOk = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) >= SL_MIN_INT_RAM;
        if (!player.isRunning() && ramOk) return true;
        if (ramOk && player.inBufferFilled() >= slBufNeed(seconds)) return true;
        if (millis() - t0 > maxWaitMs) return false;
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

// Storage usage counted once (at start and after cleanup), then only adjusted:
// LittleFS.usedBytes() walks the whole file system and stalls both cores for ~0.7 s (audio!).
static volatile size_t s_fsTotal = 0, s_fsUsed = 0;
static void            slFsMeasure() {
    s_fsTotal = LittleFS.totalBytes();
    s_fsUsed = LittleFS.usedBytes();
}
static void slFsAdd(int delta) {
    if (delta < 0 && (size_t)(-delta) > s_fsUsed) s_fsUsed = 0;
    else s_fsUsed += delta;
}
static bool slFsHasRoom(bool hasFile) {
    if (hasFile) return true;
    return s_fsTotal > s_fsUsed && s_fsTotal - s_fsUsed >= SL_MIN_FREE_FS;
}

bool StationLogo::_process(uint16_t num, bool force, bool errRetry) {
    char name[BUFLEN], url[BUFLEN];
    _res = SLC_LATER; // for the panel: changed below when the search really ran
    if (!stationAt(num, name, sizeof(name), url, sizeof(url))) return false;
    const uint32_t key = keyFor(name);
    char           path[32];
    pathFor(key, path, sizeof(path));
    const uint16_t today = slToday();
    bool           hasFile = false;
    uint8_t        oldSrc = SLS_NONE;
    {
        SlLock l(_mtx);
        Rec*   r = _find(key);
        hasFile = r && (r->flags & SLF_FILE);
        if (r) oldSrc = r->source;
        if (r && r->status == SL_MANUAL && !force) return false; // manual: only on an explicit command
        if (!force && r) {
            if (r->status == SL_OK && (hasFile || _urlFor(key, nullptr, 0))) return false; // there is a file or a URL (_quick downloads the image)
            uint16_t age = (today && r->day && today >= r->day) ? today - r->day : 0xFFFF;
            if ((r->status == SL_NOTFOUND || r->status == SL_REJECTED) && age < SL_RETRY_DAYS) return false;
            if (r->status == SL_ERROR && age < SL_RETRY_ERRDAYS && !errRetry) return false; // errRetry: after SL_ERR_RETRY_MS of listening
        }
        if (!r && LittleFS.exists(path)) { // the file exists but the index entry is missing (e.g. after a file system upload)
            hasFile = true;
            if (!force) {
                _set(key, SL_OK, SLS_NONE, SLR_NONE, 1);
                return false;
            }
        }
    }

    // (MB) "search again" for a station without a logo: first the remembered URL (one download instead of a search;
    // the search may fail when a database does not answer). A station that has a logo: a real new search.
    if ((force || errRetry) && !hasFile && !_cacheHas(key) && _urlFor(key, nullptr, 0)) {
        const int8_t q = _fromUrl(num, name, key, oldSrc);
        if (q == SLQ_OK) {
            _res = SLC_FOUND;
            return true;
        }
        if (q == SLQ_LATER) return true;
    }

    snprintf(_busy, sizeof(_busy), "%u. %s", num, name);
    Serial.printf("[LOGO] #%u '%s': szukam logo\n", num, name);

    // URL list in PSRAM (6 x 512 B does not fit comfortably on the task stack)
    struct PsBuf {
        void* p;
        ~PsBuf() { free(p); }
    } candsMem{ps_malloc((SL_MAX_CANDS + SL_MAX_HOMES) * SL_URL_LEN)};
    if (!candsMem.p) {
        _busy[0] = 0;
        return false;
    }
    char(*cands)[SL_URL_LEN] = (char(*)[SL_URL_LEN])candsMem.p;
    char(*homes)[SL_URL_LEN] = cands + SL_MAX_CANDS; // station home pages
    uint8_t srcs[SL_MAX_CANDS];
    int     nc = 0, nh = 0;
    if (_icyNum == num && _icyUrl[0]) slAddUrl(cands, srcs, nc, SL_MAX_CANDS, _icyUrl, SLS_ICY);
    {   // page once given by the station itself (icy-url, remembered), then the current one
        char hb[sizeof(Home::url)];
        if (_homeFor(key, hb, sizeof(hb))) slAddUrl(homes, nullptr, nh, SL_MAX_HOMES, hb, 0);
    }
    if (_icyHomeNum == num && _icyHome[0] && !slForeignHome(_icyHome)) slAddUrl(homes, nullptr, nh, SL_MAX_HOMES, _icyHome, 0);
    uint8_t phase = 0; // successive sources: 1 radio-browser by name, 2 similar name + same server, 3 laut.fm,
                       // 4.. home pages (the page guessed from the stream URL last)
    uint8_t lastReason = SLR_NONE;
    bool    netError = false;
    int     tried = 0;

    if (!slAudioCalm(60000)) {
        _busy[0] = 0;
        return false;
    }
    const bool rbOk = slRadioBrowser(String("/json/stations/byurl?url=") + slUrlEncode(url), cands, srcs, nc, SLS_RB_URL, homes, nh);

    uint16_t* img = (uint16_t*)ps_malloc(SLOGO_BYTES);
    if (!img) {
        _busy[0] = 0;
        return true;
    }
    for (int i = 0;; i++) {
        // candidates used up: next source (each only when the earlier ones gave nothing)
        while (i >= nc && phase < 3 + SL_MAX_HOMES) {
            phase++;
            if (phase == 4) slAddGuessedHome(name, url, homes, nh);
            if (phase >= 4 && phase - 4 >= nh) continue; // there are not that many home pages
            if (!slAudioCalm(60000)) {
                free(img);
                _busy[0] = 0;
                return true; // will try next time
            }
            if (phase == 1)
                slRadioBrowser(String("/json/stations/bynameexact/") + slUrlEncode(name) + "?hidebroken=true&limit=10", cands, srcs, nc, SLS_RB_NAME, homes, nh);
            else if (phase == 2)
                slRadioBrowserSameHost(name, url, cands, srcs, nc, homes, nh);
            else if (phase == 3)
                slLautFm(url, cands, srcs, nc);
            else
                slHomeIcons(homes[phase - 4], cands, srcs, nc);
        }
        if (i >= nc) break;
        if (!slAudioCalm(60000)) {
            free(img);
            _busy[0] = 0;
            return true; // will try next time
        }
        const bool    guess = srcs[i] & SLS_GUESS;
        const uint8_t src = srcs[i] & ~SLS_GUESS;
        // First through wsrv.nl: plain http (no encryption), image already scaled to 256 px and converted to PNG
        // (also ICO, SVG, WebP, GIF, progressive JPG). When wsrv.nl fails (e.g. the station server blocks it): directly.
        SlBufStream  viaW(256 * 1024), direct(SL_MAX_FILE);
        SlBufStream* data = &viaW;
        int          code = slHttpGet(slWsrvUrl(cands[i]), viaW);
        if (code != 200 && code != SL_ERR_HELD && !guess) {
            data = &direct;
            code = slHttpGet(String(cands[i]), direct);
        }
        if (code == SL_ERR_HELD) break; // upload in progress: stop without changes (below)
        if (guess && code != 200) continue; // the guessed URL does not exist: no harm done
        tried++;
        if (code != 200) {
            lastReason = code == -1000 ? SLR_HUGE : SLR_DOWNLOAD;
            if (code != -1000 && code > -100) netError = true; // connection error (not a 4xx/5xx response)
            Serial.printf("[LOGO]   %s -> błąd pobierania (%d)\n", cands[i], code);
            continue;
        }
        uint8_t reason = slConvert(data->data(), data->length(), config.theme.background, img);
        Serial.printf("[LOGO]   %s -> %u B%s, wynik %u\n", cands[i], (unsigned)data->length(), data == &viaW ? " (wsrv)" : "", reason);
        if (reason != SLR_NONE) {
            lastReason = reason;
            continue;
        }
        if (slHeld()) break; // upload in progress: no flash write now
        _setUrl(key, cands[i]); // URL remembered: next time one download instead of a search
        _cachePut(key, img);
        // file on flash only for the top 20 (others: URL + PSRAM), and only when the radio is not playing;
        // during playback the logo waits in PSRAM, _promoteTop writes it after the radio stops
        const bool wantFile = _isTop(key);
        const bool flashOk = wantFile && slFlashOk();
        const bool saved = flashOk && _saveFile(key, img, hasFile, src, SL_OK);
        if (!saved) {
            // the old file (station outside the top 20) stays until cleanup, when the radio is not playing
            _set(key, SL_OK, src, flashOk ? SLR_NOSPACE : SLR_NONE, (hasFile && LittleFS.exists(path)) ? 1 : 0);
            _lastChangedKey = key;
            _version++;
        }
        Serial.printf("[LOGO] #%u: %s\n", num, saved ? "zapisane na stałe" : "w PSRAM");
        free(img);
        _busy[0] = 0;
        _res = SLC_FOUND;
        return true;
    }
    free(img);
    if (slHeld()) {
        // interrupted by an upload: state unchanged, will try later
    } else if (force && hasFile) {
        // "download again" without a better result: the old logo stays
        _res = SLC_KEPT;
    } else if (tried == 0 && !rbOk) {
        _set(key, SL_ERROR, SLS_NONE, SLR_DOWNLOAD); // the database did not answer: try tomorrow, not in 30 days
    } else if (tried == 0) {
        _set(key, SL_NOTFOUND, SLS_NONE, SLR_NONE);
    } else if (netError && lastReason == SLR_DOWNLOAD) {
        _set(key, SL_ERROR, SLS_NONE, SLR_DOWNLOAD);
    } else {
        _set(key, SL_REJECTED, SLS_NONE, lastReason);
    }
    if (_res == SLC_LATER && !slHeld()) _res = SLC_DONE; // result = the station state (not found / error...)
    _busy[0] = 0;
    return true;
}

// Writes the logo to flash (status, flags, change counter). false = no room or write error (state unchanged).
bool StationLogo::_saveFile(uint32_t key, const uint16_t* img, bool hasFile, uint8_t src, uint8_t status) {
    if (slHeld()) return false;
    if (!slFsHasRoom(hasFile) && !_makeRoom(key)) return false;
    char path[32];
    pathFor(key, path, sizeof(path));
    bool same = false; // the same logo as in the file: do not write again (a flash write stalls the audio)
    if (hasFile) {
        uint16_t* old = (uint16_t*)ps_malloc(SLOGO_BYTES);
        File      f = LittleFS.open(path, "r");
        if (old && f && f.size() == SLOGO_BYTES && f.read((uint8_t*)old, SLOGO_BYTES) == SLOGO_BYTES) same = memcmp(old, img, SLOGO_BYTES) == 0;
        if (f) f.close();
        free(old);
    }
    if (!same) {
        // in 4 KB chunks (flash block) with a pause: the audio has time to refill the buffer between stalls
        uint32_t t0 = millis();
        File     f = LittleFS.open(path, "w");
        bool     ok = (bool)f;
        for (size_t o = 0; ok && o < SLOGO_BYTES; o += 4096) {
            if (o) {
                slFwStat(t0);
                vTaskDelay(pdMS_TO_TICKS(100));
                t0 = millis();
            }
            const size_t n = (SLOGO_BYTES - o) < 4096 ? (SLOGO_BYTES - o) : 4096;
            ok = f.write((const uint8_t*)img + o, n) == n;
        }
        if (f) f.close();
        slFwStat(t0);
        if (!ok) {
            if (LittleFS.remove(path) && hasFile) slFsAdd(-SLOGO_BYTES);
            return false;
        }
        if (!hasFile) slFsAdd(SLOGO_BYTES);
    }
    _set(key, status, src, SLR_NONE, 1);
    if (!same) {
        _bumpVer(key);
        _lastChangedKey = key;
        _version++;
    }
    return true;
}

// No room: deletes the logo file of the least listened station outside the favourites (logo downloaded by the radio,
// not manual). The URL stays, so the logo comes back to PSRAM when listening.
bool StationLogo::_makeRoom(uint32_t forKey) {
    uint32_t top[SL_TOP_N];
    int      nt = _topKeys(top, SL_TOP_N);
    uint32_t victim = 0, vsecs = 0xFFFFFFFF;
    {
        SlLock l(_mtx);
        for (uint16_t i = 0; i < _count; i++) {
            const Rec& r = _recs[i];
            if (r.key == forKey || r.status != SL_OK || !(r.flags & SLF_FILE)) continue;
            bool isTop = false;
            for (int j = 0; j < nt; j++)
                if (top[j] == r.key) isTop = true;
            if (isTop) continue;
            const uint32_t v = _listenSecs(r.key);
            if (v < vsecs) {
                vsecs = v;
                victim = r.key;
            }
        }
    }
    if (!victim) return false;
    char path[32];
    pathFor(victim, path, sizeof(path));
    const uint32_t t0 = millis();
    if (LittleFS.remove(path)) slFsAdd(-SLOGO_BYTES);
    slFwStat(t0);
    {
        SlLock l(_mtx);
        Rec*   r = _find(victim);
        if (r) r->flags &= ~SLF_FILE;
        _dirty = true;
        _dirtyAt = millis();
    }
    Serial.printf("[LOGO] miejsce: usunięty plik logo %08lx (rzadko słuchana)\n", (unsigned long)victim);
    _lastChangedKey = victim;
    _version++;
    return slFsHasRoom(false);
}

// Radio not playing for 2 min: deletes the logo file of one station outside the SL_KEEP_N most listened (logo downloaded
// by the radio, not manual, not the station shown on screen). The logo URL stays: the logo returns to PSRAM when listening.
// A station without a remembered URL (files from old versions) gets the "not checked" state: the radio searches when listening.
bool StationLogo::_cleanOne() {
    uint32_t  keep[SL_KEEP_N];
    const int nk = _topListenKeys(keep, SL_KEEP_N); // (MB) not _topKeys: a playlist swap must not delete the favourites' logos
    uint32_t  cur = 0, victim = 0;
    {
        char nm[BUFLEN];
        if (stationAt(config.lastStation(), nm, sizeof(nm), nullptr, 0)) cur = keyFor(nm);
    }
    {
        SlLock l(_mtx);
        for (uint16_t i = 0; i < _count && !victim; i++) {
            const Rec& r = _recs[i];
            if (!(r.flags & SLF_FILE) || r.status == SL_MANUAL || r.key == cur) continue;
            bool k = false;
            for (int j = 0; j < nk && !k; j++) k = keep[j] == r.key;
            if (!k) victim = r.key;
        }
    }
    if (!victim) return false;
    char path[32];
    pathFor(victim, path, sizeof(path));
    const uint32_t t0 = millis();
    if (LittleFS.remove(path)) slFsAdd(-SLOGO_BYTES);
    slFwStat(t0);
    s_fwClean++;
    const bool hasUrl = _urlFor(victim, nullptr, 0);
    {
        SlLock l(_mtx);
        Rec*   r = _find(victim);
        if (r) {
            r->flags &= ~SLF_FILE;
            if (!hasUrl) r->status = SL_NONE;
        }
        if (!_dirty) {
            _dirty = true;
            _dirtyAt = millis();
        }
    }
    Serial.printf("[LOGO] sprzątanie: usunięty plik logo %08lx (spoza %d ulubionych)%s\n", (unsigned long)victim, SL_KEEP_N, hasUrl ? "" : ", bez adresu");
    _lastChangedKey = victim;
    _version++;
    return true;
}

void StationLogo::_countFiles() {
    uint32_t  keep[SL_KEEP_N], keepL[SL_KEEP_N];
    const int nk = _topKeys(keep, SL_KEEP_N);
    const int nl = _topListenKeys(keepL, SL_KEEP_N); // (MB) as in _cleanOne: listening time, not the playlist
    SlLock    l(_mtx);
    uint16_t  nf = 0, nm = 0, nc = 0, nw = 0;
    for (int j = 0; j < nk && j < SL_TOP_N; j++) { // favourites with the logo only in PSRAM: waiting to be written
        const Rec* r = _find(keep[j]);
        if (r && r->status == SL_OK && !(r->flags & SLF_FILE) && _cacheHas(keep[j])) nw++;
    }
    for (uint16_t i = 0; i < _count; i++) {
        const Rec& r = _recs[i];
        if (!(r.flags & SLF_FILE)) continue;
        nf++;
        if (r.status == SL_MANUAL) {
            nm++;
            continue;
        }
        bool k = false;
        for (int j = 0; j < nl && !k; j++) k = keepL[j] == r.key;
        if (!k) nc++;
    }
    _nFiles = nf;
    _nManual = nm;
    _nClean = nc;
    _nWait = nw;
}

// Favourite stations (most listened): writes the logo that is in PSRAM permanently. One per call.
void StationLogo::_promoteTop() {
    if (!slFlashOk()) return; // radio playing: after it stops
    { // (MB) first the logo uploaded from the panel during playback
        uint32_t pk = 0;
        {
            SlLock l(_mtx);
            for (uint16_t i = 0; i < _count && !pk; i++)
                if (_recs[i].flags & SLF_PEND) pk = _recs[i].key;
        }
        if (pk) {
            uint16_t* img = (uint16_t*)ps_malloc(SLOGO_BYTES);
            const bool have = img && _cacheGet(pk, img);
            if (have) saveManual(pk, (const uint8_t*)img, SLOGO_BYTES); // radio not playing: write right away, clears SLF_PEND
            else {
                SlLock l(_mtx);
                Rec*   r = _find(pk);
                if (r) {
                    r->flags &= ~SLF_PEND;
                    if (!(r->flags & SLF_FILE)) r->status = SL_NONE; // the image is gone: the radio will search by itself
                }
            }
            free(img);
            return; // one write at a time
        }
    }
    uint32_t top[SL_TOP_N];
    int      nt = _topKeys(top, SL_TOP_N);
    if (!nt) return;
    uint16_t* img = (uint16_t*)ps_malloc(SLOGO_BYTES);
    if (!img) return;
    for (int i = 0; i < nt; i++) {
        uint8_t src = SLS_NONE;
        {
            SlLock l(_mtx);
            Rec*   r = _find(top[i]);
            if (!r || r->status != SL_OK || (r->flags & SLF_FILE)) continue;
            src = r->source;
        }
        if (!_cacheGet(top[i], img)) continue;
        if (_saveFile(top[i], img, false, src, SL_OK))
            Serial.printf("[LOGO] %08lx: ulubiona stacja, logo zapisane na stałe\n", (unsigned long)top[i]);
        break; // at most one write at a time (next in a minute)
    }
    free(img);
}

// Station has played for 5 s, the logo has only a URL: one download to PSRAM. true = there was work.
// (MB) Any state except "manual": after deleting a file of a different size or after a network error the state is
// "not checked"/"error", but the remembered URL usually still works (e.g. EMAUS waited a whole day before).
bool StationLogo::_quick(uint16_t num) {
    char name[BUFLEN];
    if (!stationAt(num, name, sizeof(name), nullptr, 0)) return false;
    const uint32_t key = keyFor(name);
    uint8_t        src = SLS_NONE;
    {
        SlLock l(_mtx);
        Rec*   r = _find(key);
        if (!r || r->status == SL_MANUAL || (r->flags & SLF_FILE)) return false; // there is a file, or the user decides
        src = r->source;
    }
    if (_cacheHas(key) || !_urlFor(key, nullptr, 0)) return false;
    return _fromUrl(num, name, key, src) != SLQ_LATER;
}

// (MB) Logo from the remembered URL to PSRAM (the file is written later, see _promoteTop). Result SLQ_*.
int8_t StationLogo::_fromUrl(uint16_t num, const char* name, uint32_t key, uint8_t src) {
    char* u = (char*)ps_malloc(sizeof(Url::url));
    if (!u) return SLQ_LATER;
    if (!_urlFor(key, u, sizeof(Url::url))) {
        free(u);
        return SLQ_NOURL;
    }
    if (!slAudioCalm(20000, 1)) {
        free(u);
        return SLQ_LATER;
    }
    int8_t res = SLQ_NET;
    snprintf(_busy, sizeof(_busy), "%u. %s", num, name);
    SlBufStream  viaW(256 * 1024), direct(SL_MAX_FILE);
    SlBufStream* data = &viaW;
    int          code = slHttpGet(slWsrvUrl(u), viaW);
    if (code != 200 && code != SL_ERR_HELD) {
        data = &direct;
        code = slHttpGet(String(u), direct);
    }
    uint8_t   reason = SLR_DOWNLOAD;
    uint16_t* img = code == 200 ? (uint16_t*)ps_malloc(SLOGO_BYTES) : nullptr;
    if (img) reason = slConvert(data->data(), data->length(), config.theme.background, img);
    if (code == 200 && reason == SLR_NONE) {
        _cachePut(key, img);
        bool saved = false;
        if (_isTop(key) && slFlashOk()) saved = _saveFile(key, img, false, src, SL_OK); // usually the radio is playing: later _promoteTop
        if (!saved) {
            bool wasOk;
            {
                SlLock l(_mtx);
                Rec*   r = _find(key);
                wasOk = r && r->status == SL_OK;
            }
            if (!wasOk) _set(key, SL_OK, src, SLR_NONE); // e.g. "error" before: now the logo is known again
        }
        _lastChangedKey = key;
        _version++;
        res = SLQ_OK;
        Serial.printf("[LOGO] #%u: logo z zapamiętanego adresu\n", num);
    } else if (code == SL_ERR_HELD || (code == 200 && !img)) { // upload in progress or no PSRAM: next time
        res = SLQ_LATER;
    } else if (code == 200 || code <= -400) {
        // the URL no longer works (no file, different image): search again after 15 s of playback
        Serial.printf("[LOGO] #%u: zapamiętany adres nie działa (%d, %u), szukam od nowa\n", num, code, reason);
        _dropUrl(key);
        _set(key, SL_NONE, SLS_NONE, SLR_NONE, 0);
        res = SLQ_BAD;
    } else {
        Serial.printf("[LOGO] #%u: zapamiętany adres: błąd sieci (%d)\n", num, code);
    }
    free(img);
    free(u);
    _busy[0] = 0;
    return res;
}

void stationLogoTask(void*) { stationLogo._task(); }

void StationLogo::_task() {
    uint16_t seenNum = 0, doneNum = 0, quickNum = 0;
    uint8_t  errTries = 0; // (MB) repeated searches after a network error, for the current station
    uint32_t seenSince = millis();
    uint32_t listenKey = 0, listenFrom = 0, listenDone = 0, listenTick = 0; // listening time of the current station
    uint32_t seenPl = _plVersion;
    uint32_t promoteAt = 0;
    uint32_t cleanAt = 0, countAt = 0, nightCheckAt = 0; // last cleanup / counters / night window check
    s_playedAt = millis();
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (slHeld()) continue; // firmware/file upload: no work at all (it needs the network, RAM and flash)
        if (_icyHomeNew || _icyLogoNew) { // the station gave a page or a logo: remember it, and if there is no logo, try again
            const bool home = _icyHomeNew;
            _icyHomeNew = _icyLogoNew = false;
            char     nm[BUFLEN];
            uint16_t n = home ? _icyHomeNum : _icyNum;
            if (n && stationAt(n, nm, sizeof(nm), nullptr, 0)) {
                uint32_t k = keyFor(nm);
                if (!home) _retrySoon(k, false);
                else if (!slForeignHome(_icyHome) && _setHome(k, _icyHome)) _retrySoon(k, true);
            }
        }
        _flushIndex(false);
        if (millis() - listenTick >= 1000) { // listening time: counts when a playlist station plays for at least 2 min
            listenTick = millis();
            uint32_t k = 0;
            if (config.getMode() == PM_WEB && !config.isDlnaMode() && player.isRunning()) {
                char name[BUFLEN], url[BUFLEN];
                if (stationAt(config.lastStation(), name, sizeof(name), url, sizeof(url)) && strcmp(url, config.station.url) == 0) k = keyFor(name);
            }
            if (k != listenKey) {
                listenKey = k;
                listenFrom = millis();
                listenDone = 0;
            } else if (k) {
                const uint32_t sec = (millis() - listenFrom) / 1000;
                if (sec >= SL_LISTEN_MIN_S && sec > listenDone) {
                    _addListen(k, sec - listenDone);
                    listenDone = sec;
                }
            }
        }
        if (player.isRunning()) s_playedAt = millis();
        if (millis() - nightCheckAt >= 10000) { // night write window (radio playing non-stop)
            nightCheckAt = millis();
            bool night = false;
            if (slToday()) {
                time_t    t = time(nullptr);
                struct tm tm;
                localtime_r(&t, &tm);
                night = tm.tm_hour == SL_NIGHT_HOUR && tm.tm_min < 30;
            }
            s_night = night;
        }
        // listening time to flash (minutes since the last write are in RTC memory): after the radio stops,
        // at night at most once (radio playing, the counter changes all the time)
        if (_listenDirty && slFlashOk() && (slIdle() || millis() - _listenSavedAt >= 3600000UL)) _saveListen();
        if (slIdle() && millis() - cleanAt >= SL_IDLE_STEP_MS) { // cleanup of logo files when the radio is not playing: one per 5 s
            cleanAt = millis();
            if (_cleanOne()) countAt = 0;
        }
        if (millis() - countAt >= 30000) {
            countAt = millis();
            _countFiles();
        }
        if (millis() - promoteAt >= SL_IDLE_STEP_MS) { // favourite logos from PSRAM to flash when the radio is not playing: one per 5 s
            promoteAt = millis();
            _promoteTop();
        }
        if (network.status != CONNECTED) continue;
        if (seenPl != _plVersion) {
            seenPl = _plVersion;
            seenNum = doneNum = quickNum = 0;
        }
        if (_cmdOne) {
            uint16_t n = _cmdOne;
            bool     f = _cmdOneForce;
            _cmdOne = 0;
            _process(n, f);
            _cmdRes = _res; // (MB) for the panel: what came out of "search again"
            _cmdResN = n;
            continue;
        }
        // current station: 5 s -> logo from the URL to PSRAM, 15 s -> search if missing
        if (config.getMode() == PM_WEB && !config.isDlnaMode() && player.isRunning()) {
            uint16_t n = config.lastStation();
            if (n != seenNum) {
                seenNum = n;
                seenSince = millis();
                errTries = 0;
            } else {
                const uint32_t el = millis() - seenSince;
                char           name[BUFLEN], url[BUFLEN];
                if (n != quickNum && el > SL_QUICK_MS) {
                    quickNum = n;
                    if (stationAt(n, name, sizeof(name), url, sizeof(url)) && strcmp(url, config.station.url) == 0) _quick(n);
                } else if (n != doneNum && el > SL_SETTLE_MS) {
                    doneNum = n;
                    if (stationAt(n, name, sizeof(name), url, sizeof(url)) && strcmp(url, config.station.url) == 0) _process(n, false);
                } else if (n == doneNum && errTries < SL_ERR_TRIES && el > SL_SETTLE_MS + (uint32_t)(errTries + 1) * SL_ERR_RETRY_MS) {
                    // (MB) the search ended with a network error (the database or the site did not answer): do not wait until tomorrow
                    errTries++;
                    if (stationAt(n, name, sizeof(name), url, sizeof(url)) && strcmp(url, config.station.url) == 0) {
                        uint8_t st;
                        {
                            SlLock l(_mtx);
                            Rec*   r = _find(keyFor(name));
                            st = r ? r->status : SL_NONE;
                        }
                        if (st == SL_ERROR) _process(n, false, true);
                    }
                }
            }
        } else {
            seenSince = millis();
        }
    }
}

/* ------------------------------------------------------------------ API */

void StationLogo::begin() {
    if (_begun) return;
    _begun = true;
    _mtx = xSemaphoreCreateRecursiveMutex();
    if (!LittleFS.exists(SLOGO_DIR)) LittleFS.mkdir(SLOGO_DIR);
    _loadIndex();
    _loadHomes();
    _loadUrls();
    _loadListen();
    if (slRtcValid() && s_rtc.n) { // minutes from before the restart (e.g. firmware upload) that were not on flash yet
        for (uint32_t i = 0; i < s_rtc.n; i++) _addListen(s_rtc.e[i].key, s_rtc.e[i].secs, false);
        Serial.printf("[LOGO] czas słuchania z pamięci RTC: %u stacji\n", (unsigned)s_rtc.n);
        _saveListen(); // one write at start, before the radio starts playing; clears RTC
    } else if (!slRtcValid()) {
        slRtcClear(); // after power-on the RTC memory holds random data
    }
    {   // once at start: which logos have a file (afterwards the panel list does not check files)
        SlLock l(_mtx);
        char   path[32];
        uint16_t dropped = 0;
        for (uint16_t i = 0; i < _count; i++) {
            pathFor(_recs[i].key, path, sizeof(path));
            if (LittleFS.exists(path)) {
                // (MB) file of a different size (e.g. a 64 logo after switching to 128): delete it, the radio downloads the logo again
                File   f = LittleFS.open(path, "r");
                size_t sz = f ? f.size() : 0;
                if (f) f.close();
                if (sz != SLOGO_BYTES) {
                    LittleFS.remove(path);
                    _recs[i].flags &= ~SLF_FILE;
                    _recs[i].status = SL_NONE;
                    _recs[i].reason = SLR_NONE;
                    _recs[i].ver++;
                    dropped++;
                    continue;
                }
                _recs[i].flags |= SLF_FILE;
                _recs[i].flags &= ~SLF_PEND;
            } else {
                _recs[i].flags &= ~SLF_FILE;
                if (_recs[i].flags & SLF_PEND) { // a panel logo did not make it to flash before the restart: the radio will search by itself
                    _recs[i].flags &= ~SLF_PEND;
                    if (_recs[i].status == SL_MANUAL) _recs[i].status = SL_NONE;
                }
            }
        }
        if (dropped) {
            _saveIndex();
            Serial.printf("[LOGO] usunięto %u plików logo innego rozmiaru (teraz %dx%d)\n", dropped, SLOGO_W, SLOGO_H);
        }
    }
    slFsMeasure();
    xTaskCreatePinnedToCore(stationLogoTask, "slogo", 12288, nullptr, 1, nullptr, 0);
    Serial.printf("[LOGO] start: %u wpisów\n", _count);
}

void StationLogo::onIcyLogo(const char* url) {
    if (!url || strncmp(url, "http", 4) != 0) return;
    if (_icyNum == config.lastStation() && strcmp(_icyUrl, url) == 0) return;
    _icyNum = 0;
    strlcpy(_icyUrl, url, sizeof(_icyUrl));
    _icyNum = config.lastStation();
    _icyLogoNew = true;
}

void StationLogo::onIcyUrl(const char* url) {
    if (!url) return;
    while (*url == ' ') url++;
    char u[sizeof(_icyHome)];
    if (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0) strlcpy(u, url, sizeof(u));
    else if (strchr(url, '.') && !strchr(url, ' ') && !strchr(url, '(')) snprintf(u, sizeof(u), "http://%s", url); // e.g. "www.radio.fm"
    else return; // "(NULL)", empty, a description instead of a URL
    if (_icyHomeNum == config.lastStation() && strcmp(_icyHome, u) == 0) return;
    _icyHomeNum = 0;
    strlcpy(_icyHome, u, sizeof(_icyHome));
    _icyHomeNum = config.lastStation();
    _icyHomeNew = true;
}

void StationLogo::onPlaylistChanged() {
    _plVersion++;
    _version++;
}

void StationLogo::requestOne(uint16_t num, bool force) {
    _cmdResN = 0;
    _cmdOneForce = force;
    _cmdOne = num;
}

bool StationLogo::removeLogo(uint32_t key) {
    char path[32];
    pathFor(key, path, sizeof(path));
    if (LittleFS.remove(path)) slFsAdd(-SLOGO_BYTES);
    _cacheDrop(key);
    _dropUrl(key);
    {
        SlLock l(_mtx);
        Rec*   r = _find(key);
        if (r) r->flags &= ~SLF_PEND; // (MB) deleted: do not write it later from PSRAM
    }
    _set(key, SL_MANUAL, SLS_NONE, SLR_NONE, 0, true); // deleted manually: the radio will not download it by itself
    _bumpVer(key);
    _lastChangedKey = key;
    _version++;
    return true;
}

// (MB) Before a planned restart: writes the panel-uploaded logo that waits in PSRAM to flash
// (otherwise the restart wipes it and the radio downloads a logo from the net). The audio stops soon anyway.
void StationLogo::flushBeforeRestart() {
    if (!_begun) return;
    uint16_t* img = (uint16_t*)ps_malloc(SLOGO_BYTES);
    if (!img) return;
    for (int n = 0; n < 8; n++) {
        uint32_t pk = 0;
        {
            SlLock l(_mtx);
            for (uint16_t i = 0; i < _count && !pk; i++)
                if (_recs[i].flags & SLF_PEND) pk = _recs[i].key;
        }
        if (!pk) break;
        bool ok = _cacheGet(pk, img) && saveManual(pk, (const uint8_t*)img, SLOGO_BYTES, true);
        Serial.printf("[LOGO] %08lx: logo z panelu zapisane przed restartem: %s\n", (unsigned long)pk, ok ? "tak" : "NIE");
        if (!ok) {
            SlLock l(_mtx);
            Rec*   r = _find(pk);
            if (r) r->flags &= ~SLF_PEND;
        }
    }
    free(img);
}

// (MB) Before deep sleep (remote/button power-off, sleep timer): waking up is a full restart, so everything that waits
// in RAM for "radio not playing for 2 min" would be lost. Called only after the sound is muted (no audible stutter).
// Writes: panel logos, favourite logos from PSRAM (at most maxMs), indexes and URL lists, listening time.
void StationLogo::flushBeforeSleep(uint32_t maxMs) {
    if (!_begun) return; // e.g. IR wake-up without the POWER code: sleeping again before begin()
    const uint32_t t0 = millis();
    flushBeforeRestart();
    uint32_t  top[SL_TOP_N];
    const int nt = _topKeys(top, SL_TOP_N);
    uint16_t* img = nt ? (uint16_t*)ps_malloc(SLOGO_BYTES) : nullptr;
    int       nSaved = 0;
    for (int i = 0; img && i < nt && millis() - t0 < maxMs; i++) {
        uint8_t src = SLS_NONE;
        {
            SlLock l(_mtx);
            Rec*   r = _find(top[i]);
            if (!r || r->status != SL_OK || (r->flags & SLF_FILE)) continue;
            src = r->source;
        }
        if (!_cacheGet(top[i], img)) continue;
        if (_saveFile(top[i], img, false, src, SL_OK)) nSaved++;
    }
    free(img);
    _flushIndex(true);
    if (_listenDirty) _saveListen();
    Serial.printf("[LOGO] przed uśpieniem: zapisano %d logo ulubionych, spisy; %lu ms\n", nSaved, (unsigned long)(millis() - t0));
}

bool StationLogo::saveManual(uint32_t key, const uint8_t* data, size_t len, bool force) {
    if (!key || !data || len != SLOGO_BYTES) return false;
    char path[32];
    pathFor(key, path, sizeof(path));
    bool hasFile;
    {
        SlLock l(_mtx);
        Rec*   r = _find(key);
        hasFile = r && (r->flags & SLF_FILE);
    }
    if (!slFsHasRoom(hasFile)) return false;
    if (!force && !slFlashOk()) {
        // (MB) radio playing: logo goes to PSRAM right away (screen, panel), to flash only when the radio stops (a 32 KB write made the audio stutter)
        _cachePut(key, (const uint16_t*)data, true);
        {
            SlLock l(_mtx);
            Rec*   r = _get(key);
            if (r) r->flags |= SLF_PEND;
        }
        _set(key, SL_MANUAL, SLS_USER, SLR_NONE, -1, false);
        _bumpVer(key);
        _lastChangedKey = key;
        _version++;
        Serial.printf("[LOGO] %08lx: logo z panelu w PSRAM, zapis na flash gdy radio nie gra\n", (unsigned long)key);
        return true;
    }
    File f = LittleFS.open(path, "w");
    bool ok = f && f.write(data, len) == len;
    if (f) f.close();
    if (!ok) {
        LittleFS.remove(path);
        return false;
    }
    if (!hasFile) slFsAdd(SLOGO_BYTES);
    _cacheDrop(key);
    {
        SlLock l(_mtx);
        Rec*   r = _find(key);
        if (r) r->flags &= ~SLF_PEND;
    }
    _set(key, SL_MANUAL, SLS_USER, SLR_NONE, 1, true);
    _bumpVer(key);
    _lastChangedKey = key;
    _version++;
    return true;
}

const char* StationLogo::busyText() { return _busy; }

void StationLogo::writeRankingText(String& out) {
    uint32_t top[SL_TOP_N];
    const int nt = _topKeys(top, SL_TOP_N);
    out += "\nNajczesciej sluchane stacje (minuty z ostatnich 30 dni, liczy sie po 2 min grania; logo tych stacji zostaje na stale):\n";
    if (!nt) out += "  jeszcze brak danych\n";
    SlLock l(_mtx);
    for (int i = 0; i < nt; i++) {
        uint16_t    num = 0;
        const char* nm = "?";
        for (uint16_t j = 0; j < _plCount; j++)
            if (keyFor(_plData + _plIdx[j]) == top[i]) {
                num = j + 1;
                nm = _plData + _plIdx[j];
                break;
            }
        Rec*        r = _find(top[i]);
        const char* st = (r && (r->flags & SLF_FILE)) ? "plik" : _cacheHas(top[i]) ? "PSRAM (zapis do 30 min)" : _urlFor(top[i], nullptr, 0) ? "adres" : "brak";
        char        ln[160];
        snprintf(ln, sizeof(ln), "%2d. #%-3u %-34.34s %5lu min  logo: %s\n", i + 1, num, nm, (unsigned long)((_listenSecs(top[i]) + 30) / 60), st);
        out += ln;
    }
    char ln[120];
    int  nc = 0;
    if (_cache)
        for (int i = 0; i < SL_CACHE_N; i++)
            if (_cache[i].key) nc++;
    snprintf(ln, sizeof(ln), "Logo w PSRAM: %d z %d, zapamietanych adresow logo: %u\n", nc, SL_CACHE_N, _urlCount);
    out += ln;
    snprintf(ln, sizeof(ln), "Pliki logo na flash: %u (reczne %u), do usuniecia gdy radio nie gra 2 min: %u\n", _nFiles, _nManual, _nClean);
    out += ln;
    snprintf(ln, sizeof(ln), "Zapisy flash (logo): %lu, najdluzszy %lu ms; w czasie grania: %lu, najdluzszy %lu ms\n", (unsigned long)s_fwN,
             (unsigned long)s_fwMaxMs, (unsigned long)s_fwPlayN, (unsigned long)s_fwMaxPlayMs);
    out += ln;
    snprintf(ln, sizeof(ln), "Czeka na zatrzymanie radia: logo %u, spisy %s, czas sluchania %s (%lu min); usuniete pliki: %lu\n", _nWait,
             (_dirty || _urlsDirty || _homesDirty) ? "tak" : "nie", _listenDirty ? "tak" : "nie", (unsigned long)((millis() - _listenSavedAt) / 60000),
             (unsigned long)s_fwClean);
    out += ln;
}

static void slJsonStr(Print& out, const char* s) {
    out.print('"');
    for (const uint8_t* p = (const uint8_t*)s; *p; p++) {
        if (*p == '"' || *p == '\\') {
            out.print('\\');
            out.print((char)*p);
        } else if (*p < 0x20) {
            out.print(' ');
        } else {
            out.print((char)*p);
        }
    }
    out.print('"');
}

// For the panel: the playing station and the 20 most listened. No flash reads.
void StationLogo::writeInfoJson(Print& out) {
    SlLock l(_mtx);
    auto   item = [&](uint16_t n) {
        const char*    name = _plData + _plIdx[n - 1];
        const uint32_t key = keyFor(name);
        Rec*           r = _find(key);
        out.printf("{\"n\":%u,\"name\":", n);
        slJsonStr(out, name);
        out.printf(",\"k\":\"%08lx\",\"st\":%u,\"src\":%u,\"r\":%u,\"file\":%u,\"ver\":%u,\"mem\":%u,\"url\":%u,\"min\":%lu}", (unsigned long)key,
                   r ? r->status : 0, r ? r->source : 0, r ? r->reason : 0, (r && (r->flags & SLF_FILE)) ? 1 : 0, r ? r->ver : 0,
                   _cacheHas(key) ? 1 : 0, _urlFor(key, nullptr, 0) ? 1 : 0, (unsigned long)((_listenSecs(key) + 30) / 60));
    };
    out.printf("{\"cmd\":%u,\"res\":{\"n\":%u,\"r\":%u},\"busy\":", (unsigned)_cmdOne, (unsigned)_cmdResN, (unsigned)_cmdRes);
    slJsonStr(out, _busy);
    out.print(",\"cur\":");
    uint16_t cur = 0;
    if (_plEnsure() && config.getMode() == PM_WEB && !config.isDlnaMode()) {
        const uint16_t n = config.lastStation();
        if (n >= 1 && n <= _plCount) {
            const char* nm = _plData + _plIdx[n - 1];
            if (strcmp(nm + strlen(nm) + 1, config.station.url) == 0) cur = n; // a playlist station, not e.g. a manually entered URL
        }
    }
    if (cur) item(cur);
    else out.print("null");
    out.printf(",\"playing\":%s,\"top\":[", player.isRunning() ? "true" : "false");
    uint32_t  top[SL_TOP_N];
    const int nt = _topKeys(top, SL_TOP_N);
    bool      first = true;
    for (int i = 0; i < nt; i++)
        for (uint16_t j = 0; j < _plCount; j++)
            if (keyFor(_plData + _plIdx[j]) == top[i]) {
                if (!first) out.print(',');
                first = false;
                item(j + 1);
                break;
            }
    out.print("]}");
}

/* ------------------------------------------------------------------ panel WWW */

static bool slAuth(AsyncWebServerRequest* request) {
#    if defined(HTTP_USER) && defined(HTTP_PASS)
    if (network.status == CONNECTED && !request->authenticate(HTTP_USER, HTTP_PASS)) {
        request->requestAuthentication();
        return false;
    }
#    endif
    return true;
}

static uint32_t slParamKey(AsyncWebServerRequest* request, bool post) {
    if (!request->hasParam("k", post)) return 0;
    return strtoul(request->getParam("k", post)->value().c_str(), nullptr, 16);
}

void stationLogoRegisterWeb(AsyncWebServer& server) {
    stationLogo.begin();

    server.on("/logos.html", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!slAuth(request)) return;
        AsyncWebServerResponse* r = request->beginResponse_P(200, "text/html", stationlogo_html);
        r->addHeader("Cache-Control", "no-cache");
        request->send(r);
    });

    server.on("/logos/info", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!slAuth(request)) return;
        if (slHeld()) { // upload in progress: the panel does not read the radio memory now
            request->send(503, "text/plain", "busy");
            return;
        }
        // buffer for the whole list at once: otherwise the server grows it by every character (took over a second)
        AsyncResponseStream* r = request->beginResponseStream("application/json", 8192);
        r->addHeader("Cache-Control", "no-store");
        stationLogo.writeInfoJson(*r);
        request->send(r);
    });

    // Logo as a BMP image (16 bit) for the browser
    server.on("/logos/img", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!slAuth(request)) return;
        if (slHeld()) {
            request->send(503, "text/plain", "busy");
            return;
        }
        uint32_t  key = slParamKey(request, false);
        uint16_t* px = (uint16_t*)ps_malloc(SLOGO_BYTES);
        if (!px || !stationLogo.load(key, px)) {
            free(px);
            request->send(404, "text/plain", "no logo");
            return;
        }
        uint8_t        hdr[66] = {0};
        const uint32_t fsize = sizeof(hdr) + SLOGO_BYTES;
        uint8_t*       bmp = (uint8_t*)ps_malloc(fsize); // (MB) the whole file in PSRAM, sent in chunks (no 32 KB in the small internal RAM)
        if (!bmp) {
            free(px);
            request->send(503, "text/plain", "no memory");
            return;
        }
        auto           le32 = [&](int o, uint32_t v) {
            hdr[o] = v;
            hdr[o + 1] = v >> 8;
            hdr[o + 2] = v >> 16;
            hdr[o + 3] = v >> 24;
        };
        hdr[0] = 'B';
        hdr[1] = 'M';
        le32(2, fsize);
        le32(10, sizeof(hdr));
        le32(14, 40);
        le32(18, SLOGO_W);
        le32(22, (uint32_t)(-SLOGO_H)); // negative height = rows from the top
        hdr[26] = 1;
        hdr[28] = 16;
        le32(30, 3); // BI_BITFIELDS
        le32(34, SLOGO_BYTES);
        le32(54, 0xF800);
        le32(58, 0x07E0);
        le32(62, 0x001F);
        memcpy(bmp, hdr, sizeof(hdr));
        memcpy(bmp + sizeof(hdr), px, SLOGO_BYTES);
        free(px);
        AsyncWebServerResponse* r = request->beginResponse("image/bmp", fsize, [bmp, fsize](uint8_t* out, size_t maxLen, size_t index) -> size_t {
            if (index >= fsize) return 0;
            const size_t n = min(maxLen, (size_t)(fsize - index));
            memcpy(out, bmp + index, n);
            if (index + n >= fsize) free(bmp); // last chunk: the buffer is no longer needed
            return n;
        });
        r->addHeader("Cache-Control", "max-age=604800"); // the URL has ?v=version, it changes when the logo changes
        request->send(r);
    });

    server.on("/logos/cmd", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!slAuth(request)) return;
        if (slHeld()) {
            request->send(503, "text/plain", "busy");
            return;
        }
        if (!request->hasParam("a", true)) {
            request->send(400, "text/plain", "no action");
            return;
        }
        String   a = request->getParam("a", true)->value();
        uint16_t n = request->hasParam("n", true) ? request->getParam("n", true)->value().toInt() : 0;
        if (a == "scan" || a == "rescan") { // scanning the whole list is disabled (made the audio stutter)
            request->send(410, "text/plain", "disabled");
            return;
        } else if (a == "one" && n) {
            stationLogo.requestOne(n, true);
        } else if (a == "del") {
            uint32_t k = slParamKey(request, true);
            if (!k) {
                request->send(400, "text/plain", "no key");
                return;
            }
            stationLogo.removeLogo(k);
        } else {
            request->send(400, "text/plain", "bad action");
            return;
        }
        request->send(200, "text/plain", "OK");
    });

    // Logo uploaded from the browser: raw SLOGO_BYTES bytes of RGB565 (the browser itself scales the image to SLOGO_W)
    server.on(
        "/logos/upload", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            if (!slAuth(request)) return;
            uint32_t key = slParamKey(request, false);
            uint8_t* buf = (uint8_t*)request->_tempObject;
            if (slHeld()) {
                request->send(503, "text/plain", "busy");
                return;
            }
            bool     ok = key && buf && request->contentLength() == SLOGO_BYTES && stationLogo.saveManual(key, buf, SLOGO_BYTES);
            request->send(ok ? 200 : 400, "text/plain", ok ? "OK" : "upload failed");
        },
        nullptr,
        [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (total != SLOGO_BYTES) return;
            if (index == 0 && !request->_tempObject) request->_tempObject = ps_malloc(SLOGO_BYTES);
            uint8_t* buf = (uint8_t*)request->_tempObject;
            if (buf && index + len <= SLOGO_BYTES) memcpy(buf + index, data, len);
        });
}

#endif
