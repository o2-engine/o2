#pragma once

#include "o2/Utils/Reflection/Enum.h"
#include "o2/Application/VKCodes.h"
#include <cstdint>
#include <cstddef>

namespace o2
{
    template<typename... Types>
    class Variant;
    using UInt64 = std::uint64_t;
    using UInt32 = std::uint32_t;
    using UInt16 = std::uint16_t;
    using UInt8  = std::uint8_t;

    using Int64  = std::int64_t;
    using Int32  = std::int32_t;
    using Int16  = std::int16_t;
    using Int8   = std::int8_t;

    using UInt   = unsigned int;
    using ULong  = unsigned long;

#if __cplusplus >= 201703L
    using Byte = std::byte;
#else
    using Byte = unsigned char;
#endif

    using VertexIndex = unsigned int;

    using KeyboardKey = int;
    using CursorId = int;
    
    using Color32Bit = UInt;

    using SceneUID = UInt64;

    enum class BaseCorner { Left, Right, Top, Bottom, Center, LeftBottom, LeftTop, RightBottom, RightTop };

    enum class CursorType
    {
        AppStarting, Arrow, Cross, Hand, Help, IBeam, Icon, No, SizeAll, SizeNeSw, SizeNS, SizeNwSe,
        SizeWE, UpArrow, Wait
    };

    enum class Side { Left, Bottom, Right, Top, None };

    enum class Corner { LeftTop, RightTop, RightBottom, LeftBottom };

    enum class TwoDirection { Horizontal, Vertical };

    enum class SpriteMode 
    { 
        Default, Sliced, Tiled, FixedAspect, FillLeftToRight, FillRightToLeft, FillUpToDown, FillDownToUp, 
        Fill360CW, Fill360CCW
    };

    // How a draw mixes with the target; Opaque writes over it, which lets a tiled GPU drop the hidden fragments early
    enum class BlendMode { Normal, Add, Opaque };

    // Which faces are not drawn; the front faces go counter-clockwise on the screen
    enum class CullMode { None, Back, Front };

    enum class VerAlign { Top, Middle, Bottom, Both };
    enum class HorAlign { Left, Middle, Right, Both };

    enum class ProtectSection { Public, Private, Protected };
    
    enum class Platform { Windows, Mac, Linux, iOS, Android, WebAssembly };
    
    enum class DeviceType { PC, Tablet, Phone };

    enum class LineType { Solid, Dash };

    enum class PrimitiveType { Polygon, PolygonWire, Line };

    enum class PixelFormat { R8G8B8A8, R8G8B8 };

    enum class TextureFormat { R8G8B8A8, DXT1, DXT5, BC7, ASTC4x4, R16G16B16A16F };

    // Block compression selectable for built textures (atlas pages). Kept separate from
    // TextureFormat so editor pickers only offer real compression choices: runtime-only
    // pixel formats like R16G16B16A16F are not compressions
    enum class TextureCompression { None, DXT1, DXT5, BC7, ASTC4x4 };

    enum class Loop { None, Repeat, PingPong };

    enum class Units { Pixels, Centimeters, Millimeters, Inches };
}
// --- META ---

PRE_ENUM_META(o2::BaseCorner);

PRE_ENUM_META(o2::CursorType);

PRE_ENUM_META(o2::Side);

PRE_ENUM_META(o2::Corner);

PRE_ENUM_META(o2::TwoDirection);

PRE_ENUM_META(o2::SpriteMode);

PRE_ENUM_META(o2::BlendMode);

PRE_ENUM_META(o2::CullMode);

PRE_ENUM_META(o2::VerAlign);

PRE_ENUM_META(o2::HorAlign);

PRE_ENUM_META(o2::ProtectSection);

PRE_ENUM_META(o2::Platform);

PRE_ENUM_META(o2::DeviceType);

PRE_ENUM_META(o2::LineType);

PRE_ENUM_META(o2::PrimitiveType);

PRE_ENUM_META(o2::PixelFormat);

PRE_ENUM_META(o2::TextureFormat);

PRE_ENUM_META(o2::TextureCompression);

PRE_ENUM_META(o2::Loop);

PRE_ENUM_META(o2::Units);
// --- END META ---
