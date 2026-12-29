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
#include <algorithm>
#include "audioOutputs/interleave.h"

#include "utils/accurateTime.h"
#include "logging/logger.h"
#include "utils/utf8convert.h"
#include "tracy/Tracy.hpp"

DirectOutput::DirectOutput(std::wstring deviceId, std::unique_ptr<RenderDeviceStream> stream, int channelCount,
                           int sampleRate)
        : AudioOutput(channelCount, sampleRate), _deviceId(std::move(deviceId)), _stream(std::move(stream)),
          _blockFrames(_stream->blockFrames()) {}

bool DirectOutput::startHostClock() {
    ZoneScoped;
    if (_startCalled) {
        if (!_started) return true;
        DWORD error = _stream->startError();
        return error ? startFailed(error) : true;
    }
    _startCalled = true;
    if (DWORD error = _stream->start()) return startFailed(error);
    _started = true;
    return true;
}

bool DirectOutput::startFailed(DWORD error) {
    mainlog->error(L"{} {}: {} failed ({})", _deviceId, _stream->name(),
                   utf8_to_wstring(_stream->failedStep()), error);
    _started = false;
    return false;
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

DWORD DirectOutput::writeBlock(const std::vector<std::vector<int32_t>> &buffer) {
    ZoneScoped;
    uint8_t *data = nullptr;
    if (DWORD error = _stream->beginWrite(data, _lastPlayedTime)) return error;
    const int sampleBytes = _stream->format().Format.wBitsPerSample / 8;
    for (int ch = 0; ch < _channelNum; ++ch)
        interleaveChannel(data, sampleBytes, ch, _channelNum, buffer[ch]);
    return _stream->endWrite();
}

void DirectOutput::pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) {
    ZoneScoped;
    if (!_started) {
        mainlog->trace(L"{} {}: skip write, started=false writePending={}", _deviceId, _stream->name(), _writePending);
        return;
    }
    if (buffer.size() != (size_t) _channelNum ||
        std::any_of(buffer.begin(), buffer.end(), [this](const auto &ch) { return ch.size() != _blockFrames; })) {
        mainlog->error(L"{} {}: invalid buffer, expected {}x{}", _deviceId, _stream->name(),
                       _channelNum, _blockFrames);
        return;
    }
    // Timer-driven callbacks do not grant access to a device buffer.
    if (!_writePending) {
        mainlog->trace(L"{} {}: skip write, started=true writePending=false", _deviceId, _stream->name());
        return;
    }
    _writePending = false;
    if (DWORD error = writeBlock(buffer)) {
        mainlog->error(L"{} {}: {} failed ({})", _deviceId, _stream->name(),
                       utf8_to_wstring(_stream->failedStep()), error);
        stopForReopen();
        return;
    }

    _playedSampleCount += static_cast<int64_t>(_blockFrames);
    // At the device event, one block is still ahead of the submitted samples.
    {
        ZoneScopedN("latency calculation");
        const double latency = _blockFrames + (_lastPlayedTime - hostTime) * _sampleRate;
        _latencySum += latency;
        _latencyMax = std::max(_latencyMax, latency);
        ++_latencyCount;
        {
            ZoneScopedN("Trace");
            mainlog->trace(L"{} {}: submitted frames={} total={} latency={:.2f} frames",
                    _deviceId, _stream->name(), _blockFrames, playedSampleCount(), latency);
        }
    }
}

std::optional<AudioOutput::LatencyStats> DirectOutput::takeLatencyStats() {
    if (!_latencyCount) return std::nullopt;
    LatencyStats result{_latencySum / _latencyCount, _latencyMax};
    _latencySum = _latencyMax = 0;
    _latencyCount = 0;
    return result;
}

bool DirectOutput::hostClockTick() {
    if (!_started) return false;
    _lastPlayedTime = accurateTime();
    _writePending = true;
    return true;
}
