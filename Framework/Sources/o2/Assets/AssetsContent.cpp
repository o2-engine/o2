#include "o2/stdafx.h"
#include "AssetsContent.h"

#include "o2/Utils/Serialization/JsonDataFormat.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
// o2::Byte, visible through the engine's using-directive, clashes with zlib's own
#define Byte zlib_Byte
#include <zlib.h>
#undef Byte

namespace o2
{
    const String AssetsContent::buildUnit = "build";

    bool AssetsContent::IsValidPackName(const String& name)
    {
        if (name.IsEmpty() || name.Length() > 64 || name == buildUnit)
            return false;

        for (int i = 0; i < name.Length(); i++)
        {
            char c = name[i];
            bool letter = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
            if (!letter && (i == 0 || (c != '_' && c != '-')))
                return false;
        }

        return true;
    }

    String Fnv1a64(const char* data, size_t size)
    {
        UInt64 hash = 0xcbf29ce484222325ull;
        for (size_t i = 0; i < size; i++)
        {
            hash ^= (unsigned char)data[i];
            hash *= 0x100000001b3ull;
        }

        static const char digits[] = "0123456789abcdef";
        char text[17];
        for (int i = 15; i >= 0; i--)
        {
            text[i] = digits[hash & 0xf];
            hash >>= 4;
        }
        text[16] = '\0';
        return String(text);
    }

    String Fnv1a64(const String& data)
    {
        return Fnv1a64(data.Data(), (size_t)data.Length());
    }

    namespace
    {
        const UInt32 sha256K[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
        };

        UInt32 Rotr(UInt32 x, int n)
        {
            return (x >> n) | (x << (32 - n));
        }

        void Sha256Block(UInt32 h[8], const unsigned char* block)
        {
            UInt32 w[64];
            for (int i = 0; i < 16; i++)
            {
                w[i] = ((UInt32)block[i*4] << 24) | ((UInt32)block[i*4 + 1] << 16) | ((UInt32)block[i*4 + 2] << 8) |
                       (UInt32)block[i*4 + 3];
            }
            for (int i = 16; i < 64; i++)
            {
                UInt32 s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
                UInt32 s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
                w[i] = w[i - 16] + s0 + w[i - 7] + s1;
            }

            UInt32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
            for (int i = 0; i < 64; i++)
            {
                UInt32 t1 = hh + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + sha256K[i] + w[i];
                UInt32 t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
                hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
            }

            h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
        }
    }

    String Sha256Hex(const char* data, size_t size)
    {
        UInt32 h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };

        size_t whole = size/64*64;
        for (size_t at = 0; at < whole; at += 64)
            Sha256Block(h, (const unsigned char*)data + at);

        unsigned char tail[128] = {};
        size_t rest = size - whole;
        std::memcpy(tail, data + whole, rest);
        tail[rest] = 0x80;
        size_t tailSize = rest + 1 + 8 <= 64 ? 64 : 128;
        UInt64 bits = (UInt64)size*8;
        for (int i = 0; i < 8; i++)
            tail[tailSize - 1 - i] = (unsigned char)(bits >> (i*8));

        for (size_t at = 0; at < tailSize; at += 64)
            Sha256Block(h, tail + at);

        static const char digits[] = "0123456789abcdef";
        char text[65];
        for (int i = 0; i < 32; i++)
        {
            unsigned char byte = (unsigned char)(h[i/4] >> (24 - (i%4)*8));
            text[i*2] = digits[byte >> 4];
            text[i*2 + 1] = digits[byte & 0xf];
        }
        text[64] = '\0';
        return String(text);
    }

    String Sha256Hex(const String& data)
    {
        return Sha256Hex(data.Data(), (size_t)data.Length());
    }

    namespace
    {
        UInt ReadU32(const char* at)
        {
            const unsigned char* b = (const unsigned char*)at;
            return (UInt)b[0] | ((UInt)b[1] << 8) | ((UInt)b[2] << 16) | ((UInt)b[3] << 24);
        }

        void WriteU32(String& out, UInt value)
        {
            char b[4] = { (char)(value & 0xff), (char)((value >> 8) & 0xff), (char)((value >> 16) & 0xff), (char)((value >> 24) & 0xff) };
            out.append(b, 4);
        }

        bool Fail(String* error, const String& reason)
        {
            if (error)
                *error = reason;
            return false;
        }
    }

    bool ContentArchive::Read(const String& bytes, String* error)
    {
        files.Clear();
        removed.Clear();

        int length = bytes.Length();
        const char* raw = bytes.data();
        if (length < 12 || std::memcmp(raw, "O2PK", 4) != 0)
            return Fail(error, "not an .o2pack");

        if (ReadU32(raw + 4) != 1)
            return Fail(error, "format " + (String)(int)ReadU32(raw + 4) + " is not known");

        UInt headerSize = ReadU32(raw + 8);
        if ((UInt64)headerSize + 12 > (UInt64)length)
            return Fail(error, "header past the end");

        DataDocument header;
        if (!header.LoadFromData(String(std::string(raw + 12, headerSize))) || !header.IsObject())
            return Fail(error, "broken header");

        const char* blobs = raw + 12 + headerSize;
        UInt64 blobsSize = (UInt64)length - 12 - headerSize;

        if (auto value = header.FindMember("unit"); value && value->IsString())
            unit = value->GetString();
        if (auto value = header.FindMember("kind"); value && value->IsString())
            kind = value->GetString();

        if (auto list = header.FindMember("files"); list && list->IsArray())
        {
            for (auto& entry : *list)
            {
                auto path = entry.FindMember("path");
                auto size = entry.FindMember("size");
                auto stored = entry.FindMember("stored");
                auto at = entry.FindMember("at");
                if (!path || !path->IsString() || !size || !stored || !at)
                    return Fail(error, "broken file entry");

                UInt64 fileSize = (UInt64)(double)*size, storedSize = (UInt64)(double)*stored, offset = (UInt64)(double)*at;
                if (offset + storedSize > blobsSize)
                    return Fail(error, "file past the end: " + String(path->GetString()));

                bool z = false;
                if (auto flag = entry.FindMember("z"); flag && flag->IsBoolean())
                    flag->Get(z);

                File file;
                file.path = path->GetString();
                if (file.path.IsEmpty() || file.path.StartsWith("/") || file.path.Contains(".."))
                    return Fail(error, "bad path: " + file.path);

                if (z)
                {
                    file.data.resize((size_t)fileSize);
                    uLongf outSize = (uLongf)fileSize;
                    int res = uncompress((Bytef*)file.data.data(), &outSize, (const Bytef*)(blobs + offset), (uLong)storedSize);
                    if (res != Z_OK || outSize != (uLongf)fileSize)
                        return Fail(error, "broken compressed data: " + file.path);
                }
                else
                {
                    if (storedSize != fileSize)
                        return Fail(error, "size mismatch: " + file.path);
                    file.data = String(std::string(blobs + offset, (size_t)storedSize));
                }

                files.Add(file);
            }
        }

        if (auto list = header.FindMember("removed"); list && list->IsArray())
        {
            for (auto& entry : *list)
            {
                if (entry.IsString())
                    removed.Add(entry.GetString());
            }
        }

        return true;
    }

    String ContentArchive::Write() const
    {
        DataDocument header;
        header.SetObject();
        header.AddMember("unit") = unit;
        header.AddMember("kind") = kind;
        auto& list = header.AddMember("files");
        list.SetArray();

        String blobs;
        for (auto& file : files)
        {
            uLongf bound = compressBound((uLong)file.data.Length());
            String packed;
            packed.resize((size_t)bound);
            bool z = compress2((Bytef*)packed.data(), &bound, (const Bytef*)file.data.Data(), (uLong)file.data.Length(), 9) == Z_OK &&
                     (UInt64)bound < (UInt64)file.data.Length();

            auto& entry = list.AddElement();
            entry.SetObject();
            entry.AddMember("path") = file.path;
            entry.AddMember("size") = (Int64)file.data.Length();
            entry.AddMember("stored") = (Int64)(z ? bound : (uLongf)file.data.Length());
            entry.AddMember("z") = z;
            entry.AddMember("at") = (Int64)blobs.Length();

            if (z)
                blobs.append(packed.data(), (size_t)bound);
            else
                blobs.append(file.data.data(), file.data.size());
        }

        auto& removedList = header.AddMember("removed");
        removedList.SetArray();
        for (auto& path : removed)
            removedList.AddElement() = path;

        String headerText;
        WriteJsonCompact(headerText, header);
        String out;
        out.append("O2PK", 4);
        WriteU32(out, 1);
        WriteU32(out, (UInt)headerText.Length());
        out.append(headerText.data(), headerText.size());
        out.append(blobs.data(), blobs.size());
        return out;
    }

    namespace
    {
        namespace fs = std::filesystem;

        const char* const buildFiles[] = { "Data.json", "Packs.json" };

        String Utf8(const fs::path& path)
        {
            auto text = path.generic_u8string();
            return String(std::string(text.begin(), text.end()));
        }

        bool IsBuildFile(const String& path)
        {
            for (auto file : buildFiles)
            {
                if (path == file)
                    return true;
            }
            return false;
        }

        fs::path PathOf(const String& root, const String& relative)
        {
            return fs::u8path(std::string(root.Data())) / fs::u8path(std::string(relative.Data()));
        }

        bool IsPlainFile(const fs::path& path)
        {
            std::error_code ec;
            return fs::is_regular_file(fs::symlink_status(path, ec));
        }

        // The working copies the content is made of belong to their editors: a link out of them is never read
        bool ReadPlain(const fs::path& path, String& data, String& error)
        {
            if (!IsPlainFile(path))
            {
                error = Utf8(path) + " is not a file";
                return false;
            }

            std::ifstream in(path, std::ios::binary);
            if (!in)
            {
                error = "can't read " + Utf8(path);
                return false;
            }

            std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            data = String(bytes);
            return true;
        }

        void Walk(const fs::path& root, const String& relative, Vector<String>& out)
        {
            std::error_code ec;
            fs::directory_iterator it(root / fs::u8path(std::string(relative.Data())), ec), end;
            for (; !ec && it != end; it.increment(ec))
            {
                String name = Utf8(it->path().filename());
                if (name == ".DS_Store" || name == "Thumbs.db")
                    continue;

                String path = relative + "/" + name;
                auto status = it->symlink_status(ec);
                if (fs::is_directory(status))
                    Walk(root, path, out);
                else if (fs::is_regular_file(status))
                    out.Add(path);
            }
        }

        String TrimmedTitle(const String& text)
        {
            const char* spaces = " \t\n\r\f\v";
            std::string value(text.Data());
            size_t from = value.find_first_not_of(spaces);
            if (from == std::string::npos)
                return String();

            value = value.substr(from, value.find_last_not_of(spaces) - from + 1);

            size_t at = 0;
            for (int chars = 0; at < value.size() && chars < 200; chars++)
            {
                at++;
                while (at < value.size() && ((unsigned char)value[at] & 0xC0) == 0x80)
                    at++;
            }
            return String(value.substr(0, at));
        }

        struct PackEntry
        {
            Vector<String> files;
            String         title;
            Vector<String> deps;
            String         delivery;
        };

        bool ReadPacksJson(const String& root, Map<String, PackEntry>& packs, String& error)
        {
            packs.Clear();

            fs::path path = PathOf(root, "Packs.json");
            std::error_code ec;
            if (!fs::exists(fs::symlink_status(path, ec)))
                return true;

            String text;
            if (!ReadPlain(path, text, error))
                return false;

            DataDocument doc;
            auto format = doc.LoadFromData(text) && doc.IsObject() ? doc.FindMember("format") : nullptr;
            if (!format || !format->IsNumber() || (double)*format != 1.0)
            {
                error = "Packs.json is of an unknown format";
                return false;
            }

            auto list = doc.FindMember("packs");
            if (!list || list->IsNull())
                return true;

            if (!list->IsObject())
            {
                error = "Packs.json: \"packs\" is not an object";
                return false;
            }

            for (auto it = list->BeginMember(); it != list->EndMember(); ++it)
            {
                String name = it->name.GetString();
                if (!AssetsContent::IsValidPackName(name))
                {
                    error = "Packs.json: \"" + name.SubStr(0, 64) + "\" is not a pack name";
                    return false;
                }

                auto& value = it->value;
                auto files = value.IsObject() ? value.FindMember("files") : nullptr;
                bool listed = files && files->IsArray();
                for (int i = 0; listed && i < files->GetElementsCount(); i++)
                    listed = (*files)[i].IsString();

                if (!listed)
                {
                    error = "Packs.json: pack " + name + " has no list of files";
                    return false;
                }

                PackEntry entry;
                for (auto& file : *files)
                {
                    String path = file.GetString();
                    if (!entry.files.Contains(path))
                        entry.files.Add(path);
                }
                entry.files.Sort([](const String& a, const String& b) { return a < b; });

                if (auto title = value.FindMember("title"); title && !title->IsNull())
                {
                    if (!title->IsString())
                    {
                        error = "Packs.json: the title of pack " + name + " is not text";
                        return false;
                    }
                    entry.title = TrimmedTitle(title->GetString());
                }

                if (auto deps = value.FindMember("deps"); deps && !deps->IsNull())
                {
                    bool names = deps->IsArray();
                    for (int i = 0; names && i < deps->GetElementsCount(); i++)
                        names = (*deps)[i].IsString();

                    if (!names)
                    {
                        error = "Packs.json: the deps of pack " + name + " are not a list of pack names";
                        return false;
                    }

                    for (auto& dep : *deps)
                        entry.deps.Add(dep.GetString());
                }

                if (auto delivery = value.FindMember("delivery"); delivery && !delivery->IsNull())
                {
                    if (!delivery->IsString() || String(delivery->GetString()) != "background")
                    {
                        error = "Packs.json: the delivery of pack " + name + " is \"background\" or none";
                        return false;
                    }
                    entry.delivery = "background";
                }

                packs[name] = entry;
            }

            for (auto it = packs.begin(); it != packs.end();)
            {
                if (it->second.files.IsEmpty())
                    it = packs.erase(it);
                else
                    ++it;
            }

            for (auto& [name, entry] : packs)
            {
                Vector<String> deps;
                for (auto& dep : entry.deps)
                {
                    if (dep != name && packs.ContainsKey(dep) && !deps.Contains(dep))
                        deps.Add(dep);
                }
                entry.deps = deps;
            }

            return true;
        }

        // File -> its unit: a pack's when Packs.json lists it, else the build's
        bool Split(const Map<String, ContentFile>& files, const Map<String, Vector<String>>& packs, Map<String, String>& units,
                   String& error)
        {
            units.Clear();
            for (auto& [name, list] : packs)
            {
                for (auto& file : list)
                {
                    if (IsBuildFile(file))
                    {
                        error = "Packs.json: " + file + " is the build's, not pack " + name + "'s";
                        return false;
                    }
                    if (!files.ContainsKey(file))
                    {
                        error = "Packs.json: pack " + name + " lists " + file + ", which is not built - bake the assets again";
                        return false;
                    }
                    if (units.ContainsKey(file))
                    {
                        error = "Packs.json: " + file + " is in two packs, " + units[file] + " and " + name;
                        return false;
                    }
                    units[file] = name;
                }
            }

            for (auto& [file, info] : files)
            {
                if (!units.ContainsKey(file))
                    units[file] = AssetsContent::buildUnit;
            }
            return true;
        }

        bool StoreArchive(const String& folder, const String& bytes, DataValue& out, String& error)
        {
            String id = Sha256Hex(bytes).SubStr(0, 32);
            fs::path path = PathOf(folder, id + ".o2pack");
            std::ofstream file(path, std::ios::binary | std::ios::trunc);
            file.write(bytes.Data(), bytes.Length());
            if (!file)
            {
                error = "can't write " + Utf8(path);
                return false;
            }

            out.AddMember("id") = id;
            out.AddMember("size") = (Int64)bytes.Length();
            out.AddMember("hash") = Fnv1a64(bytes);
            return true;
        }

        bool MakeFolder(const String& folder, String& error)
        {
            std::error_code ec;
            fs::create_directories(fs::u8path(std::string(folder.Data())), ec);
            if (ec)
            {
                error = "can't make " + folder + ": " + String(ec.message().c_str());
                return false;
            }
            return true;
        }
    }

    Vector<String> AssetsContent::ListFiles(const String& root)
    {
        Vector<String> out;
        fs::path rootPath = fs::u8path(std::string(root.Data()));

        std::error_code ec;
        if (fs::is_directory(fs::symlink_status(rootPath/"Data", ec)))
            Walk(rootPath, "Data", out);

        for (auto file : buildFiles)
        {
            if (IsPlainFile(rootPath/file))
                out.Add(file);
        }

        out.Sort([](const String& a, const String& b) { return a < b; });
        return out;
    }

    bool AssetsContent::IndexFiles(const String& root, Map<String, ContentFile>& files, String& error)
    {
        files.Clear();
        for (auto& path : ListFiles(root))
        {
            String data;
            if (!ReadPlain(PathOf(root, path), data, error))
                return false;

            files[path] = ContentFile{ (UInt64)data.Length(), Sha256Hex(data) };
        }
        return true;
    }

    bool AssetsContent::ReadPacks(const String& root, Map<String, Vector<String>>& packs, String& error)
    {
        Map<String, PackEntry> entries;
        if (!ReadPacksJson(root, entries, error))
            return false;

        packs.Clear();
        for (auto& [name, entry] : entries)
            packs[name] = entry.files;

        return true;
    }

    bool AssetsContent::Package(const String& root, const String& folder, const String& platform, DataDocument& index,
                                String& error)
    {
        Map<String, ContentFile> files;
        if (!IndexFiles(root, files, error))
            return false;

        if (!files.ContainsKey("Data.json"))
        {
            error = "no " + root + "/Data.json: the assets are not baked";
            return false;
        }

        Map<String, PackEntry> entries;
        if (!ReadPacksJson(root, entries, error))
            return false;

        Map<String, Vector<String>> lists;
        for (auto& [name, entry] : entries)
            lists[name] = entry.files;

        Map<String, String> units;
        if (!Split(files, lists, units, error) || !MakeFolder(folder, error))
            return false;

        String dataJson;
        if (!ReadPlain(PathOf(root, "Data.json"), dataJson, error))
            return false;

        index.SetObject();
        index.AddMember("format") = 1;
        index.AddMember("base") = Fnv1a64(dataJson);
        index.AddMember("platform") = platform;

        auto& filesValue = index.AddMember("files");
        filesValue.SetObject();
        for (auto& [path, info] : files)
        {
            auto& entry = filesValue.AddMember(path.Data());
            entry.SetArray();
            entry.AddElement() = (Int64)info.size;
            entry.AddElement() = info.sha;
        }

        auto& packsValue = index.AddMember("packs");
        packsValue.SetObject();
        for (auto& [name, entry] : entries)
        {
            ContentArchive archive;
            archive.unit = name;
            archive.kind = "base";
            for (auto& path : entry.files)
            {
                ContentArchive::File file;
                file.path = path;
                if (!ReadPlain(PathOf(root, path), file.data, error))
                    return false;

                if (Sha256Hex(file.data) != files[path].sha)
                {
                    error = path + " changed while the content was made - make it again";
                    return false;
                }
                archive.files.Add(file);
            }

            auto& pack = packsValue.AddMember(name.Data());
            pack.SetObject();
            if (!StoreArchive(folder, archive.Write(), pack, error))
                return false;

            auto& list = pack.AddMember("files");
            list.SetArray();
            for (auto& path : entry.files)
                list.AddElement() = path;

            if (!entry.title.IsEmpty())
                pack.AddMember("title") = entry.title;

            if (!entry.deps.IsEmpty())
            {
                auto& deps = pack.AddMember("deps");
                deps.SetArray();
                for (auto& dep : entry.deps)
                    deps.AddElement() = dep;
            }

            if (!entry.delivery.IsEmpty())
                pack.AddMember("delivery") = entry.delivery;
        }

        String text;
        WriteJsonCompact(text, index);
        std::ofstream out(PathOf(folder, "index.json"), std::ios::binary | std::ios::trunc);
        out.write(text.Data(), text.Length());
        if (!out)
        {
            error = "can't write " + folder + "/index.json";
            return false;
        }
        return true;
    }

    bool AssetsContent::PlanPatch(const DataValue& baseFiles, const Map<String, ContentFile>& files,
                                  const Map<String, Vector<String>>& packs, DataValue& plan, String& error)
    {
        struct Had
        {
            String unit;
            Int64  size = 0;
            String sha;
        };

        if (!baseFiles.IsObject())
        {
            error = "the base's files are not an object";
            return false;
        }

        Map<String, Had> was;
        Vector<String> known;
        for (auto it = baseFiles.BeginMember(); it != baseFiles.EndMember(); ++it)
        {
            String unit = it->name.GetString();
            known.Add(unit);
            if (!it->value.IsObject())
            {
                error = "the base's files of " + unit + " are not an object";
                return false;
            }

            for (auto file = it->value.BeginMember(); file != it->value.EndMember(); ++file)
            {
                auto& pair = file->value;
                if (!pair.IsArray() || pair.GetElementsCount() != 2 || !pair.GetElement(0).IsNumber() || !pair.GetElement(1).IsString())
                {
                    error = "the base's entry of " + String(file->name.GetString()) + " is not [size, sha256]";
                    return false;
                }
                was[file->name.GetString()] = Had{ unit, (Int64)(double)pair.GetElement(0), pair.GetElement(1).GetString() };
            }
        }

        Map<String, String> units;
        if (!Split(files, packs, units, error))
            return false;

        struct Change
        {
            String path;
            String unit;
            String change;
            Int64  size = 0;
            String sha;
            String from;
        };

        Vector<Change> changes;
        for (auto& [path, info] : files)
        {
            String named = units[path];
            // A pack is born with a build: until then its files go with the build
            String unit = known.Contains(named) ? named : buildUnit;
            auto had = was.find(path);
            if (had == was.end())
                changes.Add(Change{ path, unit, "added", (Int64)info.size, info.sha });
            else if (had->second.sha != info.sha)
                changes.Add(Change{ path, unit, "changed", (Int64)info.size, info.sha });
            else if (had->second.unit != unit && had->second.unit != buildUnit)
                changes.Add(Change{ path, unit, "moved", (Int64)info.size, info.sha, had->second.unit });
        }

        for (auto& [path, had] : was)
        {
            if (!files.ContainsKey(path))
                changes.Add(Change{ path, had.unit, "removed", had.size, String() });
        }

        auto data = files.find("Data.json");
        if (!changes.IsEmpty() && data != files.end() && !changes.Any([](const Change& c) { return c.path == "Data.json"; }))
            changes.Insert(Change{ "Data.json", buildUnit, "kept", (Int64)data->second.size, data->second.sha }, 0);

        plan.SetArray();
        plan.Clear();
        for (auto& change : changes)
        {
            auto& entry = plan.AddElement();
            entry.SetObject();
            entry.AddMember("path") = change.path;
            entry.AddMember("unit") = change.unit;
            entry.AddMember("change") = change.change;
            entry.AddMember("size") = change.size;
            entry.AddMember("sha") = change.sha;
            if (!change.from.IsEmpty())
                entry.AddMember("from") = change.from;
        }

        return true;
    }

    bool AssetsContent::WritePatch(const DataValue& plan, const String& root, const String& folder, DataValue& parts,
                                   String& error)
    {
        if (!plan.IsArray())
        {
            error = "the plan is not an array";
            return false;
        }

        Vector<String> unitsOrder;
        for (auto& entry : plan)
        {
            auto unit = entry.FindMember("unit");
            auto path = entry.FindMember("path");
            auto change = entry.FindMember("change");
            if (!unit || !unit->IsString() || !path || !path->IsString() || !change || !change->IsString())
            {
                error = "a change of the plan has no unit, path or kind";
                return false;
            }

            if (!unitsOrder.Contains(unit->GetString()))
                unitsOrder.Add(unit->GetString());
        }

        if (!unitsOrder.IsEmpty() && !MakeFolder(folder, error))
            return false;

        parts.SetObject();
        parts.Clear();
        for (auto& unit : unitsOrder)
        {
            Map<String, String> carried;
            Vector<String> removed;
            for (auto& entry : plan)
            {
                if (String(entry["unit"].GetString()) != unit)
                    continue;

                String path = entry["path"].GetString();
                if (String(entry["change"].GetString()) == "removed")
                    removed.Add(path);
                else
                {
                    auto sha = entry.FindMember("sha");
                    carried[path] = sha && sha->IsString() ? String(sha->GetString()) : String();
                }
            }
            removed.Sort([](const String& a, const String& b) { return a < b; });

            ContentArchive archive;
            archive.unit = unit;
            archive.kind = "patch";
            archive.removed = removed;
            for (auto& [path, sha] : carried)
            {
                ContentArchive::File file;
                file.path = path;
                if (!ReadPlain(PathOf(root, path), file.data, error))
                    return false;

                if (Sha256Hex(file.data) != sha)
                {
                    error = path + " changed while the patch was made - make it again";
                    return false;
                }
                archive.files.Add(file);
            }

            auto& part = parts.AddMember(unit.Data());
            part.SetObject();
            if (!StoreArchive(folder, archive.Write(), part, error))
                return false;

            part.AddMember("files") = (int)carried.size();
            part.AddMember("removed") = removed.Count();
        }

        return true;
    }

    bool AssetsContent::MakePatch(const String& root, const DataValue& baseFiles, const String& folder,
                                  DataDocument& result, String& error)
    {
        Map<String, ContentFile> files;
        Map<String, Vector<String>> packs;
        if (!IndexFiles(root, files, error) || !ReadPacks(root, packs, error))
            return false;

        result.SetObject();
        if (!PlanPatch(baseFiles, files, packs, result.AddMember("plan"), error))
            return false;

        result.AddMember("parts");
        return WritePatch(result["plan"], root, folder, result["parts"], error);
    }
}
