#include "o2/stdafx.h"

#include "o2AssetBuilder/ContentTool.h"
#include "o2/Utils/System/CommandLineOptions.h"

using namespace o2;

#if PLATFORM_WASM
// The framework's wasm Assets calls the web editor's in-process builder; the tool never rebuilds assets
namespace o2 { void o2_WasmRebuildAssets(bool) {} }
#endif

int main(int argc, char* argv[])
{
    return ContentTool::Run(CommandLineOptions::Parse(argc, argv));
}
