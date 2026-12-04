// (MB) Logo bieżącej stacji (64x64) na ekranie odtwarzania.
#include "../../core/options.h"
#if DSP_MODEL != DSP_DUMMY && defined(STATION_LOGO)
#    include "../display_select.h"
#    include "stationLogoWidget.h"
#    include "../../core/config.h"
#    include "../../core/stationlogo.h"

// Zaokrąglone rogi jak ramka ikony kodeka (bitrateConf: promień 4 px). Narożne piksele poza łukiem dostają kolor tła.
#    define SLOGO_RADIUS 4
static void slRoundCorners(uint16_t* buf, uint16_t bg) {
    const int r = SLOGO_RADIUS;
    for (int y = 0; y < r; y++)
        for (int x = 0; x < r; x++) {
            const float dx = r - x - 0.5f, dy = r - y - 0.5f;
            if (dx * dx + dy * dy <= (float)(r * r)) continue;
            buf[y * SLOGO_W + x] = bg;                                       // lewy górny
            buf[y * SLOGO_W + (SLOGO_W - 1 - x)] = bg;                       // prawy górny
            buf[(SLOGO_H - 1 - y) * SLOGO_W + x] = bg;                       // lewy dolny
            buf[(SLOGO_H - 1 - y) * SLOGO_W + (SLOGO_W - 1 - x)] = bg;       // prawy dolny
        }
}

StationLogoWidget::StationLogoWidget(const ImageWidgetConfig& cfg) : _cfg(cfg) {
    Widget::init({_cfg.left, _cfg.top, 0, WA_LEFT}, 0, config.theme.background);
    _width = _backMove.width = SLOGO_W;
    _buf = (uint16_t*)ps_malloc(SLOGO_BYTES);
    _locked = config.store.nameday;
}

StationLogoWidget::~StationLogoWidget() {
    if (_buf) free(_buf);
}

void StationLogoWidget::syncNameday(bool beforeBitrate) {
    const bool hide = config.store.nameday;
    if (beforeBitrate) {
        if (hide && !_locked) lock(true); // czyści pole, zanim kodek narysuje się szeroko
    } else {
        if (!hide && _locked) lock(false); // kodek już kwadratowy: rysujemy logo
        else if (!hide && _active) _draw();
    }
}

void StationLogoWidget::loop() {
    if (!_active) return;
    // imieniny przełączone poza ekranem odtwarzania: wyrównaj stan (REFRESHNAMEDAY przychodzi tylko w PLAYER)
    const bool hide = config.store.nameday;
    if (hide != _locked) lock(hide);
    if (_locked) return;
    _refresh(false);
}

void StationLogoWidget::_refresh(bool force) {
    const uint32_t now = millis();
    if (!force && now - _lastCheck < 300) return;
    _lastCheck = now;

    uint32_t key = 0;
    if (config.getMode() == PM_WEB && !config.isDlnaMode()) {
        const uint16_t num = config.lastStation();
        if (num != _num || stationLogo.playlistVersion() != _plVer) {
            _num = num;
            _plVer = stationLogo.playlistVersion();
            char name[BUFLEN];
            if (stationLogo.stationAt(num, name, sizeof(name), _url, sizeof(_url))) {
                _stKey = StationLogo::keyFor(name);
            } else {
                _stKey = 0;
                _url[0] = 0;
            }
        }
        // logo tylko gdy gra stacja z listy (nie np. adres z presetów)
        if (_stKey && strcmp(_url, config.station.url) == 0) key = _stKey;
    }
    bool changed = force || key != _key;
    if (!changed && stationLogo.version() != _ver) {
        // zmiana w logo: wczytujemy tylko, gdy dotyczy bieżącej stacji (mniej odczytów flash)
        const uint32_t ck = stationLogo.lastChangedKey();
        changed = ck == 0 || ck == _key;
    }
    _ver = stationLogo.version();
    if (changed) {
        _key = key;
        const bool had = _has;
        _has = key && _buf && stationLogo.load(key, _buf);
        if (_has) slRoundCorners(_buf, config.theme.background);
        if (_has || had || force) _draw();
    }
}

void StationLogoWidget::_draw() {
    if (!_active || _locked) return;
    if (_lastCheck == 0) {
        _refresh(true); // pierwsze rysowanie: najpierw wczytaj logo (_refresh woła _draw)
        return;
    }
    if (!_has) {
        _clear();
        return;
    }
    dsp.pushImage(_config.left, _config.top, SLOGO_W, SLOGO_H, reinterpret_cast<const lgfx::rgb565_t*>(_buf));
}

void StationLogoWidget::_clear() { dsp.fillRect(_config.left, _config.top, SLOGO_W, SLOGO_H, config.theme.background); }

#endif
