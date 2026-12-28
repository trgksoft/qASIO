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

#ifndef TRGKASIO_DIRECTOUTPUT_H
#define TRGKASIO_DIRECTOUTPUT_H

#include "RenderDeviceStream.h"
#include <atomic>
#include <memory>
#include <optional>
#include <string>

#include "audioOutputs/AudioOutput.h"

/** Device events drive the host. Each callback supplies one render block. */
class DirectOutput : public AudioOutput {
public:
    /**
     * Takes a stopped stream with one ASIO buffer per write.
     * @param deviceId for logs
     */
    DirectOutput(std::wstring deviceId, std::unique_ptr<RenderDeviceStream> stream, int channelCount, int sampleRate);

    ~DirectOutput() override;

    void pushSamples(const std::vector<std::vector<int32_t>> &buffer, double hostTime) override;

    bool started() override { return _started; }

    const wchar_t *deviceId() const override { return _deviceId.c_str(); }

    const wchar_t *backendName() const override { return _stream->name(); }

    size_t deviceBufferFrames() const override { return _stream->deviceBufferFrames(); }

    int64_t playedSampleCount() const override { return _playedSampleCount; }

    std::optional<LatencyStats> takeLatencyStats() override;

    HANDLE hostClockEvent() override { return _started ? _stream->playedEvent() : nullptr; }

    bool startHostClock() override;

    bool hostClockTick() override;

    bool needsReopen() const override { return _reopenRequested; }

private:
    // Reopening wouldn't help a stream that doesn't start, so it stays off.
    bool startFailed(DWORD error);
    // Stops and asks to be reopened.
    void stopForReopen();
    DWORD writeBlock(const std::vector<std::vector<int32_t>> &buffer);

    const std::wstring _deviceId;
    std::unique_ptr<RenderDeviceStream> _stream;
    const size_t _blockFrames;

    // Used by the poll thread, which handles the events.
    bool _writePending = false;
    double _lastPlayedTime = 0;
    bool _startCalled = false;

    double _latencySum = 0;
    double _latencyMax = 0;
    size_t _latencyCount = 0;

    std::atomic<int64_t> _playedSampleCount = 0;
    std::atomic<bool> _started = false;
    std::atomic<bool> _reopenRequested = false;
};

#endif //TRGKASIO_DIRECTOUTPUT_H
