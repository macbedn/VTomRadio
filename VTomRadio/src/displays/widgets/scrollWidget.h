#pragma once

#include "../../core/options.h"
#include <LovyanGFX.hpp>
#if DSP_MODEL != DSP_DUMMY
#    include "widgetsconfig.h"
#    include "../display_select.h"
#    include "textWidget.h"
#    define CHARWIDTH  6
#    define CHARHEIGHT 8

class ScrollWidget : public TextWidget {
  public:
    ScrollWidget() {}
    ScrollWidget(const char* separator, ScrollConfig conf, uint16_t fgcolor, uint16_t bgcolor);
    ~ScrollWidget();
    using Widget::init;
    void init(const char* separator, ScrollConfig conf, uint16_t fgcolor, uint16_t bgcolor);
    void loop();
    void setText(const char* txt);
    void setText(const char* txt, const char* format);
    void setActive(bool act, bool clr);
    void setFontBySize(uint8_t size);
    void setColors(uint16_t fg, uint16_t bg) override;
    uint16_t textHeight() const { return _textheight; }

  private:
    enum ScrollState { SCROLL_WAIT_START, SCROLL_RUN };
    char*        _sep = nullptr;
    bool         _doscroll = false;
    uint8_t      _scrolldelta;
    uint16_t     _scrolltime;
    uint32_t     _scrolldelay;
    uint16_t     _startscrolldelay;
    LGFX_Sprite* _spr = nullptr;
    int          _scrollOffset = 0;
    uint8_t      _stepsDue = 0; // (MB) how many scroll steps are due since the last frame
    int          _fullWidth = 0;
    ScrollState  _scrollState = SCROLL_WAIT_START;
    // (MB) variant B: the whole text drawn once on a long strip (PSRAM), each frame copies only the window
    LGFX_Sprite* _strip = nullptr;
    bool         _stripDirty = true;
    uint8_t      _lines = 0; // (MB) >0: static text on this many rows, no scrolling
    uint8_t      _smallsize = 0; // (MB) smaller font for a long text (2 rows)
    uint16_t     _smallH = 0;    // (MB) wysokosc wiersza mniejszej czcionki
    void         _drawStatic();
    void         _drawLines(uint8_t lines, uint16_t lineH, uint16_t y0);
    int          _fitPrefix(const char* s, int maxw, bool words);

    void _setTextParams();
    void _applyFont(LGFX_Sprite* s);
    bool _prepareStrip();
    void _freeStrip();
    void _draw();
    void _clear();
    void _reset();
};
#endif