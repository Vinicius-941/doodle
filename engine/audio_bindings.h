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

inline void registerAudioBindings(VM& vm, Services& services) {
    registerBasicAudioBindings(vm, services.audio);
    auto sourceVoices = std::make_shared<std::unordered_map<const Instance*, std::vector<int>>>();

    vm.components["AudioSource"] = {{"position", Value(Vec3{})}, {"sound", Value(std::string())},
                                    {"volume", Value(1.0)}, {"loop", Value(false)}, {"range", Value(20.0)}};
    vm.addNative("audio_source_play", [&, sourceVoices](Instance& self, std::vector<Value>&) {
        if (std::find(self.def->uses.begin(), self.def->uses.end(), "AudioSource") == self.def->uses.end())
            throw std::runtime_error("audio_source_play precisa de `use AudioSource` no objeto");
        auto field = [&](const char* key) -> Value& {
            Value* value = self.field(key);
            if (!value) throw std::runtime_error(std::string("AudioSource sem campo '") + key + "'");
            return *value;
        };
        if (!std::holds_alternative<std::string>(field("sound")))
            throw std::runtime_error("AudioSource.sound precisa ser texto");
        const auto* position = std::get_if<Vec3>(&field("position"));
        if (!position) throw std::runtime_error("AudioSource.position precisa ser Vec3");
        const auto* volume = std::get_if<double>(&field("volume"));
        const auto* range = std::get_if<double>(&field("range"));
        if (!volume || !range) throw std::runtime_error("AudioSource.volume/range precisam ser números");

        AudioEvent event;
        event.kind = AudioEvent::Kind::Asset;
        event.asset = std::get<std::string>(field("sound"));
        event.value = *volume;
        event.loop = std::holds_alternative<bool>(field("loop")) && std::get<bool>(field("loop"));
        event.x = position->x; event.y = position->y; event.z = position->z;
        event.range = std::max(0.001, *range);
        const int id = services.audio.submit(event);
        (*sourceVoices)[&self].push_back(id);
        return Value(double(id));
    });
    vm.addNative("audio_source_stop", [&, sourceVoices](Instance& self, std::vector<Value>&) {
        auto found = sourceVoices->find(&self);
        if (found == sourceVoices->end()) return Value();
        for (int id : found->second) {
            AudioEvent event;
            event.kind = AudioEvent::Kind::Stop;
            event.value = double(id);
            services.audio.submit(event);
        }
        sourceVoices->erase(found);
        return Value();
    });
}

}  // namespace doodle::platform
