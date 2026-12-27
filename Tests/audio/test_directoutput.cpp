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
#include <cmath>
#include <utility>
#include <vector>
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

    // Callback intervals in microseconds, logged while playing a game through
    // Intel SST + Realtek with 64 frame blocks at 48kHz.
    const std::vector<int> recordedStart{
            99, 579, 1027, 987, 1975, 997, 998, 1981, 1043, 977, 1982, 1006, 990, 1999, 998, 1008,
            2006, 1000, 988, 2019, 985, 1014, 2004};
    const std::vector<int> recordedMiss1{
            2061, 967, 1016, 2049, 931, 983, 2006, 1011, 1006, 2006, 998, 993, 1992, 1023, 1005,
            1983, 987, 1002, 1974, 1835, 200, 2001, 2333, 1669, 977, 1075, 1927, 1018, 967, 2080,
            956, 1009, 1960, 1014, 1015, 1983, 1053, 1003, 1947, 1010, 992, 2010, 1029, 978, 1994,
            996, 996};
    const std::vector<int> recordedMiss2{
            2015, 1061, 909, 2023, 1050, 967, 2038, 929, 1011, 2010, 1002, 978, 2012, 981, 1064,
            1963, 995, 976, 2018, 985, 1018, 2717, 1450, 1833, 992, 997, 2029, 991, 997, 2110, 864,
            1021, 1976, 1026, 1030, 1959, 1001, 996, 1992, 999, 1004, 2009, 1013, 1048, 1947, 1105,
            874};
    const std::vector<int> recordedMiss3{
            1004, 1989, 993, 1006, 2008, 968, 1001, 2040, 982, 1004, 2031, 961, 990, 2016, 981,
            1025, 2019, 966, 1000, 2012, 990, 988, 2888, 1606, 1538, 983, 994, 2004, 1010, 990,
            2034, 976, 982, 2035, 969, 1028, 1981, 1016, 971, 2031, 951, 1013, 2027, 1006, 959,
            2032, 990};
    const std::vector<int> recordedReopen{
            1626, 799, 1483, 1287, 2041, 1320, 786, 1110, 1228, 1766, 1205, 1455, 1019, 1603, 1195,
            1111, 1502, 1743, 1250, 1009, 1494, 992, 1684, 1585, 950, 1010, 1388, 1753, 891, 1461,
            8487, 1001, 1003, 2029, 965, 982, 2010, 986, 999, 1997, 994, 1007, 2012, 992, 1013,
            2035, 954, 995, 2015, 1006, 984, 2005, 1014, 990, 2006};

    /** Corrections as {callback index, blocks}. */
    std::vector<std::pair<size_t, int64_t>> replay(const std::vector<int> &intervals) {
        constexpr double period = 64.0 / 48000;
        std::vector<std::pair<size_t, int64_t>> corrections;
        WaveRTClock clock;
        double now = 42.0;
        clock.observe(now, period);
        for (size_t i = 0; i < intervals.size(); ++i) {
            now += intervals[i] * 1e-6;
            if (auto correction = clock.observe(now, period)) corrections.emplace_back(i + 1, correction);
        }
        return corrections;
    }
}

TEST_CASE("WaveRT corrects the notifications missed in a recorded game", "[directoutput][wavert]") {
    using Corrections = std::vector<std::pair<size_t, int64_t>>;
    REQUIRE(replay(recordedStart).empty());
    REQUIRE(replay(recordedMiss1) == Corrections{{23, 1}});
    REQUIRE(replay(recordedMiss2) == Corrections{{23, 1}});
    REQUIRE(replay(recordedMiss3) == Corrections{{24, 1}});
    REQUIRE(replay(recordedReopen) == Corrections{{31, 5}});
}

TEST_CASE("WaveRT recovers from a late handler right after the start", "[directoutput][wavert]") {
    constexpr double period = 64.0 / 48000;
    // The driver signals on 1ms ticks.
    auto signalTime = [&](int event) { return std::ceil(event * period * 1000 - 1e-6) / 1000; };
    for (int first = 0; first < 3; ++first) {
        for (int lateEvent = 1; lateEvent < 16; ++lateEvent) {
            for (int tenths = 0; tenths <= 40; ++tenths) {
                WaveRTClock clock;
                int half = 0, wrongAtEnd = 0;
                for (int event = 0; event < 200; ++event) {
                    double now = signalTime(first + event);
                    if (event == lateEvent) {
                        now += tenths * 0.1 * period;
                        // Signals that came in the meantime merge into one.
                        while (signalTime(first + event + 1) <= now) ++event;
                    }
                    if (clock.observe(now, period) % 2) half ^= 1;
                    if (event >= 150 && half != event % 2) ++wrongAtEnd;
                    half ^= 1;
                }
                CAPTURE(first, lateEvent, tenths);
                REQUIRE(wrongAtEnd == 0);
            }
        }
    }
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
    SECTION("Restarting discards the schedule and accumulated error") {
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
