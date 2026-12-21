// VM bindings for text measurement/layout with host-supplied rendering metrics.
#pragma once

#include "texto.h"
#include "vm.h"

#include <functional>
#include <stdexcept>
#include <string>

namespace doodle::text_api {

using Measure = std::function<double(const std::string&, double)>;
using Draw = std::function<void(double, double, const std::string&, double, double, double)>;

inline double numberArg(const std::vector<Value>& args, std::size_t index, const char* name) {
    if (index < args.size()) {
        if (const auto* number = std::get_if<double>(&args[index])) return *number;
    }
    throw std::runtime_error(std::string("argumento numérico ausente ou inválido em ") + name);
}

inline std::string stringArg(const std::vector<Value>& args, std::size_t index, const char* name) {
    if (index < args.size()) return toString(args[index]);
    throw std::runtime_error(std::string("argumento de texto ausente em ") + name);
}

inline double optionalNumber(const std::vector<Value>& args, std::size_t index, double fallback, const char* name) {
    return index < args.size() ? numberArg(args, index, name) : fallback;
}

inline void registerBindings(VM& vm, Measure measure, Draw draw) {
    if (!measure) throw std::invalid_argument("text_api precisa de callback de medição");
    vm.addNative("string_width", [measure](Instance&, std::vector<Value>& args) {
        return Value(measure(stringArg(args, 0, "string_width"), numberArg(args, 1, "string_width")));
    });
    vm.addNative("string_shorten", [measure](Instance&, std::vector<Value>& args) {
        const auto text = stringArg(args, 0, "string_shorten");
        const double width = numberArg(args, 1, "string_shorten");
        const double size = numberArg(args, 2, "string_shorten");
        return Value(encurtaTexto(text, width, [measure, size](const std::string& part) { return measure(part, size); }));
    });
    vm.addNative("string_wrap", [measure](Instance&, std::vector<Value>& args) {
        const auto text = stringArg(args, 0, "string_wrap");
        const double width = numberArg(args, 1, "string_wrap");
        const double size = numberArg(args, 2, "string_wrap");
        auto lines = std::make_shared<Array>();
        for (const auto& line : quebraLinhas(text, width, [measure, size](const std::string& part) {
                 return measure(part, size);
             })) lines->push_back(Value(line));
        return Value(lines);
    });
    vm.addNative("draw_text", [draw = std::move(draw)](Instance&, std::vector<Value>& args) {
        if (!draw) return Value();
        draw(numberArg(args, 0, "draw_text"), numberArg(args, 1, "draw_text"),
             stringArg(args, 2, "draw_text"), numberArg(args, 3, "draw_text"),
             numberArg(args, 4, "draw_text"), optionalNumber(args, 5, 1, "draw_text"));
        return Value();
    });
}

}  // namespace doodle::text_api
