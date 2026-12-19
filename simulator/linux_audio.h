#pragma once

#include "../engine/platform_services.h"
#include "../sdk/wav.h"
#include <SDL.h>
#include <mutex>
#include <unordered_map>

// SDL callback mixer for short PCM WAV files and synthesized tones.
class LinuxAudio final : public doodle::platform::Audio {
public:
    explicit LinuxAudio(doodle::platform::Resources& resources);
    ~LinuxAudio() override;
    void pause(bool on){if(device)SDL_PauseAudioDevice(device,on?1:0);}
    int submit(const doodle::platform::AudioEvent& event) override;
private:
    struct Voice { std::vector<float> samples; std::size_t cursor=0; double gain=1, pan=0; bool loop=false; };
    static void callback(void* userdata, Uint8* stream, int bytes);
    void mix(float* output, std::size_t frames);
    bool loadVoice(const doodle::platform::AudioEvent&, Voice&);
    SDL_AudioDeviceID device=0;
    SDL_AudioSpec spec{};
    doodle::platform::Resources& resources;
    std::unordered_map<int,Voice> voices;
    int nextId=1;
    float master=0.8f;
};
