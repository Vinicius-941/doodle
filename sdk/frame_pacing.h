// Optional per-game frame pacing request. A host may honor it, ignore it, or
// fall back to its own presentation policy. This does not change game delta time.
#pragma once

#include <charconv>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

class FramePacing {
public:
    // 0 explicitly requests no frame cap. Any positive integer is a per-game
    // target, not a global policy.
    static FramePacing fromFps(int fps) {
        if (fps < 0) throw std::invalid_argument("fps não pode ser negativo");
        return FramePacing(fps);
    }

    // Missing metadata preserves the existing host behavior for old games.
    // Values must be a nonnegative decimal integer; surrounding ASCII spaces are allowed.
    static std::optional<FramePacing> fromMetadata(std::string_view value) {
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
        while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.remove_suffix(1);
        if (value.empty()) return std::nullopt;
        int fps = 0;
        const char* begin = value.data();
        const char* end = begin + value.size();
        const auto parsed = std::from_chars(begin, end, fps, 10);
        if (parsed.ec != std::errc{} || parsed.ptr != end || fps < 0)
            throw std::invalid_argument("fps deve ser um inteiro não negativo");
        return fromFps(fps);
    }

    int fps() const { return targetFps; }
    bool uncapped() const { return targetFps == 0; }
    std::optional<std::chrono::duration<double>> frameInterval() const {
        if (uncapped()) return std::nullopt;
        return std::chrono::duration<double>(1.0 / targetFps);
    }

private:
    explicit FramePacing(int fps) : targetFps(fps) {}
    int targetFps;
};

// Deterministic pacing calculator. Call nextDeadline() once after each frame;
// the host may sleep until the returned monotonic deadline. If work finishes
// after the next scheduled deadline, the schedule restarts from the actual time
// instead of trying to catch up with a burst of frames. No sleeping happens here.
class FramePacer {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    explicit FramePacer(FramePacing pacing) : target(std::move(pacing)) {}

    std::optional<TimePoint> nextDeadline(TimePoint frameFinished) {
        const auto interval = target.frameInterval();
        if (!interval) {
            deadline.reset();
            return std::nullopt;
        }

        auto ticks = std::chrono::ceil<Clock::duration>(*interval);
        if (ticks <= Clock::duration::zero()) ticks = Clock::duration{1};
        if (!deadline) {
            deadline = frameFinished + ticks;
        } else {
            const auto next = *deadline + ticks;
            deadline = frameFinished > next ? frameFinished + ticks : next;
        }
        return deadline;
    }

    void reset() { deadline.reset(); }

private:
    FramePacing target;
    std::optional<TimePoint> deadline;
};
