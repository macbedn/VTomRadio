// (MB) Logo bieżącej stacji (64x64, w układzie F 128x128) na ekranie odtwarzania.
#include "../../core/options.h"
#if DSP_MODEL != DSP_DUMMY && defined(STATION_LOGO)
#    include "../display_select.h"
#    include "stationLogoWidget.h"
#    include "../../core/config.h"
#    include "../../core/stationlogo.h"
#    include "layoutF.h"
#    include "../../core/fonts.h"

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
// (MB) Logo 128x128 (SLOGO_W = LF_LOGO) skopiowane do drugiego bufora z rogami zaokraglonymi w kolorze pasa
// (kolor pasa zalezy od logo, wiec oryginal zostaje bez zmian).
// (MB) Tlo logo (np. przezroczyste rogi okraglego logo, zamienione przy pobieraniu na kolor tla ekranu) dostaje kolor pasa:
// zalewanie od czterech rogow, tylko pikseli bliskich kolorowi tla i polaczonych z rogiem (czern w srodku logo zostaje).
static bool lfNearBg(uint16_t c, int br, int bgc, int bb) {
    const int r = ((c >> 11) & 31) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    return abs(r - br) + abs(g - bgc) + abs(b - bb) <= 40;
}
static void lfFillBackground(uint16_t* px, uint16_t panel) {
    const int      N = LF_LOGO * LF_LOGO;
    const uint16_t tb = config.theme.background;
    const int      br = ((tb >> 11) & 31) * 255 / 31, bgc = ((tb >> 5) & 63) * 255 / 63, bb = (tb & 31) * 255 / 31;
    uint16_t* q = (uint16_t*)ps_malloc(N * sizeof(uint16_t)); // kolejka pikseli
    uint8_t*  seen = (uint8_t*)ps_calloc(N / 8, 1);
    if (!q || !seen) {
        free(q);
        free(seen);
        return;
    }
    int head = 0, tail = 0;
    auto push = [&](int i) {
        if (seen[i >> 3] & (1 << (i & 7))) return;
        seen[i >> 3] |= 1 << (i & 7);
        if (lfNearBg(px[i], br, bgc, bb)) q[tail++] = i;
    };
    push(0);
    push(LF_LOGO - 1);
    push(N - LF_LOGO);
    push(N - 1);
    while (head < tail) {
        const int i = q[head++], x = i % LF_LOGO, y = i / LF_LOGO;
        px[i] = panel;
        if (x > 0) push(i - 1);
        if (x < LF_LOGO - 1) push(i + 1);
        if (y > 0) push(i - LF_LOGO);
        if (y < LF_LOGO - 1) push(i + LF_LOGO);
    }
    free(q);
    free(seen);
}

static void lfScaleLogo(const uint16_t* src, uint16_t* dst, uint16_t bg) {
    static_assert(SLOGO_W == LF_LOGO && SLOGO_H == LF_LOGO, "uklad F wymaga logo 128x128");
    memcpy(dst, src, LF_LOGO * LF_LOGO * 2);
    lfFillBackground(dst, bg);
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
void StationLogoWidget::_drawSourceF() {
    const int x = _config.left, y = _config.top, S = LF_LOGO, cx = x + S / 2;
    const uint16_t bg = lfColors.track, fg = lfColors.vu;
    dsp.fillRoundRect(x, y, S, S, 10, bg);
    const char* label = "";
    if (_src == 1) { // karta SD: prostokat ze scietym rogiem i stykami
        label = "SD card";
        const int w = 54, h = 68, l = cx - w / 2, t = y + 14, cut = 16;
        dsp.fillRoundRect(l, t, w, h, 5, fg);
        dsp.fillTriangle(l + w - cut, t, l + w + 1, t, l + w + 1, t + cut, bg);
        for (int i = 0; i < 4; i++) dsp.fillRect(l + 8 + i * 9, t + 6, 5, 14, bg);
    } else if (_src == 2) { // znak Bluetooth (jak w btWidget)
        label = "Bluetooth";
        const int top = y + 12, bottom = y + 86, hw = (bottom - top) / 3, up = top + (bottom - top) / 4, lo = bottom - (bottom - top) / 4;
        const float r = 3.5f;
        dsp.drawWideLine(cx, top, cx, bottom, r, fg);
        dsp.drawWideLine(cx, top, cx + hw, up, r, fg);
        dsp.drawWideLine(cx + hw, up, cx - hw, lo, r, fg);
        dsp.drawWideLine(cx - hw, up, cx + hw, lo, r, fg);
        dsp.drawWideLine(cx + hw, lo, cx, bottom, r, fg);
    } else { // DLNA: serwer w sieci domowej, trzy polaczone wezly
        label = "DLNA";
        const int t = y + 16;
        dsp.drawWideLine(cx, t + 14, cx - 34, t + 58, 2.5f, fg);
        dsp.drawWideLine(cx, t + 14, cx + 34, t + 58, 2.5f, fg);
        dsp.drawWideLine(cx - 34, t + 58, cx + 34, t + 58, 2.5f, fg);
        dsp.fillCircle(cx, t + 14, 14, fg);
        dsp.fillCircle(cx - 34, t + 58, 11, fg);
        dsp.fillCircle(cx + 34, t + 58, 11, fg);
    }
    if (font_vlw_20) dsp.loadFont(font_vlw_20);
    dsp.setTextColor(lfColors.text, bg);
    dsp.setTextDatum(lgfx::top_center);
    dsp.drawString(label, cx, y + S - 30);
    dsp.unloadFont();
    dsp.setTextDatum(lgfx::top_left);
}

void StationLogoWidget::_drawPanelF() {
    dsp.fillRect(0, 0, LF_PANEL_W, dsp.height(), lfColors.panel);
    if (_src) {
        _drawSourceF();
    } else if (_has && _big) {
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
    uint8_t src = 0; // (MB) zrodlo dzwieku
#    ifdef LAYOUT_F
    if (config.getMode() == PM_SDCARD) src = 1;
    else if (config.getMode() == PM_BLUETOOTH) src = 2;
    else if (config.isDlnaMode()) src = 3;
    if (lfSrcTest) src = lfSrcTest; // proba wygladu (?lfsrc=)
    if (src != _src) {
        _src = src;
        force = true;
    }
#    endif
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
        if (_src) lfColorsSource(_src);
        else if (_has) lfColorsFromLogo(_buf, SLOGO_W, SLOGO_H);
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
