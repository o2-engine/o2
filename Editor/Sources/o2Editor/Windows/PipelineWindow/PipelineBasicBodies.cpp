#include "o2Editor/stdafx.h"
#include "PipelineNodeBodyFactories.h"

#include "o2/Assets/Assets.h"
#include "o2/Assets/Types/FolderAsset.h"
#include "o2/Utils/Editor/EditorScope.h"
#include "o2Editor/Windows/AssetsWindow/AssetsWindow.h"
#include "o2/Render/Render.h"
#include "o2/Render/Sprite.h"
#include "o2/Scene/UI/UIManager.h"
#include "o2/Scene/UI/WidgetLayer.h"
#include "o2/Scene/UI/WidgetLayout.h"
#include "o2/Scene/UI/Widgets/Button.h"
#include "o2/Scene/UI/Widgets/DropDown.h"
#include "o2/Scene/UI/Widgets/EditBox.h"
#include "o2/Scene/UI/Widgets/HorizontalLayout.h"
#include "o2/Scene/UI/Widgets/Label.h"
#include "o2/Scene/UI/Widgets/ScrollArea.h"
#include "o2/Scene/UI/Widgets/Toggle.h"
#include "o2/Scene/UI/Widgets/VerticalLayout.h"
#include "o2/Utils/Bitmap/Bitmap.h"
#include "o2/Utils/Bitmap/PngFormat.h"
#include "o2/Utils/Editor/DragHandle.h"
#include "o2/Utils/Editor/FrameHandles.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2/Utils/System/Clipboard.h"
#include "o2Editor/Dialogs/ColorPickerDlg.h"
#include "o2Editor/Dialogs/System/OpenSaveDialog.h"
#include "o2Editor/Pipeline/Nodes/PipelineNodesCommon.h"
#include "o2Editor/Pipeline/PipelineExecutor.h"
#include "o2Editor/Pipeline/PipelineImageOps.h"
#include "o2Editor/Pipeline/PipelineUtils.h"
#include "o2Editor/Pipeline/Providers/ElevenLabsProvider.h"
#include "o2Editor/Pipeline/Providers/GeminiProvider.h"
#include "o2Editor/Pipeline/Providers/VideoProviders.h"
#include "o2Editor/Windows/PipelineWindow/PipelineComposerStage.h"
#include "o2Editor/Windows/PipelineWindow/PipelineEditor.h"
#include "o2Editor/Windows/PipelineWindow/PipelineMediaViews.h"
#include "o2Editor/Windows/PipelineWindow/PipelineNodeWidget.h"
#include "o2Editor/Windows/PipelineWindow/PipelinePaintEditor.h"
#include "o2Editor/Windows/PipelineWindow/PipelineTheme.h"
#include "o2/Assets/Types/FontAsset.h"

namespace Editor
{
    using namespace PipelineControls;

    static const Vector<String> textModelPresets = {
        "gemini-pro-latest", "gemini-flash-latest", "gemini-4-carbon", "gemini-4-neon", "gemini-4-hydrogen",
        "gemini-3.8-flash", "gemini-3.5-flash-lite", "gemini-3.1-pro-preview", "gemini-3.1-flash-lite",
        "gpt-5.5", "gpt-5.4", "gpt-5.4-mini", "gpt-5.4-nano", "gpt-4.1",
        "openai/gpt-5.5", "openai/gpt-5.4-mini", "anthropic/claude-sonnet-5.5", "anthropic/claude-opus-5.5", "x-ai/grok-4.7",
        "google/gemini-3.5-flash", "deepseek/deepseek-v4-pro", "meta-llama/llama-4-maverick", "mistralai/mistral-large-2512",
        "qwen/qwen3.7-plus"
    };

    const Vector<String>& PipelineTextModelPresets()
    {
        return textModelPresets;
    }

    static const Vector<String> videoModelPresets = {
        "gemini-omni-1.2-flash", "kling-v2-1-master", "kling-v2-1", "kling-v2-master", "kling-v1-6"
    };

    class FinishBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        PipelinePortType kind = PipelinePortType::Image;

        void Build() override
        {
            auto& theme = PipelineTheme::Get();
            mExtension = kind == PipelinePortType::Image ? "png" : kind == PipelinePortType::Text ? "txt" : kind == PipelinePortType::Video ? "mp4" : "mp3";
            String assetPath = PipelineNodeRegistry::GetFinishAssetPath(*mNode);
            WeakRef<FinishBody> weakThis(this);

            // AssetsLine's finish card: result, the file field, the accent button, and for images the resize row with Crop;
            // o2 writes into the project, so the field is the path inside Assets and the button saves there
            if (kind == PipelinePortType::Image)
            {
                AddFlexible(MakeCropEditor("nothing connected - link a source to save it"), resultHeight);
                MarkContent(mCropEditor);
            }
            else if (kind == PipelinePortType::Text)
                AddResultText("nothing connected - link a source to save it");
            else if (kind == PipelinePortType::Audio)
                AddResultAudio("nothing connected - link a source to save it");
            else
                AddResultVideo("nothing connected - link a source to save it");

            auto pathBox = mmake<Widget>();
            pathBox->name = "path";
            mPathEdit = MakeEditBox(PathOf(assetPath), false, "output");
            mPathEdit->name = "path field";
            *mPathEdit->layout = WidgetLayout::BothStretch(0, 0, 0, 0);
            mPathEdit->onChangeCompleted = [weakThis](const WString&) { if (auto self = weakThis.Lock()) self->OnPathEdited(); };
            pathBox->AddChild(mPathEdit);
            auto ext = MakeLabel("." + mExtension, true);
            ext->name = "extension";
            ext->horAlign = HorAlign::Right;
            StyleLabel(ext, bodyFont, 400, theme.fg3);
            *ext->layout = WidgetLayout(Vec2F(1, 0), Vec2F(1, 1), Vec2F(-90, 0), Vec2F(-30, 0));
            pathBox->AddChild(ext);
            auto browse = MakeIconButton("ui/pipeline/btn_import.svg", theme.fgDim, Color4(0, 0, 0, 0));
            browse->name = "browse";
            *browse->layout = WidgetLayout(Vec2F(1, 0.5f), Vec2F(1, 0.5f), Vec2F(-26, -10), Vec2F(-6, 10));
            browse->onClick = [weakThis]() { if (auto self = weakThis.Lock()) self->ShowFolderMenu(); };
            pathBox->AddChild(browse);
            AddRow(pathBox, FieldHeight("", "output"));

            auto row = mmake<HorizontalLayout>();
            row->spacing = 6; row->expandWidth = true; row->expandHeight = true; row->baseCorner = BaseCorner::Left;
            mSaveButton = MakePrimaryButton("Save to Assets");
            mSaveButton->name = "save";
            mSaveButton->onClick = [weakThis]()
            {
                if (auto self = weakThis.Lock())
                    if (auto editor = self->mEditor.Lock()) editor->RunNode(self->mNode->id, false);
            };
            row->AddChild(mSaveButton);
            if (kind == PipelinePortType::Text)
            {
                auto copy = MakeButton("Copy");
                copy->name = "copy";
                copy->onClick = [weakThis]()
                {
                    if (auto self = weakThis.Lock())
                    {
                        auto value = self->GetOutput();
                        if (value.IsText()) Clipboard::SetText(value.data);
                    }
                };
                row->AddChild(copy);
            }
            mShowButton = MakeIconButton("ui/pipeline/btn_locate.svg", theme.fgDim, Color4(0, 0, 0, 0));
            mShowButton->name = "show in assets";
            AddBorderLayer(*mShowButton, "border", theme.line, fieldRadius, 1.0f, Layout::BothStretch(), -1.0f);
            mShowButton->layout->minWidth = actionsHeight;
            mShowButton->layout->maxWidth = actionsHeight;
            mShowButton->onClick = [weakThis]() { if (auto self = weakThis.Lock()) self->ShowInAssets(); };
            row->AddChild(mShowButton);
            AddRow(row, actionsHeight);

            if (kind == PipelinePortType::Image)
            {
                // .resize-row: the Resize switch, W x H in mono fields with the aspect lock between, Crop at the right
                auto resizeRow = mmake<HorizontalLayout>();
                resizeRow->spacing = 6; resizeRow->expandWidth = true; resizeRow->expandHeight = true; resizeRow->baseCorner = BaseCorner::Left;
                mResizeToggle = MakeCheckbox("Resize", GetBool("resize", false));
                mResizeToggle->name = "resize";
                float toggleWidth = switchWidth + rowGap + Math::Ceil(TextWidth("Resize", bodyFont));
                mResizeToggle->layout->minWidth = toggleWidth; mResizeToggle->layout->maxWidth = toggleWidth;
                mResizeToggle->onToggleByUser = [weakThis](bool value) { if (auto self = weakThis.Lock()) self->OnResizeToggled(value); };
                resizeRow->AddChild(mResizeToggle);

                auto sizeField = [&](const String& name)
                {
                    auto edit = MakeEditBox("", false, "");
                    edit->name = name;
                    edit->SetFilterInteger();
                    if (auto text = edit->GetTextDrawable())
                    {
                        text->SetFontAsset(AssetRef<FontAsset>(PipelineTheme::MonoFont()));
                        text->height = PipelineTheme::Size(monoFont);
                    }
                    edit->SetViewLayout(Layout::BothStretch(6, 0, 6, 0));
                    edit->layout->minWidth = 32.55f; edit->layout->maxWidth = 32.55f;
                    return edit;
                };
                mResizeW = sizeField("resize width");
                mResizeW->onChangeCompleted = [weakThis](const WString& t) { if (auto self = weakThis.Lock()) self->OnResizeEdited(true, atoi(((String)t).Data())); };
                resizeRow->AddChild(mResizeW);

                mLockButton = MakeIconButton("ui/pipeline/btn_link.svg", theme.accent, Color4(0, 0, 0, 0));
                mLockButton->name = "lock aspect";
                AddBorderLayer(*mLockButton, "border", PipelineTheme::Alpha(theme.accent, 0.5f), 6.0f, 1.0f, Layout::BothStretch(), -1.0f);
                mLockButton->layout->minWidth = 22; mLockButton->layout->maxWidth = 22;
                mLockButton->onClick = [weakThis]()
                {
                    if (auto self = weakThis.Lock())
                    {
                        self->SetBool("lockAspect", !self->GetBool("lockAspect", true), true);
                        self->UpdateResizeFields();
                    }
                };
                resizeRow->AddChild(mLockButton);

                mResizeH = sizeField("resize height");
                mResizeH->onChangeCompleted = [weakThis](const WString& t) { if (auto self = weakThis.Lock()) self->OnResizeEdited(false, atoi(((String)t).Data())); };
                resizeRow->AddChild(mResizeH);

                resizeRow->AddChild(mmake<Widget>());
                float width = 0.0f;
                auto crop = MakePictureSwitches(false, width);
                crop->layout->minWidth = width; crop->layout->maxWidth = width;
                resizeRow->AddChild(crop);
                AddRow(resizeRow, smallButtonHeight);
            }

            OnOutputChanged();
        }

        void OnOutputChanged() override
        {
            PipelineNodeBody::OnOutputChanged();
            UpdateAssetInfo();
        }

        bool SaveToAssets() override
        {
            auto editor = mEditor.Lock();
            if (!editor || !GetInput("in").IsValid())
                return false;

            editor->SaveFinishOutput(mNode->id);
            return true;
        }

        void OnConfigChanged() override
        {
            String assetPath = PipelineNodeRegistry::GetFinishAssetPath(*mNode);
            if (mPathEdit) mPathEdit->SetText(PathOf(assetPath));
            if (mResizeToggle) mResizeToggle->SetValue(GetBool("resize", false));
            UpdateAssetInfo();
        }

    private:
        Ref<Toggle>  mResizeToggle; // Rescales the saved image
        Ref<EditBox> mResizeW;      // Target width; the size it has while resizing is off
        Ref<EditBox> mResizeH;      // Target height; the size it has while resizing is off
        Ref<Button>  mLockButton;   // Keeps the aspect ratio while editing one side

        // Size of what reaches the node, after its crop; zero while nothing is connected
        Vec2I GetSourceSize() const
        {
            if (!mCropEditor || !mCropEditor->HasImage())
                return Vec2I();

            Vec2I size = mCropEditor->GetImageSize();
            PipelineImageOps::CropRect crop;
            if (GetBool("cropEnabled", false) && ReadNodeCrop(*mNode, "crop", crop))
                size = Vec2I(Math::Max(1, (int)Math::Round(size.x*crop.w)), Math::Max(1, (int)Math::Round(size.y*crop.h)));

            return size;
        }

        void OnResizeToggled(bool on)
        {
            // Turned on, the fields start from the size the image has
            Vec2I size = GetSourceSize();
            if (on && GetNumber("resizeW", 0) <= 0 && size.x > 0)
                mNode->SetConfigNumber("resizeW", (float)size.x);
            if (on && GetNumber("resizeH", 0) <= 0 && size.y > 0)
                mNode->SetConfigNumber("resizeH", (float)size.y);

            SetBool("resize", on, true);
            UpdateAssetInfo();
        }

        void OnResizeEdited(bool width, int value)
        {
            // Typing a size while resizing is off asks for it
            if (!GetBool("resize", false))
            {
                mNode->SetConfigBool("resize", true);
                mResizeToggle->SetValue(true);
            }

            value = Math::Max(value, 1);
            Vec2I size = GetSourceSize();
            bool lock = GetBool("lockAspect", true) && size.x > 0 && size.y > 0;
            if (width)
            {
                mNode->SetConfigNumber("resizeW", (float)value);
                if (lock)
                    mNode->SetConfigNumber("resizeH", (float)Math::Max(1, (int)Math::Round(value*(float)size.y/size.x)));
                SetNumber("resizeW", (float)value, true);
            }
            else
            {
                mNode->SetConfigNumber("resizeH", (float)value);
                if (lock)
                    mNode->SetConfigNumber("resizeW", (float)Math::Max(1, (int)Math::Round(value*(float)size.x/size.y)));
                SetNumber("resizeH", (float)value, true);
            }

            UpdateAssetInfo();
        }

        void UpdateResizeFields()
        {
            if (!mResizeW)
                return;

            // Resizing off, the fields show the size the image is saved with
            bool on = GetBool("resize", false);
            Vec2I size = GetSourceSize();
            auto show = [&](const Ref<EditBox>& edit, float configured, int natural)
            {
                int value = on && configured > 0 ? (int)configured : natural;
                if (!edit->IsFocused())
                    edit->SetText(value > 0 ? (String)value : String());
                edit->transparency = on ? 1.0f : 0.55f;
            };
            show(mResizeW, GetNumber("resizeW", 0), size.x);
            show(mResizeH, GetNumber("resizeH", 0), size.y);

            bool lock = GetBool("lockAspect", true);
            mLockButton->interactable = on;
            mLockButton->transparency = !on ? 0.3f : lock ? 1.0f : 0.5f;
        }

        String       mExtension;  // File extension of the result kind
        Ref<EditBox> mPathEdit;   // Folder and name inside Assets, without the extension
        Ref<Button>  mSaveButton; // Saves into the project; its caption tells whether the file is there and its size
        Ref<Button>  mShowButton; // Reveals the saved asset in the assets window

        static String PathOf(const String& assetPath)
        {
            String folder = FolderOf(assetPath), name = NameOf(assetPath);
            return folder.IsEmpty() ? name : folder + "/" + name;
        }

        static String FolderOf(const String& assetPath)
        {
            String path = assetPath;
            path.ReplaceAll("\\", "/");
            int slash = path.FindLast("/");
            return slash < 0 ? String() : path.SubStr(0, slash);
        }

        static String NameOf(const String& assetPath)
        {
            String path = assetPath;
            path.ReplaceAll("\\", "/");
            int slash = path.FindLast("/");
            String name = slash < 0 ? path : path.SubStr(slash + 1);
            int dot = name.FindLast(".");
            return dot > 0 ? name.SubStr(0, dot) : name;
        }

        static String Clean(const String& text)
        {
            String value = text.Trimed(" \n\r\t");
            value.ReplaceAll("\\", "/");
            while (value.StartsWith("/"))
                value = value.SubStr(1);
            while (value.EndsWith("/"))
                value = value.SubStr(0, value.Length() - 1);
            return value;
        }

        // Full path of the written file relative to the assets folder
        String GetFullAssetPath() const
        {
            String path = Clean((String)mPathEdit->GetText());
            if (path.EndsWith("." + mExtension))
                path = path.SubStr(0, path.Length() - mExtension.Length() - 1);
            if (path.IsEmpty() || path.EndsWith("/"))
                path += "output";
            return path + "." + mExtension;
        }

        void OnPathEdited()
        {
            String full = GetFullAssetPath();
            SetString("assetPath", full.SubStr(0, full.Length() - mExtension.Length() - 1), true);
            UpdateAssetInfo();
        }

        void UpdateAssetInfo()
        {
            if (!mPathEdit)
                return;

            String full = GetFullAssetPath();
            bool exists = o2FileSystem.IsFileExist(o2Assets.GetAssetsPath() + full);
            mShowButton->interactable = exists;
            mShowButton->transparency = exists ? 1.0f : 0.4f;

            String size;
            if (kind == PipelinePortType::Image)
            {
                if (mCropEditor && mCropEditor->HasImage())
                {
                    Vec2I imageSize = mCropEditor->GetImageSize();
                    size = (String)imageSize.x + " x " + (String)imageSize.y;
                    if (GetBool("resize", false) && GetNumber("resizeW", 0) > 0 && GetNumber("resizeH", 0) > 0)
                        size += " -> " + (String)(int)GetNumber("resizeW", 0) + " x " + (String)(int)GetNumber("resizeH", 0);
                }
            }
            else
            {
                auto value = GetOutput();
                if (!value.IsValid())
                    value = GetInput("in");

                if (value.IsText())
                    size = (String)value.data.Length() + " chars";
                else if (value.IsValid())
                    size = (String)(value.data.Length() / 1024) + " KB";
            }

            UpdateResizeFields();

            String state = exists ? "Saved" : "Save to Assets";
            mSaveButton->caption = exists && !size.IsEmpty() ? state + " · " + size : state;
        }

        void ShowFolderMenu()
        {
            WeakRef<FinishBody> weakThis(this);
            ShowAssetFolderMenu([weakThis](const String& folder)
            {
                if (auto self = weakThis.Lock())
                {
                    String name = NameOf(self->GetFullAssetPath());
                    self->mPathEdit->SetText(folder.IsEmpty() ? name : folder + "/" + name);
                    self->OnPathEdited();
                }
            });
        }

        void ShowInAssets()
        {
            if (!AssetsWindow::IsSingletonInitialzed())
                return;

            String full = GetFullAssetPath();
            if (!o2Assets.IsAssetExist(full))
                return;

            o2EditorAssets.SelectAsset(full);
            o2EditorAssets.ShowAssetIcon(full);
        }

    };

    class SourceTextBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            MarkContent(AddTextArea("text", "Inline text...", 0));
        }
    };

    class SourceImageBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            bool has = !GetString("uploadId").IsEmpty() || !GetString("assetPath").IsEmpty();
            AddResultImage("no image - choose png / jpg / bmp");
            String name = GetString("name");
            if (!GetString("assetPath").IsEmpty())
                AddMutedLine("asset: " + GetString("assetPath"));
            else if (!name.IsEmpty())
                AddMutedLine(name);
            AddFilePicker(has ? "Replace image..." : "Choose image...", { "png", "jpg", "jpeg", "bmp" }, true);
            OnOutputChanged();
        }

        void OnOutputChanged() override
        {
            // The source shows the chosen file even before the first run: the editor gives it its value from the config
            if (mImageView)
            {
                mImageView->SetBitmap(GetOutputBitmap());
                mImageView->SetLoading(PicturePending(GetOutput()));
            }
        }
    };

    class SourceAudioBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            bool has = !GetString("uploadId").IsEmpty() || !GetString("assetPath").IsEmpty();
            AddResultAudio("no audio - choose mp3 / wav / ogg");
            String name = GetString("name");
            if (!GetString("assetPath").IsEmpty())
                AddMutedLine("asset: " + GetString("assetPath"));
            else if (!name.IsEmpty())
                AddMutedLine(name);
            AddFilePicker(has ? "Replace audio..." : "Choose audio...", { "mp3", "wav", "ogg", "flac" }, false);
            OnOutputChanged();
        }

        void OnOutputChanged() override
        {
            PipelineValue value = GetOutput();
            if (!value.IsAudio())
            {
                String path = !GetString("assetPath").IsEmpty() ? o2Assets.GetAssetsPath() + GetString("assetPath") : PipelineUtils::GetUploadPath(GetString("uploadId"));
                if (!path.IsEmpty() && o2FileSystem.IsFileExist(path))
                {
                    String ext = o2FileSystem.GetFileExtension(path);
                    value = PipelineValue::Bytes(PipelinePortType::Audio, PipelineUtils::ReadFileBytes(path), PipelineUtils::MimeForExtension(ext));
                }
            }
            if (mAudioView)
                mAudioView->SetAudio(value, GetString("name", "audio"));
        }
    };

    class TextComposeBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultText("connect a template - add variables on the inputs (+) and reference them as {name}");
            OnOutputChanged();
        }
    };

    class TextConcatBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultText("no result - connect the texts to join on the inputs (+)");
            if (BeginParams({ "Separate parts by an empty line" }))
                AddCheckbox("Separate parts by an empty line", "newlineSeparator", false);
            EndParams();
            OnOutputChanged();
        }
    };

    class AiTextBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultText("no result - press play to compute the branch");
            if (BeginParams({ "Model", "System prompt" }))
            {
                AddModelRow(textModelPresets, GeminiProvider::defaultTextModel, PipelineModelKind::Text);
                AddTextArea("systemPrompt", "System prompt (optional)", 46);
            }
            EndParams();
            OnOutputChanged();
        }
    };

    class TextEditBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultText("no result - connect the text and describe the edit");
            AddPrimaryField("instruction", "Describe the edit to apply - everything else stays unchanged");
            if (BeginParams({ "Model" }))
                AddModelRow(textModelPresets, GeminiProvider::defaultTextModel, PipelineModelKind::Text);
            EndParams();
            OnOutputChanged();
        }
    };

    class PromptGenBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            // Each target shows the icon of the node it writes for
            static const Vector<PipelineOption> targets = {
                { "image", "Image prompt", "Detailed English prompt - subject, style, light, composition", PipelineNodeWidget::IconForType("nanoBananaGen") },
                { "video", "Video prompt", "Scene plus action and camera work over the clip", PipelineNodeWidget::IconForType("videoGen") },
                { "text", "Text prompt", "Self-contained instruction for a text model", PipelineNodeWidget::IconForType("aiText") },
                { "sfx", "Sound effect prompt", "Short and concrete (10-60 words) - ElevenLabs caps the prompt at 450 characters",
                  PipelineNodeWidget::IconForType("sfxGen") },
                { "music", "Music prompt", "Genre, instruments, BPM, key, mood - for Lyria", PipelineNodeWidget::IconForType("musicGen") },
                { "speech", "Spoken line", "The actual line of dialogue, in the character's language", PipelineNodeWidget::IconForType("ttsSpeech") }
            };

            AddResultText("no result - press play to compute the branch");

            if (BeginParams({ "Model", "Target", "Max chars", "System prompt" }))
            {
                AddModelRow(textModelPresets, GeminiProvider::defaultTextModel, PipelineModelKind::Text);

                String current = GetString("target", "image");
                auto option = targets.FindOrDefault([&](const PipelineOption& t) { return t.value == current; });
                if (option.value.IsEmpty())
                    option = targets[0];

                auto field = MakeOptionField();
                field->name = "target";
                SetOptionFieldValue(field, option);
                WeakRef<PipelineNodeBody> weakThis(this);
                WeakRef<Button> weakField(field);
                field->onClick = [weakThis, weakField]()
                {
                    auto self = weakThis.Lock();
                    auto fieldRef = weakField.Lock();
                    auto editor = self ? self->mEditor.Lock() : nullptr;
                    if (!self || !fieldRef || !editor)
                        return;

                    // A click on the field of the open menu closes it: the press already did, the click must not reopen it
                    if (auto picker = editor->GetOptionPicker())
                    {
                        if (picker->IsOpenFor(fieldRef))
                        {
                            picker->Close();
                            return;
                        }

                        if (picker->ConsumeClosedByField(fieldRef))
                            return;
                    }

                    RectF world = fieldRef->layout->GetWorldRect();
                    Vec2F a = editor->LocalToScreenPoint(Vec2F(world.left, world.bottom));
                    Vec2F b = editor->LocalToScreenPoint(Vec2F(world.right, world.top));
                    PipelineOptionPickerRequest request;
                    request.options = targets;
                    request.current = self->GetString("target", "image");
                    request.anchor = RectF(Math::Min(a.x, b.x), Math::Max(a.y, b.y), Math::Max(a.x, b.x), Math::Min(a.y, b.y));
                    request.field = fieldRef;
                    request.onPick = [weakThis](const String& value)
                    {
                        auto self = weakThis.Lock();
                        if (!self || self->GetString("target", "image") == value)
                            return;

                        self->SetString("target", value, true);
                        self->RebuildBodyKeepingArea();
                    };
                    editor->ShowOptionPicker(request);
                };
                AddRow(MakeRow("Target", field), 22);
                // o2 has no tooltips: the hint of the target stays on view under its field
                AddMutedLine(option.hint, 30);

                int budget = current == "sfx" ? 450 : current == "music" ? 1200 : current == "speech" ? 300 : 0;
                if (budget > 0)
                {
                    auto edit = MakeEditBox(GetString("maxChars", ""), false, (String)budget);
                    edit->SetFilterInteger();
                    edit->onChangeCompleted = [weakThis](const WString& t) { if (auto self = weakThis.Lock()) self->SetString("maxChars", (String)t, true); };
                    AddRow(MakeRow("Max chars", edit), 22);
                }

                AddTextArea("systemPrompt", "System prompt (optional extra instructions)", 46);
            }
            EndParams();
            OnOutputChanged();
        }
    };

    class VideoGenBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultVideo("no result - press play to compute the branch");
            AddPrimaryField("extraPrompt", "Extra prompt (optional style hints)");
            if (BeginParams({ "Model", "Aspect", "Duration", "Solid background colour" }))
            {
                AddModelRow(videoModelPresets, OmniProvider::defaultModel, PipelineModelKind::Video);
                AddSelectRow("Aspect", "aspectRatio", { "16:9", "9:16", "1:1" }, "16:9");
                AddSelectRow("Duration", "duration", { "4", "5", "6", "8", "10", "15" }, "8");
                if (OmniProvider::IsRetiredModel(GetString("model", OmniProvider::defaultModel)))
                    AddMutedLine("Google shut Veo down: pick Gemini Omni or Kling", 20);
                auto toggle = AddCheckbox("Solid background colour", "bgColorEnabled", false);
                WeakRef<PipelineNodeBody> weakThis(this);
                toggle->onToggleByUser = [weakThis](bool value)
                {
                    if (auto self = weakThis.Lock()) { self->SetBool("bgColorEnabled", value, true); self->RebuildBodyKeepingArea(); }
                };
                if (GetBool("bgColorEnabled", false))
                    AddColor("Color", "bgColor", "#00b140");
            }
            EndParams();
            OnOutputChanged();
        }
    };

    class SfxGenBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultAudio("no result - press play to compute the branch");
            AddPrimaryField("extraPrompt", "Extra prompt (e.g. dry, close-mic, cartoon)");
            if (BeginParams({ "Model", "Seamless loop", "Length", "Influence" }))
            {
                AddModelRow({ ElevenLabsProvider::sfxModel }, ElevenLabsProvider::sfxModel, PipelineModelKind::ElevenLabs);
                AddCheckbox("Seamless loop", "loop", false);
                AddSelectRow("Length", "duration", { "auto", "0.5", "1", "2", "3", "5", "10", "20", "30" }, "auto");
                AddTextRow("Influence", "promptInfluence", "0.3");
            }
            EndParams();
            OnOutputChanged();
        }
    };

    class TtsSpeechBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            String provider = GetString("provider", "gemini");
            AddResultAudio("no result - press play to compute the branch");
            if (provider != "elevenlabs")
                AddPrimaryField("styleInstructions", "Delivery: say cheerfully / whisper / shout");

            if (BeginParams({ "Provider", "Model", "Voice" }))
            {
                AddSegmented("provider", { { "gemini", "Gemini TTS" }, { "elevenlabs", "ElevenLabs" } }, "gemini");
                if (provider == "elevenlabs")
                {
                    AddModelRow({ "eleven_multilingual_v2", "eleven_turbo_v2_5", "eleven_flash_v2_5" }, ElevenLabsProvider::defaultTtsModel,
                                PipelineModelKind::ElevenLabs);
                    AddTextRow("Voice id", "voice", "21m00Tcm4TlvDq8ikWAM");
                }
                else
                {
                    AddModelRow({ "gemini-3.8-flash-tts", "gemini-3.8-flash-lite-tts" }, GeminiProvider::defaultTtsModel, PipelineModelKind::Tts);
                    AddSelectRow("Voice", "voice", GeminiProvider::voices, "Kore");
                }
            }
            EndParams();
            OnOutputChanged();
        }
    };

    class MusicGenBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultAudio("no result - press play to compute the branch");
            AddPrimaryField("extraPrompt", "Style, instruments, tempo, mood");
            if (BeginParams({ "Model", "Instrumental only" }))
            {
                // Lyria 3 pro gave way to 3.5: it is offered only where it is already chosen
                Vector<Pair<String, String>> models = { { "lyria-3-clip-preview", "Lyria 3 clip" }, { "lyria-3.5", "Lyria 3.5" } };
                if (GetString("model", "") == "lyria-3-pro-preview")
                    models.Insert({ "lyria-3-pro-preview", "Lyria 3 pro" }, 1);
                AddSegmented("model", models, GeminiProvider::defaultMusicModel);
                AddCheckbox("Instrumental only (no vocals)", "instrumental", true);
            }
            EndParams();
            OnOutputChanged();
        }
    };

    // An instant node: its controls are its work, so they stay on view under the result
    class AudioProcessBody : public PipelineNodeBody
    {
    public:
        using PipelineNodeBody::PipelineNodeBody;
        void Build() override
        {
            AddResultAudio("no audio - connect the input");
            BeginFx();
            AddSegmented("format", { { "keep", "keep" }, { "wav", "wav" }, { "ogg", "ogg" }, { "mp3", "mp3" } }, "keep");
            AddSegmented("channels", { { "keep", "keep" }, { "mono", "mono" }, { "stereo", "stereo" } }, "keep");
            AddCheckbox("Trim silence", "trimSilence", false);
            auto normalize = AddCheckbox("Normalise loudness", "normalize", false);
            WeakRef<PipelineNodeBody> weakThis(this);
            normalize->onToggleByUser = [weakThis](bool value) { if (auto self = weakThis.Lock()) { self->SetBool("normalize", value, true); self->RebuildBody(); } };
            if (GetBool("normalize", false))
                AddSlider("LUFS", "loudnessTarget", -40, 0, 1, -14);
            auto loop = AddCheckbox("Seamless loop (crossfade)", "seamlessLoop", false);
            loop->onToggleByUser = [weakThis](bool value) { if (auto self = weakThis.Lock()) { self->SetBool("seamlessLoop", value, true); self->RebuildBody(); } };
            if (GetBool("seamlessLoop", false))
                AddSlider("Fade", "crossfadeMs", 20, 5000, 10, 250, " ms");
            AddSelectRow("Rate", "sampleRate", { "keep", "48000", "44100", "22050" }, "keep");
            EndFx();
            OnOutputChanged();
        }
    };

    Ref<PipelineNodeBody> CreateBasicNodeBody(const String& type)
    {
        if (type == "finishImage" || type == "finishText" || type == "finishVideo" || type == "finishAudio")
        {
            auto finish = mmake<FinishBody>();
            finish->kind = type == "finishImage" ? PipelinePortType::Image : type == "finishText" ? PipelinePortType::Text
                : type == "finishVideo" ? PipelinePortType::Video : PipelinePortType::Audio;
            return finish;
        }

        if (type == "sourceText")
            return mmake<SourceTextBody>();

        if (type == "sourceImage")
            return mmake<SourceImageBody>();

        if (type == "sourceAudio")
            return mmake<SourceAudioBody>();

        if (type == "textCompose")
            return mmake<TextComposeBody>();

        if (type == "textConcat")
            return mmake<TextConcatBody>();

        if (type == "aiText")
            return mmake<AiTextBody>();

        if (type == "textEdit")
            return mmake<TextEditBody>();

        if (type == "promptGen")
            return mmake<PromptGenBody>();

        if (type == "videoGen")
            return mmake<VideoGenBody>();

        if (type == "sfxGen")
            return mmake<SfxGenBody>();

        if (type == "ttsSpeech")
            return mmake<TtsSpeechBody>();

        if (type == "musicGen")
            return mmake<MusicGenBody>();

        if (type == "audioProcess")
            return mmake<AudioProcessBody>();

        return nullptr;
    }
}
