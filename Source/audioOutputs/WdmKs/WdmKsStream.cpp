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

#include "WdmKsStream.h"
#include "KsFilter.h"
#include "KsStreamingStream.h"
#include "WaveRTStream.h"
#include <Audioclient.h>

#include "audioOutputs/Wasapi/createOutputIAudioClient.h"
#include "utils/AppException.h"
#include "devices/AudioDevices.h"
#include "logging/logger.h"
#include "utils/utf8convert.h"

namespace {
    // Opening the device in WASAPI exclusive mode makes the audio engine close
    // its pin, which stays free once the client is released. Some drivers refuse
    // short periods, so the minimum is followed by 20ms and 50ms.
    void preemptAudioEngine(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefSnapshot &pref,
                            int sampleRate) {
        const REFERENCE_TIME periods[] = {0, 200000, 500000};
        for (auto period: periods) {
            std::shared_ptr<IAudioClient> client;
            if (FindOutputStreamFormat(pDevice, pref, sampleRate, WASAPIMode::Exclusive, nullptr, &client, period)) {
                return;
            }
        }
        mainlog->warn(L"{} WDM-KS: cannot open the device in WASAPI exclusive mode to preempt the audio engine",
                      getDeviceId(pDevice));
    }
}

std::unique_ptr<RenderDeviceStream> openWdmKsStream(const std::shared_ptr<IMMDevice> &pDevice, const UserPrefSnapshot &pref,
                                            int sampleRate, size_t blockFrames, KsTransport transport) {
    auto deviceId = getDeviceId(pDevice);

    // The format WASAPI exclusive mode would use, which the driver supports.
    WAVEFORMATEXTENSIBLE waveFormat;
    if (!FindExclusiveFormat(pDevice, pref->channelCount, sampleRate, &waveFormat)) {
        throw AppException("WDM-KS: no exclusive stream format");
    }

    std::vector<std::wstring> filters;
    auto pins = findRenderPins(pDevice.get(), &filters);
    for (auto &filter: filters) mainlog->debug(L"{} WDM-KS: filter {}", deviceId, filter);
    if (pins.empty()) {
        mainlog->error(L"{} WDM-KS: no streaming render pin", deviceId);
        throw AppException("WDM-KS: no render pin");
    }

    // Pins come in filter order, which puts the host pin before offload pins,
    // so a busy pin is preempted rather than skipped.
    bool looped = transport == KsTransport::WaveRT;
    for (auto &pin: pins) {
        if (looped ? !pin.loopedStreaming : !pin.standardStreaming) continue;
        std::unique_ptr<KsRenderDeviceStream> stream;
        if (looped) stream = std::make_unique<WaveRTStream>();
        else stream = std::make_unique<KsStreamingStream>();
        constexpr int maxAttempts = 5;
        int attempt = 1;
        DWORD error = stream->open(pin.filterPath, pin.pinId, waveFormat, blockFrames);
        while (error == ERROR_NO_SYSTEM_RESOURCES && attempt < maxAttempts) {
            if (attempt == 1) {
                mainlog->info(L"{} WDM-KS: pin {} busy, preempting the audio engine", deviceId, pin.pinId);
                preemptAudioEngine(pDevice, pref, sampleRate);
            } else {
                // Give the driver time to release the pin without preempting again.
                Sleep(20);
            }
            ++attempt;
            mainlog->debug(L"{} WDM-KS: opening pin {} through {}, attempt {}/{}",
                           deviceId, pin.pinId, stream->name(), attempt, maxAttempts);
            error = stream->open(pin.filterPath, pin.pinId, waveFormat, blockFrames);
        }
        if (error != ERROR_SUCCESS) {
            mainlog->warn(L"{} WDM-KS: cannot open pin {} through {} after {} attempt(s): {} failed ({})",
                          deviceId, pin.pinId, stream->name(), attempt, utf8_to_wstring(stream->failedStep()), error);
            continue;
        }

        mainlog->info(L"{} WDM-KS: opened pin {} \"{}\" on {} through {}, blocks of {} frames (attempt {})",
                      deviceId, pin.pinId, pin.name, pin.filterPath, stream->name(), stream->blockFrames(), attempt);
        if (stream->blockFrames() != blockFrames) {
            stream->close();
            throw AppException(fmt::format("WDM-KS: the driver made the blocks {} frames, not {}",
                                           stream->blockFrames(), blockFrames));
        }
        return stream;
    }
    throw AppException(looped ? "WDM-KS: cannot open a render pin through WaveRT"
                              : "WDM-KS: cannot open a render pin through KS streaming");
}
