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

#ifndef TRGKASIO_OUTPUTRING_H
#define TRGKASIO_OUTPUTRING_H

#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

#include "utils/RingBuffer.h"

/**
 * The ring buffer between the poll thread, which pushes the host's blocks,
 * and an output's device thread, which takes frames as the device needs
 * them.
 * Thread-safe.
 */
class OutputRing {
public:
    OutputRing(int channelCount, size_t capacity);

    /**
     * Appends one block. Every channel must have the same length.
     * @return false if the ring would overflow, in which case nothing is pushed
     */
    bool push(const std::vector<std::vector<int32_t>> &buffer);

    /** Where taken frames go: interleaved samples of sampleBytes (2 or 4) each. */
    struct Destination {
        uint8_t *data;
        size_t frames;
    };

    /** Takes all requested frames or leaves the ring untouched. */
    bool take(const Destination &destination, int sampleBytes);

    struct BufferedBeforeLoad {
        size_t min;
        double mean;
    };

    /**
     * Ring buffer fill seen right before each take() since the
     * previous call. Returns std::nullopt if take() was not called.
     */
    std::optional<BufferedBeforeLoad> takeBufferedBeforeLoad();

    // Unlocked reads for trace logging.
    size_t traceReadPos() const { return _ringBufferList[0].readPos(); }
    size_t traceWritePos() const { return _ringBufferList[0].writePos(); }
    size_t capacity() const { return _ringBufferList[0].capacity(); }

private:
    const int _channelCount;
    std::mutex _mutex;
    // Everything below is guarded by _mutex.
    std::vector<RingBuffer<int32_t>> _ringBufferList;
    size_t _bufferedBeforeLoadMin = SIZE_MAX;
    uint64_t _bufferedBeforeLoadSum = 0;
    size_t _bufferedBeforeLoadCount = 0;
    std::vector<int32_t> _takeBuffer;
};

#endif //TRGKASIO_OUTPUTRING_H
