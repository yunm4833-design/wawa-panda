#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

class WawaPandaAudioProcessor;

class WawaPandaAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit WawaPandaAudioProcessorEditor(WawaPandaAudioProcessor&);
    ~WawaPandaAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    class Panel;
    WawaPandaAudioProcessor& ownerProcessor;
    std::unique_ptr<Panel> panel;

    void changeZoom(bool zoomIn);
    void resizeForZoom(int percentage);
    int currentZoom() const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WawaPandaAudioProcessorEditor)
};
