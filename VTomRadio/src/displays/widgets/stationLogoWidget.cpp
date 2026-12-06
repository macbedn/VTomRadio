// (MB) Logo bieżącej stacji (64x64) na ekranie odtwarzania.
#include "../../core/options.h"
#if DSP_MODEL != DSP_DUMMY && defined(STATION_LOGO)
#    include "../display_select.h"
#    include "stationLogoWidget.h"
#    include "../../core/config.h"
#    include "../../core/stationlogo.h"
#    include "layoutF.h"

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
#    ifdef LAYOUT_F
    _locked = false; // w ukladzie F logo jest zawsze, imieniny ida do wiersza pogody
    _big = (uint16_t*)ps_malloc(LF_LOGO * LF_LOGO * 2);
#    else
    _locked = config.store.nameday;
#    endif
}

StationLogoWidget::~StationLogoWidget() {
    if (_buf) free(_buf);
#    ifdef LAYOUT_F
    if (_big) free(_big);
#    endif
}

#    ifdef LAYOUT_F
// (MB) Logo 64x64 powiekszone 2x (kazdy piksel 2x2) do 128x128, rogi zaokraglone w kolorze pasa.
static void lfScaleLogo(const uint16_t* src, uint16_t* dst, uint16_t bg) {
    // wygladzanie (dwuliniowe) zamiast kanciastych pikseli 2x2
    for (int y = 0; y < LF_LOGO; y++) {
        int       sy = y - 1;
        const int y0 = sy < 0 ? 0 : sy >> 1, y1 = (y0 + 1 < SLOGO_H) ? y0 + 1 : y0;
        const int fy = sy < 0 ? 0 : ((sy & 1) ? 3 : 1); // waga dolnego wiersza w czwartych
        uint16_t* d = dst + y * LF_LOGO;
        for (int x = 0; x < LF_LOGO; x++) {
            int       sx = x - 1;
            const int x0 = sx < 0 ? 0 : sx >> 1, x1 = (x0 + 1 < SLOGO_W) ? x0 + 1 : x0;
            const int fx = sx < 0 ? 0 : ((sx & 1) ? 3 : 1);
            const uint16_t a = src[y0 * SLOGO_W + x0], b = src[y0 * SLOGO_W + x1], c = src[y1 * SLOGO_W + x0], e = src[y1 * SLOGO_W + x1];
            const int wa = (4 - fx) * (4 - fy), wb = fx * (4 - fy), wc = (4 - fx) * fy, we = fx * fy;
            const int r = ((a >> 11) * wa + (b >> 11) * wb + (c >> 11) * wc + (e >> 11) * we + 8) >> 4;
            const int g = (((a >> 5) & 63) * wa + ((b >> 5) & 63) * wb + ((c >> 5) & 63) * wc + ((e >> 5) & 63) * we + 8) >> 4;
            const int bl = ((a & 31) * wa + (b & 31) * wb + (c & 31) * wc + (e & 31) * we + 8) >> 4;
            d[x] = (uint16_t)((r << 11) | (g << 5) | bl);
        }
    }
    const int r = 10;
    for (int y = 0; y < r; y++)
        for (int x = 0; x < r; x++) {
            const float dx = r - x - 0.5f, dy = r - y - 0.5f;
            if (dx * dx + dy * dy <= (float)(r * r)) continue;
            dst[y * LF_LOGO + x] = bg;
            dst[y * LF_LOGO + (LF_LOGO - 1 - x)] = bg;
            dst[(LF_LOGO - 1 - y) * LF_LOGO + x] = bg;
            dst[(LF_LOGO - 1 - y) * LF_LOGO + (LF_LOGO - 1 - x)] = bg;
        }
}

// Caly lewy pas: tlo w kolorze logo + logo. VU i kodek rysuja sie po zmianie lfVersion.
void StationLogoWidget::_drawPanelF() {
    dsp.fillRect(0, 0, LF_PANEL_W, dsp.height(), lfColors.panel);
    if (_has && _big) {
        lfScaleLogo(_buf, _big, lfColors.panel);
        dsp.pushImage(_config.left, _config.top, LF_LOGO, LF_LOGO, reinterpret_cast<const lgfx::rgb565_t*>(_big));
    } else {
        dsp.fillRoundRect(_config.left, _config.top, LF_LOGO, LF_LOGO, 10, lfColors.track); // brak logo: pusty kafelek
    }
    lfVersion++;
}
#    endif

void StationLogoWidget::syncNameday(bool beforeBitrate) {
#    ifdef LAYOUT_F
    return;
#    endif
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
#    ifdef LAYOUT_F
    _refresh(false);
    return;
#    endif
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
#    ifdef LAYOUT_F
        if (_has) lfColorsFromLogo(_buf, SLOGO_W, SLOGO_H);
        else lfColorsDefault();
        _draw();
        return;
#    endif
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
#    ifdef LAYOUT_F
    _drawPanelF();
    return;
#    endif
    if (!_has) {
        _clear();
        return;
    }
    dsp.pushImage(_config.left, _config.top, SLOGO_W, SLOGO_H, reinterpret_cast<const lgfx::rgb565_t*>(_buf));
}

void StationLogoWidget::_clear() {
#    ifdef LAYOUT_F
    dsp.fillRect(0, 0, LF_PANEL_W, dsp.height(), config.theme.background);
    return;
#    endif
    dsp.fillRect(_config.left, _config.top, SLOGO_W, SLOGO_H, config.theme.background);
}

#endif
