// Approximate live Doo game-state memory, independent of shared system/media.
// This deliberately measures mutable VM data, not the host process or GPU.
#pragma once

#include "vm.h"

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

namespace doodle::vm_memory {

// Official reference profile. The older 16 MiB figure remains only as an
// internal comparison point for tests; it is never a user-facing profile.
constexpr std::size_t kDefaultGameBudgetBytes = 32u * 1024u * 1024u;
constexpr std::size_t kInternal16MiBComparisonBytes = 16u * 1024u * 1024u;

struct Estimate {
    std::size_t instances = 0;
    std::size_t arrays = 0;
    std::size_t structs = 0;
    std::size_t stringPayloads = 0;

    std::size_t total() const {
        std::size_t value = 0;
        for (auto part : {instances, arrays, structs, stringPayloads}) {
            if (value > std::numeric_limits<std::size_t>::max() - part)
                return std::numeric_limits<std::size_t>::max();
            value += part;
        }
        return value;
    }
    bool exceeds(std::size_t budgetBytes = kDefaultGameBudgetBytes) const { return total() > budgetBytes; }
};

class BudgetExceeded : public std::runtime_error {
public:
    BudgetExceeded(std::size_t measuredBytes, std::size_t budgetBytes)
        : std::runtime_error("uso estimado de memória do jogo (" + std::to_string(measuredBytes) +
                             " bytes) excedeu o orçamento de " + std::to_string(budgetBytes) + " bytes"),
          measuredBytes(measuredBytes), budgetBytes(budgetBytes) {}
    std::size_t measuredBytes;
    std::size_t budgetBytes;
};

class Estimator {
public:
    void add(const Value& value) {
        if (const auto* text = std::get_if<std::string>(&value)) {
            // Count capacity plus terminator; this conservatively includes small-string storage.
            addTo(result.stringPayloads, text->capacity() + 1);
        } else if (const auto* array = std::get_if<std::shared_ptr<Array>>(&value)) {
            if (*array && arrays.insert(array->get()).second) {
                addTo(result.arrays, sizeof(Array) + (*array)->capacity() * sizeof(Value));
                for (const auto& element : **array) add(element);
            }
        } else if (const auto* object = std::get_if<std::shared_ptr<Struct>>(&value)) {
            if (*object && structs.insert(object->get()).second) {
                // map-node and allocator bookkeeping are implementation-specific and omitted.
                addTo(result.structs, sizeof(Struct));
                for (const auto& [key, member] : (*object)->m) {
                    addTo(result.structs, sizeof(decltype((*object)->m)::value_type));
                    addTo(result.stringPayloads, key.capacity() + 1);
                    add(member);
                }
            }
        }
    }

    void add(const std::shared_ptr<Instance>& instance) {
        if (!instance || !instances.insert(instance.get()).second) return;
        addTo(result.instances, sizeof(Instance) + instance->fields.capacity() * sizeof(Value));
        for (const auto& field : instance->fields) add(field);
    }

    Estimate finish() const { return result; }

private:
    static void addTo(std::size_t& target, std::size_t bytes) {
        if (target > std::numeric_limits<std::size_t>::max() - bytes)
            target = std::numeric_limits<std::size_t>::max();
        else
            target += bytes;
    }

    Estimate result;
    std::unordered_set<const Instance*> instances;
    std::unordered_set<const Array*> arrays;
    std::unordered_set<const Struct*> structs;
};

inline Estimate estimateGameRuntime(const std::vector<std::shared_ptr<Instance>>& roots) {
    Estimator estimator;
    for (const auto& root : roots) estimator.add(root);
    return estimator.finish();
}

inline Estimate enforceGameBudget(const std::vector<std::shared_ptr<Instance>>& roots,
                                  std::size_t budgetBytes = kDefaultGameBudgetBytes) {
    const Estimate estimate = estimateGameRuntime(roots);
    if (estimate.exceeds(budgetBytes)) throw BudgetExceeded(estimate.total(), budgetBytes);
    return estimate;
}

}  // namespace doodle::vm_memory
