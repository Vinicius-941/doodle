#include "audio_bindings.h"
#include "compiler.h"

#include <cmath>

using namespace doodle::platform;

struct R final : Resources { bool read(const std::string&, Bytes&) override { return false; } std::vector<ResourceEntry> list(const std::string&) override { return {}; } };
struct S final : Saves { bool read(const std::string&, std::string&) override { return false; } bool write(const std::string&, const std::string&) override { return true; } bool erase(const std::string&) override { return false; } };
struct I final : Input { void poll() override {} bool held(Button, unsigned) const override { return false; } bool justPressed(Button, unsigned) const override { return false; } GamepadAxes axes(unsigned) const override { return {}; } void vibrate(unsigned, double, double) override {} };
struct D final : Display { void present(const std::vector<RenderCommand>&) override {} };
struct A final : Audio { int submit(const AudioEvent& e) override { events.push_back(e); return static_cast<int>(events.size()); } std::vector<AudioEvent> events; };
struct T final : Time { double monotonicSeconds() const override { return 0; } double frameDeltaSeconds() const override { return 1.0 / 60; } std::int64_t unixSeconds() const override { return 0; } int utcOffsetMinutes() const override { return 0; } std::string localDateTime() const override { return "2026-01-01 00:00"; } bool configureCivilTime(int, bool, const std::string&) override { return true; } };
struct N final : Network { bool get(const std::string&, Bytes&, std::string&) override { return false; } };
struct V final : SignatureVerifier { bool verify(const Bytes&, const Bytes&, const Bytes&) const override { return false; } };

int main() {
    R resources; S saves; I input; D display; A audio; T time; N network; V signatures;
    Services services{resources, saves, input, display, audio, time, network, signatures};
    VM vm;
    registerBasicAudioBindings(vm, audio);
    auto tracker = std::make_shared<AudioSourceTracker>(audio);
    registerAudioSourceBindings(vm, tracker);
    const std::string source = R"(
object SoundProbe
use AudioSource
var id = 0
function run() {
    audio_play_tone(440, 250)
    id = audio_play_sound("sfx.wav", 0.5)
    audio_play_loop("music.wav")
    system_volume(0.7)
    audio_source_play()
}
function stop() {
    audio_source_stop()
    audio_stop_sound(id)
}
)";
    auto def = compile(source, "audio.doo", vm, true);
    auto instance = vm.instantiate(def);
    *instance->field("sound") = Value(std::string("world.wav"));
    *instance->field("position") = Value(Vec3{2, 3, 4});
    vm.call(*instance, "run");
    if (audio.events.size() != 5) return 1;
    if (audio.events[0].kind != AudioEvent::Kind::Tone || audio.events[0].value != 440 || audio.events[0].durationSeconds != 0.25) return 2;
    if (audio.events[1].asset != "sfx.wav" || audio.events[1].value != 0.5 || audio.events[1].loop) return 3;
    if (audio.events[2].asset != "music.wav" || !audio.events[2].loop) return 4;
    if (audio.events[3].kind != AudioEvent::Kind::MasterVolume || audio.events[3].value != 0.7) return 5;
    if (audio.events[4].kind != AudioEvent::Kind::Asset || audio.events[4].asset != "world.wav" ||
        audio.events[4].value != 1.0 || audio.events[4].loop || audio.events[4].x != 2 ||
        audio.events[4].y != 3 || audio.events[4].z != 4 || audio.events[4].range != 20) return 6;

    tracker->update();
    if (audio.events.size() != 6 || audio.events[5].kind != AudioEvent::Kind::SpatialUpdate ||
        audio.events[5].voiceId != 5 || audio.events[5].x != 2 || audio.events[5].y != 3 ||
        audio.events[5].z != 4 || audio.events[5].value != 1.0 || audio.events[5].range != 20) return 7;
    *instance->field("position") = Value(Vec3{-7, 1, 9});
    *instance->field("volume") = Value(0.25);
    *instance->field("range") = Value(12.0);
    tracker->update();
    if (audio.events.size() != 7 || audio.events[6].kind != AudioEvent::Kind::SpatialUpdate ||
        audio.events[6].voiceId != 5 || audio.events[6].x != -7 || audio.events[6].y != 1 ||
        audio.events[6].z != 9 || audio.events[6].value != 0.25 || audio.events[6].range != 12) return 8;

    vm.call(*instance, "stop");
    if (audio.events.size() != 9 || audio.events[7].kind != AudioEvent::Kind::Stop ||
        audio.events[7].voiceId != 5 || audio.events[7].value != 5 ||
        audio.events[8].kind != AudioEvent::Kind::Stop || audio.events[8].value != 2) return 9;

    // Destroying a still-playing source emits a stop even without an explicit
    // audio_source_stop call. This mirrors object destruction in game scenes.
    vm.call(*instance, "run");
    if (audio.events.size() != 14 || audio.events[13].kind != AudioEvent::Kind::Asset) return 10;
    if (audio.events[13].asset != "world.wav") return 10;
    const int destroyedVoice = static_cast<int>(audio.events.size()); // fake adapter assigns event count as voice id
    instance->alive = false;
    tracker->update();
    if (audio.events.size() != 15 || audio.events[14].kind != AudioEvent::Kind::Stop ||
        audio.events[14].voiceId != destroyedVoice) return 11;
    return 0;
}
