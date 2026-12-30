// Copyright (C) 2023 Hyunwoo Park
//
// This file is part of qASIO.
//
// qASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// qASIO is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with qASIO.  If not, see <http://www.gnu.org/licenses/>.
//

#include <Windows.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <spdlog/fmt/xchar.h>
#include <map>
#include <queue>
#include <set>
#include <shellapi.h>
#include <tuple>
#include "MessageWindow.h"
#include "logging/logger.h"
#include "utils/AppException.h"
#include "res/resource.h"
#include "TrayHandler.h"
#include "ui/UpdateNotice.h"
#include <tracy/Tracy.hpp>
#include "AboutDialog.h"
#include "ui/settings/UserPrefGUI.h"
#include "utils/w32StringGetter.h"
#include "ui/HotkeyBox.h"
#include "utils/raiiUtils.h"

extern HINSTANCE g_hInstDLL;

namespace {
    constexpr UINT_PTR tooltipTimer = 1;
    // Check for the one-second latency sample without adding another second of UI lag.
    constexpr UINT tooltipPollMs = 100;
    struct TrayOutput {
        int sampleRate = 0;
        int bufferSize = 0;
        std::wstring backend;
        size_t deviceFrames = 0;
    };
}

class MessageWindowImpl {
public:
    MessageWindowImpl();

    ~MessageWindowImpl();

    void setTrayOutput(TrayOutput output);
    void setTrayLatency(double frames) noexcept {
        _latencyFrames.store(frames, std::memory_order_relaxed);
    }

    void showTrayNotification(const tstring &title, const tstring &message);

    void setResetHandler(std::function<void()> onReset);

    void setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed);

    void openSettings();

private:
    static bool RegisterWindowClass(HINSTANCE hInstDLL, HICON hIcon);

    void callHandler(std::function<void()> MessageWindowImpl::*handler);

    TracyLockable(std::mutex, _mutex);
    std::condition_variable_any _startup;
    bool _startupFinished = false;
    std::thread _thread;
    HWND _hWnd = nullptr;
    std::set<HWND> _hDlgSet;
    // The open settings window, if any.
    HWND _hPrefDlg = nullptr;
    std::function<void()> _onReset;
    std::function<void()> _onResetHotkey;
    void refreshTooltip();
    TrayOutput _output;
    std::atomic<double> _latencyFrames{-1.0};
    double _lastTooltipFrames = -1.0; // Message thread only.
    tstring _lastTooltip; // Message thread only.
    // Title and message, waiting for the message window thread.
    std::queue<std::pair<tstring, tstring>> _notifications;
    // GetTickCount64() at which each title was last shown.
    std::map<tstring, ULONGLONG> _notificationShownAt;

private:
    static void threadProc(HINSTANCE hInstDLL, HICON hIcon, MessageWindowImpl *p);

    static LRESULT __stdcall MessageWindowProc(
            HWND hWnd,
            UINT uMsg,
            WPARAM wParam,
            LPARAM lParam
    );
};

MessageWindow::MessageWindow()
        : _pImpl(std::make_unique<MessageWindowImpl>()) {}

MessageWindow::~MessageWindow() = default;

void MessageWindow::setTrayOutput(int sampleRate, int bufferSize, const wchar_t *backend, size_t deviceFrames) {
    _pImpl->setTrayOutput({sampleRate, bufferSize, backend, deviceFrames});
}

void MessageWindow::setTrayLatency(double frames) noexcept {
    _pImpl->setTrayLatency(frames);
}

void MessageWindow::showTrayNotification(const tstring &title, const tstring &message) {
    _pImpl->showTrayNotification(title, message);
}

void MessageWindow::setResetHandler(std::function<void()> onReset) {
    _pImpl->setResetHandler(std::move(onReset));
}

void MessageWindow::setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed) {
    _pImpl->setResetHotkey(hotkey, std::move(onPressed));
}

void MessageWindow::openSettings() {
    _pImpl->openSettings();
}

/////////////////

static const TCHAR *szWndClassName = TEXT("qASIOMessageWindow");

bool MessageWindowImpl::RegisterWindowClass(HINSTANCE hInstDLL, HICON hIcon) {
    WNDCLASS wc{};
    wc.lpfnWndProc = MessageWindowProc;
    wc.cbWndExtra = sizeof(MessageWindowImpl *);
    wc.hInstance = hInstDLL;
    wc.hIcon = hIcon;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH) (COLOR_WINDOW + 1);
    wc.lpszClassName = szWndClassName;

    if (RegisterClass(&wc)) return true;
    const auto error = GetLastError();
    if (error == ERROR_CLASS_ALREADY_EXISTS) {
        WNDCLASS existing{};
        if (GetClassInfo(hInstDLL, szWndClassName, &existing) &&
            existing.lpfnWndProc == MessageWindowProc && existing.cbWndExtra >= wc.cbWndExtra)
            return true;
    }
    mainlog->error("Cannot register qASIOMessageWindow class (error {})", error);
    return false;
}

MessageWindowImpl::MessageWindowImpl() {
    HINSTANCE hInstDLL = g_hInstDLL;
    HICON hIcon = LoadIcon(g_hInstDLL, MAKEINTRESOURCE(IDI_MAINICON));

    if (!RegisterWindowClass(hInstDLL, hIcon)) {
        throw AppException("Cannot register qASIO Message window");
    }

    std::unique_lock lock(_mutex);
    _thread = std::thread(threadProc, hInstDLL, hIcon, this);
    const bool completed = _startup.wait_for(lock, std::chrono::seconds(3), [this] {
        return _startupFinished;
    });
    if (_hWnd) return;

    // Cancel under the same lock that publishes the window, then let the
    // worker finish before the partially constructed object goes away.
    _startupFinished = true;
    lock.unlock();
    _thread.join();
    if (!completed) throw AppException("Timed out creating qASIO Message window");
    throw AppException("Cannot create qASIO Message window");
}


MessageWindowImpl::~MessageWindowImpl() {
    SendMessage(_hWnd, WM_CLOSE, 0, 0);
    _thread.join();
}

////////////////////////////////////////////////////////

void MessageWindowImpl::threadProc(HINSTANCE hInstDLL, HICON hIcon, MessageWindowImpl *p) {
    ZoneScoped;

    // The settings window, which runs on this thread, lists the devices through COM.
    ComInitializer comInitializer;

    HWND hWnd = CreateWindow(
            szWndClassName,
            TEXT("qASIO Message Handler Window"),
            0,
            0, 0, 0, 0,
            HWND_MESSAGE,
            nullptr,
            hInstDLL,
            nullptr
    );

    if (hWnd) {
        SetWindowLongPtr(hWnd, 0, reinterpret_cast<LONG_PTR>(p));
    } else {
        mainlog->error("Cannot create message handler window (error {})", GetLastError());
    }
    {
        std::unique_lock lock(p->_mutex);
        if (p->_startupFinished) {
            lock.unlock();
            if (hWnd) DestroyWindow(hWnd);
            return;
        }
        p->_hWnd = hWnd;
        p->_startupFinished = true;
        p->_startup.notify_one();
    }
    if (!hWnd) return;

    createTrayIcon(hWnd, hIcon, TEXT("qASIO"));
    startUpdateCheck();

    MSG msg;
    BOOL bret;
    while ((bret = GetMessage(&msg, nullptr, 0, 0)) != 0) {
        if (bret == -1) {
            mainlog->error("GetMessage returned 0x{:08X}", bret);
            break;
        }
        bool dlgMsgProcessed = false;
        for (auto &dlg: p->_hDlgSet) {
            if (IsDialogMessage(dlg, &msg)) {
                dlgMsgProcessed = true;
                break;
            }
        }
        if (dlgMsgProcessed) continue;

        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
}

// PostMessage can occasionally take a while to return. In a local test with
// 20 calls one second apart, the median was 64 us and the longest took 328 us.
// Post only on open/reset. For periodic updates the poll thread just stores
// the latest latency and the message thread formats it on its own timer.
const UINT WM_USER_SET_TOOLTIP = WM_USER + 15;

void MessageWindowImpl::setTrayOutput(TrayOutput output) {
    {
        std::lock_guard lock(_mutex);
        _output = std::move(output);
        _latencyFrames.store(-1.0, std::memory_order_relaxed);
    }
    PostMessage(_hWnd, WM_USER_SET_TOOLTIP, 0, 0);
}

void MessageWindowImpl::refreshTooltip() {
    TrayOutput output;
    double frames;
    {
        std::lock_guard lock(_mutex);
        output = _output;
        frames = _latencyFrames.load(std::memory_order_relaxed);
    }
    _lastTooltipFrames = frames;
    const double msPerFrame = 1000.0 / output.sampleRate;
    auto line = [](UINT id, const auto &... args) {
        return fmt::format(fmt::runtime(getResourceString(g_hInstDLL, id)), args...);
    };
    auto tooltip = line(IDS_TOOLTIP_SAMPLE_RATE, output.sampleRate);
    if (output.backend.empty()) {
        tooltip += L"\n" + line(IDS_TOOLTIP_NO_OUTPUT);
    } else {
        tooltip += L"\n" + line(IDS_TOOLTIP_BUFFERS, output.bufferSize, output.bufferSize * msPerFrame,
                               output.backend, output.deviceFrames, output.deviceFrames * msPerFrame);
        if (frames >= 0)
            tooltip += L"\n" + line(IDS_TOOLTIP_LATENCY, frames, frames * msPerFrame);
    }
    if (tooltip != _lastTooltip) {
        setTooltip(_hWnd, tooltip.c_str());
        _lastTooltip = std::move(tooltip);
    }
}

// Set on the message window thread, like the tooltip.
const UINT WM_USER_SHOW_NOTIFICATION = WM_USER + 16;

void MessageWindowImpl::showTrayNotification(const tstring &title, const tstring &message) {
    const ULONGLONG kThrottleMs = 30'000;
    {
        std::lock_guard lock(_mutex);
        auto now = GetTickCount64();
        auto shown = _notificationShownAt.find(title);
        if (shown != _notificationShownAt.end() && now - shown->second < kThrottleMs) {
            mainlog->info(L"Notification throttled: {}", message);
            return;
        }
        _notificationShownAt[title] = now;
        _notifications.emplace(title, message);
    }
    PostMessage(_hWnd, WM_USER_SHOW_NOTIFICATION, 0, 0);
}

void MessageWindowImpl::setResetHandler(std::function<void()> onReset) {
    std::lock_guard lock(_mutex);
    _onReset = std::move(onReset);
}

// RegisterHotKey only works for windows of the calling thread, so registration
// is forwarded to the message window thread. wParam: modifiers, lParam: vk.
const UINT WM_USER_SET_RESET_HOTKEY = WM_USER + 13;
const int RESET_HOTKEY_ID = 1;

void MessageWindowImpl::setResetHotkey(const Hotkey &hotkey, std::function<void()> onPressed) {
    {
        std::lock_guard lock(_mutex);
        _onResetHotkey = std::move(onPressed);
    }
    PostMessage(_hWnd, WM_USER_SET_RESET_HOTKEY, hotkey.modifiers, hotkey.vk);
}

void MessageWindowImpl::openSettings() {
    PostMessage(_hWnd, WM_COMMAND, MENU_PREFERENCE, 0);
}

void MessageWindowImpl::callHandler(std::function<void()> MessageWindowImpl::*handler) {
    std::function<void()> fn;
    {
        std::lock_guard lock(_mutex);
        fn = this->*handler;
    }
    if (fn) fn();
}

static void registerResetHotkey(HWND hWnd, const Hotkey &hotkey) {
    UnregisterHotKey(hWnd, RESET_HOTKEY_ID);
    if (hotkey.empty()) return;

    if (RegisterHotKey(hWnd, RESET_HOTKEY_ID, hotkey.modifiers | MOD_NOREPEAT, hotkey.vk)) {
        mainlog->debug(L"Registered reset hotkey {}", hotkeyToString(hotkey));
    } else {
        mainlog->error(L"Failed to register reset hotkey {} (error {}). "
                       L"Another application may be using it.",
                       hotkeyToString(hotkey), GetLastError());
    }
}

const int MENU_RESET = 0x104;
const int MENU_VIEW_LOG = 0x105;

static void viewLog() {
    mainlog->flush();
    auto path = logFilePath();
    auto result = (INT_PTR) ShellExecuteW(nullptr, nullptr, path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (result == SE_ERR_NOASSOC) {
        // No program is set to open .log files.
        auto quoted = L"\"" + path.wstring() + L"\"";
        result = (INT_PTR) ShellExecuteW(nullptr, nullptr, L"notepad.exe", quoted.c_str(), nullptr, SW_SHOWNORMAL);
    }
    if (result <= 32) mainlog->error("Cannot open the log file (error {})", result);
}


LRESULT MessageWindowImpl::MessageWindowProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_DESTROY:
            KillTimer(hWnd, tooltipTimer);
            UnregisterHotKey(hWnd, RESET_HOTKEY_ID);
            removeTrayIcon(hWnd);
            PostQuitMessage(0);
            return 0;

        case WM_USER_SET_RESET_HOTKEY: {
            registerResetHotkey(hWnd, Hotkey{(UINT) wParam, (UINT) lParam});
            return 0;
        }

        case WM_USER_SET_TOOLTIP: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            p->refreshTooltip();
            if (!SetTimer(hWnd, tooltipTimer, tooltipPollMs, nullptr))
                mainlog->warn("Cannot start tray tooltip timer ({})", GetLastError());
            return 0;
        }

        case WM_TIMER: {
            if (wParam != tooltipTimer) break;
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            if (p->_latencyFrames.load(std::memory_order_relaxed) != p->_lastTooltipFrames)
                p->refreshTooltip();
            return 0;
        }

        case WM_USER_SHOW_NOTIFICATION: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            tstring title, message;
            {
                std::lock_guard lock(p->_mutex);
                if (p->_notifications.empty()) return 0;
                std::tie(title, message) = std::move(p->_notifications.front());
                p->_notifications.pop();
            }
            ::showTrayNotification(hWnd, title.c_str(), message.c_str());
            return 0;
        }

        case WM_USER_PREF_SAVED: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            p->callHandler(&MessageWindowImpl::_onReset);
            return 0;
        }

        case WM_HOTKEY: {
            if (wParam == RESET_HOTKEY_ID) {
                // Pressed to be entered in the settings window, not to reset.
                if (enterHotkey(GetFocus(), Hotkey{LOWORD(lParam), HIWORD(lParam)})) return 0;
                auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
                p->callHandler(&MessageWindowImpl::_onResetHotkey);
                return 0;
            }
            break;
        }

        case WM_TRAYICON_MSG: {
            if (wParam == trayIconID) {
                if (lParam == WM_LBUTTONUP || lParam == WM_RBUTTONUP) {
                    auto hInstance = (HINSTANCE) GetWindowLongPtr(hWnd, GWLP_HINSTANCE);
                    auto hMenu = CreateMenu();

                    AppendMenuW(hMenu, MF_STRING, MENU_ABOUT, getResourceString(hInstance, IDS_ABOUT).c_str());
                    AppendMenuW(hMenu, MF_STRING, MENU_PREFERENCE,
                                getResourceString(hInstance, IDS_PREFERENCE).c_str());
                    AppendMenuW(hMenu, MF_STRING, MENU_VIEW_LOG,
                                getResourceString(hInstance, IDS_VIEW_LOG).c_str());
                    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                    AppendMenuW(hMenu, MF_STRING, MENU_RESET,
                                getResourceString(hInstance, IDS_RESET_OUTPUT).c_str());
                    if (auto version = availableUpdate(); !version.empty()) {
                        auto label = getResourceString(hInstance, IDS_UPDATE_AVAILABLE) + L"  " + version;
                        AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
                        AppendMenuW(hMenu, MF_STRING, MENU_UPDATE, label.c_str());
                    }

                    auto hMenubar = CreateMenu();
                    AppendMenu(hMenubar, MF_POPUP, (UINT_PTR) hMenu, getResourceString(hInstance, IDS_MENU).c_str());

                    auto hPopupMenu = GetSubMenu(hMenubar, 0);
                    POINT pt;
                    GetCursorPos(&pt);
                    SetForegroundWindow(hWnd);
                    TrackPopupMenu(hPopupMenu, TPM_LEFTALIGN | TPM_LEFTBUTTON | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd,
                                   NULL);
                    SetForegroundWindow(hWnd);
                    PostMessage(hWnd, WM_NULL, 0, 0);

                    DestroyMenu(hMenu);
                    DestroyMenu(hMenubar);
                    return 0;
                }
            }
            break;
        }

        case WM_COMMAND: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            auto wmId = LOWORD(wParam);
            if (wmId == MENU_ABOUT) {
                auto hDlg = LayoutDialog::createModeless(std::make_unique<AboutDialog>(g_hInstDLL), hWnd);
                if (hDlg) p->_hDlgSet.insert(hDlg);
                return 0;
            } else if (wmId == MENU_PREFERENCE) {
                if (p->_hPrefDlg) {
                    if (IsIconic(p->_hPrefDlg)) ShowWindow(p->_hPrefDlg, SW_RESTORE);
                    // The window itself, or a dialog it has open.
                    SetForegroundWindow(GetLastActivePopup(p->_hPrefDlg));
                    return 0;
                }
                auto hDlg = createUserPrefEditDialog(g_hInstDLL, hWnd);
                if (!hDlg) return 0;
                p->_hPrefDlg = hDlg;
                ShowWindow(hDlg, SW_SHOW);
                p->_hDlgSet.insert(hDlg);
                return 0;
            } else if (wmId == MENU_UPDATE) {
                ShellExecuteW(hWnd, L"open", UpdateCheck::releaseUrl, nullptr, nullptr, SW_SHOW);
                return 0;
            } else if (wmId == MENU_VIEW_LOG) {
                viewLog();
                return 0;
            } else if (wmId == MENU_RESET) {
                p->callHandler(&MessageWindowImpl::_onReset);
                return 0;
            }
            break;
        }

        case WM_USER_REMOVEDLG: {
            auto p = reinterpret_cast<MessageWindowImpl *>(GetWindowLongPtr(hWnd, 0));
            if (p->_hPrefDlg == (HWND) lParam) p->_hPrefDlg = nullptr;
            auto &dlgSet = p->_hDlgSet;
            auto it = dlgSet.find((HWND) lParam);
            if (it != dlgSet.end()) {
                dlgSet.erase(it);
            }
            return 0;
        }

        default:;
    }

    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}
