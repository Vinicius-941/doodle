#pragma once

#include "../engine/platform_services.h"
#include "../engine/program_context.h"

#include <functional>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace doodle::linux_gl {

using TextureProvider = std::function<unsigned(const std::string& relativePath)>;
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
                          ProgramContextProvider context, TextureProvider texture);
    void beginFrame(double elapsedSeconds);
    void endFrame();
    std::size_t drawCalls() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}  // namespace doodle::linux_gl
