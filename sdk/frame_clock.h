// Portable monotonic frame clock shared by platform hosts.
#pragma once

#include <algorithm>
#include <chrono>
#include <optional>

class FrameClock {
public:
    using Clock = std::chrono::steady_clock;

    explicit FrameClock(Clock::time_point initial) : last(initial) {}

    // Returns elapsed real seconds. The default cap preserves legacy host behavior;
    // a game that explicitly selects its own pace can request the full elapsed interval.
    double advance(Clock::time_point now, std::optional<double> maxSeconds = 0.1) {
        const auto elapsed = std::chrono::duration<double>(now - last).count();
        last = now;
        const double nonnegative = std::max(0.0, elapsed);
        return maxSeconds ? std::min(nonnegative, *maxSeconds) : nonnegative;
    }

private:
    Clock::time_point last;
};
