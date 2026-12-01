#include "CameraBridge.h"

namespace
{
using namespace std::chrono_literals;
using Clock = CameraControl::Clock;
using Status = CameraTracker::Status;
using Phase = MouthCalibration::Phase;

constexpr auto bridgeAddress = "127.0.0.1";
constexpr int bridgePort = 47683;
constexpr juce::uint32 protocolMagic = 0x57504301;
constexpr std::size_t packetSize = 26;
constexpr char pollRequest = 1;
constexpr char calibrateRequest = 2;
}

CameraBridgeClient::CameraBridgeClient(CameraControl& destination)
    : InterprocessConnection(true, protocolMagic), control(destination)
{
}

CameraBridgeClient::~CameraBridgeClient() { stop(); }

void CameraBridgeClient::start()
{
    if (!requested)
    {
        requested = true;
        started = nextAttempt = Clock::now();
    }
}

void CameraBridgeClient::stop()
{
    disconnect(-1, Notify::no);
    if (requested)
        connectionLost();
    requested = calibrationRequested = false;
}

void CameraBridgeClient::connectionMade() {}

void CameraBridgeClient::connectionLost()
{
    control.clear();
    snapshot = {};
    waitingForReply = receivedReply = false;
}

CameraTracker::Snapshot CameraBridgeClient::read()
{
    if (!requested)
        return {};

    const auto now = Clock::now();
    if (!isConnected() && now >= nextAttempt)
    {
        nextAttempt = now + 250ms;
        lastRequest = {};
        connectToSocket(bridgeAddress, bridgePort, 5);
    }

    if (waitingForReply && now - lastRequest > 500ms)
        disconnect();
    if (isConnected() && !waitingForReply && now - lastRequest >= 16ms)
    {
        const auto command = calibrationRequested ? calibrateRequest : pollRequest;
        calibrationRequested = false;
        waitingForReply = sendMessage(juce::MemoryBlock(&command, 1));
        lastRequest = now;
        if (!waitingForReply)
            disconnect();
    }

    auto result = snapshot;
    if (!receivedReply)
        result.status = now - started < 3s ? Status::starting : Status::bridgeUnavailable;
    else if (result.status == Status::tracking && !control.latest())
        result.status = Status::searching;
    return result;
}

void CameraBridgeClient::messageReceived(const juce::MemoryBlock& data)
{
    if (!requested || data.getSize() != packetSize)
        return;

    juce::MemoryInputStream message(data, false);
    const auto status = static_cast<unsigned char>(message.readByte());
    const auto phase = static_cast<unsigned char>(message.readByte());
    if (status > static_cast<unsigned char>(Status::modelError)
        || phase > static_cast<unsigned char>(Phase::faceLost))
        return;

    CameraTracker::Snapshot received;
    received.status = status == 0 ? Status::bridgeAwaiting : static_cast<Status>(status);
    received.calibration = static_cast<Phase>(phase);
    received.range = { message.readFloat(), message.readFloat() };
    received.openness = message.readFloat();
    received.roundness = message.readFloat();
    if (!received.range.isValid() || !std::isfinite(received.openness) || !std::isfinite(received.roundness))
        return;

    const auto frame = static_cast<std::uint64_t>(message.readInt64());
    control.receiveFrame(received.status == Status::tracking ? frame : 0);
    snapshot = received;
    waitingForReply = false;
    receivedReply = true;
}

class CameraBridgeServer::Peer final : public juce::InterprocessConnection
{
public:
    explicit Peer(CameraBridgeServer& owner) : InterprocessConnection(false, protocolMagic), server(owner) {}
    ~Peer() override { disconnect(-1, Notify::no); }

    void connectionMade() override {}
    void connectionLost() override { retired.store(true); }
    void messageReceived(const juce::MemoryBlock& request) override
    {
        if (request.getSize() != 1)
            return;
        const auto command = *static_cast<const char*>(request.getData());
        if (command != pollRequest && command != calibrateRequest)
            return;
        lastPoll.store(Clock::now());
        if (command == calibrateRequest)
            server.calibrationRequested.store(true);

        juce::MemoryBlock response;
        {
            const juce::ScopedLock lock(server.outputLock);
            response = server.output;
        }
        sendMessage(response);
    }

    bool recentlyActive() const noexcept { return Clock::now() - lastPoll.load() < 1s; }
    std::atomic<bool> retired { false };

private:
    CameraBridgeServer& server;
    std::atomic<Clock::time_point> lastPoll { Clock::time_point{} };
};

CameraBridgeServer::CameraBridgeServer() { publish({}, CameraControl{}); }
CameraBridgeServer::~CameraBridgeServer() { stop(); }

bool CameraBridgeServer::listen() { return beginWaitingForSocket(bridgePort, bridgeAddress); }

bool CameraBridgeServer::hasRecentClient()
{
    const juce::ScopedLock lock(peersLock);
    peers.erase(std::remove_if(peers.begin(), peers.end(), [](const auto& peer) { return peer->retired.load(); }), peers.end());
    return std::any_of(peers.begin(), peers.end(), [](const auto& peer) { return peer->recentlyActive(); });
}

void CameraBridgeServer::publish(const CameraTracker::Snapshot& snapshot, const CameraControl& control)
{
    juce::MemoryOutputStream message(static_cast<std::size_t>(packetSize));
    message.writeByte(static_cast<char>(snapshot.status));
    message.writeByte(static_cast<char>(snapshot.calibration));
    message.writeFloat(snapshot.range.closed);
    message.writeFloat(snapshot.range.open);
    message.writeFloat(snapshot.openness);
    message.writeFloat(snapshot.roundness);
    message.writeInt64(static_cast<juce::int64>(control.readFreshFrame()));
    const juce::ScopedLock lock(outputLock);
    output = message.getMemoryBlock();
}

juce::InterprocessConnection* CameraBridgeServer::createConnectionObject()
{
    const juce::ScopedLock lock(peersLock);
    if (peers.size() >= 16)
        return nullptr;
    peers.push_back(std::make_unique<Peer>(*this));
    return peers.back().get();
}
