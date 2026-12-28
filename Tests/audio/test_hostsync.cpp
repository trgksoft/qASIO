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
#include "logging/logger.h"
#include "stream/HostSync.h"
#include "utils/AutoResetEvent.h"
#include <spdlog/sinks/ostream_sink.h>
#include <sstream>

#include <atomic>
#include <chrono>
#include <thread>

using namespace std::chrono_literals;

TEST_CASE("HostSync traces duplicate outputReady signals and the wait result", "[HostSync]") {
    AutoResetEvent wakeEvent;
    HostSync sync(wakeEvent);
    std::ostringstream messages;
    auto logger = std::make_unique<spdlog::logger>("test", std::make_shared<spdlog::sinks::ostream_sink_mt>(messages));
    logger->set_level(spdlog::level::trace);
    mainlog.swap(logger);
    sync.clearOutputReady(64);
    sync.signalOutputReady();
    sync.signalOutputReady();
    sync.waitOutputReady();
    sync.clearOutputReady(128);
    sync.signalStop();
    sync.waitOutputReady();
    mainlog.swap(logger);

    const auto log = messages.str();
    auto first = log.find("outputReady signalled switchFrame=64 alreadyReady=false");
    auto duplicate = log.find("outputReady signalled switchFrame=64 alreadyReady=true");
    auto wait = log.find("waitOutputReady begin");
    auto ready = log.find("waitOutputReady end switchFrame=64 reason=ready elapsed=");
    auto stop = log.find("waitOutputReady end switchFrame=128 reason=stop elapsed=");
    REQUIRE(first < duplicate);
    REQUIRE(duplicate < wait);
    REQUIRE(wait < ready);
    REQUIRE(ready < stop);
    REQUIRE(stop != std::string::npos);
}

TEST_CASE("HostSync keeps outputReady until it is cleared", "[HostSync]") {
    AutoResetEvent wakeEvent;
    HostSync sync(wakeEvent);
    // Nothing to wait for before the first bufferSwitch.
    REQUIRE(sync.waitOutputReady());
    REQUIRE(sync.waitOutputReady());

    // Hosts may signal from inside bufferSwitch.
    sync.clearOutputReady();
    sync.signalOutputReady();
    REQUIRE(sync.waitOutputReady());
    REQUIRE(sync.waitOutputReady());
}

TEST_CASE("HostSync blocks until outputReady or stop", "[HostSync]") {
    AutoResetEvent wakeEvent;
    HostSync sync(wakeEvent);
    sync.clearOutputReady();

    std::atomic<bool> returned = false;
    bool ready = false;
    std::thread waiter([&] {
        ready = sync.waitOutputReady();
        returned = true;
    });
    std::this_thread::sleep_for(20ms);
    const bool returnedEarly = returned;

    SECTION("outputReady") {
        sync.signalOutputReady();
        waiter.join();
        REQUIRE_FALSE(returnedEarly);
        REQUIRE(ready);
        REQUIRE_FALSE(sync.stopRequested());
    }

    SECTION("stop") {
        sync.signalStop();
        waiter.join();
        REQUIRE_FALSE(returnedEarly);
        REQUIRE_FALSE(ready);
        REQUIRE(sync.stopRequested());
    }
}

TEST_CASE("HostSync stop wins over outputReady and wakes the poll thread", "[HostSync]") {
    AutoResetEvent wakeEvent;
    HostSync sync(wakeEvent);
    sync.signalStop();
    REQUIRE(wakeEvent.wait_for(0) == WAIT_OBJECT_0);
    REQUIRE_FALSE(sync.waitOutputReady());
}
