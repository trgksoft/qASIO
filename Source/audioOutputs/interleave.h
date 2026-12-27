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

#include <cstdint>
#include <vector>

inline void interleaveChannel(uint8_t *data, int sampleBytes, int channel, int channels,
                              const std::vector<int32_t> &samples) {
    if (sampleBytes == 2) {
        auto out = reinterpret_cast<int16_t *>(data);
        for (size_t i = 0; i < samples.size(); ++i)
            out[i * channels + channel] = static_cast<int16_t>(samples[i] >> 16);
    } else if (sampleBytes == 4) {
        auto out = reinterpret_cast<int32_t *>(data);
        for (size_t i = 0; i < samples.size(); ++i)
            out[i * channels + channel] = samples[i];
    }
}
