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


#include "SoundPage.h"
#include "DevicePickerDialog.h"
#include "ui/HotkeyBox.h"
#include <spdlog/fmt/fmt.h>
#include <spdlog/fmt/xchar.h>
#include <windowsx.h>

void SoundPage::build() {
    const auto &pref = _state.saved;
    DialogLayout::Options close, section, indented, fill;
    close.gap = 4;
    section.gap = 14;
    indented.gap = 6;
    indented.indent = 20;
    fill.fill = true;

    layout().scope(DialogLayout::kRoot, [&](auto &s) {
        /// Main output
        s.label(str(IDS_MAIN_OUTPUT));
        auto hMain = s.combo(IDC_MAIN_OUTPUT, close);
        s.note(str(IDS_MAIN_OUTPUT_NOTE), close);

        s.label(str(IDS_CONNECTION), section);
        s.combo(IDC_CONNECTION, close);
        s.note(str(IDS_CONNECTION_NOTE), close);

        std::wstring mainValue;
        if (!pref.deviceIdList.empty()) {
            mainValue = pref.deviceIdList[0].empty() ? kDefaultDevice : pref.deviceIdList[0];
        }
        _mainValues = _state.devices.fillCombo(hMain, mainValue, true);

        /// Extra outputs
        s.label(str(IDS_EXTRA_OUTPUTS), section);
        fill.height = 83;
        fill.alignTop = true;
        DialogLayout::Options buttonColumn;
        buttonColumn.alignTop = true;
        s.row(close, [&](auto &r) {
            r.listBox(IDC_EXTRA_OUTPUTS, fill);
            r.column(buttonColumn, [&](auto &b) {
                b.button(IDB_EXTRA_ADD, str(IDS_ADD));
                b.button(IDB_EXTRA_EDIT, str(IDS_EDIT), close);
                b.button(IDB_EXTRA_REMOVE, str(IDS_REMOVE), close);
            });
        });
        s.note(str(IDS_EXTRA_OUTPUTS_NOTE), close);

        for (size_t i = 1; i < pref.deviceIdList.size(); i++) {
            const auto &value = pref.deviceIdList[i];
            addExtra(value.empty() ? kDefaultDevice : value, pref.mutedOutputs.count(value) > 0, (int) i - 1);
        }
        updateExtraButtons();

        /// Sound of other programs
        s.checkbox(IDC_LOOPBACK_INPUT_TOGGLE, str(IDS_LOOPBACK), section);
        s.note(str(IDS_LOOPBACK_NOTE), indented);
        auto hLoopback = s.combo(IDC_LOOPBACK_INPUT_DEVICE, indented);
        s.row(indented, [&](auto &r) {
            r.label(str(IDS_LOOPBACK_VOLUME));
            DialogLayout::Options number;
            number.width = 48;
            auto hVolume = r.field(IDC_LOOPBACK_VOLUME, WC_EDITW, ES_NUMBER | ES_AUTOHSCROLL, number);
            r.label(str(IDS_LOOPBACK_VOLUME_HINT));
            Edit_LimitText(hVolume, 3);
            SetDlgItemInt(hWnd(), IDC_LOOPBACK_VOLUME, pref.loopback.volume, FALSE);
        });
        s.checkbox(IDC_REDIRECT_AUDIO, str(IDS_REDIRECT_AUDIO), indented);

        _loopbackValues = _state.devices.fillCombo(hLoopback, pref.loopback.inputDevice, false);
        CheckDlgButton(hWnd(), IDC_LOOPBACK_INPUT_TOGGLE,
                       pref.loopback.inputDevice.empty() ? BST_UNCHECKED : BST_CHECKED);
        CheckDlgButton(hWnd(), IDC_REDIRECT_AUDIO, pref.loopback.redirectDefaultOutput ? BST_CHECKED : BST_UNCHECKED);
        updateLoopbackControls();

        /// Reset hotkey
        s.row(section, [&](auto &r) {
            r.label(str(IDS_RESET_HOTKEY));
            DialogLayout::Options hotkey;
            hotkey.gap = 16;
            hotkey.width = 180;
            auto hHotkey = r.field(IDC_RESET_HOTKEY, WC_EDITW, ES_AUTOHSCROLL, hotkey);
            makeHotkeyBox(hHotkey, &_resetHotkey, str(IDS_HOTKEY_NONE));
        });
        s.note(str(IDS_RESET_HOTKEY_NOTE), close);
    });

    updateConnection();
}

std::optional<DeviceList::Device> SoundPage::mainDevice() const {
    auto value = selectedValue(item(IDC_MAIN_OUTPUT), _mainValues);
    if (value.empty() || value == kDefaultDevice) return std::nullopt;
    if (auto device = _state.devices.find(value)) return *device;
    return DeviceList::Device{value, value};
}

void SoundPage::updateConnection() {
    auto hConnection = item(IDC_CONNECTION);
    ComboBox_ResetContent(hConnection);
    auto add = [&](UINT stringID) {
        SendMessageW(hConnection, CB_ADDSTRING, 0, (LPARAM) str(stringID).c_str());
    };

    auto device = mainDevice();
    EnableWindow(hConnection, device.has_value());
    if (!device) {
        add(IDS_CONNECTION_UNKNOWN);
        ComboBox_SetCurSel(hConnection, 0);
        return;
    }
    // Automatic, then in OutputBackend order.
    for (auto id: {IDS_CONNECTION_AUTO, IDS_CONNECTION_WASAPI, IDS_CONNECTION_WDMKS}) add(id);
    auto backend = findDeviceSetting(_outputBackend, device->id, device->name);
    ComboBox_SetCurSel(hConnection, backend ? 1 + (int) *backend : 0);
}

void SoundPage::setConnection(int index) {
    auto device = mainDevice();
    if (!device || index < 0) return;
    _outputBackend.erase(device->id);
    _outputBackend.erase(device->name);
    if (index > 0) _outputBackend[device->id] = (OutputBackend) (index - 1);
}

void SoundPage::addExtra(const std::wstring &value, bool muted, int index) {
    auto label = _state.devices.label(value);
    if (muted) {
        label = fmt::format(fmt::runtime(str(IDS_MUTED)), label);
        _mutedOutputs.insert(value);
    }
    SendMessageW(item(IDC_EXTRA_OUTPUTS), LB_INSERTSTRING, index, (LPARAM) label.c_str());
    _extraValues.insert(_extraValues.begin() + index, value);
}

void SoundPage::removeExtra(int index) {
    ListBox_DeleteString(item(IDC_EXTRA_OUTPUTS), index);
    _mutedOutputs.erase(_extraValues[index]);
    _extraValues.erase(_extraValues.begin() + index);
}

void SoundPage::editExtra() {
    auto hList = item(IDC_EXTRA_OUTPUTS);
    auto index = ListBox_GetCurSel(hList);
    if (index == LB_ERR) return;
    auto value = _extraValues[index];
    bool muted = _mutedOutputs.count(value) > 0;
    if (!pickDevice(_hInstance, hWnd(), _state.devices, &value, &muted)) return;
    removeExtra(index);
    addExtra(value, muted, index);
    ListBox_SetCurSel(hList, index);
}

void SoundPage::updateExtraButtons() {
    bool selected = ListBox_GetCurSel(item(IDC_EXTRA_OUTPUTS)) != LB_ERR;
    EnableWindow(item(IDB_EXTRA_EDIT), selected);
    EnableWindow(item(IDB_EXTRA_REMOVE), selected);
}

void SoundPage::updateLoopbackControls() {
    bool enabled = IsDlgButtonChecked(hWnd(), IDC_LOOPBACK_INPUT_TOGGLE) == BST_CHECKED;
    EnableWindow(item(IDC_LOOPBACK_INPUT_DEVICE), enabled);
    EnableWindow(item(IDC_LOOPBACK_VOLUME), enabled);
    EnableWindow(item(IDC_REDIRECT_AUDIO), enabled);
}

void SoundPage::onCommand(int id, int code) {
    auto hList = item(IDC_EXTRA_OUTPUTS);
    switch (id) {
        case IDC_MAIN_OUTPUT:
            if (code == CBN_SELCHANGE) updateConnection();
            break;

        case IDC_CONNECTION:
            if (code == CBN_SELCHANGE) setConnection(ComboBox_GetCurSel(item(IDC_CONNECTION)));
            break;

        case IDC_EXTRA_OUTPUTS:
            if (code == LBN_SELCHANGE) updateExtraButtons();
            if (code == LBN_DBLCLK) editExtra();
            break;

        case IDB_EXTRA_ADD: {
            std::wstring value;
            bool muted = false;
            if (pickDevice(_hInstance, hWnd(), _state.devices, &value, &muted)) {
                addExtra(value, muted, (int) _extraValues.size());
                ListBox_SetCurSel(hList, (int) _extraValues.size() - 1);
                updateExtraButtons();
            }
            break;
        }

        case IDB_EXTRA_EDIT:
            editExtra();
            break;

        case IDB_EXTRA_REMOVE: {
            auto index = ListBox_GetCurSel(hList);
            if (index == LB_ERR) break;
            removeExtra(index);
            // The button is about to be disabled and would keep the focus.
            SetFocus(hList);
            updateExtraButtons();
            break;
        }

        case IDC_LOOPBACK_INPUT_TOGGLE:
            updateLoopbackControls();
            break;

        default:;
    }
}

std::wstring SoundPage::apply(UserPref *pref, HWND *hInvalid) {
    auto mainValue = selectedValue(item(IDC_MAIN_OUTPUT), _mainValues);
    if (mainValue.empty()) {
        *hInvalid = item(IDC_MAIN_OUTPUT);
        return str(IDS_ERROR_MAIN_OUTPUT);
    }
    pref->deviceIdList = {mainValue};
    pref->deviceIdList.insert(pref->deviceIdList.end(), _extraValues.begin(), _extraValues.end());
    pref->mutedOutputs = _mutedOutputs;

    pref->outputBackendOverride = _outputBackend;

    pref->loopback.inputDevice.clear();
    pref->loopback.redirectDefaultOutput = false;
    if (IsDlgButtonChecked(hWnd(), IDC_LOOPBACK_INPUT_TOGGLE) == BST_CHECKED) {
        pref->loopback.inputDevice = selectedValue(item(IDC_LOOPBACK_INPUT_DEVICE), _loopbackValues);
        if (pref->loopback.inputDevice.empty()) {
            *hInvalid = item(IDC_LOOPBACK_INPUT_DEVICE);
            return str(IDS_ERROR_LOOPBACK_DEVICE);
        }
        // Either value may be an ID or a name. The default device can change, so the
        // driver checks that one.
        auto deviceOf = [&](const std::wstring &value) {
            auto device = _state.devices.find(value);
            return device ? device->id : value;
        };
        if (mainValue != kDefaultDevice && deviceOf(mainValue) == deviceOf(pref->loopback.inputDevice)) {
            *hInvalid = item(IDC_LOOPBACK_INPUT_DEVICE);
            return str(IDS_ERROR_LOOPBACK_IS_MAIN);
        }
        BOOL success;
        auto volume = (int) GetDlgItemInt(hWnd(), IDC_LOOPBACK_VOLUME, &success, FALSE);
        if (!success || !isValidLoopbackVolume(volume)) {
            *hInvalid = item(IDC_LOOPBACK_VOLUME);
            return fmt::format(fmt::runtime(str(IDS_ERROR_LOOPBACK_VOLUME)), 0, kMaxLoopbackVolume);
        }
        pref->loopback.volume = volume;
        pref->loopback.redirectDefaultOutput = IsDlgButtonChecked(hWnd(), IDC_REDIRECT_AUDIO) == BST_CHECKED;
    }

    pref->resetHotkey = _resetHotkey;
    return {};
}
