#pragma once

#include "o2Editor/Windows/PacksWindow/PacksModel.h"
#include "o2Editor/Windows/PropertiesWindow/DefaultPropertiesViewer.h"

using namespace o2;

namespace o2
{
    class Button;
    class DropDown;
    class HorizontalLayout;
    class Label;
}

namespace Editor
{
    FORWARD_CLASS_REF(DefaultObjectPropertiesViewer);

    // ---------------------------------------------------------------------------------------------------------------
    // Properties of assets: the path, Save, the pack mark of the selected assets (o2::AssetsPacks) and the meta fields
    // ---------------------------------------------------------------------------------------------------------------
    class AssetPropertiesViewer : public DefaultPropertiesViewer
    {
    public:
        // Default constructor, creates asset header controls
        AssetPropertiesViewer();

        // Destructor
        ~AssetPropertiesViewer();

        // Updates properties values and the pack mark when the marks changed
        void Refresh() override;

        // Returns the pack mark drop-down
        const Ref<DropDown>& GetPackDropDown() const;

        // Returns the items of the pack mark drop-down
        const PacksModel::Choices& GetPackChoices() const;

        // Chooses the item of the pack mark drop-down: sets the mark, asks the name of a new pack
        void ChoosePack(int position);

        // Returns viewing object type
        const Type* GetViewingObjectType() const override;

        IOBJECT(AssetPropertiesViewer);

    protected:
        Ref<Widget> mAssetHeader;    // Asset header
        Ref<Label>  mAssetNameLabel; // Asset name label
        Ref<Button> mSaveButton;     // Save asset button

        Ref<HorizontalLayout> mPackRow;              // Caption and drop-down of the pack mark
        Ref<DropDown>         mPackDropDown;         // Pack mark of the targets
        PacksModel::Choices   mPackChoices;          // Items of the drop-down
        Vector<String>        mPackPaths;            // Paths of the targets the mark is for
        int                   mPackVersion = -1;     // Version of the marks shown
        bool                  mUpdatingPack = false; // The drop-down is filled by code, not chosen

    protected:
        // Sets target objects
        void SetTargets(const Vector<IObject*>& targets) override;

        // Called when save button is pressed
        void OnSavePressed();

        // Fills the pack mark drop-down for the targets
        void UpdatePackChoices();

        // Called when the assets were rebuilt: the marks may have changed
        void OnAssetsRebuilt(const Vector<UID>& changedAssets);
    };

}
// --- META ---

CLASS_BASES_META(Editor::AssetPropertiesViewer)
{
    BASE_CLASS(Editor::DefaultPropertiesViewer);
}
END_META;
CLASS_FIELDS_META(Editor::AssetPropertiesViewer)
{
    FIELD().PROTECTED().NAME(mAssetHeader);
    FIELD().PROTECTED().NAME(mAssetNameLabel);
    FIELD().PROTECTED().NAME(mSaveButton);
    FIELD().PROTECTED().NAME(mPackRow);
    FIELD().PROTECTED().NAME(mPackDropDown);
    FIELD().PROTECTED().NAME(mPackChoices);
    FIELD().PROTECTED().NAME(mPackPaths);
    FIELD().PROTECTED().DEFAULT_VALUE(-1).NAME(mPackVersion);
    FIELD().PROTECTED().DEFAULT_VALUE(false).NAME(mUpdatingPack);
}
END_META;
CLASS_METHODS_META(Editor::AssetPropertiesViewer)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().SIGNATURE(void, Refresh);
    FUNCTION().PUBLIC().SIGNATURE(const Ref<DropDown>&, GetPackDropDown);
    FUNCTION().PUBLIC().SIGNATURE(const PacksModel::Choices&, GetPackChoices);
    FUNCTION().PUBLIC().SIGNATURE(void, ChoosePack, int);
    FUNCTION().PUBLIC().SIGNATURE(const Type*, GetViewingObjectType);
    FUNCTION().PROTECTED().SIGNATURE(void, SetTargets, const Vector<IObject*>&);
    FUNCTION().PROTECTED().SIGNATURE(void, OnSavePressed);
    FUNCTION().PROTECTED().SIGNATURE(void, UpdatePackChoices);
    FUNCTION().PROTECTED().SIGNATURE(void, OnAssetsRebuilt, const Vector<UID>&);
}
END_META;
// --- END META ---
