#include "WahFilter.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr double minimumFrequency = 350.0;
constexpr double smoothingSeconds = 0.020;
}

void WahFilter::prepare(double newSampleRate, const Settings& settings, double startPosition) noexcept
{
    sampleRate = newSampleRate;
    position = startPosition;
    previousTimeMs = -1.0f;
    previousPosition = -1.0;
    reset();

    const auto initialise = [this](Smoother& parameter, float value)
    {
        parameter.reset(sampleRate, smoothingSeconds);
        parameter.setCurrentAndTargetValue(value);
    };

    initialise(sweep, settings.sweepHz);
    initialise(resonance, settings.resonance);
    initialise(mix, settings.mix);
    initialise(attack, settings.attackMs);
    initialise(release, settings.releaseMs);
    advance(startPosition);
}

void WahFilter::reset() noexcept
{
    channels = {};
}

void WahFilter::setTargets(const Settings& settings) noexcept
{
    sweep.setTargetValue(settings.sweepHz);
    resonance.setTargetValue(settings.resonance);
    mix.setTargetValue(settings.mix);
    attack.setTargetValue(settings.attackMs);
    release.setTargetValue(settings.releaseMs);
}

void WahFilter::advance(double targetPosition, float minimumTimeMs) noexcept
{
    const auto attackMs = attack.getNextValue();
    const auto releaseMs = release.getNextValue();

    if (!juce::exactlyEqual(position, targetPosition))
    {
        const auto timeMs = std::max(minimumTimeMs, targetPosition > position ? attackMs : releaseMs);
        if (!juce::exactlyEqual(timeMs, previousTimeMs))
        {
            // 手动模式可立即响应。摄像头模式保留最低平滑时间，避免帧与帧之间的跳变。
            positionCoefficient = timeMs > 0.0f
                ? -std::expm1(-1000.0 / (sampleRate * static_cast<double>(timeMs)))
                : 1.0;
            previousTimeMs = timeMs;
        }

        position += (targetPosition - position) * positionCoefficient;
        if (std::abs(targetPosition - position) < 0.00001)
            position = targetPosition;
    }

    currentMix = static_cast<double>(mix.getNextValue());
    const auto sweepHz = sweep.getNextValue();
    const auto q = resonance.getNextValue();

    if (!juce::exactlyEqual(position, previousPosition)
        || !juce::exactlyEqual(sweepHz, previousSweep)
        || !juce::exactlyEqual(q, previousResonance))
    {
        updateCoefficients(sweepHz, q);
    }
}

double WahFilter::centreFrequency(float sweepHz, double wahPosition, double maximumHz) noexcept
{
    const auto low = std::min(minimumFrequency, maximumHz);
    const auto high = std::min(static_cast<double>(sweepHz), maximumHz);
    return low * std::pow(high / low, wahPosition);
}

void WahFilter::updateCoefficients(float sweepHz, float q) noexcept
{
    centreHz = centreFrequency(sweepHz, position, sampleRate * 0.45);
    // TPT 状态变量带通。用同一组系数处理左右声道，各自保存状态。
    const auto g = std::tan(juce::MathConstants<double>::pi * centreHz / sampleRate);
    damping = 1.0 / static_cast<double>(q);
    a1 = 1.0 / (1.0 + g * (g + damping));
    a2 = g * a1;
    a3 = g * a2;

    previousPosition = position;
    previousSweep = sweepHz;
    previousResonance = q;
}

double WahFilter::processSample(int channel, double input) noexcept
{
    auto& state = channels[static_cast<std::size_t>(channel)];
    const auto v3 = input - state.integrator2;
    const auto band = a1 * state.integrator1 + a2 * v3;
    const auto low = state.integrator2 + a2 * state.integrator1 + a3 * v3;
    state.integrator1 = 2.0 * band - state.integrator1;
    state.integrator2 = 2.0 * low - state.integrator2;

    // 归一化带通在中心频率的增益，调高 Q 主要改变带宽。
    // 混合为零仍更新滤波器状态，让重新提高混合时能够连续淡入。
    if (currentMix <= 0.0)
        return input;

    return (1.0 - currentMix) * input + currentMix * (band * damping);
}
