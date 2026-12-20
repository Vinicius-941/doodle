#pragma once

#include "bus.h"
#include "platform_services.h"
#include "program_context.h"
#include <functional>
#include <memory>

struct SDL_Window;

class GPU {
public:
    GPU(SDL_Window*, doodle::platform::Resources&, std::function<doodle::ProgramContext()>);
    ~GPU();
    void begin(double now);
    void draw(const bus::Draw& command, const std::string& label);
    Value three(const std::string& name, std::vector<Value>& args);
    double measure(const std::string& label, double size);
    void freeze();
    void snapshot(const std::string& path);
    void atlas(bus::Packet& stream,const std::string& file,unsigned count);
    unsigned textureBytes()const;
    void present(const std::string& capturePng);
    unsigned triangles() const;
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
