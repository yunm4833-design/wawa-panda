#include "CameraTracker.h"

#include "CameraControl.h"
#include "CameraPermission.h"
#include "CameraFeed.h"
#include "FaceLandmarker.h"

#include <atomic>
#include <cmath>
#include <exception>
#include <utility>

namespace
{
using Status = CameraTracker::Status;
}

class CameraTracker::Impl final : private juce::Thread
{
public:
    explicit Impl(CameraControl& output) : Thread("WAWA PANDA camera inference"), control(output) {}

    ~Impl() override { stop(); }

    void start(MouthRange initial)
    {
        if (request != nullptr || isThreadRunning())
            return;
        closeCapture();
        calibration = MouthCalibration(initial);
        setStatus(Status::requesting);
        request = std::make_shared<int>(0);
        requestWawaCameraAccess([token = std::weak_ptr<int>(request), this](CameraAccess access)
        {
            if (token.expired())
                return;
            request.reset();
            switch (access)
            {
                case CameraAccess::granted: open(); break;
                case CameraAccess::denied: setStatus(Status::denied); break;
                case CameraAccess::missingHostPermission: setStatus(Status::hostPermissionMissing); break;
                case CameraAccess::unsupported: setStatus(Status::unsupported); break;
            }
        });
    }

    void stop()
    {
        request.reset();
        closeCapture();
        setStatus(Status::inactive);
    }

    Snapshot read()
    {
        Snapshot result;
        {
            const juce::ScopedLock lock(resultLock);
            result = published;
        }
        if (device != nullptr)
        {
            const auto silentFor = juce::Time::getMillisecondCounterHiRes() - latestCapture.load();
            if (result.status == Status::modelError || silentFor > 3500.0)
            {
                closeCapture();
                if (result.status != Status::modelError)
                {
                    setStatus(Status::disconnected);
                    result = {};
                    result.status = Status::disconnected;
                }
            }
        }
        if (result.status == Status::tracking && !control.latest())
        {
            result.status = Status::searching;
            result.preview = {};
        }
        return result;
    }

    void calibrate()
    {
        const juce::ScopedLock lock(resultLock);
        if (published.status == Status::tracking && control.latest()
            && published.calibration != MouthCalibration::Phase::closed
            && published.calibration != MouthCalibration::Phase::open)
        {
            calibrationRequested.store(true);
        }
    }

private:
    struct Frame
    {
        juce::Image image;
        CameraControl::Clock::time_point capturedAt;
    };

    void setStatus(Status next)
    {
        const juce::ScopedLock lock(resultLock);
        control.clear();
        published = {};
        published.status = next;
    }

    void open()
    {
        setStatus(Status::starting);
        latestCapture.store(juce::Time::getMillisecondCounterHiRes());
        device = CameraFeed::open([this](juce::Image frame)
        {
            if (!frame.isValid())
                return;
            const auto capturedAt = CameraControl::Clock::now();
            latestCapture.store(juce::Time::getMillisecondCounterHiRes());
            {
                const juce::ScopedLock lock(frameLock);
                pendingFrame = { std::move(frame), capturedAt };
            }
            ready.signal();
        });
        if (device == nullptr || !startThread())
        {
            closeCapture();
            setStatus(Status::unavailable);
        }
    }

    void closeCapture()
    {
        // The listener stays alive until the camera has stopped delivering frames.
        // Inference and device destruction never take the audio thread's locks.
        signalThreadShouldExit();
        {
            const juce::ScopedLock lock(resultLock);
            control.clear();
        }
        device.reset();
        ready.signal();
        stopThread(-1);
        {
            const juce::ScopedLock lock(frameLock);
            pendingFrame = {};
        }
        calibrationRequested.store(false);
    }

    void run() override
    {
        try
        {
            FaceLandmarker landmarker;
            double lastObserved = 0.0;
            float smoothed = 0.0f;
            float smoothedRoundness = 0.0f;
            while (!threadShouldExit())
            {
                ready.wait(100);
                if (threadShouldExit())
                    break;

                Frame frame;
                {
                    const juce::ScopedLock lock(frameLock);
                    frame = std::exchange(pendingFrame, {});
                }
                if (!frame.image.isValid())
                    continue;

                const auto mouth = landmarker.findMouth(frame.image);
                const auto now = juce::Time::getMillisecondCounterHiRes();
                if (calibrationRequested.exchange(false))
                    calibration.start(now);
                calibration.step(mouth ? std::optional<float>(mouth->aperture) : std::nullopt, now);

                Snapshot result;
                result.range = calibration.range();
                result.calibration = calibration.phase();
                if (mouth)
                {
                    const auto level = result.range.normalise(mouth->aperture);
                    const auto elapsed = now - lastObserved;
                    const auto weight = static_cast<float>(1.0 - std::exp(-elapsed / 14.0));
                    smoothed += (level - smoothed) * weight;
                    smoothedRoundness += (mouth->roundness - smoothedRoundness) * weight;
                    lastObserved = now;
                    result.status = Status::tracking;
                    result.openness = smoothed;
                    result.roundness = smoothedRoundness;
                    result.preview = mouth->preview;
                }
                else
                {
                    result.status = Status::searching;
                    // Ignore a single delayed/missed detection to avoid blinking the preview.
                    if (now - lastObserved < 140.0)
                    {
                        const juce::ScopedLock lock(resultLock);
                        result.status = published.status;
                        result.openness = published.openness;
                        result.roundness = published.roundness;
                        result.preview = published.preview;
                    }
                    else
                    {
                        smoothed = 0.0f;
                        smoothedRoundness = 0.0f;
                    }
                }

                const juce::ScopedLock lock(resultLock);
                if (threadShouldExit())
                    break;
                if (mouth)
                    control.publish(smoothed * (0.75f + 0.25f * smoothedRoundness), frame.capturedAt);
                else if (result.status != Status::tracking)
                    control.clear();
                published = std::move(result);
            }
        }
        catch (const std::exception&)
        {
            setStatus(Status::modelError);
        }
    }

    CameraControl& control;
    juce::CriticalSection frameLock, resultLock;
    juce::WaitableEvent ready;
    Frame pendingFrame;
    Snapshot published;
    MouthCalibration calibration;
    std::atomic<bool> calibrationRequested { false };
    std::shared_ptr<int> request;
    std::unique_ptr<CameraFeed> device;
    std::atomic<double> latestCapture { 0.0 };
};

CameraTracker::CameraTracker(CameraControl& control) : impl(std::make_unique<Impl>(control)) {}
CameraTracker::~CameraTracker() = default;
void CameraTracker::start(MouthRange range) { impl->start(range); }
void CameraTracker::stop() { impl->stop(); }
CameraTracker::Snapshot CameraTracker::read() { return impl->read(); }
void CameraTracker::calibrate() { impl->calibrate(); }
