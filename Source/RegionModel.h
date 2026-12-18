// RegionModel.h — beat-domain region data + lock-free UI->audio handoff + waveform peak cache
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace td
{
enum class FxType : uint8_t { Throw, Reverse, Stutter, Tape, Gate, Doubler, Pitch, Crush, Freeze, Phaser, Count };
constexpr int kNumFx      = (int) FxType::Count;
constexpr int kMaxRegions = 256;

// Bölgeler SANİYE değil PPQ (çeyrek nota) cinsinden saklanır:
// BPM değişse bile bölgeler beat grid'e yapışık kalır (FL ile birebir uyum).
struct Region
{
    uint32_t id = 0;
    double   startPpq = 0.0, endPpq = 0.0;
    FxType   fx = FxType::Stutter;
    uint8_t  layer = 0;          // üst üste bindirme sırası
    bool     muted = false;
    float    mix = 1.0f;         // 0..1
    float    p1 = 0.5f, p2 = 0.5f; // efektin 2 ana parametresi (normalize)

    bool contains (double ppq) const noexcept { return ! muted && ppq >= startPpq && ppq < endPpq; }
    bool overlaps (double a, double b) const noexcept { return ! muted && endPpq > a && startPpq < b; }
};

struct RegionList
{
    std::array<Region, kMaxRegions> items {};
    int count = 0;

    // Mesaj thread'i: grid'e snap (ör. 1/16 = 0.25 ppq)
    static double snap (double ppq, double gridPpq) { return std::round (ppq / gridPpq) * gridPpq; }
};

// Triple buffer: UI yazar, audio thread kilitsiz okur. Audio thread'de alloc/lock yok.
class RegionStore
{
public:
    // Mesaj thread'i
    void publish (const RegionList& src)
    {
        bufs[writeIdx] = src;
        writeIdx = middle.exchange (writeIdx | kDirty, std::memory_order_acq_rel) & 3;
    }
    // Audio thread
    const RegionList& acquire() noexcept
    {
        if (middle.load (std::memory_order_acquire) & kDirty)
            readIdx = middle.exchange (readIdx, std::memory_order_acq_rel) & 3;
        return bufs[readIdx];
    }
private:
    static constexpr int kDirty = 4;
    RegionList bufs[3];
    int writeIdx = 0, readIdx = 1;
    std::atomic<int> middle { 2 };
};

// ---- Kalıcılık (.flp içine gömülür: getStateInformation/setStateInformation) ----
inline std::unique_ptr<juce::XmlElement> toXml (const RegionList& l)
{
    auto root = std::make_unique<juce::XmlElement> ("TONEDRAWLIKE");
    root->setAttribute ("version", 1);
    for (int i = 0; i < l.count; ++i)
    {
        auto& r = l.items[(size_t) i];
        auto* e = root->createNewChildElement ("R");
        e->setAttribute ("id", (int) r.id);        e->setAttribute ("s", r.startPpq);
        e->setAttribute ("e", r.endPpq);           e->setAttribute ("fx", (int) r.fx);
        e->setAttribute ("ly", (int) r.layer);     e->setAttribute ("m", (int) r.muted);
        e->setAttribute ("mix", (double) r.mix);   e->setAttribute ("p1", (double) r.p1);
        e->setAttribute ("p2", (double) r.p2);
    }
    return root;
}

inline void fromXml (const juce::XmlElement& root, RegionList& l)
{
    l.count = 0;
    for (auto* e : root.getChildWithTagNameIterator ("R"))
    {
        if (l.count >= kMaxRegions) break;
        auto& r = l.items[(size_t) l.count++];
        r.id = (uint32_t) e->getIntAttribute ("id");  r.startPpq = e->getDoubleAttribute ("s");
        r.endPpq = e->getDoubleAttribute ("e");
        r.fx = (FxType) juce::jlimit (0, kNumFx - 1, e->getIntAttribute ("fx"));
        r.layer = (uint8_t) e->getIntAttribute ("ly"); r.muted = e->getBoolAttribute ("m");
        r.mix = (float) e->getDoubleAttribute ("mix", 1.0);
        r.p1 = (float) e->getDoubleAttribute ("p1", 0.5); r.p2 = (float) e->getDoubleAttribute ("p2", 0.5);
    }
}

// ---- Waveform yakalama: gelen ses beat-domain'de min/max "kova"lara yazılır ----
// FL plugin'e dosya yolu vermez; dalga formu oynatma sırasında yakalanır, PPQ'ya indekslenir.
// Aynı bölgeyi tekrar oynatınca kova üzerine yazılır (güncel kalır).
class PeakCache
{
public:
    static constexpr int kBucketsPerBeat = 16;                 // 1/64 nota çözünürlük
    static constexpr int kMaxBeats = 4 * 512;                  // 512 ölçü
    PeakCache() : mn (kBucketsPerBeat * kMaxBeats), mx (kBucketsPerBeat * kMaxBeats) { clear(); }

    void clear() { for (auto& a : mn) a.store (0.f); for (auto& a : mx) a.store (0.f); }

    // Audio thread (alloc yok, relaxed atomic)
    void write (double ppq, float sample, bool firstInBucketHint) noexcept
    {
        const int b = (int) (ppq * kBucketsPerBeat);
        if (b < 0 || b >= (int) mn.size()) return;
        if (firstInBucketHint) { mn[(size_t) b].store (sample, std::memory_order_relaxed); mx[(size_t) b].store (sample, std::memory_order_relaxed); return; }
        if (sample < mn[(size_t) b].load (std::memory_order_relaxed)) mn[(size_t) b].store (sample, std::memory_order_relaxed);
        if (sample > mx[(size_t) b].load (std::memory_order_relaxed)) mx[(size_t) b].store (sample, std::memory_order_relaxed);
    }
    // UI thread
    void read (int bucket, float& lo, float& hi) const noexcept
    { lo = mn[(size_t) bucket].load (std::memory_order_relaxed); hi = mx[(size_t) bucket].load (std::memory_order_relaxed); }
private:
    std::vector<std::atomic<float>> mn, mx;
};
} // namespace td
