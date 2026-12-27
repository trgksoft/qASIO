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
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include "logging/logger.h"
#include "logging/EventPerSecondCounter.h"

#include <spdlog/sinks/ostream_sink.h>

TEST_CASE("Tick interval percentiles count from the longest interval", "[logger]") {
    std::ostringstream messages;
    spdlog::logger log("test", std::make_shared<spdlog::sinks::ostream_sink_mt>(messages));
    log.set_level(spdlog::level::debug);
    log.set_pattern("%v");
    EventPerSecondCounter counter(L"test", 5.0, 0.0);
    double now = 0;
    auto ticks = [&](int count, double interval) {
        for (int i = 0; i < count; ++i) counter.tick(now += interval, log);
    };

    ticks(4950, 0.001333);
    ticks(45, 0.00218);
    ticks(5, 0.150);
    CHECK(messages.str().find("test avg 1.5ms, p99 1.3ms, p99.9 2.2ms") != std::string::npos);

    messages.str("");
    ticks(4994, 0.0018);
    ticks(6, 0.101);
    CHECK(messages.str().find("test avg 1.9ms, p99 1.8ms, p99.9 >100.0ms") != std::string::npos);
}
namespace {
    /** A temporary folder of files, given and compared as name to content. */
    struct LogFolder {
        using Files = std::map<std::string, std::string>;

        explicit LogFolder(const Files &files) {
            std::filesystem::create_directories(path);
            for (const auto &[name, content]: files) std::ofstream(path / name) << content;
        }

        ~LogFolder() {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }

        Files files() const {
            Files found;
            for (const auto &entry: std::filesystem::directory_iterator(path)) {
                std::stringstream content;
                content << std::ifstream(entry.path()).rdbuf();
                found[entry.path().filename().string()] = content.str();
            }
            return found;
        }

        std::filesystem::path path = std::filesystem::temp_directory_path() /
                                     ("qASIO_log_test_" + std::to_string(GetCurrentProcessId()));
    };

    using Files = LogFolder::Files;
}

TEST_CASE("Old logs move by one number", "[logger]") {
    LogFolder folder({{"x.log", "new"}, {"x.1.log", "1"}, {"x.2.log", "2"}, {"other.log", "other"}});
    SECTION("Below the count") {
        rotateLogFiles(folder.path / "x.log", 5);
        REQUIRE(folder.files() == Files{{"x.1.log", "new"}, {"x.2.log", "1"}, {"x.3.log", "2"},
                                        {"other.log", "other"}});
    }
    SECTION("The oldest is dropped at the count") {
        rotateLogFiles(folder.path / "x.log", 2);
        REQUIRE(folder.files() == Files{{"x.1.log", "new"}, {"x.2.log", "1"}, {"other.log", "other"}});
    }
    SECTION("A smaller count than before removes the rest") {
        rotateLogFiles(folder.path / "x.log", 1);
        REQUIRE(folder.files() == Files{{"x.1.log", "new"}, {"other.log", "other"}});
    }
    SECTION("No old logs") {
        rotateLogFiles(folder.path / "x.log", 0);
        REQUIRE(folder.files() == Files{{"other.log", "other"}});
    }
}

TEST_CASE("Logs stay in place while the newest is open", "[logger]") {
    const Files files{{"x.log", "new"}, {"x.1.log", "1"}};
    LogFolder folder(files);
    std::ofstream writer(folder.path / "x.log", std::ios::app);
    rotateLogFiles(folder.path / "x.log", 5);
    REQUIRE(folder.files() == files);
}
