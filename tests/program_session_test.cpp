// Standalone contract checks for the portable session and save adapters.
#include "program_session.h"
#include "save_store.h"

#include <map>
#include <string>

using namespace doodle;

class MemorySaveRepository final : public SaveRepository {
public:
    bool read(const std::string& nameSpace, std::string& serializedData) override {
        const auto it = data.find(nameSpace);
        if (it == data.end()) return false;
        serializedData = it->second;
        return true;
    }
    bool write(const std::string& nameSpace, const std::string& serializedData) override {
        data[nameSpace] = serializedData;
        return true;
    }
    bool erase(const std::string& nameSpace) override { return data.erase(nameSpace) != 0; }

private:
    std::map<std::string, std::string> data;
};

int main() {
    ProgramSession session;
    if (!session.current().isFirmware() || !session.current().mayCallNative("system_launch")) return 1;

    session.launchGame("quadrado");
    if (session.current().isFirmware() || session.current().mayCallNative("system_launch")) return 2;

    MemorySaveRepository repository;
    ScopedSaveStore quadradoSave(session.current(), repository);
    quadradoSave.write("quadrado-data");
    ScopedSaveStore anotherGameSave(ProgramContext::game("doo-craft"), repository);
    std::string value;
    if (anotherGameSave.read(value)) return 3;
    if (!quadradoSave.read(value) || value != "quadrado-data") return 4;

    session.returnHome();
    if (!session.current().isFirmware()) return 5;

    session.launchGame("doo-craft");
    session.bootFirmware();  // host recovery resets ownership after a firmware reload
    if (!session.current().isFirmware()) return 6;
    return 0;
}
