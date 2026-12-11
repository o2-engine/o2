#pragma once

#include <atomic>

// Render::GetGPUFrameTime is there: code built against older engines checks it
#define O2_RENDER_GPU_FRAME_TIME

#include "ft2build.h"
#include FT_FREETYPE_H

#if defined PLATFORM_WINDOWS
#include "o2/Render/Platforms/Windows/RenderBase.h"
#elif defined PLATFORM_ANDROID
#include "o2/Render/Platforms/Android/RenderBase.h"
#elif defined PLATFORM_MAC
#include "o2/Render/Platforms/Mac/RenderBase.h"
#elif defined PLATFORM_IOS
#include "o2/Render/Platforms/iOS/RenderBase.h"
#elif defined PLATFORM_WASM
#include "o2/Render/Platforms/WebAssembly/RenderBase.h"
#elif defined(PLATFORM_LINUX)
#if defined(O2_RENDER_GLES2)
#include "o2/Render/Platforms/Linux GLES2/RenderBase.h"
#else
#include "o2/Render/Platforms/Linux/RenderBase.h"
#endif
#endif

#include "o2/Render/Camera.h"
#include "o2/Render/Resources/Material.h"
#include "o2/Render/RenderCommandBuffer.h"
#include "o2/Render/Resources/RenderGeometry.h"
#include "o2/Render/RenderThread.h"
#include "o2/Render/Resources/TextureRef.h"
#include "o2/Utils/Math/Vertex.h"
#include "o2/Utils/Singleton.h"
#include "o2/Utils/Types/Ref.h"

// Render access macros
#define o2Render o2::Render::Instance()

namespace o2
{
	FORWARD_CLASS_REF(AtlasAsset);

	struct AssetInfo;
	class Bitmap;
	class CursorAreaEventListenersLayer;
	class Font;
	class Material;
	class Mesh;
	class Shader;
	class Sprite;

	// ------------------
	// 2D Graphics render
	// ------------------
	class Render: public RenderBase, public Singleton<Render>
	{
	public:
		// Ways the triangles of the draw calls are drawn, for debug views of a scene
		enum class DebugDrawMode { Normal, Wireframe, Overdraw };

		// ---------------------
		// Scissor clipping info
		// ---------------------
		struct ScissorInfo
		{
			float beginDepth = 0.0f; // Drawing depth on enabling clipping
			float endDepth = 0.0f;   // Drawing depth on disabling clipping
			RectI scissorRect;       // Scissor clipping rectangle

		public:
			ScissorInfo();
			ScissorInfo(const RectI& rect, float beginDepth);

			bool operator==(const ScissorInfo& other) const;
		};

		// ---------------------------------------------------------------------------
		// Counters of what a frame has sent to the batch and why batches were closed
		// ---------------------------------------------------------------------------
		struct BatchStatistics
		{
			UInt drawBuffers = 0;        // DrawBuffer and DrawGeometry calls that have put geometry into a batch
			UInt vertices = 0;           // Vertices put into batches
			UInt retainedVertices = 0;   // Of them not copied: their batch is taken from the previous frame
			UInt textureBreaks = 0;      // Batches closed by another texture
			UInt materialBreaks = 0;     // Batches closed by another material
			UInt primitiveBreaks = 0;    // Batches closed by another primitive type
			UInt vertexTypeBreaks = 0;   // Batches closed by another vertex layout
			UInt capacityBreaks = 0;     // Batches closed by full buffers
			UInt geometryBreaks = 0;     // Batches closed between copied buffers and retained geometries
		};

		// --------------------------------
		// Scissor clipping stack info item
		// --------------------------------
		struct ScissorStackEntry
		{
			RectI scissorRect;          // Clipping scissor rectangle
			RectI summaryScissorRect;   // Real clipping rectangle: summary of top clipping rectangles
			RectI screenScissorRect;    // Real clipping rectangle on the target, by the camera of its enabling
			bool  renderTarget = false; // Is render target turned on this step

		public:
			ScissorStackEntry();
			ScissorStackEntry(const RectI& rect, const RectI& summaryRect, bool renderTarget = false);

			bool operator==(const ScissorStackEntry& other) const;
		};

	public:
		PROPERTIES(Render);
		PROPERTY(Camera, camera, SetCamera, GetCamera);                           // Current camera property
		PROPERTY(RectI, scissorRect, EnableScissorTest, GetScissorRect);          // Scissor rect property
		PROPERTY(TextureRef, renderTexture, BindRenderTexture, GetRenderTexture); // Render target texture property
		GETTER(Vec2I, resolution, GetResolution);                                 // Screen resolution getter
		GETTER(Vec2I, maxTextureSize, GetMaxTextureSize);                         // Maximal texture size getter

	public:
		Function<void()> preRender;  // Pre rendering event. Call after beginning drawing. Clearing every frame
		Function<void()> postRender; // Post rendering event. Call before ending drawing. Clearing every frame

	public:
		// Default constructor
		Render(RefCounter* refCounter);

		// Destructor
		~Render();

		// Beginning rendering
		void Begin();

		// Finishing rendering
		void End();

		// Enables/disables multithreaded rendering: the main thread records draw commands and the
		// render thread submits them to the GPU, synchronizing each frame. No effect on platforms that
		// don't support it. Takes effect from the next frame
		void SetMultithreadedRenderEnabled(bool enabled);

		// Returns true if multithreaded rendering is enabled
		bool IsMultithreadedRenderEnabled() const;

		// Returns true if the current platform supports multithreaded rendering
		static bool IsMultithreadedRenderSupported();

		// Flushes current state and gets ready to draw manually
		void BeginCustomRender();

		// Finishes custom rendering, restores state and cameras
		void EndCustomRender();

		// Requests capture of the next rendered frame: it is drawn into an offscreen target and
		// delivered as an upright bitmap inside that frame's End(). One-shot, replaces prev request
		void CaptureNextFrame(const Function<void(const Ref<Bitmap>&)>& onCaptured);

		// Resets render's state
		void ResetState();

		// Clearing current frame buffer with color
		void Clear(const Color4& color = Color4::Gray());

		// Returns resolution of rendering frame
		Vec2I GetResolution() const;

		// Returns current buffer resolution
		Vec2I GetCurrentResolution() const;

		// Returns device's screen dpi
		Vec2I GetDPI() const;

		// Returns current draw calls count 
		int GetDrawCallsCount() const;

		// Returns index of the frame being drawn, the count of Begin calls
		UInt64 GetFrameIndex() const;

		// Sets the name of the render pass being drawn (a string of static lifetime, null for none): the GPU
		// command encoders are labeled with it, so a GPU capture shows the time of every pass
		void SetPassLabel(const char* label);

		// Returns the name of the render pass being drawn
		const char* GetPassLabel() const;

		// Returns the time the GPU spent on the last completed frame, seconds; 0 where the platform doesn't tell
		float GetGPUFrameTime() const;

		// Sets whether the GPU time of the frames is measured by the render passes (Android timer queries)
		void SetGPUPassTiming(bool enabled);

		// Returns the GPU time of the last measured frame by its render passes, up to max names (the pass labels) and
		// seconds; 0 where the platform doesn't measure them
		int GetGPUPassTimes(const char** names, float* seconds, int max) const;

		// Sets whether the depth of the passes into the back buffer is kept after every pass (see
		// Texture::SetDepthKept): false when no pass of the frame draws into the screen with depth after another one
		void SetBackBufferDepthKept(bool kept);

		// Returns whether the depth of the back buffer is kept after a pass
		bool IsBackBufferDepthKept() const;

		// Returns current drawn primitives
		int GetDrawnPrimitives() const;

		// Returns batching counters of this frame; draw calls beyond the listed breaks are state changes
		const BatchStatistics& GetBatchStatistics() const;

		// Returns the draw calls of this frame that were made outside of an editor scope. In the editor
		// that is the scene drawn into the Game window; outside of it, it equals GetDrawCallsCount()
		int GetSceneDrawCallsCount() const;

		// Returns the primitives of this frame that were drawn outside of an editor scope
		int GetSceneDrawnPrimitives() const;

		// Binding camera. NULL - standard camera
		void SetCamera(const Camera& camera);

		// Returns current camera
		Camera GetCamera() const;

		// Returns how many pixels of the current target one camera space unit covers, with the screen graphics scale
		Vec2F GetViewPixelScale() const;

		// Returns pixels of the current target per resolution unit: the screen graphics scale or the density of the texture
		float GetTargetPixelDensity() const;

		// Draws polygon
		void DrawFilledPolygon(const Vector<Vec2F>& points, const Color4& color = Color4::White());

		// Draws polygon
		void DrawFilledPolygon(const Vertex* points, int vertexCount);

		// Draws single line with color
		void DrawLine(const Vec2F& a, const Vec2F& b, const Color4& color = Color4::White());

		// Draws single line with color
		void DrawArrow(const Vec2F& a, const Vec2F& b, const Color4& color = Color4::White(),
					   const Vec2F& arrowSize = Vec2F(10, 10));

		// Draws single line with color
		void DrawLine(const Vector<Vec2F>& points, const Color4& color = Color4::White());

		// Draws rect frame with color
		void DrawRectFrame(const Vec2F& minp, const Vec2F& maxp, const Color4& color = Color4::White());

		// Draws rect frame with color
		void DrawRectFrame(const RectF& rect, const Color4& color = Color4::White());

		// Draws basis frame
		void DrawBasis(const Basis& basis, const Color4& xcolor = Color4::Red(), const Color4& ycolor = Color4::Blue(),
					   const Color4& color = Color4::White());

		// Draws cross with color
		void DrawCross(const Vec2F& pos, float size = 5, const Color4& color = Color4::White());

		// Draws circle with color
		void DrawCircle(const Vec2F& pos, float radius = 5, const Color4& color = Color4::White(), int segCount = 20);

		// Draws filled circle with color
		void DrawFilledCircle(const Vec2F& pos, float radius = 5, const Color4& color = Color4::White(), int segCount = 20);

		// Draws bezier curve with color
		void DrawBezierCurve(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
							 const Color4& color = Color4::White());

		// Draws bezier curve with color
		void DrawBezierCurveArrow(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
								  const Color4& color = Color4::White(), const Vec2F& arrowSize = Vec2F(10, 10));

		// Draws anti-aliased single line with color
		void DrawAALine(const Vec2F& a, const Vec2F& b, const Color4& color = Color4::White(),
						float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased single line with color
		void DrawAAArrow(const Vec2F& a, const Vec2F& b, const Color4& color = Color4::White(),
						 const Vec2F& arrowSize = Vec2F(10, 10),
						 float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased single line with color
		void DrawAALine(const Vector<Vec2F>& points, const Color4& color = Color4::White(),
						float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased rect frame with color
		void DrawAARectFrame(const Vec2F& minp, const Vec2F& maxp, const Color4& color = Color4::White(),
							 float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased rect frame with color
		void DrawAARectFrame(const RectF& rect, const Color4& color = Color4::White(),
							 float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased basis frame
		void DrawAABasis(const Basis& basis, const Color4& xcolor = Color4::Red(), const Color4& ycolor = Color4::Blue(),
						 const Color4& color = Color4::White(),
						 float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased cross with color
		void DrawAACross(const Vec2F& pos, float size = 5, const Color4& color = Color4::White(),
						 float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased circle with color
		void DrawAACircle(const Vec2F& pos, float radius = 5, const Color4& color = Color4::White(), int segCount = 20,
						  float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased bezier curve with color
		void DrawAABezierCurve(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
							   const Color4& color = Color4::White(),
							   float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Draws anti-aliased bezier curve with color
		void DrawAABezierCurveArrow(const Vec2F& p1, const Vec2F& p2, const Vec2F& p3, const Vec2F& p4,
									const Color4& color = Color4::White(), const Vec2F& arrowSize = Vec2F(10, 10),
									float width = 1.0f, LineType lineType = LineType::Solid, bool scaleToScreenSpace = true);

		// Returns scissor rect
		RectI GetScissorRect() const;

		// Returns result scissor rect of all scissor stack
		RectI GetResScissorRect() const;

		// Returns scissors stack
		const Vector<ScissorStackEntry>& GetScissorsStack() const;

		// Enabling scissor test
		void EnableScissorTest(const RectI& rect);

		// Disabling scissor test
		void DisableScissorTest(bool forcible = false);

		// Returns true, if scissor test enabled
		bool IsScissorTestEnabled() const;

		// Returns true when specified rectangle is fully clipped by current scissor test
		bool IsClippedByScissor(const RectF& rect) const;

		// Returns true when specified point is clipped by current scissor test
		bool IsClippedByScissor(const Vec2F& point) const;

		// Enables or disables depth buffer test, flushes current batch.
		// writeEnabled disables depth writes for transparent content drawn with depth test
		void SetDepthTestEnabled(bool enabled, bool writeEnabled = true);

		// Returns true when depth buffer test is enabled
		bool IsDepthTestEnabled() const;

		// Draws mesh
		void DrawMesh(Mesh* mesh);

		// Draws data from buffer. Vertex type describes the source vertex format.
		// If allowVertexConversion is true, vertices will be converted to match the material's texcoord requirements
		// by remapping 0..1 UVs through texSrcRect. If false and types don't match, asserts.
		void DrawBuffer(PrimitiveType primitiveType, const UInt8* vertices, UInt verticesCount, const VertexType& vertexType,
						VertexIndex* indexes, UInt elementsCount,
						const Ref<Material>& material, const TextureRef& overrideTexture, const RectI& texSrcRect = RectI(), 
						bool allowVertexConversion = false);

		// Convenience overload for typed Vertex data
		void DrawBuffer(PrimitiveType primitiveType, const Vertex* vertices, UInt verticesCount,
						VertexIndex* indexes, UInt elementsCount, 
						const Ref<Material>& material, const TextureRef& overrideTexture, const RectI& texSrcRect = RectI(),
						bool allowVertexConversion = false);

		// Draws triangles of the geometry retained by its owner. Vertices are copied into the batch only when the batch
		// differs from the one the previous frame has recorded: steady geometry costs no copying
		void DrawGeometry(const Ref<RenderGeometry>& geometry, const Ref<Material>& material);

		// Draws geometry with the texture over the material's one; a persistent geometry is drawn from its GPU copy
		void DrawGeometry(const Ref<RenderGeometry>& geometry, const Ref<Material>& material, const TextureRef& texture);

		// Sets the data the vertex shaders of the following draws read (see RenderDataBuffer); null for none. Reset
		// every frame
		void SetVertexDataBuffer(const Ref<RenderDataBuffer>& buffer);

		// Returns the data the vertex shaders of the following draws read
		const Ref<RenderDataBuffer>& GetVertexDataBuffer() const;

		// Writes the vertices of a persistent geometry in the vertex type the platform draws it with, the V of the
		// texture coordinates mirrored when asked
		static void FillPersistentVertices(const RenderGeometry& geometry, const VertexType& type, bool flipV, UInt8* out);

		// Returns true when nothing of the rectangle in the camera space gets to the target: it is out of the
		// target bounds or of the scissor clipping. Always false with a 3D camera
		bool IsClipped(const RectF& rect) const;

		// Fills the CPU-side batch buffer with vertex/index data, applying UV remapping if needed
		void UploadBuffers(const UInt8* vertices, UInt verticesCount, const VertexType& srcVertexType,
						   VertexIndex* indexes, UInt indexesCount, const RectI& texSrcRect,
						   const TextureRef& texture, bool allowVertexConversion);

		// Draws geometry that exceeds batch buffers capacity by splitting it into re-indexed chunks
		// Draws the triangles as the debug mode asks: their edges by lines or the fill added up
		void DrawBufferInDebugMode(const UInt8* vertices, UInt verticesCount, const VertexType& vertexType,
								   VertexIndex* indexes, UInt trianglesCount);

		// Draws a persistent geometry from its GPU copy as a draw call of its own; false when it has to be copied
		bool DrawPersistentGeometry(const Ref<RenderGeometry>& geometry, const Ref<Material>& material,
									const TextureRef& texture);

		void DrawBufferChunked(PrimitiveType primitiveType, const UInt8* vertices, UInt verticesCount,
							   const VertexType& vertexType, VertexIndex* indexes, UInt elementsCount,
							   const Ref<Material>& material, const TextureRef& overrideTexture,
							   const RectI& texSrcRect, bool allowVertexConversion, UInt vertexCapacity);

		// Draws mesh wire
		void DrawMeshWire(Mesh* mesh, const Color4& color = Color4::White());

		// Draws mesh buffer wire
		void DrawMeshBufferWire(Vertex* vertices, UInt verticesCount, VertexIndex* indexes, UInt elementsCount,
								const Color4& color = Color4::White());

		// Draws hard poly line. Vertices - buffer of vertex pairs for each line
		void DrawPolyLine(Vertex* vertices, int count, float width = 1.0f);

		// Draws anti-aliased lines
		void DrawAAPolyLine(Vertex* vertices, int count, float width = 1.0f, LineType lineType = LineType::Solid,
							bool scaleToScreenSpace = true);

		// Binding render target
		void BindRenderTexture(TextureRef renderTarget);

		// Returns true when platform supports multiple render targets
		bool IsMRTSupported() const;

		// Binds multiple render targets (MRT). First target is primary, provides depth attachment.
		// When MRT is not supported, binds only the first target and warns once
		void BindRenderTargets(const Vector<TextureRef>& renderTargets);

		// Binds render targets remembering the current one; restore with PopRenderTargets
		void PushRenderTargets(const Vector<TextureRef>& renderTargets);

		// Restores the render target saved by the paired PushRenderTargets
		void PopRenderTargets();

		// Unbinding render target
		void UnbindRenderTexture();

		// Returns current render target. Returns NULL if no render target
		TextureRef GetRenderTexture() const;

		// Returns every alive texture: of files and atlas pages, then the ones made from data
		Vector<TextureRef> GetTextures() const;

		// Returns the loaded fonts
		const Vector<Ref<Font>>& GetFonts() const;

		// Returns maximum texture size
		Vec2I GetMaxTextureSize() const;

		// Returns last draw depth of mesh
		float GetDrawingDepth();

		// Returns scissor infos at current frame
		const Vector<ScissorInfo>& GetScissorInfos() const;

		// Binds material for rendering. nullptr is ignored (no-op).
		void BindMaterial(const Ref<Material>& material);

		// Returns current bound material
		const Ref<Material>& GetCurrentMaterial() const;

		// Returns default material
		const Ref<Material>& GetDefaultMaterial() const;

		// Sets material that overrides all materials in draw calls (render pass override). nullptr disables
		void SetOverrideMaterial(const Ref<Material>& material);

		// Returns current override material
		const Ref<Material>& GetOverrideMaterial() const;

		// Sets how the triangles of the next draw calls are drawn: as they are, by their edges in lines of the color,
		// or filled with the color added up over each other without textures. Lines are drawn as they are
		void SetDebugDrawMode(DebugDrawMode mode, const Color4& color = Color4::White());

		// Returns how the triangles of the draw calls are drawn
		DebugDrawMode GetDebugDrawMode() const;

		// Returns true when material's color attachment formats match the currently bound render targets
		bool IsMaterialCompatibleWithCurrentTargets(const Ref<Material>& material) const;

		// Returns true when a rebuild changed a picture, an atlas, a vector image, a font or an asset no longer known: only then
		// are the textures, the atlases and the sprites reloaded
		static bool ChangesRenderResources(const Vector<UID>& changedAssets);

		// Returns true when the asset is a picture, an atlas, a vector image or a font, or is not in the tree any more
		static bool IsRenderAsset(const AssetInfo& info);

#if IS_EDITOR
		// Reloads all shader and texture assets from disk on editor activation
		void ReloadAssetsOnActivation();
#endif

	protected:
		PrimitiveType mCurrentPrimitiveType = PrimitiveType::Polygon; // Type of drawing primitives for next DIP

		TextureRef mCurrentDrawTexture = nullptr; // Stored texture ptr from last DIP
		VertexType mCurrentBatchVertexType;       // Vertex type of the current batch
		UInt       mLastDrawVertex = 0;           // Last vertex idx for next DIP
		UInt       mLastDrawIdx = 0;              // Last vertex index for next DIP
		UInt       mTrianglesCount = 0;           // Triangles count for next DIP
		UInt       mFrameTrianglesCount = 0;      // Total triangles at current frame
		UInt64     mFrameIndex = 0;               // Index of the frame being drawn
		UInt       mDrawCallsCount = 0;           // DrawIndexedPrimitives calls count

		BatchStatistics mBatchStatistics;         // Batching counters of current frame

		Vector<Ref<RenderGeometry>> mBatchGeometries; // Retained geometries of the batch being filled, not copied yet
		Ref<RenderGeometry>         mPersistentGeometry; // Persistent geometry of the batch being drawn, from its GPU copy
		Ref<RenderDataBuffer>       mVertexDataBuffer;   // Data the vertex shaders of the following draws read
		Ref<RenderDataBuffer>       mBatchDataBuffer;    // Data the vertex shader of the batch being filled reads
		UInt64                      mLastRetainedDataId = 0; // Identifier of the last data built from retained geometries

		// What a batch of retained geometries was made of at the previous frames, for the render without a render thread
		struct RetainedBatchSlot
		{
			Vector<UInt64> geometries;       // Versions of the geometries, in the batch order
			size_t         materialHash = 0; // Hash of the material the batch was drawn with
			UInt           vertexCount = 0;  // Number of vertices
			UInt           indexCount = 0;   // Number of indices
			UInt64         dataId = 0;       // Identifier of the batch data
			int            stableFrames = 0; // Frames in a row the batch came the same
		};

		static const int mRetainedBatchStableFrames = 4; // Frames a batch comes unchanged before the platform copies it to GPU

		Vector<RetainedBatchSlot> mRetainedBatchSlots;       // Batches of retained geometries by their order in a frame
		int                       mRetainedBatchSlotIdx = 0; // Index of the slot of the next batch of retained geometries
		UInt64                    mRetainedDrawDataId = 0;   // Batch data the platform draws from its GPU copy, 0 for the batch buffers

		UInt       mSceneDrawCallsCount = 0;      // Draw calls made outside of an editor scope
		UInt       mSceneTrianglesCount = 0;      // Triangles drawn outside of an editor scope

		Vector<Vertex> mAALineVertices;           // Reused conversion buffer for poly line drawing

		UInt8*       mVertexData = nullptr;       // CPU-side vertex batch buffer
		UInt         mVertexBufferSize = 0;       // Max vertex count in batch buffer
		UInt         mVertexBufferByteSize = 0;   // Max byte size of vertex batch buffer
		VertexIndex* mVertexIndexData = nullptr;  // CPU-side index batch buffer
		int          mVertexBufferIdx = 0;        // Current vertex offset in batch (for GPU upload)
		UInt         mIndexBufferSize = 0;        // Max index count in batch buffer
		int          mIndexBufferIdx = 0;         // Current index offset in batch (for GPU upload)

		Ref<Material> mDefaultMaterial; // Default material, loaded from Shaders/Default 
		Ref<Material> mCurrentMaterial; // Currently bound material

		Ref<LogStream> mLog; // Render log stream

		TextureRef mWhiteTexture; // Default white texture

		Vector<TextureRef>       mTextures;     // Textures of files and atlas pages, kept for reuse by name and for reloading
		Vector<WeakRef<Texture>> mDataTextures; // Textures made from data in memory, only tracked: they go with their owners
		Vector<Ref<Font>>  mFonts;    // Loaded fonts

		Camera mCamera;     // Camera transformation
		Camera mPrevCamera; // Previous camera transformation

		bool mPrevTransformsToTarget = false; // Was a render target bound when camera transforms were computed

		Vec2I  mResolution;        // Primary back buffer size
		Vec2I  mCurrentResolution; // Current back buffer size
		Vec2I  mPrevResolution;    // Previous back buffer size

		Vec2F  mViewScale;         // Current view scale, depends on camera
		Vec2F  mInvViewScale;      // Inverted mViewScale
		Vec2I  mDPI;               // Current device screen DPI

		Vector<ScissorInfo>       mScissorInfos;               // Scissor clipping depth infos vector
		Vector<ScissorStackEntry> mStackScissors;              // Stack of scissors clippings
		bool                      mClippingEverything = false; // Is everything clipped

		TextureRef mCurrentRenderTarget; // Current render target. NULL if rendering in back buffer

		Vector<TextureRef> mExtraRenderTargets; // Additional MRT color targets, bound after the primary one

		Vector<TextureRef> mRenderTargetsStack; // Saved render targets for Push/PopRenderTargets pairs

		Ref<Material> mOverrideMaterial; // Material that overrides all draw call materials when set

		DebugDrawMode             mDebugDrawMode = DebugDrawMode::Normal; // How the triangles of the draw calls are drawn
		Color4                    mDebugDrawColor;           // Color of the lines or of the added up fill
		Ref<Material>             mOverdrawMaterial;         // Material adding the fill up, built at the first use
		std::vector<Vertex>       mDebugVertices;            // Vertices of a draw call in the debug mode
		std::vector<VertexIndex>  mDebugIndexes;             // Lines of the triangles of a draw call
		bool                      mDrawingDebugBuffer = false; // Is a draw call of the debug mode being drawn

		bool mMRTUnsupportedWarned = false; // One-time warning flag for MRT fallback

		bool mSkinnedMaterialMismatchWarned = false; // One-time warning flag for skinned layout draws with non-skinned materials

		Function<void(const Ref<Bitmap>&)> mCaptureCallback; // Pending frame capture callback (CaptureNextFrame)
		TextureRef                         mCaptureTarget;   // Offscreen target of the frame being captured

		bool mDepthTestEnabled = false; // Is depth buffer test enabled, resets on Begin
		bool mDepthWriteEnabled = true; // Is depth buffer write enabled when test is enabled

		float mDrawingDepth = 0.0f; // Current drawing depth, increments after each drawing drawables

		bool                mMultithreadedRender = false; // Whether draws are recorded on the main thread and submitted on the render thread
		const char*         mPassLabel = nullptr;         // Name of the render pass being drawn, labels the GPU encoders
		bool                mBackBufferDepthKept = true;  // The depth of a pass into the screen is stored at its end
		std::atomic<float>  mGPUFrameTime{ 0.0f };        // GPU time of the last completed frame, seconds, set when the GPU finishes it
		bool                mGPUPassTiming = false;       // The GPU time is measured by the render passes
		static const int    mMaxGPUPasses = 16;           // The most render passes measured in a frame
		const char*         mGPUPassNames[mMaxGPUPasses] = {}; // The passes of the last measured frame
		float               mGPUPassTimes[mMaxGPUPasses] = {}; // Their GPU times, seconds
		int                 mGPUPassCount = 0;            // Count of the measured passes
		RenderThread        mRenderThread;                // Dedicated GPU submission thread (used when multithreaded)
		RenderCommandBuffer mCommandBuffer;               // Draw commands recorded for the current frame

		FT_Library mFreeTypeLib; // FreeType library, for rendering fonts

		Vector<Sprite*>         mSprites; // All sprites
		Vector<Ref<AtlasAsset>> mAtlases; // All atlases

		VertexIndex* mHardLinesIndexData = nullptr; // Index data buffer
		TextureRef   mSolidLineTexture;             // Solid line texture
		TextureRef   mDashLineTexture;              // Dash line texture

		Vec2I mMaxTextureSize; // Max texture size

		bool mReady = false; // True, if render is ready to draw

	protected:
		// Don't copy
		Render(const Render& other) = delete;

		// Don't copy
		Render& operator=(const Render& other);

		// Initializes platform specific part of render
		void InitializePlatform();

		// Initialized white texture
		void InitializeWhiteTexture();

		// Initializes index buffer for drawing lines - pairs of lines beginnings and ends
		void InitializeLinesIndexBuffer();

		// Initializes lines textures
		void InitializeLinesTextures();

		// Initializes free type library
		void InitializeFreeType();

		// Initializes standard shader
		void InitializeSandardShader();

		// Deinitializes platform specific part of render
		void DeinitializePlatform();

		// Deinitializes free type library
		void DeinitializeFreeType();

		// Returns platform specific max texture size
		Vec2I GetPlatformMaxTextureSize();

		// Returns platform specific DPI
		Vec2I GetPlatformDPI();

		// Called when target frame or window was resized
		void OnFrameResized();

		// Platform specific: binds next GPU buffer from pool and configures vertex attributes
		void PlatformBindNextPoolBuffers();

		// Platform specific begin of rendering
		void PlatformBegin();

		// Platform specific end of rendering
		void PlatformEnd();

		// Checks whether a batch break is needed for the given draw state
		bool CheckBatchBreak(const TextureRef& texture, PrimitiveType primitiveType,
							 const Ref<Material>& material, const VertexType& batchVertexType,
							 UInt verticesCount, UInt indexesCount, bool retainedGeometry);

		// Puts buffer into the batch, or retained geometry instead of it
		void DrawBuffer(PrimitiveType primitiveType, const UInt8* vertices, UInt verticesCount, const VertexType& vertexType,
						VertexIndex* indexes, UInt elementsCount,
						const Ref<Material>& material, const TextureRef& overrideTexture, const RectI& texSrcRect,
						bool allowVertexConversion, const Ref<RenderGeometry>* geometry);

		// Returns true when the command the batch of retained geometries is recorded to holds its data: reused from
		// the previous frame or built right in the command; otherwise the geometries are copied into the batch buffers
		bool PrepareGeometriesBatch(bool& reused);

		// Returns the slot of the batch of retained geometries being closed, updated by what the batch is made of
		RetainedBatchSlot& TakeRetainedBatchSlot();

		// Returns has the platform the GPU copy of the batch data; only for the render without a render thread
		bool PlatformHasRetainedBatch(UInt64 dataId) const;

		// Copies the batch that was just drawn from the batch buffers to GPU, to draw it by mRetainedDrawDataId
		void PlatformRetainBatch(UInt64 dataId);

		// Forgets the retained geometries of the batch
		void ReleaseBatchGeometries();

		// Resolves a batch vertex layout using the default material-driven texcoord expansion rules
		VertexType ResolveBatchVertexTypeByMaterial(const VertexType& sourceVertexType,
											        const Ref<Material>& material) const;

		// Initializes default material (calls platform to load shaders and set mDefaultMaterial, mStdShader*)
		void InitializeDefaultMaterial();

		// Platform: load default shader files, compile, create default material, set mDefaultMaterial and mStdShader*
		void PlatformInitializeDefaultMaterial();

		// Platform specific material binding
		void PlatformBindMaterial(const Ref<Material>& material);

		// Platform specific batch vertex layout selection
		VertexType PlatformResolveBatchVertexType(const VertexType& sourceVertexType,
										          const Ref<Material>& material) const;

		// Send buffers to draw
		void DrawPrimitives();

		// Platform specific draw primitives (draw call)
		void PlatformDrawPrimitives();

		// Platform: whether this backend can submit a recorded frame from the render thread. A backend
		// supports it once nothing of its drawing touches the GPU API while the frame is being recorded,
		// so the whole frame can be replayed on another thread
		static bool PlatformSupportsMultithreadedRender();

		// Records the current batch (geometry + full GPU-state snapshot) into the frame command buffer;
		// the batch buffers are not copied when the command already holds the data
		void RecordDrawCommand(bool holdsData, bool reusedData);

		// Runs on the render thread: replays the recorded command buffer, submitting the whole frame
		void SubmitRecordedFrame();

		// Platform: prepares the main thread to record a frame whose PlatformBegin runs on the render thread
		void PlatformBeginRecording();

		// Platform: snapshots the platform-specific submit state (matrix, scissor, clear flags) into cmd
		void PlatformSnapshotDrawState(RenderDrawCommand& command);

		// Platform: acquires the frame's render target/drawable on the main thread for the render thread
		void PlatformAcquireFrameTarget();

		// Platform: begins a frame on the render thread (creates the GPU command buffer)
		void PlatformBeginThreaded();

		// Platform: replays one recorded draw command on the render thread
		void PlatformReplayDrawCommand(const RenderDrawCommand& command);

		// Platform: closes the render pass the replayed commands share, if one is open
		void PlatformEndThreadedPass();

		// Platform: ends a frame on the render thread (present + commit + wait)
		void PlatformEndThreaded();

		// Platform: closes the render pass the drawn batches share, if one is open
		void PlatformEndPass();

		// Platform: starts the GPU time of the render pass with the label (Android timer queries)
		void PlatformTimePass(const char* label);

		// Checks vertex buffer for texture coordinate flip by texture format
		void CheckVertexBufferTexCoordFlipByTextureFormat();

		// Platform specific flips current vertex buffer UX by Y
		void PlatformFlipVerticesUV();

		// Platform specific reset renderer state
		void PlatformResetState();

		// Sets orthographic view matrix by view size
		void SetupViewMatrix(const Vec2I& viewSize);

		// Updates render transformations for camera
		void UpdateCameraTransforms();

		// Reads the finished capture target into a bitmap and fires the capture callback
		void DeliverFrameCapture();

		// Platform specific setup camera transforms
		void PlatformSetupCameraTransforms(float* modelMatrix, float* viewMatrix, float* projMatrix);

		// Platform specific enable or disable depth buffer test and write
		void PlatformSetDepthTest(bool enabled, bool writeEnabled);

		// Platform specific enable scissor test
		void PlatformEnableScissorTest();

		// Platform specific disable scissor test
		void PlatformDisableScissorTest();

		// Platform specific set scissor rect
		void PlatformSetScissorRect(const RectI& rect);

		// Platform specific bind render target
		void PlatformBindRenderTarget(const TextureRef& renderTarget);

		// Materializes a deferred clear on the current target before a render target switch. On
		// backends with immediate clears (GL) this is a no-op; on Metal a clear is a pass load
		// action, and with no geometry drawn after Clear() the pending flag would otherwise leak
		// onto the next bound target and wipe its contents
		void PlatformFlushPendingClear();

		// Platform specific multiple render targets support check
		bool PlatformSupportsMRT() const;

		// Platform specific sync of extra MRT attachments to the bound render target (used by GL backends)
		void PlatformSyncRenderTargetAttachments();

		// Restores platform scissor state and clipping flag from the scissors stack top
		void RestoreScissorStateFromStack();

		// Remaps UV coordinates from 0..1 range to texture source rect
		static void RemapUV(float srcU, float srcV, const RectI& srcRect,
							const Vec2F& invTexSize, float& outU, float& outV);

		// Calculates screen space scissor clipping rectangle from camera space rectangle
		RectI CalculateScreenSpaceScissorRect(const RectF& cameraSpaceScissorRect) const;

		// Check textures for unloading
		void CheckTexturesUnloading();

		// Checks font for unloading
		void CheckFontsUnloading();

		// Called when assets was rebuilded
		void OnAssetsRebuilt(const Vector<UID>& changedAssets);

		// Called when sprite created, registers it in render
		static void OnSpriteCreated(Sprite* sprite);

		// Called when sprite destroyed, unregisters it from render
		static void OnSpriteDestroyed(Sprite* sprite);

		// Called when texture created, registers it in render
		void OnTextureCreated(Texture* texture);

		// Called when texture destroyed, unregisters it from render
		void OnTextureDestroyed(Texture* texture);

		// Called when atlas created, registers it in render
		void OnAtlasCreated(AtlasAsset* atlas);

		// Called when atlas destroyed, unregisters it from render
		void OnAtlasDestroyed(AtlasAsset* atlas);

		// Called when font created, registers it in render
		void OnFontCreated(Font* font);

		// Called when font destroyed, unregisters it from render
		void OnFontDestroyed(Font* font);

		friend class Application;
		friend class AtlasAsset;
		friend class BitmapFont;
		friend class BitmapFontAsset;
		friend class Font;
		friend class Integration;
		friend class Material;
		friend class RenderBase;
		friend class Shader;
		friend class Sprite;
		friend class Texture;
		friend class TextureRef;
		friend class VectorFont;
		friend class VectorFontAsset;
		friend class WndProcFunc;
		friend struct ApplicationPlatformWrapper;
	};
}
// --- META ---

PRE_ENUM_META(o2::Render::DebugDrawMode);
// --- END META ---
