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

#ifndef TRGKASIO_WAVERTSTREAM_H
#define TRGKASIO_WAVERTSTREAM_H

#include <atomic>
#include <thread>
#include "KsRenderDeviceStream.h"
#include "WaveRTPin.h"

/** Estimate whole periods lost when WaveRT notifications coalesce. */
class WaveRTClock {
public:
    // Signed correction to the normal one-block advance.
    int64_t observe(double eventTime, double period);

    /** How late the last event was in blocks, before any correction. */
    double error() const { return _error; }

private:
    double _expectedTime = 0;
    double _error = 0;
    double _phaseError = 0;
    unsigned _events = 0;
    bool _corrected = false;
};

/**
 * The halves of a WaveRT cyclic buffer, which the driver signals through one
 * event at its middle and its end.
 */
class WaveRTStream : public KsRenderDeviceStream {
public:
    ~WaveRTStream() override { close(); }
    DWORD open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
               size_t blockFrames) override;
    /**
     * Returns before the pin runs. The driver can signal the first half before
     * the state change returns, so the caller must be free to wait for it.
     */
    DWORD start() override;
    DWORD startError() const override { return _runError; }
    void close() override;
    const WAVEFORMATEXTENSIBLE &format() const override { return _format; }
    size_t blockFrames() const override { return _blockFrames; }
    size_t deviceBufferFrames() const override { return 2 * _blockFrames; }
    HANDLE playedEvent() const override { return _pin.notificationEvent(); }
    DWORD beginWrite(uint8_t *&data, double eventTime) override;
    DWORD endWrite() override;
    const wchar_t *name() const override { return L"WaveRT"; }
    const char *failedStep() const override { return _failedStep ? _failedStep : _pin.failedStep(); }

private:
    WaveRTPin _pin;
    std::thread _runThread;
    std::atomic<DWORD> _runError = ERROR_SUCCESS;
    int _next = 0;
    WaveRTClock _clock;
    WAVEFORMATEXTENSIBLE _format{};
    size_t _frameBytes = 0;
    size_t _blockFrames = 0;
    const char *_failedStep = nullptr;
};

#endif //TRGKASIO_WAVERTSTREAM_H
