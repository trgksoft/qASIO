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

#include "HostSync.h"
#include "logging/logger.h"
#include "utils/AutoResetEvent.h"

#include <tracy/Tracy.hpp>

HostSync::HostSync(AutoResetEvent &wakeEvent) : _wakeEvent(wakeEvent) {}

void HostSync::signalOutputReady() {
    bool alreadyReady;
    int64_t frame;
    {
        std::lock_guard lock(_lock);
        alreadyReady = _outputReady;
        frame = _switchFrame;
        _outputReady = true;
    }
    _wakeEvent.signal();
    mainlog->trace("[HostSync] outputReady signalled switchFrame={} alreadyReady={}", frame, alreadyReady);
}

void HostSync::signalStop() {
    {
        std::lock_guard lock(_lock);
        _stop = true;
    }
    _wakeEvent.signal();
}

bool HostSync::stopRequested() const {
    std::lock_guard lock(_lock);
    return _stop;
}

void HostSync::clearOutputReady(int64_t switchFrame) {
    ZoneScoped;
    {
        std::lock_guard lock(_lock);
        _switchFrame = switchFrame;
        _outputReady = false;
    }
    mainlog->trace("[HostSync] clearOutputReady switchFrame={}", switchFrame);
}

bool HostSync::waitOutputReady() {
    // TODO: ASIO SDK specifies that outputReady 'could' be missing
    // depending on host implementation, but this hasn't been observed
    // till now, for 2+ years. While this issue is purely hypothetical
    // now, might wanna consider if such cases could be a problem, as
    // missing outputReady can cause playback to stall entirely.
    ZoneScoped;
    mainlog->trace("[HostSync] waitOutputReady begin");
    const double start = accurateTime();
    std::unique_lock lock(_lock);
    while (!_outputReady && !_stop) {
        lock.unlock();
        _wakeEvent.wait_for(1);
        lock.lock();
    }
    const bool ready = !_stop;
    const auto frame = _switchFrame;
    lock.unlock();
    mainlog->trace("[HostSync] waitOutputReady end switchFrame={} reason={} elapsed={:.3f}ms",
                   frame, ready ? "ready" : "stop", (accurateTime() - start) * 1000);
    return ready;
}
