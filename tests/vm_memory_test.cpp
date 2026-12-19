#include "vm_memory.h"

#include <iostream>
#include <memory>
#include <string>
#include <vector>

int main() {
    using namespace doodle::vm_memory;
    auto def = std::make_shared<ObjectDef>();
    def->name = "GameObject";
    def->fields = {"state"};
    auto instance = std::make_shared<Instance>();
    instance->def = def;
    instance->fields.resize(1);

    auto array = std::make_shared<Array>();
    array->reserve(16);
    array->push_back(Value(std::string(128, 'x')));
    array->push_back(Value(array));  // shared/cyclic values must be visited once
    instance->fields[0] = Value(array);

    const auto measured = estimateGameRuntime({instance, instance});
    if (measured.instances < sizeof(Instance) + sizeof(Value)) return 1;
    if (measured.arrays < sizeof(Array) + 16 * sizeof(Value)) return 2;
    if (measured.stringPayloads < 129) return 3;
    if (measured.total() != measured.instances + measured.arrays + measured.structs + measured.stringPayloads) return 4;
    if (measured.exceeds(kDefaultGameBudgetBytes)) return 5;
    if (!measured.exceeds(1)) return 6;
    if (measured.exceeds(kInternal16MiBComparisonBytes)) return 10;

    // Structs are traversed once even when referenced more than once, including cycles.
    auto structure = std::make_shared<Struct>();
    structure->m.emplace("nested", Value(structure));
    array->push_back(Value(structure));
    array->push_back(Value(structure));
    const auto withStruct = estimateGameRuntime({instance});
    if (withStruct.structs == 0 || withStruct.total() <= measured.total()) return 7;

    // A large live game string crosses the official 32 MiB target; the 16 MiB
    // reference is internal-only and never exposed as a selectable profile.
    array->push_back(Value(std::string(kDefaultGameBudgetBytes + 1, 'm')));
    const auto overBudget = estimateGameRuntime({instance});
    if (!overBudget.exceeds()) return 8;

    bool enforced = false;
    try { (void)enforceGameBudget({instance}); }
    catch (const BudgetExceeded& error) {
        enforced = error.measuredBytes == overBudget.total() && error.budgetBytes == kDefaultGameBudgetBytes;
    }
    if (!enforced) return 9;

    std::cout << "vm_memory_test: ok (" << overBudget.total() << " bytes estimated)\n";
    return 0;
}
