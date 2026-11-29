#pragma once

#include "ui_config.h"

#if LVGL_UI_AVAILABLE
#include <lvgl.h>

namespace lvgl_ui {
bool initialize();
lv_obj_t* root();
const lv_font_t* largeFont();
const lv_font_t* smallFont();
lv_color_t color(uint16_t rgb565);
void activate(lv_obj_t* view, lv_event_cb_t eventHandler, void (*onHide)() = nullptr);
void hide();
bool active(const lv_obj_t* view = nullptr);
void encoderStep(int8_t delta);
void loop();
bool setBandLines(int lines);  // (MB) zmiana wysokości pasa rysowania (tylko przy zamkniętej liście)
void takeRenderStats(uint32_t& frames, uint32_t& avgUs, uint32_t& maxUs, bool& dma, uint32_t& flushUs, uint32_t& px, uint32_t& waitUs, uint32_t& pushUs);  // (MB) dla /cpu
void refresh();
}
#endif
