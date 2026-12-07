// (MB) UKLAD F: kolory lewego pasa z logo stacji. Opis w layoutF.h.
#include "layoutF.h"

#ifdef LAYOUT_F
#    include <math.h>
#    include "../display_select.h"

LayoutFColors     lfColors = {0x2124, 0x10A3, 0xF52A, 0xCE38};
volatile uint32_t lfVersion = 1;
volatile int16_t  lfWeatherCode = -1;
volatile uint8_t  lfWeatherDay = 1;
volatile uint8_t  lfSrcTest = 0;

static uint16_t lfRgb(float r, float g, float b) {
    const int R = (int)lroundf(r * 255.f), G = (int)lroundf(g * 255.f), B = (int)lroundf(b * 255.f);
    return (uint16_t)(((R >> 3) << 11) | ((G >> 2) << 5) | (B >> 3));
}

static float lfHue2(float p, float q, float t) {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1.f / 6) return p + (q - p) * 6 * t;
    if (t < 0.5f) return q;
    if (t < 2.f / 3) return p + (q - p) * (2.f / 3 - t) * 6;
    return p;
}

// HLS -> RGB565
static uint16_t lfHls(float h, float l, float s) {
    if (s <= 0) return lfRgb(l, l, l);
    const float q = l < 0.5f ? l * (1 + s) : l + s - l * s;
    const float p = 2 * l - q;
    return lfRgb(lfHue2(p, q, h + 1.f / 3), lfHue2(p, q, h), lfHue2(p, q, h - 1.f / 3));
}

static void lfToHls(float r, float g, float b, float& h, float& l, float& s) {
    const float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b));
    l = (mx + mn) / 2;
    if (mx == mn) {
        h = s = 0;
        return;
    }
    const float d = mx - mn;
    s = l > 0.5f ? d / (2 - mx - mn) : d / (mx + mn);
    if (mx == r) h = (g - b) / d + (g < b ? 6 : 0);
    else if (mx == g) h = (b - r) / d + 2;
    else h = (r - g) / d + 4;
    h /= 6;
}

static bool lfSet(const LayoutFColors& c) {
    if (c.panel == lfColors.panel && c.track == lfColors.track && c.vu == lfColors.vu && c.text == lfColors.text) return false;
    lfColors = c;
    return true;
}

bool lfColorsDefault() {
    // grafit + bursztyn (jak w makiecie dla logo bez koloru)
    return lfSet({lfRgb(0.063f, 0.067f, 0.075f), lfRgb(0.165f, 0.125f, 0.070f), lfRgb(0.949f, 0.647f, 0.255f), lfRgb(0.788f, 0.780f, 0.753f)});
}

bool lfColorsSource(uint8_t src) {
    // SD zielony, Bluetooth niebieski, DLNA fioletowy; jasnosci jak przy kolorach z logo
    const float hh = src == 1 ? 0.36f : src == 2 ? 0.60f : 0.78f, s = 0.55f;
    return lfSet({lfHls(hh, 0.065f, s), lfHls(hh, 0.15f, 0.5f), lfHls(hh, 0.70f, 0.8f), lfHls(hh, 0.84f, 0.4f)});
}

bool lfColorsFromLogo(const uint16_t* px, int w, int h) {
    if (!px || w <= 0 || h <= 0) return lfColorsDefault();
    // 24 przedzialy odcienia; liczy sie tylko piksel nasycony (pomija biale, czarne i szare tlo logo)
    float sumW[24] = {0}, sumR[24] = {0}, sumG[24] = {0}, sumB[24] = {0};
    int   cnt[24] = {0};
    int   total = 0;
    for (int i = 0; i < w * h; i += 2) { // co drugi piksel wystarczy
        const uint16_t v = px[i];
        const float    r = ((v >> 11) & 31) / 31.f, g = ((v >> 5) & 63) / 63.f, b = (v & 31) / 31.f;
        float          hh, l, s;
        lfToHls(r, g, b, hh, l, s);
        total++;
        if (s < 0.3f || l < 0.12f || l > 0.92f) continue;
        const int k = ((int)(hh * 24)) % 24;
        sumW[k] += s;
        sumR[k] += r * s;
        sumG[k] += g * s;
        sumB[k] += b * s;
        cnt[k]++;
    }
    int best = 0;
    for (int k = 1; k < 24; k++)
        if (sumW[k] > sumW[best]) best = k;
    if (total == 0 || cnt[best] * 20 < total) return lfColorsDefault(); // mniej niz 5% kolorowych pikseli
    float hh, l, s;
    lfToHls(sumR[best] / sumW[best], sumG[best] / sumW[best], sumB[best] / sumW[best], hh, l, s);
    if (hh > 0.11f && hh < 0.19f) hh = 0.095f; // zolty po przyciemnieniu robi sie oliwkowy: przesuniecie do bursztynu
    // ekran radia pokazuje ciemne odcienie duzo jasniej niz monitor: pas prawie czarny, zgaszone segmenty VU jak przygaszone diody
    return lfSet({lfHls(hh, 0.065f, fminf(s, 0.55f)), lfHls(hh, 0.15f, fminf(s, 0.5f)), lfHls(hh, 0.70f, fminf(s, 0.8f)),
                  lfHls(hh, 0.84f, fminf(s, 0.4f))});
}

// ---------------- ikona pogody ----------------
// Proste ksztalty (kola, prostokaty, linie) w malym sprite: rysowane tylko przy nowej pogodzie albo zmianie wiersza.
static void lfCloud(LGFX_Sprite& s, int x, int y, uint16_t c) { // chmura ok. 22 x 12, (x, y) = lewy gorny rog
    s.fillCircle(x + 6, y + 7, 5, c);
    s.fillCircle(x + 12, y + 5, 6, c);
    s.fillCircle(x + 17, y + 8, 4, c);
    s.fillRect(x + 6, y + 8, 12, 5, c);
}

static void lfSun(LGFX_Sprite& s, int cx, int cy, int r, uint16_t c, uint16_t bg) {
    for (int a = 0; a < 8; a++) { // promienie
        const float f = a * 0.785398f;
        s.drawLine(cx + cosf(f) * (r + 2), cy + sinf(f) * (r + 2), cx + cosf(f) * (r + 4), cy + sinf(f) * (r + 4), c);
    }
    s.fillCircle(cx, cy, r, c);
}

static void lfMoon(LGFX_Sprite& s, int cx, int cy, int r, uint16_t c, uint16_t bg) {
    s.fillCircle(cx, cy, r, c);
    s.fillCircle(cx + r / 2 + 1, cy - r / 2, r - 1, bg);
}

void lfDrawWeatherIcon(int x, int y, uint16_t bg) {
    LGFX_Sprite s(&dsp);
    s.setColorDepth(16);
    s.setPsram(true);
    if (!s.createSprite(LF_WICON_W, LF_WICON_H)) return;
    s.fillSprite(bg);
    const int  code = lfWeatherCode;
    const bool day = lfWeatherDay;
    const uint16_t sunC = lfRgb(0.98f, 0.75f, 0.25f), moonC = lfRgb(0.85f, 0.87f, 0.80f);
    const uint16_t cloudC = lfRgb(0.78f, 0.80f, 0.84f), darkC = lfRgb(0.55f, 0.58f, 0.63f);
    const uint16_t rainC = lfRgb(0.45f, 0.68f, 0.95f), snowC = lfRgb(0.95f, 0.97f, 1.0f), boltC = lfRgb(1.0f, 0.85f, 0.2f);
    auto sky = [&](int cx, int cy, int r) {
        if (day) lfSun(s, cx, cy, r, sunC, bg);
        else lfMoon(s, cx, cy, r, moonC, bg);
    };
    if (code < 0) {
        // brak danych: puste pole
    } else if (code == 0) {
        sky(15, 12, 6);
    } else if (code == 1 || code == 2) {
        sky(11, 9, 5);
        lfCloud(s, 7, 10, code == 1 ? darkC : cloudC);
    } else if (code == 3) {
        lfCloud(s, 4, 5, cloudC);
    } else if (code == 45 || code == 48) { // mgla
        for (int i = 0; i < 4; i++) s.fillRect(3 + (i & 1) * 3, 5 + i * 4, 22, 2, cloudC);
    } else if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) { // mzawka, deszcz, przelotne
        lfCloud(s, 4, 1, cloudC);
        const int n = (code == 51 || code == 56 || code == 61 || code == 80) ? 2 : 3;
        for (int i = 0; i < n; i++) {
            const int dx = 8 + i * 5 + (n == 2 ? 2 : 0);
            s.drawLine(dx, 16, dx - 2, 21, rainC);
            s.drawLine(dx + 1, 16, dx - 1, 21, rainC);
        }
    } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) { // snieg
        lfCloud(s, 4, 1, cloudC);
        for (int i = 0; i < 3; i++) s.fillCircle(8 + i * 6, 18 + (i & 1) * 2, 1, snowC);
    } else if (code >= 95) { // burza
        lfCloud(s, 4, 1, darkC);
        s.fillTriangle(15, 13, 10, 19, 14, 19, boltC);
        s.fillTriangle(14, 18, 17, 18, 12, 24, boltC);
    } else {
        lfCloud(s, 4, 5, cloudC);
    }
    s.pushSprite(x, y);
    s.deleteSprite();
}

#endif

