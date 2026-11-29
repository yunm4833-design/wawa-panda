#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>

class WahFilter
{
public:
    struct Settings
    {
        float sweepHz;
        float resonance;
        float mix;
        float attackMs;
        float releaseMs;
    };

    void prepare(double newSampleRate, const Settings& settings, double position) noexcept;
    void reset() noexcept;
    void setTargets(const Settings& settings) noexcept;
    void advance(double targetPosition, float minimumTimeMs = 0.0f) noexcept;
    double processSample(int channel, double input) noexcept;

    double getPosition() const noexcept { return position; }
    double getCentreFrequency() const noexcept { return centreHz; }
    static double centreFrequency(float sweepHz, double position, double maximumHz = 4000.0) noexcept;

private:
    struct Channel
    {
        double integrator1 = 0.0;
        double integrator2 = 0.0;
    };

    using Smoother = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;
    Smoother sweep;
    Smoother resonance;
    Smoother mix;
    Smoother attack;
    Smoother release;

    std::array<Channel, 2> channels {};
    double sampleRate = 48000.0;
    double position = 0.0;
    double centreHz = 350.0;
    double currentMix = 0.0;
    double previousPosition = -1.0;
    float previousSweep = 0.0f;
    float previousResonance = 0.0f;
    float previousTimeMs = -1.0f;
    double positionCoefficient = 1.0;
    double a1 = 1.0;
    double a2 = 0.0;
    double a3 = 0.0;
    double damping = 1.0;

    void updateCoefficients(float sweepHz, float q) noexcept;
};
