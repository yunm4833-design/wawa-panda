#pragma once

#include <array>
#include <cstddef>
#include <optional>

struct MouthRange
{
    float closed = 0.025f;
    float open = 0.45f;

    bool isValid() const noexcept;
    float normalise(float aperture) const noexcept;
};

class MouthCalibration
{
public:
    enum class Phase { idle, closed, open, complete, insufficient, faceLost };

    explicit MouthCalibration(MouthRange initial = {});
    void start(double timestampMs) noexcept;
    void step(std::optional<float> aperture, double timestampMs) noexcept;

    Phase phase() const noexcept { return current; }
    MouthRange range() const noexcept { return calibrated; }

private:
    void next(Phase, double timestampMs, double settleMs) noexcept;

    MouthRange calibrated;
    Phase current = Phase::idle;
    std::array<float, 64> samples {};
    std::size_t count = 0;
    float closedValue = 0.0f;
    double collectAfter = 0.0;
    double finishAt = 0.0;
    double lastValid = 0.0;
};
