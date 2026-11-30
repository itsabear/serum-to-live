#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <vector>

#include "mr/demo_mix.hpp"
#include "mr/dsp.hpp"
#include "mr/render.h"

// MR Master: measures the signal (audio passes through untouched) and hosts the MR-1 simulator.
class MR1Processor : public juce::AudioProcessor {
public:
    MR1Processor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "MR-1"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    mr::Meter meter;   // audio thread writes, the editor reads frames
    mr_ui_t ui;        // the device's UI state; message thread only

    // MR1_DEMO=1 in the environment: meter a built-in test mix instead of the input
    // (the audio itself still passes through untouched).
    const bool demo;
    // in demo mode with no audio running (e.g. standalone without a device), the editor
    // calls this once per frame to feed the meter from the test mix
    void demoTick(int samples);
    std::atomic<double> lastAudioMs{0.0};

private:
    void feedDemo(int samples);
    std::unique_ptr<mr::DemoMix> demoMix;
    std::vector<float> demoL, demoR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MR1Processor)
};
