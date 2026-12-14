// Platform boundary contracts shared by firmware/game runtime and host adapters.
// This header deliberately uses only the C++ standard library; Win32/SDL/OpenGL
// types belong in adapter implementations, never in engine or VM code.
#pragma once

#include "input.h"

#include <cstdint>
#include <string>
#include <vector>

namespace doodle::platform {

using Bytes = std::vector<std::uint8_t>;

struct GamepadAxes {
    double leftX = 0, leftY = 0, rightX = 0, rightY = 0;
};

class Input {
public:
    virtual ~Input() = default;
    // Host maps keyboard/gamepad state into stable logical button IDs before each VM frame.
    virtual void poll() = 0;
    virtual bool held(Button button, unsigned player = 0) const = 0;
    virtual bool justPressed(Button button, unsigned player = 0) const = 0;
    virtual GamepadAxes axes(unsigned player = 0) const = 0;
    virtual void vibrate(unsigned player, double lowFrequency, double highFrequency) = 0;
};

struct ResourceEntry {
    std::string name;
    bool directory = false;
    std::uint64_t size = 0;
};

// Reads game/firmware assets and lists virtual directories. Implementations must
// reject traversal outside the requested program's mounted resource root.
class Resources {
public:
    virtual ~Resources() = default;
    virtual bool read(const std::string& relativePath, Bytes& bytes) = 0;
    virtual std::vector<ResourceEntry> list(const std::string& relativeDirectory) = 0;
};

// Namespaces are provided by ProgramContext/ScopedSaveStore, so a backend never
// accepts an arbitrary game identity from a running game native.
class Saves {
public:
    virtual ~Saves() = default;
    virtual bool read(const std::string& nameSpace, std::string& serialized) = 0;
    virtual bool write(const std::string& nameSpace, const std::string& serialized) = 0;
    virtual bool erase(const std::string& nameSpace) = 0;
};

struct RenderCommand {
    enum class Kind { Clear, Rectangle, Gradient, Image, Text, Line } kind = Kind::Clear;
    double x = 0, y = 0, width = 0, height = 0;
    std::uint32_t color = 0, secondColor = 0;
    double alpha = 1;
    double secondAlpha = 1;
    std::string textOrAsset;
    double textSize = 0;
};

// The runtime emits logical 320x180 commands; adapters choose scaling, fonts,
// shaders, texture decoding and physical presentation.
class Display {
public:
    virtual ~Display() = default;
    virtual void present(const std::vector<RenderCommand>& commands) = 0;
};

struct AudioEvent {
    enum class Kind { Tone, Asset, Stop, MasterVolume, SpatialUpdate } kind = Kind::Tone;
    int voiceId = 0;
    std::string asset;
    double value = 0;
    double durationSeconds = 0;
    double x = 0, y = 0, z = 0;
    double range = 0;
    bool loop = false;
};

class Audio {
public:
    virtual ~Audio() = default;
    virtual int submit(const AudioEvent& event) = 0;
};

// Time is split so simulation intervals cannot jump when the civil clock changes.
class Time {
public:
    virtual ~Time() = default;
    virtual double monotonicSeconds() const = 0;
    virtual double frameDeltaSeconds() const = 0;
    virtual std::int64_t unixSeconds() const = 0;
    virtual int utcOffsetMinutes() const = 0;
    // YYYY-MM-DD HH:MM in the configured civil time.
    virtual std::string localDateTime() const = 0;
    virtual bool configureCivilTime(int utcOffsetMinutes, bool manual, const std::string& localDateTime) = 0;
};

class Network {
public:
    virtual ~Network() = default;
    virtual bool get(const std::string& url, Bytes& body, std::string& error) = 0;
};

class SignatureVerifier {
public:
    virtual ~SignatureVerifier() = default;
    virtual bool verify(const Bytes& payload, const Bytes& signature, const Bytes& publicKey) const = 0;
};

struct Services {
    Resources& resources;
    Saves& saves;
    Input& input;
    Display& display;
    Audio& audio;
    Time& time;
    Network& network;
    SignatureVerifier& signatures;
};

}  // namespace doodle::platform
