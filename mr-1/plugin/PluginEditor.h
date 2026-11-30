#pragma once

#include <array>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

// The MR-1 simulator: the B Slab front at true proportions, the real screen renderer in the
// window, five LED keys and the encoder. Everything the box will do, before the box exists.
class MR1Editor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit MR1Editor(MR1Processor&);
    ~MR1Editor() override;

    void paint(juce::Graphics&) override;
    void resized() override {}
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;
    bool keyStateChanged(bool isKeyDown) override;

private:
    void timerCallback() override;
    void handle(int action);

    // geometry, in millimetres on the 210.4 x 112 mm front panel
    float scale() const;                                   // px per mm
    juce::Point<float> origin() const;                     // top-left of the panel, px
    juce::Rectangle<float> mm(float x, float y, float w, float h) const;
    juce::Rectangle<float> keyRect(int k) const;
    juce::Point<float> knobCentre() const;
    float knobRadius() const;
    int keyAt(juce::Point<float> p) const;
    bool onKnob(juce::Point<float> p) const;

    MR1Processor& proc;
    std::vector<uint8_t> rgb;
    juce::Image screen;
    uint32_t lastSeq = 0;
    double lastMs = 0;
    std::array<uint8_t, MR_KEY_COUNT> leds{};

    int pressedKey = -1;
    bool knobDrag = false, knobMoved = false;
    int dragSteps = 0;
    float knobAngle = 0;
    bool resetKeyDown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MR1Editor)
};
