#include "CameraBridge.h"

#include <vector>

namespace
{
using namespace std::chrono_literals;
using Clock = CameraControl::Clock;
using Status = CameraTracker::Status;
using Phase = MouthCalibration::Phase;

constexpr auto bridgeAddress = "127.0.0.1";
constexpr int bridgePort = 47683;
constexpr int protocolMagic = 0x57504301;
constexpr char pollRequest = 1;
constexpr char calibrateRequest = 2;

// 固定长度的报文只读入预分配缓冲区，不依据报文内容分配内存。
template <std::size_t N>
int readAvailable(juce::StreamingSocket& socket, std::array<char, N>& data, int& bytes)
{
    const auto ready = socket.waitUntilReady(true, 0);
    if (ready <= 0)
        return ready;
    const auto n = socket.read(data.data() + bytes, static_cast<int>(N) - bytes, false);
    if (n <= 0)
        return -1;
    bytes += n;
    return bytes == static_cast<int>(N) ? 1 : 0;
}

struct Peer
{
    std::unique_ptr<juce::StreamingSocket> socket;
    Clock::time_point lastActivity;
    std::array<char, 5> request {};
    int requestBytes = 0;
};
}

CameraBridgeClient::CameraBridgeClient(CameraControl& destination) : control(destination) {}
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
    if (requested)
        disconnect();
    requested = calibrationRequested = false;
}

void CameraBridgeClient::disconnect()
{
    socket.reset();
    control.clear();
    snapshot = {};
    replyBytes = 0;
    waitingForReply = receivedReply = false;
}

CameraTracker::Snapshot CameraBridgeClient::read()
{
    if (!requested)
        return {};

    const auto now = Clock::now();
    if (!socket && now >= nextAttempt)
    {
        nextAttempt = now + 250ms;
        auto next = std::make_unique<juce::StreamingSocket>();
        if (next->connect(bridgeAddress, bridgePort, 5))
        {
            lastRequest = {};
            socket = std::move(next);
        }
    }

    if (socket && waitingForReply && !readReply())
        disconnect();
    if (socket && !waitingForReply && now - lastRequest >= 16ms)
    {
        std::array<char, 5> request {};
        juce::MemoryOutputStream message(request.data(), request.size());
        message.writeInt(protocolMagic);
        message.writeByte(calibrationRequested ? calibrateRequest : pollRequest);
        calibrationRequested = false;
        waitingForReply = socket->write(request.data(), static_cast<int>(request.size())) == static_cast<int>(request.size());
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

bool CameraBridgeClient::readReply()
{
    const auto available = readAvailable(*socket, reply, replyBytes);
    if (available < 0)
        return false;
    if (available == 0)
        return Clock::now() - lastRequest < 500ms;

    juce::MemoryInputStream message(reply.data(), reply.size(), false);
    const auto magic = message.readInt();
    const auto status = static_cast<unsigned char>(message.readByte());
    const auto phase = static_cast<unsigned char>(message.readByte());
    if (magic != protocolMagic || status > static_cast<unsigned char>(Status::modelError)
        || phase > static_cast<unsigned char>(Phase::faceLost))
        return false;

    CameraTracker::Snapshot received;
    received.status = static_cast<Status>(status);
    if (received.status == Status::inactive)
        received.status = Status::bridgeAwaiting;
    received.calibration = static_cast<Phase>(phase);
    received.range = { message.readFloat(), message.readFloat() };
    received.openness = message.readFloat();
    received.roundness = message.readFloat();
    if (!received.range.isValid() || !std::isfinite(received.openness) || !std::isfinite(received.roundness))
        return false;

    const auto frame = static_cast<std::uint64_t>(message.readInt64());
    control.receiveFrame(received.status == Status::tracking ? frame : 0);
    snapshot = received;
    replyBytes = 0;
    waitingForReply = false;
    receivedReply = true;
    return true;
}

CameraBridgeServer::CameraBridgeServer() : Thread("WAWA PANDA camera connection")
{
    publish({}, CameraControl{});
}

CameraBridgeServer::~CameraBridgeServer()
{
    signalThreadShouldExit();
    notify();
    stopThread(-1);
}

bool CameraBridgeServer::listen()
{
    return listener.createListener(bridgePort, bridgeAddress) && startThread();
}

bool CameraBridgeServer::hasRecentClient() const noexcept
{
    return Clock::now() - lastPoll.load() < 1s;
}

void CameraBridgeServer::publish(const CameraTracker::Snapshot& snapshot, const CameraControl& control)
{
    const juce::ScopedLock lock(outputLock);
    juce::MemoryOutputStream message(output.data(), output.size());
    message.writeInt(protocolMagic);
    message.writeByte(static_cast<char>(snapshot.status));
    message.writeByte(static_cast<char>(snapshot.calibration));
    message.writeFloat(snapshot.range.closed);
    message.writeFloat(snapshot.range.open);
    message.writeFloat(snapshot.openness);
    message.writeFloat(snapshot.roundness);
    message.writeInt64(static_cast<juce::int64>(control.readFreshFrame()));
}

void CameraBridgeServer::run()
{
    std::vector<Peer> peers;
    while (!threadShouldExit())
    {
        const auto now = Clock::now();
        if (listener.waitUntilReady(true, 0) > 0)
        {
            std::unique_ptr<juce::StreamingSocket> incoming(listener.waitForNextConnection());
            if (incoming != nullptr && peers.size() < 16)
                peers.push_back({ std::move(incoming), now });
        }

        peers.erase(std::remove_if(peers.begin(), peers.end(), [&](Peer& peer)
        {
            const auto available = readAvailable(*peer.socket, peer.request, peer.requestBytes);
            if (available <= 0)
                return available < 0 || now - peer.lastActivity > 2s;

            juce::MemoryInputStream request(peer.request.data(), peer.request.size(), false);
            const auto magic = request.readInt();
            const auto command = request.readByte();
            if (magic != protocolMagic || (command != pollRequest && command != calibrateRequest))
                return true;

            peer.requestBytes = 0;
            peer.lastActivity = now;
            lastPoll.store(now);
            if (command == calibrateRequest)
                calibrationRequested.store(true);
            decltype(output) response;
            {
                const juce::ScopedLock lock(outputLock);
                response = output;
            }
            return peer.socket->waitUntilReady(false, 0) <= 0
                || peer.socket->write(response.data(), static_cast<int>(response.size())) != static_cast<int>(response.size());
        }), peers.end());
        wait(peers.empty() ? 10 : 4);
    }
}
