// (MB) UKLAD F: wspolne kolory lewego pasa, wyliczane z logo grajacej stacji.
// Pas, pionowy VU, napis kodeka, numer stacji i nazwa stacji biora kolory stad.
#pragma once

#include "../../core/options.h"
#include <stdint.h>

#ifdef LAYOUT_F

#    define LF_PANEL_W 160 // szerokosc lewego pasa

struct LayoutFColors {
    uint16_t panel; // tlo pasa (ciemny odcien z logo)
    uint16_t track; // zgaszone segmenty VU (przygaszony odcien z logo)
    uint16_t vu;    // slupki VU i nazwa stacji (jasny odcien z logo)
    uint16_t text;  // napisy w pasie (kodek)
};

extern LayoutFColors     lfColors;
extern volatile uint32_t lfVersion; // rosnie po kazdym przemalowaniu pasa: VU i kodek rysuja sie wtedy od nowa

// Wylicza kolory z logo (RGB565, w x h). Bez wyraznego koloru: kolory neutralne.
// Zwraca true, gdy kolory sie zmienily.
bool lfColorsFromLogo(const uint16_t* px, int w, int h);
// Kolory bez logo (brak logo stacji). Zwraca true, gdy sie zmienily.
bool lfColorsDefault();
// Zrodlo dzwieku inne niz radio internetowe: wlasny kolor pasa (1 = karta SD, 2 = Bluetooth, 3 = DLNA).
bool lfColorsSource(uint8_t src);
// Proba wygladu: http://<IP radia>/?lfsrc=1..3 udaje zrodlo SD / Bluetooth / DLNA (radio dalej gra), 0 = koniec.
// Do restartu, bez zapisu.
extern volatile uint8_t lfSrcTest;

// Ikona pogody (kod WMO z open-meteo, -1 = jeszcze brak danych) w wierszu pogody.
#    define LF_WICON_W 30
#    define LF_WICON_H 24
extern volatile int16_t lfWeatherCode;
extern volatile uint8_t lfWeatherDay;
// Rysuje ikone LF_WICON_W x LF_WICON_H w (x, y) na tle bg; bez danych: samo tlo.
void lfDrawWeatherIcon(int x, int y, uint16_t bg);

#endif
