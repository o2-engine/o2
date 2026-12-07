#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Render/Camera.h"
#include "o2/Render/Render.h"
#include "o2/Render/Resources/RenderDataBuffer.h"
#include "o2/Render/Resources/RenderGeometry.h"
#include "o2/Render/Resources/Shader.h"
#include "o2/Render/VectorGraphics/VectorRasterizer.h"
#include "o2/Utils/Bitmap/Bitmap.h"

using namespace o2;

// Persistent geometry stays on the GPU between frames; a vertex shader reads its places from a vertex data buffer

namespace
{
    const Color4 background(96, 96, 96, 255);

    struct Indexes: public RefCounterable
    {
        Vector<VertexIndex> indexes = { 0, 1, 2, 0, 2, 3 };
    };

    Ref<RenderGeometry> MakePersistentQuad(const RectF& rect, const Color4& color)
    {
        auto indexes = mmake<Indexes>();

        auto geometry = mmake<RenderGeometry>();
        geometry->vertices =
        {
            Vertex(rect.left, rect.bottom, color.ABGR(), 0.0f, 0.0f), Vertex(rect.left, rect.top, color.ABGR(), 0.0f, 0.0f),
            Vertex(rect.right, rect.top, color.ABGR(), 0.0f, 0.0f), Vertex(rect.right, rect.bottom, color.ABGR(), 0.0f, 0.0f)
        };
        geometry->indexes = indexes->indexes.Data();
        geometry->trianglesCount = 2;
        geometry->indexesOwner = indexes;
        geometry->persistent = true;
        return geometry;
    }

    Ref<Bitmap> DrawFrame(const Function<void()>& draw, Render::BatchStatistics* statistics = nullptr)
    {
        Ref<Bitmap> bitmap;
        o2Render.CaptureNextFrame([&](const Ref<Bitmap>& captured) { bitmap = captured; });

        o2Render.Begin();
        o2Render.SetCamera(Camera());
        o2Render.Clear(background);
        draw();
        o2Render.End();

        if (statistics)
            *statistics = o2Render.GetBatchStatistics();

        return bitmap;
    }

    Color4 PixelAt(const Ref<Bitmap>& frame, int x, int y)
    {
        Vec2I frameSize = frame->GetSize();
        return VectorRasterizer::GetPixel(*frame, Math::RoundToInt(frameSize.x/2.0f) + x,
                                          Math::RoundToInt(frameSize.y/2.0f) - 1 - y);
    }

    void ExpectColor(const Color4& pixel, const Color4& color, const char* what)
    {
        EXPECT_NEAR(pixel.r, color.r, 2) << what;
        EXPECT_NEAR(pixel.g, color.g, 2) << what;
        EXPECT_NEAR(pixel.b, color.b, 2) << what;
    }

    // A material that moves every vertex by the element of the vertex data given by its texture coordinate u
    Ref<Material> CreateOffsetMaterial()
    {
        const char* vertexSource = R"(
vertex O2RasterizerData vertexShader(uint vertexID [[vertex_id]],
                                     constant O2VertexIn* vertices [[buffer(0)]],
                                     constant O2Uniforms& uniforms [[buffer(1)]],
                                     constant float4* u_data [[buffer(3)]])
{
    O2VertexIn inputVertex = vertices[vertexID];
    float4 offset = u_data[int(inputVertex.texCoord0.x + 0.5)];

    O2RasterizerData output;
    output.position = uniforms.mvpMatrix * float4(inputVertex.x + offset.x, inputVertex.y + offset.y, inputVertex.z, 1.0);
    output.color = o2_unpackColor(inputVertex.color);
    output.texCoords = inputVertex.texCoord0;
    output.normal = inputVertex.normal;
    return output;
}
)";

        const char* fragmentSource = R"(
fragment float4 fragmentShader(O2RasterizerData input [[stage_in]],
                               texture2d<float> u_texture [[texture(0)]],
                               sampler textureSampler [[sampler(0)]])
{
    return input.color;
}
)";

        auto vertexShader = mmake<Shader>();
        auto fragmentShader = mmake<Shader>();
        if (!vertexShader->Compile(vertexSource, Shader::Type::Vertex) ||
            !fragmentShader->Compile(fragmentSource, Shader::Type::Fragment))
        {
            return nullptr;
        }

        auto material = mmake<Material>();
        material->SetVertexShader(vertexShader);
        material->SetFragmentShader(fragmentShader);
        material->SetBlendMode(BlendMode::Normal);
        material->Build();

        return material->IsReady() ? material : nullptr;
    }

    class PersistentGeometryDraw: public ::testing::TestWithParam<bool>
    {
    public:
        void SetUp() override
        {
            wasMultithreaded = o2Render.IsMultithreadedRenderEnabled();
            o2Render.SetMultithreadedRenderEnabled(GetParam());
        }

        void TearDown() override
        {
            o2Render.SetMultithreadedRenderEnabled(wasMultithreaded);
        }

        bool wasMultithreaded = false;
    };
}

TEST_P(PersistentGeometryDraw, DrawsFromItsGPUCopyAndFollowsChanges)
{
    auto quad = MakePersistentQuad(RectF(-30, 20, -10, 0), Color4::Red());
    auto draw = [&]() { o2Render.DrawGeometry(quad, nullptr, TextureRef()); };

    Render::BatchStatistics statistics;
    auto frame = DrawFrame(draw, &statistics);
    ASSERT_TRUE(frame);
    ExpectColor(PixelAt(frame, -20, 10), Color4::Red(), "the quad is drawn");
    ExpectColor(PixelAt(frame, 10, 10), background, "nothing next to it");
    EXPECT_EQ(statistics.vertices, 4u);
    ASSERT_TRUE(quad->gpuData) << "the platform keeps a copy of it";

    RefCounterable* copy = quad->gpuData.Get();
    frame = DrawFrame(draw);
    ASSERT_TRUE(frame);
    ExpectColor(PixelAt(frame, -20, 10), Color4::Red(), "the next frame draws it again");
    EXPECT_EQ(quad->gpuData.Get(), copy) << "the same copy is used";

    for (auto& vertex : quad->vertices)
    {
        vertex.color = Color4::Green().ABGR();
        vertex.x += 30.0f;
    }

    quad->OnChanged();
    frame = DrawFrame(draw);
    ASSERT_TRUE(frame);
    ExpectColor(PixelAt(frame, 10, 10), Color4::Green(), "the changed geometry is uploaded again");
    ExpectColor(PixelAt(frame, -20, 10), background, "and its old place is empty");
}

TEST_P(PersistentGeometryDraw, ComesBetweenCopiedBatchesInOrder)
{
    auto quad = MakePersistentQuad(RectF(-10, 10, 10, -10), Color4::Blue());
    Vertex under[] = { Vertex(-30.0f, -30.0f, Color4::Red().ABGR(), 0.0f, 0.0f), Vertex(-30.0f, 30.0f, Color4::Red().ABGR(), 0.0f, 0.0f),
                       Vertex(30.0f, 30.0f, Color4::Red().ABGR(), 0.0f, 0.0f), Vertex(30.0f, -30.0f, Color4::Red().ABGR(), 0.0f, 0.0f) };
    Vertex over[] = { Vertex(-5.0f, -5.0f, Color4::Green().ABGR(), 0.0f, 0.0f), Vertex(-5.0f, 5.0f, Color4::Green().ABGR(), 0.0f, 0.0f),
                      Vertex(5.0f, 5.0f, Color4::Green().ABGR(), 0.0f, 0.0f), Vertex(5.0f, -5.0f, Color4::Green().ABGR(), 0.0f, 0.0f) };
    VertexIndex indexes[] = { 0, 1, 2, 0, 2, 3 };

    auto frame = DrawFrame([&]()
    {
        o2Render.DrawBuffer(PrimitiveType::Polygon, under, 4, indexes, 2, nullptr, TextureRef());
        o2Render.DrawGeometry(quad, nullptr, TextureRef());
        o2Render.DrawBuffer(PrimitiveType::Polygon, over, 4, indexes, 2, nullptr, TextureRef());
    });

    ASSERT_TRUE(frame);
    ExpectColor(PixelAt(frame, 20, 20), Color4::Red(), "the batch under it");
    ExpectColor(PixelAt(frame, 8, 8), Color4::Blue(), "the persistent geometry over it");
    ExpectColor(PixelAt(frame, 0, 0), Color4::Green(), "the batch after it on top");
}

TEST_P(PersistentGeometryDraw, VertexShaderReadsItsPlaceFromTheData)
{
    auto material = CreateOffsetMaterial();
    if (!material)
        GTEST_SKIP() << "the inline Metal test material is unavailable on this platform";

    // Two quads at the middle; the u of a vertex picks its element of the data
    auto quads = MakePersistentQuad(RectF(-5, 5, 5, -5), Color4::Red());
    auto second = MakePersistentQuad(RectF(-5, 5, 5, -5), Color4::Green());
    for (auto& vertex : second->vertices)
        vertex.tu = 1.0f;

    auto data = mmake<RenderDataBuffer>();
    data->Resize(2);
    float* first = data->GetElement(0);
    first[0] = -30.0f;
    first[1] = 0.0f;
    float* next = data->GetElement(1);
    next[0] = 30.0f;
    next[1] = 20.0f;
    data->OnChanged();

    auto draw = [&]()
    {
        o2Render.SetVertexDataBuffer(data);
        o2Render.DrawGeometry(quads, material, TextureRef());
        o2Render.DrawGeometry(second, material, TextureRef());
        o2Render.SetVertexDataBuffer(nullptr);
    };

    auto frame = DrawFrame(draw);
    ASSERT_TRUE(frame);
    ExpectColor(PixelAt(frame, -30, 0), Color4::Red(), "the first quad is where its element says");
    ExpectColor(PixelAt(frame, 30, 20), Color4::Green(), "the second one too");
    ExpectColor(PixelAt(frame, 0, 0), background, "none is left at the middle");

    data->GetElement(0)[1] = -20.0f;
    data->OnChanged();
    frame = DrawFrame(draw);
    ASSERT_TRUE(frame);
    ExpectColor(PixelAt(frame, -30, -20), Color4::Red(), "a changed element moves its quad");
    ExpectColor(PixelAt(frame, -30, 0), background, "away from its old place");
}

INSTANTIATE_TEST_SUITE_P(Render, PersistentGeometryDraw, ::testing::Values(false, true),
                         [](const ::testing::TestParamInfo<bool>& info) { return info.param ? "Threaded" : "Direct"; });
