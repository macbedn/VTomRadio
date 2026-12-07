#pragma once

#include "../core/options.h"

// (MB) Draw band height with two DMA buffers (2 x 480 x 30 x 2 B = 56 KB RAM).
// Station list measurement (80 MHz): 16 lines 65 ms, 28 lines 65 ms, 30 lines 45 ms per frame. Test: /cpu?lines=N, /cpu?bench=40.
#ifndef LVGL_DMA_LINES
#    define LVGL_DMA_LINES 30
#endif
// (MB) Takt LVGL (rysowanie i odczyt enkodera) w ms; autor: 33 ms.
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
