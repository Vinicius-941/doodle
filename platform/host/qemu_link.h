#pragma once

#include <cstddef>
#include <memory>

// This adapter transports device messages only. The guest initiates the
// protocol on /dev/vport0p1 once Linux is ready.
class QemuLink {
public:
    QemuLink();
    ~QemuLink();
    QemuLink(const QemuLink&) = delete;
    QemuLink& operator=(const QemuLink&) = delete;
    void read(void* dst, std::size_t n);
    void write(const void* src, std::size_t n);
    bool ready(int timeoutMs);

private:
    struct State;
    std::unique_ptr<State> state;
};
