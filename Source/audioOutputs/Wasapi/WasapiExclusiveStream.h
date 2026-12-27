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

#ifndef TRGKASIO_WASAPIEXCLUSIVESTREAM_H
#define TRGKASIO_WASAPIEXCLUSIVESTREAM_H

#include <memory>
#include <mmdeviceapi.h>
#include <Audioclient.h>
#include "audioOutputs/Direct/RenderDeviceStream.h"
#include "pref/UserPref.h"

/** WASAPI hands out one writable period per event. */
class WasapiExclusiveStream : public RenderDeviceStream {
public:
    /**
     * Opens the device with a period of exactly `blockFrames`.
     * @throws AppException if the device can't take that period, or can't be opened in exclusive mode
     */
    static std::unique_ptr<RenderDeviceStream> open(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefSnapshot &pref,
                                            int sampleRate, size_t blockFrames);

    ~WasapiExclusiveStream() override;

    DWORD start() override;
    void close() override;
    const WAVEFORMATEXTENSIBLE &format() const override { return _format; }
    size_t blockFrames() const override { return _blockFrames; }
    size_t deviceBufferFrames() const override { return _blockFrames; }
    HANDLE playedEvent() const override { return _event; }
    DWORD beginWrite(uint8_t *&data, double eventTime) override;
    DWORD endWrite() override;
    const wchar_t *name() const override { return L"WASAPI exclusive"; }
    const char *failedStep() const override { return _failedStep; }

private:
    WasapiExclusiveStream() = default;

    DWORD fail(const char *step, HRESULT hr);

    std::shared_ptr<IAudioClient> _client;
    std::shared_ptr<IAudioRenderClient> _render;
    HANDLE _event = nullptr;
    WAVEFORMATEXTENSIBLE _format{};
    size_t _blockFrames = 0;
    bool _running = false;
    const char *_failedStep = "";
};

#endif //TRGKASIO_WASAPIEXCLUSIVESTREAM_H
