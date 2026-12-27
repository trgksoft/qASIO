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
        void close() override {}
        const WAVEFORMATEXTENSIBLE &format() const override { return wave; }
        size_t blockFrames() const override { return 4; }
        size_t deviceBufferFrames() const override { return 12; }
        HANDLE playedEvent() const override { return nullptr; }
        DWORD beginWrite(uint8_t *&data, double) override {
            ++begun;
            if (failBegin) return ERROR_TIMEOUT;
            data = reinterpret_cast<uint8_t *>(samples);
            return ERROR_SUCCESS;
        }
        DWORD endWrite() override {
            ++ended;
            return failEnd ? ERROR_WRITE_FAULT : ERROR_SUCCESS;
        }
        const wchar_t *name() const override { return L"test"; }
        const char *failedStep() const override { return "write"; }

        WAVEFORMATEXTENSIBLE wave{};
        int32_t samples[4]{};
        int begun = 0, ended = 0;
        bool failBegin = false, failEnd = false;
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
    SECTION("An acquisition failure does not submit a block") {
        device.failBegin = true;
        output.pushSamples({{1, 2, 3, 4}}, accurateTime());
        REQUIRE(device.ended == 0);
        REQUIRE(output.needsReopen());
    }
    SECTION("A submission failure requests a reopen") {
        device.failEnd = true;
        output.pushSamples({{1, 2, 3, 4}}, accurateTime());
        REQUIRE(device.ended == 1);
        REQUIRE(output.needsReopen());
    }
}
