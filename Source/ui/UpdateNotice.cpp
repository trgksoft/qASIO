#include "UpdateNotice.h"
#include <atomic>
#include <chrono>
#include <future>

namespace {
    std::promise<std::wstring> result;
    const auto version = result.get_future().share();

    void CALLBACK check(PTP_CALLBACK_INSTANCE instance, void *module) {
        FreeLibraryWhenCallbackReturns(instance, static_cast<HMODULE>(module));
        CallbackMayRunLong(instance);
        result.set_value(UpdateCheck::availableVersion());
    }

    bool ready() {
        return version.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }
}

void startUpdateCheck() {
    static std::atomic_flag started = ATOMIC_FLAG_INIT;
    if (started.test_and_set()) return;
    // Hold the driver DLL during the request, without waiting at window teardown.
    HMODULE module;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           reinterpret_cast<LPCWSTR>(&result), &module)) {
        if (TrySubmitThreadpoolCallback(check, module, nullptr)) return;
        FreeLibrary(module);
    }
    result.set_value({});
}

std::wstring availableUpdate() {
    return ready() ? version.get() : std::wstring{};
}
