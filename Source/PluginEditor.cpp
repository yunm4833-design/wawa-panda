#include "PluginEditor.h"

#if JUCE_MAC
 #include "CameraBridge.h"
#endif
#include "CameraTracker.h"
#include "PandaPortrait.h"
#include "PanelLookAndFeel.h"
#include "PluginProcessor.h"
#include "PrototypeLayout.h"

#include <BinaryData.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <optional>
#include <utility>

namespace
{
constexpr int editorWidth = 720;
constexpr int editorHeight = 420;
constexpr std::array<int, 8> zoomLevels {{
    WawaPandaAudioProcessor::minimumEditorZoom, 90, 100, 110, 125, 150, 175,
    WawaPandaAudioProcessor::maximumEditorZoom
}};

juce::String utf(const char* text) { return juce::String::fromUTF8(text); }

class CameraPreview final : public juce::Component
{
public:
    CameraPreview() { setInterceptsMouseClicks(false, false); }

    void update(juce::Image next)
    {
        if (image != next)
        {
            image = std::move(next);
            repaint();
        }
    }

    void paint(juce::Graphics& graphics) override
    {
        if (!image.isValid())
            return;
        const auto bounds = getLocalBounds().toFloat();
        juce::Path glass;
        glass.addEllipse(bounds);
        graphics.reduceClipRegion(glass);
        graphics.drawImage(image, bounds);
        graphics.setColour(juce::Colour(0xffb0d789));
        const auto target = bounds.withSizeKeepingCentre(bounds.getWidth() * 0.55f, bounds.getHeight() * 0.38f);
        for (const auto horizontal : { -1.0f, 1.0f })
            for (const auto vertical : { -1.0f, 1.0f })
            {
                const auto x = target.getCentreX() + target.getWidth() * 0.5f * horizontal;
                const auto y = target.getCentreY() + target.getHeight() * 0.5f * vertical;
                graphics.drawLine(x, y, x - 11.0f * horizontal, y, 1.5f);
                graphics.drawLine(x, y, x, y - 9.0f * vertical, 1.5f);
            }
    }

private:
    juce::Image image;
};

struct CameraText
{
    const char* status;
    const char* hint;
};

CameraText cameraText(CameraTracker::Status status, bool requested)
{
    using Status = CameraTracker::Status;
    switch (status)
    {
        case Status::inactive: return { requested ? "摄像头待启用" : "摄像头未开启",
                                        "点击圆窗启用摄像头" };
        case Status::requesting: return { "等待授权", "请查看系统摄像头提示" };
        case Status::starting: return { "正在连接", "正在启动本地识别" };
        case Status::searching: return { "未检测到人脸", "手动模式 · 请面向摄像头" };
        case Status::tracking: return { "正在识别", "" };
        case Status::denied: return { "摄像头未授权", "请在系统设置中授权" };
        case Status::hostPermissionMissing: return { "宿主权限不足", "请使用 Camera App" };
        case Status::unsupported: return { "摄像头不可用", "当前系统仅提供手动模式" };
        case Status::unavailable: return { "摄像头不可用", "请检查设备或系统权限" };
        case Status::disconnected: return { "摄像头已断开", "手动模式 · 点击摄像头重试" };
        case Status::modelError: return { "识别未启动", "请检查插件推理组件" };
        case Status::bridgeAwaiting: return { "摄像头待启用", "请在 Camera App 中启用" };
        case Status::bridgeUnavailable: return { "摄像头未连接", "请使用 Camera App" };
    }
    return { "", "" };
}

bool cameraSessionOpen(CameraTracker::Status status)
{
    using Status = CameraTracker::Status;
    return status == Status::requesting || status == Status::starting
        || status == Status::searching || status == Status::tracking;
}

void configureLabel(juce::Label& label, const juce::Font& font, juce::Colour colour, juce::Justification alignment)
{
    label.setFont(font);
    label.setColour(juce::Label::textColourId, colour);
    label.setJustificationType(alignment);
    label.setBorderSize(juce::BorderSize<int>(0));
    label.setInterceptsMouseClicks(false, false);
}

struct DialDescription
{
    const char* parameter;
    const char* chinese;
    const char* english;
    const char* unit;
    double displayScale;
    int minimumDecimals;
    int decimals;
};

const std::array<DialDescription, 6> dials {{
    { WahParameterID::sweepRange,  "哇度",   "Sweep Range", " kHz", 0.001, 2, 2 },
    { WahParameterID::resonance,   "共鸣",   "Resonance",   " Q",   1.0,   1, 2 },
    { WahParameterID::mix,         "干湿",   "Mix",         "%",    1.0,   0, 1 },
    { WahParameterID::sensitivity, "灵敏度", "Sensitivity", "%",    1.0,   0, 0 },
    { WahParameterID::attack,      "起音",   "Attack",      " ms",  1.0,   0, 0 },
    { WahParameterID::release,     "释放",   "Release",     " ms",  1.0,   0, 0 }
}};

class DialControl final
{
public:
    DialControl(juce::Component& parent, juce::AudioProcessorValueTreeState& state,
                const PanelLookAndFeel& look, std::size_t index)
        : description(dials[index])
    {
        const auto& placement = PrototypeLayout::dials[index];
        const auto large = index < 3;
        const auto title = utf(description.chinese) + " / " + description.english;

        control.setComponentID(description.parameter);
        control.setName(title);
        control.setTitle(title);
        control.setTooltip(title);
        control.setWantsKeyboardFocus(true);
        control.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        control.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                     juce::MathConstants<float>::pi * 2.75f, true);
        control.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        control.setMouseDragSensitivity(large ? 150 : 125);
        control.setBounds(placement.knob);

        configureLabel(value, look.numberFont(large ? 22.0f : 19.5f),
                       large ? PanelColour::value : PanelColour::fineValue, juce::Justification::centredLeft);
        value.setBounds(placement.display.withWidth(large ? 116 : 74));
        parent.addAndMakeVisible(control);
        parent.addAndMakeVisible(value);

        control.onValueChange = [this] { refresh(); };
        attachment.emplace(state, description.parameter, control);
        if (const auto* parameter = state.getParameter(description.parameter))
            control.setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));
        refresh();
    }

private:
    void refresh()
    {
        const auto scaled = control.getValue() * description.displayScale;
        const auto digits = juce::approximatelyEqual(scaled, std::round(scaled))
            ? description.minimumDecimals : description.decimals;
        auto number = juce::String(scaled, digits);
        if (digits > description.minimumDecimals && number.endsWithChar('0'))
            number = number.dropLastCharacters(1);

        value.setText(number + description.unit, juce::dontSendNotification);
    }

    const DialDescription& description;
    juce::Slider control;
    juce::Label value;
    std::optional<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};
}

class WawaPandaAudioProcessorEditor::Panel final : public juce::Component, private juce::Timer
{
public:
    Panel(WawaPandaAudioProcessor& owner, WawaPandaAudioProcessorEditor& editor)
        : processor(owner), tracker(owner.getCameraControl())
       #if JUCE_MAC
        , cameraBridge(owner.getCameraControl())
       #endif
    {
        using namespace PrototypeLayout;

        setLookAndFeel(&look);
        setSize(width, height);
        portraitView.setBounds(portrait);
        addAndMakeVisible(portraitView);

        auto& state = processor.getParametersForEditor();
        for (std::size_t index = 0; index < controls.size(); ++index)
            controls[index] = std::make_unique<DialControl>(*this, state, look, index);

        configureLabel(frequencyReadout, look.numberFont(22.0f), juce::Colour(0xff983b2f),
                       juce::Justification::centredRight);
        frequencyReadout.setTitle(utf("中心频率 / Centre frequency"));
        frequencyReadout.setBounds(frequency.withLeft(frequency.getRight() - 110));
        addAndMakeVisible(frequencyReadout);

        configureLabel(cameraStatus, look.textFont(20.0f), juce::Colour(0xff4a3831),
                       juce::Justification::centredLeft);
        configureLabel(cameraHint, look.textFont(18.0f), juce::Colour(0xff5b4b3e),
                       juce::Justification::centred);
        configureLabel(cameraPrivacy, look.textFont(15.5f), juce::Colour(0xff5b4b3e),
                       juce::Justification::centred);
        cameraStatus.setComponentID("camera-status");
        cameraHint.setComponentID("camera-hint");
        cameraStatus.setBounds(trackingStatus.withWidth(142));
        cameraHint.setBounds(trackingHelp.withHeight(23));
        cameraPrivacy.setBounds(trackingHelp.withY(trackingHelp.getY() + 25).withHeight(22));
        cameraPrivacy.setText(utf("本地处理 · 不保存或上传"), juce::dontSendNotification);
        addAndMakeVisible(cameraStatus);
        addAndMakeVisible(cameraHint);
        addAndMakeVisible(cameraPrivacy);

        manualSlider.setName("Manual Position");
        manualSlider.setTitle(utf("哇音踏板 / Manual Position"));
        manualSlider.setComponentID(WahParameterID::manualPosition);
        manualSlider.setWantsKeyboardFocus(true);
        manualSlider.setSliderStyle(juce::Slider::LinearHorizontal);
        manualSlider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        manualSlider.setBounds(manual);
        addAndMakeVisible(manualSlider);
        manualBinding.emplace(state, WahParameterID::manualPosition, manualSlider);
        if (const auto* parameter = state.getParameter(WahParameterID::manualPosition))
            manualSlider.setDoubleClickReturnValue(true, parameter->convertFrom0to1(parameter->getDefaultValue()));

        configureButton(manualMode, "manual-mode", utf("手动 / MANUAL"), manualButton);
        configureButton(cameraMode, "camera-mode", utf("摄像头 / CAMERA"), cameraButton);
        configureButton(calibrationButton, "calibrate", utf("开口校准"), calibrate);
        cameraPreview.setBounds(trackingFrame.reduced(10));
        addAndMakeVisible(cameraPreview);
        configureButton(cameraWindow, "camera-frame", utf("摄像头圆窗"), trackingFrame);
        calibrationButton.setTitle(utf("摄像头识别启用后可校准"));
        calibrationButton.setEnabled(false);

        manualMode.setToggleable(true);
        cameraMode.setToggleable(true);
        modeBinding.emplace(*state.getParameter(WahParameterID::mode),
                            [this](float value) { updateMode(value >= 0.5f); });
        manualMode.onClick = [this] { modeBinding->setValueAsCompleteGesture(0.0f); };
        cameraMode.onClick = [this] { startCamera(); };
        cameraWindow.onClick = [this]
        {
            if (cameraSessionOpen(cameraStatusValue))
                modeBinding->setValueAsCompleteGesture(0.0f);
            else
                startCamera();
        };
        calibrationButton.onClick = [this]
        {
           #if JUCE_MAC
            if (cameraBridge.active())
            {
                cameraBridge.calibrate();
                return;
            }
           #endif
            tracker.calibrate();
        };
        modeBinding->sendInitialUpdate();

        auto zoomArea = zoomBounds.reduced(2);
        const auto outBounds = zoomArea.removeFromLeft(42);
        const auto inBounds = zoomArea.removeFromRight(42);
        configureButton(zoomOut, "zoom-out", utf("−"), outBounds);
        configureButton(zoomIn, "zoom-in", "+", inBounds);
        configureButton(zoomReset, "zoom-reset", "100%", zoomArea);
        zoomOut.setTitle(utf("缩小界面 / Zoom out"));
        zoomIn.setTitle(utf("放大界面 / Zoom in"));
        zoomReset.setTitle(utf("还原大小 / Reset zoom"));
        zoomOut.onClick = [&editor] { editor.changeZoom(false); };
        zoomIn.onClick = [&editor] { editor.changeZoom(true); };
        zoomReset.onClick = [&editor] { editor.resizeForZoom(100); };

        mixParameter = state.getRawParameterValue(WahParameterID::mix);
        sweepParameter = state.getRawParameterValue(WahParameterID::sweepRange);
        updateAnimation();
    }

    ~Panel() override
    {
        stopTimer();
        setLookAndFeel(nullptr);
    }

    void visibilityChanged() override
    {
        if (isVisible())
            startTimerHz(60);
        else
        {
            stopTimer();
            stopCamera();
            refreshCamera();
        }
    }

    void paint(juce::Graphics& g) override
    {
        g.drawImage(background, getLocalBounds().toFloat());
        const auto dot = statusDot.toFloat();
        g.setColour(dotColour.withAlpha(0.15f));
        g.fillEllipse(dot.expanded(3.0f));
        g.setColour(dotColour);
        g.fillEllipse(dot);
        g.setColour(juce::Colour(0x5fcdb89b));
        g.fillRoundedRectangle(zoomBounds.toFloat(), 7.0f);
        g.setColour(juce::Colour(0xffb39a77));
        g.drawRoundedRectangle(zoomBounds.toFloat(), 7.0f, 1.0f);
    }

    void setZoomDisplay(int percentage)
    {
        zoomReset.setButtonText(juce::String(percentage) + "%");
        zoomOut.setEnabled(percentage > zoomLevels.front());
        zoomIn.setEnabled(percentage < zoomLevels.back());
    }

private:
    void configureButton(juce::TextButton& button, const char* id, const juce::String& text, juce::Rectangle<int> bounds)
    {
        button.setComponentID(id);
        button.setButtonText(text);
        button.setTitle(text);
        button.setBounds(bounds);
        addAndMakeVisible(button);
    }

    void updateMode(bool camera)
    {
        cameraRequested = camera;
        manualMode.setToggleState(!camera, juce::dontSendNotification);
        cameraMode.setToggleState(camera, juce::dontSendNotification);
        if (!camera)
            stopCamera();
        refreshCamera();
    }

    void stopCamera()
    {
       #if JUCE_MAC
        cameraBridge.stop();
       #endif
        tracker.stop();
    }

    void startCamera()
    {
        modeBinding->setValueAsCompleteGesture(1.0f);
       #if JUCE_MAC
        const auto app = juce::File::getSpecialLocation(juce::File::globalApplicationsDirectory)
            .getChildFile("WAWA PANDA Camera.app");
        if (cameraBridge.active())
        {
            app.startAsProcess();
            return;
        }
       #endif
        tracker.start(processor.getMouthRange());
       #if JUCE_MAC
        if (tracker.read().status == CameraTracker::Status::hostPermissionMissing && app.isDirectory())
        {
            tracker.stop();
            cameraBridge.start();
            app.startAsProcess();
        }
       #endif
        refreshCamera();
    }

    CameraTracker::Snapshot refreshCamera()
    {
        using Phase = MouthCalibration::Phase;
        using Status = CameraTracker::Status;
       #if JUCE_MAC
        auto state = cameraBridge.active() ? cameraBridge.read() : tracker.read();
       #else
        auto state = tracker.read();
       #endif
        cameraStatusValue = state.status;
        const auto live = state.status == Status::tracking;
        const auto text = cameraText(state.status, cameraRequested);
        cameraStatus.setText(utf(text.status), juce::dontSendNotification);

        auto hint = utf(text.hint);
        switch (state.calibration)
        {
            case Phase::closed: hint = utf("轻闭嘴唇并保持"); break;
            case Phase::open: hint = utf("请尽量张嘴并保持"); break;
            case Phase::complete:
                if (lastCalibrationPhase != Phase::complete)
                    processor.setMouthRange(state.range);
                break;
            case Phase::insufficient: hint = utf("开口幅度太小，请重试"); break;
            case Phase::faceLost: hint = utf("校准中断，请重试"); break;
            case Phase::idle: break;
        }
        if (live && hint.isEmpty())
        {
            hint = utf(state.calibration == Phase::complete ? "已校准 · 张口 " : "张口 ");
            hint += juce::String(juce::roundToInt(state.openness * 100.0f)) + "%";
            if (state.calibration != Phase::complete)
                hint += utf("  圆唇 ") + juce::String(juce::roundToInt(state.roundness * 100.0f)) + "%";
        }
        cameraHint.setText(hint, juce::dontSendNotification);
        lastCalibrationPhase = state.calibration;
        calibrationButton.setEnabled(live && state.calibration != Phase::closed && state.calibration != Phase::open);
        cameraPreview.update(state.preview);

        const auto colour = live ? juce::Colour(0xff6b8e4e)
            : state.status == Status::starting || state.status == Status::requesting ? juce::Colour(0xffd9a441)
                                                                                     : PanelColour::red;
        if (colour != dotColour)
        {
            dotColour = colour;
            repaint(statusDot.expanded(4));
        }
        return state;
    }

    void updateAnimation()
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto visual = processor.getWahVisualState();
        if (visual.revision != lastRevision)
        {
            lastRevision = visual.revision;
            lastAudioUpdate = now;
        }

        const auto camera = refreshCamera();
        const auto cameraPosition = processor.readCameraPosition();
        const auto tracking = camera.status == CameraTracker::Status::tracking && cameraPosition.has_value();
        const auto manual = static_cast<float>(manualSlider.getValue() / 100.0);

        // 音频处理时显示实际扫频，未处理音频时预览当前输入。
        const auto hasAudio = now - lastAudioUpdate < 150.0;
        const auto position = hasAudio ? visual.position : cameraPosition.value_or(manual);
        // 摄像头模式只改变滑杆绘制位置，保存的手动值和宿主自动化仍由附件控制。
        look.setPedalDisplayPosition(manualSlider, cameraRequested ? std::optional<float>{ position } : std::nullopt);
        const auto hz = hasAudio ? visual.frequencyHz : WahFilter::centreFrequency(
            sweepParameter->load(std::memory_order_relaxed), position);
        const auto formatted = hz >= 1000.0 ? juce::String(hz * 0.001, 2) + " kHz"
                                             : juce::String(juce::roundToInt(hz)) + " Hz";
        if (frequencyReadout.getText() != formatted)
            frequencyReadout.setText(formatted, juce::dontSendNotification);

        const auto asleep = cameraRequested && camera.status != CameraTracker::Status::inactive && !tracking;
        portraitView.updatePose(tracking ? camera.openness : position,
                                mixParameter->load(std::memory_order_relaxed) > 0.1f ? position : 0.0f, asleep, now);
    }

    void timerCallback() override
    {
        if (isShowing())
            updateAnimation();
        else if (cameraSessionOpen(cameraStatusValue)
                #if JUCE_MAC
                 || cameraBridge.active()
                #endif
        )
        {
            stopCamera();
            refreshCamera();
        }
    }

    WawaPandaAudioProcessor& processor;
    PanelLookAndFeel look;
    PandaPortrait portraitView;
    CameraTracker tracker;
   #if JUCE_MAC
    CameraBridgeClient cameraBridge;
   #endif
    CameraPreview cameraPreview;
    juce::Image background = juce::ImageCache::getFromMemory(WawaArt::Panel_png, WawaArt::Panel_pngSize);
    std::array<std::unique_ptr<DialControl>, dials.size()> controls;
    juce::Label frequencyReadout, cameraStatus, cameraHint, cameraPrivacy;
    juce::Slider manualSlider;
    juce::TextButton manualMode, cameraMode, calibrationButton, cameraWindow;
    const juce::Rectangle<int> zoomBounds { PrototypeLayout::width - 217, 48, 163, 44 };
    juce::TextButton zoomOut, zoomReset, zoomIn;
    std::optional<juce::AudioProcessorValueTreeState::SliderAttachment> manualBinding;
    std::optional<juce::ParameterAttachment> modeBinding;
    const std::atomic<float>* mixParameter = nullptr;
    const std::atomic<float>* sweepParameter = nullptr;
    const juce::Rectangle<int> statusDot { PrototypeLayout::trackingStatus.getX() - 14,
                                          PrototypeLayout::trackingStatus.getCentreY() - 3, 7, 7 };
    juce::Colour dotColour = PanelColour::red;
    CameraTracker::Status cameraStatusValue = CameraTracker::Status::inactive;
    MouthCalibration::Phase lastCalibrationPhase = MouthCalibration::Phase::idle;
    bool cameraRequested = false;
    std::uint32_t lastRevision = 0;
    double lastAudioUpdate = -1000.0;
};

WawaPandaAudioProcessorEditor::WawaPandaAudioProcessorEditor(WawaPandaAudioProcessor& owner)
    : AudioProcessorEditor(owner), ownerProcessor(owner), panel(std::make_unique<Panel>(owner, *this))
{
    const auto savedZoom = ownerProcessor.getEditorZoom();
    setOpaque(true);
    addAndMakeVisible(*panel);
    setResizable(true, true);
    setResizeLimits(editorWidth * zoomLevels.front() / 100, editorHeight * zoomLevels.front() / 100,
                    editorWidth * zoomLevels.back() / 100, editorHeight * zoomLevels.back() / 100);
    getConstrainer()->setFixedAspectRatio(static_cast<double>(editorWidth) / editorHeight);
    resizeForZoom(savedZoom);
}

WawaPandaAudioProcessorEditor::~WawaPandaAudioProcessorEditor() = default;

void WawaPandaAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff211e1a));
}

int WawaPandaAudioProcessorEditor::currentZoom() const noexcept
{
    return juce::roundToInt(100.0 * juce::jmin(static_cast<double>(getWidth()) / editorWidth,
                                            static_cast<double>(getHeight()) / editorHeight));
}

void WawaPandaAudioProcessorEditor::changeZoom(bool zoomIn)
{
    const auto percentage = currentZoom();
    if (zoomIn)
    {
        const auto next = std::upper_bound(zoomLevels.begin(), zoomLevels.end(), percentage);
        if (next != zoomLevels.end())
            resizeForZoom(*next);
    }
    else
    {
        const auto previous = std::lower_bound(zoomLevels.begin(), zoomLevels.end(), percentage);
        if (previous != zoomLevels.begin())
            resizeForZoom(*std::prev(previous));
    }
}

void WawaPandaAudioProcessorEditor::resizeForZoom(int percentage)
{
    // 由 JUCE 通知宿主变更编辑器尺寸，并保持与角落拖拽相同的纵横比。
    const auto constrained = juce::jlimit(zoomLevels.front(), zoomLevels.back(), percentage);
    setSize(editorWidth * constrained / 100, editorHeight * constrained / 100);
}

void WawaPandaAudioProcessorEditor::resized()
{
    if (panel == nullptr || getWidth() <= 0 || getHeight() <= 0)
        return;

    const auto width = static_cast<float>(getWidth());
    const auto height = static_cast<float>(getHeight());
    const auto baseWidth = static_cast<float>(PrototypeLayout::width);
    const auto baseHeight = static_cast<float>(PrototypeLayout::height);
    const auto scale = juce::jmin(width / baseWidth, height / baseHeight);

    // 保持原型的画板比例，宿主仍使用现有窗口约束。
    panel->setTransform(juce::AffineTransform::scale(scale)
                            .translated((width - baseWidth * scale) * 0.5f, (height - baseHeight * scale) * 0.5f));
    const auto percentage = currentZoom();
    panel->setZoomDisplay(percentage);
    ownerProcessor.setEditorZoom(percentage);
}
