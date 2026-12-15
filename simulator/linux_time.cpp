#include "linux_time.h"

#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>

namespace {
bool utcFields(std::time_t value, std::tm& result) {
#if defined(_WIN32)
    return gmtime_s(&result, &value) == 0;
#else
    return gmtime_r(&value, &result) != nullptr;
#endif
}
}

LinuxTime::LinuxTime() : start(Clock::now()), previous(start) {}

double LinuxTime::monotonicSeconds() const {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

double LinuxTime::frameDeltaSeconds() const { return delta; }

std::int64_t LinuxTime::epochNow() const {
    const auto utc = wallClock.nowUtc(std::chrono::system_clock::now(), Clock::now());
    return std::chrono::duration_cast<std::chrono::seconds>(utc.time_since_epoch()).count();
}

std::int64_t LinuxTime::unixSeconds() const { return epochNow(); }

int LinuxTime::utcOffsetMinutes() const { return wallClock.utcOffsetMinutes(); }

std::string LinuxTime::localDateTime() const {
    const auto local = wallClock.nowLocal(std::chrono::system_clock::now(), Clock::now());
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(local.time_since_epoch()).count();
    const auto timestamp = static_cast<std::time_t>(seconds);
    std::tm fields{};
    if (!utcFields(timestamp, fields)) return "1970-01-01 00:00";
    std::ostringstream out;
    out << std::put_time(&fields, "%Y-%m-%d %H:%M");
    return out.str();
}

bool LinuxTime::configureCivilTime(int minutes, bool setManual, const std::string& text) {
    try {
        WallClock updated = wallClock;
        updated.setUtcOffsetMinutes(minutes);
        if (setManual) updated.setManualLocal(WallClock::parseLocalCivil(text), Clock::now());
        else updated.useSystemTime();
        wallClock = updated;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

void LinuxTime::nextFrame() {
    const auto now = Clock::now();
    delta = std::clamp(std::chrono::duration<double>(now - previous).count(), 0.0, 0.1);
    previous = now;
}
