#pragma once

#include "platform_services.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <map>

namespace doodle::platform {

// File-backed save namespaces for portable hosts. The record framing stores
// byte lengths, so serialized game saves may safely contain newlines.
class FileSaves final : public Saves {
public:
    explicit FileSaves(std::filesystem::path file) : file_(std::move(file)) { load(); }

    bool read(const std::string& nameSpace, std::string& value) override {
        const auto found = values_.find(nameSpace);
        if (found == values_.end()) return false;
        value = found->second;
        return true;
    }

    bool write(const std::string& nameSpace, const std::string& value) override {
        values_[nameSpace] = value;
        return persist();
    }

    bool erase(const std::string& nameSpace) override {
        const bool existed = values_.erase(nameSpace) != 0;
        return persist() && existed;
    }

private:
    static constexpr const char* formatHeader = "DOODLE-SAVES-1";
    std::filesystem::path file_;
    std::map<std::string, std::string> values_;

    void load() {
        std::ifstream in(file_, std::ios::binary);
        std::string line;
        if (!std::getline(in, line)) return;
        if (line != formatHeader) {
            // Read the previous two-line format for saves created by early Linux builds.
            std::string nameSpace = std::move(line), value;
            while (std::getline(in, value)) {
                values_[nameSpace] = value;
                if (!std::getline(in, nameSpace)) break;
            }
            return;
        }
        while (std::getline(in, line)) {
            std::istringstream lengths(line);
            std::size_t nameSize = 0, valueSize = 0;
            if (!(lengths >> nameSize >> valueSize)) break;
            std::string nameSpace(nameSize, '\0'), value(valueSize, '\0');
            if (!in.read(nameSpace.data(), static_cast<std::streamsize>(nameSize)) ||
                !in.read(value.data(), static_cast<std::streamsize>(valueSize))) break;
            char separator = 0;
            if (!in.get(separator) || separator != '\n') break;
            values_[std::move(nameSpace)] = std::move(value);
        }
    }

    bool persist() const {
        std::error_code ec;
        if (!file_.parent_path().empty()) std::filesystem::create_directories(file_.parent_path(), ec);
        if (ec) return false;
        std::ofstream out(file_, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << formatHeader << '\n';
        for (const auto& entry : values_) {
            out << entry.first.size() << '\t' << entry.second.size() << '\n';
            out.write(entry.first.data(), static_cast<std::streamsize>(entry.first.size()));
            out.write(entry.second.data(), static_cast<std::streamsize>(entry.second.size()));
            out.put('\n');
            if (!out) return false;
        }
        out.flush();
        return bool(out);
    }
};

}  // namespace doodle::platform
