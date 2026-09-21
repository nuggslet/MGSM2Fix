#pragma once

#include <mutex>
#include <type_traits>
#include <unordered_set>

namespace Ketchup::Arcade
{
    template<class Complete, class Destroy, class Reject>
    void *FinishCreation(void *machine, Complete complete, Destroy destroy, Reject reject)
    {
        if (!machine) {
            reject("Native arcade creation failed");
            return nullptr;
        }
        if (!complete()) {
            destroy(machine);
            reject("Incomplete or failed native arcade publication");
            return nullptr;
        }
        return machine;
    }

    class ExecutionPolicy
    {
    public:
        void Set(void *cpu, bool generic)
        {
            std::lock_guard lock(mutex);
            if (generic) {
                affected.insert(cpu);
            } else {
                affected.erase(cpu);
            }
        }

        template<class Install>
        auto WithAcceleration(void *cpu, Install install) -> decltype(install())
        {
            bool generic;
            {
                std::lock_guard lock(mutex);
                generic = affected.contains(cpu);
            }
            if (!generic) {
                return install();
            }
            if constexpr (!std::is_void_v<decltype(install())>) {
                return {};
            }
        }

        template<class Destroy>
        auto DestroyCpu(void *cpu, Destroy destroy) -> decltype(destroy())
        {
            Set(cpu, false);
            return destroy();
        }

    private:
        std::mutex mutex;
        std::unordered_set<void *> affected;
    };
} // namespace Ketchup::Arcade
