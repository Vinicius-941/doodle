#include "platform_services.h"
#include "platform_bindings.h"
#include "render_bindings.h"
#include "compiler.h"

#include <map>

using namespace doodle::platform;

struct TestResources : Resources {
    bool read(const std::string& path, Bytes& bytes) override {
        auto it = files.find(path);
        if (it == files.end()) return false;
        bytes = it->second;
        return true;
    }
    std::vector<ResourceEntry> list(const std::string&) override { return {{"asset.bin", false, 3}}; }
    std::map<std::string, Bytes> files{{"asset.bin", {1, 2, 3}}};
};
struct TestSaves : Saves {
    bool read(const std::string& ns, std::string& data) override {
        auto it = dataByNamespace.find(ns);
        if (it == dataByNamespace.end()) return false;
        data = it->second;
        return true;
    }
    bool write(const std::string& ns, const std::string& data) override { dataByNamespace[ns] = data; return true; }
    bool erase(const std::string& ns) override { return dataByNamespace.erase(ns) != 0; }
    std::map<std::string, std::string> dataByNamespace;
};
struct TestInput : Input {
    void poll() override { heldButtons.beginFrame(); heldButtons.set(BTN_ACTION_1, true); }
    bool held(Button button, unsigned) const override { return heldButtons.held(button); }
    bool justPressed(Button button, unsigned) const override { return heldButtons.justPressed(button); }
    GamepadAxes axes(unsigned) const override { return currentAxes; }
    void vibrate(unsigned, double, double) override {}
    DigitalInputState heldButtons;
    GamepadAxes currentAxes{0, 0, 0.25, -0.5};
};
struct TestDisplay : Display {
    void present(const std::vector<RenderCommand>& frame) override { lastFrame = frame; }
    std::vector<RenderCommand> lastFrame;
};
struct TestAudio : Audio { int submit(const AudioEvent&) override { return ++events; } int events = 0; };
struct TestTime : Time {
    double monotonicSeconds() const override { return 2.5; }
    double frameDeltaSeconds() const override { return 1.0 / 30.0; }
    std::int64_t unixSeconds() const override { return 123; }
    int utcOffsetMinutes() const override { return -180; }
    std::string localDateTime() const override { return "2026-12-14 19:08"; }
    bool configureCivilTime(int offset, bool manual, const std::string& value) override {
        configuredOffset = offset; configuredManual = manual; configuredValue = value; return true;
    }
    int configuredOffset = 0;
    bool configuredManual = false;
    std::string configuredValue;
};
struct TestNetwork : Network { bool get(const std::string&, Bytes&, std::string&) override { return false; } };
struct TestSignatures : SignatureVerifier {
    bool verify(const Bytes&, const Bytes&, const Bytes&) const override { return true; }
};

int main() {
    TestResources resources;
    TestSaves saves;
    TestInput input;
    TestDisplay display;
    TestAudio audio;
    TestTime time;
    TestNetwork network;
    TestSignatures signatures;
    Services services{resources, saves, input, display, audio, time, network, signatures};

    Bytes bytes;
    if (!services.resources.read("asset.bin", bytes) || bytes.size() != 3) return 1;
    if (!services.saves.write("game:quadrado", "score\t7") ) return 2;
    std::string save;
    if (!services.saves.read("game:quadrado", save) || save != "score\t7") return 3;
    services.input.poll();
    if (!services.input.justPressed(BTN_ACTION_1)) return 4;
    RenderCommand text;
    text.kind = RenderCommand::Kind::Text;
    text.textOrAsset = "Doodle";
    services.display.present({text});
    if (display.lastFrame.size() != 1 || display.lastFrame[0].textOrAsset != "Doodle") return 5;
    AudioEvent tone;
    if (services.audio.submit(tone) != 1 || services.time.monotonicSeconds() != 2.5) return 6;
    if (!services.signatures.verify({}, {}, {})) return 7;

    VM vm;
    registerRuntimeBindings(vm, doodle::ProgramContext::firmware(), services);
    const std::string source = R"(
object ServiceProbe
var score = ""
var pressed = false
var civilDate = ""
var civilTime = ""
var frame = 0
var offset = 0
var configured = false
var rawSave = ""
var buttonLabel = ""
var lookX = 0
var lookY = 0
function run() {
    save_set("record", "42")
    score = save_get("record", "missing")
    pressed = button_check_pressed(btn_action_1)
    civilDate = clock_date()
    civilTime = clock_time()
    frame = delta_time()
    offset = system_clock_offset()
    configured = system_clock_config(-120, true, "2026-12-14 21:10")
    rawSave = game_save_data("quadrado")
    buttonLabel = button_name(btn_action_1)
    lookX = look_x()
    lookY = look_y(2)
}
)";
    auto probe = vm.instantiate(compile(source, "services.doo", vm, true));
    vm.call(*probe, "run");
    if (std::get<std::string>(*probe->field("score")) != "42") return 8;
    if (!truthy(*probe->field("pressed"))) return 9;
    if (std::get<std::string>(*probe->field("civilDate")) != "14/12") return 10;
    if (std::get<std::string>(*probe->field("civilTime")) != "19:08") return 11;
    if (std::get<double>(*probe->field("frame")) != 1.0 / 30.0) return 12;
    if (std::get<double>(*probe->field("offset")) != -180) return 13;
    if (!truthy(*probe->field("configured")) || time.configuredOffset != -120 || !time.configuredManual ||
        time.configuredValue != "2026-12-14 21:10") return 14;
    if (std::get<std::string>(*probe->field("rawSave")) != "score\t7") return 20;
    if (std::get<std::string>(*probe->field("buttonLabel")) != "A") return 21;
    if (std::get<double>(*probe->field("lookX")) != 0.25 || std::get<double>(*probe->field("lookY")) != -0.5) return 22;
    if (saves.dataByNamespace.count("firmware:sistema") != 1) return 15;
    if (saves.dataByNamespace.count("game:quadrado") != 1) return 16;

    doodle::ProgramContext current = doodle::ProgramContext::firmware();
    saves.erase("firmware:sistema");
    saves.erase("game:quadrado");
    double scale = 1;
    RuntimeBindingServices runtime{ saves, input, time, {}, [&] { return scale; }, [&](double value) { scale = value; } };
    VM dynamicVm;
    registerRuntimeBindings(dynamicVm, [&current] { return current; }, runtime);
    auto dynamicProbe = dynamicVm.instantiate(compile(R"(
object DynamicContextProbe
function run() { save_set("owner", "active") time_set_scale(0.5) }
)", "dynamic-context.doo", dynamicVm, true));
    dynamicVm.call(*dynamicProbe, "run");
    if (scale != 0.5) return 19;
    current = doodle::ProgramContext::game("quadrado");
    dynamicVm.call(*dynamicProbe, "run");
    if (saves.dataByNamespace.size() != 2 || !saves.dataByNamespace.count("firmware:sistema") ||
        !saves.dataByNamespace.count("game:quadrado"))
        return 17;

    VM renderVm;
    std::vector<RenderCommand::Kind> order;
    registerRenderBindings(renderVm, [](const std::string&) { return true; },
        [&](const RenderCommand& command) { order.push_back(command.kind); },
        [](const std::string& value, double size) { return value.size() * size * 0.5; });
    auto renderProbe = renderVm.instantiate(compile(R"(
object ImmediateDraw
function draw() {
    draw_rectangle(1, 2, 3, 4, 0xFFCC00)
    draw_text(5, 6, "Doodle", 9, 0x000000)
    draw_clear(0xFFFFFF)
}
)", "immediate.doo", renderVm, false));
    renderVm.call(*renderProbe, "draw");
    if (order != std::vector<RenderCommand::Kind>{RenderCommand::Kind::Rectangle, RenderCommand::Kind::Text,
                                                   RenderCommand::Kind::Clear}) return 18;
    return 0;
}
