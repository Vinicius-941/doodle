#include "../engine/render_bindings.h"
#include "compiler.h"

#include <map>

using namespace doodle::platform;

struct FakeResources : Resources {
    bool read(const std::string& path, Bytes& bytes) override {
        if (path != "icon.png") return false;
        bytes = {1, 2, 3}; return true;
    }
    std::vector<ResourceEntry> list(const std::string&) override { return {}; }
};
struct FakeSaves : Saves {
    bool read(const std::string&, std::string&) override { return false; }
    bool write(const std::string&, const std::string&) override { return true; }
    bool erase(const std::string&) override { return false; }
};
struct FakeInput : Input {
    void poll() override {}
    bool held(Button, unsigned) const override { return false; }
    bool justPressed(Button, unsigned) const override { return false; }
    GamepadAxes axes(unsigned) const override { return {}; }
    void vibrate(unsigned, double, double) override {}
};
struct FakeDisplay : Display {
    void present(const std::vector<RenderCommand>& frame) override { last = frame; }
    std::vector<RenderCommand> last;
};
struct FakeAudio : Audio { int submit(const AudioEvent&) override { return 0; } };
struct FakeTime : Time {
    double monotonicSeconds() const override { return 0; }
    double frameDeltaSeconds() const override { return 1.0 / 60; }
    std::int64_t unixSeconds() const override { return 0; }
    int utcOffsetMinutes() const override { return 0; }
    std::string localDateTime() const override { return "2026-12-14 12:00"; }
    bool configureCivilTime(int, bool, const std::string&) override { return true; }
};
struct FakeNetwork : Network { bool get(const std::string&, Bytes&, std::string&) override { return false; } };
struct FakeSignature : SignatureVerifier { bool verify(const Bytes&, const Bytes&, const Bytes&) const override { return false; } };

int main() {
    FakeResources resources; FakeSaves saves; FakeInput input; FakeDisplay display;
    FakeAudio audio; FakeTime time; FakeNetwork network; FakeSignature signatures;
    Services services{resources, saves, input, display, audio, time, network, signatures};
    std::vector<RenderCommand> commands;
    VM vm;
    registerRenderBindings(vm, services, commands, [](const std::string& s, double size) { return s.size() * size; });
    const auto object = vm.instantiate(compile(R"(
object RenderProbe
var found = false
var missing = true
function draw() {
    draw_clear(0x000000)
    draw_rectangle(1, 2, 3, 4, 0xABCDEF, 0.5)
    draw_gradient(5, 6, 7, 8, 0x111111, 0xEEEEEE, 0.2, 0.8)
    found = draw_sprite("icon.png", 9, 10, 11, 12, 0.7)
    missing = draw_sprite("missing.png", 9, 10, 11, 12)
    draw_text(13, 14, "Doodle", 9, 0xFFFFFF, 1)
}
)", "render_probe.doo", vm, false));
    vm.call(*object, "draw");
    if (commands.size() != 5 || !truthy(*object->field("found")) || truthy(*object->field("missing"))) return 1;
    if (commands[0].kind != RenderCommand::Kind::Clear || commands[0].color != 0) return 2;
    if (commands[1].kind != RenderCommand::Kind::Rectangle || commands[1].x != 1 || commands[1].alpha != 0.5) return 3;
    if (commands[2].kind != RenderCommand::Kind::Gradient || commands[2].secondColor != 0xEEEEEE ||
        commands[2].alpha != 0.2 || commands[2].secondAlpha != 0.8) return 4;
    if (commands[3].kind != RenderCommand::Kind::Image || commands[3].textOrAsset != "icon.png") return 5;
    if (commands[4].kind != RenderCommand::Kind::Text || commands[4].textOrAsset != "Doodle") return 6;
    presentRenderCommands(services, commands);
    if (commands.size() || display.last.size() != 5) return 7;
    return 0;
}
