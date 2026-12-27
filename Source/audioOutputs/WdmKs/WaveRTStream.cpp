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

#include "WaveRTStream.h"
#include <cmath>
#include <cstring>
#include "logging/logger.h"

namespace {
    constexpr unsigned anchorEvents = 16;
    constexpr unsigned driftSettleEvents = 33;
}

int64_t WaveRTClock::observe(double eventTime, double period) {
    if (_events == 0) {
        _events = 1;
        _expectedTime = eventTime;
        return 0;
    }
    _expectedTime += period;
    if (_events < driftSettleEvents) ++_events;
    _error = (eventTime - _expectedTime) / period;

    // Events can be seen late but never early. An early one here means the
    // schedule was set by a late event, not that a notification was missed.
    if (_events <= anchorEvents && !_corrected && _error < 0) {
        _expectedTime = eventTime;
        _phaseError = 0;
        return 0;
    }

    // Measure phase in blocks. A missed notification leaves a persistent
    // step, whereas a delayed wakeup usually catches up at the next event.
    constexpr double alpha = 0.4;
    constexpr double threshold = 0.6;
    _phaseError += alpha * (_error - _phaseError);
    int64_t correction = 0;
    if (std::abs(_phaseError) > threshold) {
        // A multi-block gap would take several updates to pass through the
        // filter. Account for the entire gap before choosing the write half.
        if (std::abs(_error) >= 1.5) {
            correction = std::llround(_error);
            _phaseError = 0;
        } else {
            correction = std::llround(_phaseError);
            _phaseError -= correction;
        }
        _expectedTime += correction * period;
        _corrected = true;
    }
    // Track slow drift between the device clock and the host clock, faster at
    // first to center the schedule on the notification jitter.
    _expectedTime += _phaseError * period / (_events < driftSettleEvents ? 16 : 64);
    return correction;
}

DWORD WaveRTStream::open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
                         size_t blockFrames) {
    _failedStep = nullptr;
    _format = format;
    _frameBytes = format.Format.nBlockAlign;
    if (DWORD error = _pin.create(filterPath, pinId, format)) return error;
    if (DWORD error = _pin.allocateBuffer((ULONG) (2 * blockFrames * _frameBytes))) {
        _pin.close();
        return error;
    }
    size_t frames = _pin.bufferBytes() / _frameBytes;
    // The notifications at the middle and the end split the buffer into halves.
    if (frames < 2 || frames % 2) {
        _pin.close();
        _failedStep = "KSPROPERTY_RTAUDIO_BUFFER_WITH_NOTIFICATION (odd buffer size)";
        return ERROR_INVALID_DATA;
    }
    _blockFrames = frames / 2;
    return ERROR_SUCCESS;
}

DWORD WaveRTStream::start() {
    memset(_pin.buffer(), 0, 2 * _blockFrames * _frameBytes);
    if (_pin.needsMemoryBarrier()) MemoryBarrier();
    _next = 0;
    _clock = {};
    _runError = ERROR_SUCCESS;
    _runThread = std::thread([this] { _runError = _pin.run(); });
    return ERROR_SUCCESS;
}

void WaveRTStream::close() {
    if (_runThread.joinable()) _runThread.join();
    _pin.close();
}

DWORD WaveRTStream::beginWrite(uint8_t *&data, double eventTime) {
    const double period = static_cast<double>(_blockFrames) / _format.Format.nSamplesPerSec;
    const auto correction = _clock.observe(eventTime, period);
    if (correction != 0) {
        if (correction % 2 != 0) _next ^= 1;
        if (mainlog) mainlog->info("WaveRT: phase correction {} blocks (error {:.2f}), writing half {}",
                                   correction, _clock.error(), _next);
    }
    data = _pin.buffer() + _next * _blockFrames * _frameBytes;
    return ERROR_SUCCESS;
}

DWORD WaveRTStream::endWrite() {
    _next ^= 1;
    // The device reads the buffer in place.
    if (_pin.needsMemoryBarrier()) MemoryBarrier();
    return ERROR_SUCCESS;
}
