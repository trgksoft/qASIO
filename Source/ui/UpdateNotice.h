#pragma once

#include "LayoutDialog.h"
#include "res/resource.h"
#include "utils/w32StringGetter.h"
#include "tray/UpdateCheck.h"

constexpr int UPDATE_READY = 0x107;
void startUpdateCheck();
std::wstring availableUpdate();
bool addUpdateNotice(LayoutDialog &dialog, DialogLayout::Node row);
