#pragma once

#include "o2/Utils/Math/Mesh3DPrimitives.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // Compact binary geometry: positions and texture coordinates as 16 bits inside their bounds, normals octahedral
    // in 16 bits, indices as deltas; every attribute is laid out by byte planes, so archives pack it well
    namespace Mesh3DBinaryFormat
    {
        // Returns true when the data starts with the format's signature
        bool IsBinary(const UInt8* data, UInt size);

        bool Read(const UInt8* data, UInt size, Mesh3DData& output, String* errorMessage = nullptr);

        Vector<UInt8> Write(const Mesh3DData& data);
    }
}
