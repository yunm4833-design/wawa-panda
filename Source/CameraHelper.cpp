#include "CameraBridge.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>

namespace
{
juce::String text(const char* value) { return juce::String::fromUTF8(value); }

juce::PropertiesFile::Options cameraSettings()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "WAWA PANDA Camera";
    options.filenameSuffix = "settings";
    options.folderName = "WAWA PANDA";
    options.osxLibrarySubFolder = "Application Support";
    return options;
}

class CameraPanel final : public juce::Component, private juce::Timer
{
public:
    CameraPanel()
    {
        description.setText(text("摄像头画面在本机识别，只向插件发送嘴形数值。"), juce::dontSendNotification);
        description.setColour(juce::Label::textColourId, juce::Colours::black);
        status.setColour(juce::Label::textColourId, juce::Colours::black);
        addAndMakeVisible(description);
        addAndMakeVisible(status);
        for (auto* button : { &start, &stopCapture, &calibrate })
            addAndMakeVisible(*button);

        start.onClick = [this]
        {
            lastClient = CameraControl::Clock::now();
            tracker.start({ static_cast<float>(settings.getDoubleValue("closed", 0.025)),
                            static_cast<float>(settings.getDoubleValue("open", 0.45)) });
        };
        stopCapture.onClick = [this] { tracker.stop(); };
        calibrate.onClick = [this] { tracker.calibrate(); };
        setSize(420, 295);
        listening = server.listen();
        timerCallback();
        startTimerHz(60);
    }

    ~CameraPanel() override { stopTimer(); }

    void resized() override
    {
        auto bounds = getLocalBounds().reduced(20);
        description.setBounds(bounds.removeFromTop(24));
        auto buttons = bounds.removeFromBottom(34);
        const auto width = buttons.getWidth() / 3;
        start.setBounds(buttons.removeFromLeft(width).reduced(3, 0));
        stopCapture.setBounds(buttons.removeFromLeft(width).reduced(3, 0));
        calibrate.setBounds(buttons.reduced(3, 0));
        status.setBounds(bounds.removeFromBottom(30));
        previewBounds = bounds.withSizeKeepingCentre(144, 144);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xfff5efe0));
        g.setColour(juce::Colour(0xff27211d));
        g.fillEllipse(previewBounds.toFloat());
        if (preview.isValid())
        {
            juce::Path circle;
            circle.addEllipse(previewBounds.toFloat());
            g.reduceClipRegion(circle);
            g.drawImage(preview, previewBounds.toFloat());
        }
    }

private:
    void timerCallback() override
    {
        using Status = CameraTracker::Status;
        using Phase = MouthCalibration::Phase;
        using namespace std::chrono_literals;

        const auto connected = server.hasRecentClient();
        const auto now = CameraControl::Clock::now();
        if (connected)
            lastClient = now;
        auto state = tracker.read();
        if (state.status != Status::inactive && now - lastClient > 3s)
        {
            // 切回手动或关闭最后一个插件窗口后，停止摄像头。
            tracker.stop();
            state = {};
        }
        if (server.takeCalibrationRequest())
            tracker.calibrate();
        if (state.calibration == Phase::complete && lastPhase != Phase::complete)
        {
            settings.setValue("closed", static_cast<double>(state.range.closed));
            settings.setValue("open", static_cast<double>(state.range.open));
        }
        lastPhase = state.calibration;
        server.publish(state, control);

        const auto busy = state.status == Status::requesting || state.status == Status::starting;
        const auto live = state.status == Status::tracking;
        const auto capturing = busy || live || state.status == Status::searching;
        const auto calibrating = state.calibration == Phase::closed || state.calibration == Phase::open;
        start.setEnabled(listening && connected && !capturing);
        stopCapture.setEnabled(capturing);
        calibrate.setEnabled(live && !calibrating);

        const char* message = "请先在 Logic 插件中点击「摄像头」。";
        if (!listening) message = "本机通信端口不可用。请关闭其它 WAWA PANDA Camera 实例后重试。";
        else if (state.calibration == Phase::closed) message = "轻闭嘴唇并保持";
        else if (state.calibration == Phase::open) message = "请尽量张嘴并保持";
        else if (live && state.calibration == Phase::complete) message = "已校准 · 正在识别";
        else if (state.calibration == Phase::insufficient) message = "开口幅度太小，请重试";
        else if (state.calibration == Phase::faceLost) message = "校准中断，请重试";
        else if (live) message = "正在识别";
        else if (state.status == Status::searching) message = "未检测到人脸，请面向摄像头。";
        else if (state.status == Status::denied) message = "到系统设置 → 隐私与安全性 → 摄像头，允许本应用。";
        else if (state.status == Status::unsupported) message = "摄像头需要 macOS 13.4 或更新版本。";
        else if (state.status == Status::unavailable || state.status == Status::disconnected) message = "摄像头不可用，请检查设备。";
        else if (state.status == Status::modelError) message = "识别未启动，请检查推理组件。";
        else if (state.status == Status::hostPermissionMissing) message = "应用仍缺少摄像头权限声明，请重新安装完整应用。";
        else if (busy) message = "正在启动，首次使用时请允许系统摄像头权限。";
        else if (connected) message = "已连接插件，点击「启用摄像头」。";
        status.setText(text(message), juce::dontSendNotification);
        if (preview != state.preview)
        {
            preview = state.preview;
            repaint(previewBounds);
        }
    }

    CameraControl control;
    CameraTracker tracker { control };
    CameraBridgeServer server;
    juce::PropertiesFile settings { cameraSettings() };
    juce::Label description, status;
    juce::TextButton start { text("启用摄像头") }, stopCapture { text("停止") }, calibrate { text("开口校准") };
    juce::Rectangle<int> previewBounds;
    juce::Image preview;
    CameraControl::Clock::time_point lastClient {};
    MouthCalibration::Phase lastPhase = MouthCalibration::Phase::idle;
    bool listening = false;
};

class CameraWindow final : public juce::DocumentWindow
{
public:
    CameraWindow()
        : DocumentWindow("WAWA PANDA Camera", juce::Colour(0xff27211d), closeButton)
    {
        setUsingNativeTitleBar(true);
        setContentOwned(new CameraPanel(), true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class CameraApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "WAWA PANDA Camera"; }
    const juce::String getApplicationVersion() override { return WAWA_CAMERA_APP_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }
    void initialise(const juce::String&) override { window = std::make_unique<CameraWindow>(); }
    void shutdown() override { window.reset(); }
    void anotherInstanceStarted(const juce::String&) override { window->toFront(true); }

private:
    std::unique_ptr<CameraWindow> window;
};
}

START_JUCE_APPLICATION(CameraApplication)
