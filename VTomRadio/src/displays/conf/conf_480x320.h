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
#define bootLogoTop 30  // (MB) logo height for the larger file, higher up

/* SROLLS  */                            /* {{ left, top, fontsize, align }, buffsize, uppercase, width, scrolldelay, scrolldelta, scrolltime } */
#ifndef LAYOUT_MB
const ScrollConfig metaConf       PROGMEM = {{ TFT_FRAMEWDT, 0, 36, WA_LEFT }, 140, true, MAX_WIDTH, 5000, 1, 30 };  // (MB) test from the left, smooth: 1 px every 30 ms
#endif
#ifndef LAYOUT_MB
const ScrollConfig title1Conf     PROGMEM = {{TFT_FRAMEWDT, 55, 20, WA_LEFT}, 140, true, MAX_WIDTH, 5000, 1, 30};    // (MB) test from the left, smooth: 1 px every 30 ms
#endif
#ifndef LAYOUT_MB
const ScrollConfig title2Conf     PROGMEM = {{TFT_FRAMEWDT, 81, 20, WA_LEFT}, 140, true, MAX_WIDTH, 5000, 1, 30};    // (MB) test from the left, smooth: 1 px every 30 ms
#endif
const ScrollConfig playlistConf   PROGMEM = {{ TFT_FRAMEWDT, 146, 24, WA_LEFT }, 140, true, MAX_WIDTH, 1000, 2, 20 };  // (MB) 2 px every 20 ms (100 px/s, 50 frames/s) instead of 7 px every 60 ms
const ScrollConfig apTitleConf    PROGMEM = {{ TFT_FRAMEWDT, TFT_FRAMEWDT, 4, WA_CENTER }, 140, false, MAX_WIDTH, 0, 7, 40 };
const ScrollConfig apSettConf     PROGMEM = {{ TFT_FRAMEWDT, 320-TFT_FRAMEWDT-16, 2, WA_LEFT }, 140, false, MAX_WIDTH, 0, 5, 40 };
#ifndef LAYOUT_MB
const ScrollConfig weatherConf    PROGMEM = {{ TFT_FRAMEWDT, 107, 20, WA_CENTER }, 140, false, MAX_WIDTH, 5000, 4, 60 };  // (MB) 60 = the same speed as with the 30 m loop
#endif

/* BACKGROUNDS  */                       /* {{ left, top, fontsize, align }, width, height, outlined } */
const FillConfig   metaBGConf     PROGMEM = {{TFT_FRAMEWDT, 45, 0, WA_CENTER}, DSP_WIDTH - TFT_FRAMEWDT*2, 1, true}; // Csík rajzolása a rádióadó neve alá.
const FillConfig   metaBGConfInv  PROGMEM = {{ 0, 50, 0, WA_LEFT }, DSP_WIDTH, 2, false };
const FillConfig   volbarConf     PROGMEM = {{TFT_FRAMEWDT, DSP_HEIGHT - TFT_FRAMEWDT - 8, 0, WA_LEFT}, MAX_WIDTH, 5, true};
const FillConfig   playlBGConf    PROGMEM = {{ 0, 138, 0, WA_LEFT }, DSP_WIDTH, 36, false };
#ifndef LAYOUT_MB
const FillConfig   heapbarConf    PROGMEM = {{ TFT_FRAMEWDT, DSP_HEIGHT-2, 0, WA_LEFT }, DSP_WIDTH-20, 2, false };
#endif

// left,top, width, height, textsize, align, border, radius, fill, paddingX, paddingY
const textBoxConfig bootstrConf   PROGMEM = {60, 255, 360, 35, 20, WA_CENTER, 1, 4, true, 0, 0};  // Boot szöveg a boot oldalra, középre igazítva, kerettel és háttérrel.
#ifndef LAYOUT_MB
const textBoxConfig ipBoxConf     PROGMEM = {TFT_FRAMEWDT, 288, 150, 25, 18, WA_CENTER, 1, 4, true, 0, 0};
#endif
#ifndef LAYOUT_MB
const textBoxConfig chBoxConf     PROGMEM = {290, 288, 106, 25, 18, WA_CENTER, 1, 4, true, 0, 0};
#endif

/* WIDGETS  */ /* { left, top, fontsize, align } */
const WidgetConfig numConf        PROGMEM = {0, 150, 70, WA_CENTER};  // hangerő állítás
const WidgetConfig apNameConf     PROGMEM = {TFT_FRAMEWDT, 88, 3, WA_CENTER};  // AP mode
const WidgetConfig apName2Conf    PROGMEM = {TFT_FRAMEWDT, 120, 3, WA_CENTER}; // AP mode
const WidgetConfig apPassConf     PROGMEM = {TFT_FRAMEWDT, 173, 3, WA_CENTER}; // AP mode
const WidgetConfig apPass2Conf    PROGMEM = {TFT_FRAMEWDT, 205, 3, WA_CENTER}; // AP mode
const WidgetConfig bootWdtConf    PROGMEM = {0, 220, 1, WA_CENTER};  // Boot progress bar, középre igazítva, "align" nincs használva, mert a ProgressWidget nem használja ezt a paramétert.
#ifndef LAYOUT_MB
const WidgetConfig clockConf      PROGMEM = {10, 145, 2, WA_RIGHT,};
#endif
#ifndef LAYOUT_MB
const WidgetConfig dateConf       PROGMEM = { TFT_FRAMEWDT, 220, 20, WA_LEFT }; 
#endif

// Speed, width, barwidth
const ProgressConfig bootPrgConf  PROGMEM = {90, 14, 4};

//left, top, width, height, textsize1, textsize2, align
#ifndef LAYOUT_MB
const NamedayWidgetConfig namedayConf    PROGMEM = { TFT_FRAMEWDT, 180, 140, 45, 18, 20, WA_LEFT};  // Módosítás új sor "nameday"
#endif

// left, top, width, height, segments, segWidth, segGap, segHeight, iconW, iconH, radius, border
#ifndef LAYOUT_MB
const VolumeWidgetConfig volConf PROGMEM = {180, 288, 90, 25, 21, 2, 1, 8, 10, 14, 4, 1};
#endif

// left, top, width, height, image1, image2, image3, image4
#ifndef LAYOUT_MB
const WifiWidgetConfig wifiConf PROGMEM = {442, 288, 30, 25, "/images/wifi_1_30x25.png", "/images/wifi_2_30x25.png", "/images/wifi_3_30x25.png", "/images/wifi_4_30x25.png"}; // (MB) position as in the author's version, drawn bars
#endif
const BtWidgetConfig btConf     PROGMEM = {408, 288, 30, 25};

//left, top, textsize, align, border, radius, fill, paddingX, paddingY, dimension
#ifndef LAYOUT_MB
const BitrateBoxConfig bitrateConf PROGMEM = {TFT_FRAMEWDT, 145, 20, WA_CENTER, 1, 4, true, 0, 0, 64};  // (MB) larger bitrate widget
#endif

/* left, top, textsize, width, onebandwidth (width), onebandheight (height), bandsHspace (space), bandsVspace (vspace), numofbands (perheight), fadespeed, labelwidth, labelheight} */
#define VU_HAS_DUAL_CONF 1
#ifndef LAYOUT_MB
const VU_WidgetConfig vuConf PROGMEM = {37, 258, 9, 300, 7, 6, 2, 30, 11, 22, 12};              // ALAP VU: két VU egymás alatt
#endif
#ifndef LAYOUT_MB
const VU_WidgetConfig vuConfBidirectional PROGMEM = {45, 265, 8, 180, 7, 6, 2, 20, 9, 22, 12}; // BOOMBOX_STYLE: két VU egymás mellett
#endif

/* (MB) Low audio buffer "!": white square on the right, at the middle height of the VU meter
   (VU: top 258, height 7+6+7 = 20, middle 268). Right edge in line with the Wi-Fi icon (470). */
#ifndef LAYOUT_MB
#define BUFWARN_SIZE 18
#define BUFWARN_LEFT (470 - BUFWARN_SIZE)
#define BUFWARN_TOP  (268 - BUFWARN_SIZE / 2)
#endif

/* (MB) STATION LOGO (enabled by STATION_LOGO in myoptions.h): 64x64 square at the height of the codec field,
   centered between the codec (ends at x=74) and the clock (starts at x≈188). Hidden when namedays are on. */
#define STATION_LOGO_CONF 1
// left, top, width, height
#ifndef LAYOUT_MB
const ImageWidgetConfig stationLogoConf PROGMEM = {99, 145, 64, 64};
#endif

/* (MB) SLEEP: CRT TV style switch-off animation */
#define SLEEP_CRT_ANIM 1

/* (MB) UPDATE SCREEN: progress bar instead of just a text, no bottom bar (volume, channel) */
#define UPD_SCREEN 1
// left, top, width, height, textsize, align, border, radius, fill, paddingX, paddingY
const textBoxConfig updTitleConf  PROGMEM = {TFT_FRAMEWDT, 2, MAX_WIDTH, 42, 36, WA_CENTER, 0, 0, true, 0, 0};    // UPDATE text
const textBoxConfig updWhatConf   PROGMEM = {TFT_FRAMEWDT, 68, MAX_WIDTH, 32, 24, WA_CENTER, 0, 0, true, 0, 0};    // what is being uploaded
const textBoxConfig updPctConf    PROGMEM = {TFT_FRAMEWDT, 166, MAX_WIDTH, 44, 36, WA_CENTER, 0, 0, true, 0, 0};   // procenty
const textBoxConfig updWarnConf   PROGMEM = {50, 244, 380, 48, 24, WA_CENTER, 2, 8, true, 0, 0};                 // warning in a frame
/* {{ left, top, fontsize, align }, width, height, outlined } */
const FillConfig    updBarConf    PROGMEM = {{40, 120, 0, WA_LEFT}, 400, 32, true};                               // progress bar


/* (MB) ================= LAYOUT MB (LAYOUT_MB in myoptions.h) =================
   Left strip 160 px in the logo color: logo 128 (16,16), below it 2 vertical VU bars and the codec.
   Right column from x=178 to 464 (286 px): status (Wi-Fi, network and IP, volume), number + station name,
   artist, title in 2 rows, weather, namedays or date, and the clock. No scrolling except the station name. */
#ifdef LAYOUT_MB
#define LF_COL      178
#define LF_COLW     286
// audio buffer bar: whole bottom edge of the screen (the left strip ends 2 px higher, so it does not paint over the bar)
const FillConfig   heapbarConf    PROGMEM = {{ 0, DSP_HEIGHT-2, 0, WA_LEFT }, DSP_WIDTH, 2, false };
// station name: always font 26, full column width (the station number is on a badge in the left strip);
// too long: after 5 s slow scrolling, 1 px every 40 ms
const ScrollConfig metaConf       PROGMEM = {{ LF_COL, 48, 26, WA_LEFT }, 140, false, LF_COLW, 5000, 1, 40 };
const ScrollConfig title1Conf     PROGMEM = {{ LF_COL, 94, 26, WA_LEFT }, 140, false, LF_COLW, 0, 0, 0, 1 };
const ScrollConfig title2Conf     PROGMEM = {{ LF_COL, 130, 24, WA_LEFT }, 140, false, LF_COLW, 0, 0, 0, 2 };
// info row (y 196): weather text + icon at the right end, namedays or date; several enabled = rotating.
// Everything aligned to the right edge (like the clock).
#define LF_INFO_TOP 196
#define LF_INFO_MS  8000
const ScrollConfig weatherConf    PROGMEM = {{ LF_COL, LF_INFO_TOP + 1, 18, WA_RIGHT }, 300, false, LF_COLW - 36, 0, 0, 0, 1 };
#define LF_WICON_X  (LF_COL + LF_COLW - 30) // weather icon (30 px) at the right end of the row
const ScrollConfig lfDateConf     PROGMEM = {{ LF_COL, LF_INFO_TOP + 1, 18, WA_RIGHT }, 60, false, LF_COLW, 0, 0, 0, 1 }; // date (date color from the theme)
const textBoxConfig ipBoxConf     PROGMEM = {208, 8, 180, 24, 16, WA_LEFT, 0, 0, true, 0, 0};
const WidgetConfig clockConf      PROGMEM = {16, 236, 2, WA_RIGHT,};
const WidgetConfig dateConf       PROGMEM = { LF_COL, 290, 16, WA_LEFT };
const NamedayWidgetConfig namedayConf    PROGMEM = { LF_COL, LF_INFO_TOP, LF_COLW, 24, 16, 18, WA_RIGHT}; // 18, or 16 when it does not fit
// volume in place of the clock (y 232-310): label and bar on the left, number in the clock font on the right
#define LF_VOL_TOP    232
#define LF_VOL_H      78
#define LF_VOL_NUM_Y  4
#define LF_VOL_LBL_Y  16
#define LF_VOL_BAR_Y  42
#define LF_VOL_BAR_H  14
// station number entry: name of the selected station across the full width under the status bar (long: 2 rows, smaller font)
const ScrollConfig lfDlgConf      PROGMEM = {{ 16, 62, 26, WA_CENTER }, 140, false, 448, 0, 0, 0, 1, 20 };
const VolumeWidgetConfig volConf PROGMEM = {394, 8, 70, 24, 13, 2, 1, 10, 12, 16, 3, 0};
const WifiWidgetConfig wifiConf PROGMEM = {LF_COL, 8, 24, 24, nullptr, nullptr, nullptr, nullptr};
const BitrateBoxConfig bitrateConf PROGMEM = {144 - LF_BR_W, 262, 14, WA_RIGHT, 0, 0, false, 0, 0, 64};
#define VU_HAS_DUAL_CONF 1
// left, top, bar height, bar width, gap (other fields unused in layout MB)
const VU_WidgetConfig vuConf PROGMEM = {16, 160, 9, 144, 14, 6, 2, 30, 11, 22, 12};
// bidirectional in layout MB: one bar as wide as both normal ones with the gap (14+6+14), left channel from the center up, right down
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
#ifndef LAYOUT_MB
const MoveConfig clockMove     PROGMEM = {0, 176, -1}; // A clock widget pozíciója, a width -1 azt jelenti, hogy a moveTo() függvényben a moveBack() logikát használjuk, vagyis visszaállítjuk az eredeti pozícióra.
#endif

// clang-format on
