#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace PanelColour
{
inline const juce::Colour paper { 0xfff5efe0 };
inline const juce::Colour ink { 0xff1a1a1a };
inline const juce::Colour red { 0xffc8372d };
inline const juce::Colour value { 0xff9c3a30 };
inline const juce::Colour fineValue { 0xff57432d };
}

class PanelLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    PanelLookAndFeel();

    juce::Font textFont(float height) const;
    juce::Font numberFont(float height) const;
    void setPedalDisplayPosition(juce::Slider&, std::optional<float> position);

    void drawRotarySlider(juce::Graphics&, int x, int y, int width, int height,
                          float position, float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int width, int height,
                          float position, float minimum, float maximum,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                              bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;

private:
    std::optional<float> pedalDisplayPosition;
    juce::Typeface::Ptr sans;
    juce::Typeface::Ptr numbers;
    juce::Image largeDial, smallDial, manualOn, manualOff, cameraOn, cameraOff, calibration;
};
