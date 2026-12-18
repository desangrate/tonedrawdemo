#pragma once
#include "Dsp.h"

class ToneDrawLikeProcessor : public juce::AudioProcessor
{
public:
    ToneDrawLikeProcessor()
        : AudioProcessor (BusesProperties().withInput  ("In",  juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {}

    void prepareToPlay (double sr, int) override { engine.prepare (sr); }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buf.getNumSamples();
        if (buf.getNumChannels() < 2) return;

        double bpm = 120.0, ppq = 0.0; bool playing = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                bpm     = pos->getBpm().orFallback (120.0);
                ppq     = pos->getPpqPosition().orFallback (0.0);
                playing = pos->getIsPlaying();
            }
        uiPpq.store (ppq); uiBpm.store (bpm); uiPlaying.store (playing);

        float* L = buf.getWritePointer (0);
        float* R = buf.getWritePointer (1);

        if (! playing) { engine.reset(); lastPlaying = false; return; }
        if (! lastPlaying || std::abs (ppq - expectedPpq) > 0.01) engine.reset();
        lastPlaying = true;

        const double ppqPerSample = bpm / 60.0 / getSampleRate();
        int prevBucket = -1;
        for (int i = 0; i < n; ++i)
        {
            const double p = ppq + i * ppqPerSample;
            const int b = (int) (p * td::PeakCache::kBucketsPerBeat);
            peaks.write (p, 0.5f * (L[i] + R[i]), b != prevBucket);
            prevBucket = b;
        }

        engine.process (L, R, n, ppq, bpm, store.acquire());
        expectedPpq = ppq + n * ppqPerSample;
    }

    void getStateInformation (juce::MemoryBlock& d) override { copyXmlToBinary (*td::toXml (model), d); }
    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size)) { td::fromXml (*xml, model); store.publish (model); }
    }

    void commitModel() { store.publish (model); }      // mesaj thread'i

    td::RegionList model;      // yalnızca mesaj thread'i dokunur
    td::RegionStore store;
    td::PeakCache peaks;
    std::atomic<double> uiPpq { 0.0 }, uiBpm { 120.0 };
    std::atomic<bool> uiPlaying { false };

    const juce::String getName() const override { return "ToneDrawLike"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;   // PluginProcessor.cpp
private:
    td::RegionEngine engine;
    bool lastPlaying = false; double expectedPpq = 0.0;
};
