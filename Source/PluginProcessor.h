#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>

#include "CameraControl.h"
#include "WahFilter.h"
#include "MouthCalibration.h"

namespace WahParameterID
{
inline constexpr auto sweepRange = "sweepRange";
inline constexpr auto resonance = "resonance";
inline constexpr auto mix = "mix";
inline constexpr auto sensitivity = "sensitivity";
inline constexpr auto attack = "attack";
inline constexpr auto release = "release";
inline constexpr auto mode = "mode";
inline constexpr auto manualPosition = "manualPosition";
}

class WawaPandaAudioProcessor final : public juce::AudioProcessor
{
public:
    WawaPandaAudioProcessor();

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    void prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    bool supportsDoublePrecisionProcessing() const override;

    using juce::AudioProcessor::processBlock;
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override;
    void processBlock(juce::AudioBuffer<double>& audio, juce::MidiBuffer& midi) override;

    bool hasEditor() const override;
    juce::AudioProcessorEditor* createEditor() override;

    struct WahVisualState
    {
        float position;
        float frequencyHz;
        std::uint32_t revision;
    };

    juce::AudioProcessorValueTreeState& getParametersForEditor() noexcept { return parameters; }
    CameraControl& getCameraControl() noexcept { return cameraControl; }
    std::optional<float> readCameraPosition() const noexcept;
    WahVisualState getWahVisualState() const noexcept;
    static constexpr int minimumEditorZoom = 75;
    static constexpr int maximumEditorZoom = 200;
    int getEditorZoom() const noexcept;
    void setEditorZoom(int percentage) noexcept;
    MouthRange getMouthRange() const noexcept;
    void setMouthRange(MouthRange) noexcept;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destination) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

private:
    juce::AudioProcessorValueTreeState parameters;
    const std::atomic<float>* const sweepRange;
    const std::atomic<float>* const resonance;
    const std::atomic<float>* const mix;
    const std::atomic<float>* const sensitivity;
    const std::atomic<float>* const attack;
    const std::atomic<float>* const release;
    const std::atomic<float>* const mode;
    const std::atomic<float>* const manualPosition;

    CameraControl cameraControl;
    WahFilter wah;
    std::atomic<bool> stateRestored { false };
    std::atomic<float> visualPosition { 0.5f };
    std::atomic<float> visualFrequency { 877.5f };
    std::atomic<std::uint32_t> visualRevision { 0 };
    std::atomic<int> editorZoom { 100 };
    mutable juce::SpinLock mouthRangeLock;
    MouthRange mouthRange;
    float previousManualPosition = 0.0f;
    double manualTarget = 0.0;
    bool usedCamera = false;
    double handoffStart = 0.0;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Linear> handoff { 1.0 };

    WahFilter::Settings readFilterSettings() const noexcept;
    float readManualPosition() const noexcept;

    template <typename Sample>
    void processAudio(juce::AudioBuffer<Sample>& audio, const juce::MidiBuffer& midi) noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(WawaPandaAudioProcessor)
};
