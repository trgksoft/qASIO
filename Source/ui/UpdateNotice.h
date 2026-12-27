#pragma once

#include "res/resource.h"
#include "utils/w32StringGetter.h"
#include "tray/UpdateCheck.h"

void startUpdateCheck();
std::wstring availableUpdate();
