#pragma once

#include <SDL.h>

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace doodle::sdl {

// SDL surfaces may have a pixel format or row pitch that cannot be uploaded
// directly as tightly packed RGBA. Normalize each row before giving it to GL.
inline std::vector<std::uint8_t> packedRgba(SDL_Surface* source) {
    if (!source) throw std::invalid_argument("SDL surface is null");
    SDL_Surface* rgba = SDL_ConvertSurfaceFormat(source, SDL_PIXELFORMAT_RGBA32, 0);
    if (!rgba) throw std::runtime_error(SDL_GetError());
    struct SurfaceGuard {
        SDL_Surface* value;
        ~SurfaceGuard() { SDL_FreeSurface(value); }
    } guard{rgba};

    if (SDL_MUSTLOCK(rgba) && SDL_LockSurface(rgba) != 0)
        throw std::runtime_error(SDL_GetError());
    struct UnlockGuard {
        SDL_Surface* value;
        ~UnlockGuard() { if (SDL_MUSTLOCK(value)) SDL_UnlockSurface(value); }
    } unlock{rgba};

    const auto rowBytes = static_cast<std::size_t>(rgba->w) * 4;
    std::vector<std::uint8_t> packed(rowBytes * static_cast<std::size_t>(rgba->h));
    const auto* pixels = static_cast<const std::uint8_t*>(rgba->pixels);
    for (int y = 0; y < rgba->h; ++y)
        std::memcpy(packed.data() + static_cast<std::size_t>(y) * rowBytes,
                    pixels + static_cast<std::size_t>(y) * rgba->pitch, rowBytes);
    return packed;
}

} // namespace doodle::sdl
