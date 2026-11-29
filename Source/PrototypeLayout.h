#pragma once

#include <juce_graphics/juce_graphics.h>
#include <array>

// 从原型的桌面版式导出。所有矩形以底板左上角为原点。
namespace PrototypeLayout
{
inline constexpr int width = 1176;
inline constexpr int height = 688;

inline const juce::Rectangle<int> portrait { 302, 83, 553, 452 };
inline const juce::Rectangle<int> face { 408, 145, 342, 342 };
inline const juce::Rectangle<int> trackingFrame { 90, 262, 160, 160 };
inline const juce::Rectangle<int> trackingStatus { 123, 436, 108, 25 };
inline const juce::Rectangle<int> trackingHelp { 57, 469, 226, 28 };
inline const juce::Rectangle<int> frequency { 682, 472, 60, 25 };
inline const juce::Rectangle<int> manual { 415, 501, 327, 16 };
inline const juce::Rectangle<int> calibrate { 771, 582, 120, 43 };
inline const juce::Rectangle<int> manualButton { 909, 584, 82, 39 };
inline const juce::Rectangle<int> cameraButton { 994, 584, 99, 39 };

struct Dial
{
    juce::Rectangle<int> knob;
    juce::Rectangle<int> display;
};

inline const std::array<Dial, 6> dials {{
    { { 884, 207, 84, 84 }, { 981, 263, 118, 25 } },
    { { 884, 304, 84, 84 }, { 981, 360, 101, 25 } },
    { { 884, 401, 84, 84 }, { 981, 457, 55, 25 } },
    { { 79, 577, 53, 53 }, { 137, 616, 87, 22 } },
    { { 252, 577, 53, 53 }, { 310, 616, 56, 22 } },
    { { 394, 577, 53, 53 }, { 452, 616, 62, 22 } }
}};
}
