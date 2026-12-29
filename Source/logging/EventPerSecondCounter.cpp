// Copyright (C) 2024 Hyunwoo Park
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

#include "EventPerSecondCounter.h"
#include "logger.h"
#include <tracy/Tracy.hpp>
#include <utility>

EventPerSecondCounter::EventPerSecondCounter(std::wstring label, double logInterval, double start)
    : _label(std::move(label)), _tickStart(start), _lastTickTime(start), _logInterval(logInterval) {}

void EventPerSecondCounter::tick() {
    tick(accurateTime(), *mainlog);
}

void EventPerSecondCounter::tick(double now, spdlog::logger &log) {
    ZoneScoped;
    const double seconds = now - _lastTickTime;
    if (seconds < 0) return;
    _lastTickTime = now;
    ++_count;
    if (seconds > 0.1) {
        ++_overflow;
    } else {
        ++_buckets[static_cast<size_t>(seconds * 10000 + 0.5)];
    }

    if (_count < logMinimumCount || now - _tickStart < _logInterval) return;

    if (log.should_log(spdlog::level::debug)) {
        ZoneScoped;
        const double avgMs = (now - _tickStart) * 1000 / _count;
        const auto p999 = computeLargestFraction(0.001);
        const auto p99 = computeLargestFraction(0.01);
        log.debug(L"{} avg {:.1f}ms, p99 {}{:.1f}ms, p99.9 {}{:.1f}ms", _label, avgMs,
                  p99.overflow ? L">" : L"", p99.ms, p999.overflow ? L">" : L"", p999.ms);
    }
    _tickStart = now;
    _buckets.fill(0);
    _overflow = _count = 0;
}

EventPerSecondCounter::Percentile EventPerSecondCounter::computeLargestFraction(double fraction) const {
    // Nearest rank, counting from the longest interval at zero-based rank 0.
    const unsigned rank = static_cast<unsigned>(_count * fraction);
    unsigned seen = _overflow;
    if (seen > rank) return {100.0, true};

    for (size_t i = _buckets.size(); i-- > 0;) {
        seen += _buckets[i];
        if (seen > rank) return {i / 10.0, false};
    }
    return {};
}
