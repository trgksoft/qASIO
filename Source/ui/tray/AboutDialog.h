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


#pragma once

#include "ui/LayoutDialog.h"

class AboutDialog : public LayoutDialog {
public:
    using LayoutDialog::LayoutDialog;

private:
    DialogLayout::Node _updateRow = DialogLayout::kRoot;
    void build() override;
    void arrange() override;
    void onCommand(int id, int code) override;
    void onDestroy() override;
};
