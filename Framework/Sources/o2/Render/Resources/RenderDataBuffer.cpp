#include "o2/stdafx.h"
#include "RenderDataBuffer.h"

#include "o2/Utils/Math/Math.h"

#include <atomic>

namespace o2
{
    namespace
    {
        UInt64 NextVersion()
        {
            static std::atomic<UInt64> lastVersion{ 0 };
            return ++lastVersion;
        }
    }

    RenderDataBuffer::RenderDataBuffer():
        mVersion(NextVersion())
    {}

    void RenderDataBuffer::Resize(int elements)
    {
        int count = Math::Max(elements, 0)*4;
        int old = data.Count();
        data.Resize(count);
        for (int i = old; i < count; i++)
            data[i] = 0.0f;

        OnChanged();
    }

    int RenderDataBuffer::GetCount() const
    {
        return data.Count()/4;
    }

    float* RenderDataBuffer::GetElement(int index)
    {
        return data.Data() + (size_t)index*4;
    }

    void RenderDataBuffer::OnChanged()
    {
        mVersion = NextVersion();
    }

    UInt64 RenderDataBuffer::GetVersion() const
    {
        return mVersion;
    }
}
