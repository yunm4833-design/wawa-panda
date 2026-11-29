#include "CameraFeed.h"

#include <utility>

#if JUCE_WINDOWS
 #include <juce_video/juce_video.h>
 #include <objbase.h>

namespace
{
class DirectShowFeed final : public CameraFeed, private juce::CameraDevice::Listener
{
public:
    explicit DirectShowFeed(Receiver onFrame) : receiver(std::move(onFrame)) {}

    ~DirectShowFeed() override
    {
        // Stop capture before destroying the listener and release our COM reference on this thread.
        device.reset();
        if (SUCCEEDED(com))
            CoUninitialize();
    }

    bool start()
    {
        if (FAILED(com) && com != RPC_E_CHANGED_MODE)
            return false;

        const auto names = juce::CameraDevice::getAvailableDevices();
        if (names.isEmpty())
            return false;

        auto index = 0;
        for (int i = 0; i < names.size(); ++i)
            if (names[i].containsIgnoreCase("integrated") || names[i].containsIgnoreCase("built-in")
                || names[i].containsIgnoreCase("internal"))
            {
                index = i;
                break;
            }

        device.reset(juce::CameraDevice::openDevice(index, 128, 64, 640, 480, false));
        if (device == nullptr)
            device.reset(juce::CameraDevice::openDevice(index, 128, 64, 1920, 1080, false));
        if (device == nullptr)
            return false;
        device->addListener(this);
        return true;
    }

private:
    void imageReceived(const juce::Image& image) override { receiver(image); }

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Receiver receiver;
    std::unique_ptr<juce::CameraDevice> device;
};
}
#endif

std::unique_ptr<CameraFeed> CameraFeed::open(Receiver receiver)
{
   #if JUCE_WINDOWS
    auto feed = std::make_unique<DirectShowFeed>(std::move(receiver));
    if (feed->start())
        return feed;
   #else
    juce::ignoreUnused(receiver);
   #endif
    return {};
}
