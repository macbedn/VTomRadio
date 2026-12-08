// (MB) Current station logo (64x64, 128x128 in layout MB) on the player screen.
#include "../../core/options.h"
#if DSP_MODEL != DSP_DUMMY && defined(STATION_LOGO)
#    include "../display_select.h"
#    include "stationLogoWidget.h"
#    include "../../core/config.h"
#    include "../../core/stationlogo.h"
#    include "layoutMB.h"

// Rounded corners like the codec icon frame (bitrateConf: radius 4 px). Corner pixels outside the arc get the background color.
#    define SLOGO_RADIUS 4
static void slRoundCorners(uint16_t* buf, uint16_t bg) {
    const int r = SLOGO_RADIUS;
    for (int y = 0; y < r; y++)
        for (int x = 0; x < r; x++) {
            const float dx = r - x - 0.5f, dy = r - y - 0.5f;
            if (dx * dx + dy * dy <= (float)(r * r)) continue;
            buf[y * SLOGO_W + x] = bg;                                       // top left
            buf[y * SLOGO_W + (SLOGO_W - 1 - x)] = bg;                       // top right
            buf[(SLOGO_H - 1 - y) * SLOGO_W + x] = bg;                       // lewy dolny
            buf[(SLOGO_H - 1 - y) * SLOGO_W + (SLOGO_W - 1 - x)] = bg;       // prawy dolny
        }
}

StationLogoWidget::StationLogoWidget(const ImageWidgetConfig& cfg) : _cfg(cfg) {
    Widget::init({_cfg.left, _cfg.top, 0, WA_LEFT}, 0, config.theme.background);
    _width = _backMove.width = SLOGO_W;
    _buf = (uint16_t*)ps_malloc(SLOGO_BYTES);
#    ifdef LAYOUT_MB
    _locked = false; // in layout MB the logo is always shown, namedays go to the weather row
    _big = (uint16_t*)ps_malloc(LF_LOGO * LF_LOGO * 2);
#    else
    _locked = config.store.nameday;
#    endif
}

StationLogoWidget::~StationLogoWidget() {
    if (_buf) free(_buf);
#    ifdef LAYOUT_MB
    if (_big) free(_big);
#    endif
}

#    ifdef LAYOUT_MB
// (MB) 128x128 logo (SLOGO_W = LF_LOGO) copied to a second buffer with corners rounded in the strip color
// (the strip color depends on the logo, so the original stays unchanged).
// (MB) Logo background (e.g. transparent corners of a round logo, turned into the screen background color when downloaded) gets the strip color:
// flood fill from the four corners, only pixels close to the background color and connected to a corner (black inside the logo stays).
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
    static_assert(SLOGO_W == LF_LOGO && SLOGO_H == LF_LOGO, "uklad MB wymaga logo 128x128");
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

// The whole left strip: background in the logo color + logo. The VU and codec redraw after lfVersion changes.
void StationLogoWidget::_drawPanelF() {
    dsp.fillRect(0, 0, LF_PANEL_W, dsp.height() - 2, lfColors.panel); // (MB) bottom 2 px: audio buffer bar
    if (_has && _big) {
        lfScaleLogo(_buf, _big, lfColors.panel);
        dsp.pushImage(_config.left, _config.top, LF_LOGO, LF_LOGO, reinterpret_cast<const lgfx::rgb565_t*>(_big));
    } else {
        dsp.fillRoundRect(_config.left, _config.top, LF_LOGO, LF_LOGO, 10, lfColors.track); // no logo: empty tile
    }
    lfVersion++;
}
#    endif

void StationLogoWidget::syncNameday(bool beforeBitrate) {
#    ifdef LAYOUT_MB
    return;
#    endif
    const bool hide = config.store.nameday;
    if (beforeBitrate) {
        if (hide && !_locked) lock(true); // clears the field before the codec draws wide
    } else {
        if (!hide && _locked) lock(false); // codec is square again: draw the logo
        else if (!hide && _active) _draw();
    }
}

void StationLogoWidget::loop() {
    if (!_active) return;
#    ifdef LAYOUT_MB
    _refresh(false);
    return;
#    endif
    // namedays toggled outside the player screen: sync the state (REFRESHNAMEDAY only comes in PLAYER)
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
        // logo only when a playlist station is playing (not e.g. a URL from presets)
        if (_stKey && strcmp(_url, config.station.url) == 0) key = _stKey;
    }
    bool changed = force || key != _key;
    if (!changed && stationLogo.version() != _ver) {
        // logo change: load only when it concerns the current station (fewer flash reads)
        const uint32_t ck = stationLogo.lastChangedKey();
        changed = ck == 0 || ck == _key;
    }
    _ver = stationLogo.version();
    if (changed) {
        _key = key;
        const bool had = _has;
        _has = key && _buf && stationLogo.load(key, _buf);
#    ifdef LAYOUT_MB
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
        _refresh(true); // first draw: load the logo first (_refresh calls _draw)
        return;
    }
#    ifdef LAYOUT_MB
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
#    ifdef LAYOUT_MB
    dsp.fillRect(0, 0, LF_PANEL_W, dsp.height() - 2, config.theme.background); // (MB) bottom 2 px: audio buffer bar
    return;
#    endif
    dsp.fillRect(_config.left, _config.top, SLOGO_W, SLOGO_H, config.theme.background);
}

#endif
