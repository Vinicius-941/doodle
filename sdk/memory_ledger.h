// Thread-safe accounting primitives for host-reported Doodle memory usage.
// This records bytes that a host explicitly attaches to a lease; it does not
// intercept or measure arbitrary C++/driver allocations by itself.
#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>

namespace doodle::memory {

enum class OwnerKind { System, Game };
enum class Category { Runtime, Media };

struct Owner {
    OwnerKind kind = OwnerKind::System;
    std::string id;

    static Owner system() { return {OwnerKind::System, "sistema"}; }
    static Owner game(std::string id) {
        if (id.empty()) throw std::invalid_argument("id de jogo vazio para medição de memória");
        return {OwnerKind::Game, std::move(id)};
    }

    bool operator<(const Owner& other) const { return std::tie(kind, id) < std::tie(other.kind, other.id); }
};

struct UsageKey {
    Owner owner;
    Category category = Category::Runtime;

    bool operator<(const UsageKey& other) const {
        return std::tie(owner.kind, owner.id, category) <
               std::tie(other.owner.kind, other.owner.id, other.category);
    }
};

struct Usage {
    std::size_t currentBytes = 0;
    std::size_t peakBytes = 0;
};

class MemoryLedger {
private:
    struct State {
        mutable std::mutex mutex;
        std::map<UsageKey, Usage> buckets;
    };

public:
    using Snapshot = std::map<UsageKey, Usage>;

    // A lease accounts one allocation or a host-owned group of allocations.
    // Moving/destroying it releases its current byte count exactly once.
    class Lease {
    public:
        Lease() = default;
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;

        Lease(Lease&& other) noexcept { moveFrom(std::move(other)); }
        Lease& operator=(Lease&& other) noexcept {
            if (this != &other) {
                release();
                moveFrom(std::move(other));
            }
            return *this;
        }

        ~Lease() { release(); }

        // Adjust a tracked allocation after a successful resize/replacement.
        void resize(std::size_t bytes) {
            if (!state) throw std::logic_error("lease de memória vazio");
            std::lock_guard<std::mutex> lock(state->mutex);
            Usage& usage = state->buckets[key];
            if (bytes > size) {
                const std::size_t extra = bytes - size;
                if (usage.currentBytes > std::numeric_limits<std::size_t>::max() - extra)
                    throw std::overflow_error("contador de memória excedeu size_t");
                usage.currentBytes += extra;
            } else {
                usage.currentBytes -= (size - bytes);
            }
            size = bytes;
            usage.peakBytes = std::max(usage.peakBytes, usage.currentBytes);
        }

        void release() noexcept {
            if (!state) return;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                auto found = state->buckets.find(key);
                if (found != state->buckets.end()) {
                    // The ledger invariant makes underflow impossible unless a caller corrupts state.
                    found->second.currentBytes = found->second.currentBytes >= size
                        ? found->second.currentBytes - size : 0;
                }
            }
            state.reset();
            size = 0;
        }

        std::size_t bytes() const { return size; }
        explicit operator bool() const { return bool(state); }

    private:
        friend class MemoryLedger;
        Lease(std::shared_ptr<State> shared, UsageKey usageKey, std::size_t bytes)
            : state(std::move(shared)), key(std::move(usageKey)), size(bytes) {}

        void moveFrom(Lease&& other) noexcept {
            state = std::move(other.state);
            key = std::move(other.key);
            size = std::exchange(other.size, 0);
        }

        std::shared_ptr<State> state;
        UsageKey key{};
        std::size_t size = 0;
    };

    MemoryLedger() : state(std::make_shared<State>()) {}
    MemoryLedger(const MemoryLedger&) = delete;
    MemoryLedger& operator=(const MemoryLedger&) = delete;

    Lease track(const Owner& owner, Category category, std::size_t bytes) {
        UsageKey key{owner, category};
        {
            std::lock_guard<std::mutex> lock(state->mutex);
            Usage& usage = state->buckets[key];
            if (usage.currentBytes > std::numeric_limits<std::size_t>::max() - bytes)
                throw std::overflow_error("contador de memória excedeu size_t");
            usage.currentBytes += bytes;
            usage.peakBytes = std::max(usage.peakBytes, usage.currentBytes);
        }
        return Lease(state, std::move(key), bytes);
    }

    Snapshot snapshot() const {
        std::lock_guard<std::mutex> lock(state->mutex);
        return state->buckets;
    }

    Usage usage(const Owner& owner, Category category) const {
        std::lock_guard<std::mutex> lock(state->mutex);
        auto found = state->buckets.find(UsageKey{owner, category});
        return found == state->buckets.end() ? Usage{} : found->second;
    }

private:
    std::shared_ptr<State> state;
};

}  // namespace doodle::memory
