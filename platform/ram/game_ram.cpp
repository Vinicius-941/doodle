#include "game_ram.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <new>
#if defined(_WIN32)
#include <malloc.h>
#endif

namespace doodle::ram {
namespace {
using Word = std::uint32_t;
constexpr Word End = Capacity;
constexpr Word Busy = 0x80000000u;
constexpr Word Alignment = 16;
constexpr unsigned BinCount = 26; // Floor(log2(32 MiB)) + 1
static_assert(alignof(std::max_align_t) <= Alignment);
static_assert(Capacity < Busy);

// All block metadata lives inside the same bounded mapping as the payload.
// Offsets keep it equally sized on both the test host and a 32-bit guest.
struct alignas(Alignment) Block {
    Word span;       // Total size with busy bit, always a multiple of Alignment.
    Word previous;   // Physical predecessor's span (0 at base).
    Word a;          // Free list predecessor or requested payload size.
    Word b;          // Free list successor or requested alignment.
    Word size() const noexcept { return span & ~Busy; }
    bool busy() const noexcept { return (span & Busy) != 0; }
};
constexpr Word Header = sizeof(Block);
constexpr Word Minimum = Header + Alignment;
static_assert(Header == Alignment);

// The fixed allocator controller is a system service. No dynamic allocation
// occurs in the allocator, diagnostics, or its lock.
struct Arena {
    unsigned char* base;
    Word bins[BinCount];
    Stats counters;
};
Arena arena{};
std::atomic_flag mutex = ATOMIC_FLAG_INIT;
thread_local bool enabled = false;
struct Lock {
    Lock() noexcept { while (mutex.test_and_set(std::memory_order_acquire)) {} }
    ~Lock() noexcept { mutex.clear(std::memory_order_release); }
};

unsigned bin(Word span) noexcept {
#if defined(__GNUC__) || defined(__clang__)
    return 31u - static_cast<unsigned>(__builtin_clz(span));
#else
    unsigned index = 0;
    while (span >>= 1u) ++index;
    return index;
#endif
}

Block& at(Word offset) noexcept {
    return *reinterpret_cast<Block*>(arena.base + offset);
}

bool inside(const void* ptr) noexcept {
    const auto start = reinterpret_cast<std::uintptr_t>(arena.base);
    const auto address = reinterpret_cast<std::uintptr_t>(ptr);
    return arena.base && address >= start && address - start < Capacity;
}

void put(Word offset, Word span, Word previous) noexcept {
    auto& head = arena.bins[bin(span)];
    ::new (arena.base + offset) Block{span, previous, End, head};
    if (head != End) at(head).a = offset;
    head = offset;
    if (offset + span < End) at(offset + span).previous = span;
}

void unlinkFree(Word offset) noexcept {
    auto& node = at(offset);
    if (node.a == End) arena.bins[bin(node.size())] = node.b;
    else at(node.a).b = node.b;
    if (node.b != End) at(node.b).a = node.a;
}

void rebuild() noexcept {
    arena.counters = {};
    for (auto& head : arena.bins) head = End;
    put(0, End, 0);
}

void* deny(std::size_t bytes, Failure why) noexcept {
    ++arena.counters.failures;
    arena.counters.lastRejected = bytes;
    arena.counters.failure = why;
    return nullptr;
}

Word required(std::size_t bytes) noexcept {
    // Check before narrowing and rounding so even SIZE_MAX cannot wrap.
    if (bytes > Capacity - Header) return 0;
    if (!bytes) bytes = 1;
    return (static_cast<Word>(bytes) + Header + Alignment - 1) & ~(Alignment - 1);
}

void charge(Word span) noexcept {
    auto& stats = arena.counters;
    stats.used += span;
    if (stats.peak < stats.used) stats.peak = stats.used;
}

void* take(std::size_t bytes, std::size_t alignment) noexcept {
    if (!arena.base) return deny(bytes, Failure::Uninitialized);
    if (!alignment || (alignment & (alignment - 1)) || alignment > Capacity)
        return deny(bytes, Failure::InvalidAlignment);
    if (alignment < Alignment) alignment = Alignment;
    const Word need = required(bytes);
    if (!need || need > Capacity - arena.counters.used)
        return deny(bytes, Failure::CapacityExceeded);

    for (unsigned bucket = bin(need); bucket < BinCount; ++bucket) {
        for (Word off = arena.bins[bucket]; off != End; off = at(off).b) {
            auto& original = at(off);
            const Word available = original.size();
            if (available < need) continue;
            const auto address = reinterpret_cast<std::uintptr_t>(arena.base + off + Header);
            Word padding = static_cast<Word>((0u - address) & (alignment - 1));
            if (padding && padding < Minimum) padding += static_cast<Word>(alignment);
            if (padding > available - need) continue;

            // No mutation until a full fit, including alignment, is known.
            const Word prev = original.previous;
            unlinkFree(off);
            const Word pos = off + padding;
            const Word remainder = available - padding - need;
            const Word span = remainder < Minimum ? need + remainder : need;
            ::new (arena.base + pos) Block{span | Busy, padding ? padding : prev,
                                          static_cast<Word>(bytes), static_cast<Word>(alignment)};
            if (padding) put(off, padding, prev);
            if (remainder >= Minimum) put(pos + span, remainder, span);
            else if (pos + span < End) at(pos + span).previous = span;
            charge(span);
            ++arena.counters.allocations;
            ++arena.counters.live;
            return arena.base + pos + Header;
        }
    }
    return deny(bytes, Failure::Fragmented);
}

Word findBlock(const void* ptr) noexcept {
    if (!inside(ptr)) return End;
    const auto relative = reinterpret_cast<std::uintptr_t>(ptr) -
                          reinterpret_cast<std::uintptr_t>(arena.base);
    if (relative < Header || relative % Alignment) return End;
    const Word pos = static_cast<Word>(relative - Header);
    const auto& node = at(pos);
    if (!node.busy() || node.size() < Minimum || node.size() > End - pos ||
        node.size() % Alignment || node.a > node.size() - Header) return End;
    return pos;
}

void giveBack(Word pos) noexcept {
    Word size = at(pos).size();
    Word previous = at(pos).previous;
    arena.counters.used -= size;
    --arena.counters.live;
    at(pos).span = size;
    const Word next = pos + size;
    if (next < End && !at(next).busy()) {
        unlinkFree(next);
        size += at(next).size();
    }
    if (previous && !at(pos - previous).busy()) {
        pos -= previous;
        unlinkFree(pos);
        size += previous;
        previous = at(pos).previous;
    }
    put(pos, size, previous);
}
} // namespace

bool initialize(void* base, std::size_t bytes) noexcept {
    Lock lock;
    if (bytes != Capacity || !base || reinterpret_cast<std::uintptr_t>(base) % Alignment ||
        arena.counters.live) return false;
    arena.base = static_cast<unsigned char*>(base);
    rebuild();
    return true;
}

bool reset() noexcept {
    Lock lock;
    if (!arena.base || arena.counters.live) return false;
    rebuild();
    return true;
}

bool owns(const void* ptr) noexcept {
    Lock lock;
    return inside(ptr);
}

Stats stats() noexcept {
    Lock lock;
    auto result = arena.counters;
    if (arena.base) {
        for (unsigned i = BinCount; i-- > 0 && !result.largestFree;) {
            for (Word pos = arena.bins[i]; pos != End; pos = at(pos).b) {
                auto room = at(pos).size() - Header;
                if (room > result.largestFree) result.largestFree = room;
            }
        }
    }
    return result;
}

const char* reason(Failure failure) noexcept {
    switch (failure) {
    case Failure::None: return "";
    case Failure::Uninitialized: return "RAM do jogo não inicializada";
    case Failure::InvalidAlignment: return "alinhamento inválido";
    case Failure::CapacityExceeded: return "limite de 32 MiB do jogo";
    case Failure::Fragmented: return "sem bloco contíguo alinhado";
    case Failure::InvalidBlock: return "bloco de memória inválido";
    }
    return "erro de memória";
}

void* allocate(std::size_t bytes, std::size_t alignment) noexcept {
    Lock lock;
    return take(bytes, alignment);
}

void release(void* ptr) noexcept {
    if (!ptr) return;
    Lock lock;
    auto pos = findBlock(ptr);
    if (pos == End) { deny(0, Failure::InvalidBlock); return; }
    giveBack(pos);
}

void* reserveStack(std::size_t bytes) noexcept {
    return allocate(bytes, 4096);
}

void* reallocate(void* ptr, std::size_t bytes) noexcept {
    if (!ptr) return allocate(bytes);
    if (!bytes) { release(ptr); return nullptr; }
    Lock lock;
    const auto pos = findBlock(ptr);
    if (pos == End) return deny(bytes, Failure::InvalidBlock);
    auto& node = at(pos);
    const auto need = required(bytes);
    if (!need) return deny(bytes, Failure::CapacityExceeded);
    const Word oldSize = node.size();
    const Word next = pos + oldSize;
    const Word adjacent = next < End && !at(next).busy() ? at(next).size() : 0;
    const Word available = oldSize + adjacent;
    if (need <= available) {
        if (adjacent) unlinkFree(next);
        const Word size = available - need < Minimum ? available : need;
        node.span = size | Busy;
        node.a = static_cast<Word>(bytes);
        if (available > size) put(pos + size, available - size, size);
        else if (pos + size < End) at(pos + size).previous = size;
        arena.counters.used -= oldSize;
        charge(size);
        return ptr;
    }
    // Both spans must fit during a move. Failure preserves the old payload.
    void* moved = take(bytes, node.b);
    if (!moved) return nullptr;
    std::memcpy(moved, ptr, node.a);
    giveBack(pos);
    return moved;
}

Scope::Scope(bool value) noexcept : previous_(enabled) { enabled = value; }
Scope::~Scope() noexcept { enabled = previous_; }
bool active() noexcept { return enabled; }
} // namespace doodle::ram

namespace {
void* reserveCpp(std::size_t size, std::size_t alignment = 0) noexcept {
    if (doodle::ram::active())
        return alignment ? doodle::ram::allocate(size, alignment) : doodle::ram::allocate(size);
    if (!size) size = 1;
    if (!alignment) return std::malloc(size);
#if defined(_WIN32)
    return _aligned_malloc(size, alignment);
#else
    void* ptr = nullptr;
    return posix_memalign(&ptr, alignment, size) == 0 ? ptr : nullptr;
#endif
}

void* checked(void* ptr) {
    if (!ptr) throw std::bad_alloc();
    return ptr;
}

void dispose(void* ptr, bool aligned = false) noexcept {
    if (!ptr) return;
    if (doodle::ram::owns(ptr)) { doodle::ram::release(ptr); return; }
#if defined(_WIN32)
    if (aligned) { _aligned_free(ptr); return; }
#else
    (void)aligned;
#endif
    std::free(ptr);
}
} // namespace

void* operator new(std::size_t n) { return checked(reserveCpp(n)); }
void* operator new[](std::size_t n) { return checked(reserveCpp(n)); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept { return reserveCpp(n); }
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept { return reserveCpp(n); }
void* operator new(std::size_t n, std::align_val_t a) { return checked(reserveCpp(n, std::size_t(a))); }
void* operator new[](std::size_t n, std::align_val_t a) { return checked(reserveCpp(n, std::size_t(a))); }
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept { return reserveCpp(n, std::size_t(a)); }
void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept { return reserveCpp(n, std::size_t(a)); }

void operator delete(void* p) noexcept { dispose(p); }
void operator delete[](void* p) noexcept { dispose(p); }
void operator delete(void* p, std::size_t) noexcept { dispose(p); }
void operator delete[](void* p, std::size_t) noexcept { dispose(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { dispose(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { dispose(p); }
void operator delete(void* p, std::align_val_t) noexcept { dispose(p, true); }
void operator delete[](void* p, std::align_val_t) noexcept { dispose(p, true); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { dispose(p, true); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { dispose(p, true); }
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept { dispose(p, true); }
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept { dispose(p, true); }
