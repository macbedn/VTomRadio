#include "../../core/options.h"
#if DSP_MODEL != DSP_DUMMY
#    include "../../core/config.h"
#    include "../display_select.h"
#    include "widgets.h"
#    include "../../core/fonts.h"
#    include "bitrate_layout.h"
#    include "layoutF.h"

BitrateWidget::~BitrateWidget() {
    if (_spr) {
        _spr->deleteSprite();
        delete _spr;
        _spr = nullptr;
    }
}

void BitrateWidget::init(BitrateBoxConfig boxconf, uint16_t fgcolor, uint16_t bgcolor) {
    Widget::init({boxconf.left, boxconf.top, 0, boxconf.align}, fgcolor, bgcolor);

    _box = boxconf;

    _bitrate = 0;
    _format = BF_UNKNOWN;

    memset(_buf, 0, sizeof(_buf));

    // sprite NULLÁZÁS BIZTOSRA
    if (_spr) {
        _spr->deleteSprite();
        delete _spr;
        _spr = nullptr;
    }
}

void BitrateWidget::_ensureSprite(uint16_t w, uint16_t h) {
    if (_spr && (_spr->width() == w) && (_spr->height() == h)) return; // ha van srite és mérete is jó, nem csinál semmit

    if (_spr) {
        _clear();
        _spr->deleteSprite();
    } else {
        _spr = new LGFX_Sprite(&dsp);
        _spr->setColorDepth(16);
        _spr->setPsram(true);
    }

    _spr->createSprite(w, h);
}

bool BitrateWidget::_applyFont() {
    _usingVlw = false;
    if (_box.textsize == 12 && font_vlw_12) {
        _spr->loadFont(font_vlw_12);
        _spr->setTextSize(1);
        _usingVlw = true;
    } else if (_box.textsize == 14 && font_vlw_14) {
        _spr->loadFont(font_vlw_14);
        _spr->setTextSize(1);
        _usingVlw = true;
    } else if (_box.textsize == 16 && font_vlw_16) {
        _spr->loadFont(font_vlw_16);
        _spr->setTextSize(1);
        _usingVlw = true;
    } else if (_box.textsize == 20 && font_vlw_20) {
        _spr->loadFont(font_vlw_20);
        _spr->setTextSize(1);
        _usingVlw = true;
    } else if (_box.textsize == 22 && font_vlw_22) {
        _spr->loadFont(font_vlw_22);
        _spr->setTextSize(1);
        _usingVlw = true;
    } else if (_box.textsize == 22 && font_vlw_22) {  // (MB) extra optional font for the larger bitrate widget
        _spr->unloadFont();
        _spr->loadFont(font_vlw_22);
        _spr->setTextSize(1);
        _usingVlw = true;
    } else {
        _spr->unloadFont();
        _spr->setFont(nullptr);
        _spr->setTextSize(2);
    }

    return _usingVlw;
}

void BitrateWidget::setInfo(BitrateFormat format, uint16_t bitrate) {
    if (bitrate > 20000) { bitrate /= 1000; }
    if (!_bluetooth && format == _format && bitrate == _bitrate) return; // nincs változás, nincs újrarajzolás

    _bluetooth = false;
    _format = format;
    _bitrate = bitrate;
    _draw();
}

void BitrateWidget::setBluetoothInfo(const char* codec) {
    if (codec && !strcmp(codec, "aptX Adaptive")) codec = "aptX-AD";
    char newCodec[sizeof(_btCodec)];
    snprintf(newCodec, sizeof(newCodec), "%s",
             codec && codec[0] && strcmp(codec, "unknown") ? codec : "---");
    if (_bluetooth && !strcmp(newCodec, _btCodec)) return;

    _bluetooth = true;
    memcpy(_btCodec, newCodec, sizeof(_btCodec));
    _draw();
}

void BitrateWidget::_draw() {
    if (!_active) return;
#    ifdef LAYOUT_F
    _drawF();
    return;
#    endif

    // Theme can change at runtime from the web editor. Keep widget colors in sync.
    _fgcolor = config.theme.bitrate;
    _bgcolor = config.theme.background;

    // A sprite a teljes területet felülírja; törlés csak méret/forma váltásnál kell (_ensureSprite).
    const BitrateLayout layout = bitrateLayout(_box.dimension, config.store.nameday, _bluetooth);
    _ensureSprite(layout.width, layout.height);
    if (!_bluetooth) _applyFont();

    _spr->fillSprite(_bgcolor);

    int w = _spr->width();
    int h = _spr->height();

    // =====================
    // KERET + HÁTTÉR
    // =====================

    if (_box.fill) {
        if (_box.radius > 0) {
            _spr->fillRoundRect(0, 0, w, h, _box.radius, _bgcolor);
        } else {
            _spr->fillRect(0, 0, w, h, _bgcolor);
        }
    }

    if (_box.border > 0) {
        for (uint8_t i = 0; i < _box.border; i++) {
            if (_box.radius > 0) {
                _spr->drawRoundRect(i, i, w - i * 2, h - i * 2, _box.radius, _fgcolor);
            } else {
                _spr->drawRect(i, i, w - i * 2, h - i * 2, _fgcolor);
            }
        }
    }

    // =====================
    // BITRATE STRING
    // =====================

    if (_bitrate == 0) {
        snprintf(_buf, sizeof(_buf), "---");
    } else if (_bitrate > 0 && _bitrate < 999) {
        snprintf(_buf, sizeof(_buf), "%d", _bitrate);
    } else {
        float br = (float)_bitrate / 1000;
        snprintf(_buf, sizeof(_buf), "%.1f", br);
    }

    const char* fmt = "";
    switch (_format) {
        case BF_MP3: fmt = "MP3"; break;
        case BF_AAC: fmt = "AAC"; break;
        case BF_FLAC: fmt = "FLAC"; break;
        case BF_OGG: fmt = "OGG"; break;
        case BF_WAV: fmt = "WAV"; break;
        case BF_VOR: fmt = "VOR"; break;
        case BF_OPU: fmt = "OPU"; break;
        default: fmt = "---"; break;
    }
    if (_bluetooth) fmt = _btCodec;

    _spr->setTextDatum(middle_center);
    const auto fitText = [this](const char* text, int maxWidth, int maxHeight) {
        const float baseSize = _usingVlw ? 1.0f : 2.0f;
        _spr->setTextSize(baseSize);
        const int textWidth = _spr->textWidth(text);
        const int textHeight = _spr->fontHeight();
        float scale = 1.0f;
        if (textWidth > maxWidth && maxWidth > 0)
            scale = static_cast<float>(maxWidth) / textWidth;
        if (textHeight > maxHeight && maxHeight > 0) {
            const float heightScale = static_cast<float>(maxHeight) / textHeight;
            if (heightScale < scale) scale = heightScale;
        }
        _spr->setTextSize(baseSize * scale);
    };

    if (_bluetooth) {
        const auto bounds = bluetoothBadgeLayout(w, h, 0);
        NamedayWidgetConfig namedayConfig;
        memcpy_P(&namedayConfig, &namedayConf, sizeof(namedayConfig));
        const struct {
            uint16_t size;
            const uint8_t* font;
        } fonts[] = {
            {20, font_vlw_20}, {18, font_vlw_18}, {16, font_vlw_16},
            {14, font_vlw_14}, {12, font_vlw_12}, {9, font_vlw_9}, {8, font_vlw_8}
        };
        bool fontFits = false;
        for (const auto& font : fonts) {
            if (font.size > namedayConfig.textsize1 || !font.font || !_spr->loadFont(font.font)) continue;
            _spr->setTextSize(1);
            if (_spr->textWidth(fmt) <= bounds.textMaxWidth && _spr->fontHeight() <= h - 2) {
                fontFits = true;
                break;
            }
        }
        if (!fontFits) {
            _spr->unloadFont();
            _spr->setFont(nullptr);
            _spr->setTextSize(1);
        }
        const int textWidth = _spr->textWidth(fmt);
        const auto badge = bluetoothBadgeLayout(w, h, textWidth < bounds.textMaxWidth ? textWidth : bounds.textMaxWidth);
        const int iconBottom = badge.iconTop + badge.iconHeight - 1;
        const int quarter = (badge.iconHeight - 1) / 4;
        _spr->drawLine(badge.iconX, badge.iconTop, badge.iconX, iconBottom, _fgcolor);
        _spr->drawLine(badge.iconX, badge.iconTop, badge.iconX + badge.iconHalfWidth, badge.iconTop + quarter, _fgcolor);
        _spr->drawLine(badge.iconX + badge.iconHalfWidth, badge.iconTop + quarter,
                       badge.iconX - badge.iconHalfWidth, iconBottom - quarter, _fgcolor);
        _spr->drawLine(badge.iconX - badge.iconHalfWidth, badge.iconTop + quarter,
                       badge.iconX + badge.iconHalfWidth, iconBottom - quarter, _fgcolor);
        _spr->drawLine(badge.iconX + badge.iconHalfWidth, iconBottom - quarter, badge.iconX, iconBottom, _fgcolor);
        _spr->setTextDatum(middle_left);
        _spr->setTextColor(_fgcolor, _bgcolor);
        _spr->setClipRect(badge.textX, 1, w - badge.textX - 1, h - 2);
        _spr->drawString(fmt, badge.textX, h / 2);
        _spr->clearClipRect();
        _spr->pushSprite(_config.left, _config.top);
        return;
    }

    /****** ELRENDEZÉS ******/
    _spr->setTextColor(_fgcolor, _bgcolor);
    fitText(_buf, layout.fieldWidth - 4, layout.fieldHeight);
    _spr->drawString(_buf, layout.valueX, layout.valueY);
    if (layout.horizontal) {
        const int halfW = w / 2;
        if (_box.radius > 0) {
            _spr->fillRoundRect(halfW, 0, w - halfW, h, _box.radius, _fgcolor);
            _spr->fillRect(halfW, 0, _box.radius, h, _fgcolor);
        } else {
            _spr->fillRect(halfW, _box.border, w - halfW - _box.border,
                           h - _box.border * 2, _fgcolor);
        }
    } else {
        const int halfH = h / 2;
        if (_box.radius > 0) {
            _spr->fillRoundRect(0, halfH, w, h - halfH, _box.radius, _fgcolor);
            _spr->fillRect(0, halfH, w, _box.radius, _fgcolor);
        } else {
            _spr->fillRect(0, halfH, w, h - halfH, _fgcolor);
        }
    }
    _spr->setTextColor(_bgcolor, _fgcolor);
    fitText(fmt, layout.fieldWidth - 4, layout.fieldHeight);
    _spr->drawString(fmt, layout.formatX, layout.formatY);
    _spr->pushSprite(_config.left, _config.top);
    /*
    //#if // OLED DISPLAY
    // Serial.printf(
    // "widget.cpp--> BITRATE-- left: %d, top: %d, dimension: %d _bitrate: %d, textsize: %d \n ", _config.left, _config.top, _box.dimension, _bitrate, _config.textsize
    // );
    // felső: üres keret (bitrate szám)
    dsp.drawRect(_config.left, _config.top, _box.dimension, _box.dimension, GRAY_5);
    // alsó: kitöltött (formátum)
    dsp.fillRect(_config.left, _config.top + _box.dimension / 2, _box.dimension, _box.dimension / 2, GRAY_5);
    // -------- bitrate szám --------
    dsp.setFont(nullptr);
    dsp.setTextSize(_config.textsize);
    dsp.setTextColor(GRAY_2);

    if (_bitrate < 999) {
        snprintf(_buf, 6, "%d", _bitrate); // Módisítás "bitrate"
    } else {
        float _br = (float)_bitrate / 1000;
        snprintf(_buf, 6, "%.1f", _br);
    }
    uint8_t cw = CHARWIDTH * _config.textsize;
    uint8_t ch = CHARHEIGHT * _config.textsize;
    dsp.setCursor((_config.left + (_box.dimension - strlen(_buf) * cw) / 2) + 1, _config.top + (_box.dimension / 4) - ch / 2 + 1);
    dsp.print(_buf);
    // -------- formátum szöveg --------
    dsp.setTextColor(BLACK);
    const char* fmt = "";
    switch (_format) {
        case BF_MP3: fmt = "MP3"; break;
        case BF_AAC: fmt = "AAC"; break;
        case BF_FLAC: fmt = "FLC"; break;
        case BF_OGG: fmt = "OGG"; break;
        case BF_WAV: fmt = "WAV"; break;
        case BF_VOR: fmt = "VOR"; break;
        case BF_OPU: fmt = "OPU"; break;
        default: return;
    }
    dsp.setCursor((_config.left + (_box.dimension - strlen(fmt) * cw) / 2) + 1, _config.top + (3 * _box.dimension / 4) - ch / 2);
    dsp.print(fmt);
    //#endif
    */
}

#    ifdef LAYOUT_F
// (MB) LAYOUT F: codec and kb/s as plain text in the left strip (no frame), colors from the logo.
static uint8_t lfSource() {
    if (config.getMode() == PM_SDCARD) return 1;
    if (config.getMode() == PM_BLUETOOTH) return 2;
    if (config.isDlnaMode()) return 3;
    return 0;
}

// (MB) number on the badge under the source: station / DLNA item / SD track; BT has no number (0)
static uint16_t lfNumber() {
    return lfSource() == 2 ? 0 : config.lastStation();
}

void BitrateWidget::loop() {
    if (_active && (_fVer != lfVersion || _fSrc != lfSource() || _fNum != lfNumber())) _draw();
}

// (MB) Plakietka zrodla (WEB / SD / BT / DLNA) w gornej czesci pola: ramka w kolorze zgaszonych segmentow VU,
// small icon and text. Height h: from the top of the VU to the codec block.
void BitrateWidget::_drawSourceF(int16_t w, int16_t h) {
    _fSrc = lfSource();
    const int16_t bw = w - 2 * 10, bh = 32, bx = 10, by = 0;
    const uint16_t bg = lfColors.track, fg = lfColors.vu;
    _spr->fillRoundRect(bx, by, bw, bh, 6, bg);
    static const char* const names[] = {"WEB", "SD", "BT", "DLNA"};
    const char* name = names[_fSrc & 3];
    // 22x22 icon on the left, text on the right, all centered in the frame
    if (font_vlw_18) _spr->loadFont(font_vlw_18);
    const int16_t tw = _spr->textWidth(name), iw = 22, gap = 6;
    const int16_t ix = bx + (bw - iw - gap - tw) / 2, iy = by + (bh - 22) / 2, cx = ix + 11, cy = iy + 11;
    switch (_fSrc) {
        case 1: { // karta SD
            const int l = cx - 8, t = iy + 1;
            _spr->fillRoundRect(l, t, 16, 20, 2, fg);
            _spr->fillTriangle(l + 11, t, l + 16, t, l + 16, t + 5, bg);
            for (int i = 0; i < 3; i++) _spr->fillRect(l + 3 + i * 4, t + 3, 2, 5, bg);
            break;
        }
        case 2: { // znak Bluetooth
            const int top = iy + 1, bot = iy + 21, hw = 6, up = top + 5, lo = bot - 5;
            _spr->drawWideLine(cx, top, cx, bot, 1.3f, fg);
            _spr->drawWideLine(cx, top, cx + hw, up, 1.3f, fg);
            _spr->drawWideLine(cx + hw, up, cx - hw, lo, 1.3f, fg);
            _spr->drawWideLine(cx - hw, up, cx + hw, lo, 1.3f, fg);
            _spr->drawWideLine(cx + hw, lo, cx, bot, 1.3f, fg);
            break;
        }
        case 3: { // DLNA: logo DLNA (elipsa z trzema kolkami), obrazek 22x20, krycie 0-F na piksel
            static const char* const dlnaLogo[20] = {
                "0000000369BB9730000000", "000006CFFFFFFFFD600000", "0002CFFFFFFE6239FC2000", "003EFFFFFFE40000AFE300",
                "00677777761000004FFE10", "05555555540000004FFFB0", "4FFFFFFFFFD300009FFFF4", "9FFFE6116EFD4017EFFFF9",
                "DFFF600005EFFFFFFFFFFD", "FFFF100000267777777777", "FFFF100000155555555555", "DFFF700005EFFFFFFFFFFD",
                "9FFFE6116EFD4017EFFFF9", "4FFFFFFFFFD300009FFFF4", "05555555540000004FFFB0", "00677777761000004FFE20",
                "003EFFFFFFE40000AFE300", "0002CFFFFFFE6239FC2000", "000006DFFFFFFFFC600000", "0000000379BB9730000000"};
            for (int y = 0; y < 20; y++) {
                for (int x = 0; x < 22; x++) {
                    const char ch = dlnaLogo[y][x];
                    const int a = (ch <= '9') ? ch - '0' : ch - 'A' + 10;
                    if (!a) continue;
                    // mieszanie koloru znaku z tlem (RGB565)
                    const int r = (((fg >> 11) & 31) * a + ((bg >> 11) & 31) * (15 - a)) / 15;
                    const int g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (15 - a)) / 15;
                    const int b = ((fg & 31) * a + (bg & 31) * (15 - a)) / 15;
                    _spr->drawPixel(ix + x, iy + 1 + y, (uint16_t)((r << 11) | (g << 5) | b));
                }
            }
            break;
        }
        default: { // WEB: globus
            _spr->drawCircle(cx, cy, 10, fg);
            _spr->drawCircle(cx, cy, 9, fg);
            _spr->drawEllipse(cx, cy, 4, 10, fg);
            _spr->drawFastHLine(cx - 10, cy, 21, fg);
            _spr->drawFastHLine(cx - 8, cy - 5, 17, fg);
            _spr->drawFastHLine(cx - 8, cy + 5, 17, fg);
            break;
        }
    }
    _spr->setTextColor(lfColors.text, bg);
    _spr->setTextDatum(lgfx::middle_left);
    _spr->drawString(name, ix + iw + gap, by + bh / 2 + 1);
    _spr->unloadFont();
}

static const uint8_t* lfFontBySize(uint8_t sz) {
    switch (sz) {
        case 14: return font_vlw_14;
        case 16: return font_vlw_16;
        case 18: return font_vlw_18;
        case 20: return font_vlw_20;
        case 22: return font_vlw_22;
        case 24: return font_vlw_24;
        case 26: return font_vlw_26;
        case 36: return font_vlw_36;
        default: return nullptr;
    }
}

// (MB) Codec (large) above kb/s (a bit larger than before), block centered between the right edge of the VU
// and the right edge of the strip: gap to the VU = gap to the edge. The codec is sized so it is not wider than kb/s.
void BitrateWidget::_drawF() {
    _fVer = lfVersion;
    VU_WidgetConfig vc;
    memcpy_P(&vc, &vuConf, sizeof(vc)); // bidirectional takes the same space, so the codec field is always here
    const int16_t x0 = vc.left + vc.height * 2 + vc.space; // prawa krawedz VU
    const int16_t w = LF_PANEL_W - x0, h = vc.width; // (MB) full VU height: source badge at the top, codec at the bottom
    const int16_t y0 = vc.top;
    if (w < 20) return;
    if (_spr && _spr->getBuffer() && (_fx != x0 || _fy != y0)) _clear();
    _ensureSprite(w, h);
    if (!_spr || !_spr->getBuffer()) return;
    _fx = x0;
    _fy = y0;
    const char* fmt = "---";
    switch (_format) {
        case BF_MP3: fmt = "MP3"; break;
        case BF_AAC: fmt = "AAC"; break;
        case BF_FLAC: fmt = "FLAC"; break;
        case BF_OGG: fmt = "OGG"; break;
        case BF_WAV: fmt = "WAV"; break;
        case BF_VOR: fmt = "VORBIS"; break;
        case BF_OPU: fmt = "OPUS"; break;
        default: break;
    }
    if (_bluetooth) fmt = _btCodec;
    _spr->fillSprite(lfColors.panel);
    _drawSourceF(w, h);
    _spr->setTextColor(lfColors.text, lfColors.panel);
    _spr->setTextSize(1);
    _spr->setTextDatum(lgfx::bottom_center);
    const int16_t avail = w - 2 * 10; // at least 10 px from the VU and from the edge
    int16_t       bw = 0, bh = 0;
    uint8_t       numSz = 20; // (MB) station number in the same font size as kb/s
    if (_bitrate && !_bluetooth) {
        snprintf(_buf, sizeof(_buf), "%u kb/s", (unsigned)_bitrate);
        static const uint8_t bsz[] = {20, 18, 16, 14};
        for (uint8_t sz : bsz) {
            const uint8_t* f = lfFontBySize(sz);
            if (!f) continue;
            numSz = sz;
            _spr->loadFont(f);
            bw = _spr->textWidth(_buf);
            bh = _spr->fontHeight();
            if (bw <= avail) break;
        }
        _spr->drawString(_buf, w / 2, h);
    }
    const int16_t cmax = bw ? min<int16_t>(bw, avail) : avail;
    static const uint8_t csz[] = {36, 26, 24, 22, 20, 18, 16};
    for (uint8_t sz : csz) {
        const uint8_t* f = lfFontBySize(sz);
        if (!f) continue;
        _spr->loadFont(f);
        if (_spr->textWidth(fmt) <= cmax) break;
    }
    const int16_t codecBottom = h - bh - (bh ? 2 : 0);
    _spr->drawString(fmt, w / 2, codecBottom);
    // (MB) number badge under the source badge: same color, size and radius, centered in the free space above the codec.
    // Up to 5 digits fit (uint16_t). BT: no number, no badge.
    _fNum = lfNumber();
    const int16_t nbx = 10, nbw = w - 2 * 10, nbh = 32;
    const int16_t gapTop = nbh, gapBot = codecBottom - _spr->fontHeight();
    if (_fNum && gapBot - gapTop >= nbh) {
        const int16_t nby = (gapTop + gapBot - nbh) / 2;
        _spr->fillRoundRect(nbx, nby, nbw, nbh, 6, lfColors.track);
        const uint8_t* nf = lfFontBySize(numSz);
        if (nf) _spr->loadFont(nf);
        char num[8];
        snprintf(num, sizeof(num), "%u", (unsigned)_fNum);
        _spr->setTextColor(lfColors.text, lfColors.track);
        _spr->setTextDatum(lgfx::middle_center);
        _spr->drawString(num, nbx + nbw / 2, nby + nbh / 2 + 1);
    }
    _spr->unloadFont();
    _spr->pushSprite(_fx, _fy);
}
#    endif

void BitrateWidget::_clear() {
#    ifdef LAYOUT_F
    if (_spr && _spr->getBuffer() && _fx >= 0) dsp.fillRect(_fx, _fy, _spr->width(), _spr->height(), lfColors.panel);
    return;
#    endif
    if (_spr) {
        dsp.fillRect(_config.left, _config.top, _spr->width(), _spr->height(), config.theme.background);
    }
}

void BitrateWidget::refresh() {
    _draw();
}

#endif // DSP_MODEL != DSP_DUMMY
