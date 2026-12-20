#pragma once

#include "o2Editor/Windows/IEditorWindow.h"
#include "o2Editor/Windows/PacksWindow/PacksModel.h"

using namespace o2;

namespace o2
{
    class Button;
    class ContextMenu;
    class EditBox;
    class Label;
    class LongList;
    class Text;
    class Toggle;
    class Widget;
}

namespace Editor
{
    // ------------------------------------------------------------------------------------------------------------------
    // Packs window: the build and the packs of the project - of marks, of settings and the parts of the split data - with
    // their sizes, what each needs and is needed by, how the game downloads it, and its assets as a tree or a list. Edits
    // the marks (SetAssetsPackAction) and the packs' settings (SetPacksSettingsAction), each change one undoable action
    // ------------------------------------------------------------------------------------------------------------------
    class PacksWindow: public IEditorWindow
    {
        IOBJECT(PacksWindow);

    public:
        // ------------------------------------------------------
        // An item of the packs list: a group's head or a pack
        // ------------------------------------------------------
        struct ListItem
        {
            String head;      // Caption of a group's head, empty for a pack
            int    pack = -1; // Index of the pack in the model

            bool operator==(const ListItem& other) const { return head == other.head && pack == other.pack; }
        };

    public:
        // Default constructor
        PacksWindow(RefCounter* refCounter);

        // Destructor
        ~PacksWindow();

        // Refreshes the packs when they changed
        void Update(float dt) override;

        // Reads the packs again
        void Refresh();

        // Selects the pack (empty - the build) and shows it
        void SelectPack(const String& name);

        // Returns the selected pack, empty for the build
        const String& GetSelectedPack() const;

        // Sets the filter of the assets paths
        void SetFilter(const WString& filter);

        // Lists the assets as a tree or as a list of files
        void SetView(PacksModel::RowsView view);

        // Sorts the assets by name or by size
        void SetSort(PacksModel::RowsSort sort);

        // Returns the model the window shows
        const PacksModel& GetModel() const;

        // Returns the items of the packs list: the groups' heads and the packs
        const Vector<ListItem>& GetListItems() const;

        // Returns the assets of the pack listed now
        const Vector<PacksModel::Row>& GetRows() const;

        // Makes a pack with the name and puts the assets selected in the Assets window into it; shows the error of a
        // wrong name
        void CreatePack(const String& name);

        // Renames the pack: its marks, its settings and the deps naming it
        void RenamePack(const String& from, const String& to);

        // Removes the pack: its marks go back to inherit, its settings and the deps naming it go away
        void RemovePack(const String& name);

        // Marks the assets selected in the Assets window: empty - inherit, "build", or a pack
        void MarkSelection(const String& mark);

        // Sets the title of the pack
        void SetPackTitle(const String& pack, const String& title);

        // Makes the pack download in the background after the start or on demand
        void SetPackBackground(const String& pack, bool background);

        // Makes the pack need another one; shows why it can't
        void AddPackDep(const String& pack, const String& dep);

        // Takes a dep of the pack's settings away
        void RemovePackDep(const String& pack, const String& dep);

        // Returns the paths of the assets selected in the Assets window
        static Vector<String> GetAssetsSelection();

        // Writes the marks of the action and puts it into the undo list
        static void ApplyMarks(const Ref<SetAssetsPackAction>& action);

        // Does the action and puts it into the undo list
        static void ApplyAction(const Ref<IAction>& action);

        // Returns the line of the status: the result of the last action or its error
        WString GetStatus() const;

    protected:
        PacksModel              mModel;        // Packs, their assets, sizes and deps
        Vector<ListItem>        mListItems;    // Items of the packs list
        Vector<PacksModel::Row> mRows;         // Assets of the selected pack
        String                  mSelectedPack; // Selected pack, empty - the build
        WString                 mFilter;       // Filter of the assets paths

        PacksModel::RowsView mView = PacksModel::RowsView::Tree; // How the assets are listed
        PacksModel::RowsSort mSort = PacksModel::RowsSort::Name; // Their order

        int  mMarksVersion = -1;    // Version of the marks shown
        int  mSettingsVersion = -1; // Version of the settings shown
        bool mDirty = true;         // The packs are to be read again
        int  mSelectionCount = -1;  // Count of the Assets window selection shown

        Ref<EditBox> mFilterBox;     // Filter of the assets paths
        Ref<Toggle>  mViewToggle;    // Tree or list
        Ref<Toggle>  mSortToggle;    // By name or by size
        Ref<Button>  mRenameButton;  // Renames the selected pack
        Ref<Button>  mRemoveButton;  // Removes the selected pack
        Ref<LongList> mPacksList;    // Groups' heads and packs

        Ref<Widget> mDetails;       // The selected pack
        Ref<Widget> mHead;          // Its icon, name, kind and size
        Ref<Widget> mTitleRow;      // Title for people
        Ref<EditBox> mTitleBox;     // Its edit box
        Ref<Widget> mDepsHead;      // Head of the deps section
        Ref<Widget> mNeedsRow;      // Packs it needs
        Ref<Widget> mNeedsChips;    // Their chips
        Ref<Button> mAddDepButton;  // Adds a pack it needs
        Ref<Widget> mNeededByRow;   // Packs needing it
        Ref<Widget> mNeededByChips; // Their chips
        Ref<Widget> mDeliveryRow;   // How the game downloads it
        Ref<Toggle> mBackgroundToggle; // Downloaded after the start by itself
        Ref<Widget> mSplitRow;      // The data asset it is a part of
        Ref<Widget> mAssetsHead;    // Head of the assets section
        Ref<LongList> mAssetsList;  // Its assets
        Ref<ContextMenu> mDepsMenu; // Packs to add as a dep

        Ref<Label>  mSelectionLabel; // Count of the Assets window selection
        Ref<Button> mAssignButton;   // Marks the selection with the selected pack
        Ref<Button> mWarningsButton; // Count of the warnings, lists them
        Ref<Label>  mStatusLabel;    // Result of the last action

        bool mUpdatingDetails = false; // The details are being filled: their widgets' events are not the user's

    protected:
        // Builds the widgets
        void InitializeWindow();

        // Builds the top bar: the filter, the view, the sort and the pack buttons
        void InitializeTopBar();

        // Builds the packs list
        void InitializePacksList();

        // Builds the details of the selected pack
        void InitializeDetails();

        // Builds the bottom bar: the selection, the marks to give it, the warnings and the status
        void InitializeBottomBar();

        // Called when the window is opened, reads the packs
        void OnOpened() override;

        // Called when the assets were rebuilt: the built sizes changed
        void OnAssetsRebuilt(const Vector<UID>& changedAssets);

        // Makes the items of the packs list from the model
        void UpdateListItems();

        // Shows the selected pack and lists its assets
        void UpdateDetails();

        // Lists the assets of the selected pack
        void UpdateRows();

        // Places the rows of the details from the top, the ones the pack has
        void LayoutDetails(bool build, bool split);

        // Fills the chips of the packs into the row; own ones get a remove button
        void FillChips(const Ref<Widget>& chips, const Vector<String>& packs, const Vector<String>& own,
                       const String& empty);

        // Shows the count of the Assets window selection
        void UpdateSelectionLabel();

        // Shows the line of the status, red for an error
        void ShowStatus(const WString& text, bool error = false);

        // Called when New pack is pressed: asks the name
        void OnNewPackPressed();

        // Called when Rename is pressed: asks the new name of the selected pack
        void OnRenamePressed();

        // Called when Remove is pressed: asks to confirm
        void OnRemovePressed();

        // Called when the add dep button is pressed: the packs it may need
        void OnAddDepPressed();

        // Called when the warnings button is pressed: lists them
        void OnWarningsPressed();

        // Called when an item of the packs list is clicked
        void OnPackFocused(int index);

        // Called when an asset is clicked: selects it in the Assets window
        void OnAssetFocused(int index);

        // Returns count of the packs list items
        int GetPacksCount();

        // Returns the packs list items in the range
        Vector<void*> GetPacksRange(int start, int end);

        // Sets up an item of the packs list
        void SetupPackItem(const Ref<Widget>& item, void* object);

        // Returns count of the assets list items
        int GetRowsCount();

        // Returns the assets list items in the range
        Vector<void*> GetRowsRange(int start, int end);

        // Sets up an item of the assets list
        void SetupRowItem(const Ref<Widget>& item, void* object);
    };
}
// --- META ---

CLASS_BASES_META(Editor::PacksWindow)
{
    BASE_CLASS(Editor::IEditorWindow);
}
END_META;
CLASS_FIELDS_META(Editor::PacksWindow)
{
    FIELD().PROTECTED().NAME(mModel);
    FIELD().PROTECTED().NAME(mListItems);
    FIELD().PROTECTED().NAME(mRows);
    FIELD().PROTECTED().NAME(mSelectedPack);
    FIELD().PROTECTED().NAME(mFilter);
    FIELD().PROTECTED().DEFAULT_VALUE(PacksModel::RowsView::Tree).NAME(mView);
    FIELD().PROTECTED().DEFAULT_VALUE(PacksModel::RowsSort::Name).NAME(mSort);
    FIELD().PROTECTED().DEFAULT_VALUE(-1).NAME(mMarksVersion);
    FIELD().PROTECTED().DEFAULT_VALUE(-1).NAME(mSettingsVersion);
    FIELD().PROTECTED().DEFAULT_VALUE(true).NAME(mDirty);
    FIELD().PROTECTED().DEFAULT_VALUE(-1).NAME(mSelectionCount);
    FIELD().PROTECTED().NAME(mFilterBox);
    FIELD().PROTECTED().NAME(mViewToggle);
    FIELD().PROTECTED().NAME(mSortToggle);
    FIELD().PROTECTED().NAME(mRenameButton);
    FIELD().PROTECTED().NAME(mRemoveButton);
    FIELD().PROTECTED().NAME(mPacksList);
    FIELD().PROTECTED().NAME(mDetails);
    FIELD().PROTECTED().NAME(mHead);
    FIELD().PROTECTED().NAME(mTitleRow);
    FIELD().PROTECTED().NAME(mTitleBox);
    FIELD().PROTECTED().NAME(mDepsHead);
    FIELD().PROTECTED().NAME(mNeedsRow);
    FIELD().PROTECTED().NAME(mNeedsChips);
    FIELD().PROTECTED().NAME(mAddDepButton);
    FIELD().PROTECTED().NAME(mNeededByRow);
    FIELD().PROTECTED().NAME(mNeededByChips);
    FIELD().PROTECTED().NAME(mDeliveryRow);
    FIELD().PROTECTED().NAME(mBackgroundToggle);
    FIELD().PROTECTED().NAME(mSplitRow);
    FIELD().PROTECTED().NAME(mAssetsHead);
    FIELD().PROTECTED().NAME(mAssetsList);
    FIELD().PROTECTED().NAME(mDepsMenu);
    FIELD().PROTECTED().NAME(mSelectionLabel);
    FIELD().PROTECTED().NAME(mAssignButton);
    FIELD().PROTECTED().NAME(mWarningsButton);
    FIELD().PROTECTED().NAME(mStatusLabel);
    FIELD().PROTECTED().DEFAULT_VALUE(false).NAME(mUpdatingDetails);
}
END_META;
CLASS_METHODS_META(Editor::PacksWindow)
{

    FUNCTION().PUBLIC().CONSTRUCTOR(RefCounter*);
    FUNCTION().PUBLIC().SIGNATURE(void, Update, float);
    FUNCTION().PUBLIC().SIGNATURE(void, Refresh);
    FUNCTION().PUBLIC().SIGNATURE(void, SelectPack, const String&);
    FUNCTION().PUBLIC().SIGNATURE(const String&, GetSelectedPack);
    FUNCTION().PUBLIC().SIGNATURE(void, SetFilter, const WString&);
    FUNCTION().PUBLIC().SIGNATURE(void, SetView, PacksModel::RowsView);
    FUNCTION().PUBLIC().SIGNATURE(void, SetSort, PacksModel::RowsSort);
    FUNCTION().PUBLIC().SIGNATURE(const PacksModel&, GetModel);
    FUNCTION().PUBLIC().SIGNATURE(const Vector<ListItem>&, GetListItems);
    FUNCTION().PUBLIC().SIGNATURE(const Vector<PacksModel::Row>&, GetRows);
    FUNCTION().PUBLIC().SIGNATURE(void, CreatePack, const String&);
    FUNCTION().PUBLIC().SIGNATURE(void, RenamePack, const String&, const String&);
    FUNCTION().PUBLIC().SIGNATURE(void, RemovePack, const String&);
    FUNCTION().PUBLIC().SIGNATURE(void, MarkSelection, const String&);
    FUNCTION().PUBLIC().SIGNATURE(void, SetPackTitle, const String&, const String&);
    FUNCTION().PUBLIC().SIGNATURE(void, SetPackBackground, const String&, bool);
    FUNCTION().PUBLIC().SIGNATURE(void, AddPackDep, const String&, const String&);
    FUNCTION().PUBLIC().SIGNATURE(void, RemovePackDep, const String&, const String&);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(Vector<String>, GetAssetsSelection);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(void, ApplyMarks, const Ref<SetAssetsPackAction>&);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(void, ApplyAction, const Ref<IAction>&);
    FUNCTION().PUBLIC().SIGNATURE(WString, GetStatus);
    FUNCTION().PROTECTED().SIGNATURE(void, InitializeWindow);
    FUNCTION().PROTECTED().SIGNATURE(void, InitializeTopBar);
    FUNCTION().PROTECTED().SIGNATURE(void, InitializePacksList);
    FUNCTION().PROTECTED().SIGNATURE(void, InitializeDetails);
    FUNCTION().PROTECTED().SIGNATURE(void, InitializeBottomBar);
    FUNCTION().PROTECTED().SIGNATURE(void, OnOpened);
    FUNCTION().PROTECTED().SIGNATURE(void, OnAssetsRebuilt, const Vector<UID>&);
    FUNCTION().PROTECTED().SIGNATURE(void, UpdateListItems);
    FUNCTION().PROTECTED().SIGNATURE(void, UpdateDetails);
    FUNCTION().PROTECTED().SIGNATURE(void, UpdateRows);
    FUNCTION().PROTECTED().SIGNATURE(void, LayoutDetails, bool, bool);
    FUNCTION().PROTECTED().SIGNATURE(void, FillChips, const Ref<Widget>&, const Vector<String>&, const Vector<String>&, const String&);
    FUNCTION().PROTECTED().SIGNATURE(void, UpdateSelectionLabel);
    FUNCTION().PROTECTED().SIGNATURE(void, ShowStatus, const WString&, bool);
    FUNCTION().PROTECTED().SIGNATURE(void, OnNewPackPressed);
    FUNCTION().PROTECTED().SIGNATURE(void, OnRenamePressed);
    FUNCTION().PROTECTED().SIGNATURE(void, OnRemovePressed);
    FUNCTION().PROTECTED().SIGNATURE(void, OnAddDepPressed);
    FUNCTION().PROTECTED().SIGNATURE(void, OnWarningsPressed);
    FUNCTION().PROTECTED().SIGNATURE(void, OnPackFocused, int);
    FUNCTION().PROTECTED().SIGNATURE(void, OnAssetFocused, int);
    FUNCTION().PROTECTED().SIGNATURE(int, GetPacksCount);
    FUNCTION().PROTECTED().SIGNATURE(Vector<void*>, GetPacksRange, int, int);
    FUNCTION().PROTECTED().SIGNATURE(void, SetupPackItem, const Ref<Widget>&, void*);
    FUNCTION().PROTECTED().SIGNATURE(int, GetRowsCount);
    FUNCTION().PROTECTED().SIGNATURE(Vector<void*>, GetRowsRange, int, int);
    FUNCTION().PROTECTED().SIGNATURE(void, SetupRowItem, const Ref<Widget>&, void*);
}
END_META;
// --- END META ---
