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

#include "catch.hpp"
#include "audioOutputs/Direct/DirectOutput.h"
#include "audioOutputs/WdmKs/WaveRTStream.h"
#include "logging/logger.h"
#include "utils/accurateTime.h"

namespace {
    class TestRenderStream : public RenderDeviceStream {
    public:
        TestRenderStream() {
            wave.Format.nBlockAlign = 4;
            wave.Format.wBitsPerSample = 32;
        }
        DWORD start() override { return ERROR_SUCCESS; }
        DWORD startError() const override { return lateStartError; }
        void close() override {}
        const WAVEFORMATEXTENSIBLE &format() const override { return wave; }
        size_t blockFrames() const override { return 4; }
        size_t deviceBufferFrames() const override { return 12; }
        HANDLE playedEvent() const override { return nullptr; }
        DWORD beginWrite(uint8_t *&data, double eventTime) override {
            lastEvent = eventTime;
            ++begun;
            if (failBegin) return ERROR_TIMEOUT;
            data = wave.Format.wBitsPerSample == 16 ? reinterpret_cast<uint8_t *>(samples16)
                                                   : reinterpret_cast<uint8_t *>(samples);
            return ERROR_SUCCESS;
        }
        DWORD endWrite() override {
            ++ended;
            return failEnd ? ERROR_WRITE_FAULT : ERROR_SUCCESS;
        }
        const wchar_t *name() const override { return L"test"; }
        const char *failedStep() const override { return "write"; }

        WAVEFORMATEXTENSIBLE wave{};
        int32_t samples[8]{};
        int16_t samples16[8]{};
        double lastEvent = 0;
        int begun = 0, ended = 0;
        bool failBegin = false, failEnd = false;
        DWORD lateStartError = ERROR_SUCCESS;
    };
}

TEST_CASE("WaveRT tracks notification phase in block periods", "[directoutput][wavert]") {
    constexpr double period = 64.0 / 48000;
    WaveRTClock clock;
    double now = 42.0;
    auto tick = [&](double periods = 1.0) {
        now += periods * period;
        return clock.observe(now, period);
    };
    for (int i = 0; i < 16; ++i) REQUIRE(tick() == 0);

    SECTION("A delayed wakeup catches up without changing halves") {
        REQUIRE(tick(1.9) == 0);
        REQUIRE(tick(0.1) == 0);
        for (int i = 0; i < 16; ++i) REQUIRE(tick() == 0);
    }
    SECTION("Each missing notification causes exactly one correction") {
        for (int gap = 0; gap < 2; ++gap) {
            REQUIRE(tick(2) == 0);
            REQUIRE(tick() == 1);
            for (int i = 0; i < 32; ++i) REQUIRE(tick() == 0);
        }
    }
    SECTION("An even or odd multi-block gap is accounted for in one step") {
        for (int missed : {2, 3, 8, 21}) {
            REQUIRE(tick(missed + 1) == missed);
            REQUIRE(tick() == 0);
        }
    }
    SECTION("Slow drift and millisecond wakeup jitter do not accumulate") {
        int corrections = 0;
        for (int i = 0; i < 30000; ++i) {
            const double interval = i % 3 == 0 ? 0.002 : 0.001;
            now += interval * 1.0001;
            if (clock.observe(now, period)) ++corrections;
        }
        REQUIRE(corrections == 0);
    }
    SECTION("Restarting discards both warmup and accumulated error") {
        REQUIRE(tick(2) == 0);
        clock = {};
        REQUIRE(tick(1000) == 0);
        for (int i = 0; i < 32; ++i) REQUIRE(tick() == 0);
    }
}

TEST_CASE("DirectOutput interleaves stereo into the device buffer", "[directoutput]") {
    auto stream = std::make_unique<TestRenderStream>();
    auto &device = *stream;
    DirectOutput output(L"test", std::move(stream), 2, 48000);
    device.wave.Format.nChannels = 2;
    SECTION("32-bit PCM") {
        device.wave.Format.nBlockAlign = 8;
        REQUIRE(output.startHostClock());
        REQUIRE(output.hostClockTick());
        output.pushSamples({{1, 2, 3, 4}, {5, 6, 7, 8}}, accurateTime());
        REQUIRE(std::vector<int32_t>(device.samples, device.samples + 8) ==
                std::vector<int32_t>{1, 5, 2, 6, 3, 7, 4, 8});
    }
    SECTION("16-bit PCM") {
        device.wave.Format.wBitsPerSample = 16;
        REQUIRE(output.startHostClock());
        REQUIRE(output.hostClockTick());
        output.pushSamples({{65537, 0, -1, 65535}, {-65536, 131072, 0, 1}}, accurateTime());
        REQUIRE(std::vector<int16_t>(device.samples16, device.samples16 + 8) ==
                std::vector<int16_t>{1, -1, 0, 2, -1, 0, 0, 0});
    }
}

TEST_CASE("DirectOutput stays off when the start fails after returning", "[directoutput]") {
    if (!mainlog) mainlog = std::make_unique<spdlog::logger>("test");
    auto stream = std::make_unique<TestRenderStream>();
    auto &device = *stream;
    DirectOutput output(L"test", std::move(stream), 1, 48000);
    REQUIRE(output.startHostClock());
    REQUIRE(output.startHostClock());
    REQUIRE(output.started());

    device.lateStartError = ERROR_GEN_FAILURE;
    REQUIRE_FALSE(output.startHostClock());
    REQUIRE_FALSE(output.started());
    REQUIRE_FALSE(output.needsReopen());
    // The failure is reported only once.
    REQUIRE(output.startHostClock());
}

TEST_CASE("DirectOutput writes one block per device event", "[directoutput]") {
    if (!mainlog) mainlog = std::make_unique<spdlog::logger>("test");
    auto stream = std::make_unique<TestRenderStream>();
    auto &device = *stream;
    DirectOutput output(L"test", std::move(stream), 1, 48000);
    REQUIRE(output.startHostClock());
    REQUIRE(output.deviceBufferFrames() == 12);
    output.pushSamples({{1, 2, 3, 4}}, accurateTime());
    REQUIRE(device.begun == 0);
    REQUIRE(output.hostClockTick());

    SECTION("The device owns the write destination") {
        output.pushSamples({{5, 6, 7, 8}}, accurateTime());
        output.pushSamples({{1, 2, 3, 4}}, accurateTime());
        REQUIRE(device.begun == 1);
        REQUIRE(device.ended == 1);
        REQUIRE(device.samples[0] == 5);
        REQUIRE(device.samples[3] == 8);
        REQUIRE_FALSE(output.needsReopen());
    }
    SECTION("Latency includes one queued block and resets after sampling") {
        REQUIRE_FALSE(output.takeLatencyStats());
        const double hostTime = accurateTime() - 0.01;
        output.pushSamples({{1, 2, 3, 4}}, hostTime);
        const double first = 4 + (device.lastEvent - hostTime) * 48000;
        REQUIRE(output.hostClockTick());
        output.pushSamples({{1, 2, 3, 4}}, hostTime - 0.01);
        const double second = 4 + (device.lastEvent - (hostTime - 0.01)) * 48000;
        auto stats = output.takeLatencyStats();
        REQUIRE(stats);
        REQUIRE(stats->mean == Approx((first + second) / 2));
        REQUIRE(stats->max == Approx(second));
        REQUIRE_FALSE(output.takeLatencyStats());
        REQUIRE(output.playedSampleCount() == 8);
    }
    SECTION("An acquisition failure does not submit a block") {
        device.failBegin = true;
        output.pushSamples({{1, 2, 3, 4}}, accurateTime());
        REQUIRE(device.ended == 0);
        REQUIRE(output.needsReopen());
    }
    SECTION("A submission failure requests a reopen") {
        device.failEnd = true;
        output.pushSamples({{1, 2, 3, 4}}, accurateTime());
        REQUIRE_FALSE(output.takeLatencyStats());
        REQUIRE(output.playedSampleCount() == 0);
        REQUIRE(device.ended == 1);
        REQUIRE(output.needsReopen());
    }
}
