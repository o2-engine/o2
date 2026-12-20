## Packs. Packs window
![packs](packs.png)

This window shows which assets go into which downloadable pack and which stay in the game's package (the build), what each pack needs and how it is delivered, and changes that. Packs are parts of the content a game downloads from a CDN after it is installed; how they are marked, split and built is in [assets](/Docs/en/Architecture/LowLevel/assets.md), the delivery in `o2libs/Modules/Packs/PROTOCOL.md`. It is opened by View/Show Packs.

**The list on the left** has three groups:
- Game package - the Build row: what ships inside the game.
- Packs - every pack the metas are marked with or the `packs` settings of `ProjectSettings.json` name.
- Split `<asset> · <array>` - the parts a split rule cuts an array of a data asset into (`levels_01`, `levels_02`, ...), in their order.

A row shows the icon of the kind (build, pack, background pack, split part), the name, the title or the count of the assets under it, the built size (`not built` before the first build) and, with a link icon, the count of the packs it needs. The sizes are the ones of the last assets build.

**The details on the right** are about the selected row:
- The head: the icon, the name, the kind (`In the game's package`, `Comes when the game asks`, `Comes by itself after the start`, `Part of <asset> · items a-b`), the built size and `built in N files · source X`.
- Title - the name a person sees in the portal and the game; edited in place.
- Dependencies and delivery:
  - Needs - the packs it needs, its own and the ones the split rule gives its part, as chips. An own one has a cross that removes it; + adds one from the menu of the packs it may need (not the build, not itself, not one that would make a loop). A click on a chip selects that pack.
  - Needed by - the packs that need it; neighbouring parts of one split are one chip, `levels_01 … levels_04 (4)`.
  - Delivery - "Download by itself in the background after the start": the game starts the download after its start gate instead of waiting for a request.
  - Split from (parts only) - the asset, the array, the items and the count of the assets the items take with them.
- Assets - the assets of the pack. An asset marked with the pack is a root, shown with its whole path and a bar on the left; the assets inside a marked folder are below it, dimmer; the assets the items of a split part take (by the `assets` template of the rule) have a pale bar; an asset marked to go elsewhere is an exception, the dimmest, with where it goes on the right. Files show their source size, folders the sum of what in them goes to the pack. A click on an asset selects it in the Assets window.

**The toolbar**: the filter (keeps the assets whose path has it, as a flat list); the view - a tree or a flat list; the sort - by name or by size (largest first); New pack, Rename, Remove, Refresh.
- New pack - asks the name and makes the pack of the assets selected in the Assets window; with none selected the pack is listed empty until something is assigned to it. A name is up to 64 of `a-z`, `0-9`, `_` and `-`, starting with a letter or a digit, not `build`.
- Rename - renames the selected pack: rewrites the metas marked with it, its settings and every dependency on it.
- Remove - asks to confirm, puts every mark of the pack back to inherit and drops its settings and the dependencies on it.
- Rename and Remove are off for a split part: its name comes from the rule.
- Refresh - reads the packs again; the window also refreshes after a change of the marks or the settings and after an assets build.

**The bottom bar**: the count of the assets selected in the Assets window and what to do with them - Put into `<pack>` (hidden on the Build row), Keep in build, Inherit (the mark is removed, the asset goes where its folder goes). On the right: the warnings of the layout (a dependency on a pack nobody makes, a loop, a bad split rule, settings of a wrong name) - the count, a click lists them - and the status line with the result or the error.

The mark of the selected assets is also set in the Properties window: the Pack drop-down under the path; a folder selected in the Assets window shows it too. Its items: Inherit (with what the asset inherits now, e.g. `Inherit (levels_02)`), Build, the packs, New pack... When several assets with different marks are selected it shows Different.

Every change is one undoable action (Edit/Undo, Edit/Redo):
- a mark - `SetAssetsPackAction`: writes the `.meta` files and rebuilds the assets, which writes `Packs.json` again;
- a title, a dependency, the delivery - `SetPacksSettingsAction`: writes the `packs` settings of `ProjectSettings.json` (and `o2Config.packs`);
- a rename or a removal - a `SetPacksSettingsAction` that carries the `SetAssetsPackAction` of the marks, so one Undo restores both.

<details>
<summary>Code</summary>

- `o2Editor/Windows/PacksWindow/PacksModel` - what the window and the drop-down show, apart from the widgets: `Refresh(tree, builtDataPath, packsIndexPath, config)` (the layout of `AssetsPacksLayout::Make`), `GetPacks` (with `title`, `deps`, `ownDeps`, `neededBy`, `background`, `split`, `from`, `to`, `claims`), `GetRows(pack, filter, view, sort)`, `GetWarnings`, `GetAllDeps`, `CheckDep`, `GetPackNames`; the actions: `MakeAssign`, `MakeRenamePack`, `MakeRemovePack`, `MakeSetTitle`, `MakeSetBackground`, `MakeAddDep`, `MakeRemoveDep`; `GetChoices` (the items of the drop-down), `CheckPackName`.
- `o2Editor/Actions/SetAssetsPack` - the marks: `changes` (asset id, path, old and new mark), `Redo`/`Undo`; `tree` - the tree to mark, the editor's assets when empty.
- `o2Editor/Actions/SetPacksSettings` - the settings: `before`, `after` (`PacksConfig`), `caption`, `settingsPath` (the project's when empty), `marks`; `WriteSettings(path, config)` replaces the `packs` member and keeps the rest of the file.
- `o2Editor/Windows/PacksWindow/PacksWindow` - the window: `SelectPack`, `SetFilter`, `SetView`, `SetSort`, `SetPackTitle`, `SetPackBackground`, `AddPackDep`, `RemovePackDep`, `ApplyAction(action)` (does it and puts it into the undo list). Its styles: `EditorUIStyleBuilder::RebuildPacksWindowStyles` (`pack chip`, `pack chip remove`, `packs down action`, `packs warnings`, `name-size`, `menu packs ...`).
- Tests: `o2EditorTests/SetAssetsPackAction`, `PacksFixture`, `PacksModelFixture`, `PacksModel` (marks, counts and sizes, the trees with the exceptions, the filter, rename, remove, the drop-down items); `PacksSettingsFixture`, `SetPacksSettingsAction` (split parts and their claims, deps, needed by, titles and delivery from the settings, loops refused, list and size sort, the settings actions with undo, rename and remove carrying the settings). `o2EditorUITests/PacksWindowUI` - the real window, its groups and chips, the drop-down of a folder in Properties; with `O2_PACKS_SHOTS=<folder>` it shoots the window, light and dark.

</details>
