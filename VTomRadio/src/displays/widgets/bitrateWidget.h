#pragma once

#include "../../core/options.h"
#include <LovyanGFX.hpp>
#if DSP_MODEL != DSP_DUMMY
#    include "widgetsconfig.h"
#include "../display_select.h"
#include "textWidget.h"
#    define CHARWIDTH  6
#    define CHARHEIGHT 8

/*----------------------------------------------- BITRATE WIDGET -----------------------------------------------*/
class BitrateWidget : public Widget {
  public:
    BitrateWidget() {}

    BitrateWidget(BitrateBoxConfig boxconf, uint16_t fgcolor, uint16_t bgcolor) { init(boxconf, fgcolor, bgcolor); }
    ~BitrateWidget();
    using Widget::init;

    void init(BitrateBoxConfig boxconf, uint16_t fgcolor, uint16_t bgcolor);
    void setInfo(BitrateFormat format, uint16_t bitrate);
    void setBluetoothInfo(const char* codec);
    void refresh();
#    ifdef LAYOUT_F
#        define LF_BR_W 76 // (nieuzywane: szerokosc liczona od prawej krawedzi VU)
#        define LF_BR_H 72 // wysokosc pola kodeka i kb/s (dol rowno z dolem VU)
    void loop() override;
#    endif

  protected:
    LGFX_Sprite* _spr = nullptr;

    BitrateBoxConfig _box;
    BitrateFormat    _format;
    uint16_t         _bitrate;
    bool             _bluetooth = false;
    char             _btCodec[16] = {};

    char _buf[24];

    bool _usingVlw = false;

    void _ensureSprite(uint16_t width, uint16_t height);
    bool _applyFont();

    void _draw();
    void _clear();
#    ifdef LAYOUT_F
    uint32_t _fVer = 0;
    int16_t  _fx = -1, _fy = -1; // gdzie stoi pole kodeka (zalezy od szerokosci VU)
    uint8_t  _fSrc = 0xFF;       // zrodlo dzwieku na plakietce (0 WEB, 1 SD, 2 BT, 3 DLNA)
    void     _drawF();
    void     _drawSourceF(int16_t w, int16_t h); // plakietka zrodla nad kodekiem
#    endif
};

#endif