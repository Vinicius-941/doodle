#pragma once

#include "../engine/platform_services.h"
#include "../engine/program_context.h"

#include <functional>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace doodle::linux_gl {

using TextureProvider = std::function<unsigned(const std::string& relativePath)>;
// Pixel provider packs each pixel as 0xRRGGBB and validates paths against the active mount.
using ImageProvider = std::function<bool(const std::string& relativePath, int& width, int& height,
                                         std::vector<std::uint32_t>& rgb)>;
using ProgramContextProvider = std::function<doodle::ProgramContext()>;

// Immediate OpenGL 2.1 compatibility renderer. The caller owns the current GL context,
// framebuffer, 2D renderer, and resource mount; this class owns only 3D VM bindings/state.
class Render3D {
public:
    Render3D();
    ~Render3D();
    Render3D(Render3D&&) noexcept;
    Render3D& operator=(Render3D&&) noexcept;
    Render3D(const Render3D&) = delete;
    Render3D& operator=(const Render3D&) = delete;

    void registerBindings(VM& vm, doodle::platform::Resources& resources,
                          ProgramContextProvider context, TextureProvider texture,
                          ImageProvider image = {});
    void beginFrame(double elapsedSeconds);
    void endFrame();
    std::size_t triangles() const;
    std::size_t drawCalls() const;
    std::size_t terrainDrawCalls() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}  // namespace doodle::linux_gl
