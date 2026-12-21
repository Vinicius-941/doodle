#include "../simulator/sdl_surface_pixels.h"

#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

int main() {
    SDL_SetMainReady();
    if (SDL_Init(0) != 0) return 1;
    constexpr int width = 3, height = 2, pitch = 16;
    std::vector<std::uint8_t> padded(static_cast<std::size_t>(pitch * height), 0xEE);
    SDL_Surface* source = SDL_CreateRGBSurfaceWithFormatFrom(
        padded.data(), width, height, 32, pitch, SDL_PIXELFORMAT_RGBA32);
    if (!source) return 2;
    const std::array<std::array<Uint8, 4>, 6> colors{{
        {{255, 0, 0, 255}}, {{0, 255, 0, 192}}, {{0, 0, 255, 128}},
        {{15, 30, 45, 100}}, {{90, 120, 150, 200}}, {{250, 240, 230, 220}}
    }};
    for (int y = 0; y < height; ++y) {
        auto* row = padded.data() + y * pitch;
        for (int x = 0; x < width; ++x) {
            const auto& c = colors[static_cast<std::size_t>(y * width + x)];
            const Uint32 value = SDL_MapRGBA(source->format, c[0], c[1], c[2], c[3]);
            std::memcpy(row + x * 4, &value, sizeof(value));
        }
    }
    const auto pixels = doodle::sdl::packedRgba(source);
    SDL_FreeSurface(source);
    SDL_Quit();
    if (pixels.size() != width * height * 4) return 3;
    for (std::size_t i = 0; i < colors.size(); ++i)
        for (std::size_t channel = 0; channel < 4; ++channel)
            if (pixels[i * 4 + channel] != colors[i][channel]) {
                std::cerr << "RGBA mismatch at pixel " << i << " channel " << channel << '\n';
                return 4;
            }
    std::cout << "ok SDL surface conversion respects source pitch and RGBA channels\n";
    return 0;
}
