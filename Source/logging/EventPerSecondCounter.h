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

//
// Created by whyask37 on 2024-10-27.
//

#ifndef TRGKASIO_EVENTPERSECONDCOUNTER_H
#define TRGKASIO_EVENTPERSECONDCOUNTER_H

#include <array>
#include <string>
#include "utils/accurateTime.h"

namespace spdlog { class logger; }

class EventPerSecondCounter {
public:
    EventPerSecondCounter(std::wstring label, double logInterval = 5.0, double start = accurateTime());

    void tick();
    void tick(double now, spdlog::logger &log);

private:
    struct Percentile {
        double ms;
        bool overflow;
    };
    Percentile computeLargestFraction(double fraction) const;

    static constexpr unsigned logMinimumCount = 5000;
    std::wstring _label;
    double _tickStart, _lastTickTime;
    double _logInterval;
    // Nearest tenth of a millisecond, from 0.0 to 100.0 inclusive.
    std::array<unsigned, 1001> _buckets{};
    unsigned _overflow = 0;
    unsigned _count = 0;
};

#endif //TRGKASIO_EVENTPERSECONDCOUNTER_H
