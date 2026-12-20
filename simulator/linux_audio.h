#pragma once

#include "../engine/platform_services.h"
#include "../sdk/wav.h"
#include <SDL.h>
#include <mutex>
#include <fstream>
#include <array>
#include <unordered_map>

// SDL callback mixer for short PCM WAV files and synthesized tones.
class LinuxAudio final : public doodle::platform::Audio {
public:
    explicit LinuxAudio(doodle::platform::Resources& resources);
    ~LinuxAudio() override;
    unsigned voiceCount(){if(!device)return 0;SDL_LockAudioDevice(device);unsigned n=voices.size();SDL_UnlockAudioDevice(device);return n;}
    void environment(double wet,double doppler);
    void selectOutput(const char* name);
    void startMusic(std::ifstream input,float volume,bool loop);
    void fadeMusic(float volume,float seconds);
    void stopMusic();
    void pumpMusic();
    void pause(bool on){if(device)SDL_PauseAudioDevice(device,on?1:0);}
    int submit(const doodle::platform::AudioEvent& event) override;
private:
    struct Voice { std::vector<float> samples; double cursor=0,rate=1,lastDistance=-1; Uint64 lastUpdate=0; double gain=1, pan=0; bool loop=false; };
    static void callback(void* userdata, Uint8* stream, int bytes);
    void mix(float* output, std::size_t frames);
    bool loadVoice(const doodle::platform::AudioEvent&, Voice&);
    SDL_AudioDeviceID device=0;
    SDL_AudioSpec spec{};
    doodle::platform::Resources& resources;
    std::unordered_map<int,Voice> voices;
    int nextId=1;
    std::array<float,9600> echo{};
    unsigned echoAt=0;
    double wet=0,doppler=0;
    float master=0.8f;
    std::ifstream music;
    std::array<float,32768> ring{};
    unsigned front=0,queued=0;
    float level=0,target=0,increment=0;
    bool repeat=false;
};
