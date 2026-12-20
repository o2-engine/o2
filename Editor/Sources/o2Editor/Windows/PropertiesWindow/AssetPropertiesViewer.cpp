#include "o2Editor/stdafx.h"
#include "AssetPropertiesViewer.h"

#include "o2/Assets/Assets.h"
#include "o2/Assets/AssetsPacks.h"
#include "o2/Assets/Types/FolderAsset.h"
#include "o2/Scene/UI/Widgets/DropDown.h"
#include "o2/Scene/UI/Widgets/HorizontalLayout.h"
#include "o2Editor/Dialogs/EditNameDlg.h"
#include "o2Editor/Properties/ObjectViewer.h"
#include "o2Editor/Windows/PacksWindow/PacksWindow.h"
#include "o2Editor/Windows/WindowsManager.h"

namespace Editor
{
    namespace
    {
        const float packRowHeight = 22.0f;
    }

    AssetPropertiesViewer::AssetPropertiesViewer()
    {
        mAssetHeader = mmake<Widget>();
        *mAssetHeader->layout = WidgetLayout::HorStretch(VerAlign::Top, 5, 5, 25 + packRowHeight, 5);

        mAssetNameLabel = o2UI.CreateLabel("asset path");
        *mAssetNameLabel->layout = WidgetLayout::HorStretch(VerAlign::Top, 0, 55, 20);
        mAssetNameLabel->horAlign = HorAlign::Left;
        mAssetHeader->AddChild(mAssetNameLabel);

        mSaveButton = o2UI.CreateButton("Save");
        *mSaveButton->layout = WidgetLayout::Based(BaseCorner::RightTop, Vec2F(50, 17), Vec2F(0, -2));
        mSaveButton->onClick = THIS_FUNC(OnSavePressed);
        mAssetHeader->AddChild(mSaveButton);

        mPackRow = mmake<HorizontalLayout>();
        mPackRow->name = "pack";
        *mPackRow->layout = WidgetLayout::HorStretch(VerAlign::Top, 0, 0, 20, 23);
        mPackRow->expandWidth = true;
        mPackRow->expandHeight = true;
        mPackRow->borderLeft = 5;

        auto packLabel = o2UI.CreateLabel("Pack");
        packLabel->name = "propertyName";
        packLabel->horAlign = HorAlign::Left;
        packLabel->layout->widthWeight = 0.6f;
        mPackRow->AddChild(packLabel);

        mPackDropDown = o2UI.CreateDropdown();
        mPackDropDown->name = "pack dropdown";
        mPackDropDown->onSelectedPos = [this](int position) { ChoosePack(position); };
        mPackRow->AddChild(mPackDropDown);
        mAssetHeader->AddChild(mPackRow);

        auto separatorImg = o2UI.CreateImage("ui/UI4_Separator.svg");
        *separatorImg->layout = WidgetLayout::HorStretch(VerAlign::Bottom, -6, -15, 5, -4);
        mAssetHeader->AddChild(separatorImg);

        mContentWidget->AddChild(mAssetHeader, 0);
        *mViewer->layout = WidgetLayout::BothStretch(5, 0, 5, 35 + packRowHeight);

        if (Assets::IsSingletonInitialzed())
            o2Assets.onAssetsRebuilt += THIS_FUNC(OnAssetsRebuilt);
    }

    AssetPropertiesViewer::~AssetPropertiesViewer()
    {
        if (Assets::IsSingletonInitialzed())
            o2Assets.onAssetsRebuilt -= THIS_FUNC(OnAssetsRebuilt);
    }

    const Type* AssetPropertiesViewer::GetViewingObjectType() const
    {
        return &TypeOf(Asset);
    }

    void AssetPropertiesViewer::Refresh()
    {
        DefaultPropertiesViewer::Refresh();

        if (mPackVersion != SetAssetsPackAction::GetVersion())
            UpdatePackChoices();
    }

    const Ref<DropDown>& AssetPropertiesViewer::GetPackDropDown() const
    {
        return mPackDropDown;
    }

    const PacksModel::Choices& AssetPropertiesViewer::GetPackChoices() const
    {
        return mPackChoices;
    }

    void AssetPropertiesViewer::SetTargets(const Vector<IObject*>& targets)
    {
        DefaultPropertiesViewer::SetTargets(targets);

        if (targets.Count() == 1)
        {
            if (Asset* asset = dynamic_cast<Asset*>(targets[0]))
                mAssetNameLabel->text = asset->GetPath();
        }
        else
        {
            mAssetNameLabel->text = "Multiple assets selected";
        }

        mPackPaths.Clear();
        bool onlyFolders = !targets.IsEmpty();
        for (IObject* target : targets)
        {
            if (Asset* asset = dynamic_cast<Asset*>(target))
            {
                if (!asset->GetPath().IsEmpty())
                    mPackPaths.Add(asset->GetPath());

                onlyFolders = onlyFolders && asset->GetType() == TypeOf(FolderAsset);
            }
        }

        // A folder has no fields to show, only its pack
        mViewer->SetEnabled(!onlyFolders);

        UpdatePackChoices();
    }

    void AssetPropertiesViewer::UpdatePackChoices()
    {
        mPackVersion = SetAssetsPackAction::GetVersion();

        Vector<String> packs = PacksModel::CollectPackNames(o2Assets.GetAssetsTree());
        if (WindowsManager::IsSingletonInitialzed())
        {
            if (auto window = o2EditorWindows.GetWindow<PacksWindow>())
            {
                for (auto& name : window->GetModel().GetEmptyPacks())
                {
                    if (!packs.Contains(name))
                        packs.Add(name);
                }
            }
        }

        mPackChoices = PacksModel::GetChoices(o2Assets.GetAssetsTree(), mPackPaths, packs);
        mPackRow->SetEnabled(!mPackPaths.IsEmpty());

        mUpdatingPack = true;
        mPackDropDown->RemoveAllItems();
        for (auto& item : mPackChoices.items)
            mPackDropDown->AddItem(item.caption);

        if (mPackChoices.selected >= 0)
            mPackDropDown->SelectItemAt(mPackChoices.selected);

        mUpdatingPack = false;
    }

    void AssetPropertiesViewer::ChoosePack(int position)
    {
        if (mUpdatingPack || position < 0 || position >= mPackChoices.items.Count())
            return;

        auto choice = mPackChoices.items[position];
        Vector<String> paths = mPackPaths;

        if (choice.kind == PacksModel::ChoiceKind::Mark)
            PacksWindow::ApplyMarks(PacksModel::MakeAssign(o2Assets.GetAssetsTree(), paths, choice.mark));

        UpdatePackChoices();

        if (choice.kind != PacksModel::ChoiceKind::NewPack)
            return;

        NameEditDlg::Show("", [this, paths](const String& entered) {
            String name = entered.Trimed(" ");
            if (!AssetsPacks::IsValidPackName(name))
            {
                o2Debug.LogWarningStr(PacksModel::CheckPackName(name, {}));
                return;
            }

            PacksWindow::ApplyMarks(PacksModel::MakeAssign(o2Assets.GetAssetsTree(), paths, name));
            UpdatePackChoices();
        });
    }

    void AssetPropertiesViewer::OnAssetsRebuilt(const Vector<UID>& changedAssets)
    {
        mPackVersion = -1;
    }

    void AssetPropertiesViewer::OnSavePressed()
    {
        for (IObject* target : mTargets)
        {
            if (Asset* asset = dynamic_cast<Asset*>(target))
                asset->Save();
        }

        o2Assets.RebuildAssets();
    }

}
// --- META ---

DECLARE_CLASS(Editor::AssetPropertiesViewer, Editor__AssetPropertiesViewer);
// --- END META ---
