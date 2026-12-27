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

#ifndef TRGKASIO_KSSTREAMINGSTREAM_H
#define TRGKASIO_KSSTREAMINGSTREAM_H

#include "KsRenderDeviceStream.h"

/**
 * Standard kernel streaming: two packets written with
 * IOCTL_KS_WRITE_STREAM, each signaling its own event once the driver is done
 * with it. For drivers without WaveRT, such as the USB Audio 1.0 class driver.
 */
class KsStreamingStream : public KsRenderDeviceStream {
public:
    KsStreamingStream() = default;
    KsStreamingStream(const KsStreamingStream &) = delete;
    KsStreamingStream &operator=(const KsStreamingStream &) = delete;
    ~KsStreamingStream() override;

    DWORD open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
               size_t blockFrames) override;
    DWORD start() override;
    void close() override;
    const WAVEFORMATEXTENSIBLE &format() const override { return _format; }
    size_t blockFrames() const override { return _blockFrames; }
    size_t deviceBufferFrames() const override { return 2 * _blockFrames; }
    HANDLE playedEvent() const override { return _packets[_next].overlapped.hEvent; }
    DWORD beginWrite(uint8_t *&data, double eventTime) override;
    DWORD endWrite() override;
    const wchar_t *name() const override { return L"KS streaming"; }
    const char *failedStep() const override { return _failedStep; }

private:
    DWORD fail(const char *step, DWORD error);

    struct Packet {
        KSSTREAM_HEADER header{};
        OVERLAPPED overlapped{};
        uint8_t *data = nullptr;
        bool pending = false;
    };

    HANDLE _filter = INVALID_HANDLE_VALUE;
    HANDLE _pin = nullptr;
    KSSTATE _state = KSSTATE_STOP;
    WAVEFORMATEXTENSIBLE _format{};
    Packet _packets[2];
    int _next = 0;
    size_t _blockFrames = 0;
    size_t _blockBytes = 0;
    const char *_failedStep = "";
};

#endif //TRGKASIO_KSSTREAMINGSTREAM_H
