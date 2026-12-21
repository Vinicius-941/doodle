// Doodle 0.3. Link game_ram.cpp once into the guest executable.
#pragma once

#include <cstddef>

namespace doodle::ram {
inline constexpr std::size_t Capacity = 32u * 1024u * 1024u;

enum class Failure { None, Uninitialized, InvalidAlignment, CapacityExceeded, Fragmented, InvalidBlock };

struct Stats {
    std::size_t used;          // Charged spans, including block headers and rounding.
    std::size_t peak;
    std::size_t allocations;   // Successful allocations since initialize/reset.
    std::size_t live;
    std::size_t failures;
    std::size_t lastRejected;  // Requested bytes, before metadata and alignment.
    std::size_t largestFree;   // Largest ordinary allocation currently possible.
    Failure failure;
};

// The caller supplies one writable, 16-byte-aligned 32 MiB mapping. Initialize
// before starting the game. Keep it mapped until all its objects are gone.
bool initialize(void* base, std::size_t bytes = Capacity) noexcept;
bool reset() noexcept;        // Fails if any allocations remain alive.
bool owns(const void* ptr) noexcept;
Stats stats() noexcept;
const char* reason(Failure failure) noexcept;

// Explicit operations always use game RAM, independent of the current Scope.
// Like realloc, failure leaves the old block intact. Size zero frees it.
void* allocate(std::size_t bytes, std::size_t alignment = alignof(std::max_align_t)) noexcept;
void* reallocate(void* ptr, std::size_t bytes) noexcept;
void release(void* ptr) noexcept;
void* reserveStack(std::size_t bytes) noexcept; // 4 KiB alignment. Use release after joining.

// While enabled on this thread, all replaceable C++ new operators must allocate
// here or fail. Deletion follows the address even when the caller changed scope.
class Scope {
    bool previous_;
public:
    explicit Scope(bool enabled = true) noexcept;
    ~Scope() noexcept;
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

bool active() noexcept;
} // namespace doodle::ram
