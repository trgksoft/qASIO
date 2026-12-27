// Copyright (C) 2026 Hyunwoo Park
//
// This file is part of trgkASIO.
//
// trgkASIO is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// trgkASIO is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with trgkASIO.  If not, see <http://www.gnu.org/licenses/>.
//

#include "catch.hpp"
#include "PrefWindow.h"
#include "utils/w32StringGetter.h"
#include "ui/tray/MessageWindow.h"
#include "devices/AudioDevices.h"
#include <atomic>

using namespace prefgui;

/** A dialog opened by the tray menu, on the message window's own thread. */
struct TrayWindow {
    explicit TrayWindow(int command = MENU_PREFERENCE) {
        writeSettings(kSettings);
        messageWindow = std::make_unique<MessageWindow>();

        // Another process, such as a running game, can have the same window.
        DWORD processId = 0;
        do {
            hMessageWindow = FindWindowEx(HWND_MESSAGE, hMessageWindow, TEXT("TrgkASIOMessageWindow"), nullptr);
            REQUIRE(hMessageWindow);
            GetWindowThreadProcessId(hMessageWindow, &processId);
        } while (processId != GetCurrentProcessId());

        open(command);
    }

    void open(int command) {
        hWnd = nullptr;
        SendMessage(hMessageWindow, WM_COMMAND, command, 0);
        auto threadId = GetWindowThreadProcessId(hMessageWindow, nullptr);
        EnumThreadWindows(threadId, [](HWND hWnd, LPARAM lParam) -> BOOL {
            auto self = reinterpret_cast<TrayWindow *>(lParam);
            if (GetWindow(hWnd, GW_OWNER) != self->hMessageWindow) return TRUE;
            self->hWnd = hWnd;
            return FALSE;
        }, (LPARAM) this);
        REQUIRE(hWnd);
        pause();
    }

    std::unique_ptr<MessageWindow> messageWindow;
    HWND hMessageWindow = nullptr;
    HWND hWnd = nullptr;
};

TEST_CASE("The window opened from the tray menu lists the connected devices", "[prefgui]") {
    TrayWindow window;
    // Besides the devices, the default device and the saved one that isn't connected.
    auto count = SendMessage(findControl(window.hWnd, IDC_MAIN_OUTPUT), CB_GETCOUNT, 0, 0);
    click(window.hWnd, IDCANCEL);
    REQUIRE(count == (LRESULT) getIMMDeviceList().size() + 2);
}

TEST_CASE("Opening the settings again keeps the one window", "[prefgui]") {
    TrayWindow window;
    auto windowCount = [&] {
        int count = 0;
        EnumThreadWindows(GetWindowThreadProcessId(window.hWnd, nullptr), [](HWND hWnd, LPARAM lParam) -> BOOL {
            if (getWndText(hWnd) == L"trgkASIO Preferences") ++*reinterpret_cast<int *>(lParam);
            return TRUE;
        }, (LPARAM) &count);
        return count;
    };

    ShowWindow(window.hWnd, SW_MINIMIZE);
    SendMessage(window.hMessageWindow, WM_COMMAND, MENU_PREFERENCE, 0);
    REQUIRE(windowCount() == 1);
    REQUIRE(!IsIconic(window.hWnd));

    // It opens again once closed.
    click(window.hWnd, IDCANCEL);
    REQUIRE(windowCount() == 0);
    SendMessage(window.hMessageWindow, WM_COMMAND, MENU_PREFERENCE, 0);
    REQUIRE(windowCount() == 1);
}

TEST_CASE("The registered hotkey can be entered again instead of resetting", "[prefgui]") {
    TrayWindow window;
    std::atomic<int> resetCount = 0;
    // Nothing is registered, so the test doesn't take a hotkey from the user.
    window.messageWindow->setResetHotkey({}, [&] { resetCount++; });
    auto pressRegistered = [&] {
        SendMessage(window.hMessageWindow, WM_HOTKEY, 1, MAKELPARAM(MOD_CONTROL, VK_F12));
        pause();
    };

    auto hHotkey = findControl(window.hWnd, IDC_RESET_HOTKEY);
    SendMessage(hHotkey, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(5, 5));
    SendMessage(hHotkey, WM_LBUTTONUP, 0, MAKELPARAM(5, 5));
    pressRegistered();
    REQUIRE(getWndText(hHotkey) == L"Ctrl+F12");
    REQUIRE(resetCount == 0);

    SendMessage(window.hWnd, WM_NEXTDLGCTL, (WPARAM) findControl(window.hWnd, IDC_MAIN_OUTPUT), TRUE);
    pressRegistered();
    REQUIRE(resetCount == 1);
    click(window.hWnd, IDCANCEL);
    // Before resetCount goes away.
    window.messageWindow.reset();
}

TEST_CASE("About opens from the tray with logos, version and license", "[prefgui]") {
    TrayWindow window(MENU_ABOUT);
    REQUIRE(getWndText(window.hWnd) == L"About trgkASIO");
    REQUIRE(getWndText(findControl(window.hWnd, IDC_VERSION_TEXT)).find(L"trgkASIO ") == 0);
    auto license = findControl(window.hWnd, IDC_LICENSE_TEXT);
    REQUIRE(GetWindowLong(license, GWL_STYLE) & ES_READONLY);
    REQUIRE(getWndText(license).find(L"GNU GENERAL PUBLIC LICENSE") != std::wstring::npos);
    RECT text, logo, button;
    GetWindowRect(license, &text);
    GetWindowRect(findControl(window.hWnd, IDB_GITHUB), &button);
    GetWindowRect(findControl(window.hWnd, IDI_MAINICON), &logo);
    REQUIRE(text.top == logo.top);
    REQUIRE(text.bottom == button.bottom);
    REQUIRE(text.left > button.right);
    REQUIRE(SendDlgItemMessage(window.hWnd, IDI_MAINICON, STM_GETIMAGE, IMAGE_ICON, 0));
    REQUIRE(SendDlgItemMessage(window.hWnd, IDB_BITMAP_ASIO_LOGO, STM_GETIMAGE, IMAGE_BITMAP, 0));
    SendMessage(window.hWnd, WM_COMMAND, IDCANCEL, 0);
    REQUIRE_FALSE(IsWindow(window.hWnd));
    window.open(MENU_ABOUT);
    SendMessage(window.hWnd, WM_CLOSE, 0, 0);
    REQUIRE_FALSE(IsWindow(window.hWnd));
}
