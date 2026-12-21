#include "frame_pacing.h"

#include <cmath>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string>

using Clock = FramePacer::Clock;

static double seconds(Clock::duration value) { return std::chrono::duration<double>(value).count(); }

int main() {
    if (FramePacing::fromMetadata("")) return 1;  // old games keep the host's existing presentation policy
    const auto free = FramePacing::fromMetadata("0");
    if (!free || !free->uncapped() || free->frameInterval()) return 2;

    for (int fps : {24, 30, 60, 120}) {
        const auto parsed = FramePacing::fromMetadata(std::to_string(fps));
        if (!parsed || parsed->fps() != fps || parsed->uncapped()) return 3;
        if (std::fabs(parsed->frameInterval()->count() - 1.0 / fps) > 1e-12) return 4;
    }

    bool invalid = false;
    for (const char* value : {"-1", "abc", "30fps", "999999999999999999999"}) {
        try { (void)FramePacing::fromMetadata(value); }
        catch (const std::invalid_argument&) { invalid = true; }
        if (!invalid) return 5;
        invalid = false;
    }
    try { (void)FramePacing::fromFps(-24); }
    catch (const std::invalid_argument&) { invalid = true; }
    if (!invalid) return 6;

    const auto t0 = Clock::time_point{};
    FramePacer pacer(FramePacing::fromFps(30));
    const auto first = pacer.nextDeadline(t0 + std::chrono::milliseconds(10));
    if (!first || std::fabs(seconds(*first - t0) - (0.01 + 1.0 / 30.0)) > 1e-8) return 7;

    const auto second = pacer.nextDeadline(*first + std::chrono::milliseconds(10));
    if (!second || std::fabs(seconds(*second - *first) - 1.0 / 30.0) > 1e-8) return 8;

    // A frame that finishes after the next scheduled deadline restarts from now.
    const auto late = t0 + std::chrono::milliseconds(150);
    const auto reset = pacer.nextDeadline(late);
    if (!reset || std::fabs(seconds(*reset - late) - 1.0 / 30.0) > 1e-8) return 9;

    pacer.reset();
    const auto afterReset = pacer.nextDeadline(t0);
    if (!afterReset || std::fabs(seconds(*afterReset - t0) - 1.0 / 30.0) > 1e-8) return 10;

    FramePacer uncapped(FramePacing::fromFps(0));
    if (uncapped.nextDeadline(t0) || uncapped.nextDeadline(t0 + std::chrono::seconds(1))) return 11;

    std::cout << "frame_pacing_test: ok\n";
    return 0;
}
