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

#ifndef TRGKASIO_RENDERDEVICESTREAM_H
#define TRGKASIO_RENDERDEVICESTREAM_H

#include <Windows.h>
#include <mmreg.h>
#include <cstdint>

/** Event-driven device output. Each event allows one block to be written. */
class RenderDeviceStream {
public:
    virtual ~RenderDeviceStream() = default;

    virtual DWORD start() = 0;

    /** Error from a start that was still going on when start() returned. */
    virtual DWORD startError() const { return ERROR_SUCCESS; }

    virtual void close() = 0;

    virtual const WAVEFORMATEXTENSIBLE &format() const = 0;

    /** Frames per write and total device buffer size, respectively. */
    virtual size_t blockFrames() const = 0;
    virtual size_t deviceBufferFrames() const = 0;

    /** Wait for this event before writing the next block. */
    virtual HANDLE playedEvent() const = 0;

    /** Pass the event timestamp in seconds. On success, fill exactly one block in data and call endWrite() once. */
    virtual DWORD beginWrite(uint8_t *&data, double eventTime) = 0;
    virtual DWORD endWrite() = 0;

    /** For logs and the tray tooltip. */
    virtual const wchar_t *name() const = 0;

    virtual const char *failedStep() const = 0;
};

#endif //TRGKASIO_RENDERDEVICESTREAM_H
