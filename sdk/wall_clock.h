// Civil wall clock kept separate from the monotonic frame clock.
#pragma once

#include <chrono>
#include <charconv>
#include <stdexcept>
#include <string_view>
#include <system_error>

class WallClock {
public:
    using UtcTime = std::chrono::system_clock::time_point;
    using MonotonicTime = std::chrono::steady_clock::time_point;

    // Parse a local civil value without consulting the host timezone or DST rules.
    // The returned time_point is a neutral calendar coordinate; setManualLocal applies the offset.
    static UtcTime parseLocalCivil(std::string_view text) {
        if (text.size() != 16 || text[4] != '-' || text[7] != '-' || text[10] != ' ' || text[13] != ':')
            throw std::invalid_argument("expected YYYY-MM-DD HH:MM");
        auto number = [&](std::size_t begin, std::size_t length) {
            int value = 0;
            const char* first = text.data() + begin;
            const auto result = std::from_chars(first, first + length, value, 10);
            if (result.ec != std::errc{} || result.ptr != first + length)
                throw std::invalid_argument("invalid civil date/time number");
            return value;
        };
        const int year = number(0, 4), month = number(5, 2), day = number(8, 2);
        const int hour = number(11, 2), minute = number(14, 2);
        if (year < 1970 || year > 9999 || month < 1 || month > 12 || hour > 23 || minute > 59)
            throw std::invalid_argument("civil date/time out of range");
        const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
        const int monthDays[] = {31, leap ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (day < 1 || day > monthDays[month - 1]) throw std::invalid_argument("invalid civil day");

        int adjustedYear = year - (month <= 2);
        const int era = adjustedYear / 400;
        const unsigned yearOfEra = static_cast<unsigned>(adjustedYear - era * 400);
        const unsigned adjustedMonth = static_cast<unsigned>(month + (month > 2 ? -3 : 9));
        const unsigned dayOfYear = (153 * adjustedMonth + 2) / 5 + static_cast<unsigned>(day - 1);
        const unsigned dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
        const long long daysSinceEpoch = static_cast<long long>(era) * 146097 + dayOfEra - 719468;
        const auto secondsSinceEpoch = daysSinceEpoch * 86400LL + hour * 3600LL + minute * 60LL;
        return UtcTime(std::chrono::duration_cast<UtcTime::duration>(std::chrono::seconds(secondsSinceEpoch)));
    }

    // Offset is minutes east of UTC. This is a fixed offset, not a regional timezone rule.
    explicit WallClock(int utcOffsetMinutes = 0) { setUtcOffsetMinutes(utcOffsetMinutes); }

    void setUtcOffsetMinutes(int minutes) {
        if (minutes < -14 * 60 || minutes > 14 * 60)
            throw std::invalid_argument("UTC offset must be between -14:00 and +14:00");
        offsetMinutes = minutes;
    }

    int utcOffsetMinutes() const { return offsetMinutes; }

    // Manual UTC time advances with the monotonic clock, even if the host clock changes.
    void setManualUtc(UtcTime utc, MonotonicTime monotonicNow) {
        manualUtcAnchor = utc;
        monotonicAnchor = monotonicNow;
        manual = true;
    }

    // `localCivil` is the entered calendar value interpreted in the configured fixed offset.
    void setManualLocal(UtcTime localCivil, MonotonicTime monotonicNow) {
        const auto offset = std::chrono::duration_cast<UtcTime::duration>(std::chrono::minutes(offsetMinutes));
        setManualUtc(localCivil - offset, monotonicNow);
    }

    void useSystemTime() { manual = false; }
    bool isManual() const { return manual; }

    // In system mode, use the host's current UTC wall clock. In manual mode, use a monotonic delta.
    UtcTime nowUtc(UtcTime systemUtcNow, MonotonicTime monotonicNow) const {
        if (!manual) return systemUtcNow;
        if (monotonicNow < monotonicAnchor)
            throw std::invalid_argument("monotonic clock moved backwards");
        const auto elapsed = std::chrono::duration_cast<UtcTime::duration>(monotonicNow - monotonicAnchor);
        return manualUtcAnchor + elapsed;
    }

    // This is a civil timestamp shifted by the configured offset, suitable for calendar formatting.
    UtcTime nowLocal(UtcTime systemUtcNow, MonotonicTime monotonicNow) const {
        const auto offset = std::chrono::duration_cast<UtcTime::duration>(std::chrono::minutes(offsetMinutes));
        return nowUtc(systemUtcNow, monotonicNow) + offset;
    }

private:
    int offsetMinutes = 0;
    bool manual = false;
    UtcTime manualUtcAnchor{};
    MonotonicTime monotonicAnchor{};
};
