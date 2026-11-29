#pragma once

#include "../core/options.h"

// (MB) Takt LVGL (rysowanie i odczyt enkodera) w ms; autor: 33 ms.
// (MB) Wysokość pasa rysowania przy dwóch buforach DMA (2 x 480 x 16 x 2 B = 30 KB RAM).
#ifndef LVGL_DMA_LINES
#    define LVGL_DMA_LINES 16
#endif
#ifndef LVGL_UI_PERIOD_MS
#    define LVGL_UI_PERIOD_MS 10
#endif

#if DSP_MODEL == DSP_ST7796 || DSP_MODEL == DSP_ILI9488 || DSP_MODEL == DSP_ILI9486 || DSP_MODEL == DSP_ILI9341 || DSP_MODEL == DSP_ST7789
#define LVGL_UI_AVAILABLE 1
#else
#define LVGL_UI_AVAILABLE 0
#endif

#if LVGL_UI_AVAILABLE && defined(USE_BLUETOOTH)
#define LVGL_BT_UI_AVAILABLE 1
#else
#define LVGL_BT_UI_AVAILABLE 0
#endif
