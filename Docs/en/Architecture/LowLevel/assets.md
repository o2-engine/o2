## Assets, the asset system
Every game resource is an asset. They go into the assets folder in raw form, and before launch they are built in a specific way into their final format.

For example, at the build stage textures are packed into atlases and compressed.

Each asset contains metadata defining a unique identifier and other parameters. This metadata lies next to the asset, has the same file name, but with the .meta extension.

Entities in the engine can reference an asset both by path and by identifier. The second way is the primary one. The identifier stays unchanged if the asset is moved or renamed. Thus assets can be moved around freely and references stay intact.

### The asset system
For basic work with assets, the engine has a separate subsystem `o2::Assets`, with quick access via the `o2Assets` macro.

It contains the resource cache, the tree of available assets, and has functionality for working with assets: creating an instance, moving, deleting, etc. `GetCachedAssets` returns the loaded assets of the cache. `ReloadAssetsTree` reads `Data.json` again into the same tree and returns the ids that changed; `ForgetCachedAssets(ids)` drops assets from the cache so the next load reads their files anew, `IsAssetCached(id)` tells whether one is loaded - a patch of the content uses them in a running game.

### The base asset class, Asset
It contains basic information about the asset: identifier, asset path. As well as basic functionality — loading, saving.

### Asset types
Asset subtypes inherit from the base `o2::Asset`:
- FolderAsset: a folder with assets that can be retrieved
- ActorAsset: actor prototype
- SceneAsset: scene
- AnimationAsset: animation clip
- AnimationStateGraphAsset: animation state graph
- AtlasAsset: atlas. The build packs the images whose meta has its `atlasId` into pages (meta: `maxSize`, `border`, `compression`, `imagesScale`); the `border` pixels around an image repeat its edge pixels, so filtering at the edges never takes the neighbours. A sprite in `Tiled` mode needs an image of its own, not in an atlas: its tiles sample past their edges
- ImageAsset: image, references an atlas. The loader tells WebP, PNG and JPEG by the content, not by the extension; a JPEG may carry alpha: a gray PNG or JPEG of the same size appended to it, then `JPGA` and the offset of that second image (4 bytes, little endian) at the very end of the file
- VectorImageAsset: vector image, an `.svg` file drawn as triangles by `o2::VectorSprite`
- BinaryAsset: binary file
- DataAsset: serialized data, configs
- VectorFontAsset/BitmapFontAsset: vector/bitmap font (base FontAsset), FontStyleAsset: font style. A vector font with `distanceField` in its meta draws by distance fields; the assets build bakes their fields ([render](/Docs/en/Architecture/LowLevel/render.md))
- MaterialAsset, ShaderAsset (VertexShaderAsset/FragmentShaderAsset): materials and shaders
- Mesh3DAsset, SkinnedModelAsset: 3D meshes and skinned models
- SoundAsset: sound (wav, ogg, mp3, flac)
- SpineAsset, SpineAtlasAsset: Spine skeleton and atlas
- JavaScriptAsset: JS script

### Built formats of images, sounds and meshes
The builder may store an asset in a lighter format under the same built path, so references, packs and file lists stay as they are; the loaders tell the format by the content.

- Images: `ImageAsset::Meta` per platform (`common`, `ios`, `android`, `macOS`, `windows`, `linuxOS`, `webAssembly`): `fileFormat` (`Auto` — the source file as is, `Png`, `WebP`), `quality` (WebP, 0..100), `lossless`. WebP keeps the colours under transparent pixels (sprites are filtered without premultiplied alpha), its alpha is lossless. An image in an atlas goes into the atlas pages; pages without block compression take `fileFormat`, `fileQuality`, `lossless` of `AtlasAsset::PlatformMeta`. The decoder (libwebp) is in every runtime, the encoder only in the builder (`WebPEncoder`).
- Sounds: `SoundAsset::Meta` per platform: `encoding` (`Auto` — as is; `Adpcm` — IMA ADPCM WAV by the builder's own encoder, 4 bits a sample, mono or stereo, for short effects; `Vorbis` — Ogg Vorbis by the builder's own encoder (libvorbis), for music; `Mp3` — by the command `soundCommands` of `CompressToolsConfig.json` for the host platform with `{input}`, `{output}`, `{bitrate}`, `{channels}`), `bitrate` (MP3, kbit/s), `quality` (Vorbis, -1..10 as oggenc's `-q`: 1 is ~80 kbit/s for stereo music), `mono` (mixes the channels down to one, for effects). The built file is the source when that is smaller. Without a command, or when it fails, the source is copied with a warning. The engine decodes WAV, ADPCM, FLAC, MP3 and Vorbis whatever the extension (miniaudio with stb_vorbis). A meta saved before sounds had settings (`DefaultAssetMeta<SoundAsset>`) is read as `SoundAsset::Meta` with the defaults: `AssetsTree` reads a meta as the class that extends its class for the same asset type.
- Meshes: an `.obj` is stored in `Mesh3DBinaryFormat` ("O2MB"): positions and texture coordinates in 16 bits inside their bounds, normals octahedral in 16 bits, indices as deltas, every attribute by byte planes, so archives pack it well. `Mesh3DAsset` reads it whatever the extension.

- Rebuilds: an asset is built again when its file, its meta or the version of its converter changes (`IAssetConverter::GetVersion`, kept in the built tree as `convertersVersions`), so files of an older builder are converted again by the next build. Atlas pages follow the atlas in any format (png, dds, astc): a move, a removal, another compression or fewer pages leave no old page files.

<details>
<summary>Meta of an image and of a sound</summary>

```json
{ "Type": "o2::ImageAsset::Meta", "Value": { "mId": "...",
    "ios": { "Type": "o2::ImageAsset::PlatformMeta", "Value": { "fileFormat": "WebP", "quality": 88 } } } }

{ "Type": "o2::SoundAsset::Meta", "Value": { "mId": "...",
    "common": { "encoding": "Adpcm" },
    "android": { "Type": "o2::SoundAsset::PlatformMeta", "Value": { "encoding": "Mp3", "bitrate": 56, "mono": true } } } }
```
</details>

### Vector image, VectorImageAsset
`o2::VectorImageAsset` is bound to the `svg` extension. The builder copies the file as is (and bakes its mesh when the meta asks, see below); on load it is parsed by `o2::SvgParser` into `o2::VectorImage` (see [Vector graphics](/Docs/en/Architecture/LowLevel/render.md)). Loading needs no render and no textures, the asset is not placed into an atlas.

- Meta (`VectorImageAsset::Meta`): `sliceBorder` (`BorderI`, in image units: left, bottom, right, top; top is the top side of the image) and `defaultMode` (`SpriteMode`) — the same meaning as in `ImageAsset::Meta`, `o2::VectorSprite` takes them when the image is assigned; `scalableMesh` (`bool`, off by default) — the image is drawn by one mesh for any scale (`IsMeshScalable`); `rasterized` (`bool`, off by default) — its sprites are drawn from rasters in the atlas of the vector rasters (see [Vector graphics](/Docs/en/Architecture/LowLevel/render.md)). The asset has the properties `sliceBorder`, `defaultMode`, `scalableMesh` and `rasterized` over them, the Properties window edits these.
- Baked mesh. For an image with `scalableMesh` the builder (`VectorImageAssetConverter`) tessellates the scalable mesh once and writes it next to the built file (`GetBakedMeshPath`: `<file>.svg.mesh`, `BakeMesh`); a change of the flag bakes or removes it, and after every build a mesh of another format or tessellation version is baked anew though the SVG has not changed. On load the asset takes the mesh from the file without tessellating (`IsMeshBaked`); a file of another SVG text or of another format version is skipped with a warning, and the image is tessellated once at the first use. A remap that changes the image (below) skips the baked mesh too.
- `GetSize`, `GetImage`, `IsValid`, `GetError`, `GetWarnings`. A file that is not a valid SVG gives an asset with `IsValid() == false`, an empty image and no meshes; the error and the warnings about unsupported elements are written to the assets log once per load.
- `GetMesh(pixelScale)` and `GetSlicedMesh(pixelScale, borders)` return the tessellated triangles (`o2::VectorImageMesh`) from a cache shared by all drawables of the asset. The key is the pixel scale quantized by `QuantizePixelScale` (powers of two, range 1/16..64) and, for the sliced variant, the borders; a sliced mesh is split from the cached whole mesh of the same scale, without tessellating again. The cache holds up to 32 meshes and is dropped when the image changes; meshes in use stay alive.
- `SetSource(svg)` replaces the image from text, `GetSource` returns it, `Save` writes it back to the file.
- `GetVersion` changes on every load and is never equal for two loaded assets, so a drawable also notices another asset by it. After `Assets::RebuildAssets` the asset reloads itself when its id is in the changed list; drawables compare the version at drawing and rebuild their vertices.
- `SetImageRemap(remap)` (static) restyles every image loaded from then on: the image goes to the function with the built file path and may get other paints and shapes, the function returns true then; empty for none, `ImageRemap` returns it. An image already loaded takes it on `Reload`. The editor themes restyle the editor art this way ([themes](/Docs/en/Editor/editor.md)).

### Packs
A pack is a named part of the content that a game downloads from a CDN after it is installed (the o2libs `Packs` module); everything not in a pack stays in the game's package, the build. The mark is `mPack` of the asset meta (`AssetMeta::GetPack`/`SetPack`, written to the `.meta` only when not empty): empty - inherit the mark of the folder, `"build"` - stay in the build whatever the folders say, otherwise the name of a pack (`[a-z0-9][a-z0-9_-]{0,63}`, not `build`, `AssetsPacks::IsValidPackName`). A folder marked with a pack puts everything inside it into the pack unless a folder or a file below is marked otherwise; the root is the build. The effective pack is computed in one place, `o2::AssetsPacks::GetEffectivePack(tree, path)`, for the builder, the editor and the game.

The packs are set up in the `packs` section of `ProjectSettings.json` (`o2::PacksConfig`, `o2Config.packs`):
- `packs` - settings of a pack by its name (`PackSettings`): `title` - what is in it, for people (the editor and the portal show it); `deps` - the packs its assets need: the game downloads them with it and the pack is ready only when they are; `delivery` - `OnDemand` (default: when the game asks for it) or `Background` (the game downloads it by itself after the start).
- `splits` - data assets cut into packs by the builder (`PackSplit`): the items of the top-level array `array` of the JSON asset `asset` past the first `keep` go in parts of `size` items into the packs `<pack>_01`, `<pack>_02`... (three digits from 100 parts); a tail shorter than half a part joins the last one. In the build an item that went into a part keeps only its `stub` fields. `assets` - the assets an item takes into its part's pack: paths in the assets where `{field}` is a field of the item, `{#}` its number from 1 and `{#2}` the number padded to two digits; an asset named by a kept item stays where it was. `deps` - the packs the parts need by the numbers of the items they hold: `{from, to, packs}` (`to` 0 - up to the end). `title` - the title of a part, `{from}` and `{to}` are the numbers of its items.

Where every asset goes is computed in one place, `o2::AssetsPacksLayout::Make(tree, config, sourceAssetsPath)`, for the builder, the editor and the tests: the effective pack is the asset's own mark, else the part of a split that takes it, else the mark of its folders. The layout also has every pack with its title, deps, delivery and split, the parts of the splits, and the warnings: deps of unknown packs, loops, splits that failed. `GetAllDeps(pack)` returns the deps with theirs, nearest first.

The builder still builds the whole content into `BuiltAssets/<Platform>/Data` and `Data.json`; data assets (`.json`, `.scn`, `.proto`, `.anim`, `.asg`) are written as compact JSON. After every build it writes the splits (`AssetsPacksLayout::WriteSplits`): the asset in the build with the stubs and a `packParts` index (`{<array>: {keep, size, parts: [{pack, from, count}]}}`), and every part as `Data/<asset>.parts/<pack>.json` = `{pack, from, items}`. Then it writes `BuiltAssets/<Platform>/Packs.json` (`WritePacksIndex`): the built files of each pack, as paths from the platform root (`Data/...`), with its `title`, `deps`, `delivery` and `split`. A built file belongs to the asset at its path, or to the longest asset path it starts with (atlas pages); the files not listed, `Data.json` and `Packs.json` are the build. The index is named after its tree (`AssetsPacks::GetPacksIndexPath`): `Data.json` → `Packs.json`, `EditorData.json` → `EditorPacks.json`, so the editor's assets built into the same folder never overwrite the game's index. Packaging and delivery are described in `o2libs/Modules/Packs/PROTOCOL.md`. Marks and settings are edited in the editor's [Packs window](/Docs/en/Editor/Packs/packs.md) and the Pack drop-down of the Properties.

In the game an asset of a pack that is not here yet is pending (`Assets::IsAssetPending`): it is not loaded, and a reference to it (`AssetRef`) stays empty without an error. When the o2libs Packs module mounts a pack it calls `o2Assets.OnContentChanged()`, and the pending references resolve on their next use. `DataAsset::GetPartJson(pack)` returns the part of a split asset in that pack, empty while the pack is not here.

The content a package is made with - `index.json` of the platform root and one `.o2pack` archive per pack - and the patches over it are written by `o2::AssetsContent` (`o2/Assets/AssetsContent.h`, the format: `o2libs/Modules/Packs/PROTOCOL.md`), and only by it: `Package(root, out, platform)` and `MakePatch(root, baseFiles, out)`; `ContentArchive` reads and writes one archive (the Packs module reads with it). The AssetsBuilder runs them as `-content <root> -out <folder> -platform <name>` and `-patch <root> -base <the base's files, JSON> -out <folder> -result <file>` (`tools/store_build.py` calls it); `o2ContentTool` is the same for node (CMake target under Emscripten, in the o2 portal's build kit).

<details>
<summary>Example</summary>

```json
{ "Type": "o2::DefaultAssetMeta<o2::FolderAsset>", "Value": { "mId": "277db78b8b1a410906b9308889dc66c1", "mPack": "props_forest" } }
```

`ProjectSettings.json`:

```json
"packs": {
  "packs": [
    { "name": "props_forest", "title": "Props: forest" },
    { "name": "music", "title": "Second battle track", "delivery": "Background" } ],
  "splits": [
    { "asset": "Config/Levels.json", "array": "levels", "keep": 13, "size": 8, "pack": "levels",
      "stub": ["name", "card"], "assets": ["UI/Cards/{card}.png"], "title": "Levels {from}-{to}",
      "deps": [ { "from": 22, "packs": ["props_forest"] } ] } ] }
```

`Packs.json`:

```json
{ "format": 1,
  "packs": {
    "levels_02": { "title": "Levels 22-29", "deps": ["props_forest"], "split": "Config/Levels.json",
                   "files": ["Data/Config/Levels.json.parts/levels_02.json", "Data/UI/Cards/level_22.png"] },
    "music": { "title": "Second battle track", "delivery": "background", "files": ["Data/Sounds/Music/battle_2.mp3"] } } }
```

</details>

### Asset references
An asset reference is the template class `o2::AssetRef<AssetType>`, a descendant of the non-template base `o2::BaseAssetRef`. It functions like a typical smart pointer.

It is more correct to work with assets through references, to avoid duplicate asset loading.
