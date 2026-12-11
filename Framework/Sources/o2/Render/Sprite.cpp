#include "o2/stdafx.h"
#include "Sprite.h"

#include "o2/Application/Input.h"
#include "o2/Assets/Assets.h"
#include "o2/Assets/Types/AtlasAsset.h"
#include "o2/Assets/Types/ImageAsset.h"
#include "o2/Render/Meshes/Mesh.h"
#include "o2/Render/Render.h"
#include "o2/Utils/Debug/Debug.h"
#include "o2/Utils/Debug/Log/LogStream.h"

namespace o2
{
    Sprite::Sprite():
        mMeshBuildFunc(&Sprite::BuildDefaultMesh), mMesh(nullptr, 16, 18)
    {
        for (int i = 0; i < 4; i++)
            mCornersColors[i] = Color4::White();

        UpdateMaterial();
        UpdateMesh();

        Render::OnSpriteCreated(this);
    }

    Sprite::Sprite(const AssetRef<ImageAsset>& image):
        mMeshBuildFunc(&Sprite::BuildDefaultMesh), mMesh(nullptr, 16, 18)
    {
        for (int i = 0; i < 4; i++)
            mCornersColors[i] = Color4::White();

        LoadFromImage(image);

        Render::OnSpriteCreated(this);
    }

    Sprite::Sprite(const String& imagePath):
        mMeshBuildFunc(&Sprite::BuildDefaultMesh), mMesh(nullptr, 16, 18)
    {
        for (int i = 0; i < 4; i++)
            mCornersColors[i] = Color4::White();

        LoadFromImage(imagePath);

        Render::OnSpriteCreated(this);
    }

    Sprite::Sprite(TextureRef texture, const RectI& srcRect /*= RectI()*/):
        mTextureSrcRect(srcRect), mMeshBuildFunc(&Sprite::BuildDefaultMesh), mMesh(texture, 16, 18)
    {
        if (srcRect == RectI())
            mTextureSrcRect = RectI(Vec2I(), texture->GetSize());

        mMesh.SetTextureSrcRect(mTextureSrcRect);

        for (int i = 0; i < 4; i++)
            mCornersColors[i] = Color4::White();

        UpdateMesh();

        Render::OnSpriteCreated(this);
    }

    Sprite::Sprite(const Color4& color):
        mMeshBuildFunc(&Sprite::BuildDefaultMesh), mMesh(nullptr, 16, 18)
    {
        for (int i = 0; i < 4; i++)
            mCornersColors[i] = Color4::White();

        LoadMonoColor(color);

        Render::OnSpriteCreated(this);
    }

    Sprite::Sprite(const Bitmap& bitmap):
        mMeshBuildFunc(&Sprite::BuildDefaultMesh), mMesh(nullptr, 16, 18)
    {
        for (int i = 0; i < 4; i++)
            mCornersColors[i] = Color4::White();

        LoadFromBitmap(bitmap);

        Render::OnSpriteCreated(this);
    }

    Sprite::Sprite(const Sprite& other):
        mImageAsset(other.mImageAsset), mTextureSrcRect(other.mTextureSrcRect), IRectDrawable(other), 
        mMesh(other.mMesh), mMode(other.mMode), mFill(other.mFill), mSlices(other.mSlices),
        mMeshBuildFunc(other.mMeshBuildFunc), mTileScale(other.mTileScale), mSliceScale(other.mSliceScale)
    {
        for (int i = 0; i < 4; i++)
            mCornersColors[i] = other.mCornersColors[i];

		UpdateMaterial();
		UpdateColor();

		Render::OnSpriteCreated(this);
    }

    Sprite::~Sprite()
    {
        Render::OnSpriteDestroyed(this);
    }

    Sprite& Sprite::operator=(const Sprite& other)
    {
        mMesh           = other.mMesh;
        mTextureSrcRect = other.mTextureSrcRect;
        mImageAsset     = other.mImageAsset;
        mMode           = other.mMode;
        mFill           = other.mFill;
        mSlices         = other.mSlices;
        mTileScale      = other.mTileScale;
        mSliceScale     = other.mSliceScale;
        mMeshBuildFunc  = other.mMeshBuildFunc;

        IRectDrawable::operator=(other);

        return *this;
    }

    void Sprite::Draw()
    {
        if (!mEnabled)
            return;

        if (IsRenderDrawCallsDebugEnabled())
            o2Render.mLog->Out("- Draw sprite: " + mImageAsset->GetPath());

        mMesh.Draw();
        OnDrawn();

        if (o2Input.IsKeyDown(VK_F3))
        {
            o2Render.DrawMeshWire(&mMesh, Color4(0, 0, 0, 100));

            const float normalLen = 30.0f;
            Vertex* verts = mMesh.GetVertices<Vertex>();
            for (UInt i = 0; i < mMesh.vertexCount; i++)
            {
                Vec2F pos(verts[i].x, verts[i].y);
                Vec2F tangent(verts[i].nx, verts[i].ny);
                Vec2F bitangent(-tangent.y, tangent.x);

                o2Render.DrawArrow(pos, pos + tangent * normalLen, Color4::Red());
                o2Render.DrawArrow(pos, pos + bitangent * normalLen, Color4::Green());
            }
        }
    }

    void Sprite::SetTexture(const TextureRef& texture)
    {
        mMesh.SetTexture(texture);
        mImageAsset = AssetRef<ImageAsset>();
    }

    const TextureRef& Sprite::GetTexture() const
    {
        return mMesh.GetTexture();
    }

    void Sprite::SetTextureSrcRect(const RectI& rect)
    {
        mTextureSrcRect = rect;
        mMesh.SetTextureSrcRect(rect);
    }

    RectI Sprite::GetTextureSrcRect() const
    {
        return mTextureSrcRect;
    }

    Vec2I Sprite::GetOriginalSize() const
    {
        return mTextureSrcRect.Size();
    }

    void Sprite::SetCornerColor(Corner corner, const Color4& color)
    {
        mCornersColors[(int)corner] = color;
    }

	void Sprite::SetCornerColors(const Color4& leftTop, const Color4& rightTop, const Color4& rightBottom, const Color4& leftBottom)
	{
		mCornersColors[(int)Corner::LeftTop] = leftTop;
		mCornersColors[(int)Corner::RightTop] = rightTop;
		mCornersColors[(int)Corner::RightBottom] = rightBottom;
		mCornersColors[(int)Corner::LeftBottom] = leftBottom;
	}

	Color4 Sprite::GetCornerColor(Corner corner) const
    {
        return mCornersColors[(int)corner];
    }

    void Sprite::SetLeftTopColor(const Color4& color)
    {
        mCornersColors[(int)Corner::LeftTop] = color;
    }

    Color4 Sprite::GetLeftTopCorner() const
    {
        return mCornersColors[(int)Corner::LeftTop];
    }

    void Sprite::SetRightTopColor(const Color4& color)
    {
        mCornersColors[(int)Corner::RightTop] = color;
    }

    Color4 Sprite::GetRightTopCorner() const
    {
        return mCornersColors[(int)Corner::RightTop];
    }

    void Sprite::SetRightBottomColor(const Color4& color)
    {
        mCornersColors[(int)Corner::RightBottom] = color;
    }

    Color4 Sprite::GetRightBottomCorner() const
    {
        return mCornersColors[(int)Corner::RightBottom];
    }

    void Sprite::SetLeftBottomColor(const Color4& color)
    {
        mCornersColors[(int)Corner::LeftBottom] = color;
    }

    Color4 Sprite::GetLeftBottomCorner() const
    {
        return mCornersColors[(int)Corner::LeftBottom];
    }

    void Sprite::SetFill(float fill)
    {
        if (Math::Equals(mFill, fill))
            return;

        mFill = Math::Clamp01(fill);
        UpdateMesh();
    }

    float Sprite::GetFill() const
    {
        return mFill;
    }

    void Sprite::SetTileScale(float scale)
    {
        mTileScale = Math::Abs(scale);
        UpdateMesh();
    }

    float Sprite::GetTileScale() const
    {
        return mTileScale;
    }

    void Sprite::SetMode(SpriteMode mode)
    {
        if (mode == mMode)
            return;

        mMode = mode;

        switch (mode)
        {
            case SpriteMode::Default:         mMeshBuildFunc = &Sprite::BuildDefaultMesh; break;
            case SpriteMode::Sliced:          mMeshBuildFunc = &Sprite::BuildSlicedMesh; break;
            case SpriteMode::Tiled:           mMeshBuildFunc = &Sprite::BuildTiledMesh; break;
            case SpriteMode::FixedAspect:     mMeshBuildFunc = &Sprite::BuildFixedAspectMesh; break;
            case SpriteMode::FillLeftToRight: mMeshBuildFunc = &Sprite::BuildFillLeftToRightMesh; break;
            case SpriteMode::FillRightToLeft: mMeshBuildFunc = &Sprite::BuildFillRightToLeftMesh; break;
            case SpriteMode::FillUpToDown:    mMeshBuildFunc = &Sprite::BuildFillUpToDownMesh; break;
            case SpriteMode::FillDownToUp:    mMeshBuildFunc = &Sprite::BuildFillDownToUpMesh; break;
            case SpriteMode::Fill360CW:       mMeshBuildFunc = &Sprite::BuildFill360CWMesh; break;
            case SpriteMode::Fill360CCW:      mMeshBuildFunc = &Sprite::BuildFill360CCWMesh; break;
            default:                          mMeshBuildFunc = &Sprite::BuildDefaultMesh; break;
        }

        UpdateMesh();
    }

    SpriteMode Sprite::GetMode() const
    {
        return mMode;
    }

    void Sprite::SetSliceBorder(const BorderI& border)
    {
        if (mSlices == border)
            return;

        mSlices = border;
        UpdateMesh();
    }

    BorderI Sprite::GetSliceBorder() const
    {
        return mSlices;
    }

    void Sprite::SetSliceScale(float scale)
    {
        scale = Math::Abs(scale);
        if (Math::Equals(scale, mSliceScale))
            return;

        mSliceScale = scale;
        UpdateMesh();
    }

    float Sprite::GetSliceScale() const
    {
        return mSliceScale;
    }

    bool Sprite::operator==(const Sprite& other) const
    {
        return IRectDrawable::operator==(other) && mTextureSrcRect == other.mTextureSrcRect && 
            mCornersColors[0] == other.mCornersColors[0] && mCornersColors[1] == other.mCornersColors[1] &&
            mCornersColors[2] == other.mCornersColors[2] && mCornersColors[3] == other.mCornersColors[3] &&
            mImageAsset == other.mImageAsset && mMode == other.mMode && mSlices == other.mSlices &&
            Math::Equals(mTileScale, other.mTileScale) && Math::Equals(mSliceScale, other.mSliceScale) &&
            Math::Equals(mFill, other.mFill);
    }

    bool Sprite::operator!=(const Sprite& other) const
    {
        return !operator==(other);
    }

    void Sprite::LoadFromImage(const AssetRef<ImageAsset>& image, bool setSizeByImage /*= true*/)
    {
        if (!image)
        {
            LoadMonoColor(Color4::White());
            return;
        }

        mImageAsset = image;

        UpdateMaterial();

        mSlices = image->GetMeta()->sliceBorder;

        SetMode(image->GetMeta()->defaultMode);

        if (setSizeByImage)
            SetSize2D((Vec2F)mTextureSrcRect.Size());
        else
            UpdateMesh();
    }

    void Sprite::LoadFromImage(const String& imagePath, bool setSizeByImage /*= true*/)
    {
        AssetRef<ImageAsset> assetRef = DynamicCast<ImageAsset>(o2Assets.GetAssetRef(imagePath).GetRef());
        if (assetRef)
            LoadFromImage(assetRef, setSizeByImage);
        else 
            o2Debug.LogWarning("Can't load sprite from image by path (" + imagePath + "): image isn't exist");
    }

    void Sprite::LoadFromImage(UID imageId, bool setSizeByImage /*= true*/)
    {
        AssetRef<ImageAsset> assetRef = DynamicCast<ImageAsset>(o2Assets.GetAssetRef(imageId).GetRef());
        if (assetRef)
            LoadFromImage(assetRef, setSizeByImage);
        else 
            o2Debug.LogWarning("Can't create sprite from image by id (" + imageId.ToString() + "): image isn't exist");
    }

    void Sprite::LoadMonoColor(const Color4& color)
    {
        mImageAsset = AssetRef<ImageAsset>();
        mMesh.mTexture = TextureRef();
        mMesh.mTextureSrcRect = RectI();
        mColor = color;
        mResultColor = color * mOverrideColor;
        mCornersColors[0] = Color4::White();
        mCornersColors[1] = Color4::White();
        mCornersColors[2] = Color4::White();
        mCornersColors[3] = Color4::White();

        UpdateMesh();
    }

    void Sprite::LoadFromBitmap(const Bitmap& bitmap, bool setSizeByImage /*= true*/)
    {
        mImageAsset = AssetRef<ImageAsset>();
        mMesh.mTexture = TextureRef(bitmap);
        mTextureSrcRect.Set(Vec2F(), mMesh.mTexture->GetSize());
        mMesh.mTextureSrcRect = mTextureSrcRect;

        if (setSizeByImage)
            SetSize2D((Vec2F)mMesh.mTexture->GetSize());
        else 
			UpdateMesh();
    }

    void Sprite::SetImageAsset(const AssetRef<ImageAsset>& asset)
    {
        LoadFromImage(asset, false);
    }

    AssetRef<ImageAsset> Sprite::GetImageAsset() const
    {
        return mImageAsset;
    }

    const String& Sprite::GetImageName() const
    {
        if (mImageAsset)
            return mImageAsset->GetPath();

        return String::empty;
    }

    UID Sprite::GetAtlasAssetId() const
    {
        if (mImageAsset)
            return mImageAsset->GetAtlasUID();

        return UID::empty;
    }

    void Sprite::NormalizeSize()
    {
        SetSize2D((Vec2F)mTextureSrcRect.Size());
    }

    void Sprite::NormalizeAspectByWidth()
    {
        float aspect = (float)mTextureSrcRect.Width()/(float)mTextureSrcRect.Height();
        SetSize(Vec2F(mSize.x, mSize.x/aspect));
    }

    void Sprite::NormalizeAspectByHeight()
    {
        float aspect = (float)mTextureSrcRect.Width()/(float)mTextureSrcRect.Height();
        SetSize(Vec2F(mSize.y*aspect, mSize.y));
    }

    void Sprite::NormalizeAspect()
    {
        float aspect = (float)mTextureSrcRect.Width()/(float)mTextureSrcRect.Height();

        if (aspect > 1.0f)
            SetSize(Vec2F(mSize.y*aspect, mSize.y));
        else
            SetSize(Vec2F(mSize.x, mSize.x/aspect));
    }

    void Sprite::BasisChanged()
    {
        UpdateMesh();
    }

    void Sprite::OnColorChanged()
    {
        UpdateMesh();
    }

    void Sprite::OnMaterialChanged()
    {
        mMesh.SetMaterial(GetMaterial());
        IRectDrawable::OnMaterialChanged();
    }

    void Sprite::UpdateMesh()
    {
        (this->*mMeshBuildFunc)();

        float z = mTransform.origin.z;
        if (!Math::Equals(z, 0.0f))
        {
            Vertex* verts = mMesh.GetVertices<Vertex>();
            for (UInt i = 0; i < mMesh.vertexCount; i++)
                verts[i].z = z;
        }
    }

    void Sprite::BuildDefaultMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        ULong rcc[4];
        for (int i = 0; i < 4; i++)
            rcc[i] = (mResultColor*mCornersColors[i]).ABGR();

        static VertexIndex indexes[] ={ 0, 1, 2, 0, 2, 3 };

        Vertex* verts = mMesh.GetVertices<Vertex>();
        verts[0].Set(transform.origin + transform.yv,                 rcc[0], 0.0f, 0.0f, normal);
        verts[1].Set(transform.origin + transform.yv + transform.xv, rcc[1], 1.0f, 0.0f, normal);
        verts[2].Set(transform.origin + transform.xv,                 rcc[2], 1.0f, 1.0f, normal);
        verts[3].Set(transform.origin,                                 rcc[3], 0.0f, 1.0f, normal);

        memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*6);

        mMesh.vertexCount = 4;
        mMesh.polyCount = 2;
    }

    void Sprite::BuildSlicedMesh()
    {
        Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        Vec2F lastTransformXv = transform.xv;
        float lastSizeX = mSize.x;

        transform.xv *= mFill;
        mSize.x *= mFill;

        ULong rcc[4];
        for (int i = 0; i < 4; i++)
            rcc[i] = (mResultColor*mCornersColors[i]).ABGR();

        static VertexIndex indexes[] ={
            0, 1, 5,    0, 5, 4,    1, 2, 6,    1, 6, 5,    2, 3, 7,    2, 7, 6,
            4, 5, 9,    4, 9, 8,    5, 6, 10,   5, 10, 9,   6, 7, 11,   6, 11, 10,
            8, 9, 13,   8, 13, 12,  9, 10, 14,  9, 14, 13,  10, 11, 15, 10, 15, 14
        };

        Vec2F texSrcSize = mTextureSrcRect.Size();
        Vec2F invTexSrcSize = Vec2F::One()/texSrcSize;
        Vec2F sz = (mSize*mScale).XY();

        float u0 = 0.0f;
        float u1 = (float)mSlices.left*invTexSrcSize.x;
		float u2 = (texSrcSize.x - (float)mSlices.right) * invTexSrcSize.x;
		float u3 = 1.0f;

        float v0 = 0.0f;
        float v1 = (float)mSlices.top*invTexSrcSize.y;
		float v2 = (texSrcSize.y - (float)mSlices.bottom) * invTexSrcSize.y;
		float v3 = 1.0f;

        Vec2F xv = transform.xv/sz.x;
        Vec2F yv = transform.yv/sz.y;

        Vec2F o = transform.origin;

        // a scaled sprite magnifies its corners too; its size alone stretches the middle
        Vec2F sliceScale(Math::Max(Math::Abs(mScale.x)*mSliceScale, FLT_EPSILON), Math::Max(Math::Abs(mScale.y)*mSliceScale, FLT_EPSILON));
        float left = mSlices.left*sliceScale.x, right = mSlices.right*sliceScale.x;
        float bottom = mSlices.bottom*sliceScale.y, top = mSlices.top*sliceScale.y;

        Vec2F r1 = xv*left;
        Vec2F r2 = xv*(sz.x - right);
        Vec2F r3 = transform.xv;

        Vec2F t1 = yv*bottom;
        Vec2F t2 = yv*(sz.y - top);
        Vec2F t3 = transform.yv;

        if (left + right > sz.x)
        {
            float d = (left + right - sz.x)*0.5f;
            r1 -= xv*d;
            r2 += xv*d;

            u1 = (mSlices.left - d/sliceScale.x)*invTexSrcSize.x;
            u2 = (texSrcSize.x - mSlices.right + d/sliceScale.x)*invTexSrcSize.x;
        }

        if (top + bottom > sz.y)
        {
            float d = (top + bottom - sz.y)*0.5f;
            t1 -= yv*d;
            t2 += yv*d;

            v1 = (mSlices.top - d/sliceScale.y)*invTexSrcSize.y;
            v2 = (texSrcSize.y - mSlices.bottom + d/sliceScale.y)*invTexSrcSize.y;
        }

        Vertex* verts = mMesh.GetVertices<Vertex>();

        verts[0].Set(o      + t3, rcc[0], u0, v0, normal);
        verts[1].Set(o + r1 + t3, rcc[0], u1, v0, normal);
        verts[2].Set(o + r2 + t3, rcc[1], u2, v0, normal);
        verts[3].Set(o + r3 + t3, rcc[1], u3, v0, normal);

        verts[4].Set(o      + t2, rcc[0], u0, v1, normal);
        verts[5].Set(o + r1 + t2, rcc[0], u1, v1, normal);
        verts[6].Set(o + r2 + t2, rcc[1], u2, v1, normal);
        verts[7].Set(o + r3 + t2, rcc[1], u3, v1, normal);

        verts[8].Set(o      + t1, rcc[3], u0, v2, normal);
        verts[9].Set(o + r1 + t1, rcc[3], u1, v2, normal);
        verts[10].Set(o + r2 + t1, rcc[2], u2, v2, normal);
        verts[11].Set(o + r3 + t1, rcc[2], u3, v2, normal);

        verts[12].Set(o + Vec2F(), rcc[3], u0, v3, normal);
        verts[13].Set(o      + r1, rcc[3], u1, v3, normal);
        verts[14].Set(o      + r2, rcc[2], u2, v3, normal);
        verts[15].Set(o      + r3, rcc[2], u3, v3, normal);

        memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*18*3);

        mMesh.vertexCount = 16;
        mMesh.polyCount = 18;

        transform.xv = lastTransformXv;
        mSize.x = lastSizeX;
    }

    void Sprite::BuildTiledMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        ULong rcc[4];
        for (int i = 0; i < 4; i++)
            rcc[i] = (mResultColor*mCornersColors[i]).ABGR();

        Vec2F tileSize = (Vec2F)(mTextureSrcRect.Size())*mTileScale;
        Vec2F sz = (mSize*mScale).XY();
        
        if (Math::Equals(tileSize.x, 0.0f) || Math::Equals(tileSize.y, 0.0f))
            return;

        Vec2I tilesCount(Math::CeilToInt(sz.x/tileSize.x), Math::CeilToInt(sz.y/tileSize.y));

        UInt requiredPolygons = tilesCount.x*tilesCount.y*2;
        UInt requiredVecticiesCount = requiredPolygons*2;

        if (mMesh.GetMaxVertexCount() < requiredVecticiesCount || mMesh.GetMaxPolyCount() < requiredPolygons)
            mMesh.Resize(requiredVecticiesCount, requiredPolygons);

        Vec2F xv = transform.xv/sz.x;
        Vec2F yv = transform.yv/sz.y;

        Vec2F o = transform.origin;

        Vertex* verts = mMesh.GetVertices<Vertex>();
        int vi = 0, pi = 0;

        float px0 = 0;
        for (int x = 0; x < tilesCount.x; x++)
        {
            float px = (float)(x + 1)*tileSize.x;
            float u = 1.0f;

            if (px > sz.x)
            {
                u = 1.0f - (px - sz.x)/tileSize.x;
                px = sz.x;
            }

            float py0 = 0;
            for (int y = 0; y < tilesCount.y; y++)
            {
                float py = (float)(y + 1)*tileSize.y;
                float v = 0.0f;

                if (py > sz.y)
                {
                    v = (py - sz.y)/tileSize.y;
                    py = sz.y;
                }

                int vii = vi;
                verts[vi++].Set(o + xv*px0 + yv*py,  rcc[0], 0.0f, v,    normal);
                verts[vi++].Set(o + xv*px  + yv*py,  rcc[1], u,    v,    normal);
                verts[vi++].Set(o + xv*px  + yv*py0, rcc[2], u,    1.0f, normal);
                verts[vi++].Set(o + xv*px0 + yv*py0, rcc[3], 0.0f, 1.0f, normal);

                mMesh.mIndexData[pi++] = vii; mMesh.mIndexData[pi++] = vii + 1; mMesh.mIndexData[pi++] = vii + 2;
                mMesh.mIndexData[pi++] = vii; mMesh.mIndexData[pi++] = vii + 2; mMesh.mIndexData[pi++] = vii + 3;

                py0 = py;
            }

            px0 = px;
        }

        mMesh.vertexCount = vi;
        mMesh.polyCount = pi/3;
    }

    void Sprite::BuildFixedAspectMesh()
    {
        const Basis transform = mTransform.ToBasis();
        const Basis nonSizedTransform = mNonSizedTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        ULong rcc[4];
        for (int i = 0; i < 4; i++)
            rcc[i] = (mResultColor*mCornersColors[i]).ABGR();

        static VertexIndex indexes[] = { 0, 1, 2, 0, 2, 3 };

        Vertex* verts = mMesh.GetVertices<Vertex>();
        Vec2 srcRectSize = mTextureSrcRect.Size();
        float fy = mSize.x/srcRectSize.x*srcRectSize.y;
        if (fy > mSize.y)
        {
            float fx = mSize.y/srcRectSize.y*srcRectSize.x;
            float off = (mSize.x - fx)*0.5f;
            Vec2F offx = nonSizedTransform.xv*off;

            verts[0].Set(transform.origin + transform.yv + offx,                 rcc[0], 0.0f, 0.0f, normal);
            verts[1].Set(transform.origin + transform.yv + transform.xv - offx, rcc[1], 1.0f, 0.0f, normal);
            verts[2].Set(transform.origin + transform.xv - offx,                 rcc[2], 1.0f, 1.0f, normal);
            verts[3].Set(transform.origin + offx,                                 rcc[3], 0.0f, 1.0f, normal);
        }
        else
        {
            float off = (mSize.y - fy)*0.5f;
            Vec2F offy = nonSizedTransform.yv*off;

            verts[0].Set(transform.origin + transform.yv - offy,                 rcc[0], 0.0f, 0.0f, normal);
            verts[1].Set(transform.origin + transform.yv + transform.xv - offy, rcc[1], 1.0f, 0.0f, normal);
            verts[2].Set(transform.origin + transform.xv + offy,                 rcc[2], 1.0f, 1.0f, normal);
            verts[3].Set(transform.origin + offy,                                 rcc[3], 0.0f, 1.0f, normal);
        }

        memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*6);

        mMesh.vertexCount = 4;
        mMesh.polyCount = 2;
    }

    void Sprite::BuildFillLeftToRightMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        float coef = Math::Clamp01(mFill);

        ULong rcc[4];
        rcc[0] = (mResultColor*mCornersColors[0]).ABGR();
        rcc[1] = (mResultColor*Math::Lerp(mCornersColors[0], mCornersColors[1], coef)).ABGR();
        rcc[2] = (mResultColor*Math::Lerp(mCornersColors[3], mCornersColors[2], coef)).ABGR();
        rcc[3] = (mResultColor*mCornersColors[3]).ABGR();

        static VertexIndex indexes[] ={ 0, 1, 2, 0, 2, 3 };

        Vertex* verts = mMesh.GetVertices<Vertex>();
        verts[0].Set(transform.origin + transform.yv,                      rcc[0], 0.0f, 0.0f, normal);
        verts[1].Set(transform.origin + transform.yv + transform.xv*coef, rcc[1], coef, 0.0f, normal);
        verts[2].Set(transform.origin + transform.xv*coef,                 rcc[2], coef, 1.0f, normal);
        verts[3].Set(transform.origin,                                      rcc[3], 0.0f, 1.0f, normal);

        memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*6);

        mMesh.vertexCount = 4;
        mMesh.polyCount = 2;
    }

    void Sprite::BuildFillRightToLeftMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        float coef = Math::Clamp01(mFill);
        float invCoef = 1.0f - coef;

        ULong rcc[4];
        rcc[0] = (mResultColor*Math::Lerp(mCornersColors[1], mCornersColors[0], coef)).ABGR();
        rcc[1] = (mResultColor*mCornersColors[1]).ABGR();
        rcc[2] = (mResultColor*mCornersColors[2]).ABGR();
        rcc[3] = (mResultColor*Math::Lerp(mCornersColors[2], mCornersColors[3], coef)).ABGR();

        static VertexIndex indexes[] ={ 0, 1, 2, 0, 2, 3 };

        Vertex* verts = mMesh.GetVertices<Vertex>();
        verts[0].Set(transform.origin + transform.yv + transform.xv*invCoef, rcc[0], invCoef, 0.0f, normal);
        verts[1].Set(transform.origin + transform.yv + transform.xv,         rcc[1], 1.0f, 0.0f, normal);
        verts[2].Set(transform.origin + transform.xv,                         rcc[2], 1.0f, 1.0f, normal);
        verts[3].Set(transform.origin + transform.xv*invCoef,                 rcc[3], invCoef, 1.0f, normal);

        memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*6);

        mMesh.vertexCount = 4;
        mMesh.polyCount = 2;
    }

    void Sprite::BuildFillUpToDownMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        float coef = Math::Clamp01(mFill);
        float invCoef = 1.0f - coef;

        ULong rcc[4];
        rcc[0] = (mResultColor*mCornersColors[0]).ABGR();
        rcc[1] = (mResultColor*mCornersColors[1]).ABGR();
        rcc[2] = (mResultColor*Math::Lerp(mCornersColors[1], mCornersColors[2], coef)).ABGR();
        rcc[3] = (mResultColor*Math::Lerp(mCornersColors[0], mCornersColors[3], coef)).ABGR();

        static VertexIndex indexes[] ={ 0, 1, 2, 0, 2, 3 };

        Vertex* verts = mMesh.GetVertices<Vertex>();
        verts[0].Set(transform.origin + transform.yv,                         rcc[0], 0.0f, 0.0f, normal);
        verts[1].Set(transform.origin + transform.yv + transform.xv,         rcc[1], 1.0f, 0.0f, normal);
        verts[2].Set(transform.origin + transform.xv + transform.yv*invCoef, rcc[2], 1.0f, coef, normal);
        verts[3].Set(transform.origin + transform.yv*invCoef,                 rcc[3], 0.0f, coef, normal);

        memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*6);

        mMesh.vertexCount = 4;
        mMesh.polyCount = 2;
    }

    void Sprite::BuildFillDownToUpMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        float coef = Math::Clamp01(mFill);

        ULong rcc[4];
        rcc[0] = (mResultColor*Math::Lerp(mCornersColors[3], mCornersColors[0], coef)).ABGR();
        rcc[1] = (mResultColor*Math::Lerp(mCornersColors[2], mCornersColors[1], coef)).ABGR();
        rcc[2] = (mResultColor*mCornersColors[2]).ABGR();
        rcc[3] = (mResultColor*mCornersColors[3]).ABGR();

        static VertexIndex indexes[] ={ 0, 1, 2, 0, 2, 3 };

        Vertex* verts = mMesh.GetVertices<Vertex>();
        verts[0].Set(transform.origin + transform.yv*coef,                 rcc[0], 0.0f, 1.0f - coef, normal);
        verts[1].Set(transform.origin + transform.yv*coef + transform.xv, rcc[1], 1.0f, 1.0f - coef, normal);
        verts[2].Set(transform.origin + transform.xv,                      rcc[2], 1.0f, 1.0f, normal);
        verts[3].Set(transform.origin,                                      rcc[3], 0.0f, 1.0f, normal);

        memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*6);

        mMesh.vertexCount = 4;
        mMesh.polyCount = 2;
    }

    void Sprite::BuildFill360CWMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        float coef = Math::Clamp01(mFill);
        float angle = 360.0f*coef;

        ULong cornerResColr[4];
        for (int i = 0; i < 4; i++)
            cornerResColr[i] = (mResultColor*mCornersColors[i]).ABGR();

        Vec2F zeroPos    = transform.origin + transform.xv*0.5f + transform.yv;
        Vec2F centerPos  = transform.origin + transform.xv*0.5f + transform.yv*0.5f;

        ULong centerResColr = (mResultColor*((mCornersColors[0] + mCornersColors[1] + mCornersColors[2] + mCornersColors[3])*0.25f)).ABGR();
        ULong zeroResColor = (mResultColor*((mCornersColors[0] + mCornersColors[1])*0.5f)).ABGR();

        Vertex* verts = mMesh.GetVertices<Vertex>();

        Vec2F dir = Vec2F::Rotated(Math::Deg2rad(-angle + 90.0f));
        if (angle < 45.0f)
        {
            float dirCoef = 0.5f + dir.x/dir.y*0.5f;
            Vec2F dirPoint = transform.origin + transform.xv*dirCoef + transform.yv;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[0], mCornersColors[1], dirCoef)).ABGR();

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(dirPoint, dirColor, dirCoef, 0.0f, normal);
            verts[2].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 0, 1, 2 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3);
            mMesh.vertexCount = 3;
            mMesh.polyCount = 1;
        }
        else if (angle < 135.0f)
        {
            float dirCoef = 0.5f + dir.y/dir.x*0.5f;
            Vec2F dirPoint = transform.origin + transform.xv + transform.yv*dirCoef;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[2], mCornersColors[1], dirCoef)).ABGR();

            Vec2F cornerPos1 = transform.origin + transform.yv + transform.xv;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos1, cornerResColr[1], 1.0f, 0.0f, normal);
            verts[2].Set(dirPoint, dirColor, 1.0f, 1.0f - dirCoef, normal);
            verts[3].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 0, 1, 3, 1, 2, 3 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*2);
            mMesh.vertexCount = 4;
            mMesh.polyCount = 2;
        }
        else if (angle < 225.0f)
        {
            float dirCoef = 0.5f - dir.x/dir.y*0.5f;
            Vec2F dirPoint = transform.origin + transform.xv*dirCoef;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[3], mCornersColors[2], dirCoef)).ABGR();

            Vec2F cornerPos1 = transform.origin + transform.yv + transform.xv;
            Vec2F cornerPos2 = transform.origin + transform.xv;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos1, cornerResColr[1], 1.0f, 0.0f, normal);
            verts[2].Set(cornerPos2, cornerResColr[2], 1.0f, 1.0f, normal);
            verts[3].Set(dirPoint, dirColor, dirCoef, 1.0f, normal);
            verts[4].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 0, 1, 4, 1, 2, 4, 2, 3, 4 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*3);
            mMesh.vertexCount = 5;
            mMesh.polyCount = 3;
        }
        else if (angle < 315.0f)
        {
            float dirCoef = 0.5f - dir.y/dir.x*0.5f;
            Vec2F dirPoint = transform.origin + transform.yv*dirCoef;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[3], mCornersColors[0], dirCoef)).ABGR();

            Vec2F cornerPos1 = transform.origin + transform.yv + transform.xv;
            Vec2F cornerPos2 = transform.origin + transform.xv;
            Vec2F cornerPos3 = transform.origin;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos1, cornerResColr[1], 1.0f, 0.0f, normal);
            verts[2].Set(cornerPos2, cornerResColr[2], 1.0f, 1.0f, normal);
            verts[3].Set(cornerPos3, cornerResColr[3], 0.0f, 1.0f, normal);
            verts[4].Set(dirPoint, dirColor, 0.0f, 1.0f - dirCoef, normal);
            verts[5].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 0, 1, 5, 1, 2, 5, 2, 3, 5, 3, 4, 5 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*4);
            mMesh.vertexCount = 6;
            mMesh.polyCount = 4;
        }
        else
        {
            float dirCoef = 0.5f + dir.x/dir.y*0.5f;
            Vec2F dirPoint = transform.origin + transform.xv*dirCoef + transform.yv;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[0], mCornersColors[1], dirCoef)).ABGR();

            Vec2F cornerPos0 = transform.origin + transform.yv;
            Vec2F cornerPos1 = transform.origin + transform.yv + transform.xv;
            Vec2F cornerPos2 = transform.origin + transform.xv;
            Vec2F cornerPos3 = transform.origin;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos1, cornerResColr[0], 1.0f, 0.0f, normal);
            verts[2].Set(cornerPos2, cornerResColr[1], 1.0f, 1.0f, normal);
            verts[3].Set(cornerPos3, cornerResColr[2], 0.0f, 1.0f, normal);
            verts[4].Set(cornerPos0, cornerResColr[3], 0.0f, 0.0f, normal);
            verts[5].Set(dirPoint, dirColor, dirCoef, 0.0f, normal);
            verts[6].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 0, 1, 6, 1, 2, 6, 2, 3, 6, 3, 4, 6, 4, 5, 6 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*5);
            mMesh.vertexCount = 7;
            mMesh.polyCount = 5;
        }
    }

    void Sprite::BuildFill360CCWMesh()
    {
        const Basis transform = mTransform.ToBasis();
        Vec2F normal = transform.xv.Normalized();
        float coef = Math::Clamp01(mFill);
        float angle = 360.0f*coef;

        ULong cornerResColr[4];
        for (int i = 0; i < 4; i++)
            cornerResColr[i] = (mResultColor*mCornersColors[i]).ABGR();

        Vec2F zeroPos   = transform.origin + transform.xv*0.5f + transform.yv;
        Vec2F centerPos = transform.origin + transform.xv*0.5f + transform.yv*0.5f;

        ULong centerResColr = (mResultColor*((mCornersColors[0] + mCornersColors[1] + mCornersColors[2] + mCornersColors[3])*0.25f)).ABGR();
        ULong zeroResColor = (mResultColor*((mCornersColors[0] + mCornersColors[1])*0.5f)).ABGR();

        Vertex* verts = mMesh.GetVertices<Vertex>();

        Vec2F dir = Vec2F::Rotated(Math::Deg2rad(angle + 90.0f));
        if (angle < 45.0f)
        {
            float dirCoef = 0.5f + dir.x/dir.y*0.5f;
            Vec2F dirPoint = transform.origin + transform.xv*dirCoef + transform.yv;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[0], mCornersColors[1], dirCoef)).ABGR();

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(dirPoint, dirColor, dirCoef, 0.0f, normal);
            verts[2].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 1, 0, 2 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3);
            mMesh.vertexCount = 3;
            mMesh.polyCount = 1;
        }
        else if (angle < 135.0f)
        {
            float dirCoef = 0.5f - dir.y/dir.x*0.5f;
            Vec2F dirPoint = transform.origin + transform.yv*dirCoef;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[2], mCornersColors[1], dirCoef)).ABGR();

            Vec2F cornerPos0 = transform.origin + transform.yv;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos0, cornerResColr[0], 0.0f, 0.0f, normal);
            verts[2].Set(dirPoint, dirColor, 0.0f, 1.0f - dirCoef, normal);
            verts[3].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 1, 0, 3, 2, 1, 3 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*2);
            mMesh.vertexCount = 4;
            mMesh.polyCount = 2;
        }
        else if (angle < 225.0f)
        {
            float dirCoef = 0.5f - dir.x/dir.y*0.5f;
            Vec2F dirPoint = transform.origin + transform.xv*dirCoef;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[3], mCornersColors[2], dirCoef)).ABGR();

            Vec2F cornerPos0 = transform.origin + transform.yv;
            Vec2F cornerPos3 = transform.origin;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos0, cornerResColr[0], 0.0f, 0.0f, normal);
            verts[2].Set(cornerPos3, cornerResColr[3], 0.0f, 1.0f, normal);
            verts[3].Set(dirPoint, dirColor, dirCoef, 1.0f, normal);
            verts[4].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 1, 0, 4, 2, 1, 4, 3, 2, 4 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*3);
            mMesh.vertexCount = 5;
            mMesh.polyCount = 3;
        }
        else if (angle < 315.0f)
        {
            float dirCoef = 0.5f + dir.y/dir.x*0.5f;
            Vec2F dirPoint = transform.origin + transform.yv*dirCoef + transform.xv;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[3], mCornersColors[0], dirCoef)).ABGR();

            Vec2F cornerPos0 = transform.origin + transform.yv;
            Vec2F cornerPos3 = transform.origin;
            Vec2F cornerPos2 = transform.origin + transform.xv;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos0, cornerResColr[0], 0.0f, 0.0f, normal);
            verts[2].Set(cornerPos3, cornerResColr[3], 0.0f, 1.0f, normal);
            verts[3].Set(cornerPos2, cornerResColr[2], 1.0f, 1.0f, normal);
            verts[4].Set(dirPoint, dirColor, 1.0f, 1.0f - dirCoef, normal);
            verts[5].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 1, 0, 5, 2, 1, 5, 3, 2, 5, 4, 3, 5 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*4);
            mMesh.vertexCount = 6;
            mMesh.polyCount = 4;
        }
        else
        {
            float dirCoef = 0.5f + dir.x/dir.y*0.5f;
            Vec2F dirPoint = transform.origin + transform.xv*dirCoef + transform.yv;
            ULong dirColor = (mResultColor*Math::Lerp(mCornersColors[0], mCornersColors[1], dirCoef)).ABGR();

            Vec2F cornerPos0 = transform.origin + transform.yv;
            Vec2F cornerPos3 = transform.origin;
            Vec2F cornerPos2 = transform.origin + transform.xv;
            Vec2F cornerPos1 = transform.origin + transform.yv + transform.xv;

            verts[0].Set(zeroPos, zeroResColor, 0.5f, 0.0f, normal);
            verts[1].Set(cornerPos0, cornerResColr[0], 0.0f, 0.0f, normal);
            verts[2].Set(cornerPos3, cornerResColr[3], 0.0f, 1.0f, normal);
            verts[3].Set(cornerPos2, cornerResColr[2], 1.0f, 1.0f, normal);
            verts[4].Set(cornerPos1, cornerResColr[1], 1.0f, 0.0f, normal);
            verts[5].Set(dirPoint, dirColor, dirCoef, 0.0f, normal);
            verts[6].Set(centerPos, centerResColr, 0.5f, 0.5f, normal);

            static VertexIndex indexes[] ={ 1, 0, 6, 2, 1, 6, 3, 2, 6, 4, 3, 6, 5, 4, 6 };
            memcpy(mMesh.mIndexData, indexes, sizeof(VertexIndex)*3*5);
            mMesh.vertexCount = 7;
            mMesh.polyCount = 5;
        }
    }

    void Sprite::OnSerialize(DataValue& node) const
    {
        Transform::OnSerialize(node);

        if (!mImageAsset)
        {
            node["mTextureSrcRect"] = mTextureSrcRect;

            if (mMesh.GetTexture())
                node["textureFileName"] = mMesh.GetTexture()->GetFileName();
        }
    }

    void Sprite::OnDeserialized(const DataValue& node)
    {
        Transform::OnDeserialized(node);

        SpriteMode mode = mMode;
        mMode = (SpriteMode)((int)mode + 1);
        SetMode(mode);

		UpdateMaterial();
        UpdateColor();
    }

    void Sprite::OnDeserializedDelta(const DataValue& node, const IObject& origin)
    {
        Transform::OnDeserializedDelta(node, origin);

        SpriteMode mode = mMode;
        mMode = (SpriteMode)((int)mode + 1);
        SetMode(mode);

        UpdateMaterial();
        UpdateColor();
    }

    void Sprite::ReloadImage()
    {
        if (mImageAsset)
        {
            UpdateMaterial();
            UpdateMesh();
        }
    }

    void Sprite::UpdateMaterial()
    {
        if (mImageAsset)
        {
            auto atlasSpriteSource = mImageAsset->GetTextureSource();
            mMesh.mTexture = atlasSpriteSource.texture;
            mTextureSrcRect = atlasSpriteSource.sourceRect;
            mMesh.mTextureSrcRect = mTextureSrcRect;
        }

		mMesh.SetMaterial(GetMaterial());
    }
}
// --- META ---

DECLARE_CLASS(o2::Sprite, o2__Sprite);
// --- END META ---
