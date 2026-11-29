#include "PandaPortrait.h"

#include "PrototypeLayout.h"

#include <BinaryData.h>
#include <cmath>

namespace
{
constexpr float roundThreshold = 0.46f;

juce::Image load(const void* data, int size)
{
    return juce::ImageCache::getFromMemory(data, size);
}
}

PandaPortrait::PandaPortrait()
    : sun(load(WawaArt::Sun_png, WawaArt::Sun_pngSize)),
      idleFace(load(WawaArt::Face_png, WawaArt::Face_pngSize)),
      activeFace(load(WawaArt::FaceActive_png, WawaArt::FaceActive_pngSize)),
      sleepingFace(load(WawaArt::FaceSleep_png, WawaArt::FaceSleep_pngSize)),
      mouth(load(WawaArt::Mouth_png, WawaArt::Mouth_pngSize)),
      waves { load(WawaArt::Ink1_png, WawaArt::Ink1_pngSize),
              load(WawaArt::Ink2_png, WawaArt::Ink2_pngSize),
              load(WawaArt::Ink3_png, WawaArt::Ink3_pngSize) }
{
    setInterceptsMouseClicks(false, false);
}

void PandaPortrait::updatePose(float position, float activation, bool cameraPending, double nowMs)
{
    const auto open = juce::jlimit(0.0f, 1.0f, position);
    const auto newActive = activation >= roundThreshold;
    const auto newSleeping = cameraPending && open < 0.065f;

    if (std::abs(open - mouthOpen) < 0.001f && newActive == active && newSleeping == sleeping
        && !newActive && !newSleeping)
    {
        return;
    }

    mouthOpen = open;
    active = newActive;
    sleeping = newSleeping;
    wavePhase = static_cast<float>(std::fmod(nowMs / (sleeping ? 3000.0 : 2000.0), 1.0));
    repaint();
}

void PandaPortrait::paint(juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    for (std::size_t index = 0; index < waves.size(); ++index)
    {
        const auto phase = std::fmod(wavePhase + 1.0f - 0.095f * static_cast<float>(index), 1.0f);
        const auto scale = active ? 0.91f + phase * 0.21f : 1.0f;
        const auto opacity = active ? 0.44f + 0.56f * std::sin(phase * juce::MathConstants<float>::pi) : 1.0f;
        g.setOpacity(opacity);
        g.drawImage(waves[index], area.withSizeKeepingCentre(area.getWidth() * scale, area.getHeight() * scale));
    }

    g.setOpacity(1.0f);
    g.drawImage(sun, area);

    // 沿用网页的熊猫素材及位置比例。金眼、抬眉、眼睑为原型渲染的透明图层。
    auto pose = PrototypeLayout::face.translated(-PrototypeLayout::portrait.getX(),
                                                  -PrototypeLayout::portrait.getY()).toFloat();
    if (sleeping)
    {
        const auto breath = 0.5f - 0.5f * std::cos(wavePhase * juce::MathConstants<float>::twoPi);
        const auto size = pose.getWidth() * (1.0f - breath * 0.013f);
        pose = pose.withSizeKeepingCentre(size, size).translated(0.0f, breath * 3.0f);
    }

    const auto& face = sleeping ? sleepingFace : active ? activeFace : idleFace;
    g.drawImage(face, pose);

    const auto width = pose.getWidth() * (0.08f + mouthOpen * 0.12f);
    const auto height = pose.getHeight() * (0.015f + mouthOpen * 0.17f);
    g.drawImage(mouth, { pose.getCentreX() - width * 0.5f, pose.getY() + pose.getHeight() * 0.70f - height * 0.19f,
                         width, height });
}
