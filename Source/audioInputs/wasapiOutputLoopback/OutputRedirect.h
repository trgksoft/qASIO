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

#include "devices/AudioDevices.h"
#include <atomic>
#include <functional>
#include <thread>

// Owns one temporary change to the Windows default output. The graph calls
// onMainOutputStarted from the poll thread and stops the worker off that thread.
class OutputRedirect {
public:
    OutputRedirect(const std::shared_ptr<IMMDevice> &loopback, const std::shared_ptr<IMMDevice> &mainDevice,
                   std::function<bool()> captureFailed);
    ~OutputRedirect();

    void onMainOutputStarted();
    // On reset, exclude a temporary default that Windows failed to restore.
    std::wstring stop();

    static bool shouldRestore(const std::wstring &previous, const std::wstring &loopback,
                              const std::wstring &current) {
        return !current.empty() && current == loopback && previous != loopback;
    }

private:
    void run(std::shared_ptr<IMMDevice> loopback, std::shared_ptr<IMMDevice> mainDevice, std::function<bool()> captureFailed);

    std::wstring _unrestoredId; // Written by the worker, read after join.
    std::shared_ptr<void> _volumeEvent;
    std::thread _worker;
    bool _pending = false;
    std::atomic<bool> _stopping = false;
};
