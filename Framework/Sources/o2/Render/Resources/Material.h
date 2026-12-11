#pragma once

#if defined PLATFORM_WINDOWS
#include "o2/Render/Platforms/Windows/MaterialBase.h"
#elif defined PLATFORM_ANDROID
#include "o2/Render/Platforms/Android/MaterialBase.h"
#elif defined PLATFORM_MAC
#include "o2/Render/Platforms/Mac/MaterialBase.h"
#elif defined PLATFORM_IOS
#include "o2/Render/Platforms/iOS/MaterialBase.h"
#elif defined PLATFORM_WASM
#include "o2/Render/Platforms/WebAssembly/MaterialBase.h"
#elif defined(PLATFORM_LINUX)
#include "o2/Render/Platforms/Linux/MaterialBase.h"
#endif

#include "o2/Assets/Types/ImageAsset.h"
#include "o2/Render/Resources/Shader.h"
#include "o2/Render/Resources/TextureRef.h"
#include "o2/Render/Resources/TextureSource.h"
#include "o2/Utils/Basic/ICloneable.h"
#include "o2/Utils/Math/Color.h"
#include "o2/Utils/Math/Vector2.h"
#include "o2/Utils/Property.h"
#include "o2/Utils/Serialization/Serializable.h"
#include "o2/Utils/Types/CommonTypes.h"
#include "o2/Utils/Types/Containers/Map.h"
#include "o2/Utils/Types/Containers/Vector.h"

#include <functional>

namespace o2
{
    class Render;
    class Material;

    // -----------------------------------------------------------------------
    // Shader parameter interface. Stores a named value to be passed
    // as a uniform to the GPU shader program. Supports serialization
    // so material parameters can be saved/loaded through the asset system.
    // -----------------------------------------------------------------------
    class IShaderParam : public ISerializable, public RefCounterable, public ICloneableRef
    {
    public:
        PROPERTIES(IShaderParam);
        PROPERTY(String, name, SetName, GetName); // Uniform name property

    public:
        // Virtual destructor
        virtual ~IShaderParam() {}

        // Returns the uniform name this parameter is bound to
        const String& GetName() const;

        // Sets the uniform name this parameter is bound to
        void SetName(const String& name);

        // Computes a hash of the parameter name and value for batch comparison
        virtual size_t ComputeHash() const;

        SERIALIZABLE(IShaderParam);
        CLONEABLE_REF(IShaderParam);

    protected:
        String mName; // Uniform name in the shader program @SERIALIZABLE
    };

    // -------------------------------------------------------
    // Float shader parameter. Maps to a GLSL float uniform.
    // -------------------------------------------------------
    class ShaderParamFloat : public IShaderParam
    {
    public:
        PROPERTIES(ShaderParamFloat);
        PROPERTY(float, value, SetValue, GetValue);  // Float value property

    public:
        // Default constructor
        ShaderParamFloat();

        // Constructor with uniform name and initial value @SCRIPTABLE
        ShaderParamFloat(const String& name, float value);

        // Returns the float value
        float GetValue() const;

        // Sets the float value @SCRIPTABLE
        void SetValue(float value);

        // Computes hash from name and float value
        size_t ComputeHash() const override;

        SERIALIZABLE(ShaderParamFloat);
        CLONEABLE_REF(ShaderParamFloat);

    protected:
        float mValue = 0.0f; // Float uniform value @SERIALIZABLE
    };

    // -------------------------------------------------------
    // Vec2 shader parameter. Maps to a GLSL vec2 uniform.
    // -------------------------------------------------------
    class ShaderParamVec2 : public IShaderParam
    {
    public:
        PROPERTIES(ShaderParamVec2);
        PROPERTY(Vec2F, value, SetValue, GetValue);    // Vec2 value property

    public:
        // Default constructor
        ShaderParamVec2();

        // Constructor with uniform name and initial value
        ShaderParamVec2(const String& name, const Vec2F& value);

        // Returns the Vec2F value
        const Vec2F& GetValue() const;

        // Sets the Vec2F value
        void SetValue(const Vec2F& value);

        // Computes hash from name and vec2 value
        size_t ComputeHash() const override;

        SERIALIZABLE(ShaderParamVec2);
        CLONEABLE_REF(ShaderParamVec2);

    protected:
        Vec2F mValue; // Vec2 uniform value @SERIALIZABLE
    };

    // -------------------------------------------------------
    // Color shader parameter. Maps to a GLSL vec4 uniform
    // representing an RGBA color.
    // -------------------------------------------------------
    class ShaderParamColor : public IShaderParam
    {
    public:
        PROPERTIES(ShaderParamColor);
        PROPERTY(Color4, value, SetValue, GetValue);     // Color value property

    public:
        // Default constructor
        ShaderParamColor();

        // Constructor with uniform name and initial color value @SCRIPTABLE
        ShaderParamColor(const String& name, const Color4& value);

        // Returns the Color4 value
        const Color4& GetValue() const;

        // Sets the Color4 value @SCRIPTABLE
        void SetValue(const Color4& value);

        // Computes hash from name and color ABGR representation
        size_t ComputeHash() const override;

        SERIALIZABLE(ShaderParamColor);
        CLONEABLE_REF(ShaderParamColor);

    protected:
        Color4 mValue = Color4::White(); // Color uniform value @SERIALIZABLE
    };

    // -------------------------------------------------------
    // Integer shader parameter. Maps to a GLSL int uniform.
    // -------------------------------------------------------
    class ShaderParamInt : public IShaderParam
    {
    public:
        PROPERTIES(ShaderParamInt);
        PROPERTY(int, value, SetValue, GetValue);    // Int value property

    public:
        // Default constructor
        ShaderParamInt();

        // Constructor with uniform name and initial value
        ShaderParamInt(const String& name, int value);

        // Returns the integer value
        int GetValue() const;

        // Sets the integer value
        void SetValue(int value);

        // Computes hash from name and int value
        size_t ComputeHash() const override;

        SERIALIZABLE(ShaderParamInt);
        CLONEABLE_REF(ShaderParamInt);

    protected:
        int mValue = 0; // Int uniform value @SERIALIZABLE
    };

    // ------------------------------------------------------------------------
    // Float vector shader parameter. Maps to an array member (e.g. float4[N])
    // of the shader parameters structure, written as raw packed floats.
    // ------------------------------------------------------------------------
    class ShaderParamFloatVector : public IShaderParam
    {
    public:
        PROPERTIES(ShaderParamFloatVector);
        PROPERTY(Vector<float>, value, SetValue, GetValue); // Float values property

    public:
        // Default constructor
        ShaderParamFloatVector();

        // Constructor with uniform name and initial values
        ShaderParamFloatVector(const String& name, const Vector<float>& value);

        // Returns the float values
        const Vector<float>& GetValue() const;

        // Sets the float values
        void SetValue(const Vector<float>& value);

        // Computes hash from name and values
        size_t ComputeHash() const override;

        SERIALIZABLE(ShaderParamFloatVector);
        CLONEABLE_REF(ShaderParamFloatVector);

    protected:
        Vector<float> mValue; // Float values @SERIALIZABLE
    };

    // -----------------------------------------------------------------------
    // Texture sampler attribute for a material. Binds a texture (from an
    // ImageAsset) to a named sampler uniform in the shader, along with
    // a texcoord attribute and src rect for UV remapping.
    // -----------------------------------------------------------------------
    struct TextureSampler : public ISerializable
    {
        String               samplerUniformName; // Shader uniform name (e.g. "u_texture2") @SERIALIZABLE
        String               texCoordsAttrName;  // Shader attribute name (e.g. "a_texCoords2") @SERIALIZABLE
        AssetRef<ImageAsset> image;              // Source image asset (provides texture + src rect) @SERIALIZABLE

        TextureRef textureOverride; // Runtime texture override, has priority over image; not serialized

    public:
		// Returns the texture override if set, otherwise texture from the image asset
        TextureRef GetTexture() const;

		// Returns the source rectangle from the image asset; empty rect for texture override
        RectI GetSrcRect() const;

        bool operator==(const TextureSampler& other) const;

        SERIALIZABLE(TextureSampler);
    };

    // -----------------------------------------------------------------------
    // Material render primitive. Combines a vertex shader, a fragment shader,
    // an optional texture, and a set of shader parameters into a single
    // rendering state. Links shaders into a GPU program and caches uniform
    // and attribute locations. Provides a hash for efficient batch comparison.
    // -----------------------------------------------------------------------
    class Material : public MaterialBase, virtual public ISerializable, public RefCounterable, virtual public ICloneableRef
    {
    public:
        PROPERTIES(Material);
        GETTER(bool, ready, IsReady);                                          // Ready state getter
        PROPERTY(TextureRef, texture, SetTexture, GetTexture);                 // Material texture property @EDITOR_IGNORE
        PROPERTY(BlendMode, blendMode, SetBlendMode, GetBlendMode); // Blend mode for rendering @SCRIPTABLE
        PROPERTY(CullMode, cullMode, SetCullMode, GetCullMode);     // Faces not drawn @SCRIPTABLE

    public:
        // Default constructor @SCRIPTABLE
        Material();

        // Copy-constructor, clones parameters and rebuilds the program
        Material(const Material& other);

        // Destructor, releases GPU program
        ~Material();

        // Sets the vertex shader. Invalidates the compiled program @SCRIPTABLE
        void SetVertexShader(const Ref<Shader>& shader);

        // Returns the vertex shader reference
        const Ref<Shader>& GetVertexShader() const;

        // Sets the fragment shader. Invalidates the compiled program @SCRIPTABLE
        void SetFragmentShader(const Ref<Shader>& shader);

        // Returns the fragment shader reference
        const Ref<Shader>& GetFragmentShader() const;

        // Sets the material texture
        void SetTexture(const TextureRef& texture);

        // Returns the material texture
        const TextureRef& GetTexture() const;

        // Sets blend mode for rendering
        void SetBlendMode(BlendMode blendMode);

        // Returns blend mode
        BlendMode GetBlendMode() const;

        // Sets which faces are not drawn: the back ones of closed meshes cost the vertex and the pixel work for nothing
        void SetCullMode(CullMode mode);

        // Returns which faces are not drawn
        CullMode GetCullMode() const;

        // Returns a shader parameter by uniform name, or nullptr if not found @SCRIPTABLE
        Ref<IShaderParam> GetShaderParam(const String& name) const;

        // Returns all shader parameters as a name-to-parameter map
        Map<String, Ref<IShaderParam>> GetAllShaderParamsMap() const;

        // Adds a shader parameter, replacing any existing parameter with the same name @SCRIPTABLE
        void AddParam(const Ref<IShaderParam>& param);

        // Removes a shader parameter by uniform name
        void RemoveParam(const String& name);

        // Returns all shader parameters
        const Vector<Ref<IShaderParam>>& GetParams() const;

        // Replaces all shader parameters
        void SetParams(const Vector<Ref<IShaderParam>>& params);

        // Adds a texture sampler attribute. Invalidates the program
        void AddTextureSampler(const TextureSampler& sampler);

        // Removes a texture sampler by uniform name. Invalidates the program
        void RemoveTextureSampler(const String& samplerUniformName);

        // Returns all texture samplers
        const Vector<TextureSampler>& GetTextureSamplers() const;

        // Sets runtime texture override for sampler by uniform name. Doesn't invalidate the program
        void SetSamplerTextureOverride(const String& samplerUniformName, const TextureRef& texture);

        // Returns the total number of texture channels (1 primary + extra samplers)
        int GetTotalTextureChannelsCount() const;

        // Sets number of color attachments the material renders to (MRT). Invalidates the program
        void SetColorAttachmentsCount(int count);

        // Returns number of color attachments the material renders to
        int GetColorAttachmentsCount() const;

        // Sets color attachment texture formats (MRT), also sets attachments count. Invalidates the program
        void SetColorAttachmentFormats(const Vector<TextureFormat>& formats);

        // Returns color attachment texture formats; empty - all attachments use the default format
        const Vector<TextureFormat>& GetColorAttachmentFormats() const;

        // Marks the material shaders as expecting the skinned vertex layout (SkinnedVertex)
        void SetVertexLayoutSkinned(bool skinned);

        // Returns true when the material shaders expect the skinned vertex layout
        bool IsVertexLayoutSkinned() const;

        // Creates material from builtin shader source files (BuiltAssets/FrameworkData/Shaders/<name>.vsh/.fsh);
        // returns null when files are missing or compilation fails. The material isn't built yet
        static Ref<Material> CreateFromBuiltinShaders(const String& shadersName);

        // Creates material from builtin shader source files with the header put before both sources (a "#version" line
        // and defines); returns null when files are missing or compilation fails. The material isn't built yet
        static Ref<Material> CreateFromBuiltinShaders(const String& shadersName, const String& sourcesHeader);

        // Links the vertex and fragment shaders into a GPU program. Returns true on success @SCRIPTABLE
        bool Build();

        // Returns true when the shader program is compiled and ready for rendering
        bool IsReady() const;

        // Returns the cached material hash, recomputing if dirty
        size_t GetHash();

        // Marks the hash as needing recomputation (call after changing params at runtime) @SCRIPTABLE
        void InvalidateHash();

        // Applies custom shader parameters as uniforms on the currently active program
        void ApplyParams() const;

        // Returns transform matrix uniform location
        int GetTransformUniform() const;

        // Returns texture sampler uniform location
        int GetTextureUniform() const;

        // Returns vertex position attribute location
        int GetPositionAttribute() const;

        // Returns vertex color attribute location
        int GetColorAttribute() const;

        // Returns texture coordinate attribute location
        int GetTexCoordsAttribute() const;

        // Returns normal attribute location
        int GetNormalAttribute() const;

        SERIALIZABLE(Material);

    protected:
		Ref<Shader> mVertexShader;   // Vertex shader reference
		Ref<Shader> mFragmentShader; // Fragment shader reference

        TextureRef mTexture; // Optional primary material texture

        BlendMode mBlendMode = BlendMode::Normal; // Blend mode for rendering @SERIALIZABLE

        CullMode mCullMode = CullMode::None; // Faces not drawn @SERIALIZABLE

        int mColorAttachmentsCount = 1; // Number of color attachments material renders to (MRT) @SERIALIZABLE

        Vector<TextureFormat> mColorAttachmentFormats; // Per-attachment texture formats; empty - default format @SERIALIZABLE

        bool mVertexLayoutSkinned = false; // True when shaders expect the skinned vertex layout; runtime only

		Vector<Ref<IShaderParam>> mParams;   // Shader parameter list @SERIALIZABLE @EDITOR_PROPERTY @EXPANDED_BY_DEFAULT
		Vector<TextureSampler>    mSamplers; // Additional texture samplers @SERIALIZABLE @EDITOR_PROPERTY @EXPANDED_BY_DEFAULT

        size_t mHash = 0;         // Cached material state hash
        bool   mHashDirty = true; // True when hash needs recomputation
        bool   mReady = false;    // True when program is linked successfully

    protected:
        // Platform-specific program linking
        bool PlatformBuild();

        // Platform-specific program destruction
        void PlatformDestroy();

        // Platform-specific uniform application
        void PlatformApplyParams() const;

        // Computes the material state hash using std::hash
		size_t ComputeHash() const;

		// Completion deserialization delta callback
		void OnDeserializedDelta(const DataValue& node, const IObject& origin) override;

        friend class Render;
        friend class Ref<Material>;
        FRIEND_REF_MAKE();
    };
}
// --- META ---

CLASS_BASES_META(o2::IShaderParam)
{
    BASE_CLASS(o2::ISerializable);
    BASE_CLASS(o2::RefCounterable);
    BASE_CLASS(o2::ICloneableRef);
}
END_META;
CLASS_FIELDS_META(o2::IShaderParam)
{
    FIELD().PUBLIC().NAME(name);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().NAME(mName);
}
END_META;
CLASS_METHODS_META(o2::IShaderParam)
{

    FUNCTION().PUBLIC().SIGNATURE(const String&, GetName);
    FUNCTION().PUBLIC().SIGNATURE(void, SetName, const String&);
    FUNCTION().PUBLIC().SIGNATURE(size_t, ComputeHash);
}
END_META;

CLASS_BASES_META(o2::ShaderParamFloat)
{
    BASE_CLASS(o2::IShaderParam);
}
END_META;
CLASS_FIELDS_META(o2::ShaderParamFloat)
{
    FIELD().PUBLIC().NAME(value);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(0.0f).NAME(mValue);
}
END_META;
CLASS_METHODS_META(o2::ShaderParamFloat)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().CONSTRUCTOR(const String&, float);
    FUNCTION().PUBLIC().SIGNATURE(float, GetValue);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(void, SetValue, float);
    FUNCTION().PUBLIC().SIGNATURE(size_t, ComputeHash);
}
END_META;

CLASS_BASES_META(o2::ShaderParamVec2)
{
    BASE_CLASS(o2::IShaderParam);
}
END_META;
CLASS_FIELDS_META(o2::ShaderParamVec2)
{
    FIELD().PUBLIC().NAME(value);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().NAME(mValue);
}
END_META;
CLASS_METHODS_META(o2::ShaderParamVec2)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().CONSTRUCTOR(const String&, const Vec2F&);
    FUNCTION().PUBLIC().SIGNATURE(const Vec2F&, GetValue);
    FUNCTION().PUBLIC().SIGNATURE(void, SetValue, const Vec2F&);
    FUNCTION().PUBLIC().SIGNATURE(size_t, ComputeHash);
}
END_META;

CLASS_BASES_META(o2::ShaderParamColor)
{
    BASE_CLASS(o2::IShaderParam);
}
END_META;
CLASS_FIELDS_META(o2::ShaderParamColor)
{
    FIELD().PUBLIC().NAME(value);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(Color4::White()).NAME(mValue);
}
END_META;
CLASS_METHODS_META(o2::ShaderParamColor)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().CONSTRUCTOR(const String&, const Color4&);
    FUNCTION().PUBLIC().SIGNATURE(const Color4&, GetValue);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(void, SetValue, const Color4&);
    FUNCTION().PUBLIC().SIGNATURE(size_t, ComputeHash);
}
END_META;

CLASS_BASES_META(o2::ShaderParamInt)
{
    BASE_CLASS(o2::IShaderParam);
}
END_META;
CLASS_FIELDS_META(o2::ShaderParamInt)
{
    FIELD().PUBLIC().NAME(value);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(0).NAME(mValue);
}
END_META;
CLASS_METHODS_META(o2::ShaderParamInt)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().CONSTRUCTOR(const String&, int);
    FUNCTION().PUBLIC().SIGNATURE(int, GetValue);
    FUNCTION().PUBLIC().SIGNATURE(void, SetValue, int);
    FUNCTION().PUBLIC().SIGNATURE(size_t, ComputeHash);
}
END_META;

CLASS_BASES_META(o2::ShaderParamFloatVector)
{
    BASE_CLASS(o2::IShaderParam);
}
END_META;
CLASS_FIELDS_META(o2::ShaderParamFloatVector)
{
    FIELD().PUBLIC().NAME(value);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().NAME(mValue);
}
END_META;
CLASS_METHODS_META(o2::ShaderParamFloatVector)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().CONSTRUCTOR(const String&, const Vector<float>&);
    FUNCTION().PUBLIC().SIGNATURE(const Vector<float>&, GetValue);
    FUNCTION().PUBLIC().SIGNATURE(void, SetValue, const Vector<float>&);
    FUNCTION().PUBLIC().SIGNATURE(size_t, ComputeHash);
}
END_META;

CLASS_BASES_META(o2::TextureSampler)
{
    BASE_CLASS(o2::ISerializable);
}
END_META;
CLASS_FIELDS_META(o2::TextureSampler)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(samplerUniformName);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(texCoordsAttrName);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(image);
    FIELD().PUBLIC().NAME(textureOverride);
}
END_META;
CLASS_METHODS_META(o2::TextureSampler)
{

    FUNCTION().PUBLIC().SIGNATURE(TextureRef, GetTexture);
    FUNCTION().PUBLIC().SIGNATURE(RectI, GetSrcRect);
}
END_META;

CLASS_BASES_META(o2::Material)
{
    BASE_CLASS(o2::MaterialBase);
    BASE_CLASS(o2::ISerializable);
    BASE_CLASS(o2::RefCounterable);
    BASE_CLASS(o2::ICloneableRef);
}
END_META;
CLASS_FIELDS_META(o2::Material)
{
    FIELD().PUBLIC().NAME(ready);
    FIELD().PUBLIC().EDITOR_IGNORE_ATTRIBUTE().NAME(texture);
    FIELD().PUBLIC().SCRIPTABLE_ATTRIBUTE().NAME(blendMode);
    FIELD().PUBLIC().SCRIPTABLE_ATTRIBUTE().NAME(cullMode);
    FIELD().PROTECTED().NAME(mVertexShader);
    FIELD().PROTECTED().NAME(mFragmentShader);
    FIELD().PROTECTED().NAME(mTexture);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(BlendMode::Normal).NAME(mBlendMode);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(CullMode::None).NAME(mCullMode);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(1).NAME(mColorAttachmentsCount);
    FIELD().PROTECTED().SERIALIZABLE_ATTRIBUTE().NAME(mColorAttachmentFormats);
    FIELD().PROTECTED().DEFAULT_VALUE(false).NAME(mVertexLayoutSkinned);
    FIELD().PROTECTED().EDITOR_PROPERTY_ATTRIBUTE().EXPANDED_BY_DEFAULT_ATTRIBUTE().SERIALIZABLE_ATTRIBUTE().NAME(mParams);
    FIELD().PROTECTED().EDITOR_PROPERTY_ATTRIBUTE().EXPANDED_BY_DEFAULT_ATTRIBUTE().SERIALIZABLE_ATTRIBUTE().NAME(mSamplers);
    FIELD().PROTECTED().DEFAULT_VALUE(0).NAME(mHash);
    FIELD().PROTECTED().DEFAULT_VALUE(true).NAME(mHashDirty);
    FIELD().PROTECTED().DEFAULT_VALUE(false).NAME(mReady);
}
END_META;
CLASS_METHODS_META(o2::Material)
{

    typedef Map<String, Ref<IShaderParam>> _tmp1;

    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().CONSTRUCTOR();
    FUNCTION().PUBLIC().CONSTRUCTOR(const Material&);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(void, SetVertexShader, const Ref<Shader>&);
    FUNCTION().PUBLIC().SIGNATURE(const Ref<Shader>&, GetVertexShader);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(void, SetFragmentShader, const Ref<Shader>&);
    FUNCTION().PUBLIC().SIGNATURE(const Ref<Shader>&, GetFragmentShader);
    FUNCTION().PUBLIC().SIGNATURE(void, SetTexture, const TextureRef&);
    FUNCTION().PUBLIC().SIGNATURE(const TextureRef&, GetTexture);
    FUNCTION().PUBLIC().SIGNATURE(void, SetBlendMode, BlendMode);
    FUNCTION().PUBLIC().SIGNATURE(BlendMode, GetBlendMode);
    FUNCTION().PUBLIC().SIGNATURE(void, SetCullMode, CullMode);
    FUNCTION().PUBLIC().SIGNATURE(CullMode, GetCullMode);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(Ref<IShaderParam>, GetShaderParam, const String&);
    FUNCTION().PUBLIC().SIGNATURE(_tmp1, GetAllShaderParamsMap);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(void, AddParam, const Ref<IShaderParam>&);
    FUNCTION().PUBLIC().SIGNATURE(void, RemoveParam, const String&);
    FUNCTION().PUBLIC().SIGNATURE(const Vector<Ref<IShaderParam>>&, GetParams);
    FUNCTION().PUBLIC().SIGNATURE(void, SetParams, const Vector<Ref<IShaderParam>>&);
    FUNCTION().PUBLIC().SIGNATURE(void, AddTextureSampler, const TextureSampler&);
    FUNCTION().PUBLIC().SIGNATURE(void, RemoveTextureSampler, const String&);
    FUNCTION().PUBLIC().SIGNATURE(const Vector<TextureSampler>&, GetTextureSamplers);
    FUNCTION().PUBLIC().SIGNATURE(void, SetSamplerTextureOverride, const String&, const TextureRef&);
    FUNCTION().PUBLIC().SIGNATURE(int, GetTotalTextureChannelsCount);
    FUNCTION().PUBLIC().SIGNATURE(void, SetColorAttachmentsCount, int);
    FUNCTION().PUBLIC().SIGNATURE(int, GetColorAttachmentsCount);
    FUNCTION().PUBLIC().SIGNATURE(void, SetColorAttachmentFormats, const Vector<TextureFormat>&);
    FUNCTION().PUBLIC().SIGNATURE(const Vector<TextureFormat>&, GetColorAttachmentFormats);
    FUNCTION().PUBLIC().SIGNATURE(void, SetVertexLayoutSkinned, bool);
    FUNCTION().PUBLIC().SIGNATURE(bool, IsVertexLayoutSkinned);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(Ref<Material>, CreateFromBuiltinShaders, const String&);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(Ref<Material>, CreateFromBuiltinShaders, const String&, const String&);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(bool, Build);
    FUNCTION().PUBLIC().SIGNATURE(bool, IsReady);
    FUNCTION().PUBLIC().SIGNATURE(size_t, GetHash);
    FUNCTION().PUBLIC().SCRIPTABLE_ATTRIBUTE().SIGNATURE(void, InvalidateHash);
    FUNCTION().PUBLIC().SIGNATURE(void, ApplyParams);
    FUNCTION().PUBLIC().SIGNATURE(int, GetTransformUniform);
    FUNCTION().PUBLIC().SIGNATURE(int, GetTextureUniform);
    FUNCTION().PUBLIC().SIGNATURE(int, GetPositionAttribute);
    FUNCTION().PUBLIC().SIGNATURE(int, GetColorAttribute);
    FUNCTION().PUBLIC().SIGNATURE(int, GetTexCoordsAttribute);
    FUNCTION().PUBLIC().SIGNATURE(int, GetNormalAttribute);
    FUNCTION().PROTECTED().SIGNATURE(bool, PlatformBuild);
    FUNCTION().PROTECTED().SIGNATURE(void, PlatformDestroy);
    FUNCTION().PROTECTED().SIGNATURE(void, PlatformApplyParams);
    FUNCTION().PROTECTED().SIGNATURE(size_t, ComputeHash);
    FUNCTION().PROTECTED().SIGNATURE(void, OnDeserializedDelta, const DataValue&, const IObject&);
}
END_META;
// --- END META ---
