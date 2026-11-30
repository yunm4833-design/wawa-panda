#include "PanelLookAndFeel.h"

#include <BinaryData.h>

namespace
{
juce::Image load(const void* data, int size)
{
    return juce::ImageCache::getFromMemory(data, size);
}

juce::Rectangle<float> square(juce::Point<float> centre, float edge)
{
    return juce::Rectangle<float>(edge, edge).withCentre(centre);
}
}

PanelLookAndFeel::PanelLookAndFeel()
    : sans(juce::Typeface::createSystemTypefaceFor(WawaArt::PanelSans_otf, WawaArt::PanelSans_otfSize)),
      numbers(juce::Typeface::createSystemTypefaceFor(WawaArt::DMSansBold_ttf, WawaArt::DMSansBold_ttfSize)),
      largeDial(load(WawaArt::DialLarge_png, WawaArt::DialLarge_pngSize)),
      smallDial(load(WawaArt::DialSmall_png, WawaArt::DialSmall_pngSize)),
      manualOn(load(WawaArt::ManualOn_png, WawaArt::ManualOn_pngSize)),
      manualOff(load(WawaArt::ManualOff_png, WawaArt::ManualOff_pngSize)),
      cameraOn(load(WawaArt::CameraOn_png, WawaArt::CameraOn_pngSize)),
      cameraOff(load(WawaArt::CameraOff_png, WawaArt::CameraOff_pngSize)),
      calibration(load(WawaArt::Calibration_png, WawaArt::Calibration_pngSize))
{
}

juce::Font PanelLookAndFeel::textFont(float height) const
{
    return juce::Font(juce::FontOptions(sans).withHeight(height));
}

juce::Font PanelLookAndFeel::numberFont(float height) const
{
    return juce::Font(juce::FontOptions(numbers).withHeight(height));
}

void PanelLookAndFeel::setPedalDisplayPosition(juce::Slider& slider, std::optional<float> position)
{
    if (position == pedalDisplayPosition)
        return;

    pedalDisplayPosition = position;
    slider.repaint();
}

void PanelLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                       float position, float start, float end, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat();
    const auto centre = area.getCentre();
    const auto large = width >= 70;
    const auto& artwork = large ? largeDial : smallDial;
    const auto angle = juce::jmap(position, start, end);
    const auto radius = area.getWidth() * 0.5f - (large ? 7.0f : 4.7f);

    if (position > 0.0f)
    {
        juce::Path progress;
        progress.addCentredArc(centre.x, centre.y, radius, radius, 0.0f, start, angle, true);
        g.setColour(PanelColour::red);
        g.strokePath(progress, juce::PathStrokeType(1.25f));
    }

    g.setOpacity(1.0f);
    g.drawImageTransformed(artwork,
        juce::AffineTransform::scale(area.getWidth() / static_cast<float>(artwork.getWidth()),
                                    area.getHeight() / static_cast<float>(artwork.getHeight()))
            .translated(area.getX(), area.getY())
            .rotated(angle, centre.x, centre.y));

    if (slider.hasKeyboardFocus(false))
    {
        g.setColour(PanelColour::red);
        g.drawEllipse(area.reduced(1.0f), 1.2f);
    }
}

void PanelLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                       float position, float minimum, float maximum,
                                       juce::Slider::SliderStyle style, juce::Slider& slider)
{
    if (style != juce::Slider::LinearHorizontal)
    {
        juce::LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, position, minimum, maximum, style, slider);
        return;
    }

    const auto track = slider.getLocalBounds().toFloat().withSizeKeepingCentre(
        static_cast<float>(slider.getWidth()), 5.0f);
    const auto displayedPosition = pedalDisplayPosition
        ? slider.getPositionOfValue(juce::jmap(static_cast<double>(*pedalDisplayPosition), slider.getMinimum(), slider.getMaximum()))
        : position;
    const auto thumb = juce::jlimit(track.getX() + 6.0f, track.getRight() - 6.0f, displayedPosition);
    g.setColour(juce::Colour(0xffbaaa8e));
    g.fillRoundedRectangle(track, 2.5f);
    g.setColour(PanelColour::red);
    g.fillRoundedRectangle(track.withRight(thumb), 2.5f);

    const auto point = juce::Point<float>(thumb, track.getCentreY());
    g.setColour(juce::Colour(0x75523a2c));
    g.fillEllipse(square(point.translated(0.0f, 1.0f), 14.0f));
    g.setColour(PanelColour::paper);
    g.fillEllipse(square(point, 13.0f));
    g.setColour(PanelColour::red);
    g.fillEllipse(square(point, 9.0f));
    if (slider.hasKeyboardFocus(false))
        g.drawRoundedRectangle(track.expanded(1.0f, 5.0f), 4.0f, 1.0f);
}

void PanelLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                           const juce::Colour&, bool highlighted, bool)
{
    const auto& id = button.getComponentID();
    const auto on = button.getToggleState();
    const juce::Image* artwork = nullptr;
    if (id == "manual-mode")
        artwork = on ? &manualOn : &manualOff;
    else if (id == "camera-mode")
        artwork = on ? &cameraOn : &cameraOff;
    else if (id == "calibrate")
        artwork = &calibration;

    const auto bounds = button.getLocalBounds().toFloat();
    if (id.startsWith("zoom-"))
    {
        if (highlighted && button.isEnabled())
        {
            g.setColour(PanelColour::paper.withAlpha(0.77f));
            g.fillRoundedRectangle(bounds.reduced(1.0f), 4.0f);
        }
        if (id == "zoom-reset")
        {
            g.setColour(juce::Colour(0xffb39a77).withAlpha(0.65f));
            g.drawLine(bounds.getX(), 8.0f, bounds.getX(), bounds.getBottom() - 8.0f, 1.0f);
            g.drawLine(bounds.getRight(), 8.0f, bounds.getRight(), bounds.getBottom() - 8.0f, 1.0f);
        }
    }

    if (artwork != nullptr)
    {
        g.setOpacity(button.isEnabled() ? 1.0f : 0.62f);
        g.drawImage(*artwork, bounds);
    }

    if (button.hasKeyboardFocus(false) || (highlighted && button.isEnabled()))
    {
        g.setColour(PanelColour::red.withAlpha(button.hasKeyboardFocus(false) ? 1.0f : 0.38f));
        if (id == "camera-frame")
            g.drawEllipse(bounds.reduced(1.0f), 1.2f);
        else
            g.drawRoundedRectangle(bounds.reduced(1.0f), 4.0f, 1.2f);
    }
}

void PanelLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool, bool)
{
    // 模式按钮的文字在图层里。缩放控件显示当前宿主窗口比例。
    const auto& id = button.getComponentID();
    if (id.startsWith("zoom-"))
    {
        g.setFont(numberFont(id == "zoom-reset" ? 22.0f : 27.0f));
        g.setColour(PanelColour::ink.withAlpha(button.isEnabled() ? 1.0f : 0.37f));
        g.drawText(button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, false);
    }
}
