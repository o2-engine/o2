#include "o2/stdafx.h"
#include "ContentTool.h"

#include "o2/Assets/AssetsContent.h"
#include "o2/Utils/Serialization/JsonDataFormat.h"

#include <fstream>
#include <iostream>

namespace o2
{
    namespace
    {
        int Failed(const String& error)
        {
            std::cerr << "AssetsBuilder: " << error.Data() << std::endl;
            return 1;
        }

        bool WriteText(const String& path, const String& text)
        {
            std::ofstream out(std::string(path.Data()), std::ios::binary | std::ios::trunc);
            out.write(text.Data(), text.Length());
            return (bool)out;
        }

        String Option(const Map<String, String>& options, const String& key)
        {
            auto it = options.find(key);
            return it != options.end() ? it->second : String();
        }

        int PackageContent(const Map<String, String>& options)
        {
            if (!options.ContainsKey("-out") || !options.ContainsKey("-platform"))
                return Failed("-content needs -out <folder> and -platform <name>");

            DataDocument index;
            String error;
            if (!AssetsContent::Package(Option(options, "-content"), Option(options, "-out"), Option(options, "-platform"),
                                        index, error))
            {
                return Failed(error);
            }

            std::cout << "content: base " << index["base"].GetString() << ", " << index["files"].GetMembersCount()
                      << " files, " << index["packs"].GetMembersCount() << " pack(s)" << std::endl;
            return 0;
        }

        int MakePatch(const Map<String, String>& options)
        {
            if (!options.ContainsKey("-base") || !options.ContainsKey("-out") || !options.ContainsKey("-result"))
                return Failed("-patch needs -base <file>, -out <folder> and -result <file>");

            DataDocument base;
            if (!base.LoadFromFile(Option(options, "-base")))
                return Failed("can't read the base's files from " + Option(options, "-base"));

            DataDocument result;
            String error;
            if (!AssetsContent::MakePatch(Option(options, "-patch"), base, Option(options, "-out"), result, error))
                return Failed(error);

            String text;
            WriteJsonCompact(text, result);
            if (!WriteText(Option(options, "-result"), text))
                return Failed("can't write " + Option(options, "-result"));

            std::cout << "patch: " << result["plan"].GetElementsCount() << " change(s), "
                      << result["parts"].GetMembersCount() << " part(s)" << std::endl;
            return 0;
        }
    }

    bool ContentTool::Handles(const Map<String, String>& options)
    {
        return options.ContainsKey("-content") || options.ContainsKey("-patch");
    }

    int ContentTool::Run(const Map<String, String>& options)
    {
        if (options.ContainsKey("-content"))
            return PackageContent(options);

        if (options.ContainsKey("-patch"))
            return MakePatch(options);

        return Failed("no content mode: -content or -patch");
    }
}
