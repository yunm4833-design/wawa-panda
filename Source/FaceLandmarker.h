#pragma once

#include <juce_graphics/juce_graphics.h>

#include <memory>
#include <optional>

struct MouthObservation
{
    float aperture = 0.0f;
    float roundness = 0.0f;
    juce::Image preview;
};

// The inference context is created and used on the camera worker.
class FaceLandmarker
{
public:
    FaceLandmarker();
    ~FaceLandmarker();
    std::optional<MouthObservation> findMouth(const juce::Image& frame);

private:
    class Impl;
    std::unique_ptr<Impl> impl;
};
