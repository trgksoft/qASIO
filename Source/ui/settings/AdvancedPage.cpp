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


#include "AdvancedPage.h"
#include "logging/logger.h"
#include <shellapi.h>
#include <spdlog/fmt/fmt.h>
#include <spdlog/fmt/xchar.h>
#include <windowsx.h>

// Not translated, as the settings file and the log use these names.
static const struct {
    spdlog::level::level_enum level;
    const wchar_t *name;
} kLogLevels[] = {
        {spdlog::level::err,   L"error"},
        {spdlog::level::warn,  L"warning"},
        {spdlog::level::info,  L"info"},
        {spdlog::level::debug, L"debug (verbose)"},
        {spdlog::level::trace, L"trace (very verbose)"},
};

void AdvancedPage::build() {
    const auto &pref = _state.saved;
    DialogLayout::Options close, section, number;
    close.gap = 4;
    section.gap = 14;
    number.width = 48;

    layout().scope(DialogLayout::kRoot, [&](auto &s) {
        /// Channel count
        s.label(str(IDS_CHANNEL_COUNT));
        s.row(close, [&](auto &r) {
            auto hChannels = r.field(IDC_CHANNEL_COUNT, WC_EDITW, ES_NUMBER | ES_AUTOHSCROLL, number);
            r.label(str(IDS_CHANNEL_COUNT_HINT));
            Edit_LimitText(hChannels, 2);
            SetDlgItemInt(hWnd(), IDC_CHANNEL_COUNT, pref.channelCount, FALSE);
        });
        s.note(str(IDS_CHANNEL_COUNT_NOTE), close);

        /// Log level
        s.label(str(IDS_LOG_LEVEL), section);
        auto hLogLevel = s.combo(IDC_LOGLEVEL, close);
        s.note(str(IDS_LOG_LEVEL_NOTE), close);
        for (const auto &entry: kLogLevels) {
            auto index = SendMessageW(hLogLevel, CB_ADDSTRING, 0, (LPARAM) entry.name);
            if (entry.level == pref.logLevel) ComboBox_SetCurSel(hLogLevel, (int) index);
        }

        /// Old logs
        s.label(str(IDS_OLD_LOG_COUNT), section);
        s.row(close, [&](auto &r) {
            auto hOldLogs = r.field(IDC_OLD_LOG_COUNT, WC_EDITW, ES_NUMBER | ES_AUTOHSCROLL, number);
            r.button(IDB_OPEN_LOG_FOLDER, str(IDS_OPEN_LOG_FOLDER));
            Edit_LimitText(hOldLogs, 2);
            SetDlgItemInt(hWnd(), IDC_OLD_LOG_COUNT, pref.oldLogCount, FALSE);
        });
        s.note(str(IDS_OLD_LOG_COUNT_NOTE), close);
    });
}

void AdvancedPage::onCommand(int id, int code) {
    if (id != IDB_OPEN_LOG_FOLDER || code != BN_CLICKED) return;
    auto folder = logFilePath().parent_path();
    auto result = (INT_PTR) ShellExecuteW(hWnd(), nullptr, folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    if (result <= 32) mainlog->error("Cannot open the log folder (error {})", result);
}

std::wstring AdvancedPage::apply(UserPref *pref, HWND *hInvalid) {
    BOOL success;
    auto channelCount = (int) GetDlgItemInt(hWnd(), IDC_CHANNEL_COUNT, &success, FALSE);
    if (!success || !isValidChannelCount(channelCount)) {
        *hInvalid = item(IDC_CHANNEL_COUNT);
        return fmt::format(fmt::runtime(str(IDS_ERROR_CHANNEL_COUNT)), kMinChannelCount, kMaxChannelCount);
    }
    pref->channelCount = channelCount;

    auto logLevel = ComboBox_GetCurSel(item(IDC_LOGLEVEL));
    if (logLevel != CB_ERR) pref->logLevel = kLogLevels[logLevel].level;

    auto oldLogCount = (int) GetDlgItemInt(hWnd(), IDC_OLD_LOG_COUNT, &success, FALSE);
    if (!success || !isValidOldLogCount(oldLogCount)) {
        *hInvalid = item(IDC_OLD_LOG_COUNT);
        return fmt::format(fmt::runtime(str(IDS_ERROR_OLD_LOG_COUNT)), 0, kMaxOldLogCount);
    }
    pref->oldLogCount = oldLogCount;

    return {};
}
