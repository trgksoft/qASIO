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

    // Only check the local future while a dialog is open and the request is pending.
    void CALLBACK onTimer(HWND dialog, UINT, UINT_PTR id, DWORD) {
        if (!ready()) return;
        KillTimer(dialog, id);
        SendMessageW(dialog, WM_COMMAND, UPDATE_READY, 0);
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

bool addUpdateNotice(LayoutDialog &dialog, DialogLayout::Node row) {
    if (!ready()) {
        SetTimer(dialog.hWnd(), UPDATE_READY, 200, onTimer);
        return false;
    }

    auto &update = version.get();
    if (update.empty() || dialog.item(IDC_UPDATE_ICON)) return false;
    auto &layout = dialog.layout();
    auto instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtr(dialog.hWnd(), GWLP_HINSTANCE));
    DialogLayout::Options icon, text;
    icon.width = icon.height = 20;
    text.fill = true;
    layout.scope(row, [&](auto &s) {
        s.control(IDC_UPDATE_ICON, WC_STATICW, SS_ICON | SS_CENTERIMAGE, icon);
        s.note(getResourceString(instance, IDS_UPDATE_AVAILABLE) + L"  " + update, text);
        s.button(IDB_RELEASE, getResourceString(instance, IDS_VIEW_RELEASE));
    });
    return true;
}
