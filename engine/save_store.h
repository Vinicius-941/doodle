// Portable per-program save port and a scoped view that cannot select another game's namespace.
#pragma once

#include "program_context.h"

#include <string>

namespace doodle {

class SaveRepository {
public:
    virtual ~SaveRepository() = default;
    virtual bool read(const std::string& nameSpace, std::string& serializedData) = 0;
    virtual bool write(const std::string& nameSpace, const std::string& serializedData) = 0;
    virtual bool erase(const std::string& nameSpace) = 0;
};

class ScopedSaveStore {
public:
    ScopedSaveStore(const ProgramContext& context, SaveRepository& repository)
        : nameSpace(context.saveNamespace()), repo(repository) {}

    bool read(std::string& serializedData) { return repo.read(nameSpace, serializedData); }
    bool write(const std::string& serializedData) { return repo.write(nameSpace, serializedData); }
    bool erase() { return repo.erase(nameSpace); }

private:
    const std::string nameSpace;
    SaveRepository& repo;
};

}  // namespace doodle
