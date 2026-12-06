// clang-format off
#pragma once

#include "../../core/config.h"
#include "../../core/display.h"
#include "../widgets/widgets.h"

#define DSP_WIDTH       480
#define DSP_HEIGHT      320
#define TFT_FRAMEWDT     10
#define MAX_WIDTH       DSP_WIDTH-TFT_FRAMEWDT*2
#define CLOCK_HEIGHT    100

#if BITRATE_FULL
  #define TITLE_FIX  44
#else
  #define TITLE_FIX   0
#endif
#define bootLogoTop 30  // (MB) wysokość logo dla większego pliku wyżej

/* SROLLS  */                            /* {{ left, top, fontsize, align }, buffsize, uppercase, width, scrolldelay, scrolldelta, scrolltime } */
#ifndef LAYOUT_F
const ScrollConfig metaConf       PROGMEM = {{ TFT_FRAMEWDT, 0, 36, WA_LEFT }, 140, true, MAX_WIDTH, 5000, 1, 30 };  // (MB) test od lewej, plynnie: 1 px co 30 ms
#endif
#ifndef LAYOUT_F
const ScrollConfig title1Conf     PROGMEM = {{TFT_FRAMEWDT, 55, 20, WA_LEFT}, 140, true, MAX_WIDTH, 5000, 1, 30};    // (MB) test od lewej, plynnie: 1 px co 30 ms
#endif
#ifndef LAYOUT_F
const ScrollConfig title2Conf     PROGMEM = {{TFT_FRAMEWDT, 81, 20, WA_LEFT}, 140, true, MAX_WIDTH, 5000, 1, 30};    // (MB) test od lewej, plynnie: 1 px co 30 ms
#endif
const ScrollConfig playlistConf   PROGMEM = {{ TFT_FRAMEWDT, 146, 24, WA_LEFT }, 140, true, MAX_WIDTH, 1000, 2, 20 };  // (MB) 2 px co 20 ms (100 px/s, 50 klatek/s) zamiast 7 px co 60 ms
const ScrollConfig apTitleConf    PROGMEM = {{ TFT_FRAMEWDT, TFT_FRAMEWDT, 4, WA_CENTER }, 140, false, MAX_WIDTH, 0, 7, 40 };
const ScrollConfig apSettConf     PROGMEM = {{ TFT_FRAMEWDT, 320-TFT_FRAMEWDT-16, 2, WA_LEFT }, 140, false, MAX_WIDTH, 0, 5, 40 };
#ifndef LAYOUT_F
const ScrollConfig weatherConf    PROGMEM = {{ TFT_FRAMEWDT, 107, 20, WA_CENTER }, 140, false, MAX_WIDTH, 5000, 4, 60 };  // (MB) 60 = ta sama prędkość co przy pętli 30 ms
#endif

/* BACKGROUNDS  */                       /* {{ left, top, fontsize, align }, width, height, outlined } */
const FillConfig   metaBGConf     PROGMEM = {{TFT_FRAMEWDT, 45, 0, WA_CENTER}, DSP_WIDTH - TFT_FRAMEWDT*2, 1, true}; // Csík rajzolása a rádióadó neve alá.
const FillConfig   metaBGConfInv  PROGMEM = {{ 0, 50, 0, WA_LEFT }, DSP_WIDTH, 2, false };
const FillConfig   volbarConf     PROGMEM = {{TFT_FRAMEWDT, DSP_HEIGHT - TFT_FRAMEWDT - 8, 0, WA_LEFT}, MAX_WIDTH, 5, true};
const FillConfig   playlBGConf    PROGMEM = {{ 0, 138, 0, WA_LEFT }, DSP_WIDTH, 36, false };
const FillConfig   heapbarConf    PROGMEM = {{ TFT_FRAMEWDT, DSP_HEIGHT-2, 0, WA_LEFT }, DSP_WIDTH-20, 2, false };

// left,top, width, height, textsize, align, border, radius, fill, paddingX, paddingY
const textBoxConfig bootstrConf   PROGMEM = {60, 255, 360, 35, 20, WA_CENTER, 1, 4, true, 0, 0};  // Boot szöveg a boot oldalra, középre igazítva, kerettel és háttérrel.
#ifndef LAYOUT_F
const textBoxConfig ipBoxConf     PROGMEM = {TFT_FRAMEWDT, 288, 150, 25, 18, WA_CENTER, 1, 4, true, 0, 0};
#endif
#ifndef LAYOUT_F
const textBoxConfig chBoxConf     PROGMEM = {290, 288, 106, 25, 18, WA_CENTER, 1, 4, true, 0, 0};
#endif

/* WIDGETS  */ /* { left, top, fontsize, align } */
const WidgetConfig numConf        PROGMEM = {0, 150, 70, WA_CENTER};  // hangerő állítás
const WidgetConfig apNameConf     PROGMEM = {TFT_FRAMEWDT, 88, 3, WA_CENTER};  // AP mode
const WidgetConfig apName2Conf    PROGMEM = {TFT_FRAMEWDT, 120, 3, WA_CENTER}; // AP mode
const WidgetConfig apPassConf     PROGMEM = {TFT_FRAMEWDT, 173, 3, WA_CENTER}; // AP mode
const WidgetConfig apPass2Conf    PROGMEM = {TFT_FRAMEWDT, 205, 3, WA_CENTER}; // AP mode
const WidgetConfig bootWdtConf    PROGMEM = {0, 220, 1, WA_CENTER};  // Boot progress bar, középre igazítva, "align" nincs használva, mert a ProgressWidget nem használja ezt a paramétert.
#ifndef LAYOUT_F
const WidgetConfig clockConf      PROGMEM = {10, 145, 2, WA_RIGHT,};
#endif
#ifndef LAYOUT_F
const WidgetConfig dateConf       PROGMEM = { TFT_FRAMEWDT, 220, 20, WA_LEFT }; 
#endif

// Speed, width, barwidth
const ProgressConfig bootPrgConf  PROGMEM = {90, 14, 4};

//left, top, width, height, textsize1, textsize2, align
#ifndef LAYOUT_F
const NamedayWidgetConfig namedayConf    PROGMEM = { TFT_FRAMEWDT, 180, 140, 45, 18, 20, WA_LEFT};  // Módosítás új sor "nameday"
#endif

// left, top, width, height, segments, segWidth, segGap, segHeight, iconW, iconH, radius, border
#ifndef LAYOUT_F
const VolumeWidgetConfig volConf PROGMEM = {180, 288, 90, 25, 21, 2, 1, 8, 10, 14, 4, 1};
#endif

// left, top, width, height, image1, image2, image3, image4
#ifndef LAYOUT_F
const WifiWidgetConfig wifiConf PROGMEM = {440, 288, 30, 25, "/images/wifi_1_30x25.png", "/images/wifi_2_30x25.png", "/images/wifi_3_30x25.png", "/images/wifi_4_30x25.png"}; // (MB) miejsce jak u autora, rysowane słupki
#endif
const BtWidgetConfig btConf     PROGMEM = {408, 288, 30, 25};

//left, top, textsize, align, border, radius, fill, paddingX, paddingY, dimension
#ifndef LAYOUT_F
const BitrateBoxConfig bitrateConf PROGMEM = {TFT_FRAMEWDT, 145, 20, WA_CENTER, 1, 4, true, 0, 0, 64};  // (MB) większy widget bitrate
#endif

/* left, top, textsize, width, onebandwidth (width), onebandheight (height), bandsHspace (space), bandsVspace (vspace), numofbands (perheight), fadespeed, labelwidth, labelheight} */
#define VU_HAS_DUAL_CONF 1
#ifndef LAYOUT_F
const VU_WidgetConfig vuConf PROGMEM = {37, 258, 9, 300, 7, 6, 2, 30, 11, 22, 12};              // ALAP VU: két VU egymás alatt
#endif
#ifndef LAYOUT_F
const VU_WidgetConfig vuConfBidirectional PROGMEM = {45, 265, 8, 180, 7, 6, 2, 20, 9, 22, 12}; // BOOMBOX_STYLE: két VU egymás mellett
#endif

/* (MB) "!" niskiego bufora audio: biały kwadrat po prawej stronie, na środku wysokości VU-metra
   (VU: góra 258, wysokość 7+6+7 = 20, środek 268). Prawa krawędź równo z ikoną Wi-Fi (470). */
#ifndef LAYOUT_F
#define BUFWARN_SIZE 18
#define BUFWARN_LEFT (470 - BUFWARN_SIZE)
#define BUFWARN_TOP  (268 - BUFWARN_SIZE / 2)
#endif

/* (MB) LOGO STACJI (włączane przez STATION_LOGO w myoptions.h): kwadrat 64x64 na wysokości pola kodeka,
   na środku między kodekiem (koniec x=74) a zegarem (początek x≈188). Przy włączonych imieninach chowane. */
#define STATION_LOGO_CONF 1
// left, top, width, height
#ifndef LAYOUT_F
const ImageWidgetConfig stationLogoConf PROGMEM = {99, 145, 64, 64};
#endif

/* (MB) USYPIANIE: animacja gaśnięcia jak w starym telewizorze kineskopowym */
#define SLEEP_CRT_ANIM 1

/* (MB) EKRAN AKTUALIZACJI: pasek postępu zamiast samego napisu, bez dolnego paska (głośność, kanał) */
#define UPD_SCREEN 1
// left, top, width, height, textsize, align, border, radius, fill, paddingX, paddingY
const textBoxConfig updTitleConf  PROGMEM = {TFT_FRAMEWDT, 2, MAX_WIDTH, 42, 36, WA_CENTER, 0, 0, true, 0, 0};    // napis AKTUALIZACJA
const textBoxConfig updWhatConf   PROGMEM = {TFT_FRAMEWDT, 68, MAX_WIDTH, 32, 24, WA_CENTER, 0, 0, true, 0, 0};    // co jest wgrywane
const textBoxConfig updPctConf    PROGMEM = {TFT_FRAMEWDT, 166, MAX_WIDTH, 44, 36, WA_CENTER, 0, 0, true, 0, 0};   // procenty
const textBoxConfig updWarnConf   PROGMEM = {50, 244, 380, 48, 24, WA_CENTER, 2, 8, true, 0, 0};                 // ostrzeżenie w ramce
/* {{ left, top, fontsize, align }, width, height, outlined } */
const FillConfig    updBarConf    PROGMEM = {{40, 120, 0, WA_LEFT}, 400, 32, true};                               // pasek postępu


/* (MB) ================= UKLAD F (LAYOUT_F w myoptions.h) =================
   Lewy pas 160 px w kolorze logo: logo 128 (16,16), pod nim 2 pionowe slupki VU (18 px, odstep 6) i kodek.
   Prawa kolumna od x=178 do 464 (286 px): stan (Wi-Fi, siec i IP, glosnosc), numer + nazwa stacji,
   wykonawca, tytul w 2 wierszach, pogoda albo imieniny, data i zegar. Napisy bez przewijania. */
#ifdef LAYOUT_F
#define LF_COL      178
#define LF_COLW     286
#define HIDE_HEAPBAR
// nazwa stacji: zawsze czcionka 26 (wysokosc 33, srodek na wysokosci plakietki numeru);
// za dluga: po 5 s wolne przewijanie, 1 px co 40 ms
const ScrollConfig metaConf       PROGMEM = {{ 226, 48, 26, WA_LEFT }, 140, false, 238, 5000, 1, 40 };
const ScrollConfig title1Conf     PROGMEM = {{ LF_COL, 94, 26, WA_LEFT }, 140, false, LF_COLW, 0, 0, 0, 1 };
const ScrollConfig title2Conf     PROGMEM = {{ LF_COL, 130, 24, WA_LEFT }, 140, false, LF_COLW, 0, 0, 0, 2 };
// wiersz informacji (y 196): tekst pogody + ikona na prawym koncu albo imieniny; oba wlaczone = na zmiane.
// Wszystko rowno do prawej krawedzi (jak zegar).
#define LF_INFO_TOP 196
#define LF_INFO_MS  8000
const ScrollConfig weatherConf    PROGMEM = {{ LF_COL, LF_INFO_TOP + 1, 18, WA_RIGHT }, 300, false, LF_COLW - 36, 0, 0, 0, 1 };
#define LF_WICON_X  (LF_COL + LF_COLW - 30) // ikona pogody (30 px) na prawym koncu wiersza
const ScrollConfig lfDateConf     PROGMEM = {{ LF_COL, LF_INFO_TOP + 1, 18, WA_RIGHT }, 60, false, LF_COLW, 0, 0, 0, 1 }; // data (kolor daty z motywu)
const textBoxConfig ipBoxConf     PROGMEM = {208, 8, 180, 24, 16, WA_LEFT, 0, 0, true, 0, 0};
const textBoxConfig chBoxConf     PROGMEM = {LF_COL, 51, 40, 26, 16, WA_CENTER, 0, 5, true, 0, 0};
const WidgetConfig clockConf      PROGMEM = {16, 236, 2, WA_RIGHT,};
const WidgetConfig dateConf       PROGMEM = { LF_COL, 290, 16, WA_LEFT };
const NamedayWidgetConfig namedayConf    PROGMEM = { LF_COL, LF_INFO_TOP, LF_COLW, 24, 16, 18, WA_RIGHT}; // 18, a gdy sie nie miesci 16
// glosnosc w miejscu zegara (y 232-310): podpis i pasek z lewej, liczba czcionka zegara z prawej
#define LF_VOL_TOP    232
#define LF_VOL_H      78
#define LF_VOL_NUM_Y  4
#define LF_VOL_LBL_Y  16
#define LF_VOL_BAR_Y  42
#define LF_VOL_BAR_H  14
// wpisywanie numeru stacji: nazwa wybieranej stacji na cala szerokosc pod paskiem stanu (dluga: 2 wiersze mniejsza czcionka)
const ScrollConfig lfDlgConf      PROGMEM = {{ 16, 62, 26, WA_CENTER }, 140, false, 448, 0, 0, 0, 1, 20 };
const VolumeWidgetConfig volConf PROGMEM = {394, 8, 70, 24, 13, 2, 1, 10, 12, 16, 3, 0};
const WifiWidgetConfig wifiConf PROGMEM = {LF_COL, 8, 24, 24, nullptr, nullptr, nullptr, nullptr};
const BitrateBoxConfig bitrateConf PROGMEM = {144 - LF_BR_W, 262, 14, WA_RIGHT, 0, 0, false, 0, 0, 64};
#define VU_HAS_DUAL_CONF 1
// left, top, wysokosc slupka, szerokosc slupka, odstep (reszta pol nieuzywana w ukladzie F)
const VU_WidgetConfig vuConf PROGMEM = {16, 160, 9, 144, 14, 6, 2, 30, 11, 22, 12};
// dwukierunkowy w ukladzie F: jeden slupek szerokosci obu zwyklych z przerwa (14+6+14), lewy kanal od srodka w gore, prawy w dol
const VU_WidgetConfig vuConfBidirectional PROGMEM = {16, 160, 9, 144, 34, 6, 2, 30, 11, 22, 12};
#define BUFWARN_SIZE 16
#define BUFWARN_LEFT 380
#define BUFWARN_TOP  10
const ImageWidgetConfig stationLogoConf PROGMEM = {16, 16, 128, 128};
const MoveConfig clockMove     PROGMEM = {0, 176, -1};
#endif

/* STRINGS  */
const char numtxtFmt[]  PROGMEM = "%d";
const char rssiFmt[]    PROGMEM = "WiFi %ddBm";
const char iptxtFmt[]   PROGMEM = "%s";
const char voltxtFmt[]  PROGMEM = "\023\025%d%%"; //Original "\023\025%d" Módosítás "vol_step"  
const char bitrateFmt[] PROGMEM = "%d kBs";

/* MOVES  */ /* { left, top, width } */
#ifndef LAYOUT_F
const MoveConfig clockMove     PROGMEM = {0, 176, -1}; // A clock widget pozíciója, a width -1 azt jelenti, hogy a moveTo() függvényben a moveBack() logikát használjuk, vagyis visszaállítjuk az eredeti pozícióra.
#endif

// clang-format on
