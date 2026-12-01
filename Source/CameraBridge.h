#pragma once

#include "CameraControl.h"
#include "CameraTracker.h"

#include <array>

// 插件只连接回环地址，服务仅在摄像头助手中监听。同一助手可服务多个插件窗口。
class CameraBridgeClient final
{
public:
    explicit CameraBridgeClient(CameraControl&);
    ~CameraBridgeClient();

    void start();
    void stop();
    bool active() const noexcept { return requested; }
    CameraTracker::Snapshot read();
    void calibrate() noexcept { calibrationRequested = true; }

private:
    void disconnect();
    bool readReply();

    CameraControl& control;
    CameraTracker::Snapshot snapshot;
    std::unique_ptr<juce::StreamingSocket> socket;
    std::array<char, 30> reply {};
    int replyBytes = 0;
    CameraControl::Clock::time_point started {}, nextAttempt {}, lastRequest {};
    bool requested = false;
    bool waitingForReply = false;
    bool receivedReply = false;
    bool calibrationRequested = false;
};

class CameraBridgeServer final : private juce::Thread
{
public:
    CameraBridgeServer();
    ~CameraBridgeServer() override;

    bool listen();
    bool hasRecentClient() const noexcept;
    bool takeCalibrationRequest() noexcept { return calibrationRequested.exchange(false); }
    void publish(const CameraTracker::Snapshot&, const CameraControl&);

private:
    void run() override;

    juce::StreamingSocket listener;
    juce::CriticalSection outputLock;
    std::array<char, 30> output {};
    std::atomic<CameraControl::Clock::time_point> lastPoll { CameraControl::Clock::time_point{} };
    std::atomic<bool> calibrationRequested { false };
};
