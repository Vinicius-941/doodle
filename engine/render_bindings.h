// Logical 2D VM natives. A platform adapter decides how to rasterize commands.
#pragma once

#include "platform_services.h"
#include "../sdk/text_api.h"

#include <stdexcept>
#include <functional>
#include <utility>

namespace doodle::platform {

inline double renderNumber(const std::vector<Value>& args, std::size_t index, const char* native) {
    if (index >= args.size()) throw std::runtime_error(std::string("argumento ausente em ") + native);
    if (const auto* number = std::get_if<double>(&args[index])) return *number;
    throw std::runtime_error(std::string("argumento numérico inválido em ") + native);
}

using RenderSink = std::function<void(const RenderCommand&)>;
using AssetExists = std::function<bool(const std::string&)>;

// The immediate sink preserves interleaving with 3D draws and state changes.
inline void registerRenderBindings(VM& vm, AssetExists assetExists, RenderSink sink,
                                  doodle::text_api::Measure measure) {
    auto emit = [sink](RenderCommand command) { sink(command); };
    vm.addNative("draw_clear", [emit](Instance&, std::vector<Value>& args) {
        RenderCommand c; c.kind = RenderCommand::Kind::Clear; c.color = static_cast<std::uint32_t>(renderNumber(args, 0, "draw_clear")); emit(c); return Value();
    });
    vm.addNative("draw_rectangle", [emit](Instance&, std::vector<Value>& args) {
        RenderCommand c; c.kind = RenderCommand::Kind::Rectangle;
        c.x = renderNumber(args, 0, "draw_rectangle"); c.y = renderNumber(args, 1, "draw_rectangle");
        c.width = renderNumber(args, 2, "draw_rectangle"); c.height = renderNumber(args, 3, "draw_rectangle");
        c.color = static_cast<std::uint32_t>(renderNumber(args, 4, "draw_rectangle"));
        c.alpha = args.size() > 5 ? renderNumber(args, 5, "draw_rectangle") : 1; emit(c); return Value();
    });
    vm.addNative("draw_gradient", [emit](Instance&, std::vector<Value>& args) {
        RenderCommand c; c.kind = RenderCommand::Kind::Gradient;
        c.x = renderNumber(args, 0, "draw_gradient"); c.y = renderNumber(args, 1, "draw_gradient");
        c.width = renderNumber(args, 2, "draw_gradient"); c.height = renderNumber(args, 3, "draw_gradient");
        c.color = static_cast<std::uint32_t>(renderNumber(args, 4, "draw_gradient"));
        c.secondColor = static_cast<std::uint32_t>(renderNumber(args, 5, "draw_gradient"));
        c.alpha = args.size() > 6 ? renderNumber(args, 6, "draw_gradient") : 1;
        c.secondAlpha = args.size() > 7 ? renderNumber(args, 7, "draw_gradient") : 1; emit(c); return Value();
    });
    vm.addNative("draw_sprite", [assetExists, emit](Instance&, std::vector<Value>& args) {
        if (args.empty()) throw std::runtime_error("draw_sprite espera um caminho");
        const std::string path = toString(args[0]);
        if (!assetExists || !assetExists(path)) return Value(false);
        RenderCommand c; c.kind = RenderCommand::Kind::Image; c.textOrAsset = path;
        c.x = renderNumber(args, 1, "draw_sprite"); c.y = renderNumber(args, 2, "draw_sprite");
        c.width = renderNumber(args, 3, "draw_sprite"); c.height = renderNumber(args, 4, "draw_sprite");
        c.alpha = args.size() > 5 ? renderNumber(args, 5, "draw_sprite") : 1; emit(c); return Value(true);
    });
    doodle::text_api::registerBindings(vm, std::move(measure), [emit](double x, double y, const std::string& text,
                                                                       double size, double color, double alpha) {
        RenderCommand c; c.kind = RenderCommand::Kind::Text; c.x = x; c.y = y; c.textOrAsset = text;
        c.textSize = size; c.color = static_cast<std::uint32_t>(color); c.alpha = alpha; emit(c);
    });
}

inline void registerRenderBindings(VM& vm, Services& services, std::vector<RenderCommand>& commands,
                                  doodle::text_api::Measure measure) {
    registerRenderBindings(vm,
        [&services](const std::string& path) { Bytes bytes; return services.resources.read(path, bytes); },
        [&commands](const RenderCommand& command) { commands.push_back(command); }, std::move(measure));
}

inline void presentRenderCommands(Services& services, std::vector<RenderCommand>& commands) {
    services.display.present(commands);
    commands.clear();
}

}  // namespace doodle::platform
