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
#    ifdef LAYOUT_MB
#        define LF_BR_W 76 // (unused: width counted from the right edge of the VU)
#        define LF_BR_H 72 // height of the codec and kb/s field (bottom in line with the VU bottom)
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
#    ifdef LAYOUT_MB
    uint32_t _fVer = 0;
    int16_t  _fx = -1, _fy = -1; // where the codec field is (depends on the VU width)
    uint8_t  _fSrc = 0xFF;       // sound source on the badge (0 WEB, 1 SD, 2 BT, 3 DLNA)
    uint16_t _fNum = 0xFFFF;     // number on the badge under the source (0 = no badge)
    void     _drawF();
    void     _drawSourceF(int16_t w, int16_t h); // plakietka zrodla nad kodekiem
#    endif
};

#endif