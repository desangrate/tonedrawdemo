// Dsp.h — bölge motoru (crossfade'li) + STUTTER + GATE modülleri
// Audio thread kuralları: prepare() dışında new/malloc/lock YOK.
#pragma once
#include "RegionModel.h"
#include <cmath>

namespace td
{
struct FxParams { float p1 = 0.5f, p2 = 0.5f; double bpm = 120.0, ppq = 0.0, sr = 44100.0; };

// 5 seçenekli bölme tablosu (çeyrek nota cinsinden): 1/4, 1/8, 1/16, 1/8T, 1/32
inline double divisionBeats (float p) noexcept
{
    static constexpr double d[5] = { 1.0, 0.5, 0.25, 1.0 / 3.0, 0.125 };
    return d[juce::jlimit (0, 4, (int) (p * 4.999f))];
}

// ---------------- STUTTER ----------------
// Bölge girişinde 1 dilimi yakalar (canlı ses geçerken), sonra döngüye alır.
class StutterFx
{
public:
    void prepare (double sr)
    {
        maxLen = (int) (sr * 2.0);
        bufL.assign ((size_t) maxLen, 0.f); bufR.assign ((size_t) maxLen, 0.f);   // tek seferlik alloc
    }
    void tick (float inL, float inR, float& oL, float& oR, bool active, const FxParams& p) noexcept
    {
        if (! active) { state = Idle; oL = inL; oR = inR; return; }
        if (state == Idle)
        {
            sliceLen = juce::jlimit (64, maxLen, (int) (p.sr * 60.0 / p.bpm * divisionBeats (p.p1)));
            pos = 0; state = Capture;
        }
        if (state == Capture)
        {
            bufL[(size_t) pos] = inL; bufR[(size_t) pos] = inR; oL = inL; oR = inR;
            if (++pos >= sliceLen) { state = Play; pos = 0; }
            return;
        }
        constexpr int fade = 32;                                  // dilim kenarlarında click önleme
        const float g = juce::jmin (1.0f, (float) pos / fade, (float) (sliceLen - pos) / fade);
        oL = bufL[(size_t) pos] * g; oR = bufR[(size_t) pos] * g;
        if (++pos >= sliceLen) pos = 0;
    }
private:
    enum { Idle, Capture, Play } state = Idle;
    std::vector<float> bufL, bufR;
    int maxLen = 0, sliceLen = 0, pos = 0;
};

// ---------------- GATE (tempoya kilitli) ----------------
// Faz doğrudan host PPQ'dan türetilir => FL'de durdur/başa sar/tempo değişimi sonrası kayma olmaz.
class GateFx
{
public:
    void prepare (double sr) { coef = 1.0f - std::exp (-1.0f / (0.002f * (float) sr)); }   // ~2 ms yumuşatma
    void tick (float inL, float inR, float& oL, float& oR, bool active, const FxParams& p) noexcept
    {
        if (! active) { g = 1.0f; oL = inL; oR = inR; return; }
        const double div  = divisionBeats (p.p1);
        const double phase = std::fmod (p.ppq / div, 1.0);
        const double duty  = 0.1 + 0.85 * (double) p.p2;
        g += coef * ((phase < duty ? 1.0f : 0.0f) - g);
        oL = inL * g; oR = inR * g;
    }
private:
    float g = 1.0f, coef = 0.01f;
};

// ---------------- BÖLGE MOTORU ----------------
class RegionEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        rampStep = (float) (1.0 / (0.005 * sr));                 // 5 ms lineer ramp = crossfade
        stutter.prepare (sr); gate.prepare (sr);
        for (auto& e : env) e = 0.f;
    }
    void reset() { for (auto& e : env) e = 0.f; stutterReset(); }

    void process (float* L, float* R, int n, double ppqStart, double bpm, const RegionList& regions) noexcept
    {
        const double ppqPerSample = bpm / 60.0 / sr;
        const double ppqEnd = ppqStart + n * ppqPerSample;

        // 1) Bu blokla kesişen bölgeleri sabit boyutlu diziye topla (alloc yok)
        const Region* cand[64]; int nc = 0;
        for (int i = 0; i < regions.count && nc < 64; ++i)
            if (regions.items[(size_t) i].overlaps (ppqStart - 1e-9, ppqEnd)) cand[nc++] = &regions.items[(size_t) i];

        // Hızlı çıkış: aday yok ve tüm zarflar kapalı
        bool anyEnv = false; for (auto e : env) anyEnv |= (e > 0.f);
        if (nc == 0 && ! anyEnv) { stutterReset(); return; }

        FxParams fp; fp.bpm = bpm; fp.sr = sr;

        for (int i = 0; i < n; ++i)
        {
            const double ppq = ppqStart + i * ppqPerSample;
            fp.ppq = ppq;
            float l = L[i], r = R[i];

            for (int k : { (int) FxType::Stutter, (int) FxType::Gate })   // seri zincir; modül ekledikçe genişlet
            {
                const Region* hit = nullptr;                          // en üst layer kazanır
                for (int c = 0; c < nc; ++c)
                    if (cand[c]->fx == (FxType) k && cand[c]->contains (ppq) && (! hit || cand[c]->layer >= hit->layer))
                        hit = cand[c];

                const bool active = hit != nullptr;
                env[k] += juce::jlimit (-rampStep, rampStep, (active ? 1.0f : 0.0f) - env[k]);
                if (! active && env[k] <= 0.f) continue;              // tamamen kapalı: işlemi atla (CPU)

                if (hit) { fp.p1 = hit->p1; fp.p2 = hit->p2; lastMix[k] = hit->mix; lastP1[k] = hit->p1; lastP2[k] = hit->p2; }
                else     { fp.p1 = lastP1[k]; fp.p2 = lastP2[k]; }     // fade-out sırasında parametre sabit

                float wl = l, wr = r;
                if (k == (int) FxType::Stutter) stutter.tick (l, r, wl, wr, active, fp);
                else                            gate.tick    (l, r, wl, wr, active, fp);

                const float w = env[k] * lastMix[k];                  // dry/wet = bölge zarfı x mix
                l += (wl - l) * w; r += (wr - r) * w;
            }
            L[i] = l; R[i] = r;
        }
    }

private:
    void stutterReset() { stutter.tick (0, 0, dummy, dummy, false, FxParams {}); }
    double sr = 44100.0; float rampStep = 0.01f; float dummy = 0.f;
    float env[kNumFx] {}, lastMix[kNumFx] {}, lastP1[kNumFx] {}, lastP2[kNumFx] {};
    StutterFx stutter; GateFx gate;
};
} // namespace td
