#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>

class PandaPortrait final : public juce::Component
{
public:
    PandaPortrait();
    void updatePose(float position, float activation, bool cameraPending, double nowMs);
    void paint(juce::Graphics&) override;

private:
    juce::Image sun, idleFace, activeFace, sleepingFace, mouth;
    std::array<juce::Image, 3> waves;
    float mouthOpen = 0.0f;
    float wavePhase = 0.0f;
    bool active = false;
    bool sleeping = false;
};
