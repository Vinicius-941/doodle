#pragma once
#include "../engine/platform_services.h"
#include <chrono>
#include <cstdint>
#include <string>

class LinuxTime final : public doodle::platform::Time {
public:
    using Clock=std::chrono::steady_clock;
    LinuxTime();
    double monotonicSeconds() const override;
    double frameDeltaSeconds() const override;
    std::int64_t unixSeconds() const override;
    int utcOffsetMinutes() const override;
    std::string localDateTime() const override;
    bool configureCivilTime(int utcOffsetMinutes,bool manual,const std::string& localDateTime) override;
    void nextFrame();
private:
    Clock::time_point start,previous;
    double delta=1.0/60.0;
    int offset=0;
    bool manual=false;
    std::int64_t manualUtc=0;
    std::int64_t epochNow() const;
};
