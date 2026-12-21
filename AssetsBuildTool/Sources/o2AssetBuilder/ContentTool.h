#pragma once

#include "o2/Utils/Types/Containers/Map.h"
#include "o2/Utils/Types/String.h"

namespace o2
{
    // -------------------------------------------------------------------------------------------------------
    // The content modes of the AssetsBuilder and of o2ContentTool (node, the portal): a build's content packs
    // and its patches, o2libs/Modules/Packs/PROTOCOL.md
    //
    //   -content <platform root> -out <folder> -platform <name>
    //   -patch <platform root> -base <the base's files, JSON> -out <folder> -result <file>
    // -------------------------------------------------------------------------------------------------------
    class ContentTool
    {
    public:
        // Is it one of the content modes
        static bool Handles(const Map<String, String>& options);

        // Runs the mode, says what it made on stdout or why it failed on stderr; the process' exit code
        static int Run(const Map<String, String>& options);
    };
}
