#pragma once

#include "CameraControl.h"
#include "CameraTracker.h"

#include <juce_events/juce_events.h>

#include <vector>

// 插件只连接回环地址，服务仅在摄像头助手中监听。同一助手可服务多个插件窗口。
class CameraBridgeClient final : private juce::InterprocessConnection
{
public:
    explicit CameraBridgeClient(CameraControl&);
    ~CameraBridgeClient() override;

    void start();
    void stop();
    bool active() const noexcept { return requested; }
    CameraTracker::Snapshot read();
    void calibrate() noexcept { calibrationRequested = true; }

private:
    void connectionMade() override;
    void connectionLost() override;
    void messageReceived(const juce::MemoryBlock&) override;

    CameraControl& control;
    CameraTracker::Snapshot snapshot;
    CameraControl::Clock::time_point started {}, nextAttempt {}, lastRequest {};
    bool requested = false;
    bool waitingForReply = false;
    bool receivedReply = false;
    bool calibrationRequested = false;
};

class CameraBridgeServer final : private juce::InterprocessConnectionServer
{
public:
    CameraBridgeServer();
    ~CameraBridgeServer() override;

    bool listen();
    bool hasRecentClient();
    bool takeCalibrationRequest() noexcept { return calibrationRequested.exchange(false); }
    void publish(const CameraTracker::Snapshot&, const CameraControl&);

private:
    class Peer;
    juce::InterprocessConnection* createConnectionObject() override;

    juce::CriticalSection outputLock, peersLock;
    juce::MemoryBlock output;
    std::atomic<bool> calibrationRequested { false };
    std::vector<std::unique_ptr<Peer>> peers;
};
