#include "compiler.h"
#include "text_api.h"

#include <stdexcept>
#include <string>

#define CHECK(c) do { if (!(c)) return __LINE__; } while (0)

int main() {
    VM vm;
    int draws = 0;
    doodle::text_api::registerBindings(vm,
        [](const std::string& s, double size) { return s.size() * size; },
        [&](double x, double y, const std::string& s, double size, double color, double alpha) {
            if (x == 4 && y == 5 && s == "ui" && size == 9 && color == 0xFFFFFF && alpha == 0.5) ++draws;
        });
    const std::string source = R"(
object TextProbe
var width = 0
var shortened = ""
var lines
function run() {
    width = string_width("abcd", 2)
    shortened = string_shorten("abcdef", 8, 2)
    lines = string_wrap("ab cd ef", 6, 1)
    draw_text(4, 5, "ui", 9, 0xFFFFFF, 0.5)
}
)";
    auto object = vm.instantiate(compile(source, "text_probe.doo", vm, false));
    vm.call(*object, "run");
    CHECK(std::get<double>(*object->field("width")) == 8);
    CHECK(!std::get<std::string>(*object->field("shortened")).empty());
    const auto lines = std::get<std::shared_ptr<Array>>(*object->field("lines"));
    CHECK(lines && lines->size() >= 2);
    CHECK(draws == 1);

    VM missingMeasure;
    bool rejected = false;
    try { doodle::text_api::registerBindings(missingMeasure, {}, {}); }
    catch (const std::invalid_argument&) { rejected = true; }
    CHECK(rejected);
    return 0;
}
