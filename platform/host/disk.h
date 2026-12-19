#pragma once
#include "../guest/ui.h"

// Windows storage device. Public methods serialize access among local consoles.
class Disk {
public:
    static constexpr uint32_t capacity = 2048000000u;
    Disk();
    std::vector<ui::Game> list(bool catalog);
    uint32_t used();
    std::string preview(std::string id, std::string& hash);
    void install(std::string id, std::string expected={});
    void remove(std::string id);
    std::string launch(std::string id);
};
