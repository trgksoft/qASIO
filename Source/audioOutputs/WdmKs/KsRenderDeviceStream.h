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

#ifndef TRGKASIO_KSRENDERDEVICESTREAM_H
#define TRGKASIO_KSRENDERDEVICESTREAM_H

#include "KsHeaders.h"
#include "audioOutputs/Direct/RenderDeviceStream.h"
#include <string>

/** A RenderDeviceStream on a kernel streaming render pin. failedStep() names the KS request that failed. */
class KsRenderDeviceStream : public RenderDeviceStream {
public:
    /** Opens the pin with the requested block size. Check blockFrames() for the actual size. */
    virtual DWORD open(const std::wstring &filterPath, ULONG pinId, const WAVEFORMATEXTENSIBLE &format,
                       size_t blockFrames) = 0;
};

#endif //TRGKASIO_KSRENDERDEVICESTREAM_H
