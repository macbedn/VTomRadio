// (MB) Logo bieżącej stacji (64x64) na ekranie odtwarzania. Dane: core/stationlogo.*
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
    // Imieniny zmieniają kształt pola kodeka (na podłużne), wtedy logo się chowa.
    // beforeBitrate = true: wywołanie PRZED przerysowaniem kodeka, false: PO nim.
    void syncNameday(bool beforeBitrate);

  protected:
    void _draw() override;
    void _clear() override;
    void _reset() override {}

  private:
    void _refresh(bool force);
#    ifdef LAYOUT_F
#        define LF_LOGO 128
    void      _drawPanelF();
    void      _drawSourceF(); // ikona zrodla (SD, Bluetooth, DLNA) w miejscu logo
    uint16_t* _big = nullptr; // logo 128x128 (PSRAM)
    uint8_t   _src = 0;       // 0 = radio internetowe, 1 = SD, 2 = Bluetooth, 3 = DLNA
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
