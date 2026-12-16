#pragma once

#include <sched.h>
#include <sys/system_properties.h>
#include <cstring>

// Used only when SDL and the guest share a thread. Keep Android's default
// scheduling on phones and on devices with a different CPU layout.
namespace dream::host {
class ThreadPlacement {
public:
    static bool supported() {
        char model[PROP_VALUE_MAX]{};
        cpu_set_t allowed{};
        const auto expected = cores();
        return __system_property_get("ro.product.model", model) &&
               std::strcmp(model, "RG DS") == 0 &&
               sched_getaffinity(0, sizeof(allowed), &allowed) == 0 &&
               CPU_EQUAL(&allowed, &expected);
    }

    template<class Worker>
    void apply(Worker& worker) {
        if (active_ || !supported() || !worker.start()) return;
        const auto expected = cores();

        // Start the worker before narrowing the guest mask. Children of
        // the worker (including the sorter) inherit the render mask.
        cpu_set_t previous{};
        if (!worker.schedule([&previous, expected] {
                if (sched_getaffinity(0, sizeof(previous), &previous) != 0 ||
                    !CPU_EQUAL(&previous, &expected))
                    return false;
                auto render = previous;
                CPU_CLR(3, &render);
                return sched_setaffinity(0, sizeof(render), &render) == 0;
            }).get())
            return;

        cpu_set_t guest;
        CPU_ZERO(&guest);
        CPU_SET(3, &guest);
        active_ = sched_setaffinity(0, sizeof(guest), &guest) == 0;
        if (!active_) {
            worker.schedule([previous] {
                return sched_setaffinity(0, sizeof(previous), &previous) == 0;
            }).get();
        }
    }

    ~ThreadPlacement() {
        if (active_) {
            const auto original = cores();
            sched_setaffinity(0, sizeof(original), &original);
        }
    }

private:
    static cpu_set_t cores() {
        cpu_set_t mask;
        CPU_ZERO(&mask);
        for (int i = 0; i < 4; ++i) CPU_SET(i, &mask);
        return mask;
    }

    bool active_ = false;
};
}  // namespace dream::host
