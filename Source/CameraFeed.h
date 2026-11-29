#pragma once

#include <juce_graphics/juce_graphics.h>

#include <functional>
#include <memory>

class CameraFeed
{
public:
    using Receiver = std::function<void(juce::Image)>;

    virtual ~CameraFeed() = default;
    static std::unique_ptr<CameraFeed> open(Receiver);
};
