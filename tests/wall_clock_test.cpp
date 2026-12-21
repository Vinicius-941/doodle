#include "wall_clock.h"

#include <chrono>
#include <iostream>
#include <stdexcept>

int main() {
    using namespace std::chrono;
    const auto mono0 = WallClock::MonotonicTime{};
    const auto utc0 = WallClock::UtcTime{} + hours(48);
    WallClock clock(-180);

    if (clock.isManual() || clock.utcOffsetMinutes() != -180) return 1;
    if (clock.nowUtc(utc0, mono0) != utc0) return 2;
    if (clock.nowLocal(utc0, mono0) != utc0 - hours(3)) return 3;

    const auto enteredLocal = utc0 + hours(10);
    clock.setManualLocal(enteredLocal, mono0);
    if (!clock.isManual()) return 4;
    if (clock.nowLocal(utc0 - hours(24 * 30), mono0 + hours(2)) != enteredLocal + hours(2)) return 5;
    if (clock.nowUtc(utc0 + hours(24 * 100), mono0 + hours(2)) != enteredLocal + hours(2) + hours(3)) return 6;

    clock.setUtcOffsetMinutes(120);
    if (clock.nowUtc(utc0, mono0 + hours(2)) != enteredLocal + hours(5)) return 7;
    if (clock.nowLocal(utc0, mono0 + hours(2)) != enteredLocal + hours(7)) return 8;

    clock.useSystemTime();
    if (clock.isManual() || clock.nowUtc(utc0 + minutes(17), mono0) != utc0 + minutes(17)) return 9;

    bool invalidOffset = false;
    try { clock.setUtcOffsetMinutes(14 * 60 + 1); }
    catch (const std::invalid_argument&) { invalidOffset = true; }
    if (!invalidOffset) return 10;

    bool monotonicBackwards = false;
    clock.setManualUtc(utc0, mono0 + seconds(1));
    try { (void)clock.nowUtc(utc0, mono0); }
    catch (const std::invalid_argument&) { monotonicBackwards = true; }
    if (!monotonicBackwards) return 11;

    const auto leapDay = WallClock::parseLocalCivil("2024-02-29 23:59");
    if (WallClock::parseLocalCivil("2024-03-01 00:00") - leapDay != minutes(1)) return 12;
    bool impossibleCivilRejected = false;
    try { (void)WallClock::parseLocalCivil("2025-02-29 12:00"); }
    catch (const std::invalid_argument&) { impossibleCivilRejected = true; }
    if (!impossibleCivilRejected) return 13;

    std::cout << "wall_clock_test: ok\n";
    return 0;
}
