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

#include "OutputRing.h"
#include "interleave.h"
#include <algorithm>
#include <cassert>

OutputRing::OutputRing(int channelCount, size_t capacity)
        : _channelCount(channelCount) {
    for (int i = 0; i < channelCount; i++) {
        _ringBufferList.emplace_back(capacity);
    }
}

bool OutputRing::push(const std::vector<std::vector<int32_t>> &buffer) {
    auto inputSize = buffer[0].size();
    std::lock_guard guard(_mutex);
    if (_ringBufferList[0].size() + inputSize > _ringBufferList[0].capacity()) {
        return false;
    }
    for (int ch = 0; ch < _channelCount; ch++) {
        auto res = _ringBufferList[ch].push(buffer[ch].data(), inputSize);
        assert(res);
    }
    return true;
}

bool OutputRing::take(const Destination &destination, int sampleBytes) {
    std::lock_guard guard(_mutex);
    const size_t frames = destination.frames;
    auto buffered = _ringBufferList[0].size();
    _bufferedBeforeLoadMin = std::min(_bufferedBeforeLoadMin, buffered);
    _bufferedBeforeLoadSum += buffered;
    _bufferedBeforeLoadCount++;
    if (buffered < frames) return false;

    _takeBuffer.resize(frames);
    for (int ch = 0; ch < _channelCount; ch++) {
        _ringBufferList[ch].get(_takeBuffer.data(), frames);
        interleaveChannel(destination.data, sampleBytes, ch, _channelCount, _takeBuffer);
    }
    return true;
}

std::optional<OutputRing::BufferedBeforeLoad> OutputRing::takeBufferedBeforeLoad() {
    std::lock_guard guard(_mutex);
    if (_bufferedBeforeLoadCount == 0)
        return std::nullopt;
    BufferedBeforeLoad result{
            _bufferedBeforeLoadMin,
            (double) _bufferedBeforeLoadSum / _bufferedBeforeLoadCount};
    _bufferedBeforeLoadMin = SIZE_MAX;
    _bufferedBeforeLoadSum = 0;
    _bufferedBeforeLoadCount = 0;
    return result;
}
