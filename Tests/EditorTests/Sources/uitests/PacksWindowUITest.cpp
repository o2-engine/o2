#include "o2Editor/stdafx.h"
#include <gtest/gtest.h>

#include "EditorVectorUIFixture.h"
#include "o2/Assets/Assets.h"
#include "o2/Assets/Types/FolderAsset.h"
#include "o2/Scene/UI/Widgets/DropDown.h"
#include "o2Editor/UI/Style/EditorTheme.h"
#include "o2Editor/Windows/PacksWindow/PacksWindow.h"
#include "o2Editor/Windows/PropertiesWindow/PropertiesWindow.h"

using namespace EditorVectorUITest;

class PacksWindowUI: public EditorVectorUIFixture
{};

namespace
{
    WindowsLayout PacksLayout()
    {
        WindowsLayout res;
        res.mainDock = DockPlace(RectF(0.0f, 0.0f, 1.0f, 1.0f));
        res.mainDock.childs.Add(DockPlace(RectF(0.0f, 0.0f, 0.64f, 1.0f), { "packs window" }, "packs window"));
        res.mainDock.childs.Add(DockPlace(RectF(0.64f, 0.0f, 1.0f, 1.0f), { "properties window" }, "properties window"));
        return res;
    }

    String FirstFolder()
    {
        for (auto& info : o2Assets.GetAssetsTree().rootAssets)
        {
            if (info->meta && info->meta->GetAssetType() == &TypeOf(FolderAsset))
                return info->path;
        }

        return String();
    }

    Ref<DropDown> FindPackDropDown()
    {
        return o2EditorPropertiesWindow.GetWindow()->FindChildByTypeAndName<DropDown>("pack dropdown");
    }

    // The editor activates the widgets made during a frame on the next one; Settle alone leaves them initializing
    Frame Settle(EditorShell& shell)
    {
        for (int i = 0; i < 3; i++)
        {
            o2Scene.UpdateAddedEntities();
            shell.Settle();
        }

        o2Scene.UpdateAddedEntities();
        return shell.Settle();
    }

    void ShowInProperties(const AssetRef<Asset>& asset)
    {
        PushEditorScopeOnStack scope;
        if (asset.IsValid())
            o2EditorPropertiesWindow.SetTargets({ const_cast<Asset*>(asset.Get()) });
        else
            o2EditorPropertiesWindow.SetTargets({});
    }
}

// The window lists the build first and every pack of the marks; a folder in Properties gets the Pack drop-down
// with the choices of the model
TEST_F(PacksWindowUI, ShowsThePacksAndThePackOfAFolder)
{
    BuildStyle(false);
    EditorShell shell(PacksLayout());
    Settle(shell);

    auto window = o2EditorWindows.GetWindow<PacksWindow>();
    ASSERT_TRUE(window);

    auto& tree = o2Assets.GetAssetsTree();
    auto& packs = window->GetModel().GetPacks();
    ASSERT_FALSE(packs.IsEmpty());
    EXPECT_TRUE(packs[0].name.IsEmpty());
    EXPECT_EQ(packs.Count(), window->GetModel().GetPackNames().Count() + 1);
    for (auto& name : PacksModel::CollectPackNames(tree))
        EXPECT_TRUE(window->GetModel().FindPack(name)) << name.Data();

    auto& items = window->GetListItems();
    ASSERT_GE(items.Count(), 2);
    EXPECT_EQ(items[0].head, "Game package");
    EXPECT_EQ(items[1].pack, 0);
    int heads = items.FindAll([](const PacksWindow::ListItem& x) { return x.pack < 0; }).Count();
    EXPECT_EQ(items.Count() - heads, packs.Count());

    auto withDeps = packs.FindOrDefault([](const PacksModel::Pack& x) { return x.deps.Count() == 2; });
    auto withoutDeps = packs.FindOrDefault([](const PacksModel::Pack& x) { return !x.name.IsEmpty() && x.deps.IsEmpty(); });
    if (!withDeps.name.IsEmpty() && !withoutDeps.name.IsEmpty())
    {
        auto needs = window->GetWindow()->FindChildByTypeAndName<Widget>("needs");
        ASSERT_TRUE(needs);
        window->SelectPack(withDeps.name);
        Settle(shell);
        EXPECT_EQ(needs->GetChildWidgets().Count(), withDeps.deps.Count());
        window->SelectPack(withoutDeps.name);
        Settle(shell);
        EXPECT_EQ(needs->GetChildWidgets().Count(), 1);
    }

    String folder = FirstFolder();
    if (folder.IsEmpty())
        GTEST_SKIP() << "the project has no folders";

    AssetRef<Asset> asset = o2Assets.GetAssetRef(folder);
    ASSERT_TRUE(asset.IsValid());
    ShowInProperties(asset);
    Settle(shell);

    auto dropDown = FindPackDropDown();
    ASSERT_TRUE(dropDown);
    EXPECT_TRUE(dropDown->IsEnabledInHierarchy());

    auto choices = PacksModel::GetChoices(tree, { folder }, PacksModel::CollectPackNames(tree));
    ASSERT_EQ(dropDown->GetItemsCount(), choices.items.Count());
    for (int i = 0; i < choices.items.Count(); i++)
        EXPECT_EQ(dropDown->GetItemText(i), choices.items[i].caption);

    EXPECT_EQ(dropDown->GetSelectedItemPosition(), choices.selected);

    ShowInProperties(AssetRef<Asset>());
}

// Shoots the window on the build, filtered and on the first pack, with the pack's root in Properties, light and dark.
// Gated: O2_PACKS_SHOTS=<folder> writes the frames there
TEST_F(PacksWindowUI, ShootPacksWindow)
{
    const char* outDir = getenv("O2_PACKS_SHOTS");
    if (!outDir)
        GTEST_SKIP() << "set O2_PACKS_SHOTS to a folder to shoot";

    auto shootTheme = [&](const String& suffix)
    {
        BuildStyle(false);
        EditorShell shell(PacksLayout());

        auto save = [&](const String& name)
        {
            auto frame = Settle(shell);
            if (frame.bitmap)
                frame.bitmap->Save(String(outDir) + "/" + name + suffix + ".png", Bitmap::ImageType::Png);
        };

        save("packs_build");

        auto window = o2EditorWindows.GetWindow<PacksWindow>();
        ASSERT_TRUE(window);

        window->SetFilter("Levels/");
        save("packs_filter");
        window->SetFilter("");

        window->SetView(PacksModel::RowsView::List);
        window->SetSort(PacksModel::RowsSort::Size);
        save("packs_list_by_size");
        window->SetView(PacksModel::RowsView::Tree);
        window->SetSort(PacksModel::RowsSort::Name);

        auto& packs = window->GetModel().GetPacks();
        if (packs.Count() < 2)
            return;

        auto withDeps = packs.FindOrDefault([](const PacksModel::Pack& x) { return !x.split.IsEmpty() && !x.deps.IsEmpty(); });
        if (!withDeps.name.IsEmpty())
        {
            window->SelectPack(withDeps.name);
            save("packs_split_part");
        }

        auto needed = packs.FindOrDefault([](const PacksModel::Pack& x) { return x.split.IsEmpty() && !x.neededBy.IsEmpty(); });
        if (!needed.name.IsEmpty())
        {
            window->SelectPack(needed.name);
            save("packs_needed_by");
        }

        auto background = packs.FindOrDefault([](const PacksModel::Pack& x) { return x.background; });
        if (!background.name.IsEmpty())
        {
            window->SelectPack(background.name);
            save("packs_background");
        }

        window->SelectPack(packs[1].name);

        AssetRef<Asset> root;
        for (auto& row : window->GetRows())
        {
            if (row.kind == PacksModel::RowKind::Marked)
            {
                root = o2Assets.GetAssetRef(row.path);
                break;
            }
        }

        ShowInProperties(root);

        save("packs_pack");

        if (auto dropDown = FindPackDropDown())
        {
            dropDown->Expand();
            save("packs_dropdown");
        }

        ShowInProperties(AssetRef<Asset>());
    };

    shootTheme("");

    EditorTheme::SetKind(EditorThemeKind::Dark);
    shootTheme("_dark");
    EditorTheme::SetKind(EditorThemeKind::Light);
}
