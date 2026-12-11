#include "o2/stdafx.h"
#include "o2/Render/Render.h"

#include "o2/Application/Application.h"
#include "o2/Application/Input.h"
#include "o2/Assets/AssetInfo.h"
#include "o2/Assets/Assets.h"
#include "o2/Assets/Types/AtlasAsset.h"
#include "o2/Assets/Types/FontAsset.h"
#include "o2/Assets/Types/FontStyleAsset.h"
#include "o2/Assets/Types/ImageAsset.h"
#include "o2/Assets/Types/VectorImageAsset.h"
#include "o2/Assets/Types/MaterialAsset.h"
#include "o2/Assets/Types/ShaderAsset.h"
#include "o2/Integration.h"
#include "o2/Render/Text/Font.h"
#include "o2/Render/Resources/Material.h"
#include "o2/Render/Meshes/Mesh.h"
#include "o2/Render/Resources/Shader.h"
#include "o2/Render/Sprite.h"
#include "o2/Render/Resources/Texture.h"
#include "o2/Utils/Debug/Debug.h"
#include "o2/Utils/Debug/Log/LogStream.h"
#include "o2/Utils/Editor/EditorScope.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/Math/Geometry.h"
#include "o2/Utils/Math/Interpolation.h"

namespace o2
{
	DECLARE_SINGLETON(Render);

	FORWARD_REF_IMPL(AtlasAsset);

	Render::Render(RefCounter* refCounter):
		Singleton<Render>(refCounter)
	{
		mLog = mmake<LogStream>("Render");
		o2Debug.GetLog()->BindStream(mLog);

		InitializePlatform();

		mResolution = o2Integration.GetContentSize();
		mMaxTextureSize = GetPlatformMaxTextureSize();
		mDPI = GetPlatformDPI();

		InitializeDefaultMaterial();
		InitializeWhiteTexture();
		InitializeFreeType();
		InitializeLinesIndexBuffer();
		InitializeLinesTextures();

		if (IsDevMode())
			o2Assets.onAssetsRebuilt += MakeFunction(this, &Render::OnAssetsRebuilt);

#if IS_EDITOR
		o2Application.onActivated += MakeFunction(this, &Render::ReloadAssetsOnActivation);
#endif

		mReady = true;
	}

	Render::~Render()
	{
		if (!mReady)
			return;

		mSolidLineTexture = nullptr;
		mDashLineTexture = nullptr;

		mCurrentMaterial = nullptr;
		mDefaultMaterial = nullptr;

		for (auto& font : mFonts)
			font->ReleaseRenderResources();

		DeinitializePlatform();

		auto fontsToDelete = mFonts;
		mFonts.Clear();
		fontsToDelete.Clear();

		auto texturesToDelete = mTextures;
		mTextures.Clear();
		texturesToDelete.Clear();

		DeinitializeFreeType();

		mReady = false;
	}

	void Render::InitializeWhiteTexture()
	{
		Bitmap whiteBitmap(PixelFormat::R8G8B8A8, Vec2I(16, 16));
		whiteBitmap.Fill(Color4::White());
		mWhiteTexture = TextureRef(whiteBitmap);
	}

	void Render::InitializeLinesTextures()
	{
		mSolidLineTexture = TextureRef::Null();

		Bitmap bitmap(PixelFormat::R8G8B8A8, Vec2I(32, 32));
		bitmap.Fill(Color4(255, 255, 255, 255));
		bitmap.FillRect(0, 32, 16, 0, Color4(255, 255, 255, 0));
		mDashLineTexture = mmake<Texture>(bitmap);
		// Default ClampToEdge wrap collapses the dash UV (which ramps from 0 to
		// segLength/32 along the line) into a single solid block past U=1. Repeat
		// makes the 32-px transparent/white pattern actually tile along the line.
		mDashLineTexture->SetWrap(Texture::Wrap::Repeat);
	}

	void Render::InitializeLinesIndexBuffer()
	{
		mHardLinesIndexData = mnew VertexIndex[USHRT_MAX];

		for (UInt i = 0; i < USHRT_MAX / 2; i++)
		{
			mHardLinesIndexData[i * 2] = i;
			mHardLinesIndexData[i * 2 + 1] = i + 1;
		}
	}

	void Render::InitializeFreeType()
	{
		FT_Error error = FT_Init_FreeType(&mFreeTypeLib);
		if (error)
			mLog->Out("Failed to initialize FreeType: %i", error);
	}

	void Render::DeinitializeFreeType()
	{
		FT_Done_FreeType(mFreeTypeLib);
	}

	void Render::InitializeDefaultMaterial()
	{
		PlatformInitializeDefaultMaterial();
	}

	void Render::Begin()
	{
		PROFILE_SAMPLE_FUNC();

		if (!mReady)
			return;

		if (mMultithreadedRender)
		{
			if (!mRenderThread.IsRunning())
				mRenderThread.Start();

			// Rendezvous: wait for the render thread to finish the previous frame before reusing the buffers
			{
				PROFILE_SAMPLE("Render: wait for the render thread");
				mRenderThread.WaitFrameDone();
			}
			mCommandBuffer.Reset();
		}

		ReleaseBatchGeometries();

		mCurrentDrawTexture = nullptr;
		mPersistentGeometry = nullptr;
		mVertexDataBuffer = nullptr;
		mBatchDataBuffer = nullptr;
		mLastDrawVertex = 0;
		mLastDrawIdx = 0;
		mTrianglesCount = 0;
		mFrameTrianglesCount = 0;
		mFrameIndex++;
		mRetainedBatchSlotIdx = 0;
		mDrawCallsCount = 0;
		mBatchStatistics = BatchStatistics();
		mSceneDrawCallsCount = 0;
		mSceneTrianglesCount = 0;
		mCurrentPrimitiveType = PrimitiveType::Polygon;
		mCurrentBatchVertexType = Vertex::Type();
		mDrawingDepth = 0.0f;
		mClippingEverything = false;

		mScissorInfos.Clear();
		mStackScissors.Clear();

		BindMaterial(mDefaultMaterial);

		if (mMultithreadedRender)
			PlatformBeginRecording(); // PlatformBegin itself runs on the render thread now
		else
			PlatformBegin();

		mDepthTestEnabled = false;
		mDepthWriteEnabled = true;
		PlatformSetDepthTest(false, true);

		SetupViewMatrix(mResolution);
		UpdateCameraTransforms();

		if (!mCaptureCallback.IsEmpty())
		{
			mCaptureTarget = TextureRef(mResolution, TextureFormat::R8G8B8A8, Texture::Usage::RenderTarget);
			BindRenderTexture(mCaptureTarget);
		}

		preRender();

		if (IsRenderDrawCallsDebugEnabled())
			mLog->OutStr("==== New Frame ====");
	}

	void Render::DrawBuffer(PrimitiveType primitiveType, const Vertex* vertices, UInt verticesCount,
							VertexIndex* indexes, UInt elementsCount,
							const Ref<Material>& material, const TextureRef& overrideTexture, const RectI& texSrcRect /*= RectI()*/,
							bool allowVertexConversion /*= false*/)
	{
		DrawBuffer(primitiveType, reinterpret_cast<const UInt8*>(vertices), verticesCount,
				   Vertex::Type(), indexes, elementsCount, material, overrideTexture,
				   texSrcRect, allowVertexConversion);
	}

	void Render::DrawBuffer(PrimitiveType primitiveType, const UInt8* vertices, UInt verticesCount, const VertexType& vertexType,
							VertexIndex* indexes, UInt elementsCount,
							const Ref<Material>& material, const TextureRef& overrideTexture, const RectI& texSrcRect /*= RectI()*/,
							bool allowVertexConversion /*= false*/)
	{
		DrawBuffer(primitiveType, vertices, verticesCount, vertexType, indexes, elementsCount, material, overrideTexture,
				   texSrcRect, allowVertexConversion, nullptr);
	}

	void Render::DrawGeometry(const Ref<RenderGeometry>& geometry, const Ref<Material>& material)
	{
		if (!geometry || geometry->vertices.IsEmpty() || geometry->trianglesCount == 0 || !geometry->indexes)
			return;

		DrawBuffer(PrimitiveType::Polygon, reinterpret_cast<const UInt8*>(geometry->vertices.Data()),
				   (UInt)geometry->vertices.Count(), Vertex::Type(), const_cast<VertexIndex*>(geometry->indexes),
				   geometry->trianglesCount, material, TextureRef(), RectI(), true, &geometry);
	}

	void Render::DrawGeometry(const Ref<RenderGeometry>& geometry, const Ref<Material>& material, const TextureRef& texture)
	{
		if (!geometry || geometry->vertices.IsEmpty() || geometry->trianglesCount == 0 || !geometry->indexes)
			return;

		if (geometry->persistent && DrawPersistentGeometry(geometry, material, texture))
			return;

		DrawBuffer(PrimitiveType::Polygon, reinterpret_cast<const UInt8*>(geometry->vertices.Data()),
				   (UInt)geometry->vertices.Count(), Vertex::Type(), const_cast<VertexIndex*>(geometry->indexes),
				   geometry->trianglesCount, material, texture, RectI(), true, &geometry);
	}

	bool Render::DrawPersistentGeometry(const Ref<RenderGeometry>& geometry, const Ref<Material>& material,
										const TextureRef& texture)
	{
		if (!mReady || mDebugDrawMode != DebugDrawMode::Normal)
			return false;

		Ref<Material> drawMaterial;
		if (material && IsMaterialCompatibleWithCurrentTargets(material))
			drawMaterial = material;
		else
			drawMaterial = mOverrideMaterial ? mOverrideMaterial : mDefaultMaterial;

		if (!drawMaterial)
			return false;

		mDrawingDepth += 1.0f;
		if (mClippingEverything)
			return true;

		// The platform's own layout of a plain vertex: the geometry is uploaded in it once, not per material
		VertexType vertexType = PlatformResolveBatchVertexType(Vertex::Type(), nullptr);

		DrawPrimitives();

		mCurrentDrawTexture = texture ? texture : drawMaterial->GetTexture();
		mCurrentPrimitiveType = PrimitiveType::Polygon;
		mCurrentBatchVertexType = vertexType;
		BindMaterial(drawMaterial);
		mBatchDataBuffer = mVertexDataBuffer;

		mPersistentGeometry = geometry;
		mLastDrawVertex = (UInt)geometry->vertices.Count();
		mLastDrawIdx = geometry->trianglesCount*3;
		mTrianglesCount += geometry->trianglesCount;
		mBatchStatistics.drawBuffers++;
		mBatchStatistics.vertices += mLastDrawVertex;

		DrawPrimitives();
		mPersistentGeometry = nullptr;
		return true;
	}

	void Render::SetVertexDataBuffer(const Ref<RenderDataBuffer>& buffer)
	{
		mVertexDataBuffer = buffer;
	}

	const Ref<RenderDataBuffer>& Render::GetVertexDataBuffer() const
	{
		return mVertexDataBuffer;
	}

	void Render::FillPersistentVertices(const RenderGeometry& geometry, const VertexType& type, bool flipV, UInt8* out)
	{
		size_t stride = type.GetStride();
		size_t colorOffset = type.GetParamOffset(VertexParam::Color);
		size_t uvOffset = type.GetParamOffset(VertexParam::TexCoord0);
		size_t normalOffset = type.GetParamOffset(VertexParam::Normal);
		bool hasColor = type.HasParam(VertexParam::Color), hasUV = type.HasParam(VertexParam::TexCoord0);
		bool hasNormal = type.HasParam(VertexParam::Normal);

		memset(out, 0, stride*(size_t)geometry.vertices.Count());
		for (int i = 0; i < geometry.vertices.Count(); i++)
		{
			const Vertex& source = geometry.vertices[i];
			UInt8* vertex = out + stride*(size_t)i;
			float position[3] = { source.x, source.y, source.z };
			memcpy(vertex + type.GetParamOffset(VertexParam::Position), position, sizeof(position));

			if (hasColor)
				memcpy(vertex + colorOffset, &source.color, sizeof(source.color));

			if (hasUV)
			{
				float uv[2] = { source.tu, flipV ? 1.0f - source.tv : source.tv };
				memcpy(vertex + uvOffset, uv, sizeof(uv));
			}

			if (hasNormal)
			{
				float normal[3] = { source.nx, source.ny, source.nz };
				memcpy(vertex + normalOffset, normal, sizeof(normal));
			}
		}
	}

	void Render::DrawBuffer(PrimitiveType primitiveType, const UInt8* vertices, UInt verticesCount, const VertexType& vertexType,
							VertexIndex* indexes, UInt elementsCount,
							const Ref<Material>& material, const TextureRef& overrideTexture, const RectI& texSrcRect,
							bool allowVertexConversion, const Ref<RenderGeometry>* geometry)
	{
		if (!mReady)
			return;

		mDrawingDepth += 1.0f;

		if (mClippingEverything)
			return;

		if (mDebugDrawMode != DebugDrawMode::Normal && !mDrawingDebugBuffer && primitiveType != PrimitiveType::Line)
		{
			DrawBufferInDebugMode(vertices, verticesCount, vertexType, indexes, elementsCount);
			return;
		}

		UInt indexesCount;
		if (primitiveType == PrimitiveType::Line)
			indexesCount = elementsCount * 2;
		else
			indexesCount = elementsCount * 3;

		// The draw call material wins only when it targets the currently bound attachments:
		// pass-specific content (custom G-buffer materials) beats the pass override, while
		// incompatible materials fall back to the override or the default one
		Ref<Material> drawMaterial;
		if (material && IsMaterialCompatibleWithCurrentTargets(material))
			drawMaterial = material;
		else
			drawMaterial = mOverrideMaterial ? mOverrideMaterial : mDefaultMaterial;

		if (!drawMaterial)
		{
			mLog->Error("DrawBuffer skipped: no material is available for the current draw call");
			return;
		}

		// Skinned vertex layout can be consumed only by skinned-aware shaders: when the resolved
		// material (e.g. a pass override) doesn't support it, the draw is skipped
		if (vertexType.HasParam(VertexParam::BoneIndices) && !drawMaterial->IsVertexLayoutSkinned())
		{
			if (!mSkinnedMaterialMismatchWarned)
			{
				mLog->Warning("Skinned geometry draw skipped: current material doesn't support the skinned vertex layout");
				mSkinnedMaterialMismatchWarned = true;
			}

			return;
		}

		TextureRef texture = overrideTexture ? overrideTexture : drawMaterial->GetTexture();

		// Determine batch vertex type: expand with extra texcoords if material needs them
		VertexType batchVertexType = PlatformResolveBatchVertexType(vertexType, drawMaterial);

		// Geometry bigger than the batch buffers is split into re-indexed chunks
		UInt vertexCapacity = (UInt)(mVertexBufferByteSize/batchVertexType.GetStride());
		if (verticesCount >= vertexCapacity || indexesCount >= mIndexBufferSize)
		{
			DrawBufferChunked(primitiveType, vertices, verticesCount, vertexType, indexes, elementsCount,
							  material, overrideTexture, texSrcRect, allowVertexConversion, vertexCapacity);
			return;
		}

		if (CheckBatchBreak(texture, primitiveType, drawMaterial, batchVertexType, verticesCount, indexesCount,
							geometry != nullptr))
		{
			DrawPrimitives();

			mCurrentDrawTexture = texture;
			mCurrentPrimitiveType = primitiveType;
			mCurrentBatchVertexType = batchVertexType;
			mBatchDataBuffer = mVertexDataBuffer;

			BindMaterial(drawMaterial);
		}

		// Buffer overrun guard: oversized geometry must have been chunked above
		if (mLastDrawVertex + verticesCount >= vertexCapacity || mLastDrawIdx + indexesCount >= mIndexBufferSize)
		{
			mLog->Error("DrawBuffer skipped: batch buffers overflow");
			return;
		}

		// Retained geometry is copied when the batch is closed, if the previous frame has not recorded the same one
		if (geometry)
		{
			mBatchGeometries.Add(*geometry);
			(*geometry)->mQueuedCount++;
		}
		else
			UploadBuffers(vertices, verticesCount, vertexType, indexes, indexesCount, texSrcRect, texture, allowVertexConversion);

		mLastDrawVertex += verticesCount;
		mLastDrawIdx += indexesCount;

		mBatchStatistics.drawBuffers++;
		mBatchStatistics.vertices += verticesCount;

		if (primitiveType != PrimitiveType::Line)
			mTrianglesCount += elementsCount;
	}

	void Render::SetDebugDrawMode(DebugDrawMode mode, const Color4& color /*= Color4::White()*/)
	{
		mDebugDrawMode = mode;
		mDebugDrawColor = color;
	}

	Render::DebugDrawMode Render::GetDebugDrawMode() const
	{
		return mDebugDrawMode;
	}

	void Render::DrawBufferInDebugMode(const UInt8* vertices, UInt verticesCount, const VertexType& vertexType,
									   VertexIndex* indexes, UInt trianglesCount)
	{
		if (!vertexType.HasParam(VertexParam::Position))
			return;

		size_t stride = vertexType.GetStride();
		size_t positionOffset = vertexType.GetParamOffset(VertexParam::Position);
		Color32Bit color = mDebugDrawColor.ABGR();

		mDebugVertices.resize(verticesCount);
		for (UInt i = 0; i < verticesCount; i++)
		{
			const float* position = reinterpret_cast<const float*>(vertices + i*stride + positionOffset);
			mDebugVertices[i] = Vertex(position[0], position[1], position[2], color, 0.0f, 0.0f);
		}

		mDrawingDebugBuffer = true;

		if (mDebugDrawMode == DebugDrawMode::Wireframe)
		{
			mDebugIndexes.resize((size_t)trianglesCount*6);
			for (UInt i = 0; i < trianglesCount; i++)
			{
				VertexIndex a = indexes[i*3], b = indexes[i*3 + 1], c = indexes[i*3 + 2];
				VertexIndex* line = mDebugIndexes.data() + (size_t)i*6;
				line[0] = a; line[1] = b; line[2] = b; line[3] = c; line[4] = c; line[5] = a;
			}

			DrawBuffer(PrimitiveType::Line, reinterpret_cast<const UInt8*>(mDebugVertices.data()), verticesCount,
					   Vertex::Type(), mDebugIndexes.data(), trianglesCount*3, mDefaultMaterial, TextureRef(), RectI(),
					   false, nullptr);
		}
		else
		{
			if (!mOverdrawMaterial)
			{
				mOverdrawMaterial = mmake<Material>();
				mOverdrawMaterial->SetBlendMode(BlendMode::Add);
			}

			DrawBuffer(PrimitiveType::Polygon, reinterpret_cast<const UInt8*>(mDebugVertices.data()), verticesCount,
					   Vertex::Type(), indexes, trianglesCount, mOverdrawMaterial, TextureRef(), RectI(), false, nullptr);
		}

		mDrawingDebugBuffer = false;
	}

	void Render::DrawBufferChunked(PrimitiveType primitiveType, const UInt8* vertices, UInt verticesCount,
								   const VertexType& vertexType, VertexIndex* indexes, UInt elementsCount,
								   const Ref<Material>& material, const TextureRef& overrideTexture,
								   const RectI& texSrcRect, bool allowVertexConversion, UInt vertexCapacity)
	{
		UInt indicesPerElement = primitiveType == PrimitiveType::Line ? 2 : 3;
		size_t srcStride = vertexType.GetStride();

		UInt maxChunkVertices = vertexCapacity - 1;
		UInt maxChunkIndices = mIndexBufferSize - 1;

		static std::vector<UInt8> chunkVertices;
		static std::vector<VertexIndex> chunkIndexes;
		static std::vector<int> vertexRemap;

		chunkVertices.resize((size_t)maxChunkVertices*srcStride);
		chunkIndexes.resize(maxChunkIndices);
		vertexRemap.assign(verticesCount, -1);

		UInt chunkVertexCount = 0, chunkIndexCount = 0;

		auto flushChunk = [&]()
		{
			if (chunkIndexCount == 0)
				return;

			DrawBuffer(primitiveType, chunkVertices.data(), chunkVertexCount, vertexType,
					   chunkIndexes.data(), chunkIndexCount/indicesPerElement, material, overrideTexture,
					   texSrcRect, allowVertexConversion);

			chunkVertexCount = 0;
			chunkIndexCount = 0;
			std::fill(vertexRemap.begin(), vertexRemap.end(), -1);
		};

		UInt totalIndexes = elementsCount*indicesPerElement;
		for (UInt i = 0; i + indicesPerElement <= totalIndexes; i += indicesPerElement)
		{
			if (chunkIndexCount + indicesPerElement > maxChunkIndices ||
				chunkVertexCount + indicesPerElement > maxChunkVertices)
			{
				flushChunk();
			}

			for (UInt j = 0; j < indicesPerElement; j++)
			{
				VertexIndex sourceIndex = indexes[i + j];
				if (sourceIndex >= verticesCount)
					continue;

				int mapped = vertexRemap[sourceIndex];
				if (mapped < 0)
				{
					mapped = (int)chunkVertexCount;
					memcpy(&chunkVertices[(size_t)chunkVertexCount*srcStride], vertices + (size_t)sourceIndex*srcStride, srcStride);
					vertexRemap[sourceIndex] = mapped;
					chunkVertexCount++;
				}

				chunkIndexes[chunkIndexCount++] = (VertexIndex)mapped;
			}
		}

		flushChunk();
	}

	bool Render::CheckBatchBreak(const TextureRef& texture, PrimitiveType primitiveType,
								 const Ref<Material>& material, const VertexType& batchVertexType,
								 UInt verticesCount, UInt indexesCount, bool retainedGeometry)
	{
		size_t materialHash = material ? material->GetHash() : 0;
		size_t currentBatchMaterialHash = mCurrentMaterial ? mCurrentMaterial->GetHash() : 0;

		size_t batchStride = batchVertexType.GetStride();
		UInt effectiveVertexCapacity = (UInt)(mVertexBufferByteSize / batchStride);

		UInt* reason = nullptr;
		if (mCurrentDrawTexture != texture)
			reason = &mBatchStatistics.textureBreaks;
		else if (currentBatchMaterialHash != materialHash)
			reason = &mBatchStatistics.materialBreaks;
		else if (mCurrentPrimitiveType != primitiveType)
			reason = &mBatchStatistics.primitiveBreaks;
		else if (mCurrentBatchVertexType != batchVertexType)
			reason = &mBatchStatistics.vertexTypeBreaks;
		else if (mLastDrawVertex + verticesCount >= effectiveVertexCapacity || mLastDrawIdx + indexesCount >= mIndexBufferSize)
			reason = &mBatchStatistics.capacityBreaks;
		else if (mLastDrawVertex > 0 && retainedGeometry == mBatchGeometries.IsEmpty())
			reason = &mBatchStatistics.geometryBreaks;
		else if (mBatchDataBuffer != mVertexDataBuffer)
			reason = &mBatchStatistics.materialBreaks;

		if (!reason)
			return false;

		// An empty batch is not closed, only retargeted
		if (mLastDrawVertex > 0)
			(*reason)++;

		return true;
	}

	VertexType Render::ResolveBatchVertexTypeByMaterial(const VertexType& sourceVertexType,
											 const Ref<Material>& material) const
	{
		VertexType batchVertexType = sourceVertexType;

		int materialTexChannels = material ? material->GetTotalTextureChannelsCount() : 1;
		if (materialTexChannels > 1 && !batchVertexType.HasParam(VertexParam::TexCoord1))
			batchVertexType = Vertex2Tex::Type();

		if (materialTexChannels > 2 && !batchVertexType.HasParam(VertexParam::TexCoord2))
			batchVertexType = Vertex3Tex::Type();

		return batchVertexType;
	}

	void Render::UploadBuffers(const UInt8* vertices, UInt verticesCount, const VertexType& srcVertexType,
							   VertexIndex* indexes, UInt indexesCount, const RectI& texSrcRect,
							   const TextureRef& texture, bool allowVertexConversion)
	{
		size_t srcStride = srcVertexType.GetStride();
		size_t dstStride = mCurrentBatchVertexType.GetStride();
		bool needsUVRemap = (texSrcRect != RectI()) && texture;

		int materialTexChannels = mCurrentMaterial ? mCurrentMaterial->GetTotalTextureChannelsCount() : 1;
		int srcTexCoords = srcVertexType.GetTexCoordsCount();
		bool needsConversion = srcTexCoords < materialTexChannels;

		if (needsConversion)
		{
			Assert(allowVertexConversion, "Vertex type has fewer texcoord sets than material requires, and conversion is not allowed");
		}

		if (srcVertexType == mCurrentBatchVertexType && !needsUVRemap)
		{
			memcpy(&mVertexData[mLastDrawVertex * dstStride], vertices, srcStride * verticesCount);
		}
		else if (srcVertexType == Vertex::Type() && mCurrentBatchVertexType == Vertex3Tex::Type() &&
				 !needsUVRemap && (!mCurrentMaterial || mCurrentMaterial->GetTextureSamplers().IsEmpty()))
		{
			// Expand Metal's common Vertex layout directly.
			const Vertex* src = reinterpret_cast<const Vertex*>(vertices);
			Vertex3Tex* dst = reinterpret_cast<Vertex3Tex*>(&mVertexData[mLastDrawVertex * dstStride]);
			for (UInt i = 0; i < verticesCount; i++)
			{
				dst[i].x = src[i].x;
				dst[i].y = src[i].y;
				dst[i].z = src[i].z;
				dst[i].color = src[i].color;
				dst[i].tu = dst[i].tu2 = dst[i].tu3 = src[i].tu;
				dst[i].tv = dst[i].tv2 = dst[i].tv3 = src[i].tv;
				dst[i].nx = src[i].nx;
				dst[i].ny = src[i].ny;
				dst[i].nz = src[i].nz;
			}
		}
		else
		{
			bool srcHasUV = srcVertexType.HasParam(VertexParam::TexCoord0);
			size_t srcUVOffset = srcHasUV ? srcVertexType.GetParamOffset(VertexParam::TexCoord0) : 0;

			Vec2F primaryInvTexSize(1.0f, 1.0f);
			if (texture)
			{
				Vec2F texSize = texture->GetSize();
				primaryInvTexSize.Set(1.0f / texSize.x, 1.0f / texSize.y);
			}

			static const Vector<TextureSampler> emptySamplers;
			const auto& samplers = mCurrentMaterial ? mCurrentMaterial->GetTextureSamplers() : emptySamplers;

			// Layout offsets and sampler rects are the same for every vertex of the batch, and resolving
			// them per vertex (through the vertex type's offset function) costs more than the copying
			bool copyPosition = mCurrentBatchVertexType.HasParam(VertexParam::Position) &&
				srcVertexType.HasParam(VertexParam::Position);
			size_t dstPositionOffset = copyPosition ? mCurrentBatchVertexType.GetParamOffset(VertexParam::Position) : 0;
			size_t srcPositionOffset = copyPosition ? srcVertexType.GetParamOffset(VertexParam::Position) : 0;

			bool copyColor = mCurrentBatchVertexType.HasParam(VertexParam::Color) &&
				srcVertexType.HasParam(VertexParam::Color);
			size_t dstColorOffset = copyColor ? mCurrentBatchVertexType.GetParamOffset(VertexParam::Color) : 0;
			size_t srcColorOffset = copyColor ? srcVertexType.GetParamOffset(VertexParam::Color) : 0;

			bool copyNormal = mCurrentBatchVertexType.HasParam(VertexParam::Normal) &&
				srcVertexType.HasParam(VertexParam::Normal);
			size_t dstNormalOffset = copyNormal ? mCurrentBatchVertexType.GetParamOffset(VertexParam::Normal) : 0;
			size_t srcNormalOffset = copyNormal ? srcVertexType.GetParamOffset(VertexParam::Normal) : 0;

			bool dstHasUV = mCurrentBatchVertexType.HasParam(VertexParam::TexCoord0);
			size_t dstUVOffset = dstHasUV ? mCurrentBatchVertexType.GetParamOffset(VertexParam::TexCoord0) : 0;

			struct SamplerUV
			{
				size_t dstOffset;
				RectI  srcRect;
				Vec2F  invTexSize;
				bool   remap;
			};

			static const UInt texCoordParams[] = { VertexParam::TexCoord1, VertexParam::TexCoord2 };
			SamplerUV samplerUVs[2];
			int samplerUVsCount = 0;

			for (int s = 0; s < samplers.Count() && s < 2; s++)
			{
				if (!mCurrentBatchVertexType.HasParam(texCoordParams[s]))
					continue;

				SamplerUV& samplerUV = samplerUVs[samplerUVsCount++];
				samplerUV.dstOffset = mCurrentBatchVertexType.GetParamOffset(texCoordParams[s]);
				samplerUV.srcRect = samplers[s].GetSrcRect();
				samplerUV.invTexSize.Set(1.0f, 1.0f);
				samplerUV.remap = samplerUV.srcRect != RectI();

				if (samplerUV.remap)
				{
					if (TextureRef samplerTex = samplers[s].GetTexture())
					{
						Vec2F sz = samplerTex->GetSize();
						samplerUV.invTexSize.Set(1.0f/sz.x, 1.0f/sz.y);
					}
				}
			}

			UInt8* dst = &mVertexData[mLastDrawVertex * dstStride];

			for (UInt i = 0; i < verticesCount; i++)
			{
				const UInt8* srcVtx = vertices + i * srcStride;
				UInt8* dstVtx = dst + i * dstStride;

				if (copyPosition)
				{
					memcpy(dstVtx + dstPositionOffset, srcVtx + srcPositionOffset,
						   VertexParam::ParamSize(VertexParam::Position));
				}

				if (copyColor)
				{
					memcpy(dstVtx + dstColorOffset, srcVtx + srcColorOffset,
						   VertexParam::ParamSize(VertexParam::Color));
				}

				float srcU = 0.0f, srcV = 0.0f;
				if (srcHasUV)
				{
					srcU = *(const float*)(srcVtx + srcUVOffset);
					srcV = *(const float*)(srcVtx + srcUVOffset + sizeof(float));
				}

				// TexCoord0: remap through primary texture srcRect
				if (dstHasUV)
				{
					float* dstUV = (float*)(dstVtx + dstUVOffset);
					if (needsUVRemap)
						RemapUV(srcU, srcV, texSrcRect, primaryInvTexSize, dstUV[0], dstUV[1]);
					else
					{
						dstUV[0] = srcU;
						dstUV[1] = srcV;
					}
				}

				// TexCoord1, TexCoord2: remap through additional sampler srcRects
				for (int s = 0; s < samplerUVsCount; s++)
				{
					const SamplerUV& samplerUV = samplerUVs[s];
					float* dstUV = (float*)(dstVtx + samplerUV.dstOffset);

					if (samplerUV.remap)
						RemapUV(srcU, srcV, samplerUV.srcRect, samplerUV.invTexSize, dstUV[0], dstUV[1]);
					else
					{
						dstUV[0] = srcU;
						dstUV[1] = srcV;
					}
				}

				if (copyNormal)
				{
					memcpy(dstVtx + dstNormalOffset, srcVtx + srcNormalOffset,
						   VertexParam::ParamSize(VertexParam::Normal));
				}
			}
		}

		// Locals: the stores through the index pointer would make the members reload at every index
		VertexIndex* dstIndexes = mVertexIndexData + mLastDrawIdx;
		VertexIndex firstVertex = (VertexIndex)(mVertexBufferIdx + mLastDrawVertex);
		for (UInt i = 0; i < indexesCount; i++)
			dstIndexes[i] = firstVertex + indexes[i];
	}

	void Render::RemapUV(float srcU, float srcV, const RectI& srcRect,
						 const Vec2F& invTexSize, float& outU, float& outV)
	{
		float u0 = srcRect.left * invTexSize.x;
		float v0 = srcRect.top * invTexSize.y;
		float u1 = srcRect.right * invTexSize.x;
		float v1 = srcRect.bottom * invTexSize.y;

		outU = u0 + srcU * (u1 - u0);
		outV = 1.0f - (v1 - srcV * (v1 - v0));
	}

	void Render::DrawPrimitives()
	{
		PROFILE_SAMPLE_FUNC();

		if (mLastDrawVertex < 1)
			return;

		if (mPersistentGeometry)
		{
			if (mMultithreadedRender)
				RecordDrawCommand(true, false);
			else
				PlatformDrawPrimitives();

			mFrameTrianglesCount += mTrianglesCount;
			if (!EditorScope::IsInScope())
			{
				mSceneTrianglesCount += mTrianglesCount;
				mSceneDrawCallsCount++;
			}

			mLastDrawVertex = mTrianglesCount = mLastDrawIdx = 0;
			mDrawCallsCount++;
			return;
		}

		bool reusedData = false;
		bool commandHoldsData = false;
		RetainedBatchSlot* slot = nullptr;

		if (!mBatchGeometries.IsEmpty())
		{
			if (mMultithreadedRender)
				commandHoldsData = PrepareGeometriesBatch(reusedData);
			else
			{
				// Without a render thread the platform draws a batch that stays the same from its own GPU copy
				if (mCurrentMaterial == mDefaultMaterial)
				{
					slot = &TakeRetainedBatchSlot();
					reusedData = slot->stableFrames >= mRetainedBatchStableFrames && PlatformHasRetainedBatch(slot->dataId);
				}

				if (!reusedData)
				{
					bool reusedByCommand = false;
					PrepareGeometriesBatch(reusedByCommand);
				}
			}
		}

		if (reusedData)
			mBatchStatistics.retainedVertices += mLastDrawVertex;

		if (!commandHoldsData && !reusedData)
			CheckVertexBufferTexCoordFlipByTextureFormat();

		if (mMultithreadedRender)
			RecordDrawCommand(commandHoldsData, reusedData);
		else
		{
			mRetainedDrawDataId = reusedData ? slot->dataId : 0;
			PlatformDrawPrimitives();
			mRetainedDrawDataId = 0;

			if (slot && !reusedData && slot->stableFrames >= mRetainedBatchStableFrames)
				PlatformRetainBatch(slot->dataId);
		}

		ReleaseBatchGeometries();

		mFrameTrianglesCount += mTrianglesCount;

		// Split off what the scene costs: in the editor everything but the Game window rendering happens
		// inside an editor scope, and mixing the two makes the numbers unreadable
		if (!EditorScope::IsInScope())
		{
			mSceneTrianglesCount += mTrianglesCount;
			mSceneDrawCallsCount++;
		}

		mLastDrawVertex = mTrianglesCount = mLastDrawIdx = 0;

		mDrawCallsCount++;

		if (IsRenderDrawCallsDebugEnabled())
			mLog->OutStr("#DC " + (String)mDrawCallsCount + "; with texture\"" + mCurrentDrawTexture->GetFileName() + "\"");
	}

	void Render::CheckVertexBufferTexCoordFlipByTextureFormat()
	{
		PROFILE_SAMPLE_FUNC();

		// All block-compressed files (DDS, ASTC) store rows top-down, unlike the engine's
		// bottom-up png textures, so their V coordinate is mirrored at draw time
		if (mCurrentDrawTexture && Texture::IsFormatCompressed(mCurrentDrawTexture->GetFormat()))
			PlatformFlipVerticesUV();
	}

	void Render::SetupViewMatrix(const Vec2I& viewSize)
	{
		mCurrentResolution = viewSize;
		UpdateCameraTransforms();
	}

	void Render::End()
	{
		PROFILE_SAMPLE_FUNC();

		if (!mReady)
			return;

		postRender();
		postRender.Clear();

		if (mCaptureTarget)
			UnbindRenderTexture();

		DrawPrimitives();

		if (mMultithreadedRender)
		{
			// The main thread hands the recorded frame to the render thread and waits for it to submit
			// and present — the two threads rendezvous here every frame
			{
				PROFILE_SAMPLE("Render: acquire the drawable");
				PlatformAcquireFrameTarget();
			}

			PROFILE_SAMPLE("Render: wait for the render thread");
			mRenderThread.DispatchFrame([this] { SubmitRecordedFrame(); });
			mRenderThread.WaitFrameDone();

			if (mCaptureTarget)
				DeliverFrameCapture();
		}
		else
		{
			PlatformEnd();

			if (mCaptureTarget)
				DeliverFrameCapture();
		}

		CheckTexturesUnloading();
		CheckFontsUnloading();
	}

	bool Render::IsMultithreadedRenderSupported()
	{
		return PlatformSupportsMultithreadedRender();
	}

	void Render::SetMultithreadedRenderEnabled(bool enabled)
	{
		mMultithreadedRender = enabled && IsMultithreadedRenderSupported();
	}

	bool Render::IsMultithreadedRenderEnabled() const
	{
		return mMultithreadedRender;
	}

	bool Render::PrepareGeometriesBatch(bool& reused)
	{
		PROFILE_SAMPLE_FUNC();

		size_t materialHash = mCurrentMaterial ? mCurrentMaterial->GetHash() : 0;
		UInt stride = (UInt)mCurrentBatchVertexType.GetStride();
		UInt verticesCount = mLastDrawVertex, indexesCount = mLastDrawIdx;

		// The pooled command keeps the data it has recorded before: the same geometries of the same versions,
		// laid out for the same material, are the same bytes
		RenderDrawCommand* command = mMultithreadedRender ? mCommandBuffer.PeekNext() : nullptr;
		if (command && command->retainedGeometries.Count() == mBatchGeometries.Count() &&
			command->retainedMaterialHash == materialHash && command->vertexCount == verticesCount &&
			command->indexCount == indexesCount && command->vertexStride == (int)stride)
		{
			reused = true;
			for (int i = 0; i < mBatchGeometries.Count() && reused; i++)
				reused = command->retainedGeometries[i] == mBatchGeometries[i]->GetVersion();

			if (reused)
				return true;
		}

		// Block-compressed textures mirror the texture coordinates in the batch buffers before they are recorded
		bool inCommand = command && !(mCurrentDrawTexture && Texture::IsFormatCompressed(mCurrentDrawTexture->GetFormat()));

		UInt8* batchVertexData = mVertexData;
		VertexIndex* batchIndexData = mVertexIndexData;

		if (inCommand)
		{
			if (command->vertexData.Count() < (int)(verticesCount*stride))
				command->vertexData.Resize(verticesCount*stride);

			if (command->indexData.Count() < (int)indexesCount)
				command->indexData.Resize(indexesCount);

			mVertexData = command->vertexData.data();
			mVertexIndexData = command->indexData.data();

			command->retainedGeometries.Clear();
			for (auto& geometry : mBatchGeometries)
				command->retainedGeometries.Add(geometry->GetVersion());

			command->retainedMaterialHash = materialHash;
			command->retainedDataId = ++mLastRetainedDataId;
		}

		mLastDrawVertex = 0;
		mLastDrawIdx = 0;

		for (auto& geometry : mBatchGeometries)
		{
			UInt geometryVertices = (UInt)geometry->vertices.Count(), geometryIndexes = geometry->trianglesCount*3;
			UploadBuffers(reinterpret_cast<const UInt8*>(geometry->vertices.Data()), geometryVertices, Vertex::Type(),
						  const_cast<VertexIndex*>(geometry->indexes), geometryIndexes, RectI(), mCurrentDrawTexture, true);

			mLastDrawVertex += geometryVertices;
			mLastDrawIdx += geometryIndexes;
		}

		mVertexData = batchVertexData;
		mVertexIndexData = batchIndexData;

		Assert(mLastDrawVertex == verticesCount && mLastDrawIdx == indexesCount,
			   "Retained geometry was changed after it was drawn: its owner must check RenderGeometry::IsQueued");

		return inCommand;
	}

	Render::RetainedBatchSlot& Render::TakeRetainedBatchSlot()
	{
		if (mRetainedBatchSlotIdx == mRetainedBatchSlots.Count())
			mRetainedBatchSlots.Add(RetainedBatchSlot());

		RetainedBatchSlot& slot = mRetainedBatchSlots[mRetainedBatchSlotIdx++];
		size_t materialHash = mCurrentMaterial ? mCurrentMaterial->GetHash() : 0;

		bool same = slot.dataId != 0 && slot.geometries.Count() == mBatchGeometries.Count() &&
			slot.materialHash == materialHash && slot.vertexCount == mLastDrawVertex && slot.indexCount == mLastDrawIdx;

		for (int i = 0; i < mBatchGeometries.Count() && same; i++)
			same = slot.geometries[i] == mBatchGeometries[i]->GetVersion();

		if (same)
		{
			slot.stableFrames++;
			return slot;
		}

		slot.geometries.Clear();
		for (auto& geometry : mBatchGeometries)
			slot.geometries.Add(geometry->GetVersion());

		slot.materialHash = materialHash;
		slot.vertexCount = mLastDrawVertex;
		slot.indexCount = mLastDrawIdx;
		slot.dataId = ++mLastRetainedDataId;
		slot.stableFrames = 0;

		return slot;
	}

	void Render::ReleaseBatchGeometries()
	{
		for (auto& geometry : mBatchGeometries)
			geometry->mQueuedCount--;

		mBatchGeometries.Clear();
	}

	void Render::RecordDrawCommand(bool holdsData, bool reusedData)
	{
		PROFILE_SAMPLE_FUNC();

		RenderDrawCommand& command = mCommandBuffer.Emplace();

		UInt stride = mCurrentBatchVertexType.GetStride();
		UInt vertexBytes = mLastDrawVertex * stride;

		if (!holdsData)
		{
			// Grow-only: the used length is carried by vertexCount/indexCount, so the pooled storage is kept
			// at its high-water mark instead of being re-sized (and re-zeroed) every frame
			if (command.vertexData.Count() < (int)vertexBytes)
				command.vertexData.Resize(vertexBytes);

			if (vertexBytes > 0)
				memcpy(command.vertexData.data(), mVertexData, vertexBytes);

			if (command.indexData.Count() < (int)mLastDrawIdx)
				command.indexData.Resize(mLastDrawIdx);

			if (mLastDrawIdx > 0)
				memcpy(command.indexData.data(), mVertexIndexData, mLastDrawIdx * sizeof(VertexIndex));

			command.retainedGeometries.Clear();
			for (auto& geometry : mBatchGeometries)
				command.retainedGeometries.Add(geometry->GetVersion());

			command.retainedMaterialHash = mCurrentMaterial ? mCurrentMaterial->GetHash() : 0;
			command.retainedDataId = mBatchGeometries.IsEmpty() ? 0 : ++mLastRetainedDataId;
		}

		command.retainedDataReused = reusedData;
		command.persistentGeometry = mPersistentGeometry;
		command.dataBuffer = mBatchDataBuffer;

		command.vertexCount = mLastDrawVertex;
		command.indexCount = mLastDrawIdx;
		command.trianglesCount = mTrianglesCount;
		command.clearOnly = false;
		command.vertexStride = (int)stride;
		command.primitiveType = (int)mCurrentPrimitiveType;
		command.drawTexture = mCurrentDrawTexture;
		command.material = mCurrentMaterial;
		command.depthTestEnabled = mDepthTestEnabled;
		command.depthWriteEnabled = mDepthWriteEnabled;
		command.renderTarget = mCurrentRenderTarget;
		command.extraRenderTargets = mExtraRenderTargets;
		command.resolution = mCurrentResolution;
		command.passLabel = mPassLabel;

		// Platform-specific submit state (mvp matrix, scissor rect, clear flags)
		PlatformSnapshotDrawState(command);
	}

	void Render::SubmitRecordedFrame()
	{
		PROFILE_SAMPLE("o2 Render Replay");

		PlatformBeginThreaded();

		for (int i = 0; i < mCommandBuffer.Count(); i++)
			PlatformReplayDrawCommand(mCommandBuffer.Get(i));

		PlatformEndThreaded();
	}

	void Render::CaptureNextFrame(const Function<void(const Ref<Bitmap>&)>& onCaptured)
	{
		mCaptureCallback = onCaptured;
	}

	void Render::DeliverFrameCapture()
	{
		// The render-target y-flip in the camera transforms already matches the Bitmap bottom-up
		// row convention: the PNG saver mirrors rows itself, so an extra flip here would double up
		// and save screenshots upside down
		Ref<Bitmap> bitmap = mCaptureTarget->GetData();

		auto callback = mCaptureCallback;
		mCaptureCallback.Clear();
		mCaptureTarget = nullptr;

		callback(bitmap);
	}

	void Render::BindMaterial(const Ref<Material>& material)
	{
		if (!material)
			return;

		if (!material->IsReady())
			material->Build();

		if (!material->IsReady())
			return;

		if (material == mCurrentMaterial)
			return;

		mCurrentMaterial = material;

		PlatformBindMaterial(material);
	}

	const Ref<Material>& Render::GetCurrentMaterial() const
	{
		return mCurrentMaterial;
	}

	const Ref<Material>& Render::GetDefaultMaterial() const
	{
		return mDefaultMaterial;
	}

	void Render::SetOverrideMaterial(const Ref<Material>& material)
	{
		if (mOverrideMaterial == material)
			return;

		DrawPrimitives();
		mOverrideMaterial = material;
	}

	const Ref<Material>& Render::GetOverrideMaterial() const
	{
		return mOverrideMaterial;
	}

	bool Render::IsMaterialCompatibleWithCurrentTargets(const Ref<Material>& material) const
	{
		if (!material)
			return false;

		auto& formats = material->GetColorAttachmentFormats();
		int materialAttachments = Math::Max(1, formats.Count());
		int currentAttachments = 1 + (mCurrentRenderTarget ? mExtraRenderTargets.Count() : 0);
		if (materialAttachments != currentAttachments)
			return false;

		for (int i = 0; i < materialAttachments; i++)
		{
			TextureFormat materialFormat = i < formats.Count() ? formats[i] : TextureFormat::R8G8B8A8;

			TextureFormat targetFormat = TextureFormat::R8G8B8A8;
			if (i == 0)
			{
				if (mCurrentRenderTarget)
					targetFormat = mCurrentRenderTarget->GetFormat();
			}
			else
				targetFormat = mExtraRenderTargets[i - 1]->GetFormat();

			if (materialFormat != targetFormat)
				return false;
		}

		return true;
	}

	bool Render::IsMRTSupported() const
	{
		return PlatformSupportsMRT();
	}

	void Render::BindRenderTargets(const Vector<TextureRef>& renderTargets)
	{
		if (renderTargets.IsEmpty())
		{
			UnbindRenderTexture();
			return;
		}

		Vector<TextureRef> extraTargets;
		if (renderTargets.Count() > 1)
		{
			if (!IsMRTSupported())
			{
				if (!mMRTUnsupportedWarned)
				{
					mLog->WarningStr("Multiple render targets are not supported on this platform, binding only the first target");
					mMRTUnsupportedWarned = true;
				}
			}
			else
			{
				for (int i = 1; i < renderTargets.Count(); i++)
				{
					const TextureRef& target = renderTargets[i];
					if (!target || target->mUsage != Texture::Usage::RenderTarget || !target->IsReady())
					{
						mLog->Error("Can't bind extra render target: not a ready render target texture");
						continue;
					}

					extraTargets.Add(target);
				}
			}
		}

		BindRenderTexture(renderTargets[0]);

		if (mCurrentRenderTarget)
			mExtraRenderTargets = extraTargets;
	}

	void Render::BeginCustomRender()
	{
		DrawPrimitives();
	}

	void Render::ResetState()
	{
		PROFILE_SAMPLE_FUNC();

		mCurrentDrawTexture = nullptr;
		mCurrentBatchVertexType = Vertex::Type();
		mDepthTestEnabled = false;
		mDepthWriteEnabled = true;

		PlatformResetState();
		SetupViewMatrix(mResolution);
		UpdateCameraTransforms();
	}

	void Render::EndCustomRender()
	{
		ResetState();
	}

	void Render::UpdateCameraTransforms()
	{
		PROFILE_SAMPLE_FUNC();

		// The render target y-flip is baked into the transforms, so a target binding
		// change must trigger recomputation even when camera and resolution are the same
		bool renderingToTarget = mCurrentRenderTarget != nullptr;
		if (mCurrentResolution == mPrevResolution && mCamera == mPrevCamera &&
			renderingToTarget == mPrevTransformsToTarget)
		{
			return;
		}

		mPrevTransformsToTarget = renderingToTarget;

		DrawPrimitives();

		if (mCamera.projection != Camera::Projection::Orthographic)
		{
			Mat4 proj = mCamera.GetProjectionMatrix((Vec2F)mCurrentResolution);
			Mat4 view = mCamera.GetViewMatrix3D();
			Mat4 model;

			mViewScale = Vec2F(1.0f, 1.0f);
			mInvViewScale = Vec2F(1.0f, 1.0f);

			PlatformSetupCameraTransforms(model.m, view.m, proj.m);

			mPrevCamera = mCamera;
			mPrevResolution = mCurrentResolution;
			return;
		}

		Vec2F resf = (Vec2F)mCurrentResolution;
		Vec2F halfRes(Math::Round(resf.x / 2.0f), Math::Round(resf.y / 2.0f));

		float projMatrix[16];
		Math::OrthoProjMatrix(projMatrix, 0.0f, (float)mCurrentResolution.x, (float)mCurrentResolution.y, 0.0f,
							  -Camera::ortho2DHalfDepth, Camera::ortho2DHalfDepth);

		float modelMatrix[16] =
		{
			1,         0,          0, 0,
			0,        -1,          0, 0,
			0,         0,          1, 0,
			halfRes.x, halfRes.y, -1, 1
		};

		Basis defaultCameraBasis((Vec2F)mCurrentResolution * -0.5f, Vec2F::Right() * resf.x, Vec2F().Up() * resf.y);
		Basis camTransf = mCamera.GetBasis().Inverted() * defaultCameraBasis;
		mViewScale = Vec2F(camTransf.xv.Length(), camTransf.yv.Length());
		mInvViewScale = Vec2F(1.0f / mViewScale.x, 1.0f / mViewScale.y);

		// World z is kept so depth test can order 3D content drawn with the 2D camera
		float viewMatrix[16] =
		{
			camTransf.xv.x,     camTransf.xv.y,     0, 0,
			camTransf.yv.x,     camTransf.yv.y,     0, 0,
			0,                  0,                  1, 0,
			camTransf.origin.x, camTransf.origin.y, 0, 1
		};

		PlatformSetupCameraTransforms(modelMatrix, viewMatrix, projMatrix);

		mPrevCamera = mCamera;
		mPrevResolution = mCurrentResolution;
	}

	void Render::EnableScissorTest(const RectI& rect)
	{
		float scale = GetTargetPixelDensity();
		Vec2I resolution = Vec2I(Vec2F(mCurrentResolution) * scale);
		RectI invRect(rect.left * 2, -rect.top * 2, rect.right * 2, -rect.bottom * 2);

		DrawPrimitives();

		RectI summaryScissorRect = rect;
		if (!mStackScissors.IsEmpty())
		{
			// The stack may hold only render-target entries, which add no scissor infos
			if (!mScissorInfos.IsEmpty())
				mScissorInfos.Last().endDepth = mDrawingDepth;

			if (!mStackScissors.Last().renderTarget)
			{
				RectI lastSummaryClipRect = mStackScissors.Last().summaryScissorRect;
				mClippingEverything = !summaryScissorRect.IsIntersects(lastSummaryClipRect);
				summaryScissorRect = summaryScissorRect.GetIntersection(lastSummaryClipRect);
			}
			else
			{
				PlatformEnableScissorTest();
				mClippingEverything = false;
			}
		}
		else
		{
			PlatformEnableScissorTest();
			mClippingEverything = false;
		}

		mScissorInfos.Add(ScissorInfo(summaryScissorRect, mDrawingDepth));
		mStackScissors.Add(ScissorStackEntry(rect, summaryScissorRect));

		RectI screenScissorRect = CalculateScreenSpaceScissorRect(summaryScissorRect);
		mStackScissors.Last().screenScissorRect = screenScissorRect;
		PlatformSetScissorRect(screenScissorRect);
	}

	void Render::DisableScissorTest(bool forcible /*= false*/)
	{
		if (mStackScissors.IsEmpty())
		{
			mLog->WarningStr("Can't disable scissor test - no scissor were enabled!");
			return;
		}

		DrawPrimitives();

		if (forcible)
		{
			PlatformDisableScissorTest();

			while (!mStackScissors.IsEmpty() && !mStackScissors.Last().renderTarget)
				mStackScissors.PopBack();

			// The stack may hold only render-target entries, which add no scissor infos
			if (!mScissorInfos.IsEmpty())
				mScissorInfos.Last().endDepth = mDrawingDepth;
		}
		else
		{
			if (mStackScissors.Count() == 1)
			{
				PlatformDisableScissorTest();
				mStackScissors.PopBack();

				if (!mScissorInfos.IsEmpty())
					mScissorInfos.Last().endDepth = mDrawingDepth;
				mClippingEverything = false;
			}
			else
			{
				mStackScissors.PopBack();
				RectI lastClipRect = mStackScissors.Last().summaryScissorRect;

				mScissorInfos.Last().endDepth = mDrawingDepth;
				mScissorInfos.Add(ScissorInfo(lastClipRect, mDrawingDepth));

				if (mStackScissors.Last().renderTarget)
				{
					PlatformDisableScissorTest();
					mClippingEverything = false;
				}
				else
				{
					RectI screenScissorRect = CalculateScreenSpaceScissorRect(lastClipRect);
					PlatformSetScissorRect(screenScissorRect);

					mClippingEverything = lastClipRect == RectI();
				}
			}
		}
	}

	void Render::BindRenderTexture(TextureRef renderTarget)
	{
		if (!renderTarget)
		{
			UnbindRenderTexture();
			return;
		}

		if (renderTarget->mUsage != Texture::Usage::RenderTarget)
		{
			mLog->Error("Can't set texture as render target: not render target texture");
			UnbindRenderTexture();
			return;
		}

		if (!renderTarget->IsReady())
		{
			mLog->Error("Can't set texture as render target: texture isn't ready");
			UnbindRenderTexture();
			return;
		}

		DrawPrimitives();
		PlatformFlushPendingClear();

		if (!mStackScissors.IsEmpty())
		{
			// The stack may hold only render-target entries, which add no scissor infos
			if (!mScissorInfos.IsEmpty())
				mScissorInfos.Last().endDepth = mDrawingDepth;

			PlatformDisableScissorTest();
		}

		mStackScissors.Add(ScissorStackEntry(RectI(), RectI(), true));

		mCurrentRenderTarget = renderTarget;
		mExtraRenderTargets.Clear();

		PlatformBindRenderTarget(renderTarget);
		SetupViewMatrix(renderTarget->GetTargetResolution());
	}

	void Render::UnbindRenderTexture()
	{
		if (!mCurrentRenderTarget)
			return;

		DrawPrimitives();
		PlatformFlushPendingClear();

		// A frame being captured keeps drawing into the capture target after a nested render target is released
		bool backToCapture = mCaptureTarget && mCurrentRenderTarget != mCaptureTarget;
		if (backToCapture)
		{
			mCurrentRenderTarget = mCaptureTarget;
			mExtraRenderTargets.Clear();
			PlatformBindRenderTarget(mCaptureTarget);
		}
		else
		{
			PlatformBindRenderTarget(nullptr);
			mCurrentRenderTarget = TextureRef();
			mExtraRenderTargets.Clear();
		}

		SetupViewMatrix(mResolution);
		SetCamera(Camera());

		DisableScissorTest(true);
		mStackScissors.PopBack();
		RestoreScissorStateFromStack();
	}

	void Render::RestoreScissorStateFromStack()
	{
		if (mStackScissors.IsEmpty() || mStackScissors.Last().renderTarget)
		{
			PlatformDisableScissorTest();
			mClippingEverything = false;
			return;
		}

		auto clipRect = mStackScissors.Last().summaryScissorRect;

		PlatformEnableScissorTest();
		PlatformSetScissorRect(clipRect);

		mClippingEverything = clipRect == RectI();
	}

	void Render::PushRenderTargets(const Vector<TextureRef>& renderTargets)
	{
		mRenderTargetsStack.Add(mCurrentRenderTarget);
		BindRenderTargets(renderTargets);
	}

	void Render::PopRenderTargets()
	{
		if (mRenderTargetsStack.IsEmpty())
		{
			mLog->WarningStr("Can't pop render targets - stack is empty");
			return;
		}

		TextureRef previousTarget = mRenderTargetsStack.PopBack();
		if (!previousTarget)
		{
			UnbindRenderTexture();
			return;
		}

		DrawPrimitives();
		PlatformFlushPendingClear();

		// Remove unclosed scissors and the stack entry added by the paired push, keeping the stack balanced
		while (!mStackScissors.IsEmpty() && !mStackScissors.Last().renderTarget)
			mStackScissors.PopBack();

		if (!mStackScissors.IsEmpty())
			mStackScissors.PopBack();

		mCurrentRenderTarget = previousTarget;
		mExtraRenderTargets.Clear();

		PlatformBindRenderTarget(previousTarget);
		SetupViewMatrix(previousTarget->GetTargetResolution());

		RestoreScissorStateFromStack();
	}

	void Render::OnFrameResized()
	{
		mResolution = o2Integration.GetContentSize();
	}

	Vec2I Render::GetResolution() const
	{
		return mResolution;
	}

	Vec2I Render::GetCurrentResolution() const
	{
		return mCurrentResolution;
	}

	Vec2I Render::GetDPI() const
	{
		return mDPI;
	}

	int Render::GetDrawCallsCount() const
	{
		return mDrawCallsCount;
	}

	void Render::SetPassLabel(const char* label)
	{
		mPassLabel = label;
#if defined(PLATFORM_ANDROID)
		PlatformTimePass(label);
#endif
	}

	const char* Render::GetPassLabel() const
	{
		return mPassLabel;
	}

	float Render::GetGPUFrameTime() const
	{
		return mGPUFrameTime.load(std::memory_order_relaxed);
	}

	void Render::SetGPUPassTiming(bool enabled)
	{
		mGPUPassTiming = enabled;
	}

	int Render::GetGPUPassTimes(const char** names, float* seconds, int max) const
	{
		int count = Math::Min(mGPUPassCount, max);
		for (int i = 0; i < count; i++)
		{
			names[i] = mGPUPassNames[i];
			seconds[i] = mGPUPassTimes[i];
		}

		return count;
	}

	void Render::SetBackBufferDepthKept(bool kept)
	{
		mBackBufferDepthKept = kept;
	}

	bool Render::IsBackBufferDepthKept() const
	{
		return mBackBufferDepthKept;
	}

	int Render::GetDrawnPrimitives() const
	{
		return mFrameTrianglesCount;
	}

	const Render::BatchStatistics& Render::GetBatchStatistics() const
	{
		return mBatchStatistics;
	}

	int Render::GetSceneDrawCallsCount() const
	{
		return mSceneDrawCallsCount;
	}

	int Render::GetSceneDrawnPrimitives() const
	{
		return mSceneTrianglesCount;
	}

	void Render::SetCamera(const Camera& camera)
	{
		DrawPrimitives();
		mCamera = camera;
		UpdateCameraTransforms();
	}

	Camera Render::GetCamera() const
	{
		return mCamera;
	}

	UInt64 Render::GetFrameIndex() const
	{
		return mFrameIndex;
	}

	Vec2F Render::GetViewPixelScale() const
	{
		return mViewScale*GetTargetPixelDensity();
	}

	float Render::GetTargetPixelDensity() const
	{
		return mCurrentRenderTarget ? mCurrentRenderTarget->GetPixelDensity() : o2Integration.GetGraphicsScale();
	}

	void Render::DrawFilledPolygon(const Vertex* verticies, int vertexCount)
	{
		static Mesh mesh(TextureRef(), 1024, 1024);

		int polyCount = vertexCount - 2;
		if (mesh.GetMaxVertexCount() < (UInt)vertexCount || mesh.GetMaxPolyCount() < (UInt)polyCount)
			mesh.Resize(vertexCount, polyCount);

		Vertex* meshVerts = mesh.GetVertices<Vertex>();
		memcpy(meshVerts, verticies, sizeof(Vertex) * vertexCount);

		for (int i = 2; i < vertexCount; i++)
		{
			int ii = (i - 2) * 3;
			mesh.mIndexData[ii] = i - 1;
			mesh.mIndexData[ii + 1] = i;
			mesh.mIndexData[ii + 2] = 0;
		}

		mesh.vertexCount = vertexCount;
		mesh.polyCount = polyCount;
		mesh.Draw();
	}

	void Render::DrawFilledPolygon(const Vector<Vec2F>& points, const Color4& color /*= Color4::White()*/)
	{
		static Mesh mesh(TextureRef(), 1024, 1024);

		int vertexCount = points.Count();
		int polyCount = points.Count() - 2;
		if (mesh.GetMaxVertexCount() < points.Count() || mesh.GetMaxPolyCount() < polyCount)
			mesh.Resize(points.Count(), polyCount);

		ULong dcolor = color.ABGR();
		Vertex* meshVerts = mesh.GetVertices<Vertex>();
		for (int i = 0; i < points.Count(); i++)
			meshVerts[i] = Vertex(points[i], dcolor, 0.0f, 0.0f);

		for (int i = 2; i < points.Count(); i++)
		{
			int ii = (i - 2) * 3;
			mesh.mIndexData[ii] = i - 1;
			mesh.mIndexData[ii + 1] = i;
			mesh.mIndexData[ii + 2] = 0;
		}

		mesh.vertexCount = vertexCount;
		mesh.polyCount = polyCount;
		mesh.Draw();
	}

	RectI Render::CalculateScreenSpaceScissorRect(const RectF& cameraSpaceScissorRect) const
	{
		// Both the screen and a render target are addressed in their own resolution units here;
		// the backend applies the graphics scale for the screen
		Vec2I resolution = mCurrentResolution;

		Basis defaultCameraBasis((Vec2F)resolution * -0.5f, Vec2F((float)resolution.x, 0.0f), Vec2F(0.0f, (float)resolution.y));
		Basis camTransf = mCamera.GetBasis().Inverted() * defaultCameraBasis;
		Basis scissorBasis(cameraSpaceScissorRect.LeftBottom(), Vec2F(cameraSpaceScissorRect.Width(), 0.0f), Vec2F(0.0f, cameraSpaceScissorRect.Height()));
		Basis screenScissorBasis = scissorBasis * camTransf;
		RectI screenScissorRect = screenScissorBasis.AABB();

		return screenScissorRect;
	}

	void Render::CheckTexturesUnloading()
	{}

	void Render::CheckFontsUnloading()
	{}

	bool Render::ChangesRenderResources(const Vector<UID>& changedAssets)
	{
		for (auto& uid : changedAssets)
		{
			if (IsRenderAsset(o2Assets.GetAssetInfo(uid)))
				return true;
		}
		return false;
	}

	bool Render::IsRenderAsset(const AssetInfo& info)
	{
		// Gone from the tree: reload to be safe
		if (&info == &AssetInfo::empty || info.path.IsEmpty())
			return true;

		// A meta read as the base one names no type: the file's extension does
		const Type* type = info.meta ? info.meta->GetAssetType() : nullptr;
		if (!type || type == &TypeOf(Asset))
			type = Assets::GetAssetTypeByExtension(o2FileSystem.GetFileExtension(info.path));

		return !type || type->IsBasedOn(TypeOf(ImageAsset)) || type->IsBasedOn(TypeOf(AtlasAsset)) ||
			type->IsBasedOn(TypeOf(VectorImageAsset)) || type->IsBasedOn(TypeOf(FontAsset)) || type->IsBasedOn(TypeOf(FontStyleAsset));
	}

	void Render::OnAssetsRebuilt(const Vector<UID>& changedAssets)
	{
		// A rebuild for data assets (a pipeline, a script, a scene) leaves the textures alone: reloading them all blanks the
		// sprites of the whole UI for a moment
		if (!ChangesRenderResources(changedAssets))
			return;

		for (auto& tex : mTextures)
			tex->Reload();

		for (auto& atlas : mAtlases)
			atlas->ReloadPages();

		for (auto& spr : mSprites)
			spr->ReloadImage();
	}

	void Render::OnSpriteCreated(Sprite* sprite)
	{
		if (!IsSingletonInitialzed())
			return;

		Instance().mSprites.Add(sprite);
	}

	void Render::OnSpriteDestroyed(Sprite* sprite)
	{
		if (!IsSingletonInitialzed())
			return;

		Instance().mSprites.Remove(sprite);
	}

	void Render::OnTextureCreated(Texture* texture)
	{
		if (!texture->GetFileName().IsEmpty() || texture->GetAtlasAssetId() != UID::empty)
			mTextures.Add(Ref(texture));
		else
			mDataTextures.Add(WeakRef<Texture>(texture));
	}

	void Render::OnTextureDestroyed(Texture* texture)
	{
		mTextures.RemoveFirst([=](const TextureRef& x) { return x == texture; });
		mDataTextures.RemoveAll([=](const WeakRef<Texture>& x) { return x == texture || !x; });
	}

	void Render::OnAtlasCreated(AtlasAsset* atlas)
	{
		mAtlases.Add(Ref(atlas));
	}

	void Render::OnAtlasDestroyed(AtlasAsset* atlas)
	{
		mAtlases.RemoveFirst([=](const AssetRef<AtlasAsset>& x) { return x == atlas; });
	}

	const Vector<Ref<Font>>& Render::GetFonts() const
	{
		return mFonts;
	}

	void Render::OnFontCreated(Font* font)
	{
		mFonts.Add(Ref(font));
	}

	void Render::OnFontDestroyed(Font* font)
	{
		mFonts.RemoveFirst([=](const Ref<Font>& x) { return x == font; });
	}

	void Render::DrawAALine(const Vec2F& a, const Vec2F& b, const Color4& color /*= Color4::White()*/,
							float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
							bool scaleToScreenSpace /*= true*/)
	{
		ULong dcolor = color.ABGR();
		Vertex v[] = { Vertex(a.x, a.y, dcolor, 0, 0), Vertex(b.x, b.y, dcolor, 0, 0) };
		DrawAAPolyLine(v, 2, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAALine(const Vector<Vec2F>& points, const Color4& color /*= Color4::White()*/,
							float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
							bool scaleToScreenSpace /*= true*/)
	{
		ULong dcolor = color.ABGR();

		// Reused buffer: gizmos draw thousands of short lines per frame, one allocation each would
		// cost more than the drawing
		if (mAALineVertices.Count() < points.Count())
			mAALineVertices.Resize(points.Count());

		for (int i = 0; i < points.Count(); i++)
			mAALineVertices[i] = Vertex(points[i], dcolor, 0, 0);

		DrawAAPolyLine(mAALineVertices.data(), points.Count(), width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAAArrow(const Vec2F& a, const Vec2F& b, const Color4& color /*= Color4::White()*/,
							 const Vec2F& arrowSize /*= Vec2F(10, 10)*/,
							 float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
							 bool scaleToScreenSpace /*= true*/)
	{
		ULong dcolor = color.ABGR();
		Vec2F dir = (b - a).Normalized();
		Vec2F ndir = dir.Perpendicular();

		Vertex v[] = {
			Vertex(a, dcolor, 0, 0), Vertex(b, dcolor, 0, 0),
			Vertex(b - dir * arrowSize.x + ndir * arrowSize.y, dcolor, 0, 0), Vertex(b, dcolor, 0, 0),
			Vertex(b - dir * arrowSize.x - ndir * arrowSize.y, dcolor, 0, 0), Vertex(b, dcolor, 0, 0) };

		DrawAAPolyLine(v, 6, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAARectFrame(const Vec2F& minp, const Vec2F& maxp, const Color4& color /*= Color4::White()*/,
								 float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
								 bool scaleToScreenSpace /*= true*/)
	{
		ULong dcolor = color.ABGR();
		Vertex v[] = {
			Vertex(minp.x, minp.y, dcolor, 0, 0),
			Vertex(maxp.x, minp.y, dcolor, 0, 0),
			Vertex(maxp.x, maxp.y, dcolor, 0, 0),
			Vertex(minp.x, maxp.y, dcolor, 0, 0),
			Vertex(minp.x, minp.y, dcolor, 0, 0)
		};

		DrawAAPolyLine(v, 5, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAARectFrame(const RectF& rect, const Color4& color /*= Color4::White()*/,
								 float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
								 bool scaleToScreenSpace /*= true*/)
	{
		DrawAARectFrame(rect.LeftBottom(), rect.RightTop(), color, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAABasis(const Basis& basis, const Color4& xcolor /*= Color4::Red()*/,
							 const Color4& ycolor /*= Color4::Blue()*/, const Color4& color /*= Color4::White()*/,
							 float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
							 bool scaleToScreenSpace /*= true*/)
	{
		DrawAALine(basis.origin, basis.origin + basis.xv, xcolor, width, lineType, scaleToScreenSpace);
		DrawAALine(basis.origin, basis.origin + basis.yv, ycolor, width, lineType, scaleToScreenSpace);

		Vertex v[] =
		{
			Vertex(basis.origin + basis.xv, color.ABGR(), 0, 0),
			Vertex(basis.origin + basis.yv + basis.xv, color.ABGR(), 0, 0),
			Vertex(basis.origin + basis.yv, color.ABGR(), 0, 0)
		};

		DrawAAPolyLine(v, 3, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAACross(const Vec2F& pos, float size /*= 5*/, const Color4& color /*= Color4::White()*/,
							 float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
							 bool scaleToScreenSpace /*= true*/)
	{
		DrawAALine(Vec2F(pos.x - size, pos.y), Vec2F(pos.x + size, pos.y), color, width, lineType, scaleToScreenSpace);
		DrawAALine(Vec2F(pos.x, pos.y - size), Vec2F(pos.x, pos.y + size), color, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAACircle(const Vec2F& pos, float radius /*= 5*/, const Color4& color /*= Color4::White()*/,
							  int segCount /*= 20*/,
							  float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
							  bool scaleToScreenSpace /*= true*/)
	{
		Vertex* v = mnew Vertex[segCount + 1];
		ULong dcolor = color.ABGR();

		float angleSeg = 2.0f * Math::PI() / (float)(segCount - 1);
		for (int i = 0; i < segCount + 1; i++)
		{
			float a = (float)i * angleSeg;
			v[i] = Vertex(Vec2F::Rotated(a) * radius + pos, dcolor, 0, 0);
		}

		DrawAAPolyLine(v, segCount + 1, width, lineType, scaleToScreenSpace);
		delete[] v;
	}

	void Render::DrawAABezierCurve(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
								   const Color4& color /*= Color4::White()*/,
								   float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
								   bool scaleToScreenSpace /*= true*/)
	{
		const int segCount = 20;
		Vertex v[segCount + 1];
		ULong dcolor = color.ABGR();

		for (int i = 0; i < segCount + 1; i++)
		{
			float coef = (float)i / (float)segCount;
			Vec2F p = Bezier(p1, p2, p3, p4, coef);
			v[i] = Vertex(p, dcolor, 0, 0);
		}

		DrawAAPolyLine(v, segCount + 1, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawAABezierCurveArrow(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
										const Color4& color /*= Color4::White()*/, const Vec2F& arrowSize /*= Vec2F(10, 10)*/,
										float width /*= 1.0f*/, LineType lineType /*= LineType::Solid*/,
										bool scaleToScreenSpace /*= true*/)
	{
		const int segCount = 20;
		Vertex v[segCount + 1];
		ULong dcolor = color.ABGR();

		Vec2F lastp = p1;
		Vec2F dir;
		for (int i = 0; i < segCount + 1; i++)
		{
			float coef = (float)i / (float)segCount;
			Vec2F p = Bezier(p1, p2, p3, p4, coef);
			v[i] = Vertex(p, dcolor, 0, 0);
			dir = p - lastp;
			lastp = p;
		}

		DrawAAPolyLine(v, segCount + 1, width, lineType, scaleToScreenSpace);

		dir.Normalize();
		Vec2F ndir = dir.Perpendicular();

		Vertex va[] =
		{
			Vertex(p4 - dir * arrowSize.x + ndir * arrowSize.y, dcolor, 0, 0),
			Vertex(p4, dcolor, 0, 0),
			Vertex(p4 - dir * arrowSize.x - ndir * arrowSize.y, dcolor, 0, 0)
		};
		DrawAAPolyLine(va, 3, width, lineType, scaleToScreenSpace);
	}

	void Render::DrawLine(const Vec2F& a, const Vec2F& b, const Color4& color /*= Color4::White()*/)
	{
		ULong dcolor = color.ABGR();
		Vertex v[] = { Vertex(a.x, a.y, dcolor, 0, 0), Vertex(b.x, b.y, dcolor, 0, 0) };
		DrawPolyLine(v, 2);
	}

	void Render::DrawLine(const Vector<Vec2F>& points, const Color4& color /*= Color4::White()*/)
	{
		ULong dcolor = color.ABGR();
		Vertex* v = mnew Vertex[points.Count()];
		for (int i = 0; i < points.Count(); i++)
			v[i] = Vertex(points[i], dcolor, 0, 0);

		DrawPolyLine(v, points.Count());
		delete[] v;
	}

	void Render::DrawArrow(const Vec2F& a, const Vec2F& b, const Color4& color /*= Color4::White()*/,
						   const Vec2F& arrowSize /*= Vec2F(10, 10)*/)
	{
		ULong dcolor = color.ABGR();
		Vec2F dir = (b - a).Normalized();
		Vec2F ndir = dir.Perpendicular();

		Vertex v[] = {
			Vertex(a, dcolor, 0, 0), Vertex(b, dcolor, 0, 0),
			Vertex(b - dir * arrowSize.x + ndir * arrowSize.y, dcolor, 0, 0), Vertex(b, dcolor, 0, 0),
			Vertex(b - dir * arrowSize.x - ndir * arrowSize.y, dcolor, 0, 0), Vertex(b, dcolor, 0, 0) };

		DrawPolyLine(v, 6);
	}

	void Render::DrawRectFrame(const Vec2F& minp, const Vec2F& maxp, const Color4& color /*= Color4::White()*/)
	{
		ULong dcolor = color.ABGR();
		Vertex v[] = {
			Vertex(minp.x, minp.y, dcolor, 0, 0),
			Vertex(maxp.x, minp.y, dcolor, 0, 0),
			Vertex(maxp.x, maxp.y, dcolor, 0, 0),
			Vertex(minp.x, maxp.y, dcolor, 0, 0),
			Vertex(minp.x, minp.y, dcolor, 0, 0)
		};
		DrawPolyLine(v, 5);
	}

	void Render::DrawRectFrame(const RectF& rect, const Color4& color /*= Color4::White()*/)
	{
		DrawRectFrame(rect.LeftBottom(), rect.RightTop(), color);
	}

	void Render::DrawBasis(const Basis& basis, const Color4& xcolor /*= Color4::Red()*/,
						   const Color4& ycolor /*= Color4::Blue()*/, const Color4& color /*= Color4::White()*/)
	{
		DrawLine(basis.origin, basis.origin + basis.xv, xcolor);
		DrawLine(basis.origin, basis.origin + basis.yv, ycolor);

		Vertex v[] =
		{
			Vertex(basis.origin + basis.xv, color.ABGR(), 0, 0),
			Vertex(basis.origin + basis.yv + basis.xv, color.ABGR(), 0, 0),
			Vertex(basis.origin + basis.yv, color.ABGR(), 0, 0)
		};

		DrawPolyLine(v, 3);
	}

	void Render::DrawCross(const Vec2F& pos, float size /*= 5*/, const Color4& color /*= Color4::White()*/)
	{
		DrawLine(Vec2F(pos.x - size, pos.y), Vec2F(pos.x + size, pos.y), color);
		DrawLine(Vec2F(pos.x, pos.y - size), Vec2F(pos.x, pos.y + size), color);
	}

	void Render::DrawCircle(const Vec2F& pos, float radius /*= 5*/, const Color4& color /*= Color4::White()*/,
							int segCount /*= 20*/)
	{
		static int vertexBufferSize = segCount + 1;
		static Vertex* vertexBuffer = mnew Vertex[vertexBufferSize];

		int vertexCount = segCount + 1;
		if (vertexCount > vertexBufferSize)
		{
			delete[] vertexBuffer;
			vertexBufferSize = vertexCount;
			vertexBuffer = mnew Vertex[vertexBufferSize];
		}

		ULong dcolor = color.ABGR();

		float angleSeg = 2.0f * Math::PI() / (float)(segCount - 1);
		for (int i = 0; i < segCount + 1; i++)
		{
			float a = (float)i * angleSeg;
			vertexBuffer[i] = Vertex(Vec2F::Rotated(a) * radius + pos, dcolor, 0, 0);
		}

		DrawPolyLine(vertexBuffer, segCount + 1);
	}

	void Render::DrawFilledCircle(const Vec2F& pos, float radius /*= 5*/, const Color4& color /*= Color4::White()*/,
								  int segCount /*= 20*/)
	{
		static int vertexBufferSize = segCount + 1;
		static Vertex* vertexBuffer = mnew Vertex[vertexBufferSize];

		int vertexCount = segCount + 1;
		if (vertexCount > vertexBufferSize)
		{
			delete[] vertexBuffer;
			vertexBufferSize = vertexCount;
			vertexBuffer = mnew Vertex[vertexBufferSize];
		}

		ULong dcolor = color.ABGR();

		float angleSeg = 2.0f * Math::PI() / (float)(segCount - 1);
		for (int i = 0; i < segCount + 1; i++)
		{
			float a = (float)i * angleSeg;
			vertexBuffer[i] = Vertex(Vec2F::Rotated(a) * radius + pos, dcolor, 0, 0);
		}

		DrawFilledPolygon(vertexBuffer, vertexCount);
	}

	void Render::DrawBezierCurve(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
								 const Color4& color /*= Color4::White()*/)
	{
		const int segCount = 20;
		Vertex v[segCount + 1];
		ULong dcolor = color.ABGR();

		for (int i = 0; i < segCount + 1; i++)
		{
			float coef = (float)i / (float)segCount;
			Vec2F p = Bezier(p1, p2, p3, p4, coef);
			v[i] = Vertex(p, dcolor, 0, 0);
		}

		DrawPolyLine(v, segCount + 1);
	}

	void Render::DrawBezierCurveArrow(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
									  const Color4& color /*= Color4::White()*/, const Vec2F& arrowSize /*= Vec2F(10, 10)*/)
	{
		const int segCount = 20;
		Vertex v[segCount + 1];
		ULong dcolor = color.ABGR();

		Vec2F lastp = p1;
		Vec2F dir;
		for (int i = 0; i < segCount + 1; i++)
		{
			float coef = (float)i / (float)segCount;
			Vec2F p = Bezier(p1, p2, p3, p4, coef);
			v[i] = Vertex(p, dcolor, 0, 0);
			dir = p - lastp;
			lastp = p;
		}

		DrawPolyLine(v, segCount + 1);

		dir.Normalize();
		Vec2F ndir = dir.Perpendicular();

		Vertex va[] =
		{
			Vertex(p4 - dir * arrowSize.x + ndir * arrowSize.y, dcolor, 0, 0),
			Vertex(p4, dcolor, 0, 0),
			Vertex(p4 - dir * arrowSize.x - ndir * arrowSize.y, dcolor, 0, 0)
		};
		DrawPolyLine(va, 3);
	}

	RectI Render::GetScissorRect() const
	{
		if (mStackScissors.IsEmpty())
			return RectI(-(int)(mCurrentResolution.x * 0.5f), -(int)(mCurrentResolution.y * 0.5f),
						 (int)(mCurrentResolution.x * 0.5f), (int)(mCurrentResolution.y * 0.5f));

		return (RectI)(mStackScissors.Last().scissorRect);
	}

	RectI Render::GetResScissorRect() const
	{
		if (mStackScissors.IsEmpty() || mStackScissors.Last().renderTarget)
			return RectI(INT_MIN, INT_MIN, INT_MAX, INT_MAX);

		return (RectI)(mStackScissors.Last().summaryScissorRect);
	}

	const Vector<Render::ScissorStackEntry>& Render::GetScissorsStack() const
	{
		return mStackScissors;
	}

	bool Render::IsScissorTestEnabled() const
	{
		return !mStackScissors.IsEmpty();
	}

	bool Render::IsClippedByScissor(const RectF& rect) const
	{
		return !GetScissorRect().IsIntersects(rect);
	}

	bool Render::IsClipped(const RectF& rect) const
	{
		if (mClippingEverything)
			return true;

		// A plane of the 3D space has no rectangle on the target
		if (mCamera.projection != Camera::Projection::Orthographic)
			return false;

		// The scissor rectangles are in the space of the camera that was set when they were enabled
		RectI screenRect = CalculateScreenSpaceScissorRect(rect);
		screenRect.left -= 1;
		screenRect.bottom -= 1;
		screenRect.right += 1;
		screenRect.top += 1;

		Vec2I halfResolution = mCurrentResolution/2;
		if (!screenRect.IsIntersects(RectI(-halfResolution.x - 1, halfResolution.y + 1, halfResolution.x + 1,
										   -halfResolution.y - 1)))
		{
			return true;
		}

		if (mStackScissors.IsEmpty() || mStackScissors.Last().renderTarget)
			return false;

		return !screenRect.IsIntersects(mStackScissors.Last().screenScissorRect);
	}

	bool Render::IsClippedByScissor(const Vec2F& point) const
	{
		return !GetScissorRect().IsInside(point);
	}

	void Render::SetDepthTestEnabled(bool enabled, bool writeEnabled /*= true*/)
	{
		if (mDepthTestEnabled == enabled && mDepthWriteEnabled == writeEnabled)
			return;

		DrawPrimitives();

		mDepthTestEnabled = enabled;
		mDepthWriteEnabled = writeEnabled;
		PlatformSetDepthTest(enabled, writeEnabled);
	}

	bool Render::IsDepthTestEnabled() const
	{
		return mDepthTestEnabled;
	}

	void Render::DrawMesh(Mesh* mesh)
	{
		if (mesh->polyCount > 0)
		{
			DrawBuffer(PrimitiveType::Polygon, mesh->GetVertexData(), mesh->vertexCount,
					   mesh->mVertexType, mesh->mIndexData, mesh->polyCount,
					   mesh->GetMaterial(), mesh->mTexture, mesh->mTextureSrcRect, true);
		}
	}

	void Render::DrawMeshWire(Mesh* mesh, const Color4& color /*= Color4::White()*/)
	{
		Vertex* vertices = mesh->GetVertices<Vertex>();
		DrawMeshBufferWire(vertices, mesh->vertexCount, mesh->mIndexData, mesh->polyCount, color);
	}

	void Render::DrawMeshBufferWire(Vertex* vertices, UInt verticesCount, VertexIndex* indexes, UInt elementsCount,
									const Color4& color /*= Color4::White()*/)
	{
		auto dcolor = color.ABGR();

		for (UInt i = 0; i < elementsCount; i++)
		{
			Vertex v[] =
			{
				vertices[indexes[i * 3]],
				vertices[indexes[i * 3 + 1]],
				vertices[indexes[i * 3 + 2]],
				vertices[indexes[i * 3]]
			};

			v[0].color = dcolor;
			v[1].color = dcolor;
			v[2].color = dcolor;
			v[3].color = dcolor;

			DrawPolyLine(v, 4);
		}
	}

	void Render::DrawPolyLine(Vertex* vertices, int count, float width /*= 1.0f*/)
	{
		DrawBuffer(PrimitiveType::Line, vertices, count, mHardLinesIndexData, count - 1, mDefaultMaterial, mSolidLineTexture);
	}

	void Render::DrawAAPolyLine(Vertex* vertices, int count, float width /*= 1.0f*/,
								LineType lineType /*= LineType::Solid*/,
								bool scaleToScreenSpace /*= true*/)
	{
		static Vertex* lineVerts = mnew Vertex[4096];
		static VertexIndex* lineIndexes = mnew VertexIndex[4096 * 3];
		static UInt lineMaxVertexCount = 4096;
		static UInt lineMaxPolyCount = 4096;

		UInt lineVertexCount = 0, linePolyCount = 0;

		TextureRef texture = lineType == LineType::Solid ? mSolidLineTexture : mDashLineTexture;
		Vec2I texSize = lineType == LineType::Solid ? Vec2I(1, 1) : mDashLineTexture->GetSize();

		if (scaleToScreenSpace)
		{
			Geometry::CreatePolyLineMesh(vertices, count,
										 lineVerts, lineVertexCount, lineMaxVertexCount,
										 lineIndexes, linePolyCount, lineMaxPolyCount,
										 width - 0.5f, 0.5f, 0.5f, texSize, mInvViewScale);
		}
		else
		{
			Geometry::CreatePolyLineMesh(vertices, count,
										 lineVerts, lineVertexCount, lineMaxVertexCount,
										 lineIndexes, linePolyCount, lineMaxPolyCount,
										 width, 0.5f, 0.5f, texSize, Vec2F(1, 1));
		}

		DrawBuffer(PrimitiveType::Polygon, lineVerts, lineVertexCount,
				   lineIndexes, linePolyCount, mDefaultMaterial, texture);
	}

	TextureRef Render::GetRenderTexture() const
	{
		return mCurrentRenderTarget;
	}

	Vector<TextureRef> Render::GetTextures() const
	{
		Vector<TextureRef> textures = mTextures;
		for (auto& texture : mDataTextures)
		{
			if (auto alive = texture.Lock())
				textures.Add(TextureRef(alive));
		}

		return textures;
	}

	Vec2I Render::GetMaxTextureSize() const
	{
		return mMaxTextureSize;
	}

	float Render::GetDrawingDepth()
	{
		mDrawingDepth += 1.0f;
		return mDrawingDepth;
	}

	const Vector<Render::ScissorInfo>& Render::GetScissorInfos() const
	{
		return mScissorInfos;
	}

	Render& Render::operator=(const Render& other)
	{
		return *this;
	}

	Render::ScissorInfo::ScissorInfo():
		beginDepth(0), endDepth(0)
	{}

	Render::ScissorInfo::ScissorInfo(const RectI& rect, float beginDepth):
		scissorRect(rect), beginDepth(beginDepth), endDepth(beginDepth)
	{}

	bool Render::ScissorInfo::operator==(const ScissorInfo& other) const
	{
		return Math::Equals(beginDepth, other.beginDepth) && Math::Equals(endDepth, other.endDepth) &&
			scissorRect == other.scissorRect;
	}

	Render::ScissorStackEntry::ScissorStackEntry()
	{}

	Render::ScissorStackEntry::ScissorStackEntry(const RectI& rect, const RectI& summaryRect, bool renderTarget /*= false*/):
		scissorRect(rect), summaryScissorRect(summaryRect), renderTarget(renderTarget)
	{}

	bool Render::ScissorStackEntry::operator==(const ScissorStackEntry& other) const
	{
		return scissorRect == other.scissorRect;
	}

#if IS_EDITOR
	void Render::ReloadAssetsOnActivation()
	{
		o2Assets.RebuildAssets();

		int reloadedShaders = 0;
		for (auto& asset : o2Assets.mCachedAssets)
		{
			auto shaderAsset = DynamicCast<ShaderAsset>(asset.GetRef());
			if (!shaderAsset || !shaderAsset->GetShader())
				continue;

			String path = Shader::ResolvePlatformSourcePath(shaderAsset->GetFullPath());
			TimeStamp currentDate = o2FileSystem.GetFileInfo(path).editDate;
			if (currentDate == shaderAsset->GetShader()->GetFileEditDate())
				continue;

			String source = o2FileSystem.ReadFile(path);
			if (source.IsEmpty())
				continue;

			auto shader = shaderAsset->GetShader();
			if (shader->Compile(source, shader->GetShaderType()))
			{
				shader->SetFileEditDate(currentDate);
				reloadedShaders++;
			}
			else
				mLog->Error("Failed to recompile shader: " + shaderAsset->GetPath());
		}

		if (reloadedShaders > 0)
		{
			for (auto& asset : o2Assets.mCachedAssets)
			{
				auto materialAsset = DynamicCast<MaterialAsset>(asset.GetRef());
				if (materialAsset)
					materialAsset->Build();
			}

			if (mDefaultMaterial)
				mDefaultMaterial->Build();

			mCurrentMaterial = nullptr;
		}

		int reloadedTextures = 0;
		for (auto& tex : mTextures)
		{
			if (!tex || tex->GetFileName().IsEmpty())
				continue;

			TimeStamp currentDate = o2FileSystem.GetFileInfo(tex->GetFileName()).editDate;
			if (currentDate == tex->GetFileEditDate())
				continue;

			tex->Reload();
			reloadedTextures++;
		}

		if (reloadedTextures > 0)
		{
			for (auto& atlas : mAtlases)
				atlas->ReloadPages();

			for (auto& spr : mSprites)
				spr->ReloadImage();
		}

		if (reloadedShaders > 0 || reloadedTextures > 0)
			mLog->Out("Reloaded " + (String)reloadedShaders + " shaders, " + (String)reloadedTextures + " textures");
	}
#endif
}
// --- META ---

ENUM_META(o2::Render::DebugDrawMode, o2__Render__DebugDrawMode)
{
    ENUM_ENTRY(Normal);
    ENUM_ENTRY(Overdraw);
    ENUM_ENTRY(Wireframe);
}
END_ENUM_META;
// --- END META ---
