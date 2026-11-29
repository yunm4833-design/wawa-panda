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

    std::optional<float> latest() const noexcept
    {
        const auto frame = latestFrame.load(std::memory_order_relaxed);
        // 即使识别停滞或界面线程暂停，过期画面也不能继续控制滤波器。
        if (frame == 0 || milliseconds(Clock::now()) + 1 - (frame >> 16) >= 150)
            return std::nullopt;
        return static_cast<float>(frame & 0xffff) / 65535.0f;
    }

private:
    static std::uint64_t milliseconds(Clock::time_point time) noexcept
    {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(time.time_since_epoch()).count());
    }

    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    std::atomic<std::uint64_t> latestFrame { 0 };
};
