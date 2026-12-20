#pragma once

#include <filesystem>
#include <fstream>

#include "o2/Assets/AssetsTree.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/Serialization/DataValue.h"
#include "o2/Utils/Types/UID.h"

#include "support/AssetsActionsFixture.h"

namespace Editor::Tests
{
    // A sandbox assets folder with metas written by hand, read as a source tree: the pack marks without the builder
    class PacksFixture: public AssetsActionsFixture
    {
    protected:
        o2::String AssetsRoot() const { return SandboxPath("Assets/"); }
        o2::String BuiltRoot() const { return SandboxPath("Built/"); }

        void WriteText(const o2::String& path, const std::string& text)
        {
            std::filesystem::create_directories(std::filesystem::path(path.Data()).parent_path());
            std::ofstream(path.Data(), std::ios::binary) << text;
        }

        void WriteMeta(const o2::String& path, const char* type, const o2::String& pack)
        {
            o2::UID id;
            id.Randomize();
            std::string packField = pack.IsEmpty() ? "" : ", \"mPack\": \"" + std::string(pack.Data()) + "\"";
            WriteText(AssetsRoot() + path + ".meta", std::string("{ \"Type\": \"") + type + "\", \"Value\": { \"mId\": \"" +
                      std::string(((o2::String)id).Data()) + "\"" + packField + " } }");
        }

        void Folder(const o2::String& path, const o2::String& pack = o2::String())
        {
            std::filesystem::create_directories((AssetsRoot() + path).Data());
            WriteMeta(path, "o2::DefaultAssetMeta<o2::FolderAsset>", pack);
        }

        void File(const o2::String& path, const std::string& content, const o2::String& pack = o2::String())
        {
            WriteText(AssetsRoot() + path, content);
            WriteMeta(path, "o2::DefaultAssetMeta<o2::BinaryAsset>", pack);
        }

        void BuiltFile(const o2::String& path, const std::string& content)
        {
            WriteText(BuiltRoot() + "Data/" + path, content);
        }

        o2::Ref<o2::AssetsTree> ReadTree()
        {
            auto tree = mmake<o2::AssetsTree>();
            tree->Build(AssetsRoot());
            return tree;
        }

        // Returns the mark in the .meta file; "<none>" when the field is not written
        o2::String MetaFilePack(const o2::String& path)
        {
            o2::DataDocument doc;
            doc.LoadFromFile(AssetsRoot() + path + ".meta");
            auto value = doc.FindMember("Value");
            auto pack = value ? value->FindMember("mPack") : nullptr;
            return pack ? o2::String(pack->GetString()) : o2::String("<none>");
        }
    };
}
