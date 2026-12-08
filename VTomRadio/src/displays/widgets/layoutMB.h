// (MB) LAYOUT MB: shared colors of the left strip, computed from the playing station's logo.
// The strip, vertical VU, codec text, station number and station name take their colors from here.
#pragma once

#include "../../core/options.h"
#include <stdint.h>

#ifdef LAYOUT_MB

#    define LF_PANEL_W 160 // left strip width

struct LayoutFColors {
    uint16_t panel; // strip background (dark shade from the logo)
    uint16_t track; // zgaszone segmenty VU (przygaszony odcien z logo)
    uint16_t vu;    // VU bars and station name (light shade from the logo)
    uint16_t text;  // napisy w pasie (kodek)
};

extern LayoutFColors     lfColors;
extern volatile uint32_t lfVersion; // grows after every strip repaint: the VU and codec redraw then

// Computes the colors from the logo (RGB565, w x h). No distinct color: neutral colors.
// Returns true when the colors changed.
bool lfColorsFromLogo(const uint16_t* px, int w, int h);
// Colors without a logo (station has no logo). Returns true when they changed.
bool lfColorsDefault();

// Weather icon (WMO code from open-meteo, -1 = no data yet) in the weather row.
#    define LF_WICON_W 30
#    define LF_WICON_H 24
extern volatile int16_t lfWeatherCode;
extern volatile uint8_t lfWeatherDay;
// Draws an LF_WICON_W x LF_WICON_H icon at (x, y) on background bg; no data: background only.
void lfDrawWeatherIcon(int x, int y, uint16_t bg);

#endif
