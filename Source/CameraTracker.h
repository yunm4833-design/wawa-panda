#pragma once

#include "MouthCalibration.h"

#include <juce_graphics/juce_graphics.h>

#include <memory>

class CameraControl;

class CameraTracker
{
public:
    enum class Status
    {
        inactive, requesting, starting, searching, tracking,
        denied, hostPermissionMissing, unsupported, unavailable, disconnected, modelError,
        bridgeAwaiting, bridgeUnavailable
    };

    struct Snapshot
    {
        Status status = Status::inactive;
        MouthCalibration::Phase calibration = MouthCalibration::Phase::idle;
        MouthRange range;
        float openness = 0.0f;
        float roundness = 0.0f;
        juce::Image preview;
    };

    explicit CameraTracker(CameraControl&);
    ~CameraTracker();

    // UI methods. Capture is initiated only by an explicit editor action.
    void start(MouthRange);
    void stop();
    Snapshot read();
    void calibrate();

private:
    class Impl;
    std::unique_ptr<Impl> impl;
};
