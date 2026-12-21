#pragma once

#include "o2/Assets/Asset.h"
#include "o2/Assets/AssetRef.h"

namespace o2
{
    // --------------------------------------------
    // Sound asset. Stores encoded audio file data
    // --------------------------------------------
    class SoundAsset: public Asset
    {
    public:
        class Meta;

        // Encoding of the built file
        enum class Encoding { Auto, Adpcm, Mp3, Vorbis };

    public:
        PROPERTIES(SoundAsset);
        GETTER(char*, data, GetData);        // Data getter
        GETTER(UInt, dataSize, GetDataSize); // Data size getter
        GETTER(float, duration, GetDuration); // Duration getter
        GETTER(Ref<Meta>, meta, GetMeta);     // Meta information getter

    public:
        // Default constructor
        SoundAsset();

        // Copy-constructor
        SoundAsset(const SoundAsset& asset);

        // Destructor
        ~SoundAsset();

        // Check equals operator
        SoundAsset& operator=(const SoundAsset& asset);

        // Returns encoded audio data pointer
        char* GetData() const;

        // Returns encoded audio data size
        UInt GetDataSize() const;

        // Sets encoded audio data
        void SetData(char* data, UInt size);

        // Returns sound duration in seconds
        float GetDuration() const;

        // Returns channels count
        int GetChannelsCount() const;

        // Returns sample rate
        int GetSampleRate() const;

        // Returns meta information, null for a meta saved before sounds had settings
        Ref<Meta> GetMeta() const;

        // Returns extensions string
        static Vector<String> GetFileExtensions();

        // Returns editor sorting weight
        static int GetEditorSorting() { return 95; }

        // Returns editor icon
        static String GetEditorIcon() { return "ui/UI4_big_sound_file_icon.svg"; }

        ASSET_TYPE(SoundAsset, Meta);

    public:
        // -----------------------
        // Platform specified meta
        // -----------------------
        struct PlatformMeta: public ISerializable, public RefCounterable, public ICloneableRef
        {
            Encoding encoding = Encoding::Auto; // Built file encoding, Auto keeps the source file @SERIALIZABLE
            int      bitrate = 128;             // MP3 bitrate, kbit/s @SERIALIZABLE
            float    quality = 3.0f;            // Vorbis quality, -1..10 as oggenc's -q @SERIALIZABLE
            bool     mono = false;              // Mixes the channels down to one @SERIALIZABLE

            bool operator==(const PlatformMeta& other) const;

            SERIALIZABLE(PlatformMeta);
            CLONEABLE_REF(PlatformMeta);
        };

        // ----------------
        // Meta information
        // ----------------
        class Meta: public DefaultAssetMeta<SoundAsset>
        {
        public:
            PlatformMeta common; // Common platform meta @SERIALIZABLE

            Ref<PlatformMeta> ios = nullptr;         // IOS specified meta @SERIALIZABLE
            Ref<PlatformMeta> android = nullptr;     // Android specified meta @SERIALIZABLE
            Ref<PlatformMeta> macOS = nullptr;       // MacOS specified meta @SERIALIZABLE
            Ref<PlatformMeta> windows = nullptr;     // Windows specified meta @SERIALIZABLE
            Ref<PlatformMeta> linuxOS = nullptr;     // Linux specified meta @SERIALIZABLE
            Ref<PlatformMeta> webAssembly = nullptr; // WebAssembly specified meta @SERIALIZABLE

        public:
            // Returns platform meta for specified platform
            PlatformMeta GetResultPlatformMeta(Platform platform) const;

            // Returns true if other meta is equal to this; a meta without settings equals the defaults
            bool IsEqual(AssetMeta* other) const override;

            SERIALIZABLE(Meta);
            CLONEABLE_REF(Meta);
        };

    protected:
        char* mData = nullptr; // Encoded audio data
        UInt  mDataSize = 0;   // Encoded audio data size

        mutable float mDuration = -1.0f; // Decoded duration in seconds, -1 if not parsed yet
        mutable int   mChannels = 0;     // Channels count, 0 if not parsed yet
        mutable int   mSampleRate = 0;   // Sample rate, 0 if not parsed yet

    protected:
        // Loads asset data from file
        void LoadData(const String& path) override;

        // Saves asset data to file
        void SaveData(const String& path) const override;

        // Decodes format info: duration, channels, sample rate
        void ParseFormatInfo() const;

        friend class Assets;
    };
}
// --- META ---

PRE_ENUM_META(o2::SoundAsset::Encoding);

CLASS_BASES_META(o2::SoundAsset)
{
    BASE_CLASS(o2::Asset);
}
END_META;
CLASS_FIELDS_META(o2::SoundAsset)
{
    FIELD().PUBLIC().NAME(data);
    FIELD().PUBLIC().NAME(dataSize);
    FIELD().PUBLIC().NAME(duration);
    FIELD().PUBLIC().NAME(meta);
    FIELD().PROTECTED().DEFAULT_VALUE(nullptr).NAME(mData);
    FIELD().PROTECTED().DEFAULT_VALUE(0).NAME(mDataSize);
    FIELD().PROTECTED().DEFAULT_VALUE(-1.0f).NAME(mDuration);
    FIELD().PROTECTED().DEFAULT_VALUE(0).NAME(mChannels);
    FIELD().PROTECTED().DEFAULT_VALUE(0).NAME(mSampleRate);
}
END_META;
CLASS_METHODS_META(o2::SoundAsset)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().CONSTRUCTOR(const SoundAsset&);
    FUNCTION().PUBLIC().SIGNATURE(char*, GetData);
    FUNCTION().PUBLIC().SIGNATURE(UInt, GetDataSize);
    FUNCTION().PUBLIC().SIGNATURE(void, SetData, char*, UInt);
    FUNCTION().PUBLIC().SIGNATURE(float, GetDuration);
    FUNCTION().PUBLIC().SIGNATURE(int, GetChannelsCount);
    FUNCTION().PUBLIC().SIGNATURE(int, GetSampleRate);
    FUNCTION().PUBLIC().SIGNATURE(Ref<Meta>, GetMeta);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(Vector<String>, GetFileExtensions);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(int, GetEditorSorting);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(String, GetEditorIcon);
    FUNCTION().PROTECTED().SIGNATURE(void, LoadData, const String&);
    FUNCTION().PROTECTED().SIGNATURE(void, SaveData, const String&);
    FUNCTION().PROTECTED().SIGNATURE(void, ParseFormatInfo);
}
END_META;

CLASS_BASES_META(o2::SoundAsset::PlatformMeta)
{
    BASE_CLASS(o2::ISerializable);
    BASE_CLASS(o2::RefCounterable);
    BASE_CLASS(o2::ICloneableRef);
}
END_META;
CLASS_FIELDS_META(o2::SoundAsset::PlatformMeta)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(Encoding::Auto).NAME(encoding);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(128).NAME(bitrate);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(3.0f).NAME(quality);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(false).NAME(mono);
}
END_META;
CLASS_METHODS_META(o2::SoundAsset::PlatformMeta)
{
}
END_META;

CLASS_BASES_META(o2::SoundAsset::Meta)
{
    BASE_CLASS(o2::DefaultAssetMeta<SoundAsset>);
}
END_META;
CLASS_FIELDS_META(o2::SoundAsset::Meta)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(common);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(nullptr).NAME(ios);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(nullptr).NAME(android);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(nullptr).NAME(macOS);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(nullptr).NAME(windows);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(nullptr).NAME(linuxOS);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().DEFAULT_VALUE(nullptr).NAME(webAssembly);
}
END_META;
CLASS_METHODS_META(o2::SoundAsset::Meta)
{

    FUNCTION().PUBLIC().SIGNATURE(PlatformMeta, GetResultPlatformMeta, Platform);
    FUNCTION().PUBLIC().SIGNATURE(bool, IsEqual, AssetMeta*);
}
END_META;
// --- END META ---
