// Copyright (C) 2023 Hyunwoo Park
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



#pragma once

#ifndef QASIO_IMPL_H
#define QASIO_IMPL_H

#include <Windows.h>
#include <thread>
#include <mutex>
#include <atomic>
#include "utils/AppException.h"
#include "utils/raiiUtils.h"
#include "audioOutputs/AudioOutput.h"

#include "asiosys.h"
#include "asio.h"
#include "devices/AudioDevices.h"
#include "logging/logger.h"


struct PreparedState;

class RunningState;

class QASIOImpl {
public:
    explicit QASIOImpl(void *sysRef);

    ~QASIOImpl();

    ASIOError getChannels(long *numInputChannels, long *numOutputChannels);

    ASIOError getLatencies(long *inputLatency, long *outputLatency);

    ASIOError canSampleRate(ASIOSampleRate sampleRate);

    ASIOError getSampleRate(ASIOSampleRate *sampleRate);

    ASIOError setSampleRate(ASIOSampleRate sampleRate);

    ASIOError getSamplePosition(ASIOSamples *sPos, ASIOTimeStamp *tStamp);

    ASIOError getChannelInfo(ASIOChannelInfo *info);

    ASIOError createBuffers(ASIOBufferInfo *bufferInfos, long numChannels,
                            long bufferSize, ASIOCallbacks *callbacks);

    ASIOError start();

    ASIOError stop();

    ASIOError disposeBuffers();

    ASIOError outputReady();

    /** @return false if the stream isn't running */
    bool openSettings();

private:
    // In frames.
    long predictOutputLatency() const;

    // First, so it outlives everything that logs from audio threads.
    BackgroundLogging _backgroundLogging;
    ComInitializer _comInitializer;
    // Fixed for the driver's lifetime. Other settings are read when needed.
    int _channelCount = 2;
    MainOutputDevice _mainDevice{getDeviceId(getDefaultOutputDevice())};
    int _sampleRate = 48000;
    int _bufferSize = 1024;
    long _predictedOutputLatency = 0;
    // Keeps _preparedState alive during outputReady() and openSettings()
    // while createBuffers() or disposeBuffers() may replace or destroy it.
    std::mutex _bufferLock;
    std::unique_ptr<PreparedState> _preparedState;
};

#endif //QASIO_IMPL_H
