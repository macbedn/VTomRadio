// (MB) Current station logo on the player screen. Data: core/stationlogo.*
#pragma once

#include "../../core/options.h"
#if DSP_MODEL != DSP_DUMMY && defined(STATION_LOGO)
#    include "widget.h"
#    include "widgetsconfig.h"

class StationLogoWidget : public Widget {
  public:
    explicit StationLogoWidget(const ImageWidgetConfig& cfg);
    ~StationLogoWidget();
    void loop() override;
    // Namedays change the shape of the codec field (to a wide one), then the logo hides.
    // beforeBitrate = true: called BEFORE the codec is redrawn, false: AFTER it.
    void syncNameday(bool beforeBitrate);

  protected:
    void _draw() override;
    void _clear() override;
    void _reset() override {}

  private:
    void _refresh(bool force);
#    ifdef LAYOUT_MB
#        define LF_LOGO 128
    void      _drawPanelF();
    uint16_t* _big = nullptr; // logo 128x128 (PSRAM)
#    endif

    ImageWidgetConfig _cfg;
    uint16_t*         _buf = nullptr;
    bool              _has = false;
    uint32_t          _key = 0, _stKey = 0, _ver = 0, _plVer = 0;
    uint16_t          _num = 0;
    uint32_t          _lastCheck = 0;
    char              _url[BUFLEN] = {0};
};

#endif
