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
#include <cstring>
#include "utils/accurateTime.h"
#include "logging/logger.h"

namespace {
    // Packet count N means packets [0, N) are complete. Hardware is
    // transferring N, so write packet N+1 into the two-packet buffer.
    constexpr int writableHalf(ULONG count) { return (count + 1UL) & 1UL; }

    static_assert(writableHalf(1) == 0 && writableHalf(2) == 1);
    static_assert(writableHalf(5) == 0 && writableHalf(ULONG_MAX) == 0);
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
    DWORD error = _pin.run();
    _next = 0;
    _usePacketCount = true;
    _lastEventTime = accurateTime();
    return error;
}

DWORD WaveRTStream::beginWrite(uint8_t *&data, double eventTime) {
    const double interval = eventTime - _lastEventTime;
    _lastEventTime = eventTime;
    if (_usePacketCount) {
        ULONG count = 0;
        DWORD error = _pin.packetCount(count);
        if (error == ERROR_SUCCESS) {
            _next = writableHalf(count);
        } else {
            // Some drivers expose only the shared event. Avoid a failing
            // property request on every block for the rest of this run.
            _usePacketCount = false;
            if (mainlog) mainlog->debug("WaveRT: packet count unavailable ({}), alternating halves", error);
        }
    }
    // Without a packet count, a full buffer gap can hide a missed event.
    if (!_usePacketCount && interval * _format.Format.nSamplesPerSec > deviceBufferFrames()) {
        _failedStep = "WaveRT notification synchronization";
        return ERROR_TIMEOUT;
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
