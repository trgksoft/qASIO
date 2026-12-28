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

#include "OutputLatency.h"
#include "audioOutputs/AudioOutput.h"
#include <algorithm>
#include <spdlog/logger.h>

OutputLatency::OutputLatency(double sampleRate, spdlog::logger &log, double start)
        : _msPerFrame(1000.0 / sampleRate), _log(log),
          _sampleInterval(1, start), _logInterval(10, start) {}

void OutputLatency::reset(int64_t currentFrame) {
    _baseFrame = currentFrame;
    _mean.reset();
    _maxSinceLog = 0;
}

std::optional<double> OutputLatency::update(AudioOutput *output, double now) {
    std::optional<double> freshMean;
    if (_sampleInterval.due(now) && output) {
        if (auto stats = output->takeLatencyStats()) {
            _mean = stats->mean;
            _maxSinceLog = std::max(_maxSinceLog, stats->max);
            freshMean = _mean;
        }
    }

    if (_logInterval.due(now) && output) {
        if (_mean) {
            _log.debug(L"{} [OutputLatency] Main output latency from the host's buffer, excluding hardware: "
                       L"mean {:.2f}ms ({:.0f} frames), max {:.2f}ms since the last report",
                       output->deviceId(), *_mean * _msPerFrame, *_mean, _maxSinceLog * _msPerFrame);
        }
        _maxSinceLog = 0;
    }
    return freshMean;
}

void OutputLatency::logBufferLatency(const AudioOutput &output, int64_t currentFrame) const {
    const auto frames = currentFrame - _baseFrame - output.playedSampleCount();
    _log.trace(L"{} [OutputLatency] IO buffer latency: {} frames", output.deviceId(), frames);
}
