// (MB) UKLAD F: kolory lewego pasa z logo stacji. Opis w layoutF.h.
#include "layoutF.h"

#ifdef LAYOUT_F
#    include <math.h>

LayoutFColors     lfColors = {0x2124, 0x10A3, 0xF52A, 0xCE38};
volatile uint32_t lfVersion = 1;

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

#endif
