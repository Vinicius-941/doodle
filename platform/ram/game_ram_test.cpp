#include "game_ram.h"
#include "compiler.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <vector>

using namespace doodle::ram;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %d %s\n", __LINE__, #expr); std::abort(); } } while (0)

namespace {
alignas(4096) unsigned char backing[Capacity + 4096];
constexpr unsigned char sentinel = 0x5a;

void boundaries() {
    CHECK(!initialize(backing, Capacity - 1));
    CHECK(!initialize(backing + 1));
    {
        Scope game;
        CHECK(!::operator new(64, std::nothrow));
        CHECK(stats().failure == Failure::Uninitialized);
    }
    CHECK(initialize(backing));
    CHECK(stats().used == 0);
    CHECK(!allocate(300, 3));
    CHECK(!allocate(std::numeric_limits<std::size_t>::max()));
    CHECK(!allocate(Capacity));
    CHECK(!stats().used && stats().failures == 3);
    auto* block = static_cast<unsigned char*>(allocate(stats().largestFree));
    CHECK(block && stats().used == Capacity);
    std::memset(block, 0xa5, Capacity - 16);
    CHECK(!allocate(1));
    CHECK(!reset() && !initialize(backing));
    CHECK(block[0] == 0xa5 && block[Capacity - 17] == 0xa5);
    std::printf("physical span %zu/%zu, first excess rejected before write\n", stats().used, Capacity);
    release(block);
    CHECK(stats().used == 0 && stats().peak == Capacity);
    CHECK(reset() && !stats().peak && !stats().live);
}

void cppAndStack() {
    auto* stack = reserveStack(512u * 1024u);
    CHECK(stack && reinterpret_cast<std::uintptr_t>(stack) % 4096 == 0);
    std::memset(stack, 0x4c, 512u * 1024u);
    CHECK(stats().used >= 512u * 1024u);
    auto* host = ::operator new(256);
    void* gameArray;
    {
        Scope game;
        CHECK(active());
        ::operator delete(host);
        gameArray = ::operator new[](80);
        CHECK(owns(gameArray));
        auto* zero = ::operator new(0);
        CHECK(zero && owns(zero));
        ::operator delete(zero);
        auto alignment = std::align_val_t(256);
        void* aligned = ::operator new[](513, alignment, std::nothrow);
        CHECK(owns(aligned) && reinterpret_cast<std::uintptr_t>(aligned) % 256 == 0);
        ::operator delete[](aligned, alignment);
        {
            Scope system(false);
            auto* systemObject = ::operator new(51);
            CHECK(!owns(systemObject) && !active());
            ::operator delete(systemObject);
        }
        CHECK(active());
        CHECK(!::operator new(Capacity, std::nothrow));
        CHECK(!::operator new[](Capacity, alignment, std::nothrow));
        bool rejected = false;
        try {
            auto* impossible = ::operator new[](Capacity);
            ::operator delete[](impossible);
        } catch (const std::bad_alloc&) { rejected = true; }
        CHECK(rejected);
        std::vector<unsigned char> v(1024 * 1024);
        CHECK(owns(v.data()));
    }
    CHECK(!active());
    ::operator delete[](gameArray);
    CHECK(stats().live == 1);
    release(stack);
    CHECK(stats().largestFree == Capacity - 16 && reset());
}

void resizeAndMerge() {
    auto* first = static_cast<unsigned char*>(allocate(8192, 256));
    auto* second = allocate(1024);
    CHECK(first && second);
    std::memset(first, 0x73, 8192);
    auto* bigger = static_cast<unsigned char*>(reallocate(first, 32768));
    CHECK(bigger && bigger != first && reinterpret_cast<std::uintptr_t>(bigger) % 256 == 0);
    CHECK(!reallocate(bigger, Capacity));
    CHECK(bigger[8191] == 0x73 && bigger[0] == 0x73);
    CHECK(reallocate(bigger, 128) == bigger);
    CHECK(reallocate(bigger, 512) == bigger);
    CHECK(!reallocate(bigger, 0));
    release(second);
    CHECK(stats().largestFree == Capacity - 16);
    CHECK(reset());
    void* blocks[4];
    for (auto& p : blocks) { p = allocate(Capacity/4 - 16); CHECK(p); }
    release(blocks[0]);
    release(blocks[2]);
    CHECK(!allocate(Capacity/3) && stats().failure == Failure::Fragmented);
    release(blocks[1]);
    release(blocks[3]);
    CHECK(stats().largestFree == Capacity - 16 && !stats().used);
    CHECK(reset());
}

void randomPattern() {
    struct Entry { unsigned char* ptr; std::size_t size; };
    Entry slots[512]{};
    std::uint32_t seed = 2709;
    auto random = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    for (unsigned i = 0; i < 40000; ++i) {
        const auto k = random() % 512;
        auto& slot = slots[k];
        const auto bytes = random() % 163840 + 1;
        const std::size_t alignment = 1u << (random() % 13);
        if (slot.ptr) {
            CHECK(slot.ptr[0] == (k & 255) && slot.ptr[slot.size-1] == (k & 255));
            if (random() % 2) {
                release(slot.ptr);
                slot = {};
                continue;
            }
            auto* storage = static_cast<unsigned char*>(reallocate(slot.ptr, bytes));
            if (!storage) continue;
            CHECK(storage[0] == (k & 255));
            slot = {storage, bytes};
        } else {
            auto* storage = static_cast<unsigned char*>(allocate(bytes, alignment));
            if (!storage) continue;
            CHECK(reinterpret_cast<std::uintptr_t>(storage) % alignment == 0);
            slot = {storage, bytes};
        }
        CHECK(owns(slot.ptr) && owns(slot.ptr + slot.size - 1));
        slot.ptr[0] = slot.ptr[slot.size-1] = static_cast<unsigned char>(k);
    }
    for (auto& slot : slots) release(slot.ptr);
    CHECK(!stats().used && !stats().live && stats().largestFree == Capacity - 16);
    CHECK(stats().peak <= Capacity);
    std::printf("40000 mixed operations, peak %zu, refusals %zu, live %zu\n",
                stats().peak, stats().failures, stats().live);
    CHECK(reset());
}

void doo() {
    // Parser tables are shared by all programs. Initialize them as part of the
    // SDK, before compiling a game in this same test process.
    {
        VM sdk;
        (void)compile("object SDK\nvar one = 1 + 0\n", "SDK.doo", sdk, false);
    }
    bool failed = false;
    {
        Scope game;
        VM vm;
        auto def = compile(R"(object Excesso
var valores = array_create(1024)
function create() { valores = array_create(5000000) }
)", "Excesso.doo", vm, false);
        auto instance = vm.instantiate(def);
        CHECK(owns(instance.get()) && owns(instance->fields.data()));
        try { vm.call(*instance, "create"); }
        catch (const std::exception&) { failed = true; }
        CHECK(failed && stats().failure == Failure::CapacityExceeded);
        CHECK(stats().lastRejected == 5000000 * sizeof(Value));
        CHECK(std::get<std::shared_ptr<Array>>(*instance->field("valores"))->size() == 1024);
    }
    auto s = stats();
    std::printf("Doo array_create refused %zu bytes, peak %zu, live %zu\n", s.lastRejected, s.peak, s.live);
    CHECK(s.live == 0 && s.peak < Capacity && reset());
}
}

int main() {
    std::memset(backing + Capacity, sentinel, 4096);
    boundaries();
    cppAndStack();
    resizeAndMerge();
    randomPattern();
    doo();
    for (unsigned i = 0; i < 4096; ++i) CHECK(backing[Capacity + i] == sentinel);
    std::puts("game_ram_test OK");
}
