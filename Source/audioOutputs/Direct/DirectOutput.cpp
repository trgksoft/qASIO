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

#include "DirectOutput.h"
#include <cstring>

#include "utils/accurateTime.h"
#include "logging/logger.h"
#include "utils/utf8convert.h"
#include "tracy/Tracy.hpp"

DirectOutput::DirectOutput(std::wstring deviceId, std::unique_ptr<RenderDeviceStream> stream, int channelCount,
                           int sampleRate)
        : AudioOutput(channelCount, sampleRate), _deviceId(std::move(deviceId)), _stream(std::move(stream)),
          _blockFrames(_stream->blockFrames()) {
    ZoneScoped;
    _ring = std::make_unique<OutputRing>(_channelNum, sampleRate, (UINT32) _blockFrames, 6 * _blockFrames);
}

bool DirectOutput::startHostClock() {
    ZoneScoped;
    if (_startCalled) return true;
    _startCalled = true;
    // Reopening wouldn't help a stream that doesn't start, so it stays off.
    if (DWORD error = _stream->start()) {
        mainlog->error(L"{} {}: {} failed ({})", _deviceId, _stream->name(),
                       utf8_to_wstring(_stream->failedStep()), error);
        return false;
    }
    _started = true;
    return true;
}

DirectOutput::~DirectOutput() {
    ZoneScoped;
    _stream->close();
}

void DirectOutput::stopForReopen() {
    mainlog->warn(L"{} {}: stopping, asking for the outputs to be reopened", _deviceId, _stream->name());
    _started = false;
    _reopenRequested = true;
}

DWORD DirectOutput::writeBlock() {
    ZoneScoped;
    uint8_t *data = nullptr;
    if (DWORD error = _stream->beginWrite(data, _lastPlayedTime)) return error;
    const auto &format = _stream->format().Format;
    OutputRing::Destination destination{data, _blockFrames};
    bool taken = _ring->take(destination, format.wBitsPerSample / 8, (double) _blockFrames, _lastPlayedTime);
    if (taken) {
        _playedSampleCount += (int64_t) _blockFrames;
    } else {
        memset(destination.data, 0, _blockFrames * format.nBlockAlign);
    }
    DWORD error = _stream->endWrite();
    if (!taken) {
        mainlog->warn(L"{} [----------] Skipped pushing to {}", _deviceId, _stream->name());
    }
    return error;
}

void DirectOutput::pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
    ZoneScoped;
    if (!_started) return;
    if (buffer.size() != (size_t) _channelNum || buffer[0].size() != _blockFrames) {
        mainlog->error(L"{} {}: invalid buffer {}x{}, expected {}x{}", _deviceId, _stream->name(),
                       buffer.size(), buffer.empty() ? 0 : buffer[0].size(), _channelNum, _blockFrames);
        return;
    }
    // Timer-driven callbacks do not grant access to a device buffer.
    if (!_writePending) return;
    _writePending = false;
    if (!_ring->push(buffer, hostTime)) {
        mainlog->warn(L"{} [++++++++++] Write overflow!", _deviceId);
        return;
    }
    if (DWORD error = writeBlock()) {
        mainlog->error(L"{} {}: {} failed ({})", _deviceId, _stream->name(),
                       utf8_to_wstring(_stream->failedStep()), error);
        stopForReopen();
    }
}

bool DirectOutput::hostClockTick() {
    if (!_started) return false;
    _lastPlayedTime = accurateTime();
    _writePending = true;
    return true;
}
