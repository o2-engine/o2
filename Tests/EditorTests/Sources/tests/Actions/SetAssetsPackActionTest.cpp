#include <gtest/gtest.h>

#include "o2/Assets/AssetsPacks.h"
#include "o2/Assets/Meta.h"
#include "o2Editor/Actions/SetAssetsPack.h"
#include "o2Editor/Windows/PacksWindow/PacksModel.h"

#include "support/PacksTestAssets.h"

using namespace o2;
using namespace Editor;
using namespace Editor::Tests;

namespace
{
    Ref<SetAssetsPackAction> Assign(const Ref<AssetsTree>& tree, const Vector<String>& paths, const String& mark)
    {
        auto action = PacksModel::MakeAssign(*tree, paths, mark);
        if (action)
            action->tree = tree;

        return action;
    }
}

TEST(SetAssetsPackAction, GetNameIsHumanReadable)
{
    EXPECT_FALSE(mmake<SetAssetsPackAction>()->GetName().IsEmpty());
    EXPECT_EQ(mmake<SetAssetsPackAction>(Vector<SetAssetsPackAction::Change>(), "Remove pack a")->GetName(), "Remove pack a");
}

TEST_F(PacksFixture, SetAssetsPackAction_RedoWritesTheMetasAndUndoPutsThemBack)
{
    Folder("Levels");
    Folder("Levels/Part02");
    File("Levels/Part02/a.bin", "aaaa");
    File("Levels/b.bin", "b", "build");
    auto tree = ReadTree();

    auto action = Assign(tree, { "Levels/Part02", "Levels/b.bin" }, "levels_02");
    ASSERT_TRUE(action);
    ASSERT_EQ(action->changes.Count(), 2);

    action->Redo();
    EXPECT_EQ(MetaFilePack("Levels/Part02"), "levels_02");
    EXPECT_EQ(MetaFilePack("Levels/b.bin"), "levels_02");
    EXPECT_EQ(MetaFilePack("Levels"), "<none>");
    EXPECT_EQ(SetAssetsPackAction::GetMark(*tree, "Levels/Part02"), "levels_02");
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "Levels/Part02/a.bin"), "levels_02");

    action->Undo();
    EXPECT_EQ(MetaFilePack("Levels/Part02"), "<none>");
    EXPECT_EQ(MetaFilePack("Levels/b.bin"), "build");
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "Levels/Part02/a.bin"), "");

    action->Redo();
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*tree, "Levels/b.bin"), "levels_02");

    // What the editor reads after the rebuild: the metas from the files
    auto reread = ReadTree();
    EXPECT_EQ(AssetsPacks::GetEffectivePack(*reread, "Levels/Part02/a.bin"), "levels_02");
    EXPECT_EQ(SetAssetsPackAction::GetMark(*reread, "Levels/b.bin"), "levels_02");
}

TEST_F(PacksFixture, SetAssetsPackAction_KeepsTheRestOfTheMeta)
{
    Folder("Ui", "ui");
    WriteText(AssetsRoot() + "Ui/x.bin", "x");
    WriteText(AssetsRoot() + "Ui/x.bin.meta",
              "{ \"Type\": \"o2::DefaultAssetMeta<o2::BinaryAsset>\", \"Value\": { \"mId\": \"5a0d7cbd16a4eb0b6d4cd5a9e2cfb6e1\", \"extra\": 7 } }");
    auto tree = ReadTree();
    UID id = tree->Find("Ui/x.bin")->meta->ID();

    auto action = Assign(tree, { "Ui/x.bin" }, "build");
    ASSERT_TRUE(action);
    action->Redo();
    action->Undo();

    DataDocument doc;
    doc.LoadFromFile(AssetsRoot() + "Ui/x.bin.meta");
    EXPECT_EQ((int)doc["Value"]["extra"], 7);
    EXPECT_EQ(MetaFilePack("Ui/x.bin"), "<none>");
    EXPECT_EQ(ReadTree()->Find("Ui/x.bin")->meta->ID(), id);
}

TEST_F(PacksFixture, SetAssetsPackAction_VersionChangesOnRedoAndUndo)
{
    Folder("A");
    auto tree = ReadTree();
    auto action = Assign(tree, { "A" }, "a");
    ASSERT_TRUE(action);

    int version = SetAssetsPackAction::GetVersion();
    action->Redo();
    EXPECT_NE(SetAssetsPackAction::GetVersion(), version);

    version = SetAssetsPackAction::GetVersion();
    action->Undo();
    EXPECT_NE(SetAssetsPackAction::GetVersion(), version);
}

TEST_F(PacksFixture, SetAssetsPackAction_FindsAnAssetByPathWhenItsIdIsUnknown)
{
    Folder("A");
    auto tree = ReadTree();

    SetAssetsPackAction::Change change;
    change.path = "A";
    change.oldPack = "";
    change.newPack = "a";

    auto action = mmake<SetAssetsPackAction>(Vector<SetAssetsPackAction::Change>({ change }), "Assign");
    action->tree = tree;
    action->Redo();
    EXPECT_EQ(MetaFilePack("A"), "a");
}

TEST_F(PacksFixture, SetAssetsPackAction_IsSerialized)
{
    Folder("A", "a");
    auto tree = ReadTree();
    auto action = PacksModel::MakeRename(*tree, "a", "b");
    ASSERT_TRUE(action);

    DataDocument data;
    data.Set(action);
    Ref<SetAssetsPackAction> loaded;
    data.Get(loaded);

    ASSERT_TRUE(loaded);
    ASSERT_EQ(loaded->changes.Count(), 1);
    EXPECT_EQ(loaded->changes[0].path, "A");
    EXPECT_EQ(loaded->changes[0].oldPack, "a");
    EXPECT_EQ(loaded->changes[0].newPack, "b");
    EXPECT_EQ(loaded->changes[0].id, action->changes[0].id);
    EXPECT_EQ(loaded->GetName(), action->GetName());
}
