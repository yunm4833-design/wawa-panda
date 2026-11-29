#include "MouthCalibration.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float minimumTravel = 0.05f;
constexpr double captureMs = 1000.0;
constexpr double faceTimeoutMs = 420.0;
constexpr std::size_t minimumSamples = 6;
}

bool MouthRange::isValid() const noexcept
{
    return std::isfinite(closed) && std::isfinite(open) && closed >= 0.0f
        && open <= 1.0f && open - closed >= minimumTravel;
}

float MouthRange::normalise(float aperture) const noexcept
{
    if (!isValid() || !std::isfinite(aperture))
        return 0.0f;
    return std::clamp((aperture - closed) / (open - closed), 0.0f, 1.0f);
}

MouthCalibration::MouthCalibration(MouthRange initial)
    : calibrated(initial.isValid() ? initial : MouthRange {})
{
}

void MouthCalibration::next(Phase phase, double timestampMs, double settleMs) noexcept
{
    current = phase;
    count = 0;
    collectAfter = timestampMs + settleMs;
    finishAt = collectAfter + captureMs;
}

void MouthCalibration::start(double timestampMs) noexcept
{
    lastValid = timestampMs;
    next(Phase::closed, timestampMs, 600.0);
}

void MouthCalibration::step(std::optional<float> aperture, double timestampMs) noexcept
{
    if (current != Phase::closed && current != Phase::open)
        return;

    if (aperture && std::isfinite(*aperture))
    {
        lastValid = timestampMs;
        if (timestampMs >= collectAfter && count < samples.size())
            samples[count++] = std::clamp(*aperture, 0.0f, 1.0f);
    }
    else if (timestampMs - lastValid > faceTimeoutMs)
    {
        current = Phase::faceLost;
        return;
    }

    if (timestampMs < finishAt)
        return;
    if (count < minimumSamples)
    {
        current = Phase::insufficient;
        return;
    }

    // 使用样本分位数保留稳定闭口和张口值，避免单帧尖峰影响校准。
    const auto index = current == Phase::closed ? count / 2 : (count - 1) * 4 / 5;
    std::nth_element(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(index),
                     samples.begin() + static_cast<std::ptrdiff_t>(count));
    if (current == Phase::closed)
    {
        closedValue = samples[index];
        next(Phase::open, timestampMs, 850.0);
    }
    else
    {
        const MouthRange nextRange { closedValue, samples[index] };
        if (nextRange.isValid())
        {
            calibrated = nextRange;
            current = Phase::complete;
        }
        else
        {
            current = Phase::insufficient;
        }
    }
}
