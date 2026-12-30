// Copyright (C) 2026 Hyunwoo Park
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


#include "AboutDialog.h"
#include "MessageWindow.h"
#include "ui/UpdateNotice.h"
#include "ui/VisualStyles.h"
#include "res/ResourceLoad.h"
#include "res/resource.h"
#include "utils/utf8convert.h"
#include "version.h"
#include <shellapi.h>

namespace {
    struct Logo {
        int id;
        UINT type;
        int width, height;
    };

    constexpr Logo kProductLogo{IDI_MAINICON, IMAGE_ICON, 128, 128};
    constexpr Logo kAsioLogo{IDB_BITMAP_ASIO_LOGO, IMAGE_BITMAP, 200, 187};

    void setLogo(HWND control, UINT type, HANDLE image) {
        auto old = SendMessage(control, STM_SETIMAGE, type, (LPARAM) image);
        if (!old) return;
        if (type == IMAGE_ICON) DestroyIcon((HICON) old);
        else DeleteObject((HBITMAP) old);
    }
}

void AboutDialog::build() {
    SetWindowTextW(hWnd(), L"About qASIO");
    layout().scope(DialogLayout::kRoot, [&](auto &s) {
        _updateRow = s.row();
        addUpdateNotice(*this, _updateRow);
        s.row({}, [&](auto &r) {
            DialogLayout::Options column;
            column.width = 240;
            r.column(column, [&](auto &i) {
                auto addLogo = [&](Logo logo) {
                    DialogLayout::Options size;
                    size.height = logo.height;
                    auto style = logo.type == IMAGE_ICON ? SS_ICON : SS_BITMAP;
                    i.control(logo.id, WC_STATICW, style | SS_CENTERIMAGE, size);
                };
                addLogo(kProductLogo);
                auto version = i.note(L"qASIO " SPRODUCT_VERSION, {}, IDC_VERSION_TEXT);
                auto credits = i.note(L"Copyright (c) 2023 Park Hyunwoo\n"
                                          L"Copyright (c) 2017 Lev Minkovsky\n"
                                          L"This program follows GPL 3.0 License", {});
                for (auto label: {version, credits}) {
                    SetWindowLongPtr(label, GWL_STYLE, GetWindowLongPtr(label, GWL_STYLE) | SS_CENTER);
                }
                addLogo(kAsioLogo);
                i.button(IDB_GITHUB, L"View on GitHub");
            });

            DialogLayout::Options license;
            license.fill = license.fillHeight = true;
            license.gap = 16;
            auto edit = r.control(IDC_LICENSE_TEXT, WC_EDITW,
                                  WS_BORDER | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE |
                                  ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL, license);
            auto bytes = loadUserdataResource(_hInstance, MAKEINTRESOURCE(IDR_LICENSE_TEXT));
            SetWindowTextW(edit, utf8_to_wstring(std::string(bytes.begin(), bytes.end())).c_str());
        });
    });
}

void AboutDialog::arrange() {
    int width = layout().scale(740);
    resizeClient(width, layout().arrange(width));
    if (auto icon = item(IDC_UPDATE_ICON)) {
        int size = layout().scale(20);
        setLogo(icon, IMAGE_ICON, CopyImage(LoadIconW(nullptr, IDI_INFORMATION), IMAGE_ICON, size, size, 0));
    }
    for (auto logo: {kProductLogo, kAsioLogo}) {
        auto image = LoadImage(_hInstance, MAKEINTRESOURCE(logo.id), logo.type,
                               layout().scale(logo.width), layout().scale(logo.height), 0);
        setLogo(item(logo.id), logo.type, image);
    }
}

void AboutDialog::onCommand(int id, int code) {
    if (id == IDCANCEL) close(false);
    else if (id == UPDATE_READY) {
        VisualStylesRAII styles(_hInstance);
        if (addUpdateNotice(*this, _updateRow)) arrange();
    }
    else if (id == IDB_RELEASE && code == BN_CLICKED) {
        PostMessage(GetParent(hWnd()), WM_COMMAND, MENU_UPDATE, 0);
    }
    else if (id == IDB_GITHUB && code == BN_CLICKED) {
        ShellExecuteW(hWnd(), L"open", L"https://github.com/trgksoft/qASIO", nullptr, nullptr, SW_SHOW);
    }
}

void AboutDialog::onDestroy() {
    if (auto icon = item(IDC_UPDATE_ICON)) setLogo(icon, IMAGE_ICON, nullptr);
    for (auto logo: {kProductLogo, kAsioLogo}) setLogo(item(logo.id), logo.type, nullptr);
    if (auto owner = GetParent(hWnd())) SendMessage(owner, WM_USER_REMOVEDLG, 0, (LPARAM) hWnd());
}
