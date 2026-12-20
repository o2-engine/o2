#include "o2Editor/stdafx.h"
#include "PacksWindow.h"

#include "o2/Assets/Assets.h"
#include "o2/Assets/AssetsPacks.h"
#include "o2/EngineSettings.h"
#include "o2/Render/Sprite.h"
#include "o2/Render/Text/Text.h"
#include "o2/Render/VectorGraphics/VectorSprite.h"
#include "o2/Scene/UI/UIManager.h"
#include "o2/Scene/UI/WidgetLayer.h"
#include "o2/Scene/UI/WidgetLayout.h"
#include "o2/Scene/UI/Widgets/Button.h"
#include "o2/Scene/UI/Widgets/ContextMenu.h"
#include "o2/Scene/UI/Widgets/EditBox.h"
#include "o2/Scene/UI/Widgets/Label.h"
#include "o2/Scene/UI/Widgets/LongList.h"
#include "o2/Scene/UI/Widgets/Toggle.h"
#include "o2/Utils/Editor/EditorScope.h"
#include "o2Editor/Dialogs/EditNameDlg.h"
#include "o2Editor/Dialogs/YesNoCancelDlg.h"
#include "o2Editor/UI/Preview/TextureView.h"
#include "o2Editor/UI/Style/EditorTheme.h"
#include "o2Editor/Windows/AssetsWindow/AssetsWindow.h"
#include "o2Editor/Windows/SceneWindow/SceneWindow.h"

namespace Editor
{
    namespace
    {
        const float barHeight = 20.0f;
        const float rowHeight = 20.0f;
        const float packRowHeight = 34.0f;
        const float indent = 14.0f;
        const float sizeWidth = 72.0f;
        const float packsShare = 0.36f;
        const float labelWidth = 82.0f;
        const float headHeight = 58.0f;
        const float detailRowHeight = 26.0f;
        const float sectionHeadHeight = 20.0f;

        Ref<Text> MakeText(const String& text, HorAlign align, int height = 11)
        {
            auto res = mmake<Text>("stdFont.ttf");
            res->text = text;
            res->height = height;
            res->horAlign = align;
            res->verAlign = VerAlign::Middle;
            res->wordWrap = false;
            res->dotsEngings = true;
            res->color = EditorTheme::Get().text;
            return res;
        }

        String Counted(int count, const String& noun)
        {
            return (String)count + " " + noun + (count == 1 ? "" : "s");
        }

        Color4 Dimmed(float alpha)
        {
            Color4 color = EditorTheme::Get().text;
            color.a = (int)((float)color.a*alpha);
            return color;
        }

        String PackIcon(const PacksModel::Pack& pack)
        {
            if (pack.name.IsEmpty())
                return "ui/UI4_pack_build_icon.svg";

            if (!pack.split.IsEmpty())
                return "ui/UI4_pack_split_icon.svg";

            return pack.background ? "ui/UI4_pack_background_icon.svg" : "ui/UI4_pack_icon.svg";
        }

        String BuiltSize(const PacksModel::Pack& pack)
        {
            return pack.builtFiles > 0 || pack.name.IsEmpty() ? TextureView::FormatBytes(pack.builtSize) : String("not built");
        }

        void ShowLayer(const Ref<Widget>& widget, const String& name, bool show)
        {
            if (auto layer = widget->GetLayer(name))
            {
                if (auto drawable = layer->GetDrawable())
                    drawable->enabled = show;
            }
        }

        Ref<Label> MakeRowLabel(const Ref<Widget>& row, const String& caption)
        {
            auto label = o2UI.CreateLabel(caption);
            label->horAlign = HorAlign::Left;
            label->color = Dimmed(0.7f);
            *label->layout = WidgetLayout::VerStretch(HorAlign::Left, 0, 0, labelWidth, 8);
            row->AddChild(label);
            return label;
        }

        Ref<Widget> MakeSectionHead(const String& name, const String& caption)
        {
            auto head = mmake<Widget>();
            head->name = name;
            head->AddLayer("back", mmake<VectorSprite>("ui/UI4_component_head.svg"), Layout::HorStretch(VerAlign::Top, -1, -3, 25, -2));

            auto text = MakeText(caption, HorAlign::Left);
            text->color = EditorTheme::Get().textOnHeader;
            head->AddLayer("caption", text, Layout::BothStretch(10, 0, 10, 0));
            return head;
        }
    }

    PacksWindow::PacksWindow(RefCounter* refCounter):
        IEditorWindow(refCounter)
    {
        InitializeWindow();
    }

    PacksWindow::~PacksWindow()
    {
        if (Assets::IsSingletonInitialzed())
            o2Assets.onAssetsRebuilt -= THIS_FUNC(OnAssetsRebuilt);
    }

    void PacksWindow::InitializeWindow()
    {
        PushEditorScopeOnStack scope;

        o2Assets.onAssetsRebuilt += THIS_FUNC(OnAssetsRebuilt);

        mWindow->caption = "Packs";
        mWindow->name = "packs window";
        mWindow->SetIcon(mmake<VectorSprite>("ui/UI4_pack_wnd_icon.svg"));
        mWindow->SetIconLayout(Layout::Based(BaseCorner::LeftTop, Vec2F(20, 20), Vec2F(0, 1)));
        mWindow->SetViewLayout(Layout::BothStretch(-2, 0, 0, 18));
        mWindow->SetClippingLayout(Layout::BothStretch(-1, 0, 0, 18));
        mWindow->layout->size2D = Vec2F(860, 520);

        InitializeTopBar();
        InitializePacksList();
        InitializeDetails();
        InitializeBottomBar();

        mDepsMenu = o2UI.CreateWidget<ContextMenu>();
        mWindow->AddChild(mDepsMenu);
    }

    void PacksWindow::InitializeTopBar()
    {
        auto upPanel = mmake<Widget>();
        upPanel->name = "up panel";
        *upPanel->layout = WidgetLayout::HorStretch(VerAlign::Top, 0, 0, barHeight, 0);
        upPanel->AddLayer("back", mmake<VectorSprite>("ui/UI4_square_field.svg"), Layout::BothStretch(-4, -4, -5, -5));

        auto searchButton = o2UI.CreateWidget<Button>("search");
        *searchButton->layout = WidgetLayout::Based(BaseCorner::Left, Vec2F(20, 20), Vec2F(1, 1));
        upPanel->AddChild(searchButton);

        mFilterBox = o2UI.CreateWidget<EditBox>("backless");
        mFilterBox->name = "filter";
        *mFilterBox->layout = WidgetLayout::BothStretch(19, 2, 128, -2);
        mFilterBox->onChanged = [this](const WString& text) { SetFilter(text); };
        upPanel->AddChild(mFilterBox);

        // The edge line of a button lies on the one of its neighbour
        auto addButton = [&](const String& style, const String& name, float right, const Function<void()>& onClick)
        {
            auto button = o2UI.CreateWidget<Button>(style);
            button->name = name;
            *button->layout = WidgetLayout::Based(BaseCorner::Right, Vec2F(20, 20), Vec2F(right, 0));
            button->onClick = onClick;
            upPanel->AddChild(button);
            return button;
        };

        addButton("menu packs refresh", "refresh", 0, [this]() { Refresh(); });
        mRemoveButton = addButton("menu packs remove", "remove", -19, [this]() { OnRemovePressed(); });
        mRenameButton = addButton("menu packs rename", "rename", -38, [this]() { OnRenamePressed(); });
        addButton("menu packs new", "new", -57, [this]() { OnNewPackPressed(); });

        mSortToggle = o2UI.CreateWidget<Toggle>("name-size");
        mSortToggle->name = "sort";
        *mSortToggle->layout = WidgetLayout::Based(BaseCorner::Right, Vec2F(20, 20), Vec2F(-83, 0));
        mSortToggle->onToggleByUser = [this](bool bySize) { SetSort(bySize ? PacksModel::RowsSort::Size : PacksModel::RowsSort::Name); };
        upPanel->AddChild(mSortToggle);

        mViewToggle = o2UI.CreateWidget<Toggle>("list-tree");
        mViewToggle->name = "view";
        *mViewToggle->layout = WidgetLayout::Based(BaseCorner::Right, Vec2F(20, 20), Vec2F(-102, 0));
        mViewToggle->onToggleByUser = [this](bool list) { SetView(list ? PacksModel::RowsView::List : PacksModel::RowsView::Tree); };
        upPanel->AddChild(mViewToggle);

        mWindow->AddChild(upPanel);
    }

    void PacksWindow::InitializePacksList()
    {
        auto& palette = EditorTheme::Get();

        mPacksList = o2UI.CreateWidget<LongList>();
        mPacksList->name = "packs list";
        *mPacksList->layout = WidgetLayout(Vec2F(0, 0), Vec2F(packsShare, 1), Vec2F(0, barHeight), Vec2F(0, -barHeight));
        mPacksList->SetViewLayout(Layout::BothStretch());
        mPacksList->getItemsCountFunc = [this]() { return GetPacksCount(); };
        mPacksList->getItemsRangeFunc = [this](int start, int end) { return GetPacksRange(start, end); };
        mPacksList->setupItemFunc = [this](const Ref<Widget>& item, void* object) { SetupPackItem(item, object); };
        mPacksList->onFocused = [this](int index) { OnPackFocused(index); };
        // The list draws its selection over the rows: a light wash, not the menus' opaque one, keeps their text
        mPacksList->SetSelectionDrawable(mmake<VectorSprite>("ui/UI4_list_row_select.svg"));

        auto sample = mmake<Widget>();
        sample->layout->minHeight = packRowHeight;
        sample->AddLayer("icon", mmake<VectorSprite>("ui/UI4_pack_icon.svg"), Layout::Based(BaseCorner::Left, Vec2F(20, 20), Vec2F(8, 0)));
        sample->AddLayer("name", MakeText("pack", HorAlign::Left),
                         Layout(Vec2F(0, 0.5f), Vec2F(1, 1), Vec2F(34, -1), Vec2F(-sizeWidth - 10, -2)));

        auto sub = MakeText("", HorAlign::Left);
        sub->color = Dimmed(0.55f);
        sample->AddLayer("sub", sub, Layout(Vec2F(0, 0), Vec2F(1, 0.5f), Vec2F(34, 2), Vec2F(-46, 1)));

        sample->AddLayer("size", MakeText("0 B", HorAlign::Right),
                         Layout(Vec2F(1, 0.5f), Vec2F(1, 1), Vec2F(-sizeWidth - 8, -1), Vec2F(-8, -2)));

        auto deps = MakeText("", HorAlign::Right);
        deps->color = Dimmed(0.55f);
        sample->AddLayer("deps", deps, Layout(Vec2F(1, 0), Vec2F(1, 0.5f), Vec2F(-22, 2), Vec2F(-8, 1)));
        sample->AddLayer("depsIcon", mmake<VectorSprite>("ui/UI4_link_icon.svg"),
                         Layout(Vec2F(1, 0), Vec2F(1, 0), Vec2F(-38, 1), Vec2F(-22, 17)));

        auto head = MakeText("", HorAlign::Left);
        head->color = palette.accent;
        sample->AddLayer("head", head, Layout(Vec2F(0, 0), Vec2F(1, 0.6f), Vec2F(8, 2), Vec2F(-8, 0)));
        Color4 lineColor = Dimmed(0.18f);
        sample->AddLayer("line", mmake<Sprite>(lineColor), Layout(Vec2F(0, 0), Vec2F(1, 0), Vec2F(8, 1), Vec2F(-8, 2)));

        mPacksList->SetItemSample(sample);
        mWindow->AddChild(mPacksList);

        auto separator = o2UI.CreateImage("ui/UI4_Ver_separator.svg");
        separator->name = "separator";
        *separator->layout = WidgetLayout(Vec2F(packsShare, 0), Vec2F(packsShare, 1), Vec2F(-2, barHeight - 4), Vec2F(3, -barHeight + 4));
        mWindow->AddChild(separator);
    }

    void PacksWindow::InitializeDetails()
    {
        auto& palette = EditorTheme::Get();

        mDetails = mmake<Widget>();
        mDetails->name = "details";
        *mDetails->layout = WidgetLayout(Vec2F(packsShare, 0), Vec2F(1, 1), Vec2F(4, barHeight), Vec2F(0, -barHeight));
        mWindow->AddChild(mDetails);

        mHead = mmake<Widget>();
        mHead->name = "head";
        mHead->AddLayer("icon", mmake<VectorSprite>("ui/UI4_pack_icon.svg"), Layout::Based(BaseCorner::LeftTop, Vec2F(36, 36), Vec2F(6, -10)));
        mHead->AddLayer("name", MakeText("pack", HorAlign::Left, 16), Layout(Vec2F(0, 1), Vec2F(1, 1), Vec2F(50, -30), Vec2F(-160, -8)));

        auto kind = MakeText("", HorAlign::Left);
        kind->color = Dimmed(0.6f);
        mHead->AddLayer("kind", kind, Layout(Vec2F(0, 1), Vec2F(1, 1), Vec2F(50, -50), Vec2F(-160, -30)));

        auto size = MakeText("", HorAlign::Right, 16);
        size->color = palette.accent;
        mHead->AddLayer("size", size, Layout(Vec2F(1, 1), Vec2F(1, 1), Vec2F(-200, -30), Vec2F(-10, -8)));

        auto sizeNote = MakeText("", HorAlign::Right);
        sizeNote->color = Dimmed(0.6f);
        mHead->AddLayer("sizeNote", sizeNote, Layout(Vec2F(1, 1), Vec2F(1, 1), Vec2F(-260, -50), Vec2F(-10, -30)));

        mHead->AddLayer("line", mmake<Sprite>(Dimmed(0.15f)), Layout(Vec2F(0, 0), Vec2F(1, 0), Vec2F(6, 0), Vec2F(-6, 1)));
        mDetails->AddChild(mHead);

        mTitleRow = mmake<Widget>();
        mTitleRow->name = "title row";
        MakeRowLabel(mTitleRow, "Title");
        mTitleBox = o2UI.CreateWidget<EditBox>("singleline");
        mTitleBox->name = "title";
        *mTitleBox->layout = WidgetLayout::BothStretch(labelWidth + 8, 2, 8, 2);
        mTitleBox->onChangeCompleted = [this](const WString& text)
        {
            if (!mUpdatingDetails)
                SetPackTitle(mSelectedPack, ((String)text).Trimed(" "));
        };
        mTitleRow->AddChild(mTitleBox);
        mDetails->AddChild(mTitleRow);

        mDepsHead = MakeSectionHead("deps head", "Dependencies and delivery");
        mDetails->AddChild(mDepsHead);

        mNeedsRow = mmake<Widget>();
        mNeedsRow->name = "needs row";
        MakeRowLabel(mNeedsRow, "Needs");
        mNeedsChips = mmake<Widget>();
        mNeedsChips->name = "needs";
        *mNeedsChips->layout = WidgetLayout::BothStretch(labelWidth + 8, 0, 30, 0);
        mNeedsRow->AddChild(mNeedsChips);
        mAddDepButton = o2UI.CreateWidget<Button>("add small");
        mAddDepButton->name = "add dep";
        *mAddDepButton->layout = WidgetLayout::Based(BaseCorner::Right, Vec2F(20, 20), Vec2F(-6, 0));
        mAddDepButton->onClick = [this]() { OnAddDepPressed(); };
        mNeedsRow->AddChild(mAddDepButton);
        mDetails->AddChild(mNeedsRow);

        mNeededByRow = mmake<Widget>();
        mNeededByRow->name = "needed by row";
        MakeRowLabel(mNeededByRow, "Needed by");
        mNeededByChips = mmake<Widget>();
        mNeededByChips->name = "needed by";
        *mNeededByChips->layout = WidgetLayout::BothStretch(labelWidth + 8, 0, 8, 0);
        mNeededByRow->AddChild(mNeededByChips);
        mDetails->AddChild(mNeededByRow);

        mDeliveryRow = mmake<Widget>();
        mDeliveryRow->name = "delivery row";
        MakeRowLabel(mDeliveryRow, "Delivery");
        mBackgroundToggle = o2UI.CreateToggle("Download by itself in the background after the start", "standard");
        mBackgroundToggle->name = "background";
        *mBackgroundToggle->layout = WidgetLayout::BothStretch(labelWidth + 6, 0, 8, 0);
        mBackgroundToggle->onToggleByUser = [this](bool value)
        {
            if (!mUpdatingDetails)
                SetPackBackground(mSelectedPack, value);
        };
        mDeliveryRow->AddChild(mBackgroundToggle);
        mDetails->AddChild(mDeliveryRow);

        mSplitRow = mmake<Widget>();
        mSplitRow->name = "split row";
        MakeRowLabel(mSplitRow, "Split from");
        auto splitText = o2UI.CreateLabel("");
        splitText->name = "split";
        splitText->horAlign = HorAlign::Left;
        splitText->horOverflow = Label::HorOverflow::Dots;
        *splitText->layout = WidgetLayout::BothStretch(labelWidth + 8, 0, 8, 0);
        mSplitRow->AddChild(splitText);
        mDetails->AddChild(mSplitRow);

        mAssetsHead = MakeSectionHead("assets head", "Assets");
        mDetails->AddChild(mAssetsHead);

        mAssetsList = o2UI.CreateWidget<LongList>();
        mAssetsList->name = "assets list";
        mAssetsList->SetViewLayout(Layout::BothStretch());
        mAssetsList->getItemsCountFunc = [this]() { return GetRowsCount(); };
        mAssetsList->getItemsRangeFunc = [this](int start, int end) { return GetRowsRange(start, end); };
        mAssetsList->setupItemFunc = [this](const Ref<Widget>& item, void* object) { SetupRowItem(item, object); };
        mAssetsList->onFocused = [this](int index) { OnAssetFocused(index); };

        auto rowSample = mmake<Widget>();
        rowSample->layout->minHeight = rowHeight;
        rowSample->AddLayer("mark", mmake<Sprite>(palette.accent), Layout::VerStretch(HorAlign::Left, 2, 2, 3, 1));
        rowSample->AddLayer("icon", mmake<VectorSprite>("ui/UI4_big_file_icon.svg"),
                            Layout::Based(BaseCorner::Left, Vec2F(16, 16), Vec2F(8, 0)));
        rowSample->AddLayer("caption", MakeText("asset", HorAlign::Left), Layout::BothStretch(28, 0, sizeWidth + 8, 0));
        rowSample->AddLayer("note", MakeText("", HorAlign::Right), Layout::VerStretch(HorAlign::Right, 0, 0, sizeWidth*1.5f, 8));
        mAssetsList->SetItemSample(rowSample);
        mDetails->AddChild(mAssetsList);

        LayoutDetails(true, false);
    }

    void PacksWindow::InitializeBottomBar()
    {
        auto downPanel = mmake<Widget>();
        downPanel->name = "down panel";
        downPanel->AddLayer("back", mmake<VectorSprite>("ui/UI4_small_panel_down_back.svg"), Layout::BothStretch(-4, -5, -4, -5));
        *downPanel->layout = WidgetLayout::HorStretch(VerAlign::Bottom, 0, 0, barHeight, 0);

        mSelectionLabel = o2UI.CreateLabel("");
        mSelectionLabel->name = "selection";
        mSelectionLabel->horAlign = HorAlign::Left;
        mSelectionLabel->horOverflow = Label::HorOverflow::Dots;
        mSelectionLabel->color = Dimmed(0.7f);
        *mSelectionLabel->layout = WidgetLayout::Based(BaseCorner::Left, Vec2F(126, 20), Vec2F(6, 0));
        downPanel->AddChild(mSelectionLabel);

        auto addAction = [&](const String& name, const String& caption, const String& icon, float left, float width,
                             const Function<void()>& onClick)
        {
            auto button = o2UI.CreateWidget<Button>("packs down action");
            button->name = name;
            button->caption = caption;
            button->icon = mmake<VectorSprite>(icon);
            *button->layout = WidgetLayout::Based(BaseCorner::Left, Vec2F(width, 20), Vec2F(left, 0));
            button->onClick = onClick;
            downPanel->AddChild(button);
            return button;
        };

        mAssignButton = addAction("assign", "Put into pack", "ui/UI4_pack_icon.svg", 134, 168, [this]() {
            MarkSelection(mSelectedPack.IsEmpty() ? AssetsPacks::buildPack : mSelectedPack);
        });
        addAction("keep", "Keep in build", "ui/UI4_pack_build_icon.svg", 301, 108, [this]() { MarkSelection(AssetsPacks::buildPack); });
        addAction("inherit", "Inherit", "ui/UI4_folder_icon.svg", 408, 74, [this]() { MarkSelection(String()); });

        mWarningsButton = o2UI.CreateWidget<Button>("packs warnings");
        mWarningsButton->name = "warnings";
        *mWarningsButton->layout = WidgetLayout::Based(BaseCorner::Right, Vec2F(46, 20), Vec2F(-2, 0));
        mWarningsButton->onClick = [this]() { OnWarningsPressed(); };
        downPanel->AddChild(mWarningsButton);

        mStatusLabel = o2UI.CreateLabel("");
        mStatusLabel->name = "status";
        mStatusLabel->horAlign = HorAlign::Left;
        mStatusLabel->horOverflow = Label::HorOverflow::Dots;
        *mStatusLabel->layout = WidgetLayout::BothStretch(490, 0, 52, 0);
        downPanel->AddChild(mStatusLabel);

        mWindow->AddChild(downPanel);
    }

    void PacksWindow::Update(float dt)
    {
        if (!IsVisible())
            return;

        if (mDirty || mMarksVersion != SetAssetsPackAction::GetVersion() ||
            mSettingsVersion != SetPacksSettingsAction::GetVersion())
        {
            Refresh();
        }

        UpdateSelectionLabel();
    }

    void PacksWindow::OnOpened()
    {
        mDirty = true;
    }

    void PacksWindow::OnAssetsRebuilt(const Vector<UID>& changedAssets)
    {
        mDirty = true;
    }

    void PacksWindow::Refresh()
    {
        PushEditorScopeOnStack scope;

        mModel.Refresh(o2Assets.GetAssetsTree(), o2Assets.GetBuiltAssetsPath(),
                       AssetsPacks::GetPacksIndexPath(::GetBuiltAssetsTreePath()),
                       PacksConfig::LoadFrom(::GetProjectSettingPath()));

        mMarksVersion = SetAssetsPackAction::GetVersion();
        mSettingsVersion = SetPacksSettingsAction::GetVersion();
        mDirty = false;

        if (!mModel.FindPack(mSelectedPack))
            mSelectedPack = String();

        UpdateListItems();
        mPacksList->OnItemsUpdated(true);

        int warnings = mModel.GetWarnings().Count();
        mWarningsButton->caption = (String)warnings;
        mWarningsButton->enabled = warnings > 0;

        UpdateDetails();
    }

    void PacksWindow::UpdateListItems()
    {
        mListItems.Clear();

        auto& packs = mModel.GetPacks();
        String group = "-";
        for (int i = 0; i < packs.Count(); i++)
        {
            auto& pack = packs[i];
            String packGroup = pack.name.IsEmpty() ? String("Game package") :
                pack.split.IsEmpty() ? String("Packs") : "Split " + pack.split + " · " + pack.splitArray;

            if (packGroup != group)
            {
                group = packGroup;
                mListItems.Add({ group, -1 });
            }

            mListItems.Add({ String(), i });
        }
    }

    void PacksWindow::SelectPack(const String& name)
    {
        mSelectedPack = mModel.FindPack(name) ? name : String();
        UpdateDetails();
    }

    const String& PacksWindow::GetSelectedPack() const
    {
        return mSelectedPack;
    }

    void PacksWindow::SetFilter(const WString& filter)
    {
        mFilter = filter;
        if (mFilterBox->GetText() != filter)
            mFilterBox->SetText(filter);

        UpdateRows();
    }

    void PacksWindow::SetView(PacksModel::RowsView view)
    {
        mView = view;
        mViewToggle->SetValue(view == PacksModel::RowsView::List);
        UpdateRows();
    }

    void PacksWindow::SetSort(PacksModel::RowsSort sort)
    {
        mSort = sort;
        mSortToggle->SetValue(sort == PacksModel::RowsSort::Size);
        UpdateRows();
    }

    const PacksModel& PacksWindow::GetModel() const
    {
        return mModel;
    }

    const Vector<PacksWindow::ListItem>& PacksWindow::GetListItems() const
    {
        return mListItems;
    }

    const Vector<PacksModel::Row>& PacksWindow::GetRows() const
    {
        return mRows;
    }

    void PacksWindow::UpdateDetails()
    {
        PushEditorScopeOnStack scope;

        int index = mListItems.IndexOf([&](const ListItem& x) {
            return x.pack >= 0 && mModel.GetPacks()[x.pack].name == mSelectedPack;
        });
        if (index >= 0 && mPacksList->GetSelectedItemPosition() != index)
            mPacksList->SelectItemAt(index);

        auto pack = mModel.FindPack(mSelectedPack);
        if (!pack)
            return;

        mUpdatingDetails = true;

        bool build = pack->name.IsEmpty();
        bool split = !pack->split.IsEmpty();
        LayoutDetails(build, split);

        mHead->GetLayer("icon")->SetImage(PackIcon(*pack));
        mHead->GetLayerDrawable<Text>("name")->text = PacksModel::GetUnitCaption(pack->name);

        String kind;
        if (build)
            kind = "In the game's package · " + Counted(pack->assets, "asset");
        else if (split)
            kind = "Part of " + pack->split + " · items " + (String)pack->from + "-" + (String)pack->to;
        else
            kind = (pack->background ? String("Comes by itself after the start") : String("Comes when the game asks")) +
                " · " + Counted(pack->assets, "asset");

        mHead->GetLayerDrawable<Text>("kind")->text = kind;
        mHead->GetLayerDrawable<Text>("size")->text = BuiltSize(*pack);
        mHead->GetLayerDrawable<Text>("sizeNote")->text = "built in " + Counted(pack->builtFiles, "file") + " · source " +
            TextureView::FormatBytes(pack->sourceSize);

        mTitleBox->SetText(pack->title);
        mBackgroundToggle->SetValue(pack->background);

        FillChips(mNeedsChips, pack->deps, pack->ownDeps, "Nothing: ready once downloaded");
        FillChips(mNeededByChips, pack->neededBy, {}, "No pack needs it");

        if (auto splitLabel = mSplitRow->FindChildByTypeAndName<Label>("split"))
        {
            splitLabel->text = pack->split + " · " + pack->splitArray + ", items " + (String)pack->from + "-" +
                (String)pack->to + ", " + Counted(pack->claims, "asset") + " taken by them";
        }

        mRenameButton->interactable = !build && !split;
        mRemoveButton->interactable = !build && !split;
        mAssignButton->caption = "Put into " + pack->name;
        mAssignButton->enabled = !build;

        mUpdatingDetails = false;

        UpdateRows();
    }

    void PacksWindow::LayoutDetails(bool build, bool split)
    {
        float top = 0;
        auto place = [&](const Ref<Widget>& widget, bool show, float height, float gap = 0)
        {
            widget->enabled = show;
            if (!show)
                return;

            top += gap;
            *widget->layout = WidgetLayout::HorStretch(VerAlign::Top, 0, 0, height, top);
            top += height;
        };

        place(mHead, true, headHeight);
        place(mTitleRow, !build, detailRowHeight, 4);
        place(mDepsHead, !build, sectionHeadHeight, 6);
        place(mNeedsRow, !build, detailRowHeight, 4);
        place(mNeededByRow, !build, detailRowHeight);
        place(mDeliveryRow, !build, detailRowHeight);
        place(mSplitRow, !build && split, detailRowHeight);
        place(mAssetsHead, true, sectionHeadHeight, 6);

        *mAssetsList->layout = WidgetLayout::BothStretch(0, 0, 0, top + 2);
    }

    void PacksWindow::FillChips(const Ref<Widget>& chips, const Vector<String>& packs, const Vector<String>& own,
                                const String& empty)
    {
        auto old = chips->GetChildWidgets();
        for (auto& child : old)
            child->SetParent(nullptr);

        if (packs.IsEmpty())
        {
            auto label = o2UI.CreateLabel(empty);
            label->horAlign = HorAlign::Left;
            label->color = Dimmed(0.45f);
            *label->layout = WidgetLayout::BothStretch();
            chips->AddChild(label);
            return;
        }

        // Neighbouring parts of one split are one chip: the first and the last of them
        struct Chip { String caption; String target; bool removable = false; };
        Vector<Chip> items;
        for (int i = 0; i < packs.Count(); i++)
        {
            auto pack = mModel.FindPack(packs[i]);
            int last = i;
            while (pack && !pack->split.IsEmpty() && last + 1 < packs.Count())
            {
                auto next = mModel.FindPack(packs[last + 1]);
                if (!next || next->split != pack->split || next->splitArray != pack->splitArray)
                    break;

                last++;
            }

            if (last > i)
                items.Add({ packs[i] + " … " + packs[last] + " (" + (String)(last - i + 1) + ")", packs[i], false });
            else
                items.Add({ packs[i], packs[i], own.Contains(packs[i]) });

            i = last;
        }

        auto font = MakeText("", HorAlign::Left)->GetFont();
        float available = Math::Max(mDetails->layout->width - labelWidth - 50.0f, 160.0f);
        float x = 0;
        for (int i = 0; i < items.Count(); i++)
        {
            auto& item = items[i];
            float width = Text::GetTextSize(item.caption, font, 11, Vec2F(), HorAlign::Left, VerAlign::Top, false).x + 30.0f;
            if (item.removable)
                width += 16.0f;

            if (x + width > available && i > 0)
            {
                auto more = o2UI.CreateLabel("+" + (String)(items.Count() - i) + " more");
                more->horAlign = HorAlign::Left;
                more->color = Dimmed(0.55f);
                *more->layout = WidgetLayout::Based(BaseCorner::Left, Vec2F(80, 20), Vec2F(x, 0));
                chips->AddChild(more);
                break;
            }

            auto chip = o2UI.CreateWidget<Button>("pack chip");
            chip->name = item.target;
            chip->caption = item.caption;
            if (auto pack = mModel.FindPack(item.target))
                chip->icon = mmake<VectorSprite>(PackIcon(*pack));

            String target = item.target;
            chip->onClick = [this, target]() { SelectPack(target); };
            *chip->layout = WidgetLayout::Based(BaseCorner::Left, Vec2F(width, 18), Vec2F(x, 0));

            if (item.removable)
            {
                if (auto caption = chip->GetLayer("caption"))
                    caption->layout = Layout::BothStretch(21, 0, 21, 0);

                auto remove = o2UI.CreateWidget<Button>("pack chip remove");
                remove->name = "remove";
                *remove->layout = WidgetLayout::Based(BaseCorner::Right, Vec2F(16, 16), Vec2F(-3, 0));
                String pack = mSelectedPack;
                remove->onClick = [this, pack, target]() { RemovePackDep(pack, target); };
                chip->AddChild(remove);
            }

            chips->AddChild(chip);
            x += width + 6.0f;
        }
    }

    void PacksWindow::UpdateRows()
    {
        PushEditorScopeOnStack scope;

        mRows = mModel.GetRows(mSelectedPack, (String)mFilter, mView, mSort);

        if (auto pack = mModel.FindPack(mSelectedPack))
        {
            String marks = mSelectedPack.IsEmpty() ? (String)pack->marks + " kept by mark" : (String)pack->marks + " marked";
            String caption = "Assets · " + Counted(pack->assets, "asset") + ", " + marks;
            if (pack->claims > 0)
                caption += ", " + (String)pack->claims + " taken by items";

            mAssetsHead->GetLayerDrawable<Text>("caption")->text = caption;
        }

        mAssetsList->OnItemsUpdated(true);
    }

    void PacksWindow::UpdateSelectionLabel()
    {
        int count = AssetsWindow::IsSingletonInitialzed() ? o2EditorAssets.GetSelectedAssets().Count() : 0;
        if (count == mSelectionCount)
            return;

        mSelectionCount = count;
        mSelectionLabel->text = count == 0 ? String("No assets selected") : Counted(count, "asset") + " selected";
    }

    void PacksWindow::ShowStatus(const WString& text, bool error /*= false*/)
    {
        mStatusLabel->text = text;
        mStatusLabel->color = error ? EditorTheme::Get().error : EditorTheme::Get().text;
    }

    WString PacksWindow::GetStatus() const
    {
        return mStatusLabel->GetText();
    }

    Vector<String> PacksWindow::GetAssetsSelection()
    {
        Vector<String> res;
        if (AssetsWindow::IsSingletonInitialzed())
        {
            for (auto& info : o2EditorAssets.GetSelectedAssets())
                res.Add(info->path);
        }

        return res;
    }

    void PacksWindow::ApplyMarks(const Ref<SetAssetsPackAction>& action)
    {
        ApplyAction(action);
    }

    void PacksWindow::ApplyAction(const Ref<IAction>& action)
    {
        if (!action)
            return;

        action->Redo();

        if (SceneWindow::IsSingletonInitialzed())
            o2EditorSceneWindow.DoneAction(action);
    }

    void PacksWindow::CreatePack(const String& name)
    {
        String error = PacksModel::CheckPackName(name, mModel.GetPackNames());
        if (!error.IsEmpty())
        {
            ShowStatus(error, true);
            return;
        }

        auto paths = GetAssetsSelection();
        if (auto action = PacksModel::MakeAssign(o2Assets.GetAssetsTree(), paths, name))
        {
            ApplyAction(action);
            ShowStatus("Pack " + name + " made of " + (String)action->changes.Count() + " selected assets");
        }
        else
        {
            mModel.AddEmptyPack(name);
            ShowStatus("Pack " + name + " made; select assets in the Assets window and press Put into " + name);
        }

        mSelectedPack = name;
        Refresh();
    }

    void PacksWindow::RenamePack(const String& from, const String& to)
    {
        if (from == to)
            return;

        String error = PacksModel::CheckPackName(to, mModel.GetPackNames());
        if (!error.IsEmpty())
        {
            ShowStatus(error, true);
            return;
        }

        if (auto action = PacksModel::MakeRenamePack(o2Assets.GetAssetsTree(), mModel.GetConfig(), from, to))
        {
            ApplyAction(action);
            ShowStatus("Pack " + from + " renamed to " + to);
        }
        else
        {
            mModel.RenameEmptyPack(from, to);
            ShowStatus("Pack " + from + " renamed to " + to);
        }

        mSelectedPack = to;
        Refresh();
    }

    void PacksWindow::RemovePack(const String& name)
    {
        ApplyAction(PacksModel::MakeRemovePack(o2Assets.GetAssetsTree(), mModel.GetConfig(), name));
        ShowStatus("Pack " + name + " removed, its assets inherit their packs again");

        mModel.RemoveEmptyPack(name);
        mSelectedPack = String();
        Refresh();
    }

    void PacksWindow::MarkSelection(const String& mark)
    {
        auto paths = GetAssetsSelection();
        if (paths.IsEmpty())
        {
            ShowStatus("Select assets in the Assets window first", true);
            return;
        }

        auto action = PacksModel::MakeAssign(o2Assets.GetAssetsTree(), paths, mark);
        if (!action)
        {
            ShowStatus("The selected assets are marked so already");
            return;
        }

        ApplyAction(action);
        ShowStatus(action->GetName() + ": " + (String)action->changes.Count() + " assets");
        Refresh();
    }

    void PacksWindow::SetPackTitle(const String& pack, const String& title)
    {
        auto info = mModel.FindPack(pack);
        if (!info || pack.IsEmpty() || info->title == title)
            return;

        ApplyAction(PacksModel::MakeSetTitle(mModel.GetConfig(), pack, title));
        ShowStatus("Title of " + pack + " set");
        Refresh();
    }

    void PacksWindow::SetPackBackground(const String& pack, bool background)
    {
        if (pack.IsEmpty())
            return;

        if (auto action = PacksModel::MakeSetBackground(mModel.GetConfig(), pack, background))
        {
            ApplyAction(action);
            ShowStatus(action->GetName());
        }

        Refresh();
    }

    void PacksWindow::AddPackDep(const String& pack, const String& dep)
    {
        String error = mModel.CheckDep(pack, dep);
        if (!error.IsEmpty())
        {
            ShowStatus(error, true);
            return;
        }

        if (auto action = PacksModel::MakeAddDep(mModel.GetConfig(), pack, dep))
        {
            ApplyAction(action);
            ShowStatus(action->GetName() + ": the game downloads it first");
        }

        Refresh();
    }

    void PacksWindow::RemovePackDep(const String& pack, const String& dep)
    {
        if (auto action = PacksModel::MakeRemoveDep(mModel.GetConfig(), pack, dep))
        {
            ApplyAction(action);
            ShowStatus(action->GetName());
        }
        else
            ShowStatus(pack + " needs " + dep + " by its split rule, change it in the project settings", true);

        Refresh();
    }

    void PacksWindow::OnNewPackPressed()
    {
        NameEditDlg::Show("", [this](const String& name) { CreatePack(name.Trimed(" ")); });
    }

    void PacksWindow::OnRenamePressed()
    {
        auto pack = mModel.FindPack(mSelectedPack);
        if (!pack || mSelectedPack.IsEmpty() || !pack->split.IsEmpty())
        {
            ShowStatus("Select a pack of marks to rename", true);
            return;
        }

        String from = mSelectedPack;
        NameEditDlg::Show(from, [this, from](const String& name) { RenamePack(from, name.Trimed(" ")); });
    }

    void PacksWindow::OnRemovePressed()
    {
        auto pack = mModel.FindPack(mSelectedPack);
        if (!pack || mSelectedPack.IsEmpty() || !pack->split.IsEmpty())
        {
            ShowStatus("Select a pack of marks to remove", true);
            return;
        }

        String name = mSelectedPack;
        YesNoCancelDlg::ShowYesNo("Remove pack " + name + "? Its " + (String)pack->marks + " marks go back to inherit, " +
                                  "the packs needing it stop needing it",
                                  [this, name]() { RemovePack(name); });
    }

    void PacksWindow::OnAddDepPressed()
    {
        mDepsMenu->RemoveAllItems();

        int count = 0;
        for (auto& name : mModel.GetPackNames(false))
        {
            if (!mModel.CheckDep(mSelectedPack, name).IsEmpty())
                continue;

            auto pack = mModel.FindPack(name);
            WString caption = pack && !pack->title.IsEmpty() ? WString(name + "  -  " + pack->title) : WString(name);
            String selected = mSelectedPack;
            mDepsMenu->AddItem(mmake<ContextMenu::Item>(caption, Function<void()>([this, selected, name]() { AddPackDep(selected, name); })));
            count++;
        }

        if (count == 0)
        {
            ShowStatus("No pack to add: the others are needed already or would make a loop");
            return;
        }

        mDepsMenu->Show();
    }

    void PacksWindow::OnWarningsPressed()
    {
        auto& warnings = mModel.GetWarnings();
        if (warnings.IsEmpty())
            return;

        mDepsMenu->RemoveAllItems();
        for (auto& warning : warnings)
            mDepsMenu->AddItem(mmake<ContextMenu::Item>(WString(warning), Function<void()>()));

        mDepsMenu->Show();
        ShowStatus(warnings[0], true);
    }

    void PacksWindow::OnPackFocused(int index)
    {
        if (index < 0 || index >= mListItems.Count())
            return;

        auto& item = mListItems[index];
        if (item.pack < 0)
        {
            UpdateDetails();
            return;
        }

        auto& packs = mModel.GetPacks();
        if (item.pack < packs.Count() && packs[item.pack].name != mSelectedPack)
            SelectPack(packs[item.pack].name);
    }

    void PacksWindow::OnAssetFocused(int index)
    {
        if (index < 0 || index >= mRows.Count() || !AssetsWindow::IsSingletonInitialzed())
            return;

        o2EditorAssets.SelectAsset(mRows[index].path);
    }

    int PacksWindow::GetPacksCount()
    {
        return mListItems.Count();
    }

    Vector<void*> PacksWindow::GetPacksRange(int start, int end)
    {
        Vector<void*> items;
        for (int i = start; i < end && i < mListItems.Count(); i++)
            items.Add((void*)(size_t)(i + 1));

        return items;
    }

    void PacksWindow::SetupPackItem(const Ref<Widget>& item, void* object)
    {
        int index = (int)(size_t)object - 1;
        if (index < 0 || index >= mListItems.Count())
            return;

        auto& listItem = mListItems[index];
        bool head = listItem.pack < 0;
        for (auto& name : { "icon", "name", "sub", "size", "deps", "depsIcon" })
            ShowLayer(item, name, !head);

        ShowLayer(item, "head", head);
        ShowLayer(item, "line", head);

        if (head)
        {
            item->GetLayerDrawable<Text>("head")->text = listItem.head;
            return;
        }

        auto& pack = mModel.GetPacks()[listItem.pack];
        item->GetLayer("icon")->SetImage(PackIcon(pack));
        item->GetLayerDrawable<Text>("name")->text = PacksModel::GetUnitCaption(pack.name);
        item->GetLayerDrawable<Text>("size")->text = BuiltSize(pack);

        String sub = pack.title;
        if (sub.IsEmpty())
            sub = pack.name.IsEmpty() ? "In the game's package · " + Counted(pack.assets, "asset") : Counted(pack.assets, "asset");

        item->GetLayerDrawable<Text>("sub")->text = sub;
        item->GetLayerDrawable<Text>("deps")->text = pack.deps.IsEmpty() ? String() : (String)pack.deps.Count();
        ShowLayer(item, "depsIcon", !pack.deps.IsEmpty());
    }

    int PacksWindow::GetRowsCount()
    {
        return mRows.Count();
    }

    Vector<void*> PacksWindow::GetRowsRange(int start, int end)
    {
        Vector<void*> items;
        for (int i = start; i < end && i < mRows.Count(); i++)
            items.Add((void*)(size_t)(i + 1));

        return items;
    }

    void PacksWindow::SetupRowItem(const Ref<Widget>& item, void* object)
    {
        int index = (int)(size_t)object - 1;
        if (index < 0 || index >= mRows.Count())
            return;

        auto& row = mRows[index];
        float offset = (float)row.depth*indent;

        int slash = row.path.FindLast("/");
        String name = row.depth == 0 || slash < 0 ? row.path : row.path.SubStr(slash + 1);

        auto caption = item->GetLayerDrawable<Text>("caption");
        caption->text = name;
        caption->color = Dimmed(row.kind == PacksModel::RowKind::Exception ? 0.4f :
                                row.kind == PacksModel::RowKind::Inherited ? 0.65f : 1.0f);
        item->GetLayer("caption")->layout = Layout::BothStretch(28 + offset, 0, sizeWidth*1.5f + 8, 0);

        auto iconLayer = item->GetLayer("icon");
        iconLayer->layout = Layout::Based(BaseCorner::Left, Vec2F(16, 16), Vec2F(8 + offset, 0));
        auto icon = iconLayer->SetImage(row.icon);
        if (auto vectorIcon = DynamicCast<VectorSprite>(icon))
            vectorIcon->SetMode(SpriteMode::FixedAspect);
        icon->transparency = row.kind == PacksModel::RowKind::Exception ? 0.4f : 1.0f;

        bool marked = row.kind == PacksModel::RowKind::Marked || row.kind == PacksModel::RowKind::Claimed;
        auto mark = item->GetLayer("mark");
        mark->GetDrawable()->enabled = marked;
        mark->GetDrawable()->transparency = row.kind == PacksModel::RowKind::Claimed ? 0.4f : 1.0f;
        mark->layout = Layout::VerStretch(HorAlign::Left, 2, 2, 3, 1 + offset);

        auto note = item->GetLayerDrawable<Text>("note");
        note->color = Dimmed(0.5f);
        if (row.kind == PacksModel::RowKind::Exception)
            note->text = "in " + PacksModel::GetUnitCaption(row.pack);
        else
            note->text = TextureView::FormatBytes(row.sourceSize);
    }
}
// --- META ---

DECLARE_CLASS(Editor::PacksWindow, Editor__PacksWindow);
// --- END META ---
