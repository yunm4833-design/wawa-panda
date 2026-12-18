#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>

// 识别线程发布最新有效帧。音频线程一次原子读取即可同时取得数值和时间。
class CameraControl
{
public:
    using Clock = std::chrono::steady_clock;

    void publish(float amount, Clock::time_point capturedAt) noexcept
    {
        if (!std::isfinite(amount))
        {
            clear();
            return;
        }
        const auto level = static_cast<std::uint64_t>(std::clamp(amount, 0.0f, 1.0f) * 65535.0f + 0.5f);
        latestFrame.store(((milliseconds(capturedAt) + 1) << 16) | level, std::memory_order_relaxed);
    }

    void clear() noexcept { latestFrame.store(0, std::memory_order_relaxed); }

    // 跨进程沿用采集时间，重复转发旧帧不会延长有效期。
    std::uint64_t readFreshFrame() const noexcept
    {
        const auto frame = latestFrame.load(std::memory_order_relaxed);
        return isFresh(frame) ? frame : 0;
    }

    void receiveFrame(std::uint64_t frame) noexcept
    {
        latestFrame.store(isFresh(frame) ? frame : 0, std::memory_order_relaxed);
    }

    std::optional<float> latest() const noexcept
    {
        const auto frame = readFreshFrame();
        if (frame == 0)
            return std::nullopt;
        return static_cast<float>(frame & 0xffff) / 65535.0f;
    }

private:
    static bool isFresh(std::uint64_t frame) noexcept
    {
        // 即使识别或通信停滞，过期画面也不能继续控制滤波器。
        const auto timestamp = frame >> 16;
        return timestamp != 0 && milliseconds(Clock::now()) + 1 - timestamp < 150;
    }

    static std::uint64_t milliseconds(Clock::time_point time) noexcept
    {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count());
    }

    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::atomic<std::uint64_t> latestFrame { 0 };
};
