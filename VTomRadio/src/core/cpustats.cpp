// (MB) ESP32 core load measurement: page http://<radio IP>/cpu
// Enabled by #define CPU_STATS in myoptions.h.
// The radio measures by itself every 2 s in the background, the page shows the last result.
#include "options.h"
#ifdef STATION_LOGO
#    include "stationlogo.h"
#endif
#ifdef CPU_STATS
#    include "Arduino.h"
#    include "cpustats.h"
#    include <freertos/FreeRTOS.h>
#    include <freertos/task.h>
#    include <esp_heap_caps.h>
#    include <esp_system.h>
#    include <esp_timer.h>
#    include <esp_sntp.h>
#    include "player.h"
#    include "config.h"
#    include "../ui_lvgl/ui_runtime.h"  // (MB) list drawing time

const char* getFormat(BitrateFormat _format); // (MB) z netserver.cpp
extern volatile uint32_t g_stallRestarts, g_stallLastUptimeS; // (MB) z timekeeper.cpp
extern bool g_bufWarnShown; // (MB) stan "!" z display.cpp
extern volatile int g_benchSteps; // (MB) list smoothness test
extern volatile uint32_t g_audioUnderruns; // (MB) audio dropouts from Audio.cpp

namespace {
    constexpr int MAX_TASKS = 48;
    struct PrevEntry {
        TaskHandle_t handle;
        uint32_t     counter;
    };
    PrevEntry prev[MAX_TASKS];
    int       prevCount = 0;
    uint32_t  prevTotal = 0;
    bool      havePrev = false;

    uint32_t findPrev(TaskHandle_t h, bool& found) {
        for (int i = 0; i < prevCount; i++) {
            if (prev[i].handle == h) {
                found = true;
                return prev[i].counter;
            }
        }
        found = false;
        return 0;
    }

    String            lastReport = "Pomiar jeszcze trwa, odswiez za 2 sekundy.\n";
    SemaphoreHandle_t reportMutex = nullptr;

    // (MB) audio buffer: samples every 50 ms, statistics for each 2 s window
    // and the lowest level since the page was last opened (so drops between readings are not missed)
    uint32_t           bufMin = UINT32_MAX, bufMax = 0, bufZero = 0;
    uint64_t           bufSum = 0;
    uint32_t           bufCnt = 0;
    volatile uint32_t  bufMinSinceRead = UINT32_MAX;
    constexpr uint32_t BUF_DISPLAY_FULL = 300000; // the radio treats this as 100% on the screen and for "!"

    // (MB) audio dropouts (I2S output without data): only during playback and with a non-empty input buffer
    // (station changes and connecting do not count)
    uint32_t          udPrev = 0, udTotal = 0, udWin = 0, udLastMs = 0;
    volatile uint32_t udSinceRead = 0;
    void              sampleUnderruns() {
        const uint32_t u = g_audioUnderruns;
        const uint32_t d = u - udPrev;
        udPrev = u;
        if (d && player.isRunning() && player.inBufferFilled() > 0) {
            udTotal += d;
            udWin += d;
            udSinceRead += d;
            udLastMs = millis();
        }
    }

    void sampleBuffer() {
        sampleUnderruns();
        if (!player.isRunning()) return;
        uint32_t f = player.inBufferFilled();
        if (f < bufMin) bufMin = f;
        if (f > bufMax) bufMax = f;
        if (f == 0) bufZero++;
        bufSum += f;
        bufCnt++;
        if (f < bufMinSinceRead) bufMinSinceRead = f;
    }

    void appendBuffer(String& out) {
        out += g_bufWarnShown ? "\nWykrzyknik \"!\" na ekranie: SWIECI\n" : "\nWykrzyknik \"!\" na ekranie: nie\n";
        char     line[160];
        snprintf(line, sizeof(line), "Przerwy dzwieku (wyjscie bez danych) w czasie grania: w oknie 2 s %u, od startu %u, ostatnia %ld s temu\n",
                 (unsigned)udWin, (unsigned)udTotal, udLastMs ? (long)((millis() - udLastMs) / 1000) : -1L);
        out += line;
        udWin = 0;
        uint32_t size = player.getInBufferSize();
        if (size == 0) size = 1;
        if (bufCnt == 0) {
            out += "\nBufor audio: brak danych (nic nie gra)\n";
        } else {
            uint32_t avg = bufSum / bufCnt;
            snprintf(line, sizeof(line), "\nBufor audio (rozmiar %u KB, ekran liczy 100%% = %u KB):\n", (unsigned)(size / 1024),
                     (unsigned)(BUF_DISPLAY_FULL / 1024));
            out += line;
            snprintf(line, sizeof(line), "  w oknie 2 s: min %u KB, sr %u KB, max %u KB\n", (unsigned)(bufMin / 1024), (unsigned)(avg / 1024),
                     (unsigned)(bufMax / 1024));
            out += line;
            snprintf(line, sizeof(line), "  min = %.0f %% prawdziwego bufora, %.0f %% wg ekranu; probek pustych: %u\n", bufMin * 100.0f / size,
                     bufMin * 100.0f / BUF_DISPLAY_FULL, (unsigned)bufZero);
            out += line;
            // line for automatic analysis
            snprintf(line, sizeof(line), "BUF min=%u avg=%u max=%u size=%u zero=%u n=%u\n", (unsigned)bufMin, (unsigned)avg, (unsigned)bufMax,
                     (unsigned)size, (unsigned)bufZero, (unsigned)bufCnt);
            out += line;
        }
        bufMin = UINT32_MAX;
        bufMax = 0;
        bufZero = 0;
        bufSum = 0;
        bufCnt = 0;
    }

    String buildReport() {
        static TaskStatus_t tasks[MAX_TASKS];
        uint32_t            total = 0;
        UBaseType_t         n = uxTaskGetSystemState(tasks, MAX_TASKS, &total);

        String out;
        out.reserve(2048);
        char line[96];

        if (!havePrev) {
            out += "Pierwszy pomiar zapamietany, odswiez za 2 sekundy.\n";
        } else {
            uint32_t dt = total - prevTotal; // microseconds since the previous refresh
            if (dt == 0) dt = 1;

            // core idle time = time of the IDLE0 / IDLE1 tasks
            uint32_t idle[2] = {0, 0};
            for (UBaseType_t i = 0; i < n; i++) {
                bool     f;
                uint32_t p = findPrev(tasks[i].xHandle, f);
                if (!f) continue;
                if (strcmp(tasks[i].pcTaskName, "IDLE0") == 0) idle[0] = tasks[i].ulRunTimeCounter - p;
                if (strcmp(tasks[i].pcTaskName, "IDLE1") == 0) idle[1] = tasks[i].ulRunTimeCounter - p;
            }
            snprintf(line, sizeof(line), "Okres pomiaru: %.1f s\n\n", dt / 1000000.0f);
            out += line;
            for (int c = 0; c < 2; c++) {
                float busy = 100.0f - (idle[c] * 100.0f / dt);
                if (busy < 0) busy = 0;
                snprintf(line, sizeof(line), "Rdzen %d: %5.1f %% zajety\n", c, busy);
                out += line;
            }
            out += "\nZadanie            rdzen  % jednego rdzenia\n";
            out += "-------------------------------------------\n";
            // busiest first
            bool used[MAX_TASKS] = {false};
            for (UBaseType_t k = 0; k < n; k++) {
                int      best = -1;
                uint32_t bestD = 0;
                for (UBaseType_t i = 0; i < n; i++) {
                    if (used[i]) continue;
                    bool     f;
                    uint32_t p = findPrev(tasks[i].xHandle, f);
                    uint32_t d = f ? tasks[i].ulRunTimeCounter - p : 0;
                    if (best < 0 || d > bestD) {
                        best = i;
                        bestD = d;
                    }
                }
                if (best < 0) break;
                used[best] = true;
                float pct = bestD * 100.0f / dt;
                if (pct < 0.05f) continue; // skip tasks with almost no work
                int core = tasks[best].xCoreID;
                snprintf(line, sizeof(line), "%-18s %5s  %5.1f\n", tasks[best].pcTaskName,
                         (core == 0 || core == 1) ? (core == 0 ? "0" : "1") : "oba", pct);
                out += line;
            }
        }

        appendBuffer(out);
        snprintf(line, sizeof(line), "\nWolna RAM: %u B (najmniej od startu: %u B)\n",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
        out += line;
        // largest contiguous block: an encrypted (TLS) connection needs blocks of about 16 KB
        snprintf(line, sizeof(line), "Najwiekszy wolny blok RAM: %u B\n", (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        out += line;
        snprintf(line, sizeof(line), "Wolna PSRAM: %u B\n", (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        out += line;
        out += "Zapas stosu (B):";
        for (UBaseType_t i = 0; i < n; i++) {
            const char* tn = tasks[i].pcTaskName;
            if (!strcmp(tn, "slogo") || !strcmp(tn, "async_tcp") || !strcmp(tn, "PeriodicTask") || !strcmp(tn, "loopTask") || !strcmp(tn, "DspTask")) {
                snprintf(line, sizeof(line), " %s=%u", tn, (unsigned)tasks[i].usStackHighWaterMark);
                out += line;
            }
        }
        out += "\n";
#    ifdef STATION_LOGO
        stationLogo.writeRankingText(out);
#    endif

        // remember the state for the next refresh
        prevCount = 0;
        for (UBaseType_t i = 0; i < n && prevCount < MAX_TASKS; i++) {
            prev[prevCount].handle = tasks[i].xHandle;
            prev[prevCount].counter = tasks[i].ulRunTimeCounter;
            prevCount++;
        }
        prevTotal = total;
        havePrev = true;
        return out;
    }

    // (MB) Clock drift against NTP. On each sync the system sets the clock
    // in time from the server. We compare NTP time with the esp_timer counter (same crystal):
    // the change of the difference between successive syncs = how far the clock drifted (correction).
    // Plus = the clock was late, minus = early.
    portMUX_TYPE ntpMux = portMUX_INITIALIZER_UNLOCKED;
    uint32_t     ntpSyncs = 0;
    int64_t      ntpPrevOffUs = 0;   // NTP time minus esp_timer at the previous sync
    int64_t      ntpPrevMonoUs = 0;  // esp_timer at the previous sync
    int64_t      ntpLastCorrUs = 0, ntpLastIntUs = 0;
    int64_t      ntpMaxCorrUs = 0;   // largest (by magnitude) correction
    int64_t      ntpSumCorrUs = 0, ntpSumIntUs = 0;

    void onTimeSync(struct timeval* tv) {
        int64_t mono = esp_timer_get_time();
        int64_t off = (int64_t)tv->tv_sec * 1000000LL + tv->tv_usec - mono;
        portENTER_CRITICAL(&ntpMux);
        if (ntpSyncs > 0) {
            ntpLastCorrUs = off - ntpPrevOffUs;
            ntpLastIntUs = mono - ntpPrevMonoUs;
            int64_t a = ntpLastCorrUs < 0 ? -ntpLastCorrUs : ntpLastCorrUs;
            int64_t m = ntpMaxCorrUs < 0 ? -ntpMaxCorrUs : ntpMaxCorrUs;
            if (a > m) ntpMaxCorrUs = ntpLastCorrUs;
            ntpSumCorrUs += ntpLastCorrUs;
            ntpSumIntUs += ntpLastIntUs;
        }
        ntpPrevOffUs = off;
        ntpPrevMonoUs = mono;
        ntpSyncs++;
        portEXIT_CRITICAL(&ntpMux);
    }

    // registered right at program start (before configTime and Wi-Fi), so the first sync is not missed
    struct NtpHookInit {
        NtpHookInit() { sntp_set_time_sync_notification_cb(onTimeSync); }
    } ntpHookInit;

    String hms(int64_t us) {
        uint32_t s = (uint32_t)(us / 1000000LL);
        char     b[24];
        snprintf(b, sizeof(b), "%u:%02u:%02u", (unsigned)(s / 3600), (unsigned)(s / 60 % 60), (unsigned)(s % 60));
        return String(b);
    }

    String ntpLine() {
        portENTER_CRITICAL(&ntpMux);
        uint32_t syncs = ntpSyncs;
        int64_t  prevMono = ntpPrevMonoUs, lastCorr = ntpLastCorrUs, lastInt = ntpLastIntUs;
        int64_t  maxCorr = ntpMaxCorrUs, sumCorr = ntpSumCorrUs, sumInt = ntpSumIntUs;
        portEXIT_CRITICAL(&ntpMux);

        if (syncs == 0) return "Zegar (NTP): jeszcze bez synchronizacji\n\n";
        String out = "Zegar (NTP): synchronizacji " + String(syncs) + ", ostatnia " + hms(esp_timer_get_time() - prevMono) + " temu\n";
        if (syncs < 2) return out + "  korekta policzy sie przy nastepnej synchronizacji (system robi ja co ok. 3 h)\n\n";
        char line[160];
        snprintf(line, sizeof(line), "  ostatnia korekta: %+.0f ms po %s (%+.1f ppm); plus = zegar sie spoznial\n", lastCorr / 1000.0,
                 hms(lastInt).c_str(), lastInt > 0 ? lastCorr * 1e6 / lastInt : 0.0);
        out += line;
        double ppm = sumInt > 0 ? sumCorr * 1e6 / sumInt : 0.0;
        snprintf(line, sizeof(line), "  najwieksza korekta: %+.0f ms; srednio od startu: %+.1f ppm (ok. %+.2f s na dobe)\n\n", maxCorr / 1000.0, ppm,
                 ppm * 86400e-6);
        return out + line;
    }

    void statsTask(void*) {
        uint32_t last = millis();
        while (true) {
            sampleBuffer();
            if (millis() - last >= 2000) {
                last = millis();
                String r = buildReport();
                xSemaphoreTake(reportMutex, portMAX_DELAY);
                lastReport = r;
                xSemaphoreGive(reportMutex);
            }
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }

    // (MB) Uptime and the reason of the last restart.
    const char* resetReasonText(esp_reset_reason_t r) {
        switch (r) {
            case ESP_RST_POWERON: return "wlaczenie zasilania";
            case ESP_RST_EXT: return "przycisk RESET / pin EN";
            case ESP_RST_SW: return "restart programowy (np. po wgraniu albo z panelu)";
            case ESP_RST_PANIC: return "BLAD PROGRAMU (panic / wyjatek)";
            case ESP_RST_INT_WDT: return "BLAD: watchdog przerwan";
            case ESP_RST_TASK_WDT: return "BLAD: watchdog zadan (zawieszenie)";
            case ESP_RST_WDT: return "BLAD: inny watchdog";
            case ESP_RST_DEEPSLEEP: return "wybudzenie z glebokiego uspienia";
            case ESP_RST_BROWNOUT: return "SPADEK NAPIECIA (brownout)";
            case ESP_RST_SDIO: return "SDIO";
            case ESP_RST_USB: return "USB";
            case ESP_RST_JTAG: return "JTAG";
            case ESP_RST_EFUSE: return "blad eFuse";
            case ESP_RST_PWR_GLITCH: return "zaklocenie zasilania";
            case ESP_RST_CPU_LOCKUP: return "BLAD: zablokowany procesor";
            default: return "nieznana";
        }
    }

    String uptimeLine() {
        uint32_t s = (uint32_t)(esp_timer_get_time() / 1000000ULL);
        esp_reset_reason_t rr = esp_reset_reason();
        char line[200];
        snprintf(line, sizeof(line), "Czas pracy: %u d %02u:%02u:%02u\nPrzyczyna ostatniego restartu: %s (kod %d)\n",
                 (unsigned)(s / 86400), (unsigned)(s / 3600 % 24), (unsigned)(s / 60 % 60), (unsigned)(s % 60),
                 resetReasonText(rr), (int)rr);
        String out(line);
        // (MB) what is playing now: station number, name, codec, bitrate
        snprintf(line, sizeof(line), "Stacja: %u %.60s | %s %d kbit/s | %s\n\n", (unsigned)config.lastStation(), config.station.name,
                 getFormat(config.configFmt), config.station.bitrate, player.isRunning() ? "gra" : "STOP");
        out += line;
        // (MB) "Stream stall watchdog" triggers (empty buffer for 12 s -> station restarted)
        if (g_stallRestarts) {
            uint32_t ls = g_stallLastUptimeS;
            snprintf(line, sizeof(line), "Stall watchdog: wlaczal stacje od nowa %u razy, ostatnio przy czasie pracy %u d %02u:%02u:%02u\n\n",
                     (unsigned)g_stallRestarts, (unsigned)(ls / 86400), (unsigned)(ls / 3600 % 24), (unsigned)(ls / 60 % 60), (unsigned)(ls % 60));
        } else {
            snprintf(line, sizeof(line), "Stall watchdog: ani razu od startu (%s)\n\n", config.store.stallWatchdog ? "wlaczony" : "WYLACZONY");
        }
        out.remove(out.length() - 1);  // one empty line at the end of the block
        return out + line;
    }

    void handleCpu(AsyncWebServerRequest* request) {
#    if LVGL_UI_AVAILABLE
        // (MB) /cpu?lines=N: LVGL draw band height; /cpu?bench=N: standalone list test (N steps)
        if (request->hasParam("lines")) {
            int n = request->getParam("lines")->value().toInt();
            bool ok = lvgl_ui::setBandLines(n);
            request->send(200, "text/plain; charset=utf-8", ok ? "OK\n" : "NIE (lista otwarta albo brak RAM)\n");
            return;
        }
        if (request->hasParam("bench")) {
            int n = request->getParam("bench")->value().toInt();
            g_benchSteps = n > 0 && n < 500 ? n : 40;
            request->send(200, "text/plain; charset=utf-8", "TEST START\n");
            return;
        }
#    endif
        xSemaphoreTake(reportMutex, portMAX_DELAY);
        String r = uptimeLine() + ntpLine() + lastReport;
        xSemaphoreGive(reportMutex);
        uint32_t m = bufMinSinceRead;
        bufMinSinceRead = UINT32_MAX;
        {
            const uint32_t u = udSinceRead;
            udSinceRead = 0;
            char line[64];
            snprintf(line, sizeof(line), "UNDERRUN od_ostatniego_odczytu=%u\n", (unsigned)u);
            r += line;
        }
        if (m != UINT32_MAX) {
            char line[96];
            snprintf(line, sizeof(line), "BUFREAD min_od_ostatniego_odczytu=%u\n", (unsigned)m);
            r += line;
        }
#    if LVGL_UI_AVAILABLE
        {  // (MB) station list / menu drawing time
            uint32_t frames, avgUs, maxUs, flushUs, px, waitUs, pushUs;
            bool     dma;
            lvgl_ui::takeRenderStats(frames, avgUs, maxUs, dma, flushUs, px, waitUs, pushUs);
            char line[256];
            snprintf(line, sizeof(line), "\nLista/menu (LVGL, %s) od ostatniego odczytu: klatek %u, sredni czas %.1f ms, najdluzej %.1f ms\n",
                     dma ? "DMA" : "bez DMA", (unsigned)frames, avgUs / 1000.0f, maxUs / 1000.0f);
            r += line;
            snprintf(line, sizeof(line), "  w tym wysylka: %.1f ms (czekanie na DMA: %.1f ms, start wysylki: %.1f ms), rysowanie: %.1f ms; pikseli na klatke: %u (%.0f %% ekranu)\n",
                     flushUs / 1000.0f, waitUs / 1000.0f, pushUs / 1000.0f, (avgUs > flushUs ? avgUs - flushUs : 0) / 1000.0f, (unsigned)px, px * 100.0f / (480 * 320));
            r += line;
        }
#    endif
        request->send(200, "text/plain; charset=utf-8", r);
    }
} // namespace

void cpustats_register(AsyncWebServer& server) {
    reportMutex = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(statsTask, "cpustats", 4096, nullptr, 1, nullptr, 0);
    server.on("/cpu", HTTP_GET, handleCpu);
}
#endif
