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

#include "pref/UserPref.h"
#include "UserPrefGUI.h"
#include "AdvancedPage.h"
#include "SoundPage.h"

#include "utils/AppException.h"
#include "utils/homeDirFilePath.h"
#include "logging/logger.h"
#include "utils/utf8convert.h"
#include "utils/w32StringGetter.h"

#include "res/resource.h"
#include "ui/tray/MessageWindow.h"
#include "ui/UpdateNotice.h"
#include "ui/VisualStyles.h"
#include <shellapi.h>

#include <spdlog/fmt/xchar.h>
#include <windowsx.h>

namespace {
    bool onlyLegacySettingsExist() {
        if (GetFileAttributesW(homeDirFilePath(kSettingsFile).c_str()) != INVALID_FILE_ATTRIBUTES ||
            GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        auto legacy = GetFileAttributesW(homeDirFilePath(L"trgkASIO.json").c_str());
        return legacy != INVALID_FILE_ATTRIBUTES && !(legacy & FILE_ATTRIBUTE_DIRECTORY);
    }

    class UserPrefDialog : public LayoutDialog {
    public:
        UserPrefDialog(HINSTANCE hInstance, HWND hWndOwner, const std::shared_ptr<UserPref> &pref)
                : LayoutDialog(hInstance), _hWndOwner(hWndOwner), _state(hInstance, *pref),
                  _soundPage(hInstance, _state), _advancedPage(hInstance, _state) {}

    protected:
        void build() override {
            SetWindowTextW(hWnd(), str(IDS_PREFERENCE_TITLE).c_str());

            _updateRow = layout().row(DialogLayout::kRoot, {});
            addUpdateNotice(*this, _updateRow);

            if (onlyLegacySettingsExist()) {
                auto row = layout().row(DialogLayout::kRoot, {});
                DialogLayout::Options icon, text;
                icon.width = icon.height = 20;
                text.fill = true;
                layout().control(row, IDC_SETTINGS_FILE_ICON, WC_STATICW, SS_ICON | SS_CENTERIMAGE, icon);
                layout().note(row, str(IDS_SETTINGS_FILE_NOTE), text, IDC_SETTINGS_FILE_NOTE);
            }

            auto languageRow = layout().row(DialogLayout::kRoot, {});
            layout().label(languageRow, str(IDS_LANGUAGE), {});
            DialogLayout::Options fill, close;
            fill.fill = true;
            close.gap = 4;
            auto hLanguage = layout().combo(languageRow, IDC_LANGUAGE, fill);
            // In UiLanguage order. Each language is named in itself.
            for (const auto &name: {str(IDS_LANGUAGE_AUTO), std::wstring(L"\uD55C\uAD6D\uC5B4"),
                                    std::wstring(L"English"), std::wstring(L"\u65E5\u672C\u8A9E")}) {
                SendMessageW(hLanguage, CB_ADDSTRING, 0, (LPARAM) name.c_str());
            }
            ComboBox_SetCurSel(hLanguage, (int) _state.saved.language);
            layout().note(DialogLayout::kRoot, str(IDS_LANGUAGE_NOTE), close);

            _hTab = layout().control(DialogLayout::kRoot, IDC_TAB, WC_TABCONTROLW, WS_TABSTOP | WS_CLIPSIBLINGS, {});
            for (auto id: {IDS_TAB_SOUND, IDS_TAB_ADVANCED}) {
                auto text = str(id);
                TCITEMW tab = {TCIF_TEXT};
                tab.pszText = text.data();
                SendMessageW(_hTab, TCM_INSERTITEMW, TabCtrl_GetItemCount(_hTab), (LPARAM) &tab);
            }
            for (auto page: _pages) page->createPage(hWnd());

            DialogLayout::Options right;
            right.gap = 12;
            right.alignRight = true;
            auto buttons = layout().row(DialogLayout::kRoot, right);
            layout().button(buttons, IDOK, str(IDS_OK), {}, true);
            layout().button(buttons, IDCANCEL, str(IDS_CANCEL), {});

            showPage(0);
        }

        void arrange() override {
            // The tab control and the window are as big as the biggest page needs.
            auto pageWidth = layout().scale(500);
            int pageHeight = 0;
            for (auto page: _pages) pageHeight = std::max(pageHeight, page->layout().arrange(pageWidth));

            RECT rect = {0, 0, pageWidth, pageHeight};
            TabCtrl_AdjustRect(_hTab, TRUE, &rect);
            SIZE tabSize = {rect.right - rect.left, rect.bottom - rect.top};
            layout().setPixelSize(_hTab, tabSize);
            auto width = tabSize.cx + 2 * layout().margin();
            resizeClient(width, layout().arrange(width));
            for (auto id : {IDC_UPDATE_ICON, IDC_SETTINGS_FILE_ICON}) {
                auto info = item(id);
                if (!info) continue;
                // A shared system icon can be larger than the control at this DPI.
                RECT bounds{};
                GetClientRect(info, &bounds);
                auto image = CopyImage(LoadIconW(nullptr, IDI_INFORMATION), IMAGE_ICON, bounds.right, bounds.bottom, 0);
                setInfoIcon(info, static_cast<HICON>(image));
            }

            GetWindowRect(_hTab, &rect);
            MapWindowPoints(nullptr, hWnd(), (POINT *) &rect, 2);
            TabCtrl_AdjustRect(_hTab, FALSE, &rect);
            for (auto page: _pages) {
                // In front of the tab control, which also comes later in the tab order.
                SetWindowPos(page->hWnd(), HWND_TOP, rect.left, rect.top, pageWidth, pageHeight, SWP_NOACTIVATE);
            }
        }

        void onDpiChanged(UINT dpi) override {
            LayoutDialog::onDpiChanged(dpi);
            for (auto page: _pages) page->setDpi(dpi);
        }

        void onNotify(const NMHDR &header) override {
            if (header.hwndFrom == _hTab && header.code == TCN_SELCHANGE) showPage(TabCtrl_GetCurSel(_hTab));
        }

        void onCommand(int id, int code) override {
            if (id == UPDATE_READY) {
                VisualStylesRAII styles(_hInstance);
                if (addUpdateNotice(*this, _updateRow)) arrange();
                return;
            }
            if (id == IDB_RELEASE && code == BN_CLICKED) {
                ShellExecuteW(hWnd(), L"open", UpdateCheck::releaseUrl, nullptr, nullptr, SW_SHOW);
                return;
            }
            if (id == IDCANCEL) close(false);
            if (id == IDOK) save();
        }

        void onDestroy() override {
            if (auto info = item(IDC_UPDATE_ICON)) setInfoIcon(info, nullptr);
            if (auto info = item(IDC_SETTINGS_FILE_ICON)) setInfoIcon(info, nullptr);
            if (_hWndOwner) SendMessage(_hWndOwner, WM_USER_REMOVEDLG, 0, (LPARAM) hWnd());
        }

    private:
        static void setInfoIcon(HWND info, HICON image) {
            auto old = (HICON) SendMessage(info, STM_SETICON, (WPARAM) image, 0);
            if (old) DestroyIcon(old);
        }

        void showPage(int index) {
            TabCtrl_SetCurSel(_hTab, index);
            for (int i = 0; i < (int) std::size(_pages); i++) {
                ShowWindow(_pages[i]->hWnd(), i == index ? SW_SHOW : SW_HIDE);
            }
        }

        void save() {
            auto pref = std::make_shared<UserPref>(_state.saved);
            pref->language = (UiLanguage) ComboBox_GetCurSel(item(IDC_LANGUAGE));
            for (int i = 0; i < (int) std::size(_pages); i++) {
                HWND hInvalid = nullptr;
                auto error = _pages[i]->apply(pref.get(), &hInvalid);
                if (error.empty()) continue;
                showPage(i);
                showError(error);
                SetFocus(hInvalid);
                return;
            }

            try {
                saveUserPref(pref);
            } catch (const std::exception &e) {
                mainlog->error("Cannot save settings: {}", e.what());
                showError(fmt::format(fmt::runtime(str(IDS_ERROR_SAVE_SETTINGS)),
                                      homeDirFilePath(kSettingsFile)));
                return;
            }
            setUiLanguage(pref->language);
            if (_hWndOwner) SendMessage(_hWndOwner, WM_USER_PREF_SAVED, 0, 0);
            close(true);
        }

        HWND _hWndOwner;
        DialogLayout::Node _updateRow = DialogLayout::kRoot;
        HWND _hTab = nullptr;
        PrefEditState _state;
        SoundPage _soundPage;
        AdvancedPage _advancedPage;
        PrefPage *_pages[2] = {&_soundPage, &_advancedPage};
    };
}

HWND createUserPrefEditDialog(HINSTANCE hInstance, HWND hwndParent) {
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_TAB_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    std::shared_ptr<UserPref> pref;
    try {
        pref = loadUserPref();
    } catch (AppException &e) {
        auto message = fmt::format(fmt::runtime(getResourceString(hInstance, IDS_ERROR_READ_SETTINGS)),
                                   homeDirFilePath(kSettingsFile), utf8_to_wstring(e.what()));
        MessageBox(hwndParent, message.c_str(), TEXT("qASIO"), MB_OK | MB_ICONERROR);
        return nullptr;
    }
    setUiLanguage(pref->language);

    return LayoutDialog::createModeless(std::make_unique<UserPrefDialog>(hInstance, hwndParent, pref),
                                        hwndParent);
}

#ifdef QASIO_PREFGUI_MAIN

#include <objbase.h>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   PSTR lpCmdLine, int nCmdShow) {
    CoInitialize(nullptr);
    initMainLog(LogFile::Append);
    startUpdateCheck();

    auto hDlg = createUserPrefEditDialog(hInstance, nullptr);
    if (!hDlg) return 1;

    MSG msg;
    BOOL bret;
    while ((bret = GetMessage(&msg, nullptr, 0, 0)) != 0) {
        if (bret == -1) {
            mainlog->error("GetMessage returned 0x{:08X}", bret);
            break;
        }
        if (!IsDialogMessage(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (hDlg && !IsWindow(hDlg)) {
            PostQuitMessage(0);
            hDlg = nullptr;
        }
    }

    return 0;
}

#endif
