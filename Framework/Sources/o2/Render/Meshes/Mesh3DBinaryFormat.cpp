#include "o2/stdafx.h"
#include "Mesh3DBinaryFormat.h"

#include <cmath>
#include <cstring>

namespace o2
{
    namespace Mesh3DBinaryFormat
    {
        namespace
        {
            const char kSignature[4] = { 'O', '2', 'M', 'B' };
            constexpr UInt kVersion = 1;
            constexpr UInt kHasNormals = 1, kHasUvs = 2, kWideIndices = 4;
            constexpr UInt kHeaderSize = 4*5 + 4*10;

            struct Writer
            {
                Vector<UInt8> bytes;

                void U32(UInt value) { for (int i = 0; i < 4; i++) bytes.Add((UInt8)(value >> (i*8))); }
                void F32(float value) { UInt bits; std::memcpy(&bits, &value, 4); U32(bits); }

                void Planes(const Vector<UInt8>& records, int recordSize)
                {
                    int count = records.Count()/recordSize;
                    for (int plane = 0; plane < recordSize; plane++)
                        for (int i = 0; i < count; i++)
                            bytes.Add(records[i*recordSize + plane]);
                }
            };

            struct Reader
            {
                const UInt8* data;
                UInt size;
                UInt offset = 0;

                bool Has(UInt64 count) const { return (UInt64)offset + count <= size; }
                UInt U32() { UInt v = 0; for (int i = 0; i < 4; i++) v |= (UInt)data[offset + i] << (i*8); offset += 4; return v; }
                float F32() { UInt bits = U32(); float v; std::memcpy(&v, &bits, 4); return v; }

                // Bytes of one value sit in consecutive planes, low byte first
                UInt Get(UInt start, UInt count, int i, int byte, int bytes) const
                {
                    UInt v = 0;
                    for (int b = 0; b < bytes; b++)
                        v |= (UInt)data[start + (byte + b)*count + i] << (b*8);
                    return v;
                }
            };

            void PutU16(Vector<UInt8>& out, int value)
            {
                out.Add((UInt8)(value & 0xFF));
                out.Add((UInt8)((value >> 8) & 0xFF));
            }

            int Quantize(float value, float min, float scale)
            {
                return scale > 0.0f ? Math::Clamp((int)std::lround((value - min)/scale), 0, 65535) : 0;
            }

            float SignNotZero(float v) { return v < 0.0f ? -1.0f : 1.0f; }

            Vec2F OctEncode(Vec3F n)
            {
                float l1 = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
                if (l1 <= 0.0f)
                    return Vec2F(0.0f, 0.0f);

                float x = n.x/l1, y = n.y/l1;
                if (n.z < 0.0f)
                {
                    float ox = (1.0f - std::fabs(y))*SignNotZero(x);
                    float oy = (1.0f - std::fabs(x))*SignNotZero(y);
                    x = ox;
                    y = oy;
                }

                return Vec2F(x, y);
            }

            Vec3F OctDecode(float x, float y)
            {
                Vec3F n(x, y, 1.0f - std::fabs(x) - std::fabs(y));
                if (n.z < 0.0f)
                {
                    float ox = (1.0f - std::fabs(y))*SignNotZero(x);
                    float oy = (1.0f - std::fabs(x))*SignNotZero(y);
                    n.x = ox;
                    n.y = oy;
                }

                float length = std::sqrt(n.x*n.x + n.y*n.y + n.z*n.z);
                return length > 0.0f ? n/length : Vec3F(0.0f, 0.0f, 1.0f);
            }
        }

        bool IsBinary(const UInt8* data, UInt size)
        {
            return size >= 4 && std::memcmp(data, kSignature, 4) == 0;
        }

        Vector<UInt8> Write(const Mesh3DData& data)
        {
            int count = data.positions.Count();
            bool hasNormals = data.normals.Count() == count && count > 0;
            bool hasUvs = data.uvs.Count() == count && count > 0;
            Vector<UInt> zigzags;
            Int64 previous = 0;
            for (UInt index : data.indices)
            {
                Int64 delta = (Int64)index - previous;
                previous = index;
                zigzags.Add((UInt)((delta << 1) ^ (delta >> 63)));
            }

            bool wide = zigzags.Any([](const UInt& zigzag) { return zigzag > 0xFFFF; });

            Vec3F posMin, posMax;
            Vec2F uvMin, uvMax;
            for (int i = 0; i < count; i++)
            {
                const Vec3F& p = data.positions[i];
                posMin = i == 0 ? p : Vec3F(Math::Min(posMin.x, p.x), Math::Min(posMin.y, p.y), Math::Min(posMin.z, p.z));
                posMax = i == 0 ? p : Vec3F(Math::Max(posMax.x, p.x), Math::Max(posMax.y, p.y), Math::Max(posMax.z, p.z));
                if (hasUvs)
                {
                    const Vec2F& uv = data.uvs[i];
                    uvMin = i == 0 ? uv : Vec2F(Math::Min(uvMin.x, uv.x), Math::Min(uvMin.y, uv.y));
                    uvMax = i == 0 ? uv : Vec2F(Math::Max(uvMax.x, uv.x), Math::Max(uvMax.y, uv.y));
                }
            }

            Vec3F posScale = (posMax - posMin)/65535.0f;
            Vec2F uvScale = (uvMax - uvMin)/65535.0f;

            Writer writer;
            for (char c : kSignature)
                writer.bytes.Add((UInt8)c);
            writer.U32(kVersion);
            writer.U32((UInt)count);
            writer.U32((UInt)data.indices.Count());
            writer.U32((hasNormals ? kHasNormals : 0) | (hasUvs ? kHasUvs : 0) | (wide ? kWideIndices : 0));
            for (float v : { posMin.x, posMin.y, posMin.z, posScale.x, posScale.y, posScale.z, uvMin.x, uvMin.y, uvScale.x, uvScale.y })
                writer.F32(v);

            Vector<UInt8> records;
            for (auto& p : data.positions)
            {
                PutU16(records, Quantize(p.x, posMin.x, posScale.x));
                PutU16(records, Quantize(p.y, posMin.y, posScale.y));
                PutU16(records, Quantize(p.z, posMin.z, posScale.z));
            }
            writer.Planes(records, 6);

            if (hasNormals)
            {
                records.Clear();
                for (auto& n : data.normals)
                {
                    Vec2F oct = OctEncode(n);
                    PutU16(records, (int)std::lround(Math::Clamp(oct.x, -1.0f, 1.0f)*32767.0f));
                    PutU16(records, (int)std::lround(Math::Clamp(oct.y, -1.0f, 1.0f)*32767.0f));
                }
                writer.Planes(records, 4);
            }

            if (hasUvs)
            {
                records.Clear();
                for (auto& uv : data.uvs)
                {
                    PutU16(records, Quantize(uv.x, uvMin.x, uvScale.x));
                    PutU16(records, Quantize(uv.y, uvMin.y, uvScale.y));
                }
                writer.Planes(records, 4);
            }

            records.Clear();
            for (UInt zigzag : zigzags)
            {
                for (int b = 0; b < (wide ? 4 : 2); b++)
                    records.Add((UInt8)(zigzag >> (b*8)));
            }
            writer.Planes(records, wide ? 4 : 2);

            return writer.bytes;
        }

        bool Read(const UInt8* data, UInt size, Mesh3DData& output, String* errorMessage /*= nullptr*/)
        {
            auto fail = [&](const String& message) {
                if (errorMessage)
                    *errorMessage = message;
                return false;
            };

            if (!IsBinary(data, size) || size < kHeaderSize)
                return fail("not a binary mesh");

            Reader reader{ data, size, 4 };
            if (reader.U32() != kVersion)
                return fail("unknown binary mesh version");

            UInt count = reader.U32();
            UInt indexCount = reader.U32();
            UInt flags = reader.U32();
            float header[10];
            for (float& v : header)
                v = reader.F32();

            bool hasNormals = flags & kHasNormals, hasUvs = flags & kHasUvs;
            int indexBytes = flags & kWideIndices ? 4 : 2;
            UInt64 need = (UInt64)count*(6 + (hasNormals ? 4 : 0) + (hasUvs ? 4 : 0)) + (UInt64)indexCount*indexBytes;
            if (!reader.Has(need))
                return fail("binary mesh is truncated");

            output = Mesh3DData();
            output.positions.Resize((int)count);
            UInt start = reader.offset;
            for (int i = 0; i < (int)count; i++)
            {
                output.positions[i] = Vec3F(header[0] + reader.Get(start, count, i, 0, 2)*header[3],
                                            header[1] + reader.Get(start, count, i, 2, 2)*header[4],
                                            header[2] + reader.Get(start, count, i, 4, 2)*header[5]);
            }
            start += count*6;

            if (hasNormals)
            {
                output.normals.Resize((int)count);
                for (int i = 0; i < (int)count; i++)
                {
                    float x = (float)(Int16)reader.Get(start, count, i, 0, 2)/32767.0f;
                    float y = (float)(Int16)reader.Get(start, count, i, 2, 2)/32767.0f;
                    output.normals[i] = OctDecode(x, y);
                }
                start += count*4;
            }

            if (hasUvs)
            {
                output.uvs.Resize((int)count);
                for (int i = 0; i < (int)count; i++)
                {
                    output.uvs[i] = Vec2F(header[6] + reader.Get(start, count, i, 0, 2)*header[8],
                                          header[7] + reader.Get(start, count, i, 2, 2)*header[9]);
                }
                start += count*4;
            }

            output.indices.Resize((int)indexCount);
            Int64 previous = 0;
            for (int i = 0; i < (int)indexCount; i++)
            {
                UInt zigzag = reader.Get(start, indexCount, i, 0, indexBytes);
                Int64 delta = (Int64)(zigzag >> 1) ^ -(Int64)(zigzag & 1);
                previous += delta;
                if (previous < 0 || previous >= (Int64)count)
                    return fail("binary mesh index is out of range");

                output.indices[i] = (UInt)previous;
            }

            return true;
        }
    }
}
