#include "ui_runtime.h"
#if LVGL_UI_AVAILABLE
#include "vlw_font.h"
#include <esp_heap_caps.h>
#include "../core/config.h"
#include "../core/fonts.h"
#include "../displays/display_select.h"
#include "../pluginsManager/pluginsManager.h"
#include "../plugins/backlight/backlight.h"

namespace lvgl_ui {
namespace {
lv_display_t* lvDisplay = nullptr;
lv_indev_t* encoder = nullptr;
lv_indev_t* pointer = nullptr;
lv_group_t* group = nullptr;
lv_obj_t* screen = nullptr;
lv_obj_t* activeView = nullptr;
lv_event_cb_t activeHandler = nullptr;
void (*hideHandler)() = nullptr;
VlwFont large;
VlwFont small;
uint16_t* drawBuffer = nullptr;
uint16_t* drawBuffer2 = nullptr;  // (MB) second buffer for DMA transfer
portMUX_TYPE inputMux = portMUX_INITIALIZER_UNLOCKED;
int16_t pendingEncoder = 0;
bool pointerWasTouched = false;
bool pointerConsumed = false;
bool pointerIgnoreUntilReleased = false;
uint32_t pointerLastTouch = 0;
lv_point_t pointerLastPoint = {};

// (MB) Drawing measurement (page /cpu): counted since the last reading.
volatile uint32_t statFrames = 0, statRenderUs = 0, statRenderMaxUs = 0, statFlushes = 0, statFlushUs = 0, statPx = 0, statWaitUs = 0, statPushUs = 0;
bool dmaBuffers = false;  // (MB) two buffers in internal RAM + DMA transfer

void flush(lv_display_t* display, const lv_area_t* area, uint8_t* pixels) {
    statFlushes = statFlushes + 1;
    const uint32_t f0 = micros();
    const int32_t w = lv_area_get_width(area), h = lv_area_get_height(area);
    statPx = statPx + (uint32_t)(w * h);
    if (dmaBuffers) {
        // (MB) LVGL draws directly in the display byte order (RGB565_SWAPPED), so
        // only the background transfer (DMA). Meanwhile LVGL draws the next band into the second buffer.
        // Before using the bus we wait for the previous transfer to finish.
        const uint32_t w0 = micros();
        dsp.waitDMA();
        statWaitUs = statWaitUs + (micros() - w0);
        const uint32_t p0 = micros();
        dsp.pushImageDMA(area->x1, area->y1, w, h, reinterpret_cast<const lgfx::swap565_t*>(pixels));
        statPushUs = statPushUs + (micros() - p0);
        statFlushUs = statFlushUs + (micros() - f0);
        lv_display_flush_ready(display);
        return;
    }
    bool oldSwap = dsp.getSwapBytes();
    dsp.setSwapBytes(true);
    dsp.pushImage(area->x1, area->y1, w, h, reinterpret_cast<const uint16_t*>(pixels));
    dsp.setSwapBytes(oldSwap);
    statFlushUs = statFlushUs + (micros() - f0);
    lv_display_flush_ready(display);
}

uint32_t ticks() { return millis(); }

void readEncoder(lv_indev_t*, lv_indev_data_t* data) {
    portENTER_CRITICAL(&inputMux);
    data->enc_diff = pendingEncoder;
    pendingEncoder = 0;
    portEXIT_CRITICAL(&inputMux);
    data->state = LV_INDEV_STATE_RELEASED;
}

void readPointer(lv_indev_t*, lv_indev_data_t* data) {
#if (TS_MODEL != TS_MODEL_UNDEFINED) && (DSP_MODEL != DSP_DUMMY)
    uint16_t x, y;
    bool touched = dsp.getTouch(&x, &y);
    if (pointerIgnoreUntilReleased) {
        if (!touched) pointerIgnoreUntilReleased = false;
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }
    if (touched) {
        if (!pointerWasTouched) {
            pointerConsumed = false;
#    if BRIGHTNESS_PIN != 255
            if (config.store.fadeEnabled && backlightPlugin.isFadeControl()) pointerConsumed = true;
#    endif
            if (!pointerConsumed) pm.on_user_activity(pointerConsumed);
        }
        pointerWasTouched = true;
        pointerLastTouch = millis();
        if (pointerConsumed) {
            data->state = LV_INDEV_STATE_RELEASED;
            return;
        }
        if (config.store.xTouchMirroring) x = dsp.width() - 1 - x;
        if (config.store.yTouchMirroring) y = dsp.height() - 1 - y;
        data->point.x = x;
        data->point.y = y;
        pointerLastPoint = data->point;
        data->state = LV_INDEV_STATE_PRESSED;
        return;
    }
    if (pointerWasTouched && millis() - pointerLastTouch < 120) {
        if (!pointerConsumed) {
            data->point = pointerLastPoint;
            data->state = LV_INDEV_STATE_PRESSED;
        } else {
            data->state = LV_INDEV_STATE_RELEASED;
        }
        return;
    }
    pointerWasTouched = false;
#endif
    data->state = LV_INDEV_STATE_RELEASED;
}

void screenEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_FOCUSED && group) {
        lv_group_set_editing(group, true);
        return;
    }
    if (activeHandler) activeHandler(event);
}
}

bool initialize() {
    static bool attempted = false;
    if (lvDisplay) return true;
    if (attempted) return false;
    attempted = true;
    lv_init();
    lv_tick_set_cb(ticks);
    if (!large.init(dsp.width() >= 400 ? font_vlw_24 : font_vlw_18) ||
        !small.init(dsp.width() >= 400 ? font_vlw_16 : font_vlw_12)) {
        Serial.println("[LVGL] Font initialization failed");
        large.clear();
        small.clear();
        return false;
    }
#if LVGL_DMA_LINES > 0
    // (MB) Two buffers in fast internal RAM (DMA). No room: as in the author's version (one in PSRAM).
    const size_t dmaBytes = dsp.width() * LVGL_DMA_LINES * sizeof(uint16_t);
    drawBuffer = static_cast<uint16_t*>(heap_caps_malloc(dmaBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    drawBuffer2 = drawBuffer ? static_cast<uint16_t*>(heap_caps_malloc(dmaBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)) : nullptr;
    if (drawBuffer && drawBuffer2) {
        dmaBuffers = true;
    } else {
        if (drawBuffer) heap_caps_free(drawBuffer);
        drawBuffer = nullptr;
        drawBuffer2 = nullptr;
        Serial.println("[LVGL] No internal RAM for DMA buffers, using PSRAM");
    }
    if (!drawBuffer)
#endif
    drawBuffer = static_cast<uint16_t*>(lv_malloc(dsp.width() * 24 * sizeof(uint16_t)));
    if (!drawBuffer) {
        Serial.println("[LVGL] Unable to allocate display buffer");
        large.clear();
        small.clear();
        return false;
    }
    lvDisplay = lv_display_create(dsp.width(), dsp.height());
    if (!lvDisplay) {
        Serial.println("[LVGL] Unable to create display");
        lv_free(drawBuffer);
        drawBuffer = nullptr;
        large.clear();
        small.clear();
        return false;
    }
    lv_display_set_color_format(lvDisplay, LV_COLOR_FORMAT_RGB565);
#if LVGL_DMA_LINES > 0
    if (dmaBuffers) {
        lv_display_set_color_format(lvDisplay, LV_COLOR_FORMAT_RGB565_SWAPPED);  // (MB) no byte swapping
        lv_display_set_buffers(lvDisplay, drawBuffer, drawBuffer2, dsp.width() * LVGL_DMA_LINES * sizeof(uint16_t), LV_DISPLAY_RENDER_MODE_PARTIAL);
    }
    else
#endif
    lv_display_set_buffers(lvDisplay, drawBuffer, nullptr, dsp.width() * 24 * sizeof(uint16_t), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(lvDisplay, flush);
#ifdef LVGL_UI_PERIOD_MS
    lv_timer_set_period(lv_display_get_refr_timer(lvDisplay), LVGL_UI_PERIOD_MS);  // (MB) shorter drawing period
#endif
    screen = lv_screen_active();
    lv_obj_remove_style_all(screen);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen, false);
    lv_obj_set_clickable(screen, true);
    lv_obj_add_event_cb(screen, screenEvent, LV_EVENT_ALL, nullptr);
    group = lv_group_create();
    encoder = lv_indev_create();
    pointer = lv_indev_create();
    if (!group || !encoder || !pointer) {
        Serial.println("[LVGL] Unable to create input devices");
        if (pointer) lv_indev_delete(pointer);
        if (encoder) lv_indev_delete(encoder);
        if (group) lv_group_delete(group);
        lv_display_delete(lvDisplay);
        lvDisplay = nullptr;
        screen = nullptr;
        lv_free(drawBuffer);
        drawBuffer = nullptr;
        large.clear();
        small.clear();
        return false;
    }
    lv_group_add_obj(group, screen);
    lv_group_focus_obj(screen);
    lv_group_set_editing(group, true);
    lv_indev_set_type(encoder, LV_INDEV_TYPE_ENCODER);
    lv_indev_set_read_cb(encoder, readEncoder);
#ifdef LVGL_UI_PERIOD_MS
    lv_timer_set_period(lv_indev_get_read_timer(encoder), LVGL_UI_PERIOD_MS);  // (MB) shorter encoder reading period (menu)
#endif
    lv_indev_set_group(encoder, group);
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(pointer, readPointer);
    return true;
}

lv_obj_t* root() { return screen; }
const lv_font_t* largeFont() { return large.font(); }
const lv_font_t* smallFont() { return small.font(); }

lv_color_t color(uint16_t rgb565) {
    return lv_color_make(((rgb565 >> 11) & 31) * 255 / 31,
                         ((rgb565 >> 5) & 63) * 255 / 63,
                         (rgb565 & 31) * 255 / 31);
}

void activate(lv_obj_t* view, lv_event_cb_t eventHandler, void (*onHide)()) {
    if (active()) hide();
    pointerWasTouched = false;
    pointerConsumed = false;
    pointerIgnoreUntilReleased = true;
    lv_indev_reset(pointer, nullptr);
    lv_group_set_editing(group, true);
    activeHandler = eventHandler;
    hideHandler = onHide;
    lv_obj_set_hidden(view, false);
    lv_obj_set_style_bg_color(screen, color(config.theme.background), 0);
    portENTER_CRITICAL(&inputMux);
    pendingEncoder = 0;
    activeView = view;
    portEXIT_CRITICAL(&inputMux);
}

void hide() {
    portENTER_CRITICAL(&inputMux);
    lv_obj_t* previous = activeView;
    activeView = nullptr;
    pendingEncoder = 0;
    portEXIT_CRITICAL(&inputMux);
    activeHandler = nullptr;
    if (hideHandler) hideHandler();
    hideHandler = nullptr;
    if (previous) lv_obj_set_hidden(previous, true);
}

bool active(const lv_obj_t* view) {
    portENTER_CRITICAL(&inputMux);
    bool result = activeView && (!view || activeView == view);
    portEXIT_CRITICAL(&inputMux);
    return result;
}

void encoderStep(int8_t delta) {
    portENTER_CRITICAL(&inputMux);
    if (activeView) {
        int value = pendingEncoder + delta;
        if (value > 100) value = 100;
        if (value < -100) value = -100;
        pendingEncoder = value;
    }
    portEXIT_CRITICAL(&inputMux);
}

void loop() {
    if (!active()) return;
    const uint32_t flushesBefore = statFlushes;
    const uint32_t t0 = micros();
    if (dmaBuffers) dsp.startWrite();  // (MB) one transaction for the whole frame: DMA in the background
    lv_timer_handler();
    const uint32_t e0 = micros();
    if (dmaBuffers) dsp.endWrite();    // waits for the last transfer to finish
    statFlushUs = statFlushUs + (micros() - e0);
    statWaitUs = statWaitUs + (micros() - e0);
    if (statFlushes != flushesBefore) {  // (MB) something was drawn: count a frame
        const uint32_t us = micros() - t0;
        statFrames = statFrames + 1;
        statRenderUs = statRenderUs + us;
        if (us > statRenderMaxUs) statRenderMaxUs = us;
    }
}

bool setBandLines(int lines) {
#if LVGL_DMA_LINES > 0
    if (!lvDisplay || active() || !dmaBuffers || lines < 4 || lines > 160) return false;
    const size_t bytes = dsp.width() * lines * sizeof(uint16_t);
    heap_caps_free(drawBuffer);
    heap_caps_free(drawBuffer2);
    drawBuffer = static_cast<uint16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
    drawBuffer2 = drawBuffer ? static_cast<uint16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)) : nullptr;
    bool ok = drawBuffer && drawBuffer2;
    if (!ok) {  // back to the default height
        if (drawBuffer) heap_caps_free(drawBuffer);
        const size_t def = dsp.width() * LVGL_DMA_LINES * sizeof(uint16_t);
        drawBuffer = static_cast<uint16_t*>(heap_caps_malloc(def, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        drawBuffer2 = static_cast<uint16_t*>(heap_caps_malloc(def, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        lv_display_set_buffers(lvDisplay, drawBuffer, drawBuffer2, def, LV_DISPLAY_RENDER_MODE_PARTIAL);
        return false;
    }
    lv_display_set_buffers(lvDisplay, drawBuffer, drawBuffer2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    return true;
#else
    (void)lines;
    return false;
#endif
}

void takeRenderStats(uint32_t& frames, uint32_t& avgUs, uint32_t& maxUs, bool& dma, uint32_t& flushUs, uint32_t& px, uint32_t& waitUs, uint32_t& pushUs) {
    frames = statFrames;
    avgUs = frames ? statRenderUs / frames : 0;
    maxUs = statRenderMaxUs;
    dma = dmaBuffers;
    flushUs = frames ? statFlushUs / frames : 0;
    px = frames ? statPx / frames : 0;
    waitUs = frames ? statWaitUs / frames : 0;
    pushUs = frames ? statPushUs / frames : 0;
    statFrames = statRenderUs = statRenderMaxUs = statFlushUs = statPx = statWaitUs = statPushUs = 0;
}

void refresh() {
    lv_obj_invalidate(screen);
    lv_refr_now(lvDisplay);
}
}
#endif
