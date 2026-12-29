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

#pragma once

#include "utils/intervalBlock.h"
#include <optional>

class AudioOutput;
namespace spdlog { class logger; }

// Main output measurements owned by the poll thread.
class OutputLatencyTracker {
public:
    OutputLatencyTracker(double sampleRate, spdlog::logger &log, double start = accurateTime());

    void reset();

    // Returns a fresh mean in frames for the tray, if available.
    // Keep the sampling and logging cadence while the output is absent.
    std::optional<double> update(AudioOutput *output, double now = accurateTime());

private:
    const double _msPerFrame;
    spdlog::logger &_log;
    IntervalBlock _sampleInterval;
    IntervalBlock _logInterval;
    std::optional<double> _mean;
    double _maxSinceLog = 0;
};
