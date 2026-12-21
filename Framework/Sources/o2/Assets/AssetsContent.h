#pragma once

#include "o2/Utils/Serialization/DataValue.h"
#include "o2/Utils/Types/Containers/Map.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // Returns FNV-1a 64 of the bytes as 16 lowercase hex digits
    String Fnv1a64(const char* data, size_t size);

    // Returns FNV-1a 64 of the string's bytes as 16 lowercase hex digits
    String Fnv1a64(const String& data);

    // Returns SHA-256 of the bytes as 64 lowercase hex digits
    String Sha256Hex(const char* data, size_t size);

    // Returns SHA-256 of the string's bytes as 64 lowercase hex digits
    String Sha256Hex(const String& data);

    // ---------------------------------------------------------------------------------------------
    // An archive of content files, .o2pack: a pack's files or a part of a patch. The format is in
    // o2libs/Modules/Packs/PROTOCOL.md: "O2PK", format, a JSON header, the files' bytes (zlib or raw)
    // ---------------------------------------------------------------------------------------------
    struct ContentArchive
    {
        struct File
        {
            String path; // Path from the platform root: "Data/...", "Data.json"
            String data; // Content
        };

        String         unit;          // "build" or the pack's name
        String         kind = "base"; // "base" (a pack's files) or "patch" (a part of a patch)
        Vector<File>   files;         // Files, whole
        Vector<String> removed;       // Paths the patch part deletes from the unit

    public:
        // Reads the archive's bytes. Returns false with the reason when they are broken
        bool Read(const String& bytes, String* error = nullptr);

        // Returns the archive's bytes; a file goes compressed when that makes it smaller
        String Write() const;
    };

    // A file of a platform root as an index of content has it
    struct ContentFile
    {
        UInt64 size = 0;
        String sha; // SHA-256 of its bytes
    };

    // ----------------------------------------------------------------------------------------------------------
    // The content of a build (o2libs/Modules/Packs/PROTOCOL.md §2, §3, §7), made of a complete platform root:
    // Data/**, Data.json and Packs.json. Packs.json names each pack's files, every other file is the build's.
    // A base is the index of the root and one archive per pack; a patch is every file of a later root against
    // a base's index, one archive per unit it touches. Archives are named by their SHA-256
    // ----------------------------------------------------------------------------------------------------------
    class AssetsContent
    {
    public:
        static const String buildUnit; // The unit of the files no pack names

    public:
        // Is it a name a pack can have: lower-case letters and digits, '_' and '-' after the first, up to 64, not "build"
        static bool IsValidPackName(const String& name);

        // Returns the content files of the platform root as paths from it, sorted; symlinks are not followed
        static Vector<String> ListFiles(const String& root);

        // Fills path -> size and SHA-256 for every content file of the root
        static bool IndexFiles(const String& root, Map<String, ContentFile>& files, String& error);

        // Reads the root's Packs.json: pack -> its files, sorted, for the packs that have files; no Packs.json - no packs
        static bool ReadPacks(const String& root, Map<String, Vector<String>>& packs, String& error);

        // Writes the base of the root into the folder: index.json and an archive per pack. `index` gets index.json
        static bool Package(const String& root, const String& folder, const String& platform, DataDocument& index,
                            String& error);

        // Plans the patch of the files against a base's (unit -> path -> [size, SHA-256]): an array of changes
        static bool PlanPatch(const DataValue& baseFiles, const Map<String, ContentFile>& files,
                              const Map<String, Vector<String>>& packs, DataValue& plan, String& error);

        // Writes an archive per unit of the plan, of the files under the root, into the folder; `parts` gets
        // unit -> id, size, hash, files, removed. Fails when a file is not what the plan says any more
        static bool WritePatch(const DataValue& plan, const String& root, const String& folder, DataValue& parts,
                               String& error);

        // Plans the patch of the root against the base's files and writes it: `result` gets { plan, parts }
        static bool MakePatch(const String& root, const DataValue& baseFiles, const String& folder, DataDocument& result,
                              String& error);
    };
}
