// Platform-neutral audio VM natives. The adapter owns decoding, mixing and playback.
#pragma once

#include "platform_services.h"
#include "vm.h"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace doodle::platform {

inline void registerBasicAudioBindings(VM& vm, Audio& audio) {
    auto number = [](const std::vector<Value>& args, std::size_t index, const char* name) {
        if (index >= args.size() || !std::holds_alternative<double>(args[index]))
            throw std::runtime_error(std::string(name) + " espera um número");
        return std::get<double>(args[index]);
    };
    vm.addNative("audio_play_tone", [&audio, number](Instance&, std::vector<Value>& args) {
        AudioEvent event;
        event.kind = AudioEvent::Kind::Tone;
        event.value = number(args, 0, "audio_play_tone");
        event.durationSeconds = std::max(0.0, number(args, 1, "audio_play_tone") / 1000.0);
        return Value(double(audio.submit(event)));
    });
    auto playAsset = [&audio, number](std::vector<Value>& args, bool loop) {
        if (args.empty() || !std::holds_alternative<std::string>(args[0]))
            throw std::runtime_error("audio espera o caminho do arquivo");
        AudioEvent event;
        event.kind = AudioEvent::Kind::Asset;
        event.asset = std::get<std::string>(args[0]);
        event.value = args.size() > 1 ? number(args, 1, "audio") : 1.0;
        event.loop = loop;
        return audio.submit(event);
    };
    vm.addNative("audio_play_sound", [playAsset](Instance&, std::vector<Value>& args) {
        return Value(double(playAsset(args, false)));
    });
    vm.addNative("audio_play_loop", [playAsset](Instance&, std::vector<Value>& args) {
        return Value(double(playAsset(args, true)));
    });
    vm.addNative("audio_stop_sound", [&audio, number](Instance&, std::vector<Value>& args) {
        AudioEvent event;
        event.kind = AudioEvent::Kind::Stop;
        event.value = args.empty() ? 0.0 : number(args, 0, "audio_stop_sound");
        audio.submit(event);
        return Value();
    });
    vm.addNative("system_volume", [&audio, number](Instance&, std::vector<Value>& args) {
        AudioEvent event;
        event.kind = AudioEvent::Kind::MasterVolume;
        event.value = std::clamp(number(args, 0, "system_volume"), 0.0, 1.0);
        audio.submit(event);
        return Value();
    });
}

class AudioSourceTracker {
public:
    explicit AudioSourceTracker(Audio& audio) : audio(audio) {}

    int play(Instance& self, const std::string& asset, double volume, bool loop, Vec3 position, double range) {
        AudioEvent event;
        event.kind = AudioEvent::Kind::Asset;
        event.asset = asset; event.value = volume; event.loop = loop;
        event.x = position.x; event.y = position.y; event.z = position.z;
        event.range = std::max(0.001, range);
        const int id = audio.submit(event);
        if (id > 0) sources[&self].voices.push_back(id);
        if (auto found = sources.find(&self); found != sources.end()) found->second.owner = self.weak_from_this();
        return id;
    }

    void stop(Instance& self) {
        auto found = sources.find(&self);
        if (found == sources.end()) return;
        for (int id : found->second.voices) stopVoice(id);
        sources.erase(found);
    }

    // Call after each VM frame; this keeps moving emitters live and stops voices
    // once the scene drops the destroyed instance.
    void update() {
        for (auto it = sources.begin(); it != sources.end();) {
            auto owner = it->second.owner.lock();
            if (!owner || !owner->alive) {
                for (int id : it->second.voices) stopVoice(id);
                it = sources.erase(it);
                continue;
            }
            Value* positionValue = owner->field("position");
            Value* volumeValue = owner->field("volume");
            Value* rangeValue = owner->field("range");
            const auto* position = positionValue ? std::get_if<Vec3>(positionValue) : nullptr;
            const auto* volume = volumeValue ? std::get_if<double>(volumeValue) : nullptr;
            const auto* range = rangeValue ? std::get_if<double>(rangeValue) : nullptr;
            if (position && volume && range) for (int id : it->second.voices) {
                AudioEvent event;
                event.kind = AudioEvent::Kind::SpatialUpdate; event.voiceId = id;
                event.value = *volume; event.range = std::max(0.001, *range);
                event.x = position->x; event.y = position->y; event.z = position->z;
                audio.submit(event);
            }
            ++it;
        }
    }

private:
    struct Source { std::weak_ptr<Instance> owner; std::vector<int> voices; };
    void stopVoice(int id) { AudioEvent event; event.kind = AudioEvent::Kind::Stop; event.voiceId = id; event.value = id; audio.submit(event); }
    Audio& audio;
    std::unordered_map<const Instance*, Source> sources;
};

inline void registerAudioSourceBindings(VM& vm, std::shared_ptr<AudioSourceTracker> tracker) {
    vm.components["AudioSource"] = {{"position", Value(Vec3{})}, {"sound", Value(std::string())},
                                    {"volume", Value(1.0)}, {"loop", Value(false)}, {"range", Value(20.0)}};
    vm.addNative("audio_source_play", [tracker](Instance& self, std::vector<Value>&) {
        if (std::find(self.def->uses.begin(), self.def->uses.end(), "AudioSource") == self.def->uses.end())
            throw std::runtime_error("audio_source_play precisa de `use AudioSource` no objeto");
        auto field = [&](const char* key) -> Value& {
            Value* value = self.field(key);
            if (!value) throw std::runtime_error(std::string("AudioSource sem campo '") + key + "'");
            return *value;
        };
        const auto* asset = std::get_if<std::string>(&field("sound"));
        const auto* position = std::get_if<Vec3>(&field("position"));
        const auto* volume = std::get_if<double>(&field("volume"));
        const auto* range = std::get_if<double>(&field("range"));
        if (!asset || !position || !volume || !range) throw std::runtime_error("AudioSource possui campos inválidos");
        const bool loop = std::holds_alternative<bool>(field("loop")) && std::get<bool>(field("loop"));
        return Value(double(tracker->play(self, *asset, *volume, loop, *position, *range)));
    });
    vm.addNative("audio_source_stop", [tracker](Instance& self, std::vector<Value>&) {
        tracker->stop(self); return Value();
    });
}

inline void registerAudioBindings(VM& vm, Services& services) {
    registerBasicAudioBindings(vm, services.audio);
    auto tracker = std::make_shared<AudioSourceTracker>(services.audio);
    registerAudioSourceBindings(vm, tracker);
}

}  // namespace doodle::platform
