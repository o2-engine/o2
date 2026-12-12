#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Utils/Bitmap/Bitmap.h"
#include "o2/Utils/Bitmap/PngFormat.h"
#include "o2/Utils/Math/Color.h"
#include "o2/Utils/Math/Vector2.h"
#include "o2/Utils/Types/CommonTypes.h"

using namespace o2;

namespace
{
    int BytesPerPixel(PixelFormat fmt)
    {
        return fmt == PixelFormat::R8G8B8A8 ? 4 : 3;
    }

    bool AllBytesEqual(const Bitmap& bm, UInt8 expected)
    {
        const UInt8* d = bm.GetData();
        Vec2I s = bm.GetSize();
        int total = s.x * s.y * BytesPerPixel(bm.GetFormat());
        for (int i = 0; i < total; i++)
            if (d[i] != expected)
                return false;
        return true;
    }
}

TEST(Bitmap, DefaultConstructorHasNoData)
{
    Bitmap bm;
    EXPECT_EQ(bm.GetData(), nullptr);
    EXPECT_EQ(bm.GetFormat(), PixelFormat::R8G8B8A8);
    EXPECT_TRUE(bm.GetFilename().IsEmpty());
}

TEST(Bitmap, SizedConstructorAllocatesData)
{
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(8, 4));

    EXPECT_NE(bm.GetData(), nullptr);
    EXPECT_EQ(bm.GetSize(), Vec2I(8, 4));
    EXPECT_EQ(bm.GetFormat(), PixelFormat::R8G8B8A8);
}

TEST(Bitmap, CreateRecreatesWithNewSize)
{
    Bitmap bm;
    bm.Create(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    UInt8* firstData = bm.GetData();
    ASSERT_NE(firstData, nullptr);

    bm.Create(PixelFormat::R8G8B8A8, Vec2I(16, 16));
    EXPECT_EQ(bm.GetSize(), Vec2I(16, 16));
    EXPECT_NE(bm.GetData(), nullptr);
}

TEST(Bitmap, FillWithWhiteSetsAllBytesToFF)
{
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    bm.Fill(Color4::White());
    EXPECT_TRUE(AllBytesEqual(bm, 0xFF));
}

TEST(Bitmap, FillWithFullyTransparentBlackZeroesAllBytes)
{
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    bm.Fill(Color4(0, 0, 0, 0));
    EXPECT_TRUE(AllBytesEqual(bm, 0x00));
}

TEST(Bitmap, ClearMatchesFill)
{
    Bitmap a(PixelFormat::R8G8B8A8, Vec2I(2, 2));
    Bitmap b(PixelFormat::R8G8B8A8, Vec2I(2, 2));

    a.Fill(Color4(123, 45, 67, 89));
    b.Clear(Color4(123, 45, 67, 89));

    int total = 2 * 2 * 4;
    for (int i = 0; i < total; i++)
        EXPECT_EQ(a.GetData()[i], b.GetData()[i]);
}

TEST(Bitmap, FillRectOnlyTouchesRectArea)
{
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    bm.Fill(Color4(0, 0, 0, 0));

    bm.FillRect(1, 3, 3, 1, Color4::White());

    int bpp = 4;
    for (int y = 0; y < 4; y++)
    {
        for (int x = 0; x < 4; x++)
        {
            UInt8 byte = bm.GetData()[(y * 4 + x) * bpp];
            bool inside = (x >= 1 && x < 3 && y >= 1 && y < 3);
            if (inside)
                EXPECT_EQ(byte, 0xFF) << "x=" << x << " y=" << y;
            else
                EXPECT_EQ(byte, 0x00) << "x=" << x << " y=" << y;
        }
    }
}

TEST(Bitmap, FillRectClampsToBitmapBounds)
{
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    bm.Fill(Color4(0, 0, 0, 0));

    bm.FillRect(-100, 100, 100, -100, Color4::White());

    EXPECT_TRUE(AllBytesEqual(bm, 0xFF));
}

TEST(Bitmap, CopyConstructorClonesData)
{
    Bitmap a(PixelFormat::R8G8B8A8, Vec2I(2, 2));
    a.Fill(Color4::White());

    Bitmap b(a);

    EXPECT_EQ(b.GetSize(), a.GetSize());
    EXPECT_EQ(b.GetFormat(), a.GetFormat());
    EXPECT_NE(b.GetData(), a.GetData());

    int total = 2 * 2 * 4;
    for (int i = 0; i < total; i++)
        EXPECT_EQ(a.GetData()[i], b.GetData()[i]);
}

TEST(Bitmap, AssignmentOperatorClonesData)
{
    Bitmap a(PixelFormat::R8G8B8A8, Vec2I(2, 2));
    a.Fill(Color4(1, 2, 3, 4));

    Bitmap b(PixelFormat::R8G8B8A8, Vec2I(8, 8));
    b = a;

    EXPECT_EQ(b.GetSize(), Vec2I(2, 2));
    EXPECT_NE(b.GetData(), a.GetData());

    int total = 2 * 2 * 4;
    for (int i = 0; i < total; i++)
        EXPECT_EQ(a.GetData()[i], b.GetData()[i]);
}

TEST(Bitmap, CloneProducesIndependentCopy)
{
    Bitmap a(PixelFormat::R8G8B8A8, Vec2I(2, 2));
    a.Fill(Color4::White());

    Bitmap* clone = a.Clone();
    ASSERT_NE(clone, nullptr);
    EXPECT_EQ(clone->GetSize(), a.GetSize());

    clone->Fill(Color4(0, 0, 0, 0));
    EXPECT_TRUE(AllBytesEqual(a, 0xFF));

    delete clone;
}

TEST(Bitmap, LoadOfMissingFileReturnsFalseAndKeepsFilenameEmpty)
{
    Bitmap bm;
    bool loaded = bm.Load("definitely_does_not_exist__o2_test.png", Bitmap::ImageType::Auto);

    EXPECT_FALSE(loaded);
    EXPECT_TRUE(bm.GetFilename().IsEmpty());
}

TEST(Bitmap, LoadExpandsPalettePngToRgba)
{
	// 2x2 8-bit palette PNG with tRNS: top row red, green; bottom row blue, transparent
	static const UInt8 palettePng[] = {
		0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44, 0x52,
		0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x02, 0x03, 0x00, 0x00, 0x00, 0x0F, 0xD8, 0xE5,
		0xB7, 0x00, 0x00, 0x00, 0x0C, 0x50, 0x4C, 0x54, 0x45, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00, 0x00,
		0x00, 0xFF, 0x00, 0x00, 0x00, 0xFB, 0xBE, 0x46, 0xE4, 0x00, 0x00, 0x00, 0x04, 0x74, 0x52, 0x4E,
		0x53, 0xFF, 0xFF, 0xFF, 0x00, 0x40, 0x2A, 0xA9, 0xF4, 0x00, 0x00, 0x00, 0x0C, 0x49, 0x44, 0x41,
		0x54, 0x78, 0x9C, 0x63, 0x10, 0x60, 0xD8, 0x00, 0x00, 0x00, 0xE4, 0x00, 0xC1, 0x27, 0xA8, 0xE8,
		0x57, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82
	};

	const char* path = "bitmap_palette_test_tmp.png";
	FILE* f = fopen(path, "wb");
	ASSERT_NE(f, nullptr);
	fwrite(palettePng, 1, sizeof(palettePng), f);
	fclose(f);

	Bitmap bm;
	bool loaded = bm.Load(path, Bitmap::ImageType::Png);
	remove(path);

	ASSERT_TRUE(loaded);
	ASSERT_EQ(bm.GetSize(), Vec2I(2, 2));
	ASSERT_EQ(bm.GetFormat(), PixelFormat::R8G8B8A8);

	// rows are stored bottom-up: bitmap row 0 is the PNG's bottom row
	auto pixel = [&](int x, int y) { return bm.GetData() + (y * 2 + x) * 4; };

	EXPECT_EQ(pixel(0, 0)[2], 0xFF); // blue, opaque
	EXPECT_EQ(pixel(0, 0)[3], 0xFF);
	EXPECT_EQ(pixel(1, 0)[3], 0x00); // transparent
	EXPECT_EQ(pixel(0, 1)[0], 0xFF); // red, opaque
	EXPECT_EQ(pixel(0, 1)[3], 0xFF);
	EXPECT_EQ(pixel(1, 1)[1], 0xFF); // green, opaque
	EXPECT_EQ(pixel(1, 1)[3], 0xFF);
}

// An 8x8 JPEG of one color with its alpha appended as a gray PNG: "JPGA" and the PNG's offset end the file
TEST(Bitmap, LoadsJpegWithAppendedAlpha)
{
    static const UInt8 jpeg[] = {
        0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 0x4A, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00, 0x00, 0x01,
        0x00, 0x01, 0x00, 0x00, 0xFF, 0xDB, 0x00, 0x43, 0x00, 0x03, 0x02, 0x02, 0x03, 0x02, 0x02, 0x03,
        0x03, 0x03, 0x03, 0x04, 0x03, 0x03, 0x04, 0x05, 0x08, 0x05, 0x05, 0x04, 0x04, 0x05, 0x0A, 0x07,
        0x07, 0x06, 0x08, 0x0C, 0x0A, 0x0C, 0x0C, 0x0B, 0x0A, 0x0B, 0x0B, 0x0D, 0x0E, 0x12, 0x10, 0x0D,
        0x0E, 0x11, 0x0E, 0x0B, 0x0B, 0x10, 0x16, 0x10, 0x11, 0x13, 0x14, 0x15, 0x15, 0x15, 0x0C, 0x0F,
        0x17, 0x18, 0x16, 0x14, 0x18, 0x12, 0x14, 0x15, 0x14, 0xFF, 0xDB, 0x00, 0x43, 0x01, 0x03, 0x04,
        0x04, 0x05, 0x04, 0x05, 0x09, 0x05, 0x05, 0x09, 0x14, 0x0D, 0x0B, 0x0D, 0x14, 0x14, 0x14, 0x14,
        0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
        0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14,
        0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0x14, 0xFF, 0xC0,
        0x00, 0x11, 0x08, 0x00, 0x08, 0x00, 0x08, 0x03, 0x01, 0x11, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11,
        0x01, 0xFF, 0xC4, 0x00, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0xFF, 0xC4, 0x00, 0x14, 0x10, 0x01, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xC4, 0x00,
        0x15, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x07, 0x08, 0xFF, 0xC4, 0x00, 0x14, 0x11, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xDA, 0x00, 0x0C, 0x03, 0x01,
        0x00, 0x02, 0x11, 0x03, 0x11, 0x00, 0x3F, 0x00, 0x2C, 0x05, 0x2C, 0x37, 0xFF, 0xD9
    };

    Bitmap alpha(PixelFormat::R8G8B8A8, Vec2I(8, 8));
    alpha.Fill(Color4(0, 0, 0, 255));
    alpha.FillRect(0, 8, 4, 0, Color4(255, 255, 255, 255));
    String alphaPng;
    ASSERT_TRUE(SavePngImageToMemory(&alpha, alphaPng));

    std::vector<UInt8> file(jpeg, jpeg + sizeof(jpeg));
    Bitmap opaque;
    ASSERT_TRUE(opaque.LoadFromMemory(file.data(), (UInt)file.size()));
    EXPECT_EQ(opaque.GetData()[3], 255);

    UInt offset = (UInt)file.size();
    file.insert(file.end(), (const UInt8*)alphaPng.Data(), (const UInt8*)alphaPng.Data() + alphaPng.Length());
    for (char c : { 'J', 'P', 'G', 'A' })
        file.push_back((UInt8)c);
    for (int i = 0; i < 4; i++)
        file.push_back((UInt8)(offset >> i*8));

    Bitmap image;
    ASSERT_TRUE(image.LoadFromMemory(file.data(), (UInt)file.size()));
    ASSERT_EQ(image.GetSize(), Vec2I(8, 8));
    for (int y = 0; y < 8; y++)
    {
        for (int x = 0; x < 8; x++)
        {
            const UInt8* pixel = image.GetData() + (y*8 + x)*4;
            EXPECT_NEAR(pixel[0], 200, 4);
            EXPECT_NEAR(pixel[1], 60, 4);
            EXPECT_EQ(pixel[3], alpha.GetData()[(y*8 + x)*4]);
        }
    }
}

TEST(Bitmap, ColoriseWithBlackZeroesAllBytes)
{
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    bm.Fill(Color4::White());

    bm.Colorise(Color4(0, 0, 0, 0));

    EXPECT_TRUE(AllBytesEqual(bm, 0x00));
}

TEST(Bitmap, ColoriseWithWhiteIsIdentity)
{
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    bm.Fill(Color4(50, 100, 150, 200));

    UInt8 before[4 * 4 * 4];
    memcpy(before, bm.GetData(), sizeof(before));

    bm.Colorise(Color4::White());

    for (size_t i = 0; i < sizeof(before); i++)
        EXPECT_EQ(bm.GetData()[i], before[i]) << "byte " << i;
}

// FontShadowEffect blends the glyph shadow with a negative offset: shifted pixels must be
// clipped at the bitmap edges, not written past the buffer (used to corrupt the heap)
TEST(Bitmap, BlendImageClipsNegativeOffset)
{
    for (int size = 4; size <= 32; size += 7)
    {
        Bitmap dst(PixelFormat::R8G8B8A8, Vec2I(size, size));
        dst.Fill(Color4(0, 0, 0, 0));

        Bitmap src(PixelFormat::R8G8B8A8, Vec2I(size, size));
        src.Fill(Color4::White());

        dst.BlendImage(src, Vec2I(-2, -2));
        dst.BlendImage(src, Vec2I(1, -2));
        dst.BlendImage(src, Vec2I(-1, 1));
    }

    Bitmap dst(PixelFormat::R8G8B8A8, Vec2I(8, 8));
    dst.Fill(Color4(0, 0, 0, 0));
    Bitmap src(PixelFormat::R8G8B8A8, Vec2I(8, 8));
    src.Fill(Color4::White());

    dst.BlendImage(src, Vec2I(0, -2));

    int opaque = 0;
    for (int i = 0; i < 8 * 8; i++)
        opaque += dst.GetData()[i * 4 + 3] == 0xFF ? 1 : 0;
    EXPECT_EQ(opaque, 8 * 6); // two clipped rows stay transparent
}

TEST(Bitmap, CopyImageWithMismatchedFormatIsNoOp)
{
    Bitmap dst(PixelFormat::R8G8B8A8, Vec2I(4, 4));
    dst.Fill(Color4(0, 0, 0, 0));

    Bitmap src(PixelFormat::R8G8B8, Vec2I(4, 4));
    src.Fill(Color4::White());

    dst.CopyImage(src);

    EXPECT_TRUE(AllBytesEqual(dst, 0x00));
}

// Outline draws an anti-aliased stroke ring around opaque pixels: full stroke alpha inside the
// radius, fading to zero over one pixel past it, glyph pixels composited on top of the stroke
TEST(Bitmap, OutlineFadesStrokePastRadiusAndKeepsGlyphPixels)
{
    auto pixelAt = [](const Bitmap& bm, int x, int y) {
        Color4 c;
        c.SetABGR(*(const Color32Bit*)(bm.GetData() + (y * bm.GetSize().x + x) * 4));
        return c;
    };

    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(15, 15));
    bm.Fill(Color4(0, 0, 0, 0));

    // single opaque pixel: every distance below is exact Euclidean, whatever the row order
    Color32Bit white = Color4(255, 255, 255, 255).ABGR();
    memcpy(bm.GetData() + (7 * 15 + 7) * 4, &white, 4);

    const Color4 stroke(255, 0, 0, 200);
    bm.Outline(2.0f, stroke, 100);

    EXPECT_EQ(pixelAt(bm, 7, 7), Color4(255, 255, 255, 255)); // glyph pixel stays on top

    Color4 insideRing = pixelAt(bm, 9, 7); // distance 2 = radius -> full stroke alpha
    EXPECT_GT(insideRing.a, 190);
    EXPECT_GT(insideRing.r, 150);
    EXPECT_EQ(insideRing.g, 0);

    Color4 fadeRing = pixelAt(bm, 9, 8); // distance ~2.24 -> stroke alpha faded by ~24%
    EXPECT_GT(fadeRing.a, 100);
    EXPECT_LT(fadeRing.a, 190);

    EXPECT_EQ(pixelAt(bm, 12, 7).a, 0); // out of the stroke reach, untouched
}

TEST(Bitmap, ResizedDownscaleAveragesNeighbors)
{
    auto pixelAt = [](const Bitmap& bm, int x, int y) {
        Color4 c;
        c.SetABGR(*(const Color32Bit*)(bm.GetData() + (y * bm.GetSize().x + x) * 4));
        return c;
    };

    // 2x2 checkerboard collapses into one mid-gray pixel, alpha stays opaque
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(2, 2));
    Color32Bit white = Color4(255, 255, 255, 255).ABGR();
    Color32Bit black = Color4(0, 0, 0, 255).ABGR();
    memcpy(bm.GetData() + 0 * 4, &white, 4);
    memcpy(bm.GetData() + 1 * 4, &black, 4);
    memcpy(bm.GetData() + 2 * 4, &black, 4);
    memcpy(bm.GetData() + 3 * 4, &white, 4);

    auto half = bm.Resized(Vec2I(1, 1));
    ASSERT_TRUE(half);
    EXPECT_EQ(half->GetSize(), Vec2I(1, 1));

    Color4 c = pixelAt(*half, 0, 0);
    EXPECT_NEAR(c.r, 127, 2);
    EXPECT_NEAR(c.g, 127, 2);
    EXPECT_NEAR(c.b, 127, 2);
    EXPECT_EQ(c.a, 255);
}

TEST(Bitmap, ResizedKeepsUniformColorAtAnySize)
{
    auto pixelAt = [](const Bitmap& bm, int x, int y) {
        Color4 c;
        c.SetABGR(*(const Color32Bit*)(bm.GetData() + (y * bm.GetSize().x + x) * 4));
        return c;
    };

    // filled byte-wise (Fill writes ARGB while the reader below decodes ABGR)
    Bitmap bm(PixelFormat::R8G8B8A8, Vec2I(8, 8));
    Color32Bit pixel = Color4(10, 200, 60, 130).ABGR();
    for (int i = 0; i < 8 * 8; i++)
        memcpy(bm.GetData() + i * 4, &pixel, 4);

    auto resized = bm.Resized(Vec2I(3, 5));
    ASSERT_TRUE(resized);
    EXPECT_EQ(resized->GetSize(), Vec2I(3, 5));

    for (int y = 0; y < 5; y++)
    {
        for (int x = 0; x < 3; x++)
            EXPECT_EQ(pixelAt(*resized, x, y), Color4(10, 200, 60, 130)) << x << "," << y;
    }
}

namespace
{
    // y from the bottom, as CopyImage places images
    UInt8* PixelAt(Bitmap& bm, int x, int y)
    {
        return bm.GetData() + ((bm.GetSize().y - 1 - y)*bm.GetSize().x + x)*4;
    }

    void SetPixel(Bitmap& bm, int x, int y, UInt8 r, UInt8 g, UInt8 b)
    {
        UInt8* p = PixelAt(bm, x, y);
        p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
    }

    String PixelText(Bitmap& bm, int x, int y)
    {
        UInt8* p = PixelAt(bm, x, y);
        return String((int)p[0]) + "," + String((int)p[1]) + "," + String((int)p[2]) + "," + String((int)p[3]);
    }
}

// An atlas page repeats the edges of a packed image over its border: a filtered sample at the edge never takes the empty
// space or the neighbour
TEST(Bitmap, CopyImageExtrudedRepeatsEdgesOverBorder)
{
    Bitmap image(PixelFormat::R8G8B8A8, Vec2I(2, 2));
    SetPixel(image, 0, 0, 255, 0, 0);
    SetPixel(image, 1, 0, 0, 255, 0);
    SetPixel(image, 0, 1, 0, 0, 255);
    SetPixel(image, 1, 1, 255, 255, 255);

    Bitmap page(PixelFormat::R8G8B8A8, Vec2I(8, 8));
    page.Fill(Color4(255, 255, 255, 0));
    page.CopyImageExtruded(image, Vec2I(3, 3), 2);

    const String red = "255,0,0,255", green = "0,255,0,255", blue = "0,0,255,255", white = "255,255,255,255";
    EXPECT_EQ(PixelText(page, 3, 3), red);
    EXPECT_EQ(PixelText(page, 4, 3), green);
    EXPECT_EQ(PixelText(page, 3, 4), blue);
    EXPECT_EQ(PixelText(page, 4, 4), white);

    EXPECT_EQ(PixelText(page, 1, 3), red);
    EXPECT_EQ(PixelText(page, 2, 4), blue);
    EXPECT_EQ(PixelText(page, 6, 3), green);
    EXPECT_EQ(PixelText(page, 5, 4), white);
    EXPECT_EQ(PixelText(page, 3, 1), red);
    EXPECT_EQ(PixelText(page, 4, 2), green);
    EXPECT_EQ(PixelText(page, 3, 6), blue);
    EXPECT_EQ(PixelText(page, 4, 5), white);

    EXPECT_EQ(PixelText(page, 1, 1), red);
    EXPECT_EQ(PixelText(page, 6, 1), green);
    EXPECT_EQ(PixelText(page, 1, 6), blue);
    EXPECT_EQ(PixelText(page, 6, 6), white);

    // Past the border the page stays as it was
    EXPECT_EQ(PixelText(page, 0, 3), "255,255,255,0");
    EXPECT_EQ(PixelText(page, 3, 7), "255,255,255,0");
}
