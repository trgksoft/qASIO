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


#include "AboutDialog.h"
#include "MessageWindow.h"
#include "res/ResourceLoad.h"
#include "res/resource.h"
#include "utils/utf8convert.h"
#include "version.h"
#include <shellapi.h>

namespace {
    struct Logo {
        int id, width, height;
    };

    constexpr Logo kProductLogo{IDB_BITMAP_SMALL_LOGO, 129, 128};
    constexpr Logo kAsioLogo{IDB_BITMAP_ASIO_LOGO, 200, 187};

    void setBitmap(HWND control, HBITMAP bitmap) {
        auto old = (HBITMAP) SendMessage(control, STM_SETIMAGE, IMAGE_BITMAP, (LPARAM) bitmap);
        if (old) DeleteObject(old);
    }
}

void AboutDialog::build() {
    SetWindowTextW(hWnd(), L"About trgkASIO");
    auto row = layout().row(DialogLayout::kRoot, {});
    DialogLayout::Options column;
    column.width = 240;
    auto info = layout().column(row, column);

    auto addLogo = [&](Logo logo) {
        DialogLayout::Options size;
        size.height = logo.height;
        layout().control(info, logo.id, WC_STATICW, SS_BITMAP | SS_CENTERIMAGE, size);
    };
    addLogo(kProductLogo);
    auto version = layout().note(info, L"trgkASIO " SPRODUCT_VERSION, {}, IDC_VERSION_TEXT);
    auto credits = layout().note(info, L"Copyright (c) 2023 Park Hyunwoo\n"
                                       L"Copyright (c) 2017 Lev Minkovsky\n"
                                       L"This program follows GPL 3.0 License", {});
    for (auto label: {version, credits}) {
        SetWindowLongPtr(label, GWL_STYLE, GetWindowLongPtr(label, GWL_STYLE) | SS_CENTER);
    }
    addLogo(kAsioLogo);
    layout().button(info, IDB_GITHUB, L"View on GitHub", {});

    DialogLayout::Options license;
    license.fill = license.fillHeight = true;
    license.gap = 16;
    auto edit = layout().control(row, IDC_LICENSE_TEXT, WC_EDITW,
                                 WS_BORDER | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE |
                                 ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL, license);
    auto bytes = loadUserdataResource(_hInstance, MAKEINTRESOURCE(IDR_LICENSE_TEXT));
    SetWindowTextW(edit, utf8_to_wstring(std::string(bytes.begin(), bytes.end())).c_str());
}

void AboutDialog::arrange() {
    int width = layout().scale(740);
    resizeClient(width, layout().arrange(width));
    for (auto logo: {kProductLogo, kAsioLogo}) {
        auto bitmap = (HBITMAP) LoadImage(_hInstance, MAKEINTRESOURCE(logo.id), IMAGE_BITMAP,
                                          layout().scale(logo.width), layout().scale(logo.height), 0);
        setBitmap(item(logo.id), bitmap);
    }
}

void AboutDialog::onCommand(int id, int code) {
    if (id == IDCANCEL) close(false);
    else if (id == IDB_GITHUB && code == BN_CLICKED) {
        ShellExecuteW(hWnd(), L"open", L"http://github.com/trgksoft/trgkASIO", nullptr, nullptr, SW_SHOW);
    }
}

void AboutDialog::onDestroy() {
    for (auto logo: {kProductLogo, kAsioLogo}) setBitmap(item(logo.id), nullptr);
    if (auto owner = GetParent(hWnd())) SendMessage(owner, WM_USER_REMOVEDLG, 0, (LPARAM) hWnd());
}
